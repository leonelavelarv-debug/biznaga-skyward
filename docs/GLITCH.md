# Capturar fallos gráficos de un solo cuadro

Una imagen sale mal, dura un cuadro y el juego sigue. Este diagnóstico guarda en RAM lo
último que salió a la pantalla: se pulsa un botón **después** de ver el fallo y se recupera.
También busca candidatos solo. Viene apagado, y apagado no lee la GPU, no reserva memoria,
no abre otro hilo y no cambia ningún botón.

## Encenderlo

En `ports/biznagaskyward/env.txt`, y reiniciar:

```ini
BIZNAGA_GLITCH=2
BIZNAGA_GLITCH_MAX=5
BIZNAGA_SONDA=0
BIZNAGA_FOTOS=0
TUNA_DEBUG=1
```

Si alguna de esas líneas ya estaba con otro valor, cámbiala: si se repite, manda la última.

| Opción | Qué hace |
|---|---|
| `BIZNAGA_GLITCH=0` o sin la línea | Apagado. |
| `BIZNAGA_GLITCH=1` | Historial y marca manual. |
| `BIZNAGA_GLITCH=2` | Además, el detector automático. |
| `BIZNAGA_GLITCH_MAX=5` | Incidentes automáticos por sesión. La marca manual no cuenta. |
| `BIZNAGA_GLITCH_ANCHO=160` | Miniaturas de 160x120 en vez de 320x240, si frena el juego. |

`launcher.log` debe decir `[glitch] modo 2 (manual y automático), 320x240, …`.

## Usarlo

- **Con `TUNA_DEBUG=1`, un clic de R3** marca. Púlsalo en cuanto veas el fallo: se guardan la
  imagen de ese momento, las 29 anteriores (unos 2 o 3 segundos) y las 5 siguientes.
- L3 + R3 sigue cambiando el salto de dibujo y no guarda nada, en cualquier orden.
- En la PC la marca es F11. F12 sigue siendo la foto normal.
- Sin `TUNA_DEBUG`, R3 es el de siempre (centrar) y el detector trabaja igual en modo 2.
- Con `TUNA_DEBUG=1`, L3 cambia la resolución, la alforja es → + ↓ y centrar es → + ↑.
- Espera un par de segundos entre marcas. Si la tarjeta aún escribe las anteriores, el
  registro lo dice y la marca no se guarda.

Para apagarlo, borra `BIZNAGA_GLITCH` (o ponlo a 0) y `TUNA_DEBUG`, y reinicia.

## Qué mirar

`ports/biznagaskyward/Capturas/Glitches/<sesión>_<número>/`. Empieza por **`comparacion.bmp`**
y sigue con **`incidente.txt`**. Para que lo revise otra persona, comparte la carpeta entera del
incidente y `launcher.log`.

| Archivo | Contenido |
|---|---|
| `comparacion.bmp` | Antes, sospechosa y después. `AUSENTE` si no hay vecino comparable. |
| `diferencias.bmp` | En claro, lo que solo está en la sospechosa; en verde, la región. |
| `incidente.txt` | Motivo, región, puntuación, qué cambió entre los tres y pistas. |
| `cuadros/` | Todas las imágenes, con el número de presentación. |
| `cuadros.csv` | Contadores de cada imagen. `ms_gpu` solo si la medida de ese cuadro llegó. |
| `dibujos.csv` | Órdenes gráficas de los tres cuadros, primero las de la región. |
| `dibujos_todos.csv` | Solo si la selección es provisional: las de todos los cuadros. |
| `INCOMPLETO.txt` | Está si no se terminó de escribir. |

La marca y el sospechoso son cosas distintas: la marca es cuándo reaccionó el jugador. Si el
detector no ve nada claro, el sospechoso se anuncia como **provisional** y hay que buscar en
`cuadros/`.

En las tablas, `orden_local` es el puesto dentro de su cuadro. `shader`, `texturas`, `geometria`,
`matrices` y `constantes` son huellas del contenido, comparables entre cuadros de la misma
sesión. `frente_al_anterior` empareja por contenido: `NUEVA`, `FALTA EN LA SOSPECHOSA`, `otra
matriz`, `otras constantes`, `distinta suerte`. Es un resumen: no sirve para volver a dibujar.

## De una pista a una causa

Un shader pendiente o un dibujo que falta son pistas. Para saber la causa hay que repetir el
fallo cambiando **una sola opción por prueba** y volviendo a la referencia entre intentos:

| Pista | Prueba |
|---|---|
| Dibujos sin shader | `BIZNAGA_SHADERS_ESPERA=1` |
| Malla deformada o ausente | `BIZNAGA_MALLAS=0` |
| Luz o sombra que salta | `BIZNAGA_LUZ_CACHE=0` |
| Zonas con mezcla rara | `BIZNAGA_LEER_DST=0` |
| Cambio de escala en ese cuadro | `BIZNAGA_ESCALA=100` |
| Imagen a medias, orden cambiado | `BIZNAGA_HILO_GX=0`, `BIZNAGA_SALTO=0` |

