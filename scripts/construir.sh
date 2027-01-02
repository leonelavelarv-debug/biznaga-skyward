#!/usr/bin/env bash
# Compila Biznaga Skyward para la RG35XX H (ARM64, KNULLI) con Docker.
#   bash scripts/construir.sh            disco europeo (SOUP01)
#   bash scripts/construir.sh SOUE01     disco de EE. UU. (siempre camino completo)
#
# Dos caminos; el guion elige:
#   rápido    ya compilaste tuna-skyward: se clona su volumen de Docker y solo
#             se compilan Biznaga y lo que la toca. tuna-skyward no cambia.
#   completo  corriste scripts/preparar.sh: compila las ~77 000 funciones
#             (muchas horas emulando ARM; si se corta, sigue donde iba).
# CAMINO=rapido|completo lo fuerza. LIMPIAR=1 borra el volumen de Biznaga.
# JOBS y SHARD_JOBS limitan las compilaciones a la vez.
# PAGINA4K=0 quita la mejora de la 0.2.22 (docs/BIZNAGA.md): vuelve a mirar el tamaño de
# página en cada acceso a memoria. Solo hace falta si algo falla: va más lento.
# DECIMALES=0 quita la de la 0.2.23: los casos raros de la coma flotante vuelven a ir dentro
# de cada operación. Los resultados son los mismos; también va más lento.
# Para una rama de pruebas: VARIANTE=nombre queda en el registro y AISLADO=1 clona el volumen
# estable en vez de usarlo.
# PITAYA=/ruta/pitaya: el código del juego lo hace Pitaya en vez de WiiCompiled (docs/PITAYA.md).
set -euo pipefail
source "$(dirname "$0")/comun.sh"
command -v docker >/dev/null || falla "falta Docker Desktop con integración WSL"
[ -d "$WS" ] || falla "no existe $WS (WS=/ruta/wiicompiled-tuna)"
WS="$(cd "$WS" && pwd)"
RAIZ="$(cd "$WS/../.." && pwd)"
hay_vol() { docker volume inspect "$1" >/dev/null 2>&1; }
ORDEN="$REPO/plataforma/orden/$JUEGO.txt"
PITAYA="${PITAYA:-}"; [ -z "$PITAYA" ] || CALIENTES=0
PIDE4K="${PAGINA4K:-}"   # sin decir nada: puesta si hay lista de funciones más usadas
if [ "${CALIENTES:-1}" != 0 ] && [ -f "$ORDEN" ]; then PAGINA4K="${PIDE4K:-1}"
elif [ "$PIDE4K" = 1 ]; then falla "PAGINA4K=1 necesita juntar las funciones más usadas (CALIENTES=0, o $JUEGO sin lista)"
else PAGINA4K=0; fi
PIDEDEC="${DECIMALES:-}"; DECIMALES="${PIDEDEC:-$PAGINA4K}"   # va encima de la anterior
[ "$DECIMALES" != 1 ] || [ "$PAGINA4K" = 1 ] || falla "DECIMALES=1 necesita PAGINA4K=1"

NUEVO="biznaga-$MIN"; VIEJO="skyward-$MIN"
if [ -z "${CAMINO:-}" ]; then
  if [ -d "$WS/runtime-$NUEVO/src" ] && [ -f "$WS/generated-$NUEVO/build_shards/shards.cmake" ]; then CAMINO=completo
  elif [ -n "$VOL_ANT" ] && [ -d "$WS/runtime-$VIEJO/src" ] && [ -f "$WS/generated-$VIEJO/build_shards/shards.cmake" ] && hay_vol "$VOL_ANT"; then CAMINO=rapido
  else falla "no hay nada traducido de $JUEGO. Corre antes: bash scripts/preparar.sh $JUEGO"; fi
fi
[ "$CAMINO" = completo ] || [ -n "$VOL_ANT" ] || falla "$JUEGO no tiene camino rápido: bash scripts/preparar.sh $JUEGO"
[ "$CAMINO" = rapido ] && ID="$VIEJO" || ID="$NUEVO"
RT="runtime-$ID"; GEN="generated-$ID"; GX="$WS/$RT/tuna_gx"
aviso "camino $CAMINO ($RT)"
if [ -n "$PITAYA" ]; then
  [ "$CAMINO" = completo ] || falla "Pitaya necesita el runtime propio de $JUEGO: bash scripts/preparar.sh $JUEGO"
  [ -f "$PITAYA/rt/wiicompiled.S" ] || falla "no encuentro Pitaya 0.3 o posterior en $PITAYA"
  DOL="$PRE/main_rels.dol"; [ -f "$DOL" ] || DOL="$WS/Assets/skyward/$JUEGO/main_rels.dol"
  [ -f "$DOL" ] || falla "no encuentro main_rels.dol en $PRE"
