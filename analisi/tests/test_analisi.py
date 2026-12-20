"""Test dell'analizzatore su segnali sintetici."""

from __future__ import annotations

from pathlib import Path

import numpy as np
import soundfile as sf

from spectrolith_analisi import sdif
from spectrolith_analisi.analisi import Opzioni, analizza_file, analizza_segnale

from .segnali import SR, glissando, impulsi, toni


def _forti(a: sdif.Analisi, n: int) -> list[sdif.Traccia]:
    return sorted(
        [t for t in a.tracce if not t.esclusa], key=lambda t: -float(np.sum(t.amp.astype(np.float64) ** 2))
    )[:n]


def test_due_toni_vicini_restano_separati() -> None:
    """912 e 920 Hz: con una finestra Hann di 400 ms l'analisi trova due parziali stabili."""
    x = toni([912.0, 920.0], 4.0)
    a = analizza_segnale(x[:, None], SR, Opzioni(finestra_ms=400, tipo_finestra="hann", banda_min=500, banda_max=2000))
    f = sorted(float(np.median(t.freq)) for t in _forti(a, 2))
    assert abs(f[0] - 912.0) < 0.5 and abs(f[1] - 920.0) < 0.5
    for t in _forti(a, 2):
        assert len(t.freq) >= a.n_frame - 2, "un tono si interrompe"
        assert abs(float(np.median(t.amp)) - 0.2) < 0.02


def test_finestra_corta_fonde_i_toni_vicini() -> None:
    """Con 85 ms i due toni non si separano: il compromesso tempo-frequenza è regolabile."""
    x = toni([912.0, 920.0], 4.0)
    a = analizza_segnale(x[:, None], SR, Opzioni(finestra_ms=85, banda_min=500, banda_max=2000))
    sopra_917 = [t for t in a.tracce if np.median(t.freq) > 917.5 and np.max(t.amp) > 0.05]
    sotto_915 = [t for t in a.tracce if np.median(t.freq) < 914.5 and np.max(t.amp) > 0.05]
    assert not (sopra_917 and sotto_915)


def test_banda_che_sale_resta_una_traccia() -> None:
    x = glissando(912.0, 1462.0, 9.0)
    a = analizza_segnale(x[:, None], SR, Opzioni(banda_min=500, banda_max=3000))
    (t,) = _forti(a, 1)
    assert len(t.freq) >= a.n_frame - 4
    assert abs(float(t.freq[2]) - 912.0 * (1462 / 912) ** (a.tempo_frame(t.primo + 2) / 9)) < 2.0
    assert abs(float(t.freq[-3]) - 912.0 * (1462 / 912) ** (a.tempo_frame(t.ultimo - 2) / 9)) < 3.0


def test_trenta_impulsi_a_333_ms() -> None:
    x = impulsi(30, 0.3334, 0.06)
    a = analizza_segnale(x[:, None], SR, Opzioni(finestra_ms=20, passo_ms=2.5, tipo_finestra="hann"))
    assert len(a.eventi) == 30
    tempi = np.array([e.tempo for e in a.eventi])
    pendenza = float(np.polyfit(np.arange(30), tempi, 1)[0])
    assert abs(pendenza - 0.3334) < 0.0005
    # Coda a -30 dB di una sinusoide smorzata: 30 / 8.686 * tau.
    assert all(abs(e.coda - 30 / 8.686 * 0.06) < 0.01 for e in a.eventi)


def test_canali_e_intervallo(tmp_path: Path) -> None:
    sinistro = toni([440.0], 3.0)
    destro = toni([660.0], 3.0)
    wav = tmp_path / "stereo.wav"
    sf.write(str(wav), np.column_stack([sinistro, destro]), SR, subtype="PCM_24")
    for canale, attese in [("L", [440.0]), ("R", [660.0]), ("somma", [440.0, 660.0])]:
        a = analizza_file(wav, Opzioni(canale=canale, inizio=1.0, fine=2.0, banda_min=100, banda_max=2000))
        assert a.canali == 1
        assert sorted(round(float(np.median(t.freq))) for t in _forti(a, len(attese))) == attese
        assert abs(a.t0 - 1.0) < 1e-9 and a.tempo_frame(a.n_frame - 1) < 2.0
    a = analizza_file(wav, Opzioni(canale="LR", banda_min=100, banda_max=2000))
    assert a.canali == 2
    per_canale = {c: [float(np.median(t.freq)) for t in a.tracce if t.canale == c and np.max(t.amp) > 0.1] for c in (0, 1)}
    assert [round(f) for f in per_canale[0]] == [440] and [round(f) for f in per_canale[1]] == [660]
    assert a.meta["sorgente_sha256"] and a.meta["sorgente_nome"] == "stereo.wav"


