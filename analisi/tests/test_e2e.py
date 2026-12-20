"""Test end-to-end: segnale sintetico -> analisi -> motore (CLI di render) -> misura.

I valori attesi vengono dai requisiti dello strumento (notes/requisiti-risintesi.md nel progetto
Controtempo - Pianeti, da cui Spectrolith è nato). Le misure usano
tests/misure.py, indipendente da analizzatore e motore.
"""

from __future__ import annotations

import json
import shutil
import os
import subprocess
from pathlib import Path
from typing import Any

import numpy as np
import numpy.typing as npt
import pytest
import soundfile as sf

from spectrolith_analisi import sdif
from spectrolith_analisi.analisi import Opzioni, analizza_file

from .cpp import analizza_cpp, cli, render_bin
from .misure import attacchi, durata_coda, frequenza_picco, livello_db
from .segnali import SR, frequenza_glissando, glissando, impulsi, toni

RADICE = Path(__file__).resolve().parents[2]
ACCORDATURE = RADICE / "test" / "accordature"
F64 = npt.NDArray[np.float64]


def _cli(*argomenti: str | Path) -> subprocess.CompletedProcess[str]:
    return cli(*argomenti)


# Ogni test gira due volte: con l'SDIF scritto dall'analizzatore Python e con
# quello scritto dall'analizzatore C++ del motore (lo stesso del plugin).
@pytest.fixture(params=["python", "cpp"], autouse=True)
def analizzatore(request: pytest.FixtureRequest) -> str:
    global _ANALIZZATORE
    _ANALIZZATORE = str(request.param)
    return _ANALIZZATORE


_ANALIZZATORE = "python"


def _scrivi_analisi(sorgente: Path, op: Opzioni, percorso: Path) -> None:
    if _ANALIZZATORE == "cpp":
        analizza_cpp(sorgente, op, percorso)
    else:
        sdif.scrivi(analizza_file(sorgente, op), percorso)


def _analizza(cartella: Path, x: F64, op: Opzioni, nome: str = "a") -> Path:
    wav = cartella / f"{nome}.wav"
    sf.write(str(wav), x, SR, subtype="FLOAT")
    percorso = cartella / f"{nome}.sdif"
    _scrivi_analisi(wav, op, percorso)
    return percorso


def _sessione(cartella: Path, analisi: Path, *extra: str, nome: str = "s", **param: float) -> Path:
    s = cartella / f"{nome}.json"
    argomenti: list[str | Path] = ["sessione", "--analisi", analisi, "--uscita", s, *extra]
    for k, v in param.items():
        argomenti += ["--param", f"{k}={v}"]
    _cli(*argomenti)
    return s


def _render(
    cartella: Path, sessione: Path, partitura: dict[str, Any], nome: str = "r", *extra: str | Path
) -> tuple[F64, dict[str, F64], dict[str, Any]]:
    p = cartella / f"{nome}-partitura.json"
    p.write_text(json.dumps(partitura), encoding="utf-8")
    uscita = cartella / f"{nome}.wav"
    rapporto = cartella / f"{nome}-rapporto.json"
    _cli("render", "--sessione", sessione, "--partitura", p, "--uscita", uscita, "--stem", "--rapporto", rapporto, *extra)
    principale, sr = sf.read(str(uscita), dtype="float64")
    assert sr == SR
    stem = {}
    for k in ("tonale", "rumore", "pedale", "originale"):
        y, _ = sf.read(str(cartella / f"{nome}-{k}.wav"), dtype="float64")
        stem[k] = y
    return principale, stem, json.loads(rapporto.read_text(encoding="utf-8"))


def _mono(x: F64) -> F64:
    return np.asarray(x.mean(axis=1) if x.ndim == 2 else x, dtype=np.float64)


# --- Requisito 1 e 2: tempo e altezza indipendenti ---------------------------------

F0, F1, DURATA = 912.0, 1462.0, 9.0


def _banda(tmp_path: Path) -> Path:
    return _analizza(tmp_path, glissando(F0, F1, DURATA), Opzioni(banda_min=500, banda_max=3000), "banda")


