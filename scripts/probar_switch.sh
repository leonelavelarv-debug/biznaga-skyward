#!/usr/bin/env bash
# Prueba la carpeta aparte de esta rama (construir_switch.sh, port/switch) sin Docker, sin el juego y sin consola: un docker de mentira anota qué
# se montaría, y un ejecutable de mentira ensucia lo que puede. Comprueba que la instalación
# estable, sus volúmenes, la carpeta de WiiCompiled y la partida quedan igual.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
suma() { (cd "$1" && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum); }
# --- PC
O="$T/biznaga-skyward"; X="$T/biznaga-skyward-switch"; W="$T/tk/third_party/wiicompiled-tuna"; R="$W/runtime-biznaga-soue01"; G="$W/generated-biznaga-soue01/build_shards"
mkdir -p "$O/config/SOUE01" "$O/salida" "$R/src/hle/"{gx_tuna,audio,os,input} "$R/include" "$R/tuna_gx" "$G" "$T/bin" "$T/vol"
cp -r "$REPO" "$X"; rm -rf "$X/.git" "$X/salida-switch"
echo 'drawBefore__3d2dFv = .text:0x80001000; // type:function' > "$O/config/SOUE01/symbols.txt"; echo estable > "$O/salida/biznagaskyward"
for f in gx_tuna/gx_tuna.cpp audio/ax_effects.cpp os/tuna_ss_biznaga-soue01.cpp os/tuna_rel_biznaga-soue01.inc input/pad.cpp; do echo "// $f" > "$R/src/hle/$f"; done
echo x > "$R/tuna_gx/viejo.cpp"; echo x > "$R/include/tuna_ss_input.h"
# Fragmentos con las funciones de la lista real, para que orden.py las encuentre.
python3 - "$X/plataforma/orden/SOUE01.txt" "$G" <<'P'
import re,sys
d=sorted({m[0] for l in open(sys.argv[1]) if (m:=re.match(r'func_[0-9A-F]{8}',l))})
open(sys.argv[2]+'/s.cpp','w').write('// x\n'+''.join('#line 1 "%s.cpp"\nextern "C" void %s(CpuContext* ctx)\n{\n}\n'%(f,f) for f in d)+'#undef MKW_STATIC_TRANSLATED_CALL\n')
open(sys.argv[2]+'/shards.cmake','w').write('set(MKW_BASE_COMMON_SHARDS\n  "%s/s.cpp"\n)\n'%sys.argv[2])
P
# Los parches del runtime necesitan el runtime real; aquí basta con que respeten -o.
for p in listas eco mando selector; do cat > "$X/plataforma/runtime/$p.py" <<'P'
import sys
a=sys.argv; o=a[a.index('-o')+1] if '-o' in a else a[1]
open(o,'w').write('parcheado')
if '--pad' in a: open(a[a.index('--pad')+1],'w').write('parcheado')
P
done
cat > "$T/bin/docker" <<'D'
#!/bin/bash
echo "docker $*" >> "$DOCKER_LOG"
case "$1 $2" in
  "volume inspect") [ -f "$DOCKER_VOL/$3" ] ;;
  "volume create") touch "$DOCKER_VOL/$3" ;;
  "volume rm") shift 3; for v; do rm -f "$DOCKER_VOL/$v"; done ;;
  "image inspect") ;;
  run*) for a; do case "$a" in *du\ -sm*) echo "1000 90000"; exit 0 ;; esac; done
    s=""; v=""; p=""; for a; do case "$a" in *:/salida) s="${a%:/salida}" ;; VARIANTE=*) v="${a#*=}" ;; esac; done
    [ -n "$s" ] || exit 0
    [ ! -e "$DOCKER_FALLA" ] || { echo "falló"; exit 1; }
    declare -A en; for a; do case "$a" in *:ro) b="${a%:ro}"; en["${b#*:}"]="${b%%:*}" ;; ESPERO=*) e="${a#*=}" ;; esac; done
    n=0; while read -r h f; do [ -n "$f" ] || continue; r="$f"
      for k in "${!en[@]}"; do case "$f" in "$k") r="${en[$k]}" ;; "$k"/*) r="${en[$k]}${f#"$k"}" ;; esac; done
      [ "$(sha256sum < "$r" | cut -d" " -f1)" = "$h" ] || { echo "distinto: $f"; exit 1; }; n=$((n + 1)); done <<< "$e"
    echo "comprobados $n $(printf '%s\n' "${en[@]}" | grep -o 'montaje-[0-9-]*' | sort -u)" >> "$DOCKER_LOG"
    echo "bin $v" > "$s/biznagaskyward"; echo "ejecutable de la 0.2.23, variante $v" ;;
esac
D
chmod +x "$T/bin/docker"; export PATH="$T/bin:$PATH" DOCKER_LOG="$T/docker.log" DOCKER_VOL="$T/vol" DOCKER_FALLA="$T/nocompila" WS="$W"
touch "$T/vol/biznaga-soue01-aarch64"; : > "$DOCKER_LOG"
o1=$(suma "$O"); w1=$(suma "$W"); C="$X/scripts/construir_switch.sh"
bash "$C" SOUE01 > "$T/c.txt" 2>&1 && [ "$(cat "$X/salida-switch/biznagaskyward")" = "bin B-switch" ] && bien "compila la rama" || { fallo "construir_switch.sh"; tail -20 "$T/c.txt"; }
[ "$o1" = "$(suma "$O")" ] && [ "$w1" = "$(suma "$W")" ] && bien "ni tu carpeta de siempre ni la de WiiCompiled cambian" || fallo "cambió una carpeta ajena"
grep -q "biznaga-soue01-aarch64:/build" "$DOCKER_LOG" && fallo "compila en el volumen estable" || bien "no compila en el volumen estable"
[ "$(grep -c "biznaga-soue01-aarch64:/a:ro" "$DOCKER_LOG")" = 1 ] && grep -q "biznaga-switch-soue01:/build" "$DOCKER_LOG" && bien "lo clona en solo lectura y usa el suyo" || fallo "volumen: $(grep -o '[^ ]*:/build' "$DOCKER_LOG")"
grep -q -- "-e VARIANTE=B-switch " "$DOCKER_LOG" && grep -q -- "-e PAGINA4K=1 -e DECIMALES=1 " "$DOCKER_LOG" && bien "lleva las optimizaciones del H700 de la 0.2.23" || fallo "opciones"
bash "$C" SOUE01 > "$T/c.txt" 2>&1 && [ "$(grep -c "biznaga-soue01-aarch64:/a:ro" "$DOCKER_LOG")" = 1 ] && bien "la segunda vez reutiliza su volumen" || fallo "segunda compilación"
touch "$T/nocompila"; bash "$C" SOUE01 > "$T/x.txt" 2>&1 && fallo "no avisó del fallo" || { [ ! -e "$X/salida-switch/biznagaskyward" ] && grep -q "No despliegues" "$T/x.txt" && bien "si no compila, avisa y no deja el ejecutable viejo" || fallo "quedó el ejecutable viejo"; }; rm "$T/nocompila"
( cd "$O" && mkdir -p scripts && cp "$C" scripts/ && bash scripts/construir_switch.sh SOUE01 > "$T/x.txt" 2>&1 ) && fallo "corrió en la carpeta estable" || bien "en la carpeta estable se niega"; rm -r "$O/scripts"
bash "$C" SOUE01 borrar >/dev/null && [ "$(ls "$T/vol")" = biznaga-soue01-aarch64 ] && bien "borrar deja el volumen estable" || fallo "borrar"
# --- consola
P="$T/ports"; N="$P/biznagaskyward"; S="$P/biznagaskyward-switch"; E="$S/prueba"
mkdir -p "$N/UserData/nand" "$N/cache" "$N/data/"{sys,files} "$E/ayuda-mpls"
printf 'SOUE01' > "$N/data/sys/boot.bin"; for f in sys/fst.bin sys/main.dol files/rels.arc; do echo x > "$N/data/$f"; done
echo SOUE01 | tee "$N/juego.txt" "$N/UserData/disco.txt" "$S/juego.txt" > "$E/juego.txt"; echo original > "$N/UserData/nand/partida"; echo s > "$N/cache/shaders"; echo registro > "$N/launcher.log"
printf 'TUNA_SS_MENU_VEL=70\nBIZNAGA_CONTROLES=clasico\n' > "$N/env.txt"
for d in "$S" "$E"; do cp "$REPO/port/biznagaskyward/"{configurar.sh,gpu.sh,Config.plantilla.toml} "$d/"; cp "$REPO/port/Biznaga Skyward.sh" "$d/lanzador.sh"; done
cp "$REPO/port/switch/jugar.sh" "$S/"; cp "$REPO/port/switch/"{correr.sh,serie.sh,env.prueba.txt} "$E/"; cp "$REPO/port/switch/Biznaga Switch"*.sh "$P/"
juego() { cat > "$2" <<J
#!/bin/bash
echo "variante de prueba: $1 escala=\$BIZNAGA_ESCALA vel=\$TUNA_SS_MENU_VEL ctl=\$BIZNAGA_CONTROLES partida=\$(cat "\$TUNA_GAMEDIR/UserData/nand/partida")"
grep dvd_root "\$TUNA_GAMEDIR/UserData/Config.toml"
echo "cambiada por $1" > "\$TUNA_GAMEDIR/UserData/nand/partida"; echo nuevo > "\$TUNA_CACHE/shaders"
[ -z "\$BIZNAGA_GUION_GRABAR" ] || { [ -e "$T/nograba" ] || echo guion > "\$BIZNAGA_GUION_GRABAR"; }
[ -z "\$BIZNAGA_GUION" ] || { g=$1; [ "\$BIZNAGA_GUION_GIRO" != 1 ] || g=g; echo \$g >> "$T/orden"
  if [ -e "$T/cuelga" ]; then rm "$T/cuelga"; sleep 60 & wait \$!; exit 0; fi
  if [ -e "$T/corta" ]; then echo "INFO: [tuna-ss] Select + Start: saliendo"; exit 0; fi
  if [ -s "$T/falla" ]; then sed -i 1d "$T/falla"; echo "[guion] FALLA: de prueba"; exit 0; fi
  echo "[guion] en el sitio: mide \$BIZNAGA_GUION_SEGUNDOS s"; echo "[guion] fin"; }
J
}
juego A "$E/biznagaskyward.A"; juego B "$S/biznagaskyward"
abre() { HOME="$T" bash "$P/Biznaga Switch$1.sh" >/dev/null 2>&1; }
n1=$(suma "$N")
abre "" && grep -q "escala= vel=70 ctl= partida=original" "$S/launcher.log" && bien "para jugar: parte de una copia de tu partida y de tus ajustes" || { fallo "jugar"; tail -5 "$S/launcher.log"; }
grep -q "dvd_root = \"$N/data\"" "$S/launcher.log" && bien "lee el disco de la instalación normal" || fallo "disco"
abre "" && grep -q "partida=cambiada por B" "$S/launcher.log" && bien "lo que guardas jugando se conserva para la próxima" || fallo "no conserva la partida"
export SERIE_DESCANSO=0 SERIE_SEGUNDOS=5 SERIE_MAXIMO=30
s1=$(suma "$S/UserData")
serie() { : > "$T/orden"; abre " $1" || true; cat "$E/ESTADO.txt"; }
O7() { tr -d '\n' < "$T/orden"; }
[[ "$(serie "2 prueba automatica")" == "PARADO: falta grabar"* ]] && bien "sin grabar la entrada, no empieza" || fallo "serie sin guion"
touch "$T/nograba"; [[ "$(serie "1 grabar entrada")" == "PARADO: no se grabó"* ]] && bien "avisa si no se grabó" || fallo "grabar mal"; rm "$T/nograba"
[ "$(serie "1 grabar entrada")" = GRABADO ] && [ -s "$E/guion.bin" ] && bien "graba la entrada" || fallo "grabar"
rm -rf "$E/guion.bin" "$E/partida"; mkdir -p "$P/biznagaskyward-exp"; cp -r "$N/UserData" "$P/biznagaskyward-exp/partida"; echo "de entonces" > "$P/biznagaskyward-exp/partida/nand/partida"; echo guion > "$P/biznagaskyward-exp/guion.bin"; x1=$(suma "$P/biznagaskyward-exp")
[ "$(serie "2 prueba automatica")" = LISTO ] && [ "$(O7)" = ABBAABg ] && [ "$(ls "$E"/registros/*.log | wc -l)" = 6 ] && [ "$(ls "$E"/registros/giro | wc -l)" = 1 ] && bien "juega A B B A A B y una más girando la cámara" || fallo "serie: $(cat "$E/ESTADO.txt") $(O7)"
[ "$(cat "$E"/registros/*.log | grep -c 'escala=100 .*partida=de entonces')" = 6 ] && [ "$x1" = "$(suma "$P/biznagaskyward-exp")" ] && bien "aprovecha la entrada de la prueba de velocidad, con su partida, sin tocarla" || fallo "guion de la otra prueba"
echo 1 > "$T/falla"; [ "$(serie "2 prueba automatica")" = LISTO ] && [ "$(O7)" = AABBAABg ] && [ "$(ls "$E"/registros/*.log | wc -l)" = 6 ] && bien "repite la que falla y sigue" || fallo "repetir: $(cat "$E/ESTADO.txt") $(O7)"
[ "$(find "$E/registros" -path '*antes-*' -name '*.log' | wc -l)" -ge 7 ] && bien "los registros de antes se apartan, no se borran" || fallo "registros viejos"
printf '1\n2\n' > "$T/falla"; [ "$(serie "2 prueba automatica")" = "PARADO: A falló dos veces: [guion] FALLA: de prueba" ] && bien "a la segunda se para y dice por qué" || fallo "dos fallos: $(cat "$E/ESTADO.txt")"
touch "$T/corta"; [[ "$(serie "2 prueba automatica")" == "PARADO: cortaste"* ]] && [ "$(wc -l < "$T/orden")" = 1 ] && bien "Select + Start corta la serie" || fallo "cortar"; rm "$T/corta"
touch "$T/cuelga"; [ "$(SERIE_MAXIMO=2 serie "2 prueba automatica")" = LISTO ] && bien "un juego colgado se cierra y se repite" || fallo "colgado: $(cat "$E/ESTADO.txt")"
[ "$n1" = "$(suma "$N")" ] && [ "$s1" = "$(suma "$S/UserData")" ] && bien "ni la instalación normal ni tu partida de Biznaga Switch cambian con la prueba" || fallo "la serie cambió una partida"
cp "$REPO/port/Biznaga Skyward.sh" "$P/"; cp "$E/biznagaskyward.A" "$N/biznagaskyward"; cp "$REPO/port/biznagaskyward/"{configurar.sh,gpu.sh,Config.plantilla.toml} "$N/"
HOME="$T" bash "$P/Biznaga Skyward.sh" >/dev/null 2>&1; grep -q "cambiada por A" "$N/UserData/nand/partida" && bien "el lanzador normal sigue usando su carpeta" || fallo "lanzador normal"
[ $mal = 0 ] && echo "RAMA APARTE: TODO BIEN" || { echo "RAMA APARTE: HAY FALLOS"; exit 1; }
