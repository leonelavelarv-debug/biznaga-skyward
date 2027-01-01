#!/usr/bin/env bash
# Prueba construir_pitaya.sh sin Docker ni el juego, con un programa de la Wii de seis instrucciones.
#   PITAYA=/ruta/pitaya bash scripts/probar_pitaya.sh      (hace falta g++)
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"; PITAYA="${PITAYA:-$(dirname "$REPO")/pitaya}"
[ -f "$PITAYA/rt/wiicompiled.cpp" ] || { echo "no encuentro Pitaya en $PITAYA"; exit 1; }
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
B="$T/biznaga-skyward"; X="$B-pitaya"; W="$T/tk/third_party/wiicompiled-tuna"; I=biznaga-soue01
mkdir -p "$X" "$T/bin" "$T/vol" "$B/config/SOUE01" "$B-switch/salida-switch" "$T/pre"; cp -r "$REPO/"{biznaga,plataforma,scripts} "$X/"
python3 - "$W" "$I" "$T/pre/main_rels.dol" <<'P'
import os,struct,sys
W,i,dol=sys.argv[1:]; R='%s/runtime-%s/src/hle'%(W,i); G='%s/generated-%s/build_shards'%(W,i)
t={'audio/ax_effects.cpp':'','os/tuna_ss_%s.cpp'%i:'PPC_NATIVE_OVERRIDE_VOID(80004010, Vieja, (), ());','os/tuna_rel_%s.inc'%i:'','input/pad.cpp':'','gx_tuna/gx_tuna.cpp':'',
   'os/os_x.cpp':'PPC_NATIVE_OVERRIDE(8000400C, Enlazada, uint32_t, (), ());\n// PPC_NATIVE_OVERRIDE(80004014, Comentada, x, (), ());\nPPC_NATIVE_OVERRIDE(80004018, SinEnlazar, x, (), ());\nPPC_NATIVE_OVERRIDE(8000401C, OS__DisableInterrupts_801a65ac, int32_t, (), ());',
   'gx/gx.cpp':'PPC_NATIVE_OVERRIDE(80004014, Enlazada, x, (), ());'}
for f,s in t.items(): os.makedirs(os.path.dirname(R+'/'+f),exist_ok=True); open(R+'/'+f,'w').write(s+'\n')
os.makedirs(G); open(G+'/shards.cmake','w').write('set(MKW_BASE_COMMON_SHARDS\n)\n')
os.makedirs('%s/projects/%s'%(W,i)); open('%s/projects/%s/MAP.txt'%(W,i),'w').write('# x\n80004000 inicio\n80004008 fn_80004008\n8000400c a\n80004010 b\n80004014 c\n80004018 d\n8000401c e\n')
c=[0x48000009,0x4E800020]+[0x4E800020]*6
h=bytearray(0x100); struct.pack_into('>I',h,0,0x100); struct.pack_into('>I',h,0x48,0x80004000); struct.pack_into('>I',h,0x90,4*len(c)); struct.pack_into('>I',h,0xE0,0x80004000)
open(dol,'wb').write(bytes(h)+struct.pack('>%dI'%len(c),*c))
P
for p in eco mando selector listas; do cat > "$X/plataforma/runtime/$p.py" <<'P'
import sys
a=sys.argv; g='gx_tuna' in a[1]
open(a[a.index('-o')+1],'w').write('#include "tuna_gx.h"\ntuna_gx_libre\n    sDl = DisplayList{a, b};\n    sDl.active = false;\n' if g else 'PPC_NATIVE_OVERRIDE_VOID(80004010, Nueva, (), ());\n' if 'tuna_ss' in a[1] else '')
if '--pad' in a: open(a[a.index('--pad')+1],'w').write('')
P
done
echo "drawBefore__3d2dFv = .text:0x80004008; // type:function" > "$B/config/SOUE01/symbols.txt"
printf '1000 Enlazada\n1800 OS__DisableInterrupts_801a65ac\n2000 _Z5Nuevav\n' > "$B-switch/salida-switch/simbolos.txt"
cat > "$T/bin/docker" <<'D'
#!/bin/bash
echo "docker $*" >> "$DOCKER_LOG"
case "$1 $2" in
  "volume inspect") [ -f "$DOCKER_VOL/$3" ] ;;
  "volume create") touch "$DOCKER_VOL/$3" ;;
  run*) for a; do case "$a" in *:/salida) s="${a%:/salida}" ;; *:/pitaya:ro) p="${a%:/pitaya:ro}" ;; esac; done
    [ -n "${s:-}" ] || exit 0
    echo nuevo > "$s/biznagaskyward"; rm -rf "$DOCKER_VOL/../visto"; cp -r "${p:?sin Pitaya}" "$DOCKER_VOL/../visto"
    printf '10000 pit_f_80004000\n10040 pit_f_80004008\n20000 func_80004000\n2000c func_80004008\n9000000 func_80009999\n' > "$s/simbolos.txt" ;;
