#!/bin/bash
# Biznaga Skyward: port nativo para la RG35XX H (KNULLI, PortMaster).
# No incluye nada del juego: necesita TU disco extraído (SOUP01 o SOUE01, el
# mismo con que se compiló: juego.txt), en biznagaskyward/data (sys/ y files/)
# o en tunaskyward/data si ya lo tenías.
# BIZNAGA_PORTSDIR, BIZNAGA_GAMEDIR y BIZNAGA_BIN solo los pone biznagaskyward-exp/correr.sh.
PORTSDIR="${BIZNAGA_PORTSDIR:-$(cd "$(dirname "$0")" && pwd)}"
GAMEDIR="${BIZNAGA_GAMEDIR:-$PORTSDIR/biznagaskyward}"
cd "$GAMEDIR" || exit 1
[ -f launcher.log ] && mv -f launcher.log launcher.anterior.log
exec > "$GAMEDIR/launcher.log" 2>&1
echo "== Biznaga Skyward $(date)"

for d in /opt/system/Tools/PortMaster /opt/tools/PortMaster "$HOME/.local/share/PortMaster" \
         /userdata/system/.local/share/PortMaster /userdata/roms/ports/PortMaster /roms/ports/PortMaster; do
  if [ -f "$d/control.txt" ]; then controlfolder="$d"; break; fi
done
if [ -n "${controlfolder:-}" ]; then
  source "$controlfolder/control.txt"
  [ -f "$controlfolder/mod_${CFW_NAME}.txt" ] && source "$controlfolder/mod_${CFW_NAME}.txt"
  get_controls
  export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
fi
al_salir() {
  local rc=$?
  trap - EXIT
  bash "$GAMEDIR/gpu.sh" devolver
  command -v pm_finish >/dev/null && (pm_finish)
  exit "$rc"
}
trap al_salir EXIT
falla() {
  echo "$1"
  command -v pm_message >/dev/null && pm_message "$1"
  exit 1
}

JUEGO=SOUP01
[ -s juego.txt ] && JUEGO=$(tr -d '\r\n ' < juego.txt)
disco_id() { [ -s "$1/sys/boot.bin" ] && head -c 6 "$1/sys/boot.bin"; }
DATA="$GAMEDIR/data"
if [ "$(disco_id "$DATA")" != "$JUEGO" ] && [ "$(disco_id "$PORTSDIR/tunaskyward/data")" = "$JUEGO" ]; then
  DATA="$PORTSDIR/tunaskyward/data"
fi
# Una carpeta de pruebas lee el disco de la instalación normal; no lo copia ni lo cambia.
if [ "$(disco_id "$DATA")" != "$JUEGO" ] && [ "$(disco_id "$PORTSDIR/biznagaskyward/data")" = "$JUEGO" ]; then
  DATA="$PORTSDIR/biznagaskyward/data"
fi
for f in sys/boot.bin sys/fst.bin sys/main.dol files/rels.arc; do
  [ -s "$DATA/$f" ] || falla "Falta $f. Copia tu disco extraído a biznagaskyward/data"
done
ID=$(disco_id "$DATA")
[ "$ID" = "$JUEGO" ] || falla "Este ejecutable es para el disco $JUEGO (el tuyo es '$ID')."
echo "disco: $ID en $DATA"
echo "núcleo $(uname -r), páginas grandes: $(cat /sys/kernel/mm/transparent_hugepage/enabled 2>/dev/null || echo no), $(awk '/MemTotal|MemAvailable|SwapTotal/ {printf "%s %d MB  ", $1, $2/1024}' /proc/meminfo)"
BIN="${BIZNAGA_BIN:-$GAMEDIR/biznagaskyward}"
chmod +x "$BIN" "$GAMEDIR/ayuda-mpls/visor" 2>/dev/null
[ -x "$BIN" ] || falla "Falta el ejecutable biznagaskyward."

# Cada disco tiene su consola virtual: la región y la partida no se mezclan.
# Al cambiar de disco se guarda una y vuelve la otra; no se borra nada.
if [ -d UserData ]; then
  antes=SOUP01; [ -s UserData/disco.txt ] && antes=$(cat UserData/disco.txt)
  if [ "$antes" != "$JUEGO" ]; then
    echo "cambio de disco: UserData de $antes guardado en UserData.$antes"
    [ ! -e "UserData.$antes" ] && mv UserData "UserData.$antes" || falla "Ya existe UserData.$antes; muévela y vuelve a abrir."
  fi
