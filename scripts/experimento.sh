#!/usr/bin/env bash
# Compila las dos variantes del experimento de velocidad, sin tocar la instalación estable:
#   bash scripts/experimento.sh SOUE01        A (como la versión normal) y B (direcciones compartidas)
#   bash scripts/experimento.sh SOUE01 B      solo una
#   bash scripts/experimento.sh SOUE01 borrar quita los volúmenes y salidas del experimento
# Cada variante tiene su volumen de Docker, clonado del estable, y su carpeta en salida-exp.
# ORIGEN es tu carpeta de siempre: de ahí solo se lee config/ (por defecto, esta ruta sin
# "-h700-pgo").
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
JUEGO="$(echo "${1:-SOUE01}" | tr 'a-z' 'A-Z')"; QUE="${2:-AB}"
ORIGEN="${ORIGEN:-${REPO%-h700-pgo*}}"
MIN="$(echo "$JUEGO" | tr 'A-Z' 'a-z')"; ESTABLE="biznaga-$MIN-aarch64"
falla() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
[ "$JUEGO" = SOUE01 ] || falla "el experimento es solo para SOUE01: $JUEGO no tiene lista de funciones ni medidas"
[ "$ORIGEN" != "$REPO" ] || falla "corre esto en la carpeta del experimento (…-h700-pgo) o pasa ORIGEN=/ruta/biznaga-skyward"
case "$QUE" in A|B|AB|borrar) ;; *) falla "variante '$QUE'; usa A, B o borrar" ;; esac
command -v docker >/dev/null || falla "falta Docker Desktop con integración WSL"
vol() { echo "biznaga-exp-$MIN-$1"; }
if [ "$QUE" = borrar ]; then
  docker volume rm -f "$(vol a)" "$(vol b)"; rm -rf "$REPO/salida-exp"
  echo "borrado solo lo del experimento; $ESTABLE sigue igual"; exit 0
fi
docker volume inspect "$ESTABLE" >/dev/null 2>&1 || falla "no existe el volumen $ESTABLE: compila antes la versión normal en $ORIGEN"
[ -f "$ORIGEN/config/$JUEGO/symbols.txt" ] || falla "no encuentro $ORIGEN/config/$JUEGO/symbols.txt"
IMG=tuna-kart-build-arm64
falta=0; for v in a b; do [[ ${QUE,,} != *$v* ]] || docker volume inspect "$(vol $v)" >/dev/null 2>&1 || falta=$((falta + 1)); done
if [ $falta -gt 0 ]; then
  read -r ocupa libre < <(docker run --rm --platform linux/arm64 -v "$ESTABLE:/v:ro" "$IMG" sh -c 'echo "$(du -sm /v | cut -f1) $(df -Pm /v | tail -1 | tr -s " " | cut -d" " -f4)"')
  echo "cada variante ocupa unos $ocupa MB; hay $libre MB libres en Docker"
  [ "$libre" -gt $((ocupa * falta + 4096)) ] || falla "no hay sitio para $falta variantes. Prueba solo una: bash scripts/experimento.sh $JUEGO B"
fi
una() {  # letra nombre DIRECCIONES
  local s="$REPO/salida-exp/$1"; mkdir -p "$s"
  rm -f "$s/biznagaskyward"   # si la compilación falla, que no se despliegue el de antes
  env CFG="$ORIGEN/config/$JUEGO" SALIDA="$s" VOL_EXP="$(vol "${1,,}")" AISLADO=1 PAGINA4K=1 DECIMALES=1 DIRECCIONES="$3" VARIANTE="$2" \
    bash "$REPO/scripts/construir.sh" "$JUEGO" 2>&1 | tee "$s/construir.txt" || falla "la variante $1 no se compiló. No despliegues todavía."
  [ -s "$s/biznagaskyward" ] || falla "la variante $1 no dejó ejecutable. No despliegues todavía."
}
[[ $QUE != *A* ]] || una A A-normal 0
[[ $QUE != *B* ]] || una B B-direcciones 1
echo; echo "== lo que ocupan las 1000 funciones más usadas"
kib() { sed -n 's/.*más usadas ocupan \([0-9]*\) KiB.*/\1/p' "$REPO/salida-exp/$1/construir.txt" 2>/dev/null | tail -1; }
a="$(kib A)"; b="$(kib B)"
echo "A: ${a:-sin medir} KiB   B: ${b:-sin medir} KiB" | tee "$REPO/salida-exp/comparacion.txt"
if [ -n "$a" ] && [ -n "$b" ]; then
  p=$(( (a - b) * 100 / a )); echo "B ocupa un $p % menos" | tee -a "$REPO/salida-exp/comparacion.txt"
  [ "$p" -ge 5 ] || echo "AVISO: casi no baja. La mejora esperada no se va a dar; no hace falta probarlo en la consola."
fi
echo "Siguiente: powershell -ExecutionPolicy Bypass -File scripts\\desplegar_exp.ps1"
