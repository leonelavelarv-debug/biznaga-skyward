# Rutas y nombres que comparten los guiones (se carga con source).
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
JUEGO="${JUEGO:-SOUP01}"
DISCO="${DISCO:-/mnt/c/juegos/$JUEGO/DATA}"        # tu disco extraído (sys/ y files/)
PRE="${PRE:-/mnt/c/juegos/$JUEGO/tuna}"            # módulos enlazados en la PC
WS="${WS:-/mnt/c/tuna-kart/third_party/wiicompiled-tuna}"
MKW="${MKW:-/mnt/c/MKWii}"
MIN="$(echo "$JUEGO" | tr 'A-Z' 'a-z')"
CFG="$REPO/config/$JUEGO"
SALIDA="$REPO/salida"
IMG=tuna-kart-build-arm64
VOL=biznaga-skyward-aarch64
VOL_ANT=tuna-skyward-aarch64
aviso() { printf '\n== %s\n' "$*"; }
falla() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }
