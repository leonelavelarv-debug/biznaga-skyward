#!/usr/bin/env python3
"""Pone el mando actual (ss_input.py, ss_natural.inc) en un runtime ya preparado.

  mando.py <runtime-...>/src/hle/os/tuna_ss_<id>.cpp [-o <salida.cpp> --pad <pad.cpp>]

preparar.sh copia el mando dentro del runtime una sola vez. Sin este paso, los
cambios del mando no llegaban al ejecutable. Son dos piezas: el Wii Remote virtual
(tuna_ss_<id>.cpp) y la captura de SDL (hle/input/pad.cpp). O se ponen las dos o
ninguna. Solo escribe si algo cambia. Con -o y --pad el runtime no se toca.
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ss_input  # noqa: E402

RAYA = "// " + "-" * 75 + "\n"
INICIO = RAYA + "// Wii Remote virtual: "
FIN = RAYA + "// rels.arc a la NAND"
DEFINE = re.compile(r"^(?:\[\[maybe_unused\]\] )?[\w:]+[ *&]+(\w+)\([^;]*\{", re.M)


def cambiar(texto, encabezado):
    if texto.count(INICIO) != 1 or texto.count(FIN) != 1 or INICIO not in ss_input.CPP:
        raise ValueError("tuna_ss cambió: no encuentro el mando")
    if encabezado != ss_input.HEADER:
        raise ValueError("tuna_ss_input.h es de otra versión")
    a, z = texto.index(INICIO), texto.index(FIN)
    if a > z:
        raise ValueError("tuna_ss cambió de orden")
    viejo, cola = texto[a:z], texto[z:]
    nuevo = ss_input.CPP[ss_input.CPP.index(INICIO):]
    hay = set(DEFINE.findall(nuevo))
    faltan = sorted(n for n in set(DEFINE.findall(viejo)) - hay if re.search(r"\b%s\(" % n, cola))
    if faltan:
        raise ValueError("faltan funciones que usa el runtime: " + ", ".join(faltan))
    return texto[:a] + nuevo + ("" if nuevo.endswith("\n\n") else "\n") + cola


PAD_INICIO = ss_input.PAD_CAPTURE.lstrip("\n").split("\n", 1)[0] + "\n"
PAD_COLA = ss_input.PAD_ACCESSOR.lstrip("\n").split("\n", 1)[0] + "\n"


def cambiar_pad(texto):
    """La captura entre su primera línea y el hilo principal, y el acceso del final."""
    fin = ss_input.MAIN_RX.search(texto)
    if texto.count(PAD_INICIO) != 1 or texto.count(PAD_COLA) != 1 or not fin or "SSEventLocked(ev);" not in texto:
        raise ValueError("pad.cpp cambió: no encuentro la captura del mando")
    a, z, c = texto.index(PAD_INICIO), fin.start(), texto.index(PAD_COLA)
    if not a < z < c:
        raise ValueError("pad.cpp cambió de orden")
    return texto[:a] + ss_input.PAD_CAPTURE.lstrip("\n") + texto[z:c] + ss_input.PAD_ACCESSOR.lstrip("\n")


def escribir(destino, nuevo, viejo):
    if nuevo == viejo:
        return
    with open(destino + ".tmp", "w", encoding="utf-8", newline="\n") as f:
        f.write(nuevo)
    os.replace(destino + ".tmp", destino)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("fuente")
    a.add_argument("-o", "--salida")
    a.add_argument("--pad", help="dónde dejar pad.cpp cuando se usa -o")
    a = a.parse_args()
    if bool(a.salida) != bool(a.pad):
        print("mando: -o y --pad van juntos", file=sys.stderr)
        return 2
    raiz = os.path.dirname(a.fuente)
    try:
        with open(a.fuente, encoding="utf-8") as f:
            texto = f.read()
        with open(os.path.join(raiz, "..", "..", "..", "include", "tuna_ss_input.h"), encoding="utf-8") as f:
            nuevo = cambiar(texto, f.read())
        pad = os.path.join(raiz, "..", "input", "pad.cpp")
        with open(pad, encoding="utf-8") as f:
            pad_texto = f.read()
        pad_nuevo = cambiar_pad(pad_texto)
    except (OSError, ValueError) as e:
        print("mando:", e, file=sys.stderr)
        return 1
    escribir(a.salida or a.fuente, nuevo, None if a.salida else texto)
    escribir(a.pad or pad, pad_nuevo, None if a.pad else pad_texto)
    print("mando:", "al día" if nuevo == texto and pad_nuevo == pad_texto else "actualizado")
    return 0


if __name__ == "__main__":
    sys.exit(main())
