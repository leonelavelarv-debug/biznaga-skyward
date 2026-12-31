#!/usr/bin/env bash
# Prueba de los controles sin el juego ni la consola: ejecuta el código real del mando.
#   bash scripts/probar_mando.sh          (python3 y g++ o clang++)
# No valida gráficos (eso es probar.sh) ni sustituye probarlo en la consola.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
CXX="${CXX:-$(command -v g++ || command -v clang++)}"
python3 - "$REPO/plataforma/runtime" "$T" <<'P'
import sys, pathlib
sys.dont_write_bytecode = True
sys.path.insert(0, sys.argv[1])
import ss_input as s
d = pathlib.Path(sys.argv[2])
for n, t in {"tuna_ss_input.h": s.HEADER, "captura.inc": s.PAD_CAPTURE, "acceso.inc": s.PAD_ACCESSOR, "remoto.inc": s.CPP}.items():
    (d / n).write_text(t, encoding="utf-8")
P
"$CXX" -std=c++20 -O1 -w ${BANDERAS:-} -I"$T" -I"$REPO/plataforma/pruebas" "$REPO/plataforma/pruebas/mando.cpp" -o "$T/mando"
limpio() { env -u BIZNAGA_CONTROLES -u TUNA_SS_ESPADA -u TUNA_PAD_LAYOUT -u TUNA_PAD_SWAP_AB -u TUNA_DEBUG -u TUNA_SS_CORTE -u TUNA_SS_PELICARO -u TUNA_ZONA_DER -u TUNA_SS_MENU_VEL "$@"; }
mal=0
echo "== el esquema switch"; limpio "$T/mando" todo 2>"$T/log" || { mal=1; tail -5 "$T/log"; }
corto() { printf '  %-46s' "$1"; shift; limpio "$@" "$T/mando" todo 2>/dev/null | tail -1 | grep "TODO BIEN" || { mal=1; echo MAL; }; }
echo "== las mismas pruebas, con lo que no debe cambiar nada"
corto "con el depurador" TUNA_DEBUG=1
corto "con las variables de los perfiles viejos" BIZNAGA_CONTROLES=clasico TUNA_SS_ESPADA=botones TUNA_PAD_LAYOUT=xbox TUNA_PAD_SWAP_AB=1 TUNA_SS_CORTE=antes
corto "un disco sin los rótulos confirmados" PRUEBA_SIN_ROTULOS=1

echo "== qué controles salen en cada caso"
MARCA="[ss-pad] controles=switch"; HACE="L2=fija L1=cámara R1=alforja A=acción R3=estocada L3=escudo"
espera() {  # nombre, registro, salida
  if [ "$(grep -cF "$MARCA" "$2")" = 1 ] && grep -qF "$HACE" "$3"; then printf '  bien  %s\n' "$1"
  else mal=1; printf '  MAL   %s\n' "$1"; grep -h "controles=" "$2" || true; cat "$3"; fi
}
binario() { local n="$1"; shift; limpio "$@" "$T/mando" >"$T/sal" 2>"$T/log"; espera "binario: $n" "$T/log" "$T/sal"; }
binario "sin nada" A=1
for v in BIZNAGA_CONTROLES=dolphin BIZNAGA_CONTROLES=clasico BIZNAGA_CONTROLES=raro TUNA_SS_ESPADA=natural TUNA_SS_ESPADA=stick TUNA_SS_ESPADA=botones TUNA_PAD_LAYOUT=xbox TUNA_PAD_SWAP_AB=1 TUNA_DEBUG=1; do binario "$v" "$v"; done

# El lanzador de verdad, con un disco y un ejecutable de mentira.
P="$T/ports"; J="$P/biznagaskyward"; mkdir -p "$J/data/sys" "$J/data/files"
cp "$REPO/port/Biznaga Skyward.sh" "$P/"; cp -r "$REPO/port/biznagaskyward/." "$J/"
printf 'SOUE01' > "$J/data/sys/boot.bin"; printf 'SOUE01\n' > "$J/juego.txt"
for f in sys/fst.bin sys/main.dol files/rels.arc; do echo x > "$J/data/$f"; done
printf '#!/bin/bash\nexit 0\n' > "$J/gpu.sh"; cp "$J/gpu.sh" "$J/configurar.sh"; cp "$T/mando" "$J/biznagaskyward"
suma() { (cd "$J"; md5sum env.txt layout.txt 2>&1 || true); }
lanzador() {  # nombre, contenido de env.txt ('-' = no existe), layout.txt
  rm -f "$J/env.txt" "$J/layout.txt"; [ "$2" = - ] || printf '%b' "$2" > "$J/env.txt"; [ -z "${3:-}" ] || echo "$3" > "$J/layout.txt"
  local antes; antes=$(suma)
  TUNA_SS_ESPADA=botones BIZNAGA_CONTROLES=clasico HOME="$T" bash "$P/Biznaga Skyward.sh" >/dev/null 2>&1 || true
  espera "lanzador: $1" "$J/launcher.log" "$J/launcher.log"
  [ "$antes" = "$(suma)" ] || { mal=1; echo "  MAL   cambió un archivo del usuario"; }
}
lanzador "instalación limpia, sin env.txt" -
lanzador "env.txt vacío" ''
lanzador "el ejemplo tal cual" "$(cat "$REPO/port/biznagaskyward/env.ejemplo.txt")\n"
lanzador "natural y letras Xbox" 'TUNA_SS_ESPADA=natural\r\nTUNA_PAD_LAYOUT=xbox\r\n'
lanzador "layout.txt xbox" - xbox
lanzador "stick" 'TUNA_SS_ESPADA=stick\n'
lanzador "botones, cortes de antes y letras giradas" 'TUNA_SS_ESPADA=botones\nTUNA_SS_CORTE=antes\nTUNA_PAD_SWAP_AB=1\n' nintendo
lanzador "clasico" 'BIZNAGA_CONTROLES=clasico\nTUNA_DEBUG=1\n'
grep -q "ya no se usa: BIZNAGA_CONTROLES=clasico" "$J/launcher.log" && grep -q "env.txt: TUNA_DEBUG=1" "$J/launcher.log" || { mal=1; echo "  MAL   el registro no dice qué se ignora"; }
lanzador "calibración: se conserva" 'TUNA_SS_MENU_VEL=70\nTUNA_ZONA_DER=20\nTUNA_SS_INVERTIR_Y=0\nTUNA_SS_PELICARO=normal\nTUNA_SS_IDIOMA=es\n'
[ "$(grep -c "^env.txt: TUNA_" "$J/launcher.log")" = 5 ] || { mal=1; echo "  MAL   se perdió un ajuste"; }
[ $mal = 0 ] && echo "CONTROLES: TODO BIEN" || { echo "CONTROLES: HAY FALLOS"; exit 1; }
