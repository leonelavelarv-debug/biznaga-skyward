#!/usr/bin/env bash
# Prueba de BIZNAGA_DIRECCIONES sin el juego.
#   WS=/ruta/wiicompiled-tuna UNICORN=/ruta/unicorn bash scripts/probar_direcciones.sh [clases]
#  1. orden.py cambia solo lo que debe en el texto del traductor.
#  2. Cada acceso contra el de WiiCompiled: mismos bytes, mismo valor y mismas llamadas a la GPU,
#     en todas las zonas de memoria y en los bordes de la GPU. VUELTAS=n las repite más.
#  3. Errores puestos a propósito: la prueba 2 tiene que encontrarlos todos.
#  4. Funciones con forma de juego, con y sin la opción: misma memoria final y menos código.
# Sin UNICORN (el emulador de ARM64) solo se compila.
set -euo pipefail
N="${1:-12}"; [[ $N =~ ^[0-9]+$ ]] || { echo "uso: probar_direcciones.sh [clases]" >&2; exit 2; }
set --
source "$(dirname "$0")/comun.sh"
[ -f "$WS/runtime/include/guest_abi/flat_memory.h" ] || falla "no encuentro WiiCompiled en $WS"
BANCO="$REPO/plataforma/pruebas/banco"; H="$REPO/biznaga/include/biznaga_direcciones.h"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
python3 - "$REPO/plataforma" <<'P' && bien "orden.py cambia solo el primer argumento de memoria" || fallo "orden.py"
import sys; sys.path.insert(0, sys.argv[1]); sys.dont_write_bytecode = True
import orden
CASOS = {
 'r5 = MemoryInline::FlatRead32((r4 + 8));': 'r5 = MemoryInline::FlatRead32(bz_mem::D<8>{r4});',
 'x = MemoryInline::FlatReadFloat64((ctx->gpr[11] + -8));': 'x = MemoryInline::FlatReadFloat64(bz_mem::D<-8>{ctx->gpr[11]});',
 'MemoryInline::FlatWriteRamFloat64((cached_r1 + 40), cached_f31);': 'MemoryInline::FlatWriteRamFloat64(bz_mem::D<40, true>{cached_r1}, cached_f31);',
 'MemoryInline::FlatWrite32((r4 + 8), MemoryInline::FlatRead32((r10 + 4)));': 'MemoryInline::FlatWrite32(bz_mem::D<8>{r4}, MemoryInline::FlatRead32(bz_mem::D<4>{r10}));',
 'MemoryInline::FlatWriteFloat32((r3 + 4), bz_dec::mitad(f1.d));': 'MemoryInline::FlatWriteFloat32(bz_mem::D<4>{r3}, bz_dec::mitad(f1.d));',
 'f1.d = PPC_PsqLInline<0u, 0u>(ctx, (r3 + 8));': 'f1.d = PPC_PsqLInline<0u, 0u>(ctx, bz_mem::D<8>{r3});',
 'PPC_PsqStGqrInline<1u, 5u>(ctx, gqr_5, (r3 + 8), f1.d);': 'PPC_PsqStGqrInline<1u, 5u>(ctx, gqr_5, bz_mem::D<8>{r3}, f1.d);',
 'PPC_PsqLKnownStackInline<0u, 0u, 0x00000000u>(ctx, (r1 + 16))': 'PPC_PsqLKnownStackInline<0u, 0u, 0x00000000u>(ctx, bz_mem::D<16, true>{r1})',
}
IGUAL = ['MemoryInline::FlatRead32(r3)', 'MemoryInline::FlatRead32((r3 + r4))', 'MemoryInline::FlatRead32((r3 + 40000))', 'MemoryInline::FlatRead32(0x80400000u)',
 'MemoryInline::ReadResolved32(range_0, 8u, (r3 + 8))', 'r5 = (r4 + 8);', 'MemoryInline::FlatWrite32(r4, (r5 + 8));', 'PPC_PsqLResolvedInline<0u, 0u>(ctx, range_0, 8u, (r3 + 8))',
 'MemoryInline::FlatRead32(((r3 + 8) + r4))', 'MemoryInline::ResolveRangeHost((r3 + 8), 0, 48u, true, false)']
for a, b in list(CASOS.items()) + [(x, x) for x in IGUAL]:
    c = orden.DIRECCION.sub(orden.compartir, a)
    if c != b: sys.exit('%s\n   da %s' % (a, c))
