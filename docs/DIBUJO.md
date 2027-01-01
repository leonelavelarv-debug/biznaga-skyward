# El hilo de dibujo

Con Pitaya el juego avanza a sus 30 pasos por segundo, pero la pantalla muestra 15 imágenes: el hilo que manda los
dibujos a la GPU necesita unos 49 ms por imagen y tendría que bajar de 33. Se ajustó una recta a 214 bloques del registro:

| Gasto de CPU por imagen | |
|---|---|
| Fijo, haya lo que haya en pantalla | ≈ 16 ms |
| Por cada 100 dibujos | ≈ 2,9 ms |
| Con `BIZNAGA_GLITCH=2` | ≈ 8 ms más |

## Lo que cambia

`BIZNAGA_DIBUJO` es la suma de lo que se quiera encender. Por omisión, 15: todo. Con 0 va como antes.

- **1, rango.** Cada dibujo dice qué vértices usa. Si no, el driver puede tener que recorrer los índices.
- **2, sin reenlazar.** Los dibujos sueltos comparten búfer, y basta con decir en qué vértice empieza cada uno. Necesita
  una función de OpenGL ES 3.2; si el driver no la trae, se ignora.
- **4, menos pases.** El juego pinta cada mapa de luz en una franja invisible, lo copia a su textura y borra el trozo:
  dos pases de GPU por mapa. Ahora se pinta directamente en la textura, con uno. Solo si el trozo estaba borrado, nadie
  más lo usa y el formato coincide; si no, va por el camino de siempre, con los borrados seguidos en un solo pase.
- **8, unir.** La hierba, las partículas o el minimapa son cientos de dibujos seguidos que solo cambian de matriz y de
  color. Van en uno solo: las constantes de cada cual ocupan una ranura de un bloque común y el vértice dice cuál es la
  suya; una malla repetida se dibuja con instancias. El orden no cambia. Hasta que el shader de esta variante está
  compilado, esos dibujos van sueltos, así que no falta nada en pantalla.

## Lo medido en la consola (1 de enero de 2027, 0.1.3, parado en una zona con unos 1240 dibujos)

| | CPU de dibujar |
|---|---|
| Como antes | ≈ 51,6 ms |
| Rango | ≈ 45,0 ms |
| Sin reenlazar | ≈ 50,4 ms |
| Menos pases | ≈ 50,0 ms |
| Las tres | ≈ 43,4 ms |

Un dibujo cuesta 17 µs en el ensayo del driver; unidos de 50 en 50, 0,6. La pantalla seguía en 15 imágenes porque por
encima de 33 ms el juego dibuja un paso de cada dos. «Unir» está sin medir en la consola. El hilo del juego gasta unos
12 ms más en los pasos que se dibujan, así que con este hilo resuelto el límite siguiente es él.

Los píxeles son los mismos. `prueba_gles` lo comprueba con cuadros al azar: sin texturas estiradas, iguales byte a byte.
Con texturas estiradas, la GPU puede redondear un nivel distinto por interpolar en otra posición.

## Medir

```powershell
powershell -ExecutionPolicy Bypass -File scripts\desplegar_pitaya.ps1 -Medir
```

Parado en una zona cargada, dos o tres minutos.
`-Registro` trae `launcher.log` y `cuadro.txt`. `-SinMedir` lo apaga. Las líneas `[banco]` dicen:

- **CPU de dibujar**: como antes, sin unir y con todo, turnándose cada 20 imágenes con la misma escena.
- **Un cuadro**: en qué se va el tiempo, trozo a trozo. Leer el reloj gasta, así que la suma sale más alta que en juego.
- **Sueltos, mallas y estados**: cuántos dibujos podrían unirse.
- **En el programa y el driver, o en el núcleo.**

Con `BIZNAGA_BANCO=2` mide además, al arrancar, lo que cuesta cada orden en el driver con dibujos inventados.

`cuadro.txt` es la lista de dibujos y copias de la imagen más cargada: estados y direcciones, ni texturas ni modelos.
