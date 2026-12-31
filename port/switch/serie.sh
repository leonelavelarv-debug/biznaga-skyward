#!/bin/bash
# Prueba A/B sin tocar la consola. Todo queda en biznagaskyward-switch/prueba.
#   serie.sh grabar    abre A y graba cómo entras a la partida (una sola vez)
#   serie.sh           juega sola A, B, B, A, A, B: entra, mide, cierra y deja los registros.
#                      Al final, una B más girando la cámara (registros/giro)
# Cada partida que falla se repite una vez. Select + Start corta la serie. ESTADO.txt dice por
# dónde va; la PC lo lee por Samba (scripts/probar_switch.ps1).
EXP="$(cd "$(dirname "$0")" && pwd)"
cd "$EXP" || exit 1
mkdir -p registros
estado() { echo "$*" > ESTADO.tmp && mv -f ESTADO.tmp ESTADO.txt; }
# Lo de antes se aparta con su fecha; no se borra.
if ls registros/*.log >/dev/null 2>&1; then
  viejos="registros/antes-$(date +%Y%m%d-%H%M%S)"; while [ -e "$viejos" ]; do viejos="${viejos}b"; done
  mkdir -p "$viejos" && mv registros/*.log "$viejos/"
  [ ! -d registros/giro ] || mv registros/giro "$viejos/"
fi
if [ "${1:-}" = grabar ]; then
  # La partida de prueba es la que tengas guardada ahora en la instalación normal.
  [ ! -d ../biznagaskyward/UserData ] || rm -rf partida
  [ ! -f guion.bin ] || mv -f guion.bin guion.anterior.bin
  estado "GRABANDO"
  BIZNAGA_GUION_GRABAR="$EXP/guion.bin" bash correr.sh A
  if [ -s guion.bin ]; then estado "GRABADO"
  else estado "PARADO: no se grabó la entrada. Sal con Select + Start cuando Link ya esté en la partida"; fi
  exit 0
fi
# La entrada grabada en la prueba de velocidad sirve igual, con la partida de aquel momento.
V="../../biznagaskyward-exp"
if [ ! -s guion.bin ] && [ -s "$V/guion.bin" ] && [ -d "$V/partida" ]; then
  rm -rf partida partida.tmp; cp -r "$V/partida" partida.tmp && mv partida.tmp partida && cp "$V/guion.bin" guion.tmp && mv guion.tmp guion.bin
fi
[ -s guion.bin ] || { estado "PARADO: falta grabar la entrada (Biznaga Switch 1 grabar entrada)"; exit 1; }

# Si el juego se queda colgado, lo cierra: primero por las buenas.
vigilar() {
  local b="$EXP/biznagaskyward\\.A"; [ "$1" = A ] || b="$(dirname "$EXP")/biznagaskyward( |\$)"
  sleep "$2"; pkill -TERM -f "$b" && sleep 15 && pkill -KILL -f "$b"
}
total=7 n=0
estado "CORRIENDO 0 de $total"
for v in A B B A A B giro; do
  n=$((n + 1)); que=$v; giro=0
  [ $v != giro ] || { v=B; giro=1; }
  for intento in 1 2; do
    estado "CORRIENDO $n de $total: $que$([ $intento = 1 ] || echo ' (repite)')"
    antes=$(ls registros/*.log 2>/dev/null | wc -l)
    vigilar "$v" "${SERIE_MAXIMO:-900}" & guardian=$!
    BIZNAGA_GUION="$EXP/guion.bin" BIZNAGA_GUION_GIRO=$giro BIZNAGA_GUION_SEGUNDOS="${SERIE_SEGUNDOS:-160}" bash correr.sh "$v"
    pkill -P "$guardian" 2>/dev/null; kill "$guardian" 2>/dev/null; wait "$guardian" 2>/dev/null
    log=$(ls -t registros/*.log 2>/dev/null | head -1)
    if [ "$(ls registros/*.log 2>/dev/null | wc -l)" -le "$antes" ]; then estado "PARADO: $v no llegó a arrancar"; exit 1; fi
    grep -aq '\[guion\] fin' "$log" && break
    mkdir -p registros/fallidos; mv -f "$log" registros/fallidos/
    if grep -aq 'Select + Start: saliendo' "registros/fallidos/$(basename "$log")"; then estado "PARADO: cortaste la serie con Select + Start"; exit 1; fi
    if [ $intento = 2 ]; then
      estado "PARADO: $que falló dos veces: $(grep -aho '\[guion\] FALLA.*' "registros/fallidos/$(basename "$log")" | tail -1)"; exit 1
    fi
    sleep "${SERIE_DESCANSO:-20}"
  done
  [ $giro = 0 ] || { mkdir -p registros/giro; mv -f "$log" registros/giro/; }
  [ $n = $total ] || sleep "${SERIE_DESCANSO:-20}"   # que la siguiente no empiece más caliente
done
estado "LISTO"