P
# Encabezados de esta PC para compilar a ARM64: solo cambia lo que depende de la máquina.
mkdir -p "$T/enc/bits" "$T/enc/gnu" "$T/h"
printf '#define __WORDSIZE 64\n#define __WORDSIZE_TIME64_COMPAT32 0\n#define __SYSCALL_WORDSIZE 64\n' > "$T/enc/bits/wordsize.h"
for f in stubs stubs-32 stubs-64; do : > "$T/enc/gnu/$f.h"; done
V="$(ls /usr/include/c++ | sort -V | tail -1)"; M="$(gcc -dumpmachine)"
ARM="--target=aarch64-linux-gnu -mcpu=cortex-a53 -std=gnu++20 -O2 -DNDEBUG -DTARGET_PC -DMKW_TRANSLATED_GUEST_REGION=0 -DMKW_GUEST_FLAT_FIXED_PAGE_SIZE=1 -fno-fast-math -ffp-contract=off -fno-slp-vectorize -mllvm -hot-cold-split=true -w -fno-pic -fno-pie -fno-stack-protector -U_FORTIFY_SOURCE -mno-outline-atomics -I$T/enc -isystem /usr/include/c++/$V -isystem /usr/include/$M/c++/$V -isystem /usr/include/$M"
CAL="-Os -mllvm -inline-threshold=225"
hacer() {  # encabezado opciones
  cp "$1" "$T/h/biznaga_direcciones.h"; cp "$REPO/biznaga/include/biznaga_decimales.h" "$T/h/"
  clang++-18 $ARM $2 -I"$WS/runtime/include" -I"$T/h" -c "$BANCO/prueba_direcciones.cpp" -o "$T/p.o" || return 1
  ld.lld-18 -static -nostdlib -e principal -z muldefs --unresolved-symbols=ignore-all -z max-page-size=4096 "$T/p.o" -o "$T/p.elf"
}
if [ -n "${UNICORN:-}" ]; then
  L="$UNICORN/b"
  gcc -O2 -w -I"$UNICORN/include" "$BANCO/emular_decimales.c" -o "$T/emular" -Wl,--start-group "$L"/libunicorn-static.a "$L"/libunicorn-common.a "$L"/libaarch64-softmmu.a "$L"/libunicorn.a -Wl,--end-group -lpthread -lm
  for o in "$CAL" "-O2"; do
    hacer "$H" "$o" || falla "no compila con $o"
    r=$("$T/emular" "$T/p.elf" "${VUELTAS:-600}" | tail -1) || true
    [[ $r == IGUAL* ]] && bien "mismos bits con ${o%% *}: $r" || fallo "$o: $r"
  done
  n=0; antes=$mal
  while IFS= read -r m; do
    sed "$m" "$H" > "$T/mutado.h"; n=$((n + 1))
    if cmp -s "$H" "$T/mutado.h"; then fallo "el error $n ya no se puede poner: $m"; continue; fi
    hacer "$T/mutado.h" "$CAL" || { fallo "el error $n no compila"; continue; }
    r=$("$T/emular" "$T/p.elf" 200 | tail -1) || true
    [[ $r == DISTINTO* || $r == ERROR* ]] || fallo "no nota el error $n: $m"
  done <<'ERRORES'
s/kGpu = 1u << 27/kGpu = 1u << 25/
s/return !Pila \&\& (d.r \& kGpu);/return false;/
s/if constexpr (N >= 0 || Pila)/if constexpr (true)/
s/cercaGpu(D<N, Pila> d) { return quizaGpu(d); }/cercaGpu(D<N, Pila>) { return false; }/
s/return base(d.r) + N;/return base(d.r) + (N \& 0x7FFF);/
s/vrev32_u8(vreinterpret_u8_u32(v))/vrev16_u8(vreinterpret_u8_u32(v))/
s/bz_mem::lejos32(a, v)/bz_mem::lejos8(a, v)/
ERRORES
  [ $mal != "$antes" ] || bien "encuentra los $n errores puestos a propósito"
else
  for o in "$CAL" "-O2"; do hacer "$H" "$o" && bien "compila con ${o%% *}" || fallo "no compila con $o"; done
  echo "  (sin UNICORN: no se ejecuta, solo se compila)"
fi
COMPARA=direcciones bash "$REPO/scripts/probar_pagina4k.sh" "$N" || mal=1
[ $mal = 0 ] && echo "DIRECCIONES: TODO BIEN" || { echo "DIRECCIONES: HAY FALLOS"; exit 1; }
