"""Riga di comando: ``spectrolith analizza``, ``spectrolith info``, ``spectrolith grafico``, ``spectrolith confronta``."""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

import numpy as np
import soundfile as sf

from . import sdif
from .analisi import CANALI, SEMILOBO, Opzioni, analizza_file
from .eventi import OpzioniEventi
from .grafico import disegna


def _parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(prog="spectrolith", description="Analizzatore offline di Spectrolith.")
    sub = p.add_subparsers(dest="comando", required=True)

    a = sub.add_parser("analizza", help="analizza un WAV e scrive un file .sdif")
    a.add_argument("sorgente", type=Path)
    a.add_argument("-o", "--uscita", type=Path, help="file .sdif (predefinito: accanto alla sorgente)")
    a.add_argument("--canale", choices=CANALI, default="auto",
                   help="auto, L, R, somma o LR (due canali analizzati separatamente)")
    a.add_argument("--inizio", type=float, default=0.0, help="secondi dall'inizio del file")
    a.add_argument("--fine", type=float, default=None, help="secondi dall'inizio del file")
    a.add_argument("--banda", type=float, nargs=2, metavar=("MIN_HZ", "MAX_HZ"), default=(20.0, 20000.0))
    a.add_argument("--finestra-ms", type=float, default=85.0,
                   help="più lunga separa toni vicini, più corta segue meglio i movimenti rapidi")
    a.add_argument("--passo-ms", type=float, default=None, help="predefinito: un quarto della finestra")
    a.add_argument("--tipo-finestra", choices=sorted(SEMILOBO), default="blackmanharris")
    a.add_argument("--zero-padding", type=int, default=2)
    a.add_argument("--soglia-db", type=float, default=-80.0, help="ampiezza minima assoluta, dBFS")
    a.add_argument("--dinamica-db", type=float, default=60.0, help="dB sotto il picco più forte del frame")
    a.add_argument("--separazione-hz", type=float, default=0.0, help="distanza minima fra picchi simultanei")
    a.add_argument("--tolleranza-cent", type=float, default=50.0, help="salto massimo fra frame successivi")
    a.add_argument("--durata-minima-ms", type=float, default=50.0)
    a.add_argument("--capacita", type=int, default=128, help="parziali simultanei per canale")
    a.add_argument("--riferimento-hz", type=float, default=0.0, help="riferimento musicale del materiale")
    a.add_argument("--bande-per-ottava", type=int, default=3)
    a.add_argument("--eventi-salita-db", type=float, default=12.0)
    a.add_argument("--eventi-soglia-db", type=float, default=-40.0)
    a.add_argument("--eventi-distanza-ms", type=float, default=50.0)
    a.add_argument("--eventi-coda-db", type=float, default=30.0)
    a.add_argument("--pausa-db", type=float, default=-40.0)
    a.add_argument("--pausa-minima-ms", type=float, default=200.0)
    a.add_argument("--png", action="store_true", help="salva anche il grafico delle traiettorie")

    i = sub.add_parser("info", help="riassume un file .sdif")
    i.add_argument("analisi", type=Path)

    g = sub.add_parser("grafico", help="disegna le traiettorie di un file .sdif")
    g.add_argument("analisi", type=Path)
    g.add_argument("-o", "--uscita", type=Path)

    c = sub.add_parser("confronta", help="prepara un ascolto A/B a volume RMS comparabile")
    c.add_argument("sorgente", type=Path)
    c.add_argument("risintesi", type=Path)
    c.add_argument("-o", "--uscita", type=Path, required=True)
    c.add_argument("--inizio", type=float, default=0.0, help="inizio nella sorgente, secondi")
    c.add_argument("--fine", type=float, default=None, help="fine nella sorgente, secondi")
    c.add_argument("--pausa", type=float, default=1.0, help="silenzio fra A e B, secondi")
    return p


def _analizza(args: argparse.Namespace) -> int:
    op = Opzioni(
        canale=args.canale,
        inizio=args.inizio,
        fine=args.fine,
        banda_min=args.banda[0],
        banda_max=args.banda[1],
        finestra_ms=args.finestra_ms,
        passo_ms=args.passo_ms,
        tipo_finestra=args.tipo_finestra,
        zero_padding=args.zero_padding,
        soglia_db=args.soglia_db,
        dinamica_db=args.dinamica_db,
        separazione_hz=args.separazione_hz,
        tolleranza_cent=args.tolleranza_cent,
        durata_minima_ms=args.durata_minima_ms,
        capacita=args.capacita,
        riferimento_hz=args.riferimento_hz,
        bande_per_ottava=args.bande_per_ottava,
        eventi=OpzioniEventi(
            salita_db=args.eventi_salita_db,
            soglia_db=args.eventi_soglia_db,
            distanza_ms=args.eventi_distanza_ms,
            coda_db=args.eventi_coda_db,
            pausa_db=args.pausa_db,
            pausa_minima_ms=args.pausa_minima_ms,
        ),
    )
    risultato = analizza_file(args.sorgente, op)
    uscita: Path = args.uscita or args.sorgente.with_suffix(".sdif")
    sdif.scrivi(risultato, uscita)
    print(f"scritto {uscita}")
    _stampa_info(risultato)
    if args.png:
        png = uscita.with_suffix(".png")
        disegna(risultato, png, args.sorgente.name)
        print(f"scritto {png}")
    return 0


