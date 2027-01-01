# El hilo de dibujo

Con Pitaya el juego avanza a sus 30 pasos por segundo, pero la pantalla muestra 15 imágenes: el hilo que manda los
dibujos a la GPU necesita unos 49 ms por imagen y tendría que bajar de 33. Se ajustó una recta a 214 bloques del registro:

| Gasto de CPU por imagen | |
|---|---|
| Fijo, haya lo que haya en pantalla | ≈ 16 ms |
| Por cada 100 dibujos | ≈ 2,9 ms |
| Con `BIZNAGA_GLITCH=2` | ≈ 8 ms más |

## Lo que cambia

`BIZNAGA_DIBUJO` es la suma de lo que se quiera encender. Por omisión, 5. Con 0 todo va como antes.

- **1, rango.** Cada dibujo dice qué vértices usa. Si no, el driver puede tener que recorrer los índices.
- **2, sin reenlazar.** Los dibujos sueltos comparten búfer, y basta con decir en qué vértice empieza cada uno. Está
  apagado hasta medirlo. Necesita una función de OpenGL ES 3.2; si el driver no la trae, se ignora.
- **4, menos pases.** El juego pinta cada mapa de luz en una franja invisible, lo copia a su textura y borra el trozo:
  dos pases de GPU por mapa. Ahora se pinta directamente en la textura, con uno. Solo si el trozo estaba borrado, nadie
  más lo usa y el formato coincide; si no, va por el camino de siempre, con los borrados seguidos en un solo pase.

Los píxeles son los mismos. `prueba_gles` lo comprueba con cuadros al azar: sin texturas estiradas, iguales byte a byte.
Con texturas estiradas, la GPU puede redondear un nivel distinto por interpolar en otra posición.

## Medir

```powershell
powershell -ExecutionPolicy Bypass -File scripts\desplegar_pitaya.ps1 -Medir
```

Al entrar, la pantalla tarda unos segundos más: se mide el driver. Después, parado en una zona cargada, dos o tres minutos.
`-Registro` trae `launcher.log` y `cuadro.txt`. `-SinMedir` lo apaga. Las líneas `[banco]` dicen:

- **Lo que cuesta cada orden** en el driver, con dibujos inventados.
- **CPU de dibujar**: las cinco formas, turnándose cada 20 imágenes con la misma escena.
- **Un cuadro**: en qué se va el tiempo, trozo a trozo. Leer el reloj gasta, así que la suma sale más alta que en juego.
- **Sueltos, mallas y estados**: cuántos dibujos podrían unirse.
- **En el programa y el driver, o en el núcleo.**

`cuadro.txt` es la lista de dibujos y copias de la imagen más cargada: estados y direcciones, ni texturas ni modelos.
