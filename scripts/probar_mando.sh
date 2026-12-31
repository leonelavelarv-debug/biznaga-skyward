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
"$CXX" -std=c++20 -O1 -w ${BANDERAS:-} -DBIZNAGA_CONSOLA=1 -I"$T" -I"$REPO/plataforma/pruebas" "$REPO/plataforma/pruebas/mando.cpp" -o "$T/mando"
limpio() { env -u BIZNAGA_CONTROLES -u TUNA_SS_ESPADA -u TUNA_PAD_LAYOUT -u TUNA_PAD_SWAP_AB -u TUNA_DEBUG -u TUNA_SS_CORTE -u TUNA_SS_PELICARO -u TUNA_ZONA_DER -u TUNA_SS_MENU_VEL "$@"; }
mal=0
echo "== esquema dolphin, letras Nintendo"; limpio "$T/mando" todo 2>"$T/log" || { mal=1; tail -5 "$T/log"; }
echo "== esquema dolphin, letras Xbox";     limpio TUNA_PAD_LAYOUT=xbox "$T/mando" todo 2>/dev/null | tail -1 | grep "TODO BIEN" || mal=1
echo "== depurador"; limpio TUNA_DEBUG=1 "$T/mando" depurador 2>/dev/null || mal=1
echo "== esquema clasico, Nintendo y Xbox"; limpio BIZNAGA_CONTROLES=clasico "$T/mando" todo 2>/dev/null || mal=1
limpio BIZNAGA_CONTROLES=clasico TUNA_PAD_LAYOUT=xbox "$T/mando" todo 2>/dev/null | tail -1 | grep "TODO BIEN" || mal=1

echo "== grabar la entrada a la partida y repetirla sola"
G="$T/guion.bin"
guion() { local n="$1" quiero="$2" marca="$3"; shift 3; local rc=0; limpio BIZNAGA_GUION="$G" BIZNAGA_GUION_SEGUNDOS=20 "$T/mando" guion-repite "$@" >"$T/sal" 2>"$T/log" || rc=$?
  if [ "$rc" = "$quiero" ] && grep -q "$marca" "$T/log"; then printf '  bien  %-34s %s\n' "$n" "$(tail -1 "$T/sal")"; else mal=1; printf '  MAL   %-34s %s\n' "$n" "$(tail -1 "$T/sal")"; grep "\[guion\]" "$T/log" || true; fi; }
limpio BIZNAGA_GUION_GRABAR="$G" "$T/mando" guion-graba 2>"$T/log" >"$T/sal" && [ -s "$G" ] && echo "  bien  graba: $(grep guardado: "$T/log")" || { mal=1; echo "  MAL   grabar"; cat "$T/sal"; grep "\[guion\]" "$T/log"; }
for c in "33 0" "16 0" "50 0" "70 0" "120 0" "33 3000" "60 8000"; do guion "lee y carga: $c" 0 "\[guion\] fin" $c 500; done
guion "nadie más manda" 0 "\[guion\] fin" 33 0 500 estorbo
guion "otro sitio" 0 "FALLA: Link no está donde" 33 0 2500
guion "no llega" 1 "FALLA: no llegó" 33 300000 500
head -c 5000 "$G" > "$T/corto"; G="$T/corto" guion "archivo cortado" 1 "FALLA: no pude leer" 33 0 500