def test_meta_velocita_raddoppia_la_durata(tmp_path: Path) -> None:
    s = _sessione(tmp_path, _banda(tmp_path), velocita=0.5)
    y, _, _ = _render(tmp_path, s, {"durata": 18.5, "eventi": [{"t": 0, "nota": 60, "velocity": 127, "durata": 18.4}]})
    y = _mono(y)
    tempi = np.arange(0.3, 17.71, 0.3)
    misurate = np.array([frequenza_picco(y, SR, float(t), fmin=500, fmax=3000) for t in tempi])
    attese = frequenza_glissando(F0, F1, DURATA, tempi / 2)
    scarto = misurate / attese - 1
    assert np.max(np.abs(scarto)) < 0.003, scarto
    assert abs(float(np.median(misurate / attese)) - 1) < 0.001
    # L'escursione completa richiede 18 s: a 9 s si è a metà, in cent.
    meta = frequenza_picco(y, SR, 9.0, fmin=500, fmax=3000)
    assert abs(meta - float(np.sqrt(F0 * F1))) / float(np.sqrt(F0 * F1)) < 0.003
    assert frequenza_picco(y, SR, 17.9, fmin=500, fmax=3000) > 0.99 * F1


def test_trasposizione_a_durata_invariata(tmp_path: Path) -> None:
    s = _sessione(tmp_path, _banda(tmp_path), trasposizione_st=5)
    y, _, _ = _render(tmp_path, s, {"durata": 9.3, "eventi": [{"t": 0, "nota": 60, "velocity": 127, "durata": 9.2}]})
    y = _mono(y)
    rapporto = 2 ** (5 / 12)
    tempi = np.arange(0.3, 8.71, 0.3)
    misurate = np.array([frequenza_picco(y, SR, float(t), fmin=500, fmax=4000) for t in tempi])
    attese = frequenza_glissando(F0, F1, DURATA, tempi) * rapporto
    assert np.max(np.abs(misurate / attese - 1)) < 0.001
    # A fine sorgente la banda è arrivata a 1462 Hz trasposti: stessa durata, altezza diversa.
    assert frequenza_picco(y, SR, 8.9, fmin=500, fmax=4000) > 0.99 * F1 * rapporto


# --- Requisito 3: pedale indipendente e seconda voce ---------------------------------


def test_pedale_indipendente_e_seconda_voce(tmp_path: Path) -> None:
    # Sorgente: prima banda a 912 Hz, nessuna energia a 228 Hz.
    x = toni([912.0], 4.0, ampiezza=0.3) + toni([1368.0], 4.0, ampiezza=0.05)
    analisi = _analizza(tmp_path, x, Opzioni(banda_min=500, banda_max=3000), "ganimede")
    ascl = ACCORDATURE / "05-ganimede-juno.ascl"
    s = _sessione(
        tmp_path, analisi, "--accordatura", str(ascl),
        riferimento_hz=228, nota_riferimento=60, pedale=1, pedale_db=-12, ciclo=1, ciclo_inizio=0.2, ciclo_fine=0.8,
    )
    eventi: list[dict[str, Any]] = [{"t": 0, "nota": 60, "velocity": 127, "durata": 8.9}]
    for k, nota in enumerate([61, 62, 63, 64]):
        eventi.append({"t": 0.5 + 2 * k, "nota": nota, "velocity": 127, "durata": 1.9, "canale": 2})
    _, stem, _ = _render(tmp_path, s, {"durata": 9.0, "eventi": eventi})
    tonale, pedale = _mono(stem["tonale"]), _mono(stem["pedale"])

    # Il pedale suona 228 Hz su un'uscita propria.
    assert abs(frequenza_picco(pedale, SR, 4.0, finestra=1.0) - 228.0) < 0.05
    # Il livello è relativo ai toni dell'analisi: il rapporto con il tonale lo fissa il test C++
    # «pedale: il livello predefinito sta 8 dB sotto i toni». Qui basta che suoni.
    assert livello_db(pedale, SR, 228.0, 1.0, 8.0) > -40.0
    # La risintesi non contiene 228 Hz: il riferimento non crea energia.
    voce = livello_db(tonale, SR, 912.0, 1.0, 8.0)
    assert livello_db(tonale, SR, 228.0, 1.0, 8.0) < voce - 60
    assert livello_db(tonale, SR, 271.0, 1.0, 8.0) < voce - 60
    for k, f_voce in enumerate([271.0, 305.5, 341.0, 365.5]):
        t0, t1 = 0.8 + 2 * k, 2.2 + 2 * k
        attesa = 912.0 * f_voce / 228.0
        sotto = np.asarray(tonale, dtype=np.float64)
        assert livello_db(sotto, SR, attesa, t0, t1) > voce - 8, (f_voce, attesa)
        f = frequenza_picco(tonale, SR, (t0 + t1) / 2, finestra=1.0, fmin=attesa - 40, fmax=attesa + 40)
        assert abs(f - attesa) < 1.0, (f_voce, f, attesa)
        # La prima voce resta a 912 Hz nello stesso tratto.
        assert abs(frequenza_picco(tonale, SR, (t0 + t1) / 2, finestra=1.0, fmin=880, fmax=940) - 912.0) < 1.0


