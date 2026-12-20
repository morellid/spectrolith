"""Parità fra l'analizzatore Python e quello C++ (`spectrolith-render analizza`).

Gli stessi segnali sintetici passano per le due implementazioni; i due file
SDIF riletti devono descrivere la stessa analisi. Le tolleranze sono scritte
qui sotto. Oggi i due risultati coincidono bit per bit nei float32 del file:
le tolleranze lasciano spazio solo agli arrotondamenti della FFT
(pocketfft in numpy, radice 2 in C++) su altre piattaforme e compilatori.
"""

from __future__ import annotations

from pathlib import Path

import numpy as np
import numpy.typing as npt
import pytest
import soundfile as sf

from spectrolith_analisi import sdif
from spectrolith_analisi.analisi import Opzioni, analizza_file

from .cpp import analizza_cpp, argomenti_cli, cli
from .segnali import SR, glissando, impulsi, toni

F64 = npt.NDArray[np.float64]

TOLLERANZA_HZ = 1e-3          # frequenza di ogni punto di ogni parziale
TOLLERANZA_AMP = 1e-5         # ampiezza, relativa
TOLLERANZA_RESIDUO = 1e-4     # RMS di ogni banda di rumore, relativa (assoluta sotto 1e-9)
TOLLERANZA_ENERGIA = 1e-7     # RMS per frame, assoluta
TOLLERANZA_TEMPO_S = 1e-6     # tempi di eventi e pause
TOLLERANZA_META = 1e-12       # metadati numerici, relativa


def _rumore(n: int, seme: int) -> F64:
    return np.random.default_rng(seme).standard_normal(n)


CASI: dict[str, tuple[F64, Opzioni]] = {
    "glissando 912-1462 Hz": (glissando(912.0, 1462.0, 9.0), Opzioni(banda_min=500, banda_max=3000)),
    "toni 912 e 920 Hz, finestra 400 ms": (
        toni([912.0, 920.0], 4.0),
        Opzioni(finestra_ms=400, tipo_finestra="hann", banda_min=500, banda_max=2000),
    ),
    "toni 912 e 920 Hz, finestra 85 ms": (toni([912.0, 920.0], 4.0), Opzioni(banda_min=500, banda_max=2000)),
    "30 impulsi a 333 ms": (impulsi(30, 0.3334, 0.06), Opzioni(finestra_ms=20, passo_ms=2.5, tipo_finestra="hann")),
    "rumore bianco con un tono": (0.05 * _rumore(3 * SR, 7) + toni([1000.0], 3.0), Opzioni(dinamica_db=20)),
    "rumore bianco, opzioni predefinite": (0.1 * _rumore(3 * SR, 8), Opzioni()),
    "stereo LR con intervallo, limite di parziali e separazione": (
        np.column_stack([glissando(912.0, 1462.0, 4.0) + 0.01 * _rumore(4 * SR, 9), toni([440.0, 660.0], 4.0)]),
        Opzioni(canale="LR", inizio=0.5, fine=3.3, capacita=3, separazione_hz=30),
    ),
    "stereo, canale R": (
        np.column_stack([toni([300.0], 2.0), toni([700.0], 2.0)]),
        Opzioni(canale="R", banda_min=100, banda_max=2000),
    ),
}


def _uguali_parziali(a: sdif.Analisi, b: sdif.Analisi) -> None:
    assert len(b.tracce) == len(a.tracce), "numero di parziali diverso"
    assert sum(t.esclusa for t in b.tracce) == sum(t.esclusa for t in a.tracce), "esclusi per capacità diversi"
    pa = {(t.canale, t.indice): t for t in a.tracce}
    pb = {(t.canale, t.indice): t for t in b.tracce}
    assert pa.keys() == pb.keys()
    for chiave, ta in pa.items():
        tb = pb[chiave]
        assert (tb.primo, len(tb.freq), tb.esclusa) == (ta.primo, len(ta.freq), ta.esclusa), chiave
        np.testing.assert_allclose(tb.freq, ta.freq, rtol=0, atol=TOLLERANZA_HZ)
        np.testing.assert_allclose(tb.amp, ta.amp, rtol=TOLLERANZA_AMP, atol=1e-12)


