"""Lettura e scrittura del file di analisi in formato SDIF.

Il formato è descritto in ``risintesi/FORMATO.md``. Questo modulo scrive e
rilegge soltanto le strutture usate da Risintesi: intestazione, frame
``1NVT`` (tabella nome-valore), ``1TYP`` (dichiarazione dei tipi) e frame
``1TRC``, ``XRES``, ``XEVT``, ``XPAU``. Tutti i numeri sono big-endian, come
nella libreria di riferimento libsdif.
"""

from __future__ import annotations

import struct
from dataclasses import dataclass, field
from pathlib import Path
from typing import BinaryIO

import numpy as np
import numpy.typing as npt

FloatArray = npt.NDArray[np.float32]

# Stream fissi, documentati in FORMATO.md.
STREAM_PARZIALI = (0, 1)
STREAM_ESCLUSI = (2, 3)
STREAM_RESIDUO = (4, 5)
STREAM_EVENTI = 6
STREAM_PAUSE = 7

TIPO_FLOAT4 = 0x0004
TIPO_FLOAT8 = 0x0008
TIPO_TESTO = 0x0301

DICHIARAZIONE_TIPI = (
    "  1MTD  XNOI\t{LowHz, HighHz, RMSAmplitude}\n"
    "  1MTD  XENV\t{RMSAmplitude}\n"
    "  1MTD  XEVT\t{Time, Accent, Tail, Attack}\n"
    "  1MTD  XPAU\t{Start, End}\n"
    "  1FTD  XRES\n\t{\n\t  XNOI\tnoise;\n\t  XENV\tenergy;\n\t}\n"
    "  1FTD  XEVT\n\t{\n\t  XEVT\tevent;\n\t}\n"
    "  1FTD  XPAU\n\t{\n\t  XPAU\tpause;\n\t}\n"
)

# Tempo e stream usati da libsdif per le tabelle senza tempo.
TEMPO_ASSENTE = -1.7976931348623157e308
STREAM_NVT = -3
STREAM_TYP = -2


@dataclass
class Traccia:
    """Un parziale: valori campionati sui frame da ``primo`` in avanti."""

    indice: int
    canale: int
    primo: int
    freq: FloatArray
    amp: FloatArray
    fase: FloatArray
    esclusa: bool = False

    @property
    def ultimo(self) -> int:
        return self.primo + len(self.freq) - 1


@dataclass
class Evento:
    tempo: float
    accento: float
    coda: float
    attacco: float


@dataclass
class Pausa:
    inizio: float
    fine: float


@dataclass
class Analisi:
    """Contenuto completo di un file di analisi."""

    meta: dict[str, str]
    t0: float
    passo: float
    n_frame: int
    canali: int
    tracce: list[Traccia]
    bande: npt.NDArray[np.float64]
    rumore: list[FloatArray]
    energia: list[FloatArray]
    eventi: list[Evento] = field(default_factory=list)
    pause: list[Pausa] = field(default_factory=list)

    def tempo_frame(self, i: int) -> float:
        return self.t0 + i * self.passo


def _pad8(n: int) -> int:
    return (8 - n % 8) % 8


def _testo_nvt(meta: dict[str, str]) -> str:
    righe = []
    for chiave, valore in meta.items():
        pulito = str(valore).replace("\n", " ").replace("\t", " ")
        righe.append(f"{chiave}\t{pulito}\n")
    return "".join(righe)


def _matrice_testo(firma: bytes, testo: str) -> bytes:
    dati = testo.encode("utf-8")
    n = len(dati)
    return firma + struct.pack(">iii", TIPO_TESTO, n, 1) + dati + b"\0" * _pad8(n)


def _matrice(firma: bytes, dati: npt.NDArray[np.float32]) -> bytes:
    righe, colonne = dati.shape
    corpo = dati.astype(">f4").tobytes()
    corpo += b"\0" * _pad8(len(corpo))
    return firma + struct.pack(">iii", TIPO_FLOAT4, righe, colonne) + corpo


