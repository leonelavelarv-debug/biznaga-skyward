#!/bin/bash
# Biznaga Skyward con el código del juego hecho por Pitaya. Va aparte de la instalación normal y
# de «Biznaga Switch», con su propia copia de la partida.
exec bash "$(cd "$(dirname "$0")" && pwd)/biznagaskyward-pitaya/jugar.sh"
