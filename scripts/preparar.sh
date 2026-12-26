#!/usr/bin/env bash
# Desde tu disco hasta el juego traducido, sin depender de tuna-skyward.
# Solo hace falta si NO tienes ya compilado tuna-skyward (construir.sh lo
# detecta y reutiliza lo que hay).
#   bash scripts/preparar.sh            disco europeo (SOUP01)
#   bash scripts/preparar.sh SOUE01     disco de EE. UU.
# Necesita: .NET 8, python3-numpy, git, tu Skyward Sword en DISCO y tu Mario
# Kart Wii en MKW (solo para ubicar las variables del SDK por comparación).
set -euo pipefail
source "$(dirname "$0")/comun.sh"
[ -s "$DISCO/sys/main.dol" ] || falla "no hay disco en $DISCO (DISCO=/ruta/DATA)"
[ "$(head -c 6 "$DISCO/sys/boot.bin")" = "$JUEGO" ] || falla "el disco no es $JUEGO"
[ -d "$WS/translator" ] || falla "falta $WS: en C:\\tuna-kart corre bash scripts/fetch_sources.sh"
command -v dotnet >/dev/null || falla "falta .NET 8 (scripts/setup_wsl.sh de tuna-kart)"

traer() {  # nombre url commit carpeta
  local d="$REPO/terceros/$1"
  [ -f "$d/$4/symbols.txt" ] && return
  mkdir -p "$d"
  (cd "$d" && git init -q && { git remote add origin "$2" 2>/dev/null || true; } &&
   git config core.autocrlf false && git sparse-checkout init --no-cone &&
   printf '/%s/\n' "$4" > .git/info/sparse-checkout &&
   git fetch -q --depth 1 origin "$3" && git checkout -q --detach FETCH_HEAD)
}
aviso "símbolos de los decomps (CC0)"
traer ss  https://github.com/zeldaret/ss   96f2dd5497c4ceb595de76fd897fbb1542b27323 config/SOUE01
traer mkw https://github.com/doldecomp/mkw 8b9b5ee653da28663e498039e52f5d19f929a011 config/RMCP01
MKWSYM="$REPO/terceros/mkw/config/RMCP01/symbols.txt"
P="$REPO/plataforma"
if [ ! -f "$CFG/symbols.txt" ]; then
  DECOMP="$REPO/terceros/ss/config/SOUE01"
  SHA=$(sha1sum "$DISCO/sys/main.dol" | cut -d' ' -f1)
  if [ "$SHA" = "$(awk '/^hash:/{print $2; exit}' "$DECOMP/config.yml")" ]; then
    # Es el disco exacto que describe el decomp: sus símbolos valen tal cual.
    aviso "tu main.dol es el del decomp: símbolos exactos"
    rm -rf "$CFG.nuevo"; mkdir -p "$(dirname "$CFG")"
    cp -r "$DECOMP" "$CFG.nuevo"; rm -rf "$CFG"; mv "$CFG.nuevo" "$CFG"
  else
  [ "$JUEGO" = SOUE01 ] && echo "aviso: tu main.dol no es la revisión 1.0 del decomp ($SHA); llevo los símbolos por comparación"
  aviso "símbolos llevados a tu disco"
  python3 "$P/ss_puerto_simbolos.py" --dol "$DISCO/sys/main.dol" --rels "$DISCO/files/rels.arc" \
    --ss-config "$REPO/terceros/ss/config/SOUE01" -o "$CFG"
  fi
fi
[ -f "$CFG/ss_hle_$JUEGO.json" ] || python3 "$P/ss_inventario.py" "$CFG" --json "$CFG/ss_hle_$JUEGO.json" --md "$CFG/inventario.md"
if [ ! -f "$PRE/main_rels.dol" ] || [ ! -f "$PRE/rel_slots.json" ]; then
  aviso "enlazando los módulos REL"
  python3 "$P/rel_prelink.py" --dol "$DISCO/sys/main.dol" --rels "$DISCO/files/rels.arc" --ss-config "$CFG" -o "$PRE"
fi
if [ ! -f "$CFG/xref.json" ]; then
  aviso "variables del SDK en tu disco"
  python3 "$P/runtime/hle_remap.py" "$WS/runtime" "$CFG/symbols.txt" --mkw-symbols "$MKWSYM" --juego "$JUEGO" \
    --md "$CFG/hle.md" --json "$CFG/hle.json"
  python3 "$P/runtime/xref_gaddr.py" --workspace "$WS" --mkw-dol "$MKW" --mkw-symbols "$MKWSYM" \
    --dol "$DISCO" --symbols "$CFG/symbols.txt" --json "$CFG/xref.json" --md "$CFG/xref.md"
fi
aviso "runtime propio con Biznaga"
python3 "$P/runtime/ss_runtime.py" --workspace "$WS" --symbols "$CFG/symbols.txt" --xref "$CFG/xref.json" \
  --mkw-symbols "$MKWSYM" --slots "$PRE/rel_slots.json" --juego "$JUEGO" --estricto

ID="biznaga-$MIN"; GEN="$WS/generated-$ID"; PROY="$WS/projects/$ID/recomp.yml"
aviso "traduciendo el juego (~77 000 funciones)"
python3 "$P/ss_proyecto.py" --prelink "$PRE" --config "$CFG" --ws "$WS" --juego "$JUEGO"
dotnet build "$WS/translator/src/Translator.Cli/Translator.Cli.csproj" -c Release -v quiet
DLL="$WS/translator/src/Translator.Cli/bin/Release/net8.0/Translator.Cli.dll"
tr_() { (cd "$WS" && dotnet "$DLL" "$@"); }
H=$(nproc); [ "$H" -gt 16 ] && H=16
ENTRADA=$(awk '/entry_points:/{f=1;next} f&&/- 0x/{print $2; exit}' "$PROY")
mkdir -p "$GEN"
tr_ translate-recursive "$ENTRADA" --project "$PROY" --outdir "$GEN/functions" \
  --output-metadata "$GEN/base_translation_output.json" --production-source-bundle "$GEN/base_translation_sources.bin" \
  --no-function-files --prune-stale --threads "$H" 2>&1 | tee "$GEN/traduccion.log" | tail -5
tr_ generate-data-init --project "$PROY" 2>&1 | tee -a "$GEN/traduccion.log" | tail -2
tr_ emit-build-shards --project "$PROY" --base-metadata "$GEN/base_translation_output.json" \
  --base-functions-dir "$GEN/functions" --native-source-dir "runtime-$ID/src" --out "$GEN/build_shards" | tail -2
aviso "listo: bash scripts/construir.sh $JUEGO"
