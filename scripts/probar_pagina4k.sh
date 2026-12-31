#!/usr/bin/env bash
# Prueba de la opción PAGINA4K sin el juego: compila para ARM64 el mismo código con y sin
# ella, por el CMakeLists.txt de Biznaga, y comprueba que quita todas las comprobaciones.
# Con UNICORN=/ruta/a/unicorn (compilado en su carpeta b) además ejecuta los dos y compara la
# memoria final, las instrucciones y los fallos de la caché de código.
#   WS=/ruta/wiicompiled-tuna bash scripts/probar_pagina4k.sh [clases]
# Necesita clang-18, lld-18, llvm-18, cmake, ninja, SDL2 y encabezados de GLES (BIZNAGA_CMAKE).
set -euo pipefail
# Con COMPARA=direcciones compara la normal con ella más BIZNAGA_DIRECCIONES.
# Con COMPARA=decimales compara páginas de 4 KiB sin y con BIZNAGA_DECIMALES (probar_decimales.sh).
N="${1:-12}"; [[ $N =~ ^[0-9]+$ ]] || { echo "uso: probar_pagina4k.sh [clases]" >&2; exit 2; }
set --
source "$(dirname "$0")/comun.sh"
[ -f "$WS/runtime/include/guest_abi/flat_memory.h" ] || falla "no encuentro WiiCompiled en $WS"
BANCO="$REPO/plataforma/pruebas/banco"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
python3 "$BANCO/generar.py" "$N" "$T/gen"
python3 "$REPO/plataforma/orden.py" fragmentos "$T/gen/orden.txt" --shards "$T/gen/shards.cmake" -o "$T/calA" $([ "${COMPARA:-}" != direcciones ] || echo --decimales) >/dev/null
VA=""; VB="-DBIZNAGA_PAGINA4K=ON"; MAS=""; MARCA=bz_dec
[ "${COMPARA:-}" != decimales ] || { VA="$VB"; VB="$VB -DBIZNAGA_DECIMALES=ON"; MAS=--decimales; }
[ "${COMPARA:-}" != direcciones ] || { VA="$VB -DBIZNAGA_DECIMALES=ON"; VB="$VA -DBIZNAGA_DIRECCIONES=ON"; MAS="--decimales --direcciones"; MARCA=bz_mem; }
python3 "$REPO/plataforma/orden.py" fragmentos "$T/gen/orden.txt" --shards "$T/gen/shards.cmake" -o "$T/calB" $MAS >/dev/null
# CMAKE_SOURCE_DIR debe parecer el runtime: Biznaga mira ahí sus encabezados.
mkdir "$T/rt"; ln -s "$WS/runtime/include" "$WS/runtime/src" "$T/rt/"; cp "$BANCO/CMakeLists.txt" "$T/rt/"
# Encabezados de esta PC para compilar a ARM64: solo cambia lo que depende de la máquina.
mkdir -p "$T/enc/bits" "$T/enc/gnu"
printf '#define __WORDSIZE 64\n#define __WORDSIZE_TIME64_COMPAT32 0\n#define __SYSCALL_WORDSIZE 64\n' > "$T/enc/bits/wordsize.h"
for f in stubs stubs-32 stubs-64; do : > "$T/enc/gnu/$f.h"; done
V="$(ls /usr/include/c++ | sort -V | tail -1)"; H="$(gcc -dumpmachine)"
ARM="--target=aarch64-linux-gnu -mcpu=cortex-a53 -fno-pic -fno-pie -fno-stack-protector -U_FORTIFY_SOURCE -mno-outline-atomics -I$T/enc -I$T/gen -isystem /usr/include/c++/$V -isystem /usr/include/$H/c++/$V -isystem /usr/include/$H"
OPT="-Os;SHELL:-mllvm -inline-threshold=225"
compila() {  # nombre valor
  cmake -G Ninja -S "$T/rt" -B "$T/$1" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++-18 \
    ${BIZNAGA_CMAKE:-} -DBANCO_ARM="$ARM" -DBIZNAGA="$REPO/biznaga" -DBANCO="$BANCO" -DMKW_TRANSLATED_SHARD_MANIFEST="$T/gen/shards.cmake" \
    -DBIZNAGA_PRUEBAS=OFF -DBIZNAGA_CALIENTES="$T/cal$1/calientes.cmake" -DBIZNAGA_CALIENTES_OPT="$OPT" $2 > "$T/$1.log" 2>&1 || return 1
  cmake --build "$T/$1" --target biznaga_calientes >> "$T/$1.log" 2>&1 || return 1
}
refs() { find "$T/$1" -path '*biznaga_calientes.dir*' -name '*.o' -exec llvm-readelf-18 -r {} + | grep -c "$2" || true; }
kib() { find "$T/$1" -path '*biznaga_calientes.dir*' -name '*.o' -exec llvm-size-18 -A {} + | awk '/^\.text/ {s+=$2} END {print int(s/1024)}'; }
for v in "A $VA" "B $VB"; do compila "${v%% *}" "${v#* }" || { tail -25 "$T/${v%% *}.log"; falla "no compila la variante ${v%% *}"; }; done
S=g_requiresCheckedAccess; a=$(refs A $S); b=$(refs B $S)
if [ -n "$MAS" ]; then
  [ "$a$b" = 00 ] && bien "páginas de 4 KiB fijas en las dos" || fallo "quedan comprobaciones: $a y $b"
  lleva() { find "$T/$1" -path '*biznaga_calientes.dir*' -name '*.o' -exec llvm-nm-18 {} + 2>/dev/null | grep -c "_ZN6$MARCA" || true; }
  d=$(lleva B); e=$(lleva A)
  [ "$d" -gt 0 ] && [ "$e" = 0 ] && bien "los casos raros van aparte solo en B" || fallo "casos raros: A $e, B $d"
  [ "$(kib B)" -lt "$(kib A)" ] && bien "el código encoge" || fallo "el código no encoge"
