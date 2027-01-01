#!/usr/bin/env bash
# Pruebas de Biznaga en WSL/Linux con Mesa. No necesita el juego.
#   bash scripts/probar.sh          (sudo apt install cmake ninja-build g++ libgles-dev libegl-dev)
set -euo pipefail
source "$(dirname "$0")/comun.sh"
B="${TMPDIR:-/tmp}/biznaga-pruebas"
G=(); command -v ninja >/dev/null && G=(-G Ninja)
cmake -S "$REPO/biznaga" -B "$B" "${G[@]}" -DBIZNAGA_PRUEBAS=ON "$@" >/dev/null
cmake --build "$B" --target prueba_gles costo -j "$(nproc)"
export EGL_PLATFORM="${EGL_PLATFORM:-surfaceless}"
"$B/prueba_gles" 480
echo "-- otra vez, sin lectura directa del framebuffer"
LP_NUM_THREADS=0 BIZNAGA_LEER_DST=0 "$B/prueba_gles" 120 | tail -1
"$B/costo" | tail -2
