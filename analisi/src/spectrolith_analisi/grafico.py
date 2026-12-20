"""Traiettorie nel piano tempo-frequenza."""

from __future__ import annotations

from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib.collections import LineCollection  # noqa: E402

from .sdif import Analisi  # noqa: E402


def disegna(analisi: Analisi, percorso: Path, titolo: str = "") -> None:
    """Salva un PNG: parziali colorati per livello, esclusi in grigio, eventi in rosso."""
    fig, (ax, ax_e) = plt.subplots(
        2, 1, figsize=(12, 7), sharex=True, gridspec_kw={"height_ratios": [4, 1]}
    )
    tutte = [tr for tr in analisi.tracce if len(tr.freq) > 1]
    picco = max((float(np.max(tr.amp)) for tr in tutte), default=1.0)
    for esclusa in (True, False):
        segmenti: list[np.ndarray] = []
        colori: list[float] = []
        for tr in tutte:
            if tr.esclusa != esclusa:
                continue
            t = analisi.t0 + (tr.primo + np.arange(len(tr.freq))) * analisi.passo
            punti = np.column_stack([t, tr.freq])
            segmenti.extend(np.stack([punti[:-1], punti[1:]], axis=1))
            db = 20 * np.log10(np.maximum(tr.amp[:-1], 1e-9) / picco)
            colori.extend(np.clip((db + 60) / 60, 0, 1))
        if not segmenti:
            continue
        if esclusa:
            lc = LineCollection(segmenti, colors="0.75", linewidths=0.6, label="esclusi per capacità")
        else:
            lc = LineCollection(segmenti, cmap="viridis", linewidths=0.9)
            lc.set_array(np.array(colori))
        ax.add_collection(lc)
    ax.set_yscale("log")
    if tutte:
        fmin = min(float(np.min(tr.freq)) for tr in tutte)
        fmax = max(float(np.max(tr.freq)) for tr in tutte)
        ax.set_ylim(fmin / 1.1, fmax * 1.1)
    ax.set_xlim(analisi.t0, analisi.tempo_frame(analisi.n_frame - 1))
    for ev in analisi.eventi:
        ax_e.axvline(ev.tempo, color="tab:red", linewidth=0.6, alpha=0.4 + 0.6 * ev.accento)
    for pa in analisi.pause:
        ax_e.axvspan(pa.inizio, pa.fine, color="0.85")
    t_frame = analisi.t0 + np.arange(analisi.n_frame) * analisi.passo
    for c, e in enumerate(analisi.energia):
        ax_e.plot(t_frame, 20 * np.log10(np.maximum(e, 1e-9)), linewidth=0.8, label=f"energia canale {c}")
    ax.set_ylabel("Hz")
    ax_e.set_ylabel("dBFS")
    ax_e.set_xlabel("secondi dall'inizio del file sorgente")
    n_inclusi = sum(1 for tr in analisi.tracce if not tr.esclusa)
    n_esclusi = len(analisi.tracce) - n_inclusi
    ax.set_title(
        f"{titolo} - {n_inclusi} parziali, {n_esclusi} esclusi, "
        f"{len(analisi.eventi)} eventi, {len(analisi.pause)} pause"
    )
    fig.tight_layout()
    fig.savefig(str(percorso), dpi=120)
    plt.close(fig)
