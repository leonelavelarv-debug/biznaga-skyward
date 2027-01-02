# El hilo de dibujo

Con Pitaya el juego avanza a sus 30 pasos por segundo, pero la pantalla mostraba 15 imágenes. Una parte era el hilo que
manda los dibujos a la GPU, que necesitaba unos 49 ms por imagen; la otra, la regla que salta imágenes (al final). Se ajustó una recta a 214 bloques del registro:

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

Un dibujo cuesta 17 µs en el ensayo del driver; unidos de 50 en 50, 0,6. Con «unir» (0.1.4), quieto en el mismo sitio, los
dibujos por imagen bajaron de unos 1230 a unos 735 y este hilo a 37-38,5 ms.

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

## Por qué seguía en 15 imágenes exactas

La regla que salta imágenes cuando el juego se atrasa (`salto.h`) se trababa sola, por dos errores:

1. Miraba el reloj después de mandar la imagen, unos 12 ms más tarde en los pasos que dibujan que en los que no, y ese
   vaivén le parecía atraso. Corregido en la 0.1.5.
2. Contaba con que los pasos cortos devolvieran el atraso, y el juego no acorta pasos: un refresco perdido no lo
   recupera, sigue desde ahí. Después de una carga, la deuda bajaba 1 ms por segundo y la pantalla pasaba hasta minuto y
   medio en 15. Se ve en el registro de la 0.1.5 (15,0 durante unos 100 s tras cada bajón) y una simulación lo repite.

Desde la 0.1.6, si un paso llega a tiempo y al hilo le sobró tiempo para esperar a la pantalla, no debe nada. El margen
para saltar depende de lo que cuesta un paso con imagen, para no perder refrescos. El registro dice por qué se salta y
cuánto le sobra al hilo del juego: `salto: N por atraso y N por cola llena | al hilo del juego le sobran X ms por paso`.

En la consola, quieto en el mismo sitio, la 0.1.6 pasó de 15 a entre 20,2 y 20,9 imágenes por segundo, con 30 pasos.

Unir los dibujos y entregar el cuadro lo hace el hilo que interpreta (`Cola::entregar`), no el del juego.

## Imágenes que se tiraban

En ese mismo registro el juego hacía unas 22,5 imágenes por segundo (hasta 26) y se veían 20,5: el hilo de dibujo tarda
unos 46 ms y las que no alcanzaba se tiraban. Desde la 0.1.7 la regla calcula cuándo quedará libre
(`port_tuna_renderer_free`) y no pide una imagen si la del paso siguiente también llega a tiempo. También salta si hay
tres esperando: con tres, el motor frena al juego entero.

## El hilo de dibujo espera

Por imagen gasta casi la misma CPU a 15 imágenes que a 20 (36 y 37,5 ms), pero tarda 37 y 46 ms: unos 8 ms está parado.
Con la 0.1.7 se descartó la falta de núcleo: el hilo solo pasa 1,3 ms por imagen listo sin que le toque, y dar prioridad
a los hilos del juego y del dibujo (`BIZNAGA_PRIO`, ya quitado) dejó las mismas imágenes: 20,6 y 20,5.

La sospecha de entonces fue la espera al refresco. La pantalla de la consola tiene dos búferes (640x960 de memoria) y el driver no deja empezar
otra imagen hasta que suelta uno: todo se redondea a 16,7 ms, y 38 ms de trabajo ocupan 50. En el registro de la 0.1.8
cada imagen dura un número entero de refrescos: la media que sale de contarlos es 49,5 ms y la real, 49,4. Pedir que no
espere (`BIZNAGA_VSYNC=0`) no cambió nada: el driver no hace caso.

Desde la 0.1.9 (`entrega.h`, `BIZNAGA_ENTREGA=1` en Pitaya) el hilo de dibujo deja cada imagen en una textura, de tres
que se turnan, y otro hilo con su propio contexto la enseña y hace la espera. En la PC, con ventana, una pantalla de dos
búferes simulada y 30 ms de carga, pasa de 20,0 a 31,8 imágenes por segundo, en orden, sin perder ninguna e iguales píxel
a píxel.

