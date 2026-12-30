#!/usr/bin/env bash
# Pruebas del diagnóstico de fallos de un cuadro (BIZNAGA_GLITCH), sin el juego.
#   bash scripts/probar_glitch.sh            las pruebas
#   bash scripts/probar_glitch.sh CARPETA    y deja ahí los incidentes sintéticos
# Necesita lo mismo que probar.sh; la parte de la ventana, además, SDL2 y Xvfb.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
B="${TMPDIR:-/tmp}/biznaga-pruebas"
G=(); command -v ninja >/dev/null && G=(-G Ninja)
cmake -S "$REPO/biznaga" -B "$B" "${G[@]}" -DBIZNAGA_PRUEBAS=ON ${BIZNAGA_CMAKE:-} >/dev/null
OBJ=(prueba_glitch prueba_glitch_gles)
grep -qs ventana_glitch "$B/CMakeFiles/TargetDirectories.txt" && OBJ+=(ventana_glitch)
cmake --build "$B" --target "${OBJ[@]}" -j "$(nproc)"
mal=0
D="${1:-}"; [ -z "$D" ] || mkdir -p "$D"
echo "== historial, detector, incidentes y escritor"
"$B/prueba_glitch" ${D:+"$D/deterministas"} 2>"$B/glitch.log" || mal=1
echo "== lectura en OpenGL ES y recorrido completo"
rc=0; EGL_PLATFORM="${EGL_PLATFORM:-surfaceless}" "$B/prueba_glitch_gles" ${D:+"$D/gles"} 2>"$B/glitch_gles.log" || rc=$?
[ $rc = 0 ] || [ $rc = 77 ] || mal=1

echo "== con la ventana"
if [ ! -x "$B/ventana_glitch" ] || ! command -v xvfb-run >/dev/null; then echo "  sin SDL2 o sin Xvfb: no se prueba aquí"; else
  V="$(mktemp -d)"; trap 'rm -rf "$V"' EXIT
  correr() {  # nombre, guion, opciones...
    local n="$1" g="$2"; shift 2
    (cd "$V" && env -u EGL_PLATFORM -u BIZNAGA_GLITCH -u BIZNAGA_FOTOS -u TUNA_DEBUG BIZNAGA_PERFIL=0 "$@" timeout 90 xvfb-run -a "$B/ventana_glitch" "$V/$n" "$g" >"$V/$n.log" 2>&1) || true   # xvfb-run junta las dos salidas
  }
  hay() { grep -qF -- "$2" "$V/$1.log"; }
  paq() { ls "$V/$1/Capturas/Glitches" 2>/dev/null | wc -l; }
  fotos() { ls "$V/$1/Capturas"/*.bmp 2>/dev/null | grep -vc '_luz\|olas' || true; }
  ver() { if eval "$2"; then echo "  bien  $1"; else mal=1; echo "  MAL   $1"; fi; }
  correr apagado '..r.jQ' TUNA_DEBUG=1
  ver "apagado: nada en el registro ni en la tarjeta" '! hay apagado "[glitch]" && [ ! -d "$V/apagado/Capturas/Glitches" ]'
  ver "apagado con depuración: R3 hace la foto de siempre" '[ "$(fotos apagado)" -ge 1 ]'
  ver "apagado: L3 + R3 cambia el salto" 'hay apagado "salto de dibujo: apagado"'
  correr nodep '..r.F..' BIZNAGA_GLITCH=1
  ver "sin depuración: R3 no marca ni hace foto, F11 sí" '[ "$(paq nodep)" = 1 ] && [ "$(fotos nodep)" = 0 ] && [ "$(grep -c "marca manual" "$V/nodep.log")" = 1 ]'
  correr marca '...r..' BIZNAGA_GLITCH=1 TUNA_DEBUG=1
  ver "modo 1 con depuración: R3 marca y no hace foto" '[ "$(paq marca)" = 1 ] && [ "$(fotos marca)" = 0 ] && hay marca "guardado"'
  for e in dolphin clasico; do
    correr juntos_$e '...j.k.' BIZNAGA_GLITCH=1 TUNA_DEBUG=1 $([ $e = clasico ] && echo PRUEBA_CLASICO=1 || echo NADA=1)
    ver "$e: L3 + R3 en los dos órdenes cambia el salto y no guarda nada" '[ "$(paq juntos_'$e')" = 0 ] && [ "$(grep -c "salto de dibujo:" "$V/juntos_'$e'.log")" = 2 ]'
  done
  correr auto '...D...D.' BIZNAGA_GLITCH=2 BIZNAGA_GLITCH_MAX=1
  ver "modo 2: encuentra el cuadro roto y respeta el tope" '[ "$(paq auto)" = 1 ] && hay auto "sospechosa" && grep -q "SOSPECHOSA" "$V"/auto/Capturas/Glitches/*/cuadros.csv'
  correr ancho '...D..' BIZNAGA_GLITCH=2 BIZNAGA_GLITCH_ANCHO=160
  ver "miniaturas de 160x120" '[ "$(paq ancho)" = 1 ] && hay ancho "160x120"'
  correr foto '...x..' BIZNAGA_GLITCH=2
  ver "F12 sigue haciendo la foto normal, marcada como intervenida" '[ "$(fotos foto)" = 1 ] && [ "$(paq foto)" = 1 ] && awk -F, "NR>1 && \$10==1 {n++} END {exit n!=1}" "$V"/foto/Capturas/Glitches/*/cuadros.csv'
  correr sonda '...F..' BIZNAGA_GLITCH=2 BIZNAGA_SONDA=1
  ver "con la sonda: avisa y no analiza esos cuadros" 'hay sonda "no se analizan" && ! hay sonda "candidato en"'
  correr salida '...S' BIZNAGA_GLITCH=2 TUNA_DEBUG=1
  ver "salir a mitad de un incidente: $(grep -o 'cerrar tardó.*' "$V/salida.log" || echo '?')" 'hay salida "sale 1" && [ "$(paq salida)" = 1 ] && ! ls "$V"/salida/Capturas/Glitches/*/INCOMPLETO.txt >/dev/null 2>&1 && grep -q "AUSENTES\|Guardadas: 35" "$V"/salida/Capturas/Glitches/*/incidente.txt'
  [ $mal = 0 ] || { for f in "$V"/*.log; do echo "-- $f"; tail -n 4 "$f" | cut -c1-260; done; }
  [ -z "$D" ] || cp -r "$V/auto/Capturas/Glitches" "$D/ventana"
fi
[ $mal = 0 ] && echo "DIAGNÓSTICO: TODO BIEN" || { echo "DIAGNÓSTICO: HAY FALLOS"; exit 1; }