def _stampa_info(a: sdif.Analisi) -> None:
    inclusi = [tr for tr in a.tracce if not tr.esclusa]
    esclusi = [tr for tr in a.tracce if tr.esclusa]
    print(f"canale {a.meta.get('canale')}, {a.canali} flusso/i, {a.n_frame} frame ogni {a.passo * 1000:.2f} ms")
    print(f"intervallo {a.t0:.3f}-{a.tempo_frame(a.n_frame - 1):.3f} s dall'inizio del file")
    print(f"parziali {len(inclusi)}, esclusi per capacità {len(esclusi)}")
    if inclusi:
        forti = sorted(inclusi, key=lambda t: -float(np.sum(t.amp.astype(np.float64) ** 2)))[:8]
        descr = ", ".join(f"{float(np.median(t.freq)):.1f}" for t in forti)
        print(f"parziali più energetici (Hz mediani): {descr}")
    print(f"bande di rumore {len(a.bande)}, eventi {len(a.eventi)}, pause {len(a.pause)}")
    if len(a.eventi) >= 2:
        passi = np.diff([e.tempo for e in a.eventi])
        print(f"passo mediano fra eventi {float(np.median(passi)) * 1000:.1f} ms")


def _confronta(args: argparse.Namespace) -> int:
    x, sr = sf.read(str(args.sorgente), dtype="float64", always_2d=True)
    y, sr_y = sf.read(str(args.risintesi), dtype="float64", always_2d=True)
    if sr != sr_y:
        print(f"frequenze di campionamento diverse: {sr} e {sr_y}. Ricampionare prima del confronto.",
              file=sys.stderr)
        return 2
    i0 = int(round(args.inizio * sr))
    i1 = len(x) if args.fine is None else int(round(args.fine * sr))
    a = x[i0:i1]
    canali = max(a.shape[1], y.shape[1])
    a = np.repeat(a, canali // a.shape[1], axis=1) if a.shape[1] < canali else a
    y = np.repeat(y, canali // y.shape[1], axis=1) if y.shape[1] < canali else y
    rms_a = math.sqrt(float(np.mean(a * a)))
    rms_b = math.sqrt(float(np.mean(y * y)))
    if rms_a == 0 or rms_b == 0:
        print("uno dei due segnali è silenzioso", file=sys.stderr)
        return 2
    obiettivo = min(rms_a, rms_b)
    a = a * (obiettivo / rms_a)
    b = y * (obiettivo / rms_b)
    picco = max(float(np.max(np.abs(a))), float(np.max(np.abs(b))))
    if picco > 0.98:
        a, b = a * (0.98 / picco), b * (0.98 / picco)
    pausa = np.zeros((int(args.pausa * sr), canali))
    sf.write(str(args.uscita), np.concatenate([a, pausa, b]), int(sr), subtype="PCM_24")
    print(f"A = sorgente {i0 / sr:.3f}-{i1 / sr:.3f} s, RMS {20 * math.log10(rms_a):.1f} dBFS")
    print(f"B = risintesi, RMS {20 * math.log10(rms_b):.1f} dBFS")
    print(f"entrambi portati a {20 * math.log10(obiettivo):.1f} dBFS RMS, B inizia a {len(a) / sr + args.pausa:.3f} s")
    return 0


def main(argv: list[str] | None = None) -> int:
    args = _parser().parse_args(argv)
    if args.comando == "analizza":
        return _analizza(args)
    if args.comando == "info":
        _stampa_info(sdif.leggi(args.analisi))
        return 0
    if args.comando == "grafico":
        a = sdif.leggi(args.analisi)
        uscita = args.uscita or args.analisi.with_suffix(".png")
        disegna(a, uscita, args.analisi.name)
        print(f"scritto {uscita}")
        return 0
    if args.comando == "confronta":
        return _confronta(args)
    return 1


if __name__ == "__main__":
    sys.exit(main())
