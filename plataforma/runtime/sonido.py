#!/usr/bin/env python3
"""Mide en ax_mix.cpp cuánto espera el juego a la mezcla del sonido (biznaga/include/tuna_sonido.h).

  sonido.py <ax_mix.cpp> [-o <salida.cpp>]

Se puede correr las veces que haga falta; solo escribe si algo cambia.
"""
import argparse
import os
import re
import sys

ESPERA = re.compile(r"(    void JoinMix\(\) \{\n)(        if \(m_mixThread\.joinable\(\)\) \{\n)")
INCLUYE = re.compile(r'^#include <condition_variable>\n', re.M)


def cambiar(texto):
    if "tuna_sonido.h" in texto:
        return texto
    if len(ESPERA.findall(texto)) != 1 or len(INCLUYE.findall(texto)) != 1:
        raise ValueError("ax_mix.cpp cambió")
    texto = INCLUYE.sub(lambda m: m[0] + '#include "tuna_sonido.h"\n', texto)
    # Solo cuando la mezcla sigue en marcha: mirar el reloj en las demás sería gastar por nada.
    return ESPERA.sub(lambda m: m[1] + m[2] + "            std::optional<tuna_sonido::Espera> espera;\n            if (MixBusy()) espera.emplace();\n", texto)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("fuente")
    a.add_argument("-o", "--salida")
    a = a.parse_args()
    try:
        with open(a.fuente, encoding="utf-8") as f:
            texto = f.read()
        nuevo = cambiar(texto)
    except (OSError, ValueError) as e:
        print("sonido:", e, file=sys.stderr)
        return 1
    if "#include <optional>" not in nuevo:
        nuevo = nuevo.replace('#include "tuna_sonido.h"\n', '#include "tuna_sonido.h"\n#include <optional>\n', 1)
    destino = a.salida or a.fuente
    if nuevo != texto or destino != a.fuente:
        with open(destino + ".tmp", "w", encoding="utf-8", newline="\n") as f:
            f.write(nuevo)
        os.replace(destino + ".tmp", destino)
    print("sonido: se mide la espera")
    return 0


if __name__ == "__main__":
    sys.exit(main())
