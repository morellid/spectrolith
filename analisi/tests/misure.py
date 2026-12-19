"""Misure indipendenti sui render: non usano il codice dell'analizzatore o del motore."""

from __future__ import annotations

import numpy as np
import numpy.typing as npt

F64 = npt.NDArray[np.float64]


def frequenza_picco(x: F64, sr: float, t: float, finestra: float = 0.1, fmin: float = 20.0, fmax: float = 20000.0) -> float:
    """Frequenza del picco più forte attorno al tempo ``t``, con interpolazione parabolica."""
    n = int(finestra * sr)
    i = int(t * sr) - n // 2
    seg = x[max(0, i) : max(0, i) + n]
    if len(seg) < n:
        seg = np.pad(seg, (0, n - len(seg)))
    nfft = 1 << int(np.ceil(np.log2(n * 8)))
    mag = np.abs(np.fft.rfft(seg * np.hanning(n), nfft))
    k0, k1 = int(fmin * nfft / sr), int(fmax * nfft / sr)
    k = k0 + int(np.argmax(mag[k0:k1]))
    a, b, c = np.log(mag[k - 1 : k + 2] + 1e-30)
    p = 0.5 * (a - c) / (a - 2 * b + c)
    return float((k + p) * sr / nfft)


def livello_db(x: F64, sr: float, freq: float, t0: float, t1: float, larghezza: float = 3.0) -> float:
    """Ampiezza in dBFS della componente a ``freq`` Hz nell'intervallo, da una FFT Hann."""
    seg = x[int(t0 * sr) : int(t1 * sr)]
    n = len(seg)
    w = np.hanning(n)
    spettro = np.abs(np.fft.rfft(seg * w)) * 2 / np.sum(w)
    f = np.fft.rfftfreq(n, 1 / sr)
    zona = (f > freq - larghezza) & (f < freq + larghezza)
    return float(20 * np.log10(np.max(spettro[zona]) + 1e-12))


def inviluppo(x: F64, sr: float, passo: float = 1e-3, finestra: float = 2e-3) -> F64:
    q = np.concatenate([[0.0], np.cumsum(x * x)])
    c = np.arange(0, len(x), int(passo * sr))
    h = int(finestra * sr / 2)
    a, b = np.clip(c - h, 0, len(x)), np.clip(c + h, 0, len(x))
    return np.asarray(np.sqrt(np.maximum(q[b] - q[a], 0) / np.maximum(b - a, 1)), dtype=np.float64)


def attacchi(x: F64, sr: float, soglia_rel: float = 0.25, riarmo_rel: float = 0.08, distanza: float = 0.08) -> list[float]:
    """Tempi (s) in cui l'inviluppo supera ``soglia_rel`` del massimo.

    Isteresi: dopo un attacco il rilevatore si riarma solo quando l'inviluppo
    scende sotto ``riarmo_rel`` del massimo, così le piccole oscillazioni di una
    coda vicino alla soglia non contano come nuovi colpi.
    """
    env = inviluppo(x, sr)
    picco = float(np.max(env))
    s, riarmo = soglia_rel * picco, riarmo_rel * picco
    tempi: list[float] = []
    armato = env[0] < riarmo
    ultimo = -1e9
    for i in range(1, len(env)):
        if not armato and env[i] < riarmo:
            armato = True
        if armato and env[i] >= s > env[i - 1] and i * 1e-3 - ultimo >= distanza:
            frazione = (s - env[i - 1]) / (env[i] - env[i - 1])
            tempi.append((i - 1 + frazione) * 1e-3)
            ultimo = i * 1e-3
            armato = False
    return tempi


def durata_coda(x: F64, sr: float, inizio: float, fine: float, db: float = 30.0) -> float:
    """Secondi dal picco dell'inviluppo fino a ``db`` sotto il picco, fra ``inizio`` e ``fine``."""
    env = inviluppo(x, sr)
    a, b = int(inizio * 1e3), int(fine * 1e3)
    seg = env[a:b]
    p = int(np.argmax(seg))
    sotto = np.nonzero(seg[p:] < seg[p] * 10 ** (-db / 20))[0]
    return float(sotto[0]) * 1e-3 if len(sotto) else float(len(seg) - p) * 1e-3
