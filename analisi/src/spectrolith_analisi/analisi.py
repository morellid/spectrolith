"""Analisi sinusoidale con tracciamento dei parziali, residuo rumoroso ed eventi."""

from __future__ import annotations

import hashlib
import math
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path

import numpy as np
import numpy.typing as npt
import soundfile as sf
from scipy.signal import get_window

from . import __version__
from .eventi import OpzioniEventi, trova_eventi, trova_pause
from .sdif import Analisi, Traccia

F64 = npt.NDArray[np.float64]

CANALI = ("auto", "L", "R", "somma", "LR")

# Semilarghezza del lobo principale in bin, senza zero padding.
SEMILOBO = {"hann": 2.0, "blackmanharris": 4.0}


@dataclass
class Opzioni:
    canale: str = "auto"
    inizio: float = 0.0
    fine: float | None = None
    banda_min: float = 20.0
    banda_max: float = 20000.0
    finestra_ms: float = 85.0
    passo_ms: float | None = None
    tipo_finestra: str = "blackmanharris"
    zero_padding: int = 2
    soglia_db: float = -80.0
    dinamica_db: float = 60.0
    separazione_hz: float = 0.0
    tolleranza_cent: float = 50.0
    durata_minima_ms: float = 50.0
    capacita: int = 128
    riferimento_hz: float = 0.0
    bande_per_ottava: int = 3
    eventi: OpzioniEventi = field(default_factory=OpzioniEventi)


@dataclass
class _Picco:
    freq: float
    amp: float
    fase: float


def sha256_file(percorso: Path) -> str:
    h = hashlib.sha256()
    with open(percorso, "rb") as f:
        for blocco in iter(lambda: f.read(1 << 20), b""):
            h.update(blocco)
    return h.hexdigest()


def seleziona_canali(x: F64, canale: str) -> tuple[F64, str]:
    """Restituisce una matrice (campioni, canali analizzati) e il nome della scelta."""
    if x.ndim == 1:
        x = x[:, None]
    n_canali = x.shape[1]
    if canale == "auto":
        canale = "mono" if n_canali == 1 else "somma"
    if n_canali == 1:
        if canale not in ("mono", "L", "somma"):
            raise ValueError(f"il file è mono: il canale {canale} non esiste")
        return x[:, :1], "mono"
    if canale == "L":
        return x[:, :1], canale
    if canale == "R":
        return x[:, 1:2], canale
    if canale == "somma":
        return x[:, :2].mean(axis=1, keepdims=True), canale
    if canale == "LR":
        return x[:, :2], canale
    raise ValueError(f"canale sconosciuto: {canale}")


def bande_rumore(fmin: float, fmax: float, per_ottava: int) -> F64:
    """Bande a frazione d'ottava centrate sulla serie che passa per 1 kHz."""
    fmin = max(fmin, 20.0)
    k_min = math.floor(per_ottava * math.log2(fmin / 1000.0))
    k_max = math.ceil(per_ottava * math.log2(fmax / 1000.0))
    bordi = []
    meta = 2.0 ** (0.5 / per_ottava)
    for k in range(k_min, k_max + 1):
        centro = 1000.0 * 2.0 ** (k / per_ottava)
        basso, alto = max(centro / meta, fmin), min(centro * meta, fmax)
        if alto > basso * 1.0001:
            bordi.append((basso, alto))
    return np.array(bordi, dtype=np.float64).reshape(len(bordi), 2)


def _picchi(spettro: npt.NDArray[np.complex128], sr: float, nfft: int, somma_w: float, op: Opzioni) -> list[_Picco]:
    mag = np.abs(spettro)
    db = 20.0 * np.log10(np.maximum(mag, 1e-30))
    k_min = max(1, int(math.ceil(op.banda_min * nfft / sr)))
    k_max = min(len(mag) - 2, int(math.floor(op.banda_max * nfft / sr)))
    if k_max <= k_min:
        return []
    centro = db[k_min : k_max + 1]
    massimi = np.nonzero((centro > db[k_min - 1 : k_max]) & (centro >= db[k_min + 1 : k_max + 2]))[0] + k_min
    if len(massimi) == 0:
        return []
    picchi: list[_Picco] = []
    for k in massimi:
        a, b, c = db[k - 1], db[k], db[k + 1]
        den = a - 2.0 * b + c
        p = 0.5 * (a - c) / den if den != 0 else 0.0
        picco_db = b - 0.25 * (a - c) * p
        amp = 2.0 * 10.0 ** (picco_db / 20.0) / somma_w
        picchi.append(_Picco((k + p) * sr / nfft, amp, float(np.angle(spettro[k]))))
    soglia = max(10.0 ** (op.soglia_db / 20.0), max(pk.amp for pk in picchi) * 10.0 ** (-op.dinamica_db / 20.0))
    picchi = [pk for pk in picchi if pk.amp >= soglia]
    if op.separazione_hz > 0:
        scelti: list[_Picco] = []
        for pk in sorted(picchi, key=lambda q: -q.amp):
            if all(abs(pk.freq - s.freq) >= op.separazione_hz for s in scelti):
                scelti.append(pk)
        picchi = sorted(scelti, key=lambda q: q.freq)
    return picchi


