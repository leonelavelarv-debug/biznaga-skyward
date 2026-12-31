# Rutas y nombres que comparten los guiones (se carga con source).
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
# El disco se elige con el primer argumento (o JUEGO=): SOUP01 Europa, SOUE01 EE. UU.
JUEGO="$(echo "${1:-${JUEGO:-SOUP01}}" | tr 'a-z' 'A-Z')"
case "$JUEGO" in SOUP01|SOUE01) ;; *) echo "ERROR: disco '$JUEGO' no admitido (SOUP01 o SOUE01)" >&2; exit 1 ;; esac
DISCO="${DISCO:-/mnt/c/juegos/$JUEGO/DATA}"        # tu disco extraído (sys/ y files/)
PRE="${PRE:-/mnt/c/juegos/$JUEGO/tuna}"            # módulos enlazados en la PC
WS="${WS:-/mnt/c/tuna-kart/third_party/wiicompiled-tuna}"
MKW="${MKW:-/mnt/c/MKWii}"
ANTERIOR="${ANTERIOR:-/mnt/c/tuna-skyward}"
MIN="$(echo "$JUEGO" | tr 'A-Z' 'a-z')"
CFG="${CFG:-$REPO/config/$JUEGO}"
SALIDA="${SALIDA:-$REPO/salida}"
IMG=tuna-kart-build-arm64
# Un volumen por disco: el código traducido de uno no sirve para el otro.
if [ "$JUEGO" = SOUP01 ]; then VOL=biznaga-skyward-aarch64; VOL_ANT=tuna-skyward-aarch64
else VOL=biznaga-$MIN-aarch64; VOL_ANT=""; fi
# Una rama de pruebas usa su propio volumen, clonado del estable (scripts/construir_switch.sh).
[ -z "${VOL_EXP:-}" ] || { VOL_ANT="$VOL"; VOL="$VOL_EXP"; }
aviso() { printf '\n== %s\n' "$*"; }
falla() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
