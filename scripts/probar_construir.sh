#!/usr/bin/env bash
# Prueba construir.sh sin Docker ni el juego: un docker de mentira comprueba lo que se monta.
#   bash scripts/probar_construir.sh
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
suma() { (cd "$1" && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum); }
X="$T/biznaga-skyward"; W="$T/tk/third_party/wiicompiled-tuna"
mkdir -p "$X" "$T/bin" "$T/vol"; cp -r "$REPO/"{biznaga,plataforma,scripts} "$X/"
# Dos runtimes: el propio de SOUE01 (completo) y el de tuna-skyward de SOUP01 (rápido).
python3 - "$X/plataforma/orden/SOUE01.txt" "$W" <<'P'
import os,re,sys
W=sys.argv[2]; d=sorted({m[0] for l in open(sys.argv[1]) if (m:=re.match(r'func_[0-9A-F]{8}',l))})
for i in ('biznaga-soue01','skyward-soup01'):
    R='%s/runtime-%s'%(W,i); G='%s/generated-%s/build_shards'%(W,i)
    for f in ('gx_tuna/gx_tuna.cpp','audio/ax_effects.cpp','os/tuna_ss_%s.cpp'%i,'os/tuna_rel_%s.inc'%i,'input/pad.cpp'):
        os.makedirs(os.path.dirname('%s/src/hle/%s'%(R,f)),exist_ok=True); open('%s/src/hle/%s'%(R,f),'w').write('// '+f)
    os.makedirs(G); 
    if i[0]=='s': os.makedirs(R+'/tuna_gx')
    open(G+'/s.cpp','w').write('// x\n'+''.join('#line 1 "%s.cpp"\nextern "C" void %s(CpuContext* ctx)\n{\n}\n'%(f,f) for f in d)+'#undef MKW_STATIC_TRANSLATED_CALL\n')
    open(G+'/shards.cmake','w').write('set(MKW_BASE_COMMON_SHARDS\n  "%s/s.cpp"\n)\n'%G)