@dataclass
class _TracciaInCorso:
    primo: int
    freq: list[float]
    amp: list[float]
    fase: list[float]

    def previsione(self) -> float:
        if len(self.freq) >= 2 and self.freq[-2] > 0:
            return self.freq[-1] * (self.freq[-1] / self.freq[-2])
        return self.freq[-1]


def _traccia(frame_picchi: list[list[_Picco]], tolleranza_cent: float) -> list[_TracciaInCorso]:
    """Collega i picchi di frame successivi scegliendo prima gli accoppiamenti più vicini in cent."""
    finite: list[_TracciaInCorso] = []
    attive: list[_TracciaInCorso] = []
    for i, picchi in enumerate(frame_picchi):
        coppie: list[tuple[float, int, int]] = []
        for a, tr in enumerate(attive):
            prev = tr.previsione()
            for p, pk in enumerate(picchi):
                cent = abs(1200.0 * math.log2(pk.freq / prev))
                if cent <= tolleranza_cent:
                    coppie.append((cent, a, p))
        coppie.sort()
        usate_t: set[int] = set()
        usati_p: set[int] = set()
        for _, a, p in coppie:
            if a in usate_t or p in usati_p:
                continue
            usate_t.add(a)
            usati_p.add(p)
            attive[a].freq.append(picchi[p].freq)
            attive[a].amp.append(picchi[p].amp)
            attive[a].fase.append(picchi[p].fase)
        nuove: list[_TracciaInCorso] = []
        for a, tr in enumerate(attive):
            (nuove if a in usate_t else finite).append(tr)
        for p, pk in enumerate(picchi):
            if p not in usati_p:
                nuove.append(_TracciaInCorso(i, [pk.freq], [pk.amp], [pk.fase]))
        attive = nuove
    return finite + attive


def _applica_capacita(tracce: list[Traccia], n_frame: int, capacita: int) -> None:
    """Esclude le tracce più deboli quando i parziali simultanei superano la capacità."""
    occupati = np.zeros(n_frame, dtype=np.int64)
    for tr in sorted(tracce, key=lambda t: -float(np.sum(t.amp.astype(np.float64) ** 2))):
        sl = slice(tr.primo, tr.ultimo + 1)
        if np.all(occupati[sl] < capacita):
            occupati[sl] += 1
        else:
            tr.esclusa = True


