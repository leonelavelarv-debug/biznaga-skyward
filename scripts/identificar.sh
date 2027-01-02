#!/usr/bin/env bash
# Qué hace cada función del juego y en cuáles se va el tiempo, también las que nadie ha nombrado.
#   bash scripts/identificar.sh SOUE01                     con el último launcher.log que trajiste
#   bash scripts/identificar.sh SOUE01 803B7FB0 802F0DC0   solo esas
# Deja funciones.txt y sin_nombre.tsv en salida-identificar. Lee tu disco y no cambia nada. REGISTRO=/ruta
# usa otro registro. Ver plataforma/identificar.py.
set -euo pipefail
source "$(dirname "$0")/comun.sh"
[ $# = 0 ] || shift
for c in "$CFG" "${REPO%-pitaya*}/config/$JUEGO" "${REPO%-switch*}/config/$JUEGO" "$ANTERIOR/config/$JUEGO"; do [ -f "$c/symbols.txt" ] && { CFG="$c"; break; }; done
[ -f "$CFG/symbols.txt" ] || falla "no encuentro config/$JUEGO/symbols.txt (CFG=/ruta)"
ARG=(--config "$CFG" -o "$REPO/salida-identificar")
for d in "$PRE/main_rels.dol" "$WS/Assets/skyward/$JUEGO/main_rels.dol"; do [ -f "$d" ] && { ARG+=(--dol "$d"); break; }; done
[ ! -f "$PRE/rel_slots.json" ] || ARG+=(--slots "$PRE/rel_slots.json")
if [ $# -gt 0 ]; then exec python3 "$REPO/plataforma/identificar.py" "${ARG[@]}" --una "$@"; fi
R="${REGISTRO:-$(ls -t "$REPO"/salida*/launcher.log 2>/dev/null | head -1 || true)}"
if [ -n "$R" ]; then [ -f "$R" ] || falla "no existe $R"; echo "registro: $R"; ARG+=(--registro "$R")
else echo "sin registro: no puedo decir en qué se va el tiempo (tráelo con desplegar_pitaya.ps1 -Registro)"; fi
python3 "$REPO/plataforma/identificar.py" "${ARG[@]}"
echo; echo "Escrito en salida-identificar: funciones.txt y sin_nombre.tsv"
