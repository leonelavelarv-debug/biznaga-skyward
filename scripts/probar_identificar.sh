#!/usr/bin/env bash
# Prueba identificar.sh con un juego inventado: oculta nombres y mira si los recupera. Necesita clang, lld y llvm.
set -euo pipefail
R="$(cd "$(dirname "$0")/.." && pwd)"; T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
P="$R/plataforma/pruebas"; B="$T/biznaga-skyward"; X="$B-pitaya"; C="$B/config/SOUE01"
clang++ --target=powerpc-unknown-eabi -mcpu=750 -O1 -ffreestanding -fno-builtin -fno-pic -fno-rtti -fno-exceptions -fno-use-cxa-atexit -ffp-contract=off -fno-inline -w -c "$P/identificar.cpp" -o "$T/j.o"
printf 'SECTIONS { . = 0x80005000; .text : { *(.text*) } . = 0x80100000; .rodata : { *(.rodata*) } .data : { *(.data*) *(.ctors) *(.init_array*) } .bss : { *(.sbss*) *(.bss*) *(COMMON) } /DISCARD/ : { *(.comment) *(.eh_frame*) } }' > "$T/j.ld"
ld.lld -T "$T/j.ld" -e _start "$T/j.o" -o "$T/j.elf"
mkdir -p "$X/salida-pitaya" "$B/config" "$T/pre"; cp -r "$R/plataforma" "$R/scripts" "$X/"
python3 "$P/identificar_dol.py" "$T" "$C" execute__5ZorroFv draw__4LoroFv create__5TapirFv cuentaB siete GXBegin haceLoro__Fv vacio__4BaseFv iniA ejeA finA iniB ejeB finB
mv "$C/j.dol" "$T/pre/main_rels.dol"
dir() { python3 -c "import json,sys; print(next(k for k,v in json.load(open('$C/verdad.json')).items() if v==sys.argv[1]))" "$1"; }
printf '100 pit_f_%s 0 0 100 0 0 0\n60 pit_f_%s 0 0 0 60 0 0\n40 pit_texto 0 40 0 0 0 0\n' "$(dir execute__5ZorroFv)" "$(dir GXBegin)" > "$X/salida-pitaya/launcher.log"
corre() { PRE="$T/pre" WS="$T/no" ANTERIOR="$T/no" bash "$X/scripts/identificar.sh" SOUE01 "$@"; }
S1=$(cd "$B" && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum)
corre > "$T/sal" || { fallo "identificar.sh"; cat "$T/sal"; exit 1; }
F="$X/salida-identificar/funciones.txt"; V="$X/salida-identificar/sin_nombre.tsv"
pide() { grep -qP "^$(dir "$1")\t.*\t$2\t$3\t" "$V" && bien "$2" || { fallo "$1: $(grep "^$(dir "$1")" "$V")"; }; }
pide execute__5ZorroFv Zorro::execute segura; pide draw__4LoroFv Loro::draw segura; pide create__5TapirFv Tapir::create segura
pide cuentaB cuentaA segura; pide iniA Zorro::initializeState_Espera segura; pide ejeA Zorro::executeState_Espera segura; pide finA Zorro::finalizeState_Espera segura
pide vacio__4BaseFv 'Base::\?' 'solo la clase'
grep -qP "^$(dir siete)\t.*\tdevuelve 7\t" "$V" && grep -qP "^$(dir GXBegin)\t.*cola gráfica" "$V" && bien "dice qué hacen las que no puede nombrar" || fallo "qué hace"
grep -q "deducción segura    acierta 100.0 %" "$F" && bien "a ciegas acierta las que tienen nombre" || { fallo "a ciegas"; grep acierta "$F"; }
grep -q "50.0 %  $(dir execute__5ZorroFv)\|50.00 %  $(dir execute__5ZorroFv)" "$F" && grep -q "20.0 %  llamadas a métodos" "$F" && bien "reparte el tiempo del registro" || { fallo "tiempo"; head -20 "$F"; }
corre 0x$(dir draw__4LoroFv) | grep -q "Loro::draw   (deducción: segura" && bien "una sola función" || fallo "--una"
# Lo mismo como módulo: direcciones desde cero y rel_slots.json.
M="$C/rels/prueba"; mkdir -p "$M"; python3 - "$C" "$T/pre/rel_slots.json" <<'PY'
import json,re,sys
c,s=sys.argv[1:]; b={'.text':0x80005000,'.data':0x80100000}
t=open(c+'/symbols.txt').read(); open(c+'/rels/prueba/symbols.txt','w').write(re.sub(r'(\.\w+):0x(\w+)',lambda m:'%s:0x%08X'%(m[1],int(m[2],16)-b[m[1]]),t))
p=open(c+'/splits.txt').read(); p=p.replace('type:code align:16\n','type:code align:16\n\t.data       type:data align:8\n')
open(c+'/rels/prueba/splits.txt','w').write(re.sub(r'(start|end):0x(\w+)',lambda m:'%s:0x%08X'%(m[1],int(m[2],16)-b['.text']),p))
open(c+'/symbols.txt','w').write(''); open(c+'/splits.txt','w').write('Sections:\n')
json.dump({'modulos':[{'nombre':'prueba','secciones':[{'indice':1,'dir':'80005000','tipo':'codigo'},{'indice':4,'dir':'80100000','tipo':'datos'}]}]},open(s,'w'))
PY
cp "$V" "$T/antes"; corre > "$T/sal2" && cmp -s "$V" "$T/antes" && bien "igual dentro de un módulo" || { fallo "módulos"; diff "$V" "$T/antes" | head -5; }
rm "$X/salida-pitaya/launcher.log" "$T/pre/main_rels.dol"; corre > "$T/sal3" && grep -q "sin registro" "$T/sal3" && grep -q "sin el código del disco" "$T/sal3" && bien "sin disco ni registro lo dice y sigue" || fallo "sin disco"
[ $mal = 0 ] && echo "IDENTIFICAR: TODO BIEN"; exit $mal