def analizza_segnale(x: F64, sr: float, op: Opzioni, meta_sorgente: dict[str, str] | None = None) -> Analisi:
    """Analizza un segnale (campioni, canali) già in memoria."""
    segnali, nome_canale = seleziona_canali(x, op.canale)
    n_tot = segnali.shape[0]
    i0 = int(round(op.inizio * sr))
    i1 = n_tot if op.fine is None else min(n_tot, int(round(op.fine * sr)))
    if not 0 <= i0 < i1:
        raise ValueError("intervallo temporale vuoto")
    banda_max = min(op.banda_max, 0.5 * sr * 0.98)
    op = Opzioni(**{**op.__dict__, "banda_max": banda_max})

    n = int(round(op.finestra_ms * 1e-3 * sr)) // 2 * 2
    passo = max(1, int(round((op.passo_ms if op.passo_ms else op.finestra_ms / 4) * 1e-3 * sr)))
    nfft = 1 << int(math.ceil(math.log2(n))) * 1
    nfft *= max(1, op.zero_padding)
    w = get_window(op.tipo_finestra, n, fftbins=True).astype(np.float64)
    somma_w = float(np.sum(w))
    somma_w2 = float(np.sum(w * w))
    semilobo = SEMILOBO.get(op.tipo_finestra, 4.0) * nfft / n

    centri = np.arange(i0, i1, passo)
    n_frame = len(centri)
    bande = bande_rumore(op.banda_min, banda_max, op.bande_per_ottava)
    k_bande = [
        (int(math.ceil(lo * nfft / sr)), int(math.floor(hi * nfft / sr))) for lo, hi in bande
    ]
    canali = segnali.shape[1]
    tracce: list[Traccia] = []
    rumore = []
    energia = []
    indice = 0
    for c in range(canali):
        sig = np.concatenate([np.zeros(n // 2), segnali[:, c], np.zeros(n // 2)])
        frame_picchi: list[list[_Picco]] = []
        potenze: list[F64] = []
        energie = np.zeros(n_frame, dtype=np.float32)
        for f, centro in enumerate(centri):
            seg = sig[centro : centro + n]
            energie[f] = math.sqrt(float(np.mean(seg * seg)))
            spettro = np.fft.rfft(seg * w, nfft)
            frame_picchi.append(_picchi(spettro, sr, nfft, somma_w, op))
            potenze.append(np.abs(spettro) ** 2)
        grezze = _traccia(frame_picchi, op.tolleranza_cent)
        min_frame = max(2, int(math.ceil(op.durata_minima_ms * 1e-3 * sr / passo)))
        tracce_c: list[Traccia] = []
        for g in grezze:
            if len(g.freq) < min_frame:
                continue
            tracce_c.append(
                Traccia(
                    indice=indice,
                    canale=c,
                    primo=g.primo,
                    freq=np.array(g.freq, dtype=np.float32),
                    amp=np.array(g.amp, dtype=np.float32),
                    fase=np.array(g.fase, dtype=np.float32),
                )
            )
            indice += 1
        _applica_capacita(tracce_c, n_frame, op.capacita)

        # Residuo: potenza fuori dai lobi principali dei parziali tenuti.
        coperte: list[list[float]] = [[] for _ in range(n_frame)]
        for tr in tracce_c:
            if tr.esclusa:
                continue
            for k, fr in enumerate(tr.freq):
                coperte[tr.primo + k].append(float(fr))
        r = np.zeros((n_frame, len(bande)), dtype=np.float32)
        for f in range(n_frame):
            maschera = np.ones(len(potenze[f]), dtype=bool)
            for fr in coperte[f]:
                kf = fr * nfft / sr
                maschera[max(0, int(math.floor(kf - semilobo))) : int(math.ceil(kf + semilobo)) + 1] = False
            for b, (ka, kb) in enumerate(k_bande):
                if kb < ka:
                    continue
                m = maschera[ka : kb + 1]
                liberi = int(np.count_nonzero(m))
                if liberi == 0:
                    continue
                p = float(np.sum(potenze[f][ka : kb + 1][m])) * (kb - ka + 1) / liberi
                r[f, b] = math.sqrt(2.0 * p / (nfft * somma_w2))
        tracce.extend(tracce_c)
        rumore.append(r)
        energia.append(energie)

    mix = segnali[i0:i1].mean(axis=1)
    eventi = trova_eventi(mix, sr, op.eventi, scostamento=i0 / sr)
    pause = trova_pause(mix, sr, op.eventi, scostamento=i0 / sr)
    picco_rms = float(np.sqrt(np.mean(mix * mix))) if len(mix) else 0.0

    meta: dict[str, str] = {
        "formato": "spectrolith-analisi",
        "versione_formato": "1",
        "analizzatore": f"spectrolith-analisi {__version__}",
        "data": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "canale": nome_canale,
        "inizio_s": repr(i0 / sr),
        "fine_s": repr(i1 / sr),
        "banda_min_hz": repr(op.banda_min),
        "banda_max_hz": repr(banda_max),
        "finestra_campioni": str(n),
        "finestra_tipo": op.tipo_finestra,
        "fft": str(nfft),
        "passo_campioni": str(passo),
        "soglia_db": repr(op.soglia_db),
        "dinamica_db": repr(op.dinamica_db),
        "separazione_hz": repr(op.separazione_hz),
        "tolleranza_cent": repr(op.tolleranza_cent),
        "durata_minima_ms": repr(op.durata_minima_ms),
        "capacita": str(op.capacita),
        "riferimento_hz": repr(op.riferimento_hz),
        "rms_sorgente": repr(picco_rms),
        "sorgente_hz": repr(float(sr)),
        "sorgente_canali": str(x.shape[1] if x.ndim == 2 else 1),
    }
    if meta_sorgente:
        meta.update(meta_sorgente)
    return Analisi(
        meta=meta,
        t0=i0 / sr,
        passo=passo / sr,
        n_frame=n_frame,
        canali=canali,
        tracce=tracce,
        bande=bande,
        rumore=rumore,
        energia=energia,
        eventi=eventi,
        pause=pause,
    )


def analizza_file(percorso: Path, op: Opzioni) -> Analisi:
    x, sr = sf.read(str(percorso), dtype="float64", always_2d=True)
    meta = {
        "sorgente_percorso": str(percorso.resolve()),
        "sorgente_nome": percorso.name,
        "sorgente_sha256": sha256_file(percorso),
    }
    return analizza_segnale(x, float(sr), op, meta)
