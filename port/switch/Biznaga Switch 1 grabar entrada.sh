#!/bin/bash
# Una sola vez, y solo si no la grabaste antes en «Biznaga EXP 1»: entra a la partida, deja a
# Link quieto y sal con Select + Start.
exec bash "$(cd "$(dirname "$0")" && pwd)/biznagaskyward-switch/prueba/serie.sh" grabar