def test_banda_limita_i_parziali() -> None:
    x = toni([300.0, 1000.0, 3000.0], 2.0)
    a = analizza_segnale(x[:, None], SR, Opzioni(banda_min=500, banda_max=2000))
    assert [round(float(np.median(t.freq))) for t in _forti(a, 3) if np.max(t.amp) > 0.1] == [1000]


def test_capacita_esclude_i_parziali_deboli() -> None:
    frequenze = [200.0 * k for k in range(1, 11)]
    t = np.arange(2 * SR) / SR
    x = sum((0.3 / k) * np.sin(2 * np.pi * f * t) for k, f in enumerate(frequenze, 1))
    a = analizza_segnale(np.asarray(x)[:, None], SR, Opzioni(capacita=4, banda_max=5000))
    inclusi = sorted(round(float(np.median(tr.freq))) for tr in a.tracce if not tr.esclusa and np.max(tr.amp) > 0.01)
    esclusi = sorted(round(float(np.median(tr.freq))) for tr in a.tracce if tr.esclusa and np.max(tr.amp) > 0.01)
    assert inclusi == [200, 400, 600, 800]
    assert esclusi == [1000, 1200, 1400, 1600, 1800, 2000]


def test_rumore_nel_residuo() -> None:
    rng = np.random.default_rng(7)
    rumore = 0.05 * rng.standard_normal(3 * SR)
    a = analizza_segnale((rumore + toni([1000.0], 3.0))[:, None], SR, Opzioni(dinamica_db=20))
    # Rumore bianco: RMS per banda proporzionale alla radice della larghezza.
    b = 20
    atteso = 0.05 * np.sqrt((a.bande[b, 1] - a.bande[b, 0]) / (SR / 2))
    misurato = float(np.median(a.rumore[0][:, b]))
    assert abs(20 * np.log10(misurato / atteso)) < 1.5, (misurato, atteso)


def test_sdif_andata_e_ritorno(tmp_path: Path) -> None:
    colpi = impulsi(5, 0.3, 0.05)
    x = colpi + toni([500.0], len(colpi) / SR, ampiezza=0.05)[: len(colpi)]
    a = analizza_segnale(x[:, None], SR, Opzioni(finestra_ms=20, passo_ms=5))
    a.meta["percorso_con_accenti"] = "C:\\Utenti\\Davide\\Pianeti\\sorgenti\\città.wav"
    p = tmp_path / "a.sdif"
    sdif.scrivi(a, p)
    b = sdif.leggi(p)
    assert b.n_frame == a.n_frame and b.canali == a.canali
    assert abs(b.t0 - a.t0) < 1e-12 and abs(b.passo - a.passo) < 1e-12
    assert b.meta["percorso_con_accenti"] == a.meta["percorso_con_accenti"]
    assert len(b.tracce) == len(a.tracce)
    for ta, tb in zip(sorted(a.tracce, key=lambda t: t.indice), sorted(b.tracce, key=lambda t: t.indice)):
        assert ta.primo == tb.primo and ta.esclusa == tb.esclusa
        np.testing.assert_array_equal(ta.freq, tb.freq)
        np.testing.assert_array_equal(ta.amp, tb.amp)
    np.testing.assert_allclose(b.rumore[0], a.rumore[0])
    assert [round(e.tempo, 5) for e in b.eventi] == [round(e.tempo, 5) for e in a.eventi]
    assert len(b.eventi) == 5
    assert len(b.pause) == len(a.pause)
