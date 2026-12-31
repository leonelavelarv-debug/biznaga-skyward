#!/bin/bash
# Abre la rama para jugar. La primera vez copia tu partida, tus ajustes y los shaders de la
# instalación normal; después esta carpeta va por su cuenta y la normal no se toca nunca.
AQUI="$(cd "$(dirname "$0")" && pwd)"; PORTS="$(dirname "$AQUI")"; NORMAL="$PORTS/biznagaskyward"
cd "$AQUI" || exit 1
copia() {  # nombre: a uno temporal, y solo si entero
  [ ! -e "$1" ] && [ -e "$NORMAL/$1" ] || return 0
  rm -rf "$1.tmp"; cp -r "$NORMAL/$1" "$1.tmp" && mv "$1.tmp" "$1" && return 0
  rm -rf "$1.tmp"; return 1
}
copia UserData || { echo "no pude copiar la partida (¿tarjeta llena?)" > ERROR.txt; exit 1; }
copia env.txt; copia cache
rm -f ERROR.txt
BIZNAGA_PORTSDIR="$PORTS" BIZNAGA_GAMEDIR="$AQUI" exec bash "$AQUI/lanzador.sh"