else
  [ "$a" -gt 0 ] && bien "sin la opción: $a comprobaciones, como hasta ahora" || fallo "sin la opción no hay comprobaciones: la prueba no vale"
  [ "$b" = 0 ] && bien "con la opción: ninguna" || fallo "con la opción quedan $b"
fi
# Lo que no se puede quitar: las escrituras a los registros de la GPU van a su camino.
w=$(refs B Write32Slow); [ "$w" -gt 0 ] && bien "las escrituras a la GPU siguen por su camino ($w llamadas)" || fallo "se perdió el camino de escritura a la GPU"
echo "        código: $(kib A) KiB sin la opción, $(kib B) KiB con ella"
# Se niega a activarse donde no haría nada, o donde no sabe qué cambia.
cmake -G Ninja -S "$T/rt" -B "$T/C" -DCMAKE_CXX_COMPILER=clang++-18 ${BIZNAGA_CMAKE:-} -DBANCO_ARM="$ARM" -DBIZNAGA="$REPO/biznaga" \
  -DBANCO="$BANCO" -DMKW_TRANSLATED_SHARD_MANIFEST="$T/gen/shards.cmake" -DBIZNAGA_PRUEBAS=OFF -DBIZNAGA_PAGINA4K=ON > "$T/C.log" 2>&1 \
  && fallo "aceptó la opción sin lista de funciones" || { grep -q "necesita BIZNAGA_CALIENTES" "$T/C.log" && bien "sin lista de funciones se niega y dice por qué" || { fallo "falló por otra cosa"; tail -5 "$T/C.log"; }; }
if [ -n "${UNICORN:-}" ]; then
  L="$UNICORN/b"
  gcc -O2 -w -I"$UNICORN/include" "$BANCO/emular.c" -o "$T/emular" -Wl,--start-group "$L"/libunicorn-static.a "$L"/libunicorn-common.a "$L"/libaarch64-softmmu.a "$L"/libunicorn.a -Wl,--end-group -lpthread -lm
  for v in A B; do
    clang++-18 $ARM -std=c++17 -O2 -ffp-contract=off -w -DTARGET_PC -DMKW_TRANSLATED_GUEST_REGION=0 -I"$WS/runtime/include" -c "$BANCO/base.cpp" -o "$T/base.o"
    ld.lld-18 -static -nostdlib -e principal -z muldefs --wrap=_Z17InvokeIndirectCpujP10CpuContext --unresolved-symbols=ignore-all -z max-page-size=4096 \
      $(find "$T/$v" -path '*biznaga_calientes.dir*' -name '*.cpp.o' | sort) "$T/base.o" -o "$T/$v.elf"
  done
  for d in 7 11 16; do
    x=$("$T/emular" "$T/A.elf" $d) || true; y=$("$T/emular" "$T/B.elf" $d) || true
    [[ $x == memoria* && "${x%% |*}" = "${y%% |*}" ]] && bien "datos $d: misma memoria final" || fallo "datos $d: la memoria final cambia"
    echo "        A ${x#*| }"; echo "        B ${y#*| }"
  done
else echo "  (sin UNICORN: no se ejecuta, solo se compila)"; fi
[ $mal = 0 ] && echo "${MAS:+DECIMALES Y }PÁGINAS DE 4 KiB: TODO BIEN" || { echo "${MAS:+DECIMALES Y }PÁGINAS DE 4 KiB: HAY FALLOS"; exit 1; }
