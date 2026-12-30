#!/bin/bash
# Arranca una variante del experimento: correr.sh A|B. Todo queda en biznagaskyward-exp.
# De la instalación normal solo lee el disco, la partida y los shaders ya preparados.
#  - La partida es una copia y se restaura en cada arranque: A y B empiezan igual. Lo que
#    guardes aquí se pierde a propósito.
#  - Cada partida deja su registro en registros/ con la letra, el número y la fecha.
V="${1:-}"
case "$V" in A|B) ;; *) echo "uso: correr.sh A|B"; exit 2 ;; esac
EXP="$(cd "$(dirname "$0")" && pwd)"; PORTS="$(dirname "$EXP")"; NORMAL="$PORTS/biznagaskyward"
cd "$EXP" || exit 1
mkdir -p registros
if [ ! -f "biznagaskyward.$V" ]; then echo "falta biznagaskyward.$V" > "registros/ERROR-$V.txt"; exit 1; fi
if [ ! -d partida ] && [ -d "$NORMAL/UserData" ]; then
  rm -rf partida.tmp; cp -r "$NORMAL/UserData" partida.tmp && mv partida.tmp partida || { echo "no pude copiar la partida" > registros/ERROR-partida.txt; exit 1; }
fi
if [ ! -d cache ] && [ -d "$NORMAL/cache" ]; then
  rm -rf cache.tmp; cp -r "$NORMAL/cache" cache.tmp && mv cache.tmp cache || rm -rf cache.tmp
fi
# UserData es la de esta carpeta: la de la instalación normal nunca se toca.
rm -rf "$EXP/UserData"
[ ! -d partida ] || cp -r partida "$EXP/UserData" || exit 1
cp -f "simbolos.$V.txt" simbolos.txt 2>/dev/null || rm -f simbolos.txt
cp -f env.experimento.txt env.txt
BIZNAGA_PORTSDIR="$PORTS" BIZNAGA_GAMEDIR="$EXP" BIZNAGA_BIN="$EXP/biznagaskyward.$V" bash "$EXP/lanzador.sh"
rc=$?
n=$(( $(ls registros/*.log 2>/dev/null | wc -l) + 1 ))
[ ! -f launcher.log ] || mv -f launcher.log "registros/$(printf '%02d' "$n")-$V-$(date +%Y%m%d-%H%M%S).log"
exit "$rc"
