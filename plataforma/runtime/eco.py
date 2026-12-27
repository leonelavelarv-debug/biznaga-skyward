#!/usr/bin/env python3
"""Pone el eco por tandas (biznaga/include/tuna_eco.h) en ax_effects.cpp.

  eco.py <ax_effects.cpp> [-o <salida.cpp>]

Se puede correr las veces que haga falta; solo escribe si algo cambia.
"""
import argparse
import os
import sys

LAZO = ("    for (uint32_t sample = 0; sample < kSamplesPerFrame; ++sample) {\n"
        "        const uint32_t preDelayOffset = index[kRingPreDelay] * 4u;\n")
INCLUYE = '#include "runtime_log.h"\n'


def cambiar(texto):
    if "tuna_eco.h" in texto:
        return texto
    if texto.count(LAZO) != 1 or texto.count(INCLUYE) != 1:
        raise ValueError("ax_effects.cpp cambió")
    texto = texto.replace(INCLUYE, INCLUYE + '#include "tuna_eco.h"\n')
    return texto.replace(LAZO, "    if (!tuna_eco::render(frame, index))\n" + LAZO)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("fuente")
    a.add_argument("-o", "--salida")
    a = a.parse_args()
    with open(a.fuente, encoding="utf-8") as f:
        texto = f.read()
    try:
        nuevo = cambiar(texto)
    except ValueError as e:
        print("eco:", e, file=sys.stderr)
        return 1
    destino = a.salida or a.fuente
    if nuevo != texto or destino != a.fuente:
        with open(destino + ".tmp", "w", encoding="utf-8", newline="\n") as f:
            f.write(nuevo)
        os.replace(destino + ".tmp", destino)
    print("eco: por tandas")
    return 0


if __name__ == "__main__":
    sys.exit(main())