# --- Requisito 4: ritmo senza accorciare le code -------------------------------------


def test_trenta_impulsi_a_250_ms_con_la_coda_intatta(tmp_path: Path) -> None:
    tau = 0.06
    x = impulsi(30, 0.3334, tau)
    op = Opzioni(finestra_ms=20, passo_ms=2.5, tipo_finestra="hann", banda_min=200, banda_max=8000)
    analisi = _analizza(tmp_path, x, op, "laser")
    a = sdif.leggi(analisi)
    assert len(a.eventi) == 30
    s = _sessione(
        tmp_path, analisi,
        pulsazione=3, intervallo_ms=250, numero_impulsi=30, imp_attacco_ms=1, imp_durata_ms=0, imp_coda_ms=20,
        attacco_ms=0, sostegno=1, rumore_db=-60,
    )
    # La nota parte a 0,5 s perché ogni attacco, anche il primo, emerga dal silenzio.
    y, _, _ = _render(tmp_path, s, {"durata": 9.0, "eventi": [{"t": 0.5, "nota": 60, "velocity": 127, "durata": 8.4}]})
    y = _mono(y)
    t = attacchi(y, SR)
    assert len(t) == 30, t
    pendenza = float(np.polyfit(np.arange(30), np.array(t), 1)[0])
    assert abs(pendenza - 0.250) < 0.0005
    # Code: confronto con la sorgente misurata nello stesso modo.
    t_src = attacchi(x, SR)
    assert len(t_src) == 30
    code_src = [durata_coda(x, SR, ti, ti + 0.33) for ti in t_src]
    code_out = [durata_coda(y, SR, ti, ti + 0.245) for ti in t]
    riferimento = float(np.median(code_src))
    assert abs(riferimento - 30 / 8.686 * tau) < 0.01
    for c in code_out:
        assert abs(c / riferimento - 1) < 0.10, (c, riferimento)


# --- Requisito 5: toni vicini anche in uscita ----------------------------------------


def test_toni_vicini_separati_anche_in_uscita(tmp_path: Path) -> None:
    x = toni([912.0, 920.0], 4.0)
    analisi = _analizza(tmp_path, x, Opzioni(finestra_ms=400, tipo_finestra="hann", banda_min=500, banda_max=2000))
    s = _sessione(tmp_path, analisi, ciclo=1, ciclo_inizio=0.2, ciclo_fine=0.8)
    y, _, _ = _render(tmp_path, s, {"durata": 6.0, "eventi": [{"t": 0, "nota": 60, "velocity": 127, "durata": 5.9}]})
    y = _mono(y)
    seg = y[int(1.0 * SR) : int(5.0 * SR)]
    spettro = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    f = np.fft.rfftfreq(len(seg), 1 / SR)
    zona = (f > 900) & (f < 932)
    picchi = [
        float(f[i]) for i in np.nonzero(zona)[0]
        if spettro[i] > spettro[i - 1] and spettro[i] >= spettro[i + 1] and spettro[i] > 0.3 * np.max(spettro[zona])
    ]
    assert len(picchi) == 2 and abs(picchi[0] - 912) < 0.5 and abs(picchi[1] - 920) < 0.5, picchi


# --- Requisito 6: export WAV 48 kHz / 24 bit ----------------------------------------


