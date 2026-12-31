#!/usr/bin/env bash
# Prueba de BIZNAGA_DECIMALES sin el juego.
#   WS=/ruta/wiicompiled-tuna UNICORN=/ruta/unicorn bash scripts/probar_decimales.sh [clases]
#  1. Cada operación, contra la de WiiCompiled, bit a bit y en los dos modos de redondeo de la
#     Wii: valores al azar, empates, subnormales, infinitos y NaN. VUELTAS=n las repite más.
#  2. Errores puestos a propósito: la prueba 1 tiene que encontrarlos todos.
#  3. Funciones con forma de juego, con y sin la opción: misma memoria final y menos código.
# Sin UNICORN (el emulador de ARM64) solo se compila.
set -euo pipefail
N="${1:-12}"; [[ $N =~ ^[0-9]+$ ]] || { echo "uso: probar_decimales.sh [clases]" >&2; exit 2; }
set --
source "$(dirname "$0")/comun.sh"
[ -f "$WS/runtime/include/guest_abi/flat_memory.h" ] || falla "no encuentro WiiCompiled en $WS"
BANCO="$REPO/plataforma/pruebas/banco"; H="$REPO/biznaga/include/biznaga_decimales.h"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
# Encabezados de esta PC para compilar a ARM64: solo cambia lo que depende de la máquina.
mkdir -p "$T/enc/bits" "$T/enc/gnu" "$T/h"
printf '#define __WORDSIZE 64\n#define __WORDSIZE_TIME64_COMPAT32 0\n#define __SYSCALL_WORDSIZE 64\n' > "$T/enc/bits/wordsize.h"
for f in stubs stubs-32 stubs-64; do : > "$T/enc/gnu/$f.h"; done
V="$(ls /usr/include/c++ | sort -V | tail -1)"; M="$(gcc -dumpmachine)"
ARM="--target=aarch64-linux-gnu -mcpu=cortex-a53 -std=gnu++20 -O2 -DNDEBUG -DTARGET_PC -DMKW_TRANSLATED_GUEST_REGION=0 -DMKW_GUEST_FLAT_FIXED_PAGE_SIZE=1 -fno-fast-math -ffp-contract=off -fno-slp-vectorize -mllvm -hot-cold-split=true -w -fno-pic -fno-pie -fno-stack-protector -U_FORTIFY_SOURCE -mno-outline-atomics -I$T/enc -isystem /usr/include/c++/$V -isystem /usr/include/$M/c++/$V -isystem /usr/include/$M"
CAL="-Os -mllvm -inline-threshold=225"
hacer() {  # encabezado opciones
  cp "$1" "$T/h/biznaga_decimales.h"
  clang++-18 $ARM $2 -I"$WS/runtime/include" -I"$T/h" -c "$BANCO/prueba_decimales.cpp" -o "$T/p.o" || return 1
  ld.lld-18 -static -nostdlib -e principal -z muldefs --unresolved-symbols=ignore-all -z max-page-size=4096 "$T/p.o" -o "$T/p.elf"
}
if [ -n "${UNICORN:-}" ]; then
  L="$UNICORN/b"
  gcc -O2 -w -I"$UNICORN/include" "$BANCO/emular_decimales.c" -o "$T/emular" -Wl,--start-group "$L"/libunicorn-static.a "$L"/libunicorn-common.a "$L"/libaarch64-softmmu.a "$L"/libunicorn.a -Wl,--end-group -lpthread -lm
  for o in "$CAL" "-O2"; do
    hacer "$H" "$o" || falla "no compila con $o"
    r=$("$T/emular" "$T/p.elf" "${VUELTAS:-400000}" | tail -1) || true
    [[ $r == IGUAL* ]] && bien "mismos bits con ${o%% *}: $r" || fallo "$o: $r"
  done
  n=0; antes=$mal
  while IFS= read -r m; do
    sed "$m" "$H" > "$T/mutado.h"; n=$((n + 1))
    if cmp -s "$H" "$T/mutado.h"; then fallo "el error $n ya no se puede poner: $m"; continue; fi
    hacer "$T/mutado.h" "$CAL" || { fallo "el error $n no compila"; continue; }
    r=$("$T/emular" "$T/p.elf" 200000 | tail -1) || true
    [[ $r == DISTINTO* ]] || fallo "no nota el error $n: $m"
  done <<'ERRORES'
s/if (BZ_CASI_NUNCA(largo(c))) return fmuls(a, c);//
s/== 0x10000000ull/== 0x10000001ull/
s/0x0FFFFFFFull) != 0/0x07FFFFFFull) != 0/
s/vdup_n_u32(0x00800000u)/vdup_n_u32(0u)/
s/!= ~0ull;/== 5;/
s/if (BZ_CASI_NUNCA(!igual)) return bits(v);//
s/|| BZ_CASI_NUNCA(noNumero(u))//
ERRORES
  [ $mal != "$antes" ] || bien "encuentra los $n errores puestos a propósito"
else
  for o in "$CAL" "-O2"; do hacer "$H" "$o" && bien "compila con ${o%% *}" || fallo "no compila con $o"; done
  echo "  (sin UNICORN: no se ejecuta, solo se compila)"
fi
COMPARA=decimales bash "$REPO/scripts/probar_pagina4k.sh" "$N" || mal=1
[ $mal = 0 ] && echo "DECIMALES: TODO BIEN" || { echo "DECIMALES: HAY FALLOS"; exit 1; }