def _uguali_residuo(a: sdif.Analisi, b: sdif.Analisi) -> None:
    np.testing.assert_allclose(b.bande, a.bande.astype(np.float32), rtol=1e-7)
    for c in range(a.canali):
        np.testing.assert_allclose(b.rumore[c], a.rumore[c], rtol=TOLLERANZA_RESIDUO, atol=1e-9)
        np.testing.assert_allclose(b.energia[c], a.energia[c], rtol=0, atol=TOLLERANZA_ENERGIA)


def _uguali_eventi(a: sdif.Analisi, b: sdif.Analisi) -> None:
    assert len(b.eventi) == len(a.eventi)
    for ea, eb in zip(a.eventi, b.eventi):
        assert abs(eb.tempo - ea.tempo) < TOLLERANZA_TEMPO_S
        assert abs(eb.attacco - ea.attacco) < TOLLERANZA_TEMPO_S
        assert abs(eb.coda - ea.coda) < TOLLERANZA_TEMPO_S
        assert abs(eb.accento - ea.accento) < 1e-6
    assert len(b.pause) == len(a.pause)
    for pa, pb in zip(a.pause, b.pause):
        assert abs(pb.inizio - pa.inizio) < TOLLERANZA_TEMPO_S and abs(pb.fine - pa.fine) < TOLLERANZA_TEMPO_S


def _uguali_meta(a: sdif.Analisi, b: sdif.Analisi) -> None:
    assert (b.n_frame, b.canali) == (a.n_frame, a.canali)
    assert b.t0 == pytest.approx(a.t0, rel=TOLLERANZA_META, abs=1e-15)
    assert b.passo == pytest.approx(a.passo, rel=TOLLERANZA_META)
    variabili = {"data", "analizzatore"}
    assert set(b.meta) == set(a.meta)
    for k in set(a.meta) - variabili:
        try:
            va, vb = float(a.meta[k]), float(b.meta[k])
        except ValueError:
            assert b.meta[k] == a.meta[k], k
            continue
        assert vb == pytest.approx(va, rel=TOLLERANZA_META, abs=1e-15), k
    assert b.meta["analizzatore"].startswith("spectrolith-motore ")


@pytest.mark.parametrize("nome", list(CASI))
def test_parita_python_cpp(tmp_path: Path, nome: str) -> None:
    x, op = CASI[nome]
    wav = tmp_path / "sorgente.wav"
    sf.write(str(wav), x, SR, subtype="FLOAT")
    py = tmp_path / "python.sdif"
    sdif.scrivi(analizza_file(wav, op), py)
    a = sdif.leggi(py)
    b = analizza_cpp(wav, op, tmp_path / "cpp.sdif")
    _uguali_meta(a, b)
    _uguali_parziali(a, b)
    _uguali_residuo(a, b)
    _uguali_eventi(a, b)


def test_parita_wav_pcm24_e_percorso_predefinito(tmp_path: Path) -> None:
    """PCM a 24 bit come nelle sorgenti reali; senza -o l'SDIF va accanto al WAV, come in Python."""
    x = np.column_stack([toni([440.0], 2.0), 0.8 * toni([660.0], 2.0)])
    wav = tmp_path / "città.wav"
    sf.write(str(wav), x, SR, subtype="PCM_24")
    op = Opzioni(banda_min=100, banda_max=2000)
    a = analizza_file(wav, op)
    cli("analizza", wav, *argomenti_cli(op))
    b = sdif.leggi(tmp_path / "città.sdif")
    py = tmp_path / "python.sdif"
    sdif.scrivi(a, py)
    a = sdif.leggi(py)
    _uguali_meta(a, b)
    _uguali_parziali(a, b)
    assert b.meta["sorgente_sha256"] == a.meta["sorgente_sha256"] and b.meta["sorgente_nome"] == "città.wav"
