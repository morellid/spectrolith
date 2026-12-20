"""Accesso a `risintesi-render` dai test: render e analizzatore C++."""

from __future__ import annotations

import os
import subprocess
import sys
from pathlib import Path

import pytest

from risintesi_analisi import sdif
from risintesi_analisi.analisi import Opzioni

RADICE = Path(__file__).resolve().parents[2]


def render_bin() -> Path:
    da_ambiente = os.environ.get("RISINTESI_RENDER")
    candidati = [Path(da_ambiente)] if da_ambiente else []
    nome = "risintesi-render.exe" if sys.platform == "win32" else "risintesi-render"
    candidati += [
        RADICE / "build" / "render" / nome,
        RADICE / "build" / "render" / "Release" / nome,
    ]
    for c in candidati:
        if c.is_file():
            return c
    pytest.fail(
        "risintesi-render non trovato: compilare con "
        "`cmake -S risintesi -B risintesi/build && cmake --build risintesi/build` "
        "oppure indicare il percorso in RISINTESI_RENDER"
    )


def cli(*argomenti: str | Path) -> subprocess.CompletedProcess[str]:
    # Messaggi e rapporti in italiano, come le attese dei test; l'inglese è provato a parte.
    ambiente = {**os.environ, "RISINTESI_LINGUA": "it"}
    r = subprocess.run(
        [str(render_bin()), *map(str, argomenti)], capture_output=True, text=True, encoding="utf-8", env=ambiente
    )
    assert r.returncode == 0, f"risintesi-render {argomenti[0]} fallito:\n{r.stdout}\n{r.stderr}"
    return r


def argomenti_cli(op: Opzioni) -> list[str]:
    """Le stesse opzioni come argomenti di `analizza`, valide per entrambe le CLI."""
    a = [
        "--canale", op.canale,
        "--inizio", repr(op.inizio),
        "--banda", repr(op.banda_min), repr(op.banda_max),
        "--finestra-ms", repr(op.finestra_ms),
        "--tipo-finestra", op.tipo_finestra,
        "--zero-padding", str(op.zero_padding),
        "--soglia-db", repr(op.soglia_db),
        "--dinamica-db", repr(op.dinamica_db),
        "--separazione-hz", repr(op.separazione_hz),
        "--tolleranza-cent", repr(op.tolleranza_cent),
        "--durata-minima-ms", repr(op.durata_minima_ms),
        "--capacita", str(op.capacita),
        "--riferimento-hz", repr(op.riferimento_hz),
        "--bande-per-ottava", str(op.bande_per_ottava),
        "--eventi-salita-db", repr(op.eventi.salita_db),
        "--eventi-soglia-db", repr(op.eventi.soglia_db),
        "--eventi-distanza-ms", repr(op.eventi.distanza_ms),
        "--eventi-coda-db", repr(op.eventi.coda_db),
        "--pausa-db", repr(op.eventi.pausa_db),
        "--pausa-minima-ms", repr(op.eventi.pausa_minima_ms),
    ]
    if op.fine is not None:
        a += ["--fine", repr(op.fine)]
    if op.passo_ms:
        a += ["--passo-ms", repr(op.passo_ms)]
    return a


def analizza_cpp(sorgente: Path, op: Opzioni, uscita: Path) -> sdif.Analisi:
    """Analizza con `risintesi-render analizza`, scrive `uscita` e la rilegge."""
    cli("analizza", sorgente, "-o", uscita, *argomenti_cli(op))
    return sdif.leggi(uscita)