def test_export_wav_48k_24bit(tmp_path: Path) -> None:
    # Tono di ampiezza -104 dBFS, -107 dBFS per canale dopo il pan al centro: sotto il bit
    # meno significativo dei 16 bit (-90 dBFS), ben dentro la risoluzione dei 24 bit.
    x = toni([1000.0], 2.0, ampiezza=10 ** (-104 / 20))
    analisi = _analizza(tmp_path, x, Opzioni(soglia_db=-140, banda_min=500, banda_max=2000), "debole")
    s = _sessione(tmp_path, analisi, livello_db=0, larghezza=0)
    _, stem, _ = _render(tmp_path, s, {"durata": 1.5, "eventi": [{"t": 0, "nota": 60, "velocity": 127, "durata": 1.4}]})
    uscita = tmp_path / "r.wav"
    info = sf.info(str(uscita))
    assert info.samplerate == 48000 and info.subtype == "PCM_24" and info.channels == 2
    dati = uscita.read_bytes()
    assert dati[:4] == b"RIFF" and dati[8:16] == b"WAVEfmt "
    assert int.from_bytes(dati[22:24], "little") == 2
    assert int.from_bytes(dati[24:28], "little") == 48000
    assert int.from_bytes(dati[34:36], "little") == 24
    assert info.frames == int(1.5 * 48000)
    y, _ = sf.read(str(uscita), dtype="int32")
    campioni = y[int(0.3 * SR) : int(1.2 * SR), 0] >> 8
    assert np.count_nonzero(campioni) > 0.9 * len(campioni)
    assert np.max(np.abs(campioni)) < 2 ** 8, "il tono deve restare sotto il bit meno significativo dei 16 bit"
    assert livello_db(_mono(y.astype(np.float64) / 2**31), SR, 1000.0, 0.3, 1.2) == pytest.approx(-107, abs=0.5)
    for k in ("tonale", "rumore", "pedale", "originale"):
        assert stem[k].shape == (int(1.5 * 48000), 2)
        assert sf.info(str(tmp_path / f"r-{k}.wav")).subtype == "PCM_24"


# --- Requisito 7: sessione completa ------------------------------------------------


