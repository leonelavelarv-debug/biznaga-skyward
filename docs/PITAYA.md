# Con el código del juego hecho por Pitaya

Rama `experimental/pitaya`, sobre `experimental/switch-controls-camera` (controles de Switch y cámara libre).
[Pitaya](https://github.com/leonelavelarv-debug/pitaya) traduce el juego de PowerPC a ARM64 sin pasar por C++. Todo
lo demás es lo mismo: gráficos, sonido, mando, escenas y cámara.

**Estado: se juega.** Con Pitaya 0.2.3, unos 25 minutos en la consola con combates, diálogos, menús y cámara libre,
sin errores en el registro. Iba entre 18 y 32 pasos por segundo, 27 de mediana, de los 30 del juego. No está comparado
con «Biznaga Switch» en la misma escena. La 0.3.0 quita rodeos que gastaban una parte del tiempo del juego.

Con la 0.3.0 el juego llega a sus 30 pasos por segundo en las zonas probadas, pero la pantalla se queda en 15 imágenes:
ahora el límite es el hilo que dibuja. De eso va [DIBUJO.md](DIBUJO.md).

## Qué cambia

| | Rama de los controles | Esta |
|---|---|---|
| Código del juego | WiiCompiled → C++ → clang | Pitaya → ARM64 |
| Matrices y punteros a método | Desviados a C++ | Los del juego, traducidos |
| THP, huesos, voces, mapa, escenas, cámara, rótulos | Desviados | Igual |
| Cola gráfica | Por una función de C++ | Directa |
| Volumen de Docker | `biznaga-switch-soue01` | El mismo: solo vuelve a enlazar |
| Salida y carpeta en la consola | `salida-switch`, `biznagaskyward-switch` | `salida-pitaya`, `biznagaskyward-pitaya` |

La instalación normal y «Biznaga Switch» no se tocan. La partida es una copia.

## Hacerlo

Con `C:\biznaga-skyward`, `C:\biznaga-skyward-switch` y `C:\pitaya` ya en su sitio:

```powershell
git clone -b experimental/pitaya https://github.com/leonelavelarv-debug/biznaga-skyward C:\biznaga-skyward-pitaya
cd C:\biznaga-skyward-pitaya
wsl bash scripts/construir_pitaya.sh SOUE01
powershell -ExecutionPolicy Bypass -File scripts\desplegar_pitaya.ps1
```

Después de jugar: `... desplegar_pitaya.ps1 -Registro`. Para quitarlo: `-Quitar`.

## Qué mirar en el registro

- `[pitaya] 0.3.0: N funciones; M pasan por el motor; faltan 0`. Si faltan, las nombra: esas corren la versión del
  juego en vez de la nativa y pueden ser la causa de un fallo.
- `[pitaya] ERROR`: la función que falló, del juego o del motor, sus registros y la cadena de llamadas.
- Con `BIZNAGA_PITAYA_CUENTA=1` en `env.txt` de `biznagaskyward-pitaya`: `[pitaya] salidas hacia el motor`, cuáles se
  usan más. Gasta un poco, así que para comparar velocidad va sin esa línea.

## Escritas a mano

`plataforma/pitaya_rapidas.S` sustituye ocho funciones que salían entre las más gastadoras (docs/FUNCIONES.md): multiplicar
matrices, matriz por vector, copiar matriz, `strlen`, `strncmp`, `strequals`, y guardar y reponer registros. Dan lo mismo
que las originales. `plataforma/pitaya.py` solo las pone si `symbols.txt` las tiene con el tamaño esperado.

Guardar y reponer registros deja los números sin voltear en la pila, porque nadie más lee ese trozo. Antes de usarlas se
recorre todo el código del disco: cada función que guarda desde un registro debe reponer desde el mismo. Si alguna no
cuadra, lo dice y se quedan las del juego. Al compilar sale la línea `escritas a mano:` con las que se usan.

## Pruebas en la PC

`PITAYA=/ruta/pitaya bash scripts/probar_rapidas.sh`: las escritas a mano frente a las originales, en el emulador.

`PITAYA=/ruta/pitaya bash scripts/probar_pitaya.sh`: el guion completo con un Docker y un juego de mentira.
