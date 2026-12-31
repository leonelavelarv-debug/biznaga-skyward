#!/usr/bin/env python3
"""Corrige qué módulo es la pantalla de elegir partida en un runtime ya preparado.

  selector.py <runtime-...>/src/hle/os/tuna_rel_<id>.inc [-o <salida.inc>]

En el disco el módulo se llama d_lyt_file_selectNP; hasta la 0.2.20 se buscaba sin NP y no se
encontraba, así que en esa pantalla el stick derecho movía la espada en vez del puntero. El
nombre y el número de cada módulo ya están en el archivo: no hay que preparar ni traducir nada.
Solo escribe si algo cambia. Con -o el runtime no se toca.
"""
import argparse
import os
import re
import sys

NOMBRES = ("d_lyt_file_select", "d_lyt_file_selectnp")
FIJADO = re.compile(r"^constexpr uint32_t kFileSelectId = (\d+)u;$", re.M)
MODULO = re.compile(r"^    \{(\d+)u,.*\}, // (\S+)$", re.M)


def es_selector(nombre):
    return nombre.lower() in NOMBRES


def cambiar(texto):
    if len(FIJADO.findall(texto)) != 1:
        raise ValueError("tuna_rel cambió: no encuentro kFileSelectId")
    ids = [i for i, nombre in MODULO.findall(texto) if es_selector(nombre)]
    if len(ids) != 1:
        raise ValueError("%d módulos parecen la pantalla de elegir partida" % len(ids))
    return FIJADO.sub("constexpr uint32_t kFileSelectId = %su;" % ids[0], texto), ids[0]


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("inc")
    a.add_argument("-o", "--salida")
    a = a.parse_args()
    try:
        with open(a.inc, encoding="utf-8") as f:
            texto = f.read()
        nuevo, num = cambiar(texto)
    except (OSError, ValueError) as e:
        print("selector:", e, file=sys.stderr)
        return 1
    destino = a.salida or a.inc
    if a.salida or nuevo != texto:
        with open(destino + ".tmp", "w", encoding="utf-8", newline="\n") as f:
            f.write(nuevo)
        os.replace(destino + ".tmp", destino)
    print("selector de partida: módulo %s, %s" % (num, "ya estaba" if nuevo == texto else "corregido"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
