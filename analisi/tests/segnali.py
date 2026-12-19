"""Segnali sintetici per i test. Non usano il codice dell'analizzatore."""

from __future__ import annotations

import numpy as np
import numpy.typing as npt

F64 = npt.NDArray[np.float64]
SR = 48000


def glissando(f0: float, f1: float, durata: float, ampiezza: float = 0.3, sr: int = SR) -> F64:
    """Banda che sale con velocità costante in cent da ``f0`` a ``f1``."""
    t = np.arange(int(round(durata * sr))) / sr
    f = f0 * (f1 / f0) ** (t / durata)
    return ampiezza * np.sin(2 * np.pi * np.cumsum(f) / sr)


def frequenza_glissando(f0: float, f1: float, durata: float, t: F64) -> F64:
    return np.asarray(f0 * (f1 / f0) ** (np.clip(t, 0, durata) / durata), dtype=np.float64)


def toni(frequenze: list[float], durata: float, ampiezza: float = 0.2, sr: int = SR) -> F64:
    t = np.arange(int(round(durata * sr))) / sr
    x = np.zeros_like(t)
    for f in frequenze:
        x += ampiezza * np.sin(2 * np.pi * f * t)
    return x


def impulsi(
    n: int, passo: float, tau: float, freq: float = 2000.0, inizio: float = 0.05, sr: int = SR
) -> F64:
    """``n`` colpi: sinusoidi smorzate con costante di tempo ``tau`` (s)."""
    lunghezza = int(round((inizio + (n - 1) * passo + 12 * tau + 0.5) * sr))
    x = np.zeros(lunghezza)
    m = np.arange(int(12 * tau * sr))
    colpo = 0.5 * np.exp(-m / sr / tau) * np.sin(2 * np.pi * freq * m / sr)
    for k in range(n):
        i = int(round((inizio + k * passo) * sr))
        x[i : i + len(colpo)] += colpo
    return x
