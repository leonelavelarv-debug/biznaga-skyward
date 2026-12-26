#!/usr/bin/env python3
"""Direcciones de los efectos de pantalla en TU disco -> efectos.txt

  efectos.py config/SOUP01/symbols.txt -o salida/efectos.txt

Solo nombres y direcciones; Biznaga los comprueba contra la RAM del juego
antes de tocar nada.
"""
import argparse
import re
import sys

FUNCS = {
    "nada": "internalResetForDraw__Q23EGG12DrawPathBaseFv",
    "dof_preparar": "internalResetForDraw__Q23EGG11DrawPathDOFFv",
    "dof_dibujar": "internalDraw__Q23EGG11DrawPathDOFFUs",
    "bloom_preparar": "internalResetForDraw__Q23EGG13DrawPathBloomFv",
    "bloom_dibujar": "internalDraw__Q23EGG13DrawPathBloomFUs",
}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("simbolos")
    ap.add_argument("-o", "--salida", required=True)
    a = ap.parse_args()
    hay = {}
    with open(a.simbolos, encoding="utf-8") as fh:
        for linea in fh:
            m = re.match(r"(\S+) = \.\w+:0x([0-9A-Fa-f]{8});", linea)
            if m:
                hay[m[1]] = m[2].upper()
    faltan = [n for n in FUNCS.values() if n not in hay]
    if FUNCS["nada"] not in hay or len(faltan) > 2:
        sys.exit("efectos.py: no encontré %s en %s" % (", ".join(faltan), a.simbolos))
    with open(a.salida, "w", encoding="utf-8", newline="\n") as fh:
        for corto, largo in FUNCS.items():
            if largo in hay:
                fh.write("%s %s\n" % (corto, hay[largo]))
    print("efectos: %d direcciones en %s" % (len(FUNCS) - len(faltan), a.salida))


if __name__ == "__main__":
    main()
