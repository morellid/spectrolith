"""Inviluppo di energia, attacchi, accenti e pause."""

from __future__ import annotations

from dataclasses import dataclass

import numpy as np
import numpy.typing as npt

from .sdif import Evento, Pausa

F64 = npt.NDArray[np.float64]


@dataclass
class OpzioniEventi:
    salita_db: float = 12.0
    soglia_db: float = -40.0
    distanza_ms: float = 50.0
    coda_db: float = 30.0
    pausa_db: float = -40.0
    pausa_minima_ms: float = 200.0


def inviluppo_rms(x: F64, sr: float, finestra_s: float, passo_s: float) -> F64:
    """RMS su finestre rettangolari centrate, un valore ogni ``passo_s``."""
    passo = max(1, int(round(passo_s * sr)))
    meta = max(1, int(round(finestra_s * sr / 2)))
    quad = np.concatenate([[0.0], np.cumsum(x * x)])
    centri = np.arange(0, len(x), passo)
    a = np.clip(centri - meta, 0, len(x))
    b = np.clip(centri + meta, 0, len(x))
    valori: F64 = np.sqrt(np.maximum(quad[b] - quad[a], 0.0) / np.maximum(b - a, 1))
    return valori


def trova_eventi(x: F64, sr: float, op: OpzioniEventi, scostamento: float = 0.0) -> list[Evento]:
    """Attacchi come salite rapide dell'energia, con accento e durata della coda."""
    passo = 1e-3
    env = inviluppo_rms(x, sr, 2e-3, passo)
    if len(env) == 0 or float(np.max(env)) <= 0.0:
        return []
    db = 20.0 * np.log10(np.maximum(env, 1e-12))
    massimo = float(np.max(env))
    soglia = massimo * 10.0 ** (op.soglia_db / 20.0)
    ritardo = 5
    salita = np.full(len(db), -np.inf)
    for i in range(ritardo, len(db)):
        salita[i] = db[i] - float(np.min(db[i - ritardo : i]))
    distanza = max(1, int(round(op.distanza_ms * 1e-3 / passo)))
    inizi: list[int] = []
    i = 0
    while i < len(db):
        if salita[i] >= op.salita_db and env[i] >= soglia * 0.5:
            inizi.append(i)
            i += distanza
        else:
            i += 1
    picchi: list[int] = []
    for k, i0 in enumerate(inizi):
        fine = min(len(env), i0 + 30, inizi[k + 1] if k + 1 < len(inizi) else len(env))
        picchi.append(i0 + int(np.argmax(env[i0:fine])))
    accento_max = max((float(env[p]) for p in picchi), default=1.0)
    eventi: list[Evento] = []
    for k, (i0, p) in enumerate(zip(inizi, picchi)):
        if env[p] < soglia:
            continue
        # Attacco: primo superamento del 50% del picco dopo l'ultimo minimo.
        a = max(0, i0 - ritardo)
        sopra = np.nonzero(env[a : p + 1] >= 0.5 * env[p])[0]
        j = a + (int(sopra[0]) if len(sopra) else 0)
        t_inizio = float(j)
        if j > 0 and env[j] > env[j - 1]:
            # Interpolazione lineare del superamento del 50% fra due campioni dell'inviluppo.
            t_inizio = j - 1 + float((0.5 * env[p] - env[j - 1]) / (env[j] - env[j - 1]))
        limite = inizi[k + 1] if k + 1 < len(inizi) else len(env)
        livello = env[p] * 10.0 ** (-op.coda_db / 20.0)
        sotto = np.nonzero(env[p:limite] < livello)[0]
        fine = p + (int(sotto[0]) if len(sotto) else limite - p)
        eventi.append(
            Evento(
                tempo=scostamento + t_inizio * passo,
                accento=float(env[p]) / accento_max,
                coda=(fine - p) * passo,
                attacco=(p - t_inizio) * passo,
            )
        )
    return eventi


def trova_pause(x: F64, sr: float, op: OpzioniEventi, scostamento: float = 0.0) -> list[Pausa]:
    """Tratti in cui l'energia resta sotto la soglia per almeno ``pausa_minima_ms``."""
    passo = 10e-3
    env = inviluppo_rms(x, sr, 50e-3, passo)
    if len(env) == 0 or float(np.max(env)) <= 0.0:
        return []
    sotto = env < float(np.max(env)) * 10.0 ** (op.pausa_db / 20.0)
    pause: list[Pausa] = []
    i = 0
    while i < len(sotto):
        if sotto[i]:
            j = i
            while j < len(sotto) and sotto[j]:
                j += 1
            if (j - i) * passo >= op.pausa_minima_ms * 1e-3:
                pause.append(Pausa(scostamento + i * passo, scostamento + j * passo))
            i = j
        else:
            i += 1
    return pause