P
for p in listas eco mando selector; do cat > "$X/plataforma/runtime/$p.py" <<'P'
import sys
a=sys.argv; open(a[a.index('-o')+1],'w').write('parcheado')
if '--pad' in a: open(a[a.index('--pad')+1],'w').write('parcheado')
P
done
cat > "$T/bin/docker" <<'D'
#!/bin/bash
echo "docker $*" >> "$DOCKER_LOG"
case "$1 $2" in
  "volume inspect") [ -f "$DOCKER_VOL/$3" ] ;;
  "volume create") touch "$DOCKER_VOL/$3" ;;
  run*) s=""; e=""; declare -A en
    for a; do case "$a" in *:/salida) s="${a%:/salida}" ;; *:ro) b="${a%:ro}"; en["${b#*:}"]="${b%%:*}" ;; ESPERO=*) e="${a#*=}" ;; esac; done
    [ -n "$s" ] || exit 0
    [ ! -e "$DOCKER_FALLA" ] || { echo "falló"; exit 1; }
    n=0; while read -r h f; do [ -n "$f" ] || continue; r=""
      for k in "${!en[@]}"; do case "$f" in "$k") r="${en[$k]}" ;; "$k"/*) [ -n "$r" ] || r="${en[$k]}${f#"$k"}" ;; esac; done
      [ -n "$r" ] && [ "$(sha256sum < "$r" | cut -d" " -f1)" = "$h" ] || { echo "distinto: $f"; exit 1; }; n=$((n + 1)); done <<< "$e"
    echo "comprobados $n $(printf '%s\n' "${en[@]}" | grep -c '/montaje-')" >> "$DOCKER_LOG"; echo nuevo > "$s/biznagaskyward" ;;
esac
D
chmod +x "$T/bin/docker"; export PATH="$T/bin:$PATH" DOCKER_LOG="$T/log" DOCKER_VOL="$T/vol" DOCKER_FALLA="$T/nocompila" WS="$W" ANTERIOR="$T/no"
unset PAGINA4K DECIMALES CALIENTES CAMINO SALIDA CFG VOL_EXP LIMPIAR 2>/dev/null || true
corre() { : > "$T/log"; (cd "$X" && env "$@" > "$T/sal" 2>&1); }
pide() { grep -q -- "-e PAGINA4K=$1 -e DECIMALES=$2 " "$T/log"; }
fecha() { stat -c %y "$X"/salida/montaje-*/tuna_gx/include/biznaga_decimales.h; }
W1=$(suma "$W")
corre bash scripts/construir.sh SOUE01 && pide 1 1 && grep -rq "bz_dec\|decimales" "$T/sal" && [ "$(cat "$X/salida/biznagaskyward")" = nuevo ] && bien "SOUE01: las dos mejoras van puestas sin pedirlas" || { fallo "SOUE01"; tail -5 "$T/sal"; }
n=$(cd "$REPO/biznaga" && find CMakeLists.txt include src -type f | wc -l)
grep -q "^comprobados $((n + 5)) 6$" "$T/log" && bien "monta copias nuevas y comprueba los $((n + 5)) archivos" || fallo "montaje: $(grep ^comprobados "$T/log")"
[ "$W1" = "$(suma "$W")" ] && bien "la carpeta de WiiCompiled no cambia" || fallo "cambió WiiCompiled"
m1=$(ls -d "$X"/salida/montaje-*); f1=$(fecha); sleep 1; corre DECIMALES=0 bash scripts/construir.sh SOUE01 && pide 1 0 && bien "DECIMALES=0 quita solo la de la 0.2.23" || fallo "DECIMALES=0"
[ "$f1" = "$(fecha)" ] && bien "su encabezado conserva la fecha: no recompila de más" || fallo "fecha: $f1 y $(fecha)"
echo "// cambio" >> "$X/biznaga/include/biznaga_decimales.h"; corre bash scripts/construir.sh SOUE01 && [ "$f1" != "$(fecha)" ] && bien "si el encabezado cambia, la fecha también" || fallo "fecha sin cambiar"
corre PAGINA4K=0 bash scripts/construir.sh SOUE01 && pide 0 0 && bien "PAGINA4K=0 quita las dos" || fallo "PAGINA4K=0"
corre PAGINA4K=0 DECIMALES=1 bash scripts/construir.sh SOUE01 && fallo "aceptó decimales sin páginas" || bien "decimales sin páginas se rechaza"
m2=$(ls -d "$X"/salida/montaje-*); [ "$m1" != "$m2" ] && [ "$(echo "$m2" | wc -l)" = 1 ] && bien "cada vez una carpeta nueva, sin acumularlas" || fallo "carpetas: $m2"
corre CALIENTES=0 bash scripts/construir.sh SOUE01 && pide 0 0 && bien "sin juntar funciones, tampoco va la mejora" || fallo "CALIENTES=0"
corre CALIENTES=0 PAGINA4K=1 bash scripts/construir.sh SOUE01 && fallo "aceptó una mezcla imposible" || bien "pedir la mejora sin juntar funciones se rechaza"
mv "$X/plataforma/orden.py" "$T/orden.py"; corre bash scripts/construir.sh SOUE01 && pide 0 0 && grep -q "AVISO: sale sin las mejoras" "$T/sal" && bien "si no puede juntarlas, avisa y sigue" || { fallo "sin orden.py"; tail -3 "$T/sal"; }
corre PAGINA4K=1 bash scripts/construir.sh SOUE01 && fallo "PAGINA4K=1 sin lista" || bien "si la pediste a propósito, se detiene"; mv "$T/orden.py" "$X/plataforma/orden.py"
# Cámara libre y rótulos: direcciones de symbols.txt, y la cámara con todas o con ninguna.
C="$X/config/SOUE01"; mkdir -p "$C"; cat > "$C/symbols.txt" <<'S'
execute__13dCameraGame_cFv = .text:0x8007EAD0; // type:function
setView__13dCameraGame_cFRC7CamView = .text:0x80082020; // type:function
linCrossAttentionTarget__FRC7mVec3_cRC7mVec3_cR7mVec3_c = .text:0x8007F6B0; // type:function
fn_8007FE10__FR7mVec3_cR7mVec3_cR7mVec3_cf = .text:0x8007FE10; // type:function
camHandler01 = .bss:0x805A0EC8; // type:object
sInstance__18LytDoButtonRelated = .sbss:0x80575478; // type:object
execute__17dLytControlGame_cFv = .text:0x802CF550; // type:function
sInstance__14dLytDobutton_c = .sbss:0x80575468; // type:object
StateID_Normal__17dLytControlGame_c = .bss:0x805B7E00; // type:object
getCurrentEventCommand__17ActorEventRelatedCFv = .text:0x8009CF10; // type:function
advanceNext__17ActorEventRelatedFv = .text:0x8009D060; // type:function
sInstance__12EventManager = .sbss:0x80575378; // type:object
m_executeManage__10fManager_c = .bss:0x805B84FC; // type:object
fn_80047780 = .text:0x80047780; // type:function
S
camara() { grep -q -- "-e CON_CAMARA=$1 -e D_CAMARA=$2 " "$T/log"; }
corre bash scripts/construir.sh SOUE01 && camara 1 8007EAD0 && grep -q -- "D_SIGUE=805A0EC8" "$T/log" && grep -q -- "D_ROTULOS=80575478 -e D_CONTROL=802CF550 -e D_ACCION=80575468 -e D_NORMAL=805B7E00 -e D_ORDEN=8009CF10 -e D_AVANZA=8009D060 -e D_EVENTOS=80575378 -e D_ACTORES=805B84FC -e D_SUELTA=80047780 " "$T/log" && bien "cámara libre y rótulos: direcciones del disco" || fallo "cámara: $(grep -o "CON_CAMARA.*D_SIGUE=[^ ]*" "$T/log")"
sed -i 's|^camHandler01.*|& puerto:copiada de otra región|' "$C/symbols.txt"
corre bash scripts/construir.sh SOUE01 && camara 0 00000000 && grep -q "cámara libre pendiente en este disco (SOUE01)" "$T/sal" && bien "con una dirección sin confirmar, la cámara queda pendiente y lo dice" || fallo "aceptó una dirección sin confirmar"
touch "$T/nocompila"; corre bash scripts/construir.sh SOUE01 && fallo "no avisó" || { [ ! -e "$X/salida/biznagaskyward" ] && [ -s "$X/salida/biznagaskyward.anterior" ] && bien "si no compila, desplegar no encuentra el ejecutable viejo" || fallo "quedó el viejo"; }; rm "$T/nocompila"
touch "$T/vol/tuna-skyward-aarch64"; corre bash scripts/construir.sh SOUP01 && pide 0 0 && grep -q "tuna-skyward-aarch64:/a:ro" "$T/log" && bien "SOUP01: camino rápido, como antes" || { fallo "SOUP01"; tail -5 "$T/sal"; }
[ "$W1" = "$(suma "$W")" ] && bien "WiiCompiled sigue igual" || fallo "cambió WiiCompiled"
# La comprobación de verdad, la que corre dentro del contenedor.
python3 - "$X/scripts/construir.sh" "$T/trozo.sh" <<'P'
import sys
s=open(sys.argv[1]).read(); a=s.index('  for i in 1 2 3 4 5; do'); c=s[a:s.index('  J=${JOBS:-$(nproc)}')]; assert "'" not in c
open(sys.argv[2],'w').write('set -eo pipefail\nsleep() { :; }\n'+c)
P
seq 9999 > "$T/a"; h="$(sha256sum < "$T/a" | cut -d' ' -f1)"; ESPERO="$h  $T/a"$'\n' bash "$T/trozo.sh" && bien "un archivo entero pasa" || fallo "archivo entero"
truncate -s 9000 "$T/a"; ESPERO="$h  $T/a"$'\n' bash "$T/trozo.sh" > "$T/x" 2>&1 && fallo "aceptó un archivo cortado" || { grep -q "Cierra Docker" "$T/x" && bien "un archivo cortado detiene la compilación" || fallo "mensaje"; }
[ $mal = 0 ] && echo "CONSTRUIR: TODO BIEN"; exit $mal
