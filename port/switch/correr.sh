#!/bin/bash
# Una partida de la prueba A/B: correr.sh A|B. Todo queda en biznagaskyward-switch/prueba.
#  - A es la versión normal, B es esta rama (la misma que abre «Biznaga Switch»).
#  - La partida es una copia y se restaura en cada arranque: A y B empiezan igual. Lo que
#    guardes aquí se pierde a propósito. Ni la normal ni la de «Biznaga Switch» se tocan.
#  - Cada una deja su registro en registros/ con la letra, el número y la fecha.
V="${1:-}"
EXP="$(cd "$(dirname "$0")" && pwd)"; SW="$(dirname "$EXP")"; PORTS="$(dirname "$SW")"; NORMAL="$PORTS/biznagaskyward"
case "$V" in A) BIN="$EXP/biznagaskyward.A" ;; B) BIN="$SW/biznagaskyward" ;; *) echo "uso: correr.sh A|B"; exit 2 ;; esac
cd "$EXP" || exit 1
mkdir -p registros
if [ ! -f "$BIN" ]; then echo "falta $BIN" > "registros/ERROR-$V.txt"; exit 1; fi
if [ ! -d partida ] && [ -d "$NORMAL/UserData" ]; then
  rm -rf partida.tmp; cp -r "$NORMAL/UserData" partida.tmp && mv partida.tmp partida || { echo "no pude copiar la partida" > registros/ERROR-partida.txt; exit 1; }
fi
if [ ! -d cache ] && [ -d "$NORMAL/cache" ]; then
  rm -rf cache.tmp; cp -r "$NORMAL/cache" cache.tmp && mv cache.tmp cache || rm -rf cache.tmp
fi
rm -rf "$EXP/UserData"
[ ! -d partida ] || cp -r partida "$EXP/UserData" || exit 1
S=simbolos.A.txt; [ "$V" = A ] || S="$SW/simbolos.txt"
cp -f "$S" simbolos.txt 2>/dev/null || rm -f simbolos.txt
cp -f env.prueba.txt env.txt
BIZNAGA_PORTSDIR="$PORTS" BIZNAGA_GAMEDIR="$EXP" BIZNAGA_BIN="$BIN" bash "$EXP/lanzador.sh"
rc=$?
n=$(( $(ls registros/*.log 2>/dev/null | wc -l) + 1 ))
[ ! -f launcher.log ] || mv -f launcher.log "registros/$(printf '%02d' "$n")-$V-$(date +%Y%m%d-%H%M%S).log"
exit "$rc"