esac
D
chmod +x "$T/bin/docker"; export PATH="$T/bin:$PATH" DOCKER_LOG="$T/log" DOCKER_VOL="$T/vol" WS="$W" PRE="$T/pre" ANTERIOR="$T/no" PITAYA
unset PAGINA4K DECIMALES CALIENTES CAMINO SALIDA CFG VOL_EXP LIMPIAR ORIGEN 2>/dev/null || true
suma() { (cd "$1" && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum); }
W1=$(suma "$W"); B1=$(suma "$B")
bash "$X/scripts/construir_pitaya.sh" SOUE01 > "$T/sal" 2>&1 && fallo "siguió sin ningún volumen" || { grep -q "no existe el volumen" "$T/sal" && bien "sin volumen, lo dice" || { fallo "mensaje"; tail -5 "$T/sal"; }; }
touch "$T/vol/biznaga-switch-soue01"
bash "$X/scripts/construir_pitaya.sh" SOUE01 > "$T/sal" 2>&1 && bien "compila hasta el final" || { fallo "construir_pitaya.sh"; tail -15 "$T/sal"; exit 1; }
A="$X/salida-pitaya/pitaya/ajustes.txt"
[ "$(grep -o '^fuera [0-9A-F]*' "$A" | sort | tr '\n' ' ')" = "fuera 80004008 fuera 8000400C fuera 80004010 " ] && bien "pasan por el motor el desvío y las nativas enlazadas; ni comentadas, ni sin enlazar, ni las de Aurora" || { fallo "ajustes:"; cat "$A"; }
grep -q "^directa 8000401C pit_m_cortar" "$A" && bien "las interrupciones no salen al motor" || fallo "directas"
grep -q "Nueva" "$A" && bien "lee la versión nueva de lo que se monta encima" || fallo "leyó la vieja"
[ -s "$T/visto/juego.o" ] && [ -f "$T/visto/rt/puente.S" ] && [ -f "$T/visto/rt/wiicompiled.S" ] && [ -f "$T/visto/rt/macros.inc" ] && [ -f "$T/visto/src/ppc.hpp" ] && bien "el contenedor recibe el código traducido y lo que lo rodea" || fallo "falta algo en /pitaya"
grep -q "e PITDIR=/pitaya " "$T/log" && grep -q -- "-e CAL= " "$T/log" && grep -q "D_MATRIZ=00000000" "$T/log" && grep -q "biznaga-switch-soue01:/build" "$T/log" && bien "usa el volumen de la rama de los controles, sin las funciones juntas" || fallo "opciones: $(grep -o 'PITDIR=[^ ]*' "$T/log")"
grep -q "2 funciones de Pitaya.*1 siguen siendo de WiiCompiled" "$T/sal" && bien "cuenta lo que queda de WiiCompiled" || fallo "revisar"
[ "$(grep -c 'pit_w_lista(sDl.active)' "$X"/salida-pitaya/montaje-*/gx_tuna.cpp)" = 2 ] && bien "la cola se aparta al grabar listas" || fallo "listas"
[ "$W1" = "$(suma "$W")" ] && [ "$B1" = "$(suma "$B")" ] && bien "WiiCompiled y la carpeta de siempre no cambian" || fallo "cambió algo de fuera"
[ $mal = 0 ] && echo "PITAYA: TODO BIEN"; exit $mal
