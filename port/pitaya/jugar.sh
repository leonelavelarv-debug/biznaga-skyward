#!/bin/bash
# La primera vez copia la partida, los ajustes y los shaders de «Biznaga Switch» o, si no está, de la
# instalación normal. Después esta carpeta va por su cuenta y a las otras no se las toca nunca.
AQUI="$(cd "$(dirname "$0")" && pwd)"; PORTS="$(dirname "$AQUI")"
DE="$PORTS/biznagaskyward-switch"; [ -d "$DE/UserData" ] || DE="$PORTS/biznagaskyward"
cd "$AQUI" || exit 1
copia() {  # nombre: a uno temporal, y solo si entero
  [ ! -e "$1" ] && [ -e "$DE/$1" ] || return 0
  rm -rf "$1.tmp"; cp -r "$DE/$1" "$1.tmp" && mv "$1.tmp" "$1" && return 0
  rm -rf "$1.tmp"; return 1
}
copia UserData || { echo "no pude copiar la partida (¿tarjeta llena?)" > ERROR.txt; exit 1; }
copia env.txt; copia cache
rm -f ERROR.txt
# BIZNAGA_PITAYA_CUENTA=1 en env.txt: en el registro, en qué se va el tiempo del juego (gasta un poco).
! grep -qs "^BIZNAGA_PITAYA_CUENTA=1" env.txt || export PITAYA_CUENTA=1
# Prueba de la 0.1.8: esperar al refresco de la pantalla o no, por turnos de 10 s. En env.txt: BIZNAGA_VSYNC=1 siempre, 0 nunca.
export BIZNAGA_VSYNC="${BIZNAGA_VSYNC:-2}"
BIZNAGA_PORTSDIR="$PORTS" BIZNAGA_GAMEDIR="$AQUI" exec bash "$AQUI/lanzador.sh"