fi
[ ! -d UserData ] && [ -d "UserData.$JUEGO" ] && mv "UserData.$JUEGO" UserData
# La partida de tuna-skyward (europea) se copia una sola vez; la original no se toca.
if [ "$JUEGO" = SOUP01 ] && [ ! -d "$GAMEDIR/UserData" ] && [ -d "$PORTSDIR/tunaskyward/UserData" ]; then
  echo "copiando la partida de tunaskyward"
  cp -r "$PORTSDIR/tunaskyward/UserData" "$GAMEDIR/UserData.tmp" && mv "$GAMEDIR/UserData.tmp" "$GAMEDIR/UserData"
fi
mkdir -p "$GAMEDIR/cache" "$GAMEDIR/UserData"
printf '%s\n' "$JUEGO" > "$GAMEDIR/UserData/disco.txt"
bash "$GAMEDIR/configurar.sh" "$GAMEDIR" "$DATA" || falla "No pude escribir UserData/Config.toml (¿tarjeta llena?)."

export TUNA_GAMEDIR="$GAMEDIR" TUNA_CACHE="$GAMEDIR/cache"
unset BIZNAGA_CONTROLES TUNA_SS_ESPADA TUNA_PAD_LAYOUT
if [ -f "$GAMEDIR/env.txt" ]; then
  while IFS= read -r l || [ -n "$l" ]; do
    l="${l%$'\r'}"
    case "$l" in ''|'#'*) continue ;; esac
    if [[ $l =~ ^(BIZNAGA_|TUNA_|SDL_)[A-Za-z0-9_]+= ]]; then export "$l"; echo "env.txt: $l"
    else echo "env.txt: línea ignorada: $l"; fi
  done < "$GAMEDIR/env.txt"
fi
# Controles: la regla completa está en el ejecutable, que la anota en este registro.
# Aquí solo hace falta saber si es el perfil natural (dolphin o clasico) por las letras.
case "${BIZNAGA_CONTROLES:-}" in
  dolphin|clasico) export TUNA_SS_ESPADA=natural ;;
  *) case "${TUNA_SS_ESPADA:-}" in stick|botones) ;; *) export TUNA_SS_ESPADA=natural ;; esac ;;
esac
# Letras físicas del mando
layout="${TUNA_PAD_LAYOUT:-}"
[ -z "$layout" ] && [ -f layout.txt ] && layout="$(tr -d '\r\n' < layout.txt)"
case "${layout,,}" in
  nintendo|xbox) layout="${layout,,}" ;;
  *) [ "$TUNA_SS_ESPADA" = natural ] && layout=nintendo || layout=xbox ;;
esac
base=xbox; [ "$TUNA_SS_ESPADA" = natural ] && base=nintendo
[ "$layout" = "$base" ] && export TUNA_PAD_SWAP_AB=0 || export TUNA_PAD_SWAP_AB=1
export TUNA_PAD_LAYOUT="$layout"

[ "${BIZNAGA_RELOJES:-1}" = 0 ] || bash "$GAMEDIR/gpu.sh" subir
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-alsa}"
visor="$GAMEDIR/ayuda-mpls/visor"
ultimo=-100
while true; do
  rc=0
  if [ -x "$visor" ]; then "$visor" --juego "$BIN" || rc=$?; else "$BIN" || rc=$?; fi
  echo "código de salida: $rc"
  # Gasto de CPU de toda la partida, al final del registro.
  [ -s perfil.txt ] && { echo "== perfil de la partida"; cat perfil.txt; mv -f perfil.txt perfil-anterior.txt; }
  [ "$rc" -eq 86 ] || exit "$rc"          # 86: el juego pide la guía de MotionPlus
  (( SECONDS - ultimo < 10 )) && falla "La guía se pidió dos veces seguidas; se detiene."
  [ -x "$visor" ] && { "$visor" --guia; [ $? -ge 130 ] && exit 0; }
  ultimo=$SECONDS
done