def _frame(firma: bytes, tempo: float, stream: int, matrici: list[bytes]) -> bytes:
    corpo = struct.pack(">dii", tempo, stream, len(matrici)) + b"".join(matrici)
    return firma + struct.pack(">i", len(corpo)) + corpo


def scrivi(analisi: Analisi, percorso: Path) -> None:
    """Scrive l'analisi in un file SDIF ordinato per tempo."""
    frames: list[tuple[float, int, bytes]] = []
    for canale in range(analisi.canali):
        for esclusi in (False, True):
            stream = (STREAM_ESCLUSI if esclusi else STREAM_PARZIALI)[canale]
            per_frame: list[list[tuple[int, float, float, float]]] = [
                [] for _ in range(analisi.n_frame)
            ]
            for tr in analisi.tracce:
                if tr.canale != canale or tr.esclusa != esclusi:
                    continue
                for k in range(len(tr.freq)):
                    per_frame[tr.primo + k].append(
                        (tr.indice, float(tr.freq[k]), float(tr.amp[k]), float(tr.fase[k]))
                    )
            if esclusi and not any(per_frame):
                continue
            for i, righe in enumerate(per_frame):
                dati = np.array(righe, dtype=np.float32).reshape(len(righe), 4)
                t = analisi.tempo_frame(i)
                frames.append((t, stream, _frame(b"1TRC", t, stream, [_matrice(b"1TRC", dati)])))
        stream = STREAM_RESIDUO[canale]
        for i in range(analisi.n_frame):
            t = analisi.tempo_frame(i)
            noise = np.column_stack(
                [analisi.bande[:, 0], analisi.bande[:, 1], analisi.rumore[canale][i]]
            ).astype(np.float32)
            env = np.array([[analisi.energia[canale][i]]], dtype=np.float32)
            frames.append(
                (t, stream, _frame(b"XRES", t, stream, [_matrice(b"XNOI", noise), _matrice(b"XENV", env)]))
            )
    for ev in analisi.eventi:
        dati = np.array([[ev.tempo, ev.accento, ev.coda, ev.attacco]], dtype=np.float32)
        frames.append(
            (ev.tempo, STREAM_EVENTI, _frame(b"XEVT", ev.tempo, STREAM_EVENTI, [_matrice(b"XEVT", dati)]))
        )
    for pa in analisi.pause:
        dati = np.array([[pa.inizio, pa.fine]], dtype=np.float32)
        frames.append(
            (pa.inizio, STREAM_PAUSE, _frame(b"XPAU", pa.inizio, STREAM_PAUSE, [_matrice(b"XPAU", dati)]))
        )
    frames.sort(key=lambda f: (f[0], f[1]))

    meta = dict(analisi.meta)
    meta["t0"] = repr(analisi.t0)
    meta["passo_s"] = repr(analisi.passo)
    meta["n_frame"] = str(analisi.n_frame)
    meta["canali_analisi"] = str(analisi.canali)
    with open(percorso, "wb") as f:
        f.write(b"SDIF" + struct.pack(">iII", 8, 3, 1))
        f.write(_frame(b"1NVT", TEMPO_ASSENTE, STREAM_NVT, [_matrice_testo(b"1NVT", _testo_nvt(meta))]))
        f.write(_frame(b"1TYP", TEMPO_ASSENTE, STREAM_TYP, [_matrice_testo(b"1TYP", DICHIARAZIONE_TIPI)]))
        for _, _, blocco in frames:
            f.write(blocco)


def _leggi_esatti(f: BinaryIO, n: int) -> bytes:
    dati = f.read(n)
    if len(dati) != n:
        raise ValueError("file SDIF troncato")
    return dati


def _analizza_nvt(testo: str) -> dict[str, str]:
    meta: dict[str, str] = {}
    for riga in testo.strip("\0").splitlines():
        chiave, sep, valore = riga.partition("\t")
        if sep:
            meta[chiave.strip()] = valore.strip()
    return meta


