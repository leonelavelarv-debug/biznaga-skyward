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
# Otro hilo enseña las imágenes y espera a la pantalla. Si se ve mal, BIZNAGA_ENTREGA=0 en env.txt.
export BIZNAGA_ENTREGA="${BIZNAGA_ENTREGA:-1}"
# Compara tres maneras de repartir los núcleos, una en cada bloque de 10 s del registro (docs/DIBUJO.md).
export BIZNAGA_TURNO="${BIZNAGA_TURNO:-3}"
BIZNAGA_PORTSDIR="$PORTS" BIZNAGA_GAMEDIR="$AQUI" exec bash "$AQUI/lanzador.sh"
