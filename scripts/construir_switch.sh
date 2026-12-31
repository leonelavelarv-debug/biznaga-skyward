#!/usr/bin/env bash
# Compila esta rama (controles de Switch HD y cámara libre) sin tocar la instalación estable:
#   bash scripts/construir_switch.sh SOUE01
#   bash scripts/construir_switch.sh SOUE01 borrar    quita su volumen y su salida
# Usa un volumen de Docker propio, clonado del estable, y deja todo en salida-switch. De tu
# carpeta de siempre (ORIGEN; por defecto, esta ruta sin "-switch") solo lee config/.
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
JUEGO="$(echo "${1:-SOUE01}" | tr 'a-z' 'A-Z')"; QUE="${2:-}"
ORIGEN="${ORIGEN:-${REPO%-switch*}}"
MIN="$(echo "$JUEGO" | tr 'A-Z' 'a-z')"; EXP="biznaga-switch-$MIN"
falla() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
case "$JUEGO" in SOUE01) ESTABLE="biznaga-soue01-aarch64" ;; SOUP01) ESTABLE="biznaga-skyward-aarch64" ;; *) falla "disco '$JUEGO': SOUE01 o SOUP01" ;; esac
[ "$ORIGEN" != "$REPO" ] || falla "corre esto en la carpeta de la rama (…-switch) o pasa ORIGEN=/ruta/biznaga-skyward"
case "$QUE" in ''|borrar) ;; *) falla "no conozco '$QUE'; solo borrar" ;; esac
command -v docker >/dev/null || falla "falta Docker Desktop con integración WSL"
if [ "$QUE" = borrar ]; then
  docker volume rm -f "$EXP"; rm -rf "$REPO/salida-switch"
  echo "borrado solo lo de esta rama; $ESTABLE sigue igual"; exit 0
fi
docker volume inspect "$ESTABLE" >/dev/null 2>&1 || falla "no existe el volumen $ESTABLE: compila antes la versión normal en $ORIGEN"
[ -f "$ORIGEN/config/$JUEGO/symbols.txt" ] || falla "no encuentro $ORIGEN/config/$JUEGO/symbols.txt"
if ! docker volume inspect "$EXP" >/dev/null 2>&1; then
  read -r ocupa libre < <(docker run --rm --platform linux/arm64 -v "$ESTABLE:/v:ro" tuna-kart-build-arm64 sh -c 'echo "$(du -sm /v | cut -f1) $(df -Pm /v | tail -1 | tr -s " " | cut -d" " -f4)"')
  echo "la rama ocupa unos $ocupa MB; hay $libre MB libres en Docker"
  [ "$libre" -gt $((ocupa + 4096)) ] || falla "no hay sitio en Docker. Libera espacio o borra el experimento anterior."
fi
S="$REPO/salida-switch"; mkdir -p "$S"
rm -f "$S/biznagaskyward"   # si la compilación falla, que no se despliegue el de antes
env CFG="$ORIGEN/config/$JUEGO" SALIDA="$S" VOL_EXP="$EXP" AISLADO=1 VARIANTE=B-switch bash "$REPO/scripts/construir.sh" "$JUEGO" 2>&1 | tee "$S/construir.txt" \
  || falla "no se compiló. No despliegues todavía."
[ -s "$S/biznagaskyward" ] || falla "no dejó ejecutable. No despliegues todavía."
echo; echo "Siguiente: powershell -ExecutionPolicy Bypass -File scripts\\desplegar_switch.ps1"
