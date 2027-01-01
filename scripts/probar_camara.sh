#!/usr/bin/env bash
# Prueba de la cámara libre (L1 + stick derecho) sin el juego.
#   bash scripts/probar_camara.sh                       cuentas y cuarto simulado
#   WS=/ruta/wiicompiled-tuna bash scripts/probar_camara.sh   y además el desvío de verdad
# Lo que no puede decir: que el juego pase por aquí. Eso lo dice launcher.log de la consola,
# con «[camara] primera vez: L1 y el derecho giran la cámara».
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
CXX="${CXX:-$(command -v g++ || command -v clang++)}"
P="$REPO/plataforma/pruebas"; mal=0
echo "== cuentas e integración con un juego simulado"
"$CXX" -std=c++20 -O2 -Wall -I"$REPO/biznaga/src" "$P/camara.cpp" -o "$T/camara"; "$T/camara" || mal=1
"$CXX" -std=c++20 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -w -I"$REPO/biznaga/src" "$P/camara.cpp" -o "$T/camara_san"
"$T/camara_san" > "$T/san.txt" 2>&1 && echo "  lo mismo con comprobación de memoria: bien" || { mal=1; tail -5 "$T/san.txt"; }

INC="${WS:-}/runtime/include"
CLANG="$(command -v clang++-18 || command -v clang++ || true)"
if [ ! -f "$INC/guest_abi/dispatch.h" ] || [ -z "$CLANG" ]; then echo "== el desvío de puente_ss.cpp: sin WiiCompiled (WS=) o sin clang no se prueba aquí"; else
  echo "== el desvío de puente_ss.cpp, enlazado con --wrap"
  D=(-DBIZNAGA_CON_CAMARA -DBIZNAGA_CAMARA_DIR=8007EAD0 -DBIZNAGA_PONVISTA=0x80082020u -DBIZNAGA_CRUZA=0x8007F6B0u -DBIZNAGA_APARTA=0x8007FE10u -DBIZNAGA_SIGUE=0x805A0EC8u -DBIZNAGA_CONTROL_DIR=802CF550 -DBIZNAGA_ROTULOS=0x80575478u -DBIZNAGA_ACCION=0x80575468u -DBIZNAGA_NORMAL=0x805B7E00u -DBIZNAGA_ORDEN_DIR=8009CF10 -DBIZNAGA_AVANZA_DIR=8009D060 -DBIZNAGA_EVENTOS=0x80575378u -DBIZNAGA_LISTA_ACTORES=0x805B84FCu -DBIZNAGA_SUELTA_DIR=80047780)
  O=(-std=gnu++20 -O2 -w -DTARGET_PC -DMKW_TRANSLATED_GUEST_REGION=0 -I"$REPO/biznaga/src" -I"$REPO/biznaga/include" -I"$INC")
  B="${TMPDIR:-/tmp}/biznaga-pruebas"; G=(); command -v ninja >/dev/null && G=(-G Ninja)
  cmake -S "$REPO/biznaga" -B "$B" "${G[@]}" -DBIZNAGA_PRUEBAS=ON ${BIZNAGA_CMAKE:-} >/dev/null && cmake --build "$B" --target biznaga -j "$(nproc)" >/dev/null
  "$CLANG" "${O[@]}" "${D[@]}" -c "$REPO/biznaga/src/puente_ss.cpp" -o "$T/puente.o"
  "$CLANG" "${O[@]}" -DJUEGO -c "$P/camara_puente.cpp" -o "$T/juego.o"
  "$CLANG" "${O[@]}" -c "$P/camara_puente.cpp" -o "$T/prueba.o"
  "$CLANG" "${O[@]}" -c "$P/camara_tabla.cpp" -o "$T/tabla.o"
  GL=$(sed -n 's/^BIZNAGA_\(GLES\|EGL\):FILEPATH=//p' "$B/CMakeCache.txt")   # solo para enlazar: no se dibuja nada
  "$CLANG" "$T/prueba.o" "$T/tabla.o" "$T/juego.o" "$T/puente.o" "$B/libbiznaga.a" -o "$T/puente" -Wl,--wrap=func_8007EAD0 -Wl,--wrap=func_802CF550 -Wl,--wrap=func_8009CF10 -Wl,--wrap=func_8009D060 -Wl,--wrap=func_80047780 -Wl,--wrap=_Z17InvokeIndirectCpujP10CpuContext $GL -lpthread
  "$T/puente" 2>"$T/log" || { mal=1; tail -5 "$T/log"; }
  grep -q "primera vez: L1" "$T/log" && [ "$(grep -c "\[camara\]" "$T/log")" -lt 12 ] || { mal=1; echo "  MAL   el registro"; cat "$T/log"; }
  grep -q "«KikwiFi» lleva 10 s" "$T/log" && grep -q "perfil=311.*orden=MOVE.*SIN ACABAR" "$T/log" && grep -q "orden=WAIT.*acabada" "$T/log" && grep -q "pide seguir; faltaban 1" "$T/log" && grep -q "empieza «KikwiFi»" "$T/log" && grep -q "^.escena. MOVE perfil=311" "$T/log" && [ "$(grep -c "cerca: .*perfil=234" "$T/log")" -ge 2 ] && grep -q "se sigue solo; faltaban 1" "$T/log" && grep -q "=actor311 80a02000+000" "$T/log" && ! grep -q "perfil=77" "$T/log" && echo "  una escena parada queda en el registro y se puede seguir: bien" || { mal=1; echo "  MAL   la escena parada"; grep escena "$T/log"; }
  BIZNAGA_GIRO=0 "$T/puente" 2>/dev/null | grep -q "sin el arreglo: 14 pasos, mira a -125.7, estado 1" && grep -q "sigue hasta acabar" "$T/log" && echo "  el giro del kikwi: sin el arreglo se para igual que en la consola (14 pasos, -125,7°); con él, acaba" || { mal=1; echo "  MAL   el giro del kikwi"; BIZNAGA_GIRO=0 "$T/puente" 2>/dev/null | grep arreglo; }
  # Apagada, la prueba del giro tiene que fallar y el juego no debe recibir ni una llamada.
  BIZNAGA_CAMARA=0 "$T/puente" >"$T/no.txt" 2>/dev/null || true
  grep -q "FALLA.*nCruza == 15" "$T/no.txt" && ! grep -q "gpr\|antes" "$T/no.txt" && echo "  BIZNAGA_CAMARA=0 deja la del juego: bien" || { mal=1; echo "  MAL   BIZNAGA_CAMARA=0"; }
fi
[ $mal = 0 ] && echo "CÁMARA: TODO BIEN" || { echo "CÁMARA: HAY FALLOS"; exit 1; }
