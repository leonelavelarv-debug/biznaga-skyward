#!/usr/bin/env bash
# Prueba el experimento sin Docker, sin el juego y sin consola: un docker de mentira anota qué
# se montaría, y un ejecutable de mentira ensucia lo que puede. Comprueba que la instalación
# estable, sus volúmenes, la carpeta de WiiCompiled y la partida quedan igual.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
mal=0; bien() { echo "  bien  $*"; }; fallo() { echo "  FALLA $*"; mal=1; }
suma() { (cd "$1" && find . -type f -print0 | sort -z | xargs -0 sha256sum | sha256sum); }
# --- PC
O="$T/biznaga-skyward"; X="$T/biznaga-skyward-h700-pgo"; W="$T/tk/third_party/wiicompiled-tuna"; R="$W/runtime-biznaga-soue01"; G="$W/generated-biznaga-soue01/build_shards"
mkdir -p "$O/config/SOUE01" "$O/salida" "$R/src/hle/"{gx_tuna,audio,os,input} "$R/include" "$R/tuna_gx" "$G" "$T/bin" "$T/vol"
cp -r "$REPO" "$X"; rm -rf "$X/.git" "$X/salida-exp"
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
    s=""; v=""; p=""; for a; do case "$a" in *:/salida) s="${a%:/salida}" ;; VARIANTE=*) v="${a#*=}" ;; DIRECCIONES=*) p="${a#*=}" ;; esac; done
    [ -n "$s" ] || exit 0
    [ ! -e "$DOCKER_FALLA" ] || { echo "falló"; exit 1; }
    declare -A en; for a; do case "$a" in *:ro) b="${a%:ro}"; en["${b#*:}"]="${b%%:*}" ;; ESPERO=*) e="${a#*=}" ;; esac; done
    n=0; while read -r h f; do [ -n "$f" ] || continue; r="$f"
      for k in "${!en[@]}"; do case "$f" in "$k") r="${en[$k]}" ;; "$k"/*) r="${en[$k]}${f#"$k"}" ;; esac; done
      [ "$(sha256sum < "$r" | cut -d" " -f1)" = "$h" ] || { echo "distinto: $f"; exit 1; }; n=$((n + 1)); done <<< "$e"
    echo "comprobados $n $(printf '%s\n' "${en[@]}" | grep -o 'montaje-[0-9-]*' | sort -u)" >> "$DOCKER_LOG"
    echo "bin $v" > "$s/biznagaskyward"; [ "$p" = 1 ] && k=900 || k=2000
    echo "las 1000 funciones más usadas ocupan $k KiB seguidos" ;;
esac
D
chmod +x "$T/bin/docker"; export PATH="$T/bin:$PATH" DOCKER_LOG="$T/docker.log" DOCKER_VOL="$T/vol" DOCKER_FALLA="$T/nocompila" WS="$W"
touch "$T/vol/biznaga-soue01-aarch64"; : > "$DOCKER_LOG"
o1=$(suma "$O"); w1=$(suma "$W")
bash "$X/scripts/experimento.sh" SOUE01 > "$T/exp.txt" 2>&1 && bien "compila A y B" || { fallo "experimento.sh"; tail -20 "$T/exp.txt"; }
[ "$o1" = "$(suma "$O")" ] && bien "tu carpeta de siempre no cambia" || fallo "cambió $O"
[ "$w1" = "$(suma "$W")" ] && bien "la carpeta de WiiCompiled no cambia" || fallo "cambió $W"
grep -q "biznaga-soue01-aarch64:/build" "$DOCKER_LOG" && fallo "compila en el volumen estable" || bien "no compila en el volumen estable"
[ "$(grep -c "biznaga-soue01-aarch64:/a:ro" "$DOCKER_LOG")" = 2 ] && bien "lo clona en solo lectura, una vez por variante" || fallo "clonado: $(grep -c ':/a:ro' "$DOCKER_LOG")"
[ "$(grep "^comprobados" "$DOCKER_LOG" | awk '$2 > 30 && $3 ~ /montaje/' | sort -u | wc -l)" = 2 ] && bien "cada compilación monta una carpeta nueva y comprueba todos los archivos" || fallo "comprobación: $(grep ^comprobados "$DOCKER_LOG")"
touch "$T/nocompila"; bash "$X/scripts/experimento.sh" SOUE01 B > "$T/x.txt" 2>&1 && fallo "no avisó del fallo" || { [ ! -e "$X/salida-exp/B/biznagaskyward" ] && grep -q "No despliegues" "$T/x.txt" && bien "si no compila, avisa y no deja el ejecutable viejo" || fallo "quedó el ejecutable viejo"; }; rm "$T/nocompila"
grep -q "PAGINA4K=1 -e DECIMALES=1 -e DIRECCIONES=0 -e VARIANTE=A-normal " "$DOCKER_LOG" && grep -q "PAGINA4K=1 -e DECIMALES=1 -e DIRECCIONES=1 -e VARIANTE=B-direcciones " "$DOCKER_LOG" && grep -q "accesos con la dirección compartida" "$X/salida-exp/B/construir.txt" && ! grep -q "accesos con la dirección compartida" "$X/salida-exp/A/construir.txt" && bien "A como la normal, B con las direcciones compartidas" || fallo "opciones de A y B"
grep -q "B ocupa un 55 % menos" "$X/salida-exp/comparacion.txt" && bien "compara lo que ocupan" || { fallo "comparación"; cat "$X/salida-exp/comparacion.txt"; }
WS="$W" bash "$X/scripts/experimento.sh" SOUP01 > "$T/x.txt" 2>&1 && fallo "aceptó SOUP01" || bien "SOUP01 se rechaza: $(tail -1 "$T/x.txt" | cut -c1-60)…"
( cd "$O" && mkdir -p scripts && cp "$X/scripts/experimento.sh" scripts/ && bash scripts/experimento.sh SOUE01 > "$T/x.txt" 2>&1 ) && fallo "corrió en la carpeta estable" || bien "en la carpeta estable se niega"
bash "$X/scripts/experimento.sh" SOUE01 borrar >/dev/null && [ -f "$T/vol/biznaga-soue01-aarch64" ] && [ "$(ls "$T/vol" | wc -l)" = 1 ] && bien "borrar deja el volumen estable" || fallo "borrar"
# Sin opciones nuevas, construir.sh pide lo mismo que antes.
: > "$DOCKER_LOG"; ( cd "$X" && CFG="$O/config/SOUE01" bash scripts/construir.sh SOUE01 > "$T/n.txt" 2>&1 ) || true
grep -q "PAGINA4K=1 -e DECIMALES=1 -e DIRECCIONES=0 -e VARIANTE= " "$DOCKER_LOG" && grep -q "biznaga-soue01-aarch64:/build" "$DOCKER_LOG" && bien "construir.sh normal: opción apagada y volumen de siempre" || { fallo "construir.sh normal"; tail -5 "$T/n.txt"; }
# --- consola
P="$T/ports"; N="$P/biznagaskyward"; E="$P/biznagaskyward-exp"
mkdir -p "$N/UserData/nand" "$N/cache" "$N/data/"{sys,files} "$E/ayuda-mpls"
printf 'SOUE01' > "$N/data/sys/boot.bin"; for f in sys/fst.bin sys/main.dol files/rels.arc; do echo x > "$N/data/$f"; done
echo SOUE01 | tee "$N/juego.txt" "$N/UserData/disco.txt" > "$E/juego.txt"; echo original > "$N/UserData/nand/partida"; echo s > "$N/cache/shaders"; echo registro > "$N/launcher.log"
cp "$REPO/port/biznagaskyward/"{configurar.sh,gpu.sh,Config.plantilla.toml} "$E/"; cp "$REPO/port/experimento/"{correr.sh,serie.sh,env.experimento.txt} "$E/"; cp "$REPO/port/Biznaga Skyward.sh" "$E/lanzador.sh"; cp "$REPO/port/experimento/Biznaga EXP"*.sh "$P/"
for v in A B; do cat > "$E/biznagaskyward.$v" <<J
#!/bin/bash
echo "variante de prueba: $v escala=\$BIZNAGA_ESCALA partida=\$(cat "\$TUNA_GAMEDIR/UserData/nand/partida")"
grep dvd_root "\$TUNA_GAMEDIR/UserData/Config.toml"
echo "cambiada por $v" > "\$TUNA_GAMEDIR/UserData/nand/partida"; echo nuevo > "\$TUNA_CACHE/shaders"
[ -z "\$BIZNAGA_GUION_GRABAR" ] || { [ -e "$T/nograba" ] || echo guion > "\$BIZNAGA_GUION_GRABAR"; }
[ -z "\$BIZNAGA_GUION" ] || { echo $v >> "$T/orden"
  if [ -e "$T/cuelga" ]; then rm "$T/cuelga"; sleep 60 & wait \$!; exit 0; fi
  if [ -e "$T/corta" ]; then echo "INFO: [tuna-ss] Select + Start: saliendo"; exit 0; fi
  if [ -s "$T/falla" ]; then sed -i 1d "$T/falla"; echo "[guion] FALLA: de prueba"; exit 0; fi
  echo "[guion] en el sitio: mide \$BIZNAGA_GUION_SEGUNDOS s"; echo "[guion] fin"; }
J
done
n1=$(suma "$N")
for e in "A actual" "B direcciones" "A actual"; do HOME="$T" bash "$P/Biznaga EXP $e.sh" >/dev/null 2>&1 || fallo "Biznaga EXP $e"; done
[ "$n1" = "$(suma "$N")" ] && bien "la instalación normal, su partida y su registro no cambian" || fallo "cambió la instalación normal"
[ "$(ls "$E/registros" | cut -c1-4 | tr '\n' ' ')" = "01-A 02-B 03-A " ] && bien "un registro por partida, en orden" || fallo "registros: $(ls "$E/registros")"
[ "$(cat "$E/registros/"*.log | grep -c 'escala=100 partida=original')" = 3 ] && bien "cada arranque empieza con la misma partida y opciones" || { fallo "partida u opciones"; tail -n 5 "$E/registros/"*.log; }
grep -q "dvd_root = \"$N/data\"" "$E/registros/"01-*.log && bien "lee el disco de la instalación normal" || fallo "disco"
# La serie automática.
export SERIE_DESCANSO=0 SERIE_SEGUNDOS=5 SERIE_MAXIMO=30
serie() { : > "$T/orden"; HOME="$T" bash "$P/Biznaga EXP $1.sh" >/dev/null 2>&1 || true; cat "$E/ESTADO.txt"; }
[[ "$(serie "2 prueba automatica")" == "PARADO: falta grabar"* ]] && bien "sin grabar la entrada, no empieza" || fallo "serie sin guion"
touch "$T/nograba"; [[ "$(serie "1 grabar entrada")" == "PARADO: no se grabó"* ]] && bien "avisa si no se grabó" || fallo "grabar mal"; rm "$T/nograba"
[ "$(serie "1 grabar entrada")" = GRABADO ] && [ -s "$E/guion.bin" ] && bien "graba la entrada" || fallo "grabar"
[ "$(serie "2 prueba automatica")" = LISTO ] && [ "$(tr -d '\n' < "$T/orden")" = ABBAAB ] && [ "$(ls "$E"/registros/*.log | wc -l)" = 6 ] && bien "juega A B B A A B y deja seis registros" || fallo "serie: $(cat "$E/ESTADO.txt") $(tr -d '\n' < "$T/orden")"
[ "$(find "$E/registros" -path '*antes-*' -name '*.log' | wc -l)" -ge 5 ] && bien "los registros de antes se apartan, no se borran" || fallo "registros viejos"
echo 1 > "$T/falla"; [ "$(serie "2 prueba automatica")" = LISTO ] && [ "$(tr -d '\n' < "$T/orden")" = AABBAAB ] && [ "$(ls "$E"/registros/*.log | wc -l)" = 6 ] && bien "repite la que falla y sigue" || fallo "repetir: $(cat "$E/ESTADO.txt") $(tr -d '\n' < "$T/orden")"
printf '1\n2\n' > "$T/falla"; [ "$(serie "2 prueba automatica")" = "PARADO: A falló dos veces: [guion] FALLA: de prueba" ] && bien "a la segunda se para y dice por qué" || fallo "dos fallos: $(cat "$E/ESTADO.txt")"
touch "$T/corta"; [[ "$(serie "2 prueba automatica")" == "PARADO: cortaste"* ]] && [ "$(wc -l < "$T/orden")" = 1 ] && bien "Select + Start corta la serie" || fallo "cortar"; rm "$T/corta"
touch "$T/cuelga"; [ "$(SERIE_MAXIMO=2 serie "2 prueba automatica")" = LISTO ] && bien "un juego colgado se cierra y se repite" || fallo "colgado: $(cat "$E/ESTADO.txt")"
[ "$n1" = "$(suma "$N")" ] && bien "tras la serie, la instalación normal sigue igual" || fallo "la serie cambió la instalación normal"
cp "$REPO/port/Biznaga Skyward.sh" "$P/"; cp "$E/biznagaskyward.A" "$N/biznagaskyward"; cp "$REPO/port/biznagaskyward/"{configurar.sh,gpu.sh,Config.plantilla.toml} "$N/"
HOME="$T" bash "$P/Biznaga Skyward.sh" >/dev/null 2>&1; grep -q "cambiada por A" "$N/UserData/nand/partida" && bien "el lanzador normal sigue usando su carpeta" || fallo "lanzador normal"
[ $mal = 0 ] && echo "EXPERIMENTO: TODO BIEN" || { echo "EXPERIMENTO: HAY FALLOS"; exit 1; }
