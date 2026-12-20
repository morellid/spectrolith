"""Rilettura con libsdif (IRCAM), l'implementazione di riferimento di SDIF.

Il test gira se è installato il gruppo ``interop`` (``uv sync --group interop``),
che compila pysdif3 e la sua copia di libsdif. In CI lo esegue il job Linux.
"""

from __future__ import annotations

import ctypes as C
import os
from pathlib import Path

import numpy as np
import pytest

from spectrolith_analisi import sdif
from spectrolith_analisi.analisi import Opzioni, analizza_segnale

from .segnali import SR, impulsi, toni

pysdif = pytest.importorskip("pysdif")


def _libsdif() -> C.CDLL:
    modulo = Path(pysdif.__file__).parent
    (so,) = [p for p in modulo.iterdir() if p.suffix in (".so", ".pyd", ".dylib") or ".so" in p.name]
    lib = C.CDLL(str(so))
    lib.SdifGenInit(None)
    lib.SdifFOpen.restype = C.c_void_p
    lib.SdifFOpen.argtypes = [C.c_char_p, C.c_int]
    for nome in (
        "SdifFReadGeneralHeader", "SdifFReadAllASCIIChunks", "SdifFReadFrameHeader", "SdifFReadMatrixHeader",
        "SdifFReadMatrixData", "SdifFCurrFrameSignature", "SdifFCurrMatrixSignature", "SdifFCurrNbMatrix",
        "SdifFCurrNbRow", "SdifFCurrNbCol", "SdifFCurrID", "SdifFClose", "SdifFCurrMatrixDataPointer", "SdifFCurrTime",
    ):
        getattr(lib, nome).argtypes = [C.c_void_p]
    lib.SdifFGetSignature.argtypes = [C.c_void_p, C.POINTER(C.c_size_t)]
    lib.SdifFGetPos.argtypes = [C.c_void_p, C.POINTER(C.c_long)]
    lib.SdifFCurrTime.restype = C.c_double
    lib.SdifFCurrMatrixDataPointer.restype = C.c_void_p
    lib.SdifFCurrFrameSignature.restype = C.c_uint32
    lib.SdifFCurrMatrixSignature.restype = C.c_uint32
    return lib


def test_libsdif_rilegge_il_file(tmp_path: Path) -> None:
    colpi = impulsi(4, 0.3, 0.05)
    x = colpi + toni([500.0], len(colpi) / SR, ampiezza=0.05)[: len(colpi)]
    a = analizza_segnale(x[:, None], SR, Opzioni(finestra_ms=20, passo_ms=5))
    percorso = tmp_path / "a.sdif"
    sdif.scrivi(a, percorso)

    lib = _libsdif()
    f = lib.SdifFOpen(str(percorso).encode(), 2)
    assert f
    lib.SdifFReadGeneralHeader(f)
    lib.SdifFReadAllASCIIChunks(f)
    conta: dict[str, int] = {}
    righe_trc: dict[float, list[list[float]]] = {}
    tempi_eventi: list[float] = []
    letti = C.c_size_t(0)
    while True:
        lib.SdifFReadFrameHeader(f)
        firma = lib.SdifFCurrFrameSignature(f).to_bytes(4, "big").decode()
        tempo = lib.SdifFCurrTime(f)
        for _ in range(lib.SdifFCurrNbMatrix(f)):
            lib.SdifFReadMatrixHeader(f)
            mfirma = lib.SdifFCurrMatrixSignature(f).to_bytes(4, "big").decode()
            nr, nc = lib.SdifFCurrNbRow(f), lib.SdifFCurrNbCol(f)
            lib.SdifFReadMatrixData(f)
            conta[f"{firma}/{mfirma}"] = conta.get(f"{firma}/{mfirma}", 0) + 1
            if nr and nc and mfirma in ("1TRC", "XEVT"):
                p = C.cast(lib.SdifFCurrMatrixDataPointer(f), C.POINTER(C.c_float))
                righe = [[p[r * nc + c] for c in range(nc)] for r in range(nr)]
                if mfirma == "1TRC" and lib.SdifFCurrID(f) == 0:
                    righe_trc[round(tempo, 6)] = righe
                if mfirma == "XEVT":
                    tempi_eventi.append(righe[0][0])
        pos = C.c_long(0)
        lib.SdifFGetPos(f, C.byref(pos))
        if pos.value >= os.path.getsize(percorso):
            break
        lib.SdifFGetSignature(f, C.byref(letti))
    lib.SdifFClose(f)

    assert conta["1TRC/1TRC"] == a.n_frame
    assert conta["XRES/XNOI"] == a.n_frame and conta["XRES/XENV"] == a.n_frame
    assert conta["XEVT/XEVT"] == len(a.eventi) == 4
    np.testing.assert_allclose(tempi_eventi, [e.tempo for e in a.eventi], atol=1e-6)
    tono = max((t for t in a.tracce if not t.esclusa), key=lambda t: len(t.freq))
    k = len(tono.freq) // 2
    chiave = round(a.tempo_frame(tono.primo + k), 6)
    assert chiave in righe_trc, (chiave, sorted(righe_trc)[:5], len(righe_trc))
    riga = [r for r in righe_trc[chiave] if int(r[0]) == tono.indice][0]
    assert riga[1] == pytest.approx(float(tono.freq[k])) and riga[2] == pytest.approx(float(tono.amp[k]))
