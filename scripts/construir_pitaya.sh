#!/usr/bin/env bash
# Compila esta rama con el código del juego hecho por Pitaya (docs/PITAYA.md), aparte de todo lo demás:
#   bash scripts/construir_pitaya.sh SOUE01
#   bash scripts/construir_pitaya.sh SOUE01 borrar    quita solo salida-pitaya
# Usa el volumen de Docker de la rama de los controles (construir_switch.sh) y solo vuelve a enlazar.
# Si no existe, lo clona del estable. De tus otras carpetas solo lee. Pitaya sale de C:\pitaya
# (PITAYA=/ruta) y la carpeta de siempre de ORIGEN.
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
JUEGO="$(echo "${1:-SOUE01}" | tr 'a-z' 'A-Z')"; QUE="${2:-}"
ORIGEN="${ORIGEN:-${REPO%-pitaya*}}"; PITAYA="${PITAYA:-$(dirname "$REPO")/pitaya}"
falla() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
[ "$JUEGO" = SOUE01 ] || falla "por ahora, solo SOUE01"
[ "$ORIGEN" != "$REPO" ] || falla "corre esto en la carpeta de la rama (…-pitaya) o pasa ORIGEN=/ruta/biznaga-skyward"
S="$REPO/salida-pitaya"
case "$QUE" in
  '') ;;
  borrar) rm -rf "$S"; echo "borrado salida-pitaya; lo demás sigue igual"; exit 0 ;;
  *) falla "no conozco '$QUE'; solo borrar" ;;
esac
command -v docker >/dev/null || falla "falta Docker Desktop con integración WSL"
[ -f "$PITAYA/rt/wiicompiled.cpp" ] || falla "no encuentro Pitaya 0.2 en $PITAYA: git -C \"$PITAYA\" pull"
[ -f "$ORIGEN/config/$JUEGO/symbols.txt" ] || falla "no encuentro $ORIGEN/config/$JUEGO/symbols.txt"
ESTABLE="biznaga-soue01-aarch64"; EXP="biznaga-switch-soue01"
if ! docker volume inspect "$EXP" >/dev/null 2>&1; then
  docker volume inspect "$ESTABLE" >/dev/null 2>&1 || falla "no existe el volumen $ESTABLE: compila antes la versión normal en $ORIGEN"
  read -r ocupa libre < <(docker run --rm --platform linux/arm64 -v "$ESTABLE:/v:ro" tuna-kart-build-arm64 sh -c 'echo "$(du -sm /v | cut -f1) $(df -Pm /v | tail -1 | tr -s " " | cut -d" " -f4)"')
  echo "la rama ocupa unos $ocupa MB; hay $libre MB libres en Docker"
  [ "$libre" -gt $((ocupa + 4096)) ] || falla "no hay sitio en Docker"
fi
# Qué nativas se enlazan de verdad: lo dice una compilación anterior.
SIM=""
for f in "$ORIGEN-switch/salida-switch/simbolos.txt" "$ORIGEN/salida/simbolos.txt"; do [ -n "$SIM" ] || [ ! -s "$f" ] || SIM="$f"; done
[ -n "$SIM" ] || echo "AVISO: no encuentro simbolos.txt de una compilación anterior; habrá funciones que pasen por el motor sin hacer falta"
mkdir -p "$S"
rm -f "$S/biznagaskyward"   # si la compilación falla, que no se despliegue el de antes
env CFG="$ORIGEN/config/$JUEGO" SALIDA="$S" VOL_EXP="$EXP" AISLADO=1 VARIANTE=C-pitaya PITAYA="$PITAYA" PITAYA_SIMBOLOS="$SIM" \
  bash "$REPO/scripts/construir.sh" "$JUEGO" 2>&1 | tee "$S/construir.txt" || falla "no se compiló. No despliegues todavía."
[ -s "$S/biznagaskyward" ] || falla "no dejó ejecutable. No despliegues todavía."
echo; echo "Siguiente: powershell -ExecutionPolicy Bypass -File scripts\\desplegar_pitaya.ps1"
