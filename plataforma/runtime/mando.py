#!/usr/bin/env python3
"""Pone el mando actual (ss_input.py, ss_natural.inc) en un runtime ya preparado.

  mando.py <runtime-...>/src/hle/os/tuna_ss_<id>.cpp [-o <salida.cpp>]

preparar.sh copia el mando dentro del runtime una sola vez. Sin este paso, los
cambios del mando no llegaban al ejecutable. Solo escribe si algo cambia.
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


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("fuente")
    a.add_argument("-o", "--salida")
    a = a.parse_args()
    raiz = os.path.dirname(a.fuente)
    try:
        with open(a.fuente, encoding="utf-8") as f:
            texto = f.read()
        with open(os.path.join(raiz, "..", "..", "..", "include", "tuna_ss_input.h"), encoding="utf-8") as f:
            nuevo = cambiar(texto, f.read())
    except (OSError, ValueError) as e:
        print("mando:", e, file=sys.stderr)
        return 1
    destino = a.salida or a.fuente
    if nuevo != texto or destino != a.fuente:
        with open(destino + ".tmp", "w", encoding="utf-8", newline="\n") as f:
            f.write(nuevo)
        os.replace(destino + ".tmp", destino)
    print("mando:", "actualizado" if nuevo != texto else "al día")
    return 0


if __name__ == "__main__":
    sys.exit(main())
