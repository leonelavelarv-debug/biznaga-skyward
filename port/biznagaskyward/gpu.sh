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
case "$1" in
subir)
  if [ ! -f "$guardado" ]; then
    for f in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor ${gpu:+"$gpu/governor" "$gpu/min_freq"}; do
      [ -r "$f" ] && printf '%s %s\n' "$f" "$(leer "$f")"
    done > "$guardado"
  fi
  for f in /sys/devices/system/cpu/cpufreq/policy*/scaling_governor; do poner "$f" performance; done
  if [ -n "$gpu" ]; then
    echo "[gpu] $gpu antes: $(leer "$gpu/governor") $(leer "$gpu/cur_freq") Hz (mín $(leer "$gpu/min_freq"), máx $(leer "$gpu/max_freq"))"
    echo "[gpu] frecuencias: $(leer "$gpu/available_frequencies")"
    poner "$gpu/governor" performance
    poner "$gpu/min_freq" "$(leer "$gpu/max_freq")"
    sleep 0.2
    echo "[gpu] ahora: $(leer "$gpu/governor") $(leer "$gpu/cur_freq") Hz"
  else
    echo "[gpu] no encontré el control de frecuencia en /sys/class/devfreq: $(ls /sys/class/devfreq 2>/dev/null | tr '\n' ' ')"
  fi ;;
devolver)
  [ -f "$guardado" ] || exit 0
  while read -r f v; do poner "$f" "$v"; done < "$guardado"
  rm -f "$guardado" ;;
esac
exit 0
