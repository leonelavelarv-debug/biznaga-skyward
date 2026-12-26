#!/bin/bash
# gpu.sh subir|devolver — reloj de CPU y GPU para el juego.
# KNULLI puede dejar la Mali-G31 en su frecuencia más baja aunque el juego la
# pida entera. Aquí se fija la más alta y al salir se devuelve lo que había.
guardado=/tmp/biznaga-relojes
gpu=
for d in /sys/class/devfreq/*; do
  case "$(basename "$d")" in *gpu*|*mali*) gpu="$d"; break ;; esac
done
poner() { [ -w "$1" ] && printf '%s\n' "$2" > "$1" 2>/dev/null; }
leer() { cat "$1" 2>/dev/null; }
# La más alta que anuncia el controlador. max_freq puede leer 0 (KNULLI en la
# RG35XX H): copiar ese 0 al mínimo no sube nada.
mayor() {
  local m=0 f
  for f in $(leer "$gpu/available_frequencies") $(leer "$gpu/max_freq"); do [ "$f" -gt "$m" ] 2>/dev/null && m=$f; done
  echo "$m"
}
case "$1" in
subir)
  if [ ! -f "$guardado" ]; then
    for f in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor ${gpu:+"$gpu/governor" "$gpu/min_freq" "$gpu/max_freq"}; do
      [ -r "$f" ] && printf '%s %s\n' "$f" "$(leer "$f")"
    done > "$guardado"
  fi
  for f in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor; do poner "$f" performance; done
  if [ -n "$gpu" ]; then
    echo "[gpu] $gpu antes: $(leer "$gpu/governor") $(leer "$gpu/cur_freq") Hz (mín $(leer "$gpu/min_freq"), máx $(leer "$gpu/max_freq"))"
    echo "[gpu] frecuencias: $(leer "$gpu/available_frequencies")"
    echo "[gpu] gobernadores: $(leer "$gpu/available_governors")"
    tope=$(mayor)
    # Cada controlador acepta una vía distinta: se prueban hasta que suba.
    subio() { sleep 0.2; [ "$(leer "$gpu/cur_freq")" = "$tope" ]; }
    via=ninguna
    poner "$gpu/max_freq" "$tope"
    antes=$(leer "$gpu/governor")
    if poner "$gpu/governor" performance && subio; then via=performance
    elif poner "$gpu/min_freq" "$tope" && subio; then via=min_freq
    elif poner "$gpu/governor" userspace && { poner "$gpu/userspace/set_freq" "$tope"; subio; }; then via=userspace
    fi
    echo "[gpu] ahora: $(leer "$gpu/governor") $(leer "$gpu/cur_freq") Hz de $tope (vía: $via; mín $(leer "$gpu/min_freq"), máx $(leer "$gpu/max_freq"))"
    # Sin éxito, que siga mandando el del sistema: sube cuando hay carga.
    [ "$via" = ninguna ] && poner "$gpu/governor" "$antes"
    if [ "$via" = ninguna ]; then
      echo "[gpu] nadie la subió todavía (puede subir sola con carga). Permisos: $(ls -l "$gpu/governor" "$gpu/min_freq" "$gpu/max_freq" 2>&1 | tr '\n' ';')"
      ls -d /sys/devices/platform/*gpu* /sys/devices/platform/soc*/*gpu* /sys/kernel/debug/*gpu* /sys/kernel/debug/*mali* 2>/dev/null | tr '\n' ' '; echo
    fi
  else
    echo "[gpu] no encontré el control de frecuencia en /sys/class/devfreq: $(ls /sys/class/devfreq 2>/dev/null | tr '\n' ' ')"
  fi ;;
devolver)
  [ -f "$guardado" ] || exit 0
  while read -r f v; do poner "$f" "$v"; done < "$guardado"
  rm -f "$guardado" ;;
esac
exit 0