fi

if ! docker image inspect "$IMG" >/dev/null 2>&1; then
  docker run --privileged --rm tonistiigi/binfmt --install arm64 >/dev/null
  docker build --platform linux/arm64 -t "$IMG" - <<'D'
FROM ubuntu:24.04
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    clang-18 lld-18 llvm-18 cmake ninja-build pkg-config git ca-certificates python3 patch file \
    libsdl2-dev libgles-dev libegl-dev && rm -rf /var/lib/apt/lists/*
D
fi
[ "${LIMPIAR:-0}" = 1 ] && docker volume rm -f "$VOL" >/dev/null 2>&1 || true
if ! hay_vol "$VOL"; then
  docker volume create "$VOL" >/dev/null
  if [ "$CAMINO" = rapido ] || [ "${AISLADO:-0}" = 1 ]; then
    aviso "clonando la compilación anterior (unos minutos; ocupa lo mismo que ella)"
    docker run --rm --platform linux/arm64 -v "$VOL_ANT:/a:ro" -v "$VOL:/b" "$IMG" cp -a /a/. /b/ \
      || { docker volume rm -f "$VOL" >/dev/null; falla "no se pudo clonar el volumen (¿espacio en disco?)"; }
  fi
fi
# Biznaga y los cambios al runtime se montan encima, solo dentro del contenedor: las rutas no
# cambian, el juego no se recompila y la carpeta de WiiCompiled no se toca.
# Lo montado va en una carpeta nueva cada vez: Docker Desktop puede recordar el tamaño que
# tenía un archivo de Windows y leer cortado el nuevo. Además se comprueba antes de compilar.
MONTA=(); ESPERO=""
monta() {  # archivo, ruta en el contenedor
  touch "$1"   # más nuevo que el objeto ya compilado
  MONTA+=(-v "$1:$2:ro"); ESPERO+="$(sha256sum < "$1" | cut -d' ' -f1)  $2"$'\n'
}
if [ "$CAMINO" = rapido ]; then [ -d "$GX" ] || falla "falta $GX"; else mkdir -p "$GX"; fi
mkdir -p "$SALIDA"; rm -rf "$SALIDA"/montaje-*
M="$SALIDA/montaje-$(date +%s)-$$"; mkdir "$M"
cp -r "$REPO/biznaga" "$M/tuna_gx"
# De este encabezado dependen todas las funciones más usadas: conserva su fecha mientras no
# cambie, para no recompilarlas en cada versión.
DEC=include/biznaga_decimales.h
cmp -s "$REPO/biznaga/$DEC" "$SALIDA/decimales.ref" || cp "$REPO/biznaga/$DEC" "$SALIDA/decimales.ref"
touch -r "$SALIDA/decimales.ref" "$M/tuna_gx/$DEC"
MONTA+=(-v "$M/tuna_gx:$GX:ro")
while IFS= read -r f; do ESPERO+="$(sha256sum < "$M/tuna_gx/$f" | cut -d' ' -f1)  $GX/$f"$'\n'; done \
  < <(cd "$M/tuna_gx" && find CMakeLists.txt include src -type f | sort)
SIMB="$CFG/symbols.txt"; [ -f "$SIMB" ] || SIMB="$ANTERIOR/config/$JUEGO/symbols.txt"
PR="$REPO/plataforma/runtime"; HLE="$WS/$RT/src/hle"
# Listas de comandos que el juego fabrica (plataforma/runtime/listas.py).
if python3 "$PR/listas.py" "$HLE/gx_tuna/gx_tuna.cpp" --symbols "$SIMB" -o "$M/gx_tuna.cpp"; then
  [ -z "$PITAYA" ] || python3 "$REPO/plataforma/pitaya.py" listas "$M/gx_tuna.cpp" || falla "no pude unir la cola gráfica con Pitaya"
  monta "$M/gx_tuna.cpp" "$HLE/gx_tuna/gx_tuna.cpp"
else echo "sigo sin ese cambio"; fi
# El eco del sonido, por tandas (plataforma/runtime/eco.py).
if python3 "$PR/eco.py" "$HLE/audio/ax_effects.cpp" -o "$M/ax_effects.cpp"; then
  monta "$M/ax_effects.cpp" "$HLE/audio/ax_effects.cpp"
else echo "sigo sin ese cambio"; fi
# Cuánto espera el juego a la mezcla (plataforma/runtime/sonido.py).
if python3 "$PR/sonido.py" "$HLE/audio/ax_mix.cpp" -o "$M/ax_mix.cpp"; then
  monta "$M/ax_mix.cpp" "$HLE/audio/ax_mix.cpp"
else echo "sigo sin esa medida"; fi
# La pantalla de elegir partida (plataforma/runtime/selector.py).
if python3 "$PR/selector.py" "$HLE/os/tuna_rel_$ID.inc" -o "$M/tuna_rel.inc"; then
  monta "$M/tuna_rel.inc" "$HLE/os/tuna_rel_$ID.inc"
else echo "sigo sin ese cambio"; fi
# El mando (plataforma/runtime/mando.py). Sin él no se sigue.
python3 "$PR/mando.py" "$HLE/os/tuna_ss_$ID.cpp" -o "$M/tuna_ss.cpp" --pad "$M/pad.cpp" \
  || falla "no pude preparar los controles nuevos; el ejecutable saldría con los viejos"
monta "$M/tuna_ss.cpp" "$HLE/os/tuna_ss_$ID.cpp"; monta "$M/pad.cpp" "$HLE/input/pad.cpp"
VERSION="$(sed -n 's/^#define BIZNAGA_VERSION "\([0-9.]*\)".*/\1/p' "$REPO/biznaga/src/anfitrion.cpp" | head -1)"
# Dirección del decodificador de video en este disco, solo si está confirmada.
THP=$([ -f "$SIMB" ] && grep -v "puerto:" "$SIMB" | sed -n 's/^THPVideoDecode = \.text:0x\([0-9A-Fa-f]\{8\}\);.*/\1/p' | tr a-f A-F | head -1 || true)
THP="${THP:-00000000}"
# Lo mismo para el salto de dibujo y las matrices nativas: 00000000 los deja fuera.
dir_de() {
  local d=""
  [ -f "$SIMB" ] && d=$(grep -v "puerto:" "$SIMB" | sed -n "s/^$1 = \\.[a-z0-9]*:0x\\([0-9A-Fa-f]\\{8\\}\\);.*/\\1/p" | tr a-f A-F | head -1 || true)
  echo "${d:-00000000}"
}
D_LISTA=$(dir_de drawBefore__3d2dFv); D_BUCLE=$(dir_de mainLoop__10fManager_cFv)
D_PARO=$(dir_de m_StopProcInf__10fManager_c); D_MATRIZ=$(dir_de PSMTXConcat)
D_ESCENA=$(dir_de someGfxThingCallback__9dScGame_cFv); D_HUESOS=$(dir_de calcWorld__3m3dFi); D_PUNTERO=$(dir_de __ptmf_scall)
D_SONIDO=$(dir_de setFrame__21dSndSourceAnimSound_cFf); D_LINK=$(dir_de LINK__7dAcPy_c)
D_MAPA=$(dir_de sInstance__9dLytMap_c); D_ETAPA=$(dir_de sInstance__8dStage_c)
D_SOMBRAS=$(dir_de drawAllShadows__Q23m3d9mShadow_cFv); D_LUCES=$(dir_de drawAndCaptureTexture__Q23EGG19LightTextureManagerFffff); D_ESTADO=$(dir_de resetGXCache__Q23EGG7StateGXFv)
# Dónde se atiende el sonido a mitad de paso. Solo con Pitaya.
D_ACTOR=00000000; D_MODELO=00000000
[ -z "$PITAYA" ] || { D_ACTOR=$(dir_de preExecute__9dAcBase_cFv); D_MODELO=$(dir_de DrawResMdlDirectly__Q24nw4r3g3dFQ34nw4r3g3d6ResMdlPCQ34nw4r4math5MTX34PCQ34nw4r4math5MTX33PCQ34nw4r4math5MTX34PCUcPCUcPQ34nw4r3g3d21DrawResMdlReplacementUl); }
D_VOCES=$(dir_de UpdateAllVoices__Q44nw4r3snd6detail12VoiceManagerFv)
D_ROTULOS=$(dir_de sInstance__18LytDoButtonRelated); D_CONTROL=$(dir_de execute__17dLytControlGame_cFv)
D_ACCION=$(dir_de sInstance__14dLytDobutton_c); D_NORMAL=$(dir_de StateID_Normal__17dLytControlGame_c)
D_ORDEN=$(dir_de getCurrentEventCommand__17ActorEventRelatedCFv); D_AVANZA=$(dir_de advanceNext__17ActorEventRelatedFv); D_EVENTOS=$(dir_de sInstance__12EventManager)
D_ACTORES=$(dir_de m_executeManage__10fManager_c); D_SUELTA=$(dir_de fn_80047780)
# Cámara libre (biznaga/src/camara.h). Si falta una sola dirección confirmada, se queda la del juego.
D_CAMARA=$(dir_de execute__13dCameraGame_cFv); D_PONVISTA=$(dir_de setView__13dCameraGame_cFRC7CamView)
D_CRUZA=$(dir_de linCrossAttentionTarget__FRC7mVec3_cRC7mVec3_cR7mVec3_c); D_APARTA=$(dir_de fn_8007FE10__FR7mVec3_cR7mVec3_cR7mVec3_cf)
D_SIGUE=$(dir_de camHandler01); CON_CAMARA=1
for d in $D_CAMARA $D_PONVISTA $D_CRUZA $D_APARTA $D_SIGUE; do [ "$d" != 00000000 ] || CON_CAMARA=0; done
[ $CON_CAMARA = 1 ] || { D_CAMARA=00000000; echo "AVISO: cámara libre pendiente en este disco ($JUEGO): faltan direcciones confirmadas en symbols.txt"; }
D_DIBUJO=$(dir_de draw__13dLytMapMain_cFv); D_TERRENO=$(dir_de fn_801B5970__10MapRelatedCFP9_GXTexObj)
echo "salto de dibujo: $D_LISTA $D_BUCLE $D_PARO | matrices: $D_MATRIZ | escena: $D_ESCENA $D_HUESOS | punteros: $D_PUNTERO | valores inválidos: $D_SONIDO $D_LINK | mapa: $D_MAPA $D_ETAPA $D_DIBUJO $D_TERRENO | sombras y luces: $D_SOMBRAS $D_LUCES | sonido: $D_ACTOR $D_MODELO | voces: $D_VOCES | rótulos de los botones: $D_ROTULOS $D_CONTROL $D_ACCION $D_NORMAL | escenas: $D_ORDEN $D_AVANZA $D_EVENTOS $D_ACTORES $D_SUELTA | cámara libre: $D_CAMARA $D_PONVISTA $D_CRUZA $D_APARTA $D_SIGUE"
# El código del juego, con Pitaya. Las nativas del runtime y los desvíos siguen mandando: se
# los dice ajustes.txt. Las matrices y los punteros a método ya no hace falta desviarlos.
PITDIR=""
if [ -n "$PITAYA" ]; then
  aviso "Pitaya: del código de la Wii al de la consola"
  D_MATRIZ=00000000; D_PUNTERO=00000000
  P="$SALIDA/pitaya"; mkdir -p "$P" "$M/pitaya"
  if command -v g++ >/dev/null; then g++ -std=c++17 -O2 -pthread "$PITAYA"/src/*.cpp -o "$P/pitaya"; corre_pit() { "$P/pitaya" "$@"; }
  else
    docker run --rm --platform linux/arm64 -v "$PITAYA:/p:ro" -v "$P:/o" "$IMG" bash -c 'clang++-18 -std=c++17 -O2 -pthread /p/src/*.cpp -o /o/pitaya-arm' || falla "no pude compilar Pitaya"
    corre_pit() { docker run --rm --platform linux/arm64 -v "$RAIZ:$RAIZ" -v "$REPO:$REPO" -v "$SALIDA:$SALIDA" -v "$(dirname "$DOL"):$(dirname "$DOL"):ro" -v "$(dirname "$SIMB"):$(dirname "$SIMB"):ro" "$IMG" "$P/pitaya-arm" "$@"; }
  fi
  ENC=("$M/gx_tuna.cpp=$HLE/gx_tuna/gx_tuna.cpp" "$M/tuna_ss.cpp=$HLE/os/tuna_ss_$ID.cpp" "$M/pad.cpp=$HLE/input/pad.cpp")
  [ ! -f "$M/ax_effects.cpp" ] || ENC+=("$M/ax_effects.cpp=$HLE/audio/ax_effects.cpp")
  [ ! -f "$M/tuna_rel.inc" ] || ENC+=("$M/tuna_rel.inc=$HLE/os/tuna_rel_$ID.inc")
  python3 "$REPO/plataforma/pitaya.py" ajustes "$WS/$RT/src" --encima "${ENC[@]}" --simbolos "${PITAYA_SIMBOLOS:-}" -o "$P/ajustes.txt" \
    --juego "$SIMB" --dol "$DOL" --mapa "$WS/projects/$ID/MAP.txt" \
    --fuera "$THP" "$D_LISTA" "$D_BUCLE" "$D_ESCENA" "$D_HUESOS" "$D_SONIDO" "$D_DIBUJO" "$D_TERRENO" "$D_VOCES" "$D_SOMBRAS" "$D_LUCES" "$D_ACTOR" "$D_MODELO" "$D_CONTROL" "$D_ORDEN" "$D_AVANZA" "$D_SUELTA" "$D_CAMARA" \
    || falla "no pude sacar la lista de funciones del motor"
  ARG=("$DOL" -o "$M/pitaya/juego.o" --wiicompiled --cola --base 0x1000000000 --ajustes "$P/ajustes.txt")
  for f in "$WS/projects/$ID/MAP.txt" "$SIMB"; do [ ! -f "$f" ] || ARG+=(--simbolos "$f"); done
  [ ! -f "$ORDEN" ] || ARG+=(--orden "$ORDEN")
  corre_pit "${ARG[@]}" || falla "Pitaya no pudo traducir el juego"
  cp -r "$PITAYA/rt" "$M/pitaya/"; mkdir "$M/pitaya/src"; cp "$PITAYA"/src/ppc.* "$M/pitaya/src/"; cp "$REPO/plataforma/pitaya_rapidas.S" "$M/pitaya/rt/rapidas.S"
  PITDIR=/pitaya; MONTA+=(-v "$M/pitaya:/pitaya:ro")
  while IFS= read -r f; do ESPERO+="$(sha256sum < "$M/pitaya/$f" | cut -d' ' -f1)  /pitaya/$f"$'\n'; done < <(cd "$M/pitaya" && find . -type f | sed 's|^\./||' | sort)
fi
# Las funciones más usadas, juntas en el ejecutable (plataforma/orden.py). Se
# compilan solo esas, una vez. CALIENTES=0 lo deja como antes. Van
# compactas (-Os): lo que frena es el tamaño del código, pero con las funciones
# chicas integradas como en -O2. CALIENTES_OPT= quita eso.
CAL=""
if [ "${CALIENTES:-1}" != 0 ] && [ -f "$ORDEN" ]; then
  if python3 "$REPO/plataforma/orden.py" fragmentos "$ORDEN" --shards "$WS/$GEN/build_shards/shards.cmake" -o "$SALIDA/calientes" \
       --sin "$THP" "$D_LISTA" "$D_BUCLE" "$D_MATRIZ" "$D_ESCENA" "$D_HUESOS" "$D_PUNTERO" "$D_TERRENO" "$D_VOCES" "$D_SOMBRAS" "$D_LUCES" "$D_ACTOR" "$D_MODELO" "$D_CONTROL" "$D_ORDEN" "$D_AVANZA" "$D_SUELTA" "$D_CAMARA" \
       $([ "$DECIMALES" != 1 ] || echo --decimales); then
    CAL="$SALIDA/calientes/calientes.cmake"
  else echo "sigo sin juntar las funciones más usadas"; fi
fi
if [ "$PAGINA4K" = 1 ] && [ -z "$CAL" ]; then
  [ "$PIDE4K" != 1 ] || falla "PAGINA4K=1 sin la lista de funciones más usadas no haría nada"
  [ "$PIDEDEC" != 1 ] || falla "DECIMALES=1 sin la lista de funciones más usadas no haría nada"
  echo "AVISO: sale sin las mejoras de la 0.2.22 y la 0.2.23; irá más lento"; PAGINA4K=0; DECIMALES=0
fi
# Si la compilación falla, que desplegar.ps1 no suba el de antes como si fuera nuevo.
[ ! -f "$SALIDA/biznagaskyward" ] || mv -f "$SALIDA/biznagaskyward" "$SALIDA/biznagaskyward.anterior"
aviso "compilando"; date
docker run --rm --platform linux/arm64 -v "$RAIZ:$RAIZ" "${MONTA[@]}" -v "$VOL:/build" -v "$SALIDA:/salida" -v "$SALIDA:$SALIDA" \
  -e PITDIR="$PITDIR" -e VARIANTE="${VARIANTE:-}" -e CAL="$CAL" -e CALIENTES_OPT="${CALIENTES_OPT--Os;SHELL:-mllvm -inline-threshold=225}" \
  -v "$REPO/plataforma/ayuda:/ayuda:ro" -w "$WS" -e WS="$WS" -e RT="$RT" -e GEN="$GEN" -e GX="$GX" -e THP="$THP" \
  -e D_LISTA="$D_LISTA" -e D_BUCLE="$D_BUCLE" -e D_PARO="$D_PARO" -e D_MATRIZ="$D_MATRIZ" -e D_ESCENA="$D_ESCENA" -e D_HUESOS="$D_HUESOS" -e D_PUNTERO="$D_PUNTERO" -e D_SONIDO="$D_SONIDO" -e D_LINK="$D_LINK" -e D_MAPA="$D_MAPA" -e D_ETAPA="$D_ETAPA" -e D_DIBUJO="$D_DIBUJO" -e D_TERRENO="$D_TERRENO" -e D_VOCES="$D_VOCES" -e D_SOMBRAS="$D_SOMBRAS" -e D_LUCES="$D_LUCES" -e D_ESTADO="$D_ESTADO" -e D_ACTOR="$D_ACTOR" -e D_MODELO="$D_MODELO" -e D_ROTULOS="$D_ROTULOS" -e D_CONTROL="$D_CONTROL" -e D_ACCION="$D_ACCION" -e D_NORMAL="$D_NORMAL" -e D_ORDEN="$D_ORDEN" -e D_AVANZA="$D_AVANZA" -e D_EVENTOS="$D_EVENTOS" -e D_ACTORES="$D_ACTORES" -e D_SUELTA="$D_SUELTA" \
  -e CON_CAMARA="$CON_CAMARA" -e D_CAMARA="$D_CAMARA" -e D_PONVISTA="$D_PONVISTA" -e D_CRUZA="$D_CRUZA" -e D_APARTA="$D_APARTA" -e D_SIGUE="$D_SIGUE" \
  -e ESPERO="$ESPERO" -e VERSION="$VERSION" -e PAGINA4K="$PAGINA4K" -e DECIMALES="$DECIMALES" -e JOBS="${JOBS:-}" -e SHARD_JOBS="${SHARD_JOBS:-}" "$IMG" bash -c '
  set -eo pipefail
  for i in 1 2 3 4 5; do
    malos=$(printf "%s" "$ESPERO" | sha256sum -c --quiet 2>/dev/null) && break
    [ $i -lt 5 ] || { echo "ERROR: Docker lee una copia vieja o cortada de estos archivos:"; echo "$malos" | head -5
      echo "Cierra Docker Desktop del todo, ábrelo y repite. No se ha compilado nada."; exit 1; }
    sleep 3
  done
  J=${JOBS:-$(nproc)}
  GB=$(awk "/MemTotal/ {print int(\$2/1048576)}" /proc/meminfo)
  SJ=${SHARD_JOBS:-$(( GB / 3 ))}; [ "$SJ" -ge 1 ] || SJ=1
  cmake -G Ninja -S "$WS/$RT" -B /build -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18 \
        -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld-18 -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld-18 \
        -DMKW_TUNA_GX=ON -DMKW_BUILD_PRODUCTS=ON -DMKW_AARCH64_CPU=cortex-a53 -DTUNA_GX_DIR="$GX" -DBIZNAGA_THP_DIR="$THP" \
        -DBIZNAGA_LISTA_DIR="$D_LISTA" -DBIZNAGA_BUCLE_DIR="$D_BUCLE" -DBIZNAGA_PARO_DIR="$D_PARO" -DBIZNAGA_MATRIZ_DIR="$D_MATRIZ" \
        -DBIZNAGA_ESCENA_DIR="$D_ESCENA" -DBIZNAGA_HUESOS_DIR="$D_HUESOS" -DBIZNAGA_PUNTERO_DIR="$D_PUNTERO" \
        -DBIZNAGA_SONIDO_DIR="$D_SONIDO" -DBIZNAGA_LINK_DIR="$D_LINK" \
        -DBIZNAGA_MAPA_DIR="$D_MAPA" -DBIZNAGA_ETAPA_DIR="$D_ETAPA" -DBIZNAGA_DIBUJO_DIR="$D_DIBUJO" -DBIZNAGA_TERRENO_DIR="$D_TERRENO" -DBIZNAGA_VOCES_DIR="$D_VOCES" -DBIZNAGA_SOMBRAS_DIR="$D_SOMBRAS" -DBIZNAGA_LUCES_DIR="$D_LUCES" -DBIZNAGA_ESTADO_DIR="$D_ESTADO" -DBIZNAGA_ACTOR_DIR="$D_ACTOR" -DBIZNAGA_MODELO_DIR="$D_MODELO" -DBIZNAGA_ROTULOS_DIR="$D_ROTULOS" -DBIZNAGA_CONTROL_DIR="$D_CONTROL" -DBIZNAGA_ACCION_DIR="$D_ACCION" -DBIZNAGA_NORMAL_DIR="$D_NORMAL" -DBIZNAGA_ORDEN_DIR="$D_ORDEN" -DBIZNAGA_AVANZA_DIR="$D_AVANZA" -DBIZNAGA_EVENTOS_DIR="$D_EVENTOS" -DBIZNAGA_ACTORES_DIR="$D_ACTORES" -DBIZNAGA_SUELTA_DIR="$D_SUELTA" \
        -DBIZNAGA_CAMARA_DIR="$D_CAMARA" -DBIZNAGA_PONVISTA_DIR="$D_PONVISTA" -DBIZNAGA_CRUZA_DIR="$D_CRUZA" -DBIZNAGA_APARTA_DIR="$D_APARTA" -DBIZNAGA_SIGUE_DIR="$D_SIGUE" \
        -DBIZNAGA_PITAYA="$PITDIR" -DBIZNAGA_CALIENTES="$CAL" -DBIZNAGA_CALIENTES_OPT="$CALIENTES_OPT" \
        -DBIZNAGA_PAGINA4K="$([ "$PAGINA4K" = 1 ] && echo ON || echo OFF)" -DBIZNAGA_DECIMALES="$([ "$DECIMALES" = 1 ] && echo ON || echo OFF)" -DBIZNAGA_VARIANTE="$VARIANTE" \
        -DMKW_ENABLE_OPENXR=OFF -DMKW_ENABLE_VOICECHAT=OFF -DMKW_TRANSLATED_COMPILE_JOBS=$SJ \
        -DMKW_GENERATED_DIR="$WS/$GEN" -DMKW_TRANSLATED_SHARD_MANIFEST="$WS/$GEN/build_shards/shards.cmake" > /salida/cmake.log 2>&1 \
        || { tail -25 /salida/cmake.log; exit 1; }
  grep -q "tuna_gx" /salida/cmake.log || true
  # ninja -n no sirve para contar: con globs solo anuncia que revisa las carpetas.
  echo "avance cada minuto (detalle en salida/build.log); los archivos grandes tardan"
  : > /salida/build.log
  ( while sleep 60; do
      n=$(grep -oE "^\[[0-9]+/[0-9]+\]" /salida/build.log | tail -1 || true)
      echo "$(date +%H:%M) ${n:-empezando}"
    done ) & AV=$!
  rc=0; cmake --build /build --target WiiCompiled -j"$J" > /salida/build.log 2>&1 || rc=$?
  kill $AV 2>/dev/null || true
  if [ $rc -ne 0 ]; then
    echo "falló; primeros errores (todo en salida/build.log):"
    grep -m 15 -E "error:|undefined|FAILED" /salida/build.log || tail -20 /salida/build.log
    [ -z "$CAL" ] || echo "si nombra archivos caliente_*, compila sin juntar funciones: CALIENTES=0 bash scripts/construir.sh"
    exit $rc
  fi
  BIN=$(find /build -maxdepth 2 -type f -name WiiCompiled -print -quit); D=$(dirname "$BIN")
  grep -qa "\[guion\] grabando" "$BIN" || { echo "el ejecutable no lleva la prueba automática"; exit 1; }
  [ -z "$VARIANTE" ] || grep -qa "variante de prueba: $VARIANTE" "$BIN" || { echo "el ejecutable no es la variante $VARIANTE"; exit 1; }
  grep -qa "biznaga" "$BIN" || { echo "el ejecutable no lleva Biznaga"; exit 1; }
  grep -qa "versión $VERSION" "$BIN" || { echo "el ejecutable no es de la $VERSION"; exit 1; }
  grep -qa "mando $VERSION" "$BIN" && grep -qa "controles=switch" "$BIN" && ! grep -qa "controles=%s origen" "$BIN" || { echo "el ejecutable no lleva los controles de la $VERSION"; exit 1; }
  if [ "$CON_CAMARA" = 1 ]; then grep -qa "camara. primera vez: L1" "$BIN" || { echo "el ejecutable no lleva la cámara libre"; exit 1; }; echo "cámara libre: integrada"
  else echo "cámara libre: PENDIENTE en este disco; queda la del juego"; fi
  if [ "$PAGINA4K" = 1 ]; then grep -qa "ginas de 4 KiB comprobadas" "$BIN" || { echo "el ejecutable no lleva la opción de páginas de 4 KiB"; exit 1; }
  elif grep -qa "ginas de 4 KiB comprobadas" "$BIN"; then echo "el ejecutable lleva la opción de páginas de 4 KiB sin haberla pedido"; exit 1; fi
  if [ -n "$PITDIR" ]; then grep -qa "pasan por el motor; faltan" "$BIN" || { echo "el ejecutable no lleva Pitaya"; exit 1; }
  elif grep -qa "pasan por el motor; faltan" "$BIN"; then echo "el ejecutable lleva Pitaya sin haberlo pedido"; exit 1; fi
  # Nombres de las funciones para BIZNAGA_PERFIL=1
  llvm-nm-18 -n --defined-only "$BIN" | sed -n "s/^0*\([0-9a-f]\{1,16\}\) [tTwWvV] \([^$].*\)/\1 \2/p" > /salida/simbolos.txt || true
  n=$(grep -c "_ZN6bz_dec" /salida/simbolos.txt || true)
  if [ "$DECIMALES" = 1 ]; then [ "$n" -gt 0 ] || { echo "el ejecutable no lleva los decimales compactos"; exit 1; }
  elif [ "$n" -gt 0 ]; then echo "el ejecutable lleva los decimales compactos sin haberlos pedido"; exit 1; fi
  echo "ejecutable de la $VERSION${VARIANTE:+, variante $VARIANTE}, $([ "$PAGINA4K" = 1 ] && echo "con" || echo "SIN") páginas de 4 KiB y $([ "$DECIMALES" = 1 ] && echo "con" || echo "SIN") decimales compactos"
  cp "$BIN" /salida/biznagaskyward
  grep -qa "video THP nativo" "$BIN" && echo "video del juego: decodificador nativo" || echo "aviso: el video sigue con el decodificador traducido (lento)"
  # Cuánto ocupa ahora, de punta a punta, lo que hace casi todo el trabajo.
  if [ -n "$CAL" ]; then
    awk "NR==FNR {if (FNR <= 1000) q[\$1]; next} \$2 in q {print \$1}" "$(dirname "$CAL")/orden.txt" /salida/simbolos.txt | sort | sed -n "1p;\$p" | {
      read -r a && read -r b && echo "las 1000 funciones más usadas ocupan $(( (0x$b - 0x$a) / 1024 )) KiB seguidos"; } || true
  fi
  for f in dsp_coef.bin cacert.pem; do [ -f "$D/$f" ] && cp "$D/$f" /salida/; done
  [ -d "$D/wii_bootstrap" ] && rm -rf /salida/wii_bootstrap && cp -r "$D/wii_bootstrap" /salida/
  mkdir -p /salida/ayuda-mpls
  clang-18 -std=c11 -Os -mcpu=cortex-a53 /ayuda/visor.c -o /salida/ayuda-mpls/visor -ldl
  file /salida/biznagaskyward'
if [ -n "$PITAYA" ]; then python3 "$REPO/plataforma/pitaya.py" revisar "$SALIDA/simbolos.txt" || falla "el ejecutable salió sin Pitaya"; fi
# El lanzador y desplegar.ps1 comprueban que el disco sea el de este ejecutable.
printf '%s\n' "$JUEGO" > "$SALIDA/juego.txt"
rm -f "$SALIDA/efectos.txt"
# Direcciones de los efectos que Biznaga puede apagar (BIZNAGA_SIN).
if [ -f "$SIMB" ]; then
  python3 "$REPO/plataforma/efectos.py" "$SIMB" -o "$SALIDA/efectos.txt" || echo "sin efectos.txt: el juego funciona igual"
else
  echo "no encontré config/$JUEGO/symbols.txt (ANTERIOR=/ruta/tuna-skyward): BIZNAGA_SIN no tendrá efecto"
fi
python3 "$REPO/plataforma/ayuda/paginas.py" "$SALIDA/ayuda-mpls" || echo "sin láminas de ayuda (python3-pil y fonts-dejavu-core)"
date
[ -n "$PITAYA" ] || aviso "listo: salida/biznagaskyward. En PowerShell: powershell -ExecutionPolicy Bypass -File scripts\\desplegar.ps1"