echo "== qué controles salen en cada caso"
NUEVO="L2=fija L1=C X=estocada Y=escudo R3=recentra"
espera() {  # nombre, marca de launcher.log, comportamiento (o vacío), registro, salida
  if grep -qF "$2" "$4" && { [ -z "$3" ] || grep -qF "$3" "$5"; }; then printf '  bien  %-44s %s\n' "$1" "$2"
  else mal=1; printf '  MAL   %-44s esperaba %s\n' "$1" "$2"; grep -h "controles=" "$4" || true; cat "$5"; fi
}
binario() { local n="$1" m="$2" q="$3"; shift 3; limpio "$@" "$T/mando" >"$T/sal" 2>"$T/log"; espera "binario: $n" "$m" "$q" "$T/log" "$T/sal"; }
D="[ss-pad] controles=dolphin origen=predeterminado layout=nintendo"
binario "sin nada" "$D" "$NUEVO" A=1
binario "TUNA_SS_ESPADA=natural" "$D" "$NUEVO" TUNA_SS_ESPADA=natural
binario "dolphin manda sobre stick" "controles=dolphin origen=BIZNAGA_CONTROLES" "$NUEVO" BIZNAGA_CONTROLES=dolphin TUNA_SS_ESPADA=stick
binario "clasico manda sobre botones" "controles=clasico origen=BIZNAGA_CONTROLES" "L2=B L1=fija" BIZNAGA_CONTROLES=clasico TUNA_SS_ESPADA=botones
binario "stick se respeta" "controles=stick origen=TUNA_SS_ESPADA" "" TUNA_SS_ESPADA=stick
binario "opción desconocida" "$D" "$NUEVO" BIZNAGA_CONTROLES=raro
[ "$(grep -c "BIZNAGA_CONTROLES=raro no existe" "$T/log")" = 1 ] || { mal=1; echo "  MAL   el aviso debía salir una vez"; }

# El lanzador de verdad, con un disco y un ejecutable de mentira.
P="$T/ports"; J="$P/biznagaskyward"; mkdir -p "$J/data/sys" "$J/data/files"
cp "$REPO/port/Biznaga Skyward.sh" "$P/"; cp -r "$REPO/port/biznagaskyward/." "$J/"
printf 'SOUE01' > "$J/data/sys/boot.bin"; printf 'SOUE01\n' > "$J/juego.txt"
for f in sys/fst.bin sys/main.dol files/rels.arc; do echo x > "$J/data/$f"; done
printf '#!/bin/bash\nexit 0\n' > "$J/gpu.sh"; cp "$J/gpu.sh" "$J/configurar.sh"; cp "$T/mando" "$J/biznagaskyward"
lanzador() {  # nombre, marca, comportamiento, contenido de env.txt ('-' = no existe), layout.txt
  rm -f "$J/env.txt" "$J/layout.txt"; [ "$4" = - ] || printf '%b' "$4" > "$J/env.txt"; [ -z "${5:-}" ] || echo "$5" > "$J/layout.txt"
  local antes; antes=$([ -f "$J/env.txt" ] && md5sum < "$J/env.txt" || echo no)
  TUNA_SS_ESPADA=botones BIZNAGA_CONTROLES=clasico HOME="$T" bash "$P/Biznaga Skyward.sh" >/dev/null 2>&1 || true
  espera "lanzador: $1" "$2" "$3" "$J/launcher.log" "$J/launcher.log"
  [ "$antes" = "$([ -f "$J/env.txt" ] && md5sum < "$J/env.txt" || echo no)" ] || { mal=1; echo "  MAL   cambió env.txt"; }
}
lanzador "instalación limpia, sin env.txt" "$D" "$NUEVO" -
lanzador "env.txt vacío" "$D" "$NUEVO" ''
lanzador "el ejemplo tal cual" "$D" "$NUEVO" "$(cat "$REPO/port/biznagaskyward/env.ejemplo.txt")\n"
lanzador "natural y letras Xbox" "controles=dolphin origen=predeterminado layout=xbox" "$NUEVO" 'TUNA_SS_ESPADA=natural\r\nTUNA_PAD_LAYOUT=xbox\r\n'
lanzador "layout.txt xbox" "layout=xbox" "$NUEVO" - xbox
lanzador "env.txt manda sobre layout.txt" "layout=nintendo" "$NUEVO" 'TUNA_PAD_LAYOUT=nintendo\n' xbox
lanzador "stick" "controles=stick origen=TUNA_SS_ESPADA" "" 'TUNA_SS_ESPADA=stick\n'
lanzador "botones" "controles=botones origen=TUNA_SS_ESPADA" "" 'TUNA_SS_ESPADA=botones\n'
lanzador "clasico" "controles=clasico origen=BIZNAGA_CONTROLES layout=nintendo" "L2=B L1=fija" 'BIZNAGA_CONTROLES=clasico\n'
lanzador "clasico, y luego se borra la línea" "$D" "$NUEVO" ''
[ $mal = 0 ] && echo "CONTROLES: TODO BIEN" || { echo "CONTROLES: HAY FALLOS"; exit 1; }