def test_sessione_completa_salva_e_richiama(tmp_path: Path) -> None:
    progetto = tmp_path / "Pianeti"
    sorgenti = progetto / "sources" / "edits"
    sorgenti.mkdir(parents=True)
    x = 0.5 * glissando(F0, F1, 3.0) + 0.2 * impulsi(8, 0.35, 0.05)[: 3 * SR] + 0.01 * np.random.default_rng(3).standard_normal(3 * SR)
    sorgente = sorgenti / "05-ganimede.wav"
    sf.write(str(sorgente), np.column_stack([x, 0.8 * x]), SR, subtype="PCM_24")
    analisi = progetto / "analysis" / "05-ganimede.sdif"
    analisi.parent.mkdir()
    _scrivi_analisi(sorgente, Opzioni(canale="LR", banda_min=300, banda_max=6000), analisi)
    accordatura = progetto / "tunings" / "05-ganimede-juno.ascl"
    accordatura.parent.mkdir()
    shutil.copy(ACCORDATURE / "05-ganimede-juno.ascl", accordatura)

    s = progetto / "sessione.json"
    _cli(
        "sessione", "--analisi", analisi, "--accordatura", accordatura, "--sorgente", sorgente, "--radice", progetto,
        "--param", "riferimento_hz=228", "--param", "velocita=0.7", "--param", "pedale=1", "--param", "g3_pan=0.6",
        "--param", "m1_sorgente=1", "--param", "m1_destinazione=4", "--param", "m1_quantita=0.4",
        "--param", "originale_db=-12", "--param", "g1_ritardo_ms=300",
        "--variante", "B", "velocita=0.25,densita=0.5,inclinazione=-6",
        "--uscita", s,
    )
    contenuto = json.loads(s.read_text(encoding="utf-8"))
    assert contenuto["analisi"]["incorporata"] and contenuto["analisi"]["relativo"] == "analysis/05-ganimede.sdif"
    assert contenuto["sorgente"]["relativo"] == "sources/edits/05-ganimede.wav"
    assert contenuto["accordatura"]["tipo"] == "ascl" and "REFERENCE_PITCH 3 0 228" in contenuto["accordatura"]["scl"]
    assert set(contenuto["varianti"]) == {"B"}

    eventi_base: list[dict[str, Any]] = [
        {"t": 0, "nota": 60, "velocity": 110, "durata": 3.5},
        {"t": 0.5, "nota": 62, "velocity": 90, "durata": 2.5, "canale": 3},
        {"t": 1.0, "param": "posizione", "da": 0.0, "a": 0.6, "durata": 1.5},
    ]
    partitura: dict[str, Any] = {
        "durata": 4.0,
        "trasporto": {"bpm": 90, "in_riproduzione": True},
        "eventi": eventi_base,
    }
    prima, stem_prima, rapporto = _render(tmp_path, s, partitura, "prima")
    assert rapporto["sorgente_disponibile"] and np.max(np.abs(stem_prima["originale"])) > 0.1
    assert np.max(np.abs(stem_prima["tonale"])) > 0.05 and np.max(np.abs(stem_prima["rumore"])) > 1e-3
    assert np.max(np.abs(stem_prima["pedale"])) > 0.01

    # Il progetto va su un altro computer: cartella diversa, maiuscole diverse,
    # analisi e accordatura originali cancellate, sorgente in un'altra sottocartella.
    altrove = tmp_path / "Altro Mac" / "pianeti"
    shutil.copytree(progetto, altrove)
    shutil.rmtree(progetto)
    (altrove / "analysis" / "05-ganimede.sdif").unlink()
    (altrove / "tunings" / "05-ganimede-juno.ascl").unlink()
    nuova_cartella = altrove / "Sources" / "Archivio"
    nuova_cartella.mkdir(parents=True)
    (altrove / "sources" / "edits" / "05-ganimede.wav").rename(nuova_cartella / "05-GANIMEDE.wav")
    dopo, stem_dopo, rapporto = _render(tmp_path, altrove / "sessione.json", partitura, "dopo", "--radice", altrove)
    assert rapporto["analisi_da"] == "incorporata"
    assert rapporto["sorgente_disponibile"] and "SHA-256" in rapporto["sorgente_da"]
    np.testing.assert_array_equal(prima, dopo)
    for k in stem_prima:
        np.testing.assert_array_equal(stem_prima[k], stem_dopo[k])

    # Sorgente cancellata: la sessione si apre, la dipendenza viene segnalata.
    (nuova_cartella / "05-GANIMEDE.wav").unlink()
    senza, stem_senza, rapporto = _render(tmp_path, altrove / "sessione.json", partitura, "senza", "--radice", altrove)
    assert not rapporto["sorgente_disponibile"] and any("05-ganimede.wav" in m for m in rapporto["mancanti"])
    np.testing.assert_array_equal(stem_prima["tonale"], stem_senza["tonale"])
    assert np.max(np.abs(stem_senza["originale"])) == 0
    # La CLI parla italiano solo se la lingua dell'ambiente è l'italiano; altrimenti inglese.
    for lingua, atteso in (("it", "manca: sorgente 05-ganimede.wav"), ("en", "missing: source 05-ganimede.wav")):
        r = subprocess.run(
            [str(render_bin()), "verifica", "--sessione", str(altrove / "sessione.json"), "--radice", str(altrove)],
            capture_output=True, text=True, encoding="utf-8", env={**os.environ, "SPECTROLITH_LINGUA": lingua},
        )
        assert r.returncode == 3 and atteso in r.stdout, r.stdout

    # Variante B richiamata nella partitura = stessi parametri impostati uno per uno.
    con_variante = {**partitura, "eventi": [{"t": 0, "variante": "B"}, *eventi_base]}
    var, _, _ = _render(tmp_path, altrove / "sessione.json", con_variante, "variante")
    diretta = {**partitura, "eventi": [
        {"t": 0, "param": "velocita", "valore": 0.25}, {"t": 0, "param": "densita", "valore": 0.5},
        {"t": 0, "param": "inclinazione", "valore": -6}, *eventi_base,
    ]}
    dir_, _, _ = _render(tmp_path, altrove / "sessione.json", diretta, "diretta")
    np.testing.assert_array_equal(var, dir_)
    assert not np.array_equal(var, senza)

    # Una sessione salvata dalla CLI dopo il render si rilegge identica.
    salvata = tmp_path / "salvata.json"
    _cli("render", "--sessione", altrove / "sessione.json", "--uscita", tmp_path / "x.wav", "--durata", "0.1",
         "--radice", altrove, "--salva-sessione", salvata)
    a = json.loads(salvata.read_text(encoding="utf-8"))
    b = json.loads((altrove / "sessione.json").read_text(encoding="utf-8"))
    assert a["parametri"] == b["parametri"] and a["varianti"] == b["varianti"]
    assert a["analisi"]["incorporata"] == b["analisi"]["incorporata"]
