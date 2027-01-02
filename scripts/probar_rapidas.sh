#!/usr/bin/env bash
# plataforma/pitaya_rapidas.S frente a las funciones originales, en el emulador de Pitaya.
#   PITAYA=/ruta/pitaya bash scripts/probar_rapidas.sh [casos]      (g++, clang y lld)
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"; PITAYA="${PITAYA:-$(dirname "$REPO")/pitaya}"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
A="clang --target=aarch64-linux-gnu -mcpu=cortex-a53 -I$PITAYA/rt -c"
$A "$PITAYA/rt/puente.S" -o "$T/puente.o"; $A "$PITAYA/pruebas/ganchos.S" -o "$T/ganchos.o"
$A "$REPO/plataforma/pitaya_rapidas.S" -o "$T/rapidas.o"
g++ -std=c++17 -O2 -pthread -w -I"$PITAYA" "$REPO/plataforma/pruebas/rapidas.cpp" "$PITAYA"/src/{ppc,imagen,traducir,orden,elf}.cpp "$PITAYA/rt/interprete.cpp" -o "$T/rapidas"
"$T/rapidas" "$T" ${1:+"$1"}
python3 "$REPO/plataforma/pruebas/rapidas_ajustes.py"
echo "RUTINAS RÁPIDAS: TODO BIEN"