def leggi(percorso: Path) -> Analisi:
    """Rilegge un file scritto da :func:`scrivi`."""
    meta: dict[str, str] = {}
    trc: dict[int, list[tuple[float, npt.NDArray[np.float32]]]] = {}
    residuo: dict[int, list[tuple[npt.NDArray[np.float32], float]]] = {}
    eventi: list[Evento] = []
    pause: list[Pausa] = []
    with open(percorso, "rb") as f:
        testa = _leggi_esatti(f, 16)
        if testa[:4] != b"SDIF":
            raise ValueError("non è un file SDIF")
        while True:
            firma = f.read(4)
            if not firma:
                break
            (dimensione,) = struct.unpack(">i", _leggi_esatti(f, 4))
            corpo = _leggi_esatti(f, dimensione)
            tempo, stream, n_matrici = struct.unpack(">dii", corpo[:16])
            pos = 16
            matrici: dict[bytes, npt.NDArray[np.float32]] = {}
            for _ in range(n_matrici):
                mfirma = corpo[pos : pos + 4]
                tipo, righe, colonne = struct.unpack(">iii", corpo[pos + 4 : pos + 16])
                pos += 16
                larghezza = tipo & 0xFF
                n = righe * colonne * larghezza
                grezzi = corpo[pos : pos + n]
                pos += n + _pad8(n)
                if tipo == TIPO_TESTO and firma == b"1NVT":
                    meta.update(_analizza_nvt(grezzi.decode("utf-8")))
                elif tipo == TIPO_FLOAT4:
                    matrici[mfirma] = np.frombuffer(grezzi, dtype=">f4").reshape(righe, colonne).astype(np.float32)
                elif tipo == TIPO_FLOAT8:
                    matrici[mfirma] = np.frombuffer(grezzi, dtype=">f8").reshape(righe, colonne).astype(np.float32)
            if firma == b"1TRC" and b"1TRC" in matrici:
                trc.setdefault(stream, []).append((tempo, matrici[b"1TRC"]))
            elif firma == b"XRES":
                residuo.setdefault(stream, []).append((matrici[b"XNOI"], float(matrici[b"XENV"][0, 0])))
            elif firma == b"XEVT":
                r = matrici[b"XEVT"][0]
                eventi.append(Evento(float(r[0]), float(r[1]), float(r[2]), float(r[3])))
            elif firma == b"XPAU":
                r = matrici[b"XPAU"][0]
                pause.append(Pausa(float(r[0]), float(r[1])))

    t0 = float(meta["t0"])
    passo = float(meta["passo_s"])
    n_frame = int(meta["n_frame"])
    canali = int(meta["canali_analisi"])
    tracce: list[Traccia] = []
    for canale in range(canali):
        for esclusa in (False, True):
            stream = (STREAM_ESCLUSI if esclusa else STREAM_PARZIALI)[canale]
            punti: dict[int, list[tuple[int, float, float, float]]] = {}
            for tempo, m in trc.get(stream, []):
                i = int(round((tempo - t0) / passo))
                for riga in m:
                    punti.setdefault(int(riga[0]), []).append((i, float(riga[1]), float(riga[2]), float(riga[3])))
            for indice, lista in sorted(punti.items()):
                lista.sort()
                a = np.array(lista, dtype=np.float64)
                tracce.append(
                    Traccia(
                        indice=indice,
                        canale=canale,
                        primo=int(a[0, 0]),
                        freq=a[:, 1].astype(np.float32),
                        amp=a[:, 2].astype(np.float32),
                        fase=a[:, 3].astype(np.float32),
                        esclusa=esclusa,
                    )
                )
    bande = np.zeros((0, 2))
    rumore: list[FloatArray] = []
    energia: list[FloatArray] = []
    for canale in range(canali):
        lista_r = residuo.get(STREAM_RESIDUO[canale], [])
        if lista_r:
            bande = lista_r[0][0][:, :2].astype(np.float64)
        rumore.append(np.array([m[:, 2] for m, _ in lista_r], dtype=np.float32).reshape(len(lista_r), len(bande)))
        energia.append(np.array([e for _, e in lista_r], dtype=np.float32))
    return Analisi(
        meta=meta,
        t0=t0,
        passo=passo,
        n_frame=n_frame,
        canali=canali,
        tracce=tracce,
        bande=bande,
        rumore=rumore,
        energia=energia,
        eventi=eventi,
        pause=pause,
    )