Los shaders se guardan en `cache/`: la segunda vez que se pasa por un sitio ya están, y ese
fallo no vuelve a salir. Si el fallo se ve al filmar la pantalla y no en `cuadros/`, puede estar
en la presentación, después de esta captura, o ser más pequeño que la miniatura.

## Dos ejemplos reales (0.2.19)

- **`escala, %` cambia justo en la sospechosa** y la imagen siguiente ya sale bien: era el
  primer cuadro a la escala nueva. Corregido.
- **Marca con R3 y `SELECCIÓN PROVISIONAL`**: el fallo seguía en todas las imágenes siguientes,
  y el detector solo busca lo que dura un cuadro. Se vio mirando `cuadros/` en orden y
  comparando las copias de `dibujos_todos.csv` antes y después. Corregido.

Un personaje que se mueve deprisa a menos de 10 imágenes por segundo da alertas de uno o dos
bloques. Gastan el cupo automático: con `BIZNAGA_GLITCH_MAX=20` queda sitio para las demás.

## Cómo funciona

`glitch.cpp` (historial, detector, incidentes), `glitch_gl.cpp` (lectura), `glitch_traza.cpp`
(órdenes), `glitch_paquete.cpp` (archivos), `clics.h` (R3 y L3). `anfitrion.cpp` los llama.

1. Tras `presentar()` y antes de cualquier foto o del intercambio, el framebuffer 0 se reduce
   en la GPU a RGB565 y se lee con tres PBO y sus vallas, sin esperar. Si los tres están
   ocupados la muestra se apunta como perdida. Si el driver no lee RGB565, se lee RGBA8.
2. El historial son 36 presentaciones: 30, la que confirma y lo que tarda una lectura. Un
   incidente retiene las suyas, y lo retenido no se reutiliza hasta que está escrito.
3. Con A, B y C seguidas, cada bloque de 16x16 suma `max(0, min(d(A,B), d(B,C)) - d(A,C))`;
   `d` es la diferencia media, mitad color y mitad luminancia, de 0 a 255.
4. El escritor va en otro hilo, con prioridad baja y archivo a archivo. Al salir se le esperan
   4 segundos como mucho; si no llega, el paquete queda marcado como incompleto.

| Umbral | Valor |
|---|---|
| Un bloque cuenta | 18, con d(A,C) menor que la mitad |
| Grupo de 2 o más bloques contiguos | suma 50 |
| Bloque aislado | 45 |
| Destello de pantalla completa | 10 en el 70 % de los bloques |
| Pausa entre automáticos | 3 s |

No se compara a través de huecos, de una foto normal (repinta la escena), de una pantalla negra
que pide el juego, de los videos ni con `BIZNAGA_SONDA=1`. Repetir la misma imagen no es un
hueco.

Memoria: 7,5 MiB con el historial, hasta 14,3 mientras un incidente se escribe, más 0,6 de la
GPU (1,2 si lee RGBA8). Cada incidente ocupa unos 6 MB en la tarjeta; con menos de 48 MB
libres no se guarda.

## Límites

- Un relámpago, una chispa o un efecto del juego que dura un cuadro también es un candidato.
  Los de pantalla completa salen como AMBIGUO.
- Un objeto que cruza rápido solo está en B. Se le reconoce porque se le ve a un lado antes y al
  otro después, y no abre incidente (se cuenta en el registro). Si solo asoma por el borde en un
  cuadro, no se distingue.
- Una textura que se repite, con la cámara girando deprisa, puede engañar al detector. Y un
  hueco que deja ver un fondo con dibujo repetido puede pasar por objeto en movimiento.
- Si el fallo dura dos cuadros o más, el detector no lo ve. La marca manual sí lo guarda.
- Los umbrales salen de escenas inventadas. Con las del juego habrá que ajustarlos.
- Se buscan valores no finitos en matrices y posiciones en coma flotante; no en texturas ni en
  constantes de color.

## Pruebas

`bash scripts/probar_glitch.sh` (con una carpeta detrás, deja ahí los incidentes sintéticos).
Comprueba el parche, la malla ausente y el destello del cuadro 100, la marca del 112, diez
escenas sin fallo, lecturas tardías y perdidas, el historial lleno, dos marcas seguidas, poco
espacio, la salida a mitad, la lectura en OpenGL ES y la ventana con R3, L3 + R3, F11 y F12.

**Falta en la consola:** la misma ruta durante 60 s en modos 0, 1 y 2, con la caché de shaders
ya hecha. `launcher.log` da cada 10 s las imágenes y pasos por segundo, el p95 y una línea
`[glitch]` con lo que cuesta cada muestra, las perdidas, los candidatos y la RAM.
