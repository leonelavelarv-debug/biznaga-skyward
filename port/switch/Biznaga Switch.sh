#!/bin/bash
# Biznaga Skyward con los controles de Switch HD y la cámara libre, para jugar. Va aparte de
# la instalación normal, con su propia copia de la partida.
exec bash "$(cd "$(dirname "$0")" && pwd)/biznagaskyward-switch/jugar.sh"
