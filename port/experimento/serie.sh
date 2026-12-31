#!/bin/bash
# Prueba A/B sin tocar la consola. Todo queda en biznagaskyward-exp.
#   serie.sh grabar    abre A y graba cómo entras a la partida (una sola vez)
#   serie.sh           juega sola A, B, B, A, A, B: entra, mide, cierra y deja los registros
# Cada partida que falla se repite una vez. Select + Start corta la serie. ESTADO.txt dice por
# dónde va; la PC lo lee por Samba (scripts/probar_consola.ps1).
EXP="$(cd "$(dirname "$0")" && pwd)"
cd "$EXP" || exit 1
mkdir -p registros
estado() { echo "$*" > ESTADO.tmp && mv -f ESTADO.tmp ESTADO.txt; }
# Lo de antes se aparta con su fecha; no se borra.
if ls registros/*.log >/dev/null 2>&1; then
  viejos="registros/antes-$(date +%Y%m%d-%H%M%S)"; while [ -e "$viejos" ]; do viejos="${viejos}b"; done
  mkdir -p "$viejos" && mv registros/*.log "$viejos/"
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
[ -s guion.bin ] || { estado "PARADO: falta grabar la entrada (Biznaga EXP 1 grabar entrada)"; exit 1; }

# Si el juego se queda colgado, lo cierra: primero por las buenas.
vigilar() {
  sleep "$2"; pkill -TERM -f "$EXP/biznagaskyward\\.$1" && sleep 15 && pkill -KILL -f "$EXP/biznagaskyward\\.$1"
}
total=6 n=0
estado "CORRIENDO 0 de $total"
for v in A B B A A B; do
  n=$((n + 1))
  for intento in 1 2; do
    estado "CORRIENDO $n de $total: $v$([ $intento = 1 ] || echo ' (repite)')"
    antes=$(ls registros/*.log 2>/dev/null | wc -l)
    vigilar "$v" "${SERIE_MAXIMO:-900}" & guardian=$!
    BIZNAGA_GUION="$EXP/guion.bin" BIZNAGA_GUION_SEGUNDOS="${SERIE_SEGUNDOS:-160}" bash correr.sh "$v"
    pkill -P "$guardian" 2>/dev/null; kill "$guardian" 2>/dev/null; wait "$guardian" 2>/dev/null
    log=$(ls -t registros/*.log 2>/dev/null | head -1)
    if [ "$(ls registros/*.log 2>/dev/null | wc -l)" -le "$antes" ]; then estado "PARADO: $v no llegó a arrancar"; exit 1; fi
    grep -aq '\[guion\] fin' "$log" && break
    mkdir -p registros/fallidos; mv -f "$log" registros/fallidos/
    if grep -aq 'Select + Start: saliendo' "registros/fallidos/$(basename "$log")"; then estado "PARADO: cortaste la serie con Select + Start"; exit 1; fi
    if [ $intento = 2 ]; then
      estado "PARADO: $v falló dos veces: $(grep -aho '\[guion\] FALLA.*' "registros/fallidos/$(basename "$log")" | tail -1)"; exit 1
    fi
    sleep "${SERIE_DESCANSO:-20}"
  done
  [ $n = $total ] || sleep "${SERIE_DESCANSO:-20}"   # que la siguiente no empiece más caliente
done
estado "LISTO"