En la consola la 0.1.9 no dio nada: 20,2 a 21,1 imágenes, como antes. El driver encola la presentación y vuelve en
0,4 ms, así que la textura recién enseñada ya parecía libre y se pintaba siempre en la misma: el turno de tres no
existía. Mi pantalla simulada sí bloqueaba al presentar y no lo enseñó. Desde la 0.1.10 se turnan de verdad, y además la
escena y la capa del HUD alternan entre dos superficies (`BIZNAGA_ALTERNA`), para no pintar encima de una imagen que la
GPU puede estar leyendo todavía.

Y puede que la pantalla no sea la causa, o no toda. En ese registro el tiempo parado más el ocioso suman siempre unos 11 ms
por imagen, lo mismo que trabaja el hilo del driver (`mali-cmar-backe`, 11,5): también puede ser que el hilo de dibujo lo
espere a él. Para distinguirlo, el registro dice en qué parte se para (franja, copias, escena, HUD, final) y a quién:
cuánto trabajó el hilo del driver durante los parones y en cuántos acabó la GPU la imagen anterior.

La 0.1.10 tampoco subió: 20,2 a 20,9. Pero dice dónde se para, y es siempre en el mismo sitio: una vez por imagen, al
pintar la escena, unos 7 ms. La GPU casi nunca acaba la imagen anterior en ese rato. El hilo del driver, sí: trabaja 2,7
ms, y el mismo registro dice que pasa otros 4,9 por imagen listo para correr y sin núcleo. Sumados dan los 7 del parón.
Como en la 0.1.7 se subió por igual la prioridad del juego, del dibujo y del driver, el driver siguió esperando. La
0.1.11 le da turno fijo solo a él (`BIZNAGA_TURNO=1`) y, aparte, un núcleo propio al hilo del juego (`2`), que también
pierde unos 20 ms por segundo esperando. En Pitaya se turnan (`3`) y la línea `turno:` del registro las compara.

No era eso. Con 14 bloques de cada manera: 20,4 imágenes sin tocar nada, 20,3 con el driver primero y 20,1 con el núcleo
aparte. El driver dejó de esperar núcleo (de 102 a 0 ms por segundo) y el parón siguió en 5,3 ms. Desde la 0.1.12 vuelve
a repartirlos el sistema (`BIZNAGA_TURNO=0`). La causa de esos 5 ms sigue sin saberse.

La resolución automática ya no baja mientras la GPU acabe antes que el hilo de dibujo. Un pico al cargar la dejaba al
90 % toda la partida, y ampliar la escena cuesta un pase más: 47 ms por imagen al 90 % y 43 al 100 %, en el mismo sitio.

Reordenar dibujos que no se tocan en pantalla para unir más no compensa: en el cuadro medido, 328 grupos pasan a 325.

## Sombras y mapas de luz, en imágenes alternas

En el cuadro medido, 84 de los 690 dibujos y dos copias son la silueta de Link, pieza por pieza, en una textura de 256 x
256 que solo sirve para su sombra; y 13 de los 48 pases son mapas de luz de 32 x 32. El juego los rehace en cada imagen,
y cuestan en los tres hilos. Como esas texturas siguen en la GPU, desde la 0.1.12 (`alterno.h`, `BIZNAGA_CADA=2`) una
imagen rehace las sombras y la siguiente las luces.

- El sitio, el tamaño y el origen de cada sombra se calculan siempre. Solo el contorno es el de la imagen anterior.
- El brillo de los mapas de luz va una imagen por detrás al girar la cámara.
- Se rehacen sin esperar turno si aparece alguien, si cambian sus piezas o la zona, o si la GPU olvidó alguna copia.
- Un cuadro con esas texturas ya no se puede tirar cuando el hilo de dibujo se atrasa: el siguiente las necesita.

El registro dice cuántas se hicieron y cuántas se aprovecharon (`sombras:`). `BIZNAGA_CADA=1` lo quita.

En la consola (0.1.12, quieto en el mismo sitio, 11 bloques): de 20,6 a 23,5 imágenes por segundo. Dibujar baja de 43,5 a
37,8 ms y los pases de 48 a 37,5. Ese hilo ya queda libre unos 4 ms por imagen: ahora manda el del juego (docs/PITAYA.md).
