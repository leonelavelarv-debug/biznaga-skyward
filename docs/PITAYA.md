# Con el código del juego hecho por Pitaya

Rama `experimental/pitaya`, sobre `experimental/switch-controls-camera` (controles de Switch y cámara libre).
[Pitaya](https://github.com/leonelavelarv-debug/pitaya) traduce el juego de PowerPC a ARM64 sin pasar por C++. Todo
lo demás es lo mismo: gráficos, sonido, mando, escenas y cámara.

**Estado: con Pitaya 0.2.0 compiló y arrancó en la consola, y se cerró al iniciar los gráficos; la 0.2.1 corrige esa
causa y falta probarla.** En el banco de Pitaya ese código corre 1,36
veces más rápido que el actual; en el juego habrá que medirlo.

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

- `[pitaya] 0.2.1: N funciones; M pasan por el motor; faltan 0`. Si faltan, las nombra: esas corren la versión del
  juego en vez de la nativa y pueden ser la causa de un fallo.
- `[pitaya] ERROR`: la función que falló, del juego o del motor, sus registros y la cadena de llamadas.
- `[pitaya] salidas hacia el motor`: al cerrar, cuáles se usan más. Cada salida cuesta; son las siguientes a mejorar.

## Pruebas en la PC

`PITAYA=/ruta/pitaya bash scripts/probar_pitaya.sh`: el guion completo con un Docker y un juego de mentira.
