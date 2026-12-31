# Cómo funciona Biznaga

```
hilo del juego                         hilo de dibujo
FIFO GX → fifo.cpp → grabador.cpp  →   plan.cpp → pintor.cpp → pantalla
          (registros)  (geometría,     (orden de   (GLES 3.2)
                        constantes)     pases)
                          └ texturas.cpp    └ tev.cpp (shaders, otro hilo)
```

El hilo del juego entrega el cuadro ya resuelto. El de dibujo no vuelve a mirar
registros de la Wii.

## Para la GPU

- **Color en media precisión.** El TEV se escribe en `mediump`. Un análisis de
  rangos decide dónde hace falta recortar o envolver a 8 bits.
- **Solo lo que se ve.** Se recorre el TEV hacia atrás y se quitan las etapas,
  texturas y coordenadas que no llegan a la salida.
- **Constantes en bloques UBO** de posición fija. Las matrices llegan
  multiplicadas: el vértice no consulta texturas de datos.
- **Mapas de luz aparte.** Las filas 456–527 del EFB son otra superficie. Se
  dibujan juntas antes de la escena, y si no cambiaron se saltan enteras.
- **Formato del EFB perezoso.** El cambio RGB8 ↔ RGBA6 se hace solo si algo lee o
  dibuja en el formato nuevo. Ida y vuelta sin uso: no se hace nada.
- **Borrados al abrir el pase**, profundidad descartada al final y presentación
  directa desde la escena, sin copia a XFB.
- **Resolución interna** de 50 a 100 %, automática o fija, con HUD nítido.

- **Efectos opcionales.** `BIZNAGA_SIN` apaga el desenfoque y el resplandor desde
  dentro del juego: desaparecen también sus copias y cambios de formato. Se
  cambian dos punteros de una tabla virtual en la RAM, entre cuadros, y solo si
  la tabla aparece exactamente una vez.

## Para la CPU

- **Mallas fijas.** La geometría de 48 vértices o más se decodifica y sube una vez. Cada
  cuadro se comprueba con CRC32 por hardware si el juego la tocó.
- Vértices de 16 bits cuando el juego los da así, y sin duplicados.
- Texturas en R8, RG8, RGB565 o RGB5A1 cuando no se pierde nada.
- Dibujos seguidos con el mismo estado, unidos en uno.

- **Video en nativo.** El decodificador THP del juego, traducido, no llegaba ni a
  10 cuadros por segundo. `src/thp.cpp` lo sustituye al enlazar (`--wrap`): no hay
  que retraducir ni recompilar el juego, y el original queda de reserva.

- **La FIFO, en otro núcleo.** El juego escribe comandos y el hilo `biznaga-gx` los
  interpreta a la vez. `GXFlush`, `GXDrawDone` y `GXCopyDisp` esperan a que acabe, así
  que el juego nunca cambia un dato que aún falte por leer.

## Lo que dice la consola (0.1.3)

De 71 tramos de juego en 3D: cuadro medio 75 ms, casi todo en el hilo del juego.
El dibujo cuesta 7 ms + 3,7 ms por cada 100 dibujos en la CPU, y la GPU 13 ms. Interpretar
la FIFO, 1,1 ms por cada 100 dibujos y otro tanto por cada 10 000 triángulos. La escala
automática miraba también el tiempo de CPU y bajaba a 50 % sin ganar nada; ahora
solo mira la GPU.

## Dos errores de la 0.1.2

- *Skyward Sword* copia 608x456 a la pantalla, no 640x456. Biznaga tomaba esa copia
  por parcial y borraba el EFB en el acto, antes de enseñar la imagen: todo negro.
  Ahora el borrado tras la copia a pantalla espera siempre al cuadro siguiente.
- Subir varias texturas nuevas en un mismo dibujo dejaba la unidad 0 con la última.
  Afectaba a los videos, que estrenan tres por cuadro.

## El agua lisa del baño (0.2.3)

El agua lee la pantalla ya pintada y una textura de olas mueve esa lectura unos
texeles. En la captura salía de un solo color, el de la esquina inferior derecha:
la lectura caía muy lejos y se quedaba en el borde.

- El exponente de la matriz de olas va repartido en tres registros, dos bits en
  cada uno. La GPU de la Wii no mira el bit de arriba (Dolphin hace lo mismo) y
  Biznaga sí: con él puesto, unos texeles se volvían miles. `aguaRefractada` en
  `prueba_gles` da un agua lisa sin el arreglo y la correcta con él.
- Las olas de 5, 4 y 3 bits usan los bits altos de cada muestra, no los bajos.

La captura que mostró el fallo no guardaba esa matriz. Ahora el `.txt` trae una línea
`indirecta` por dibujo y, si hay agua así, la captura añade `_olas.bmp` (la textura
de olas) y `_sinolas.bmp` (la misma imagen sin deformar).

## Llamadas por puntero y en qué se va el tiempo (0.2.2)

La 0.2.1 en la consola, 60 minutos: 20,5 pasos por segundo de mediana. El eco bajó del
4 al 1,2 %. Un paso con imagen cuesta 61 ms y uno sin ella 35.

- **Llamadas por puntero.** `InvokeIndirectCpu` y `__ptmf_scall` sumaban un 4,2 %:
  buscan cada destino en una tabla que no cabe en la caché. Ahora los últimos 512 se
  recuerdan en 8 KiB por hilo (16 desde la 0.2.14). Misma traza que el runtime en 800 000 llamadas al azar.
- **Pasos sin imagen.** Tampoco pasan ya por la escena 3D, que costaba 3 ms sin nada
  que dibujar. `BIZNAGA_ESCENA_VACIA=1` vuelve a lo de antes.
- **Medidas.** La línea `[cpu]` da los contadores del Cortex-A53: cuánto espera por
  código, por datos o por decimales. Al salir, el registro termina con el perfil de
  toda la partida, separado por partes del paso.

## Iconos del HUD y eco del sonido (0.2.1)

- **Iconos con colores rotos** (la rupia, el botón +). Son texturas con paleta, y su
  dirección se cortaba a los 21 bits de GameCube. En la Wii son 24: lo que estaba en
  MEM2 se leía de otro sitio.
- **Eco.** `AXFXReverbStdExpCallback` era lo que más gastaba en el hilo del juego (4 %).
  `tuna_eco.h` hace lo mismo por tandas de 96 muestras, con vectores. Resultado
  idéntico bit a bit en 300 configuraciones al azar.
- El registro separa la escena, el HUD, los huesos y el resto de cada paso, y el perfil
  ya nombra las funciones débiles (antes salían como `TunaSSLanguage`).

## Velocidad: salto de dibujo (0.2.0)

La 0.1.9 en la consola: 13,7 fps de mediana con el hilo del juego al 98 %. El juego
avanza un paso por imagen, así que a 14 fps va a menos de la mitad de su velocidad.

- **Salto de dibujo** (`salto.cpp`, `puente_ss.cpp`). Con retraso, uno de cada dos
  pasos como mucho mueve el juego sin apuntar ni mandar su imagen. Más pasos por
  segundo a cambio de menos imágenes. A 30 no salta nada. Los eventos, el sonido y la
  lógica corren todos los pasos. `BIZNAGA_SALTO=0` o L3 + R3 a la vez lo apagan.
  En la simulación, un paso de 35 ms de lógica y 38 de imagen pasa de 13,6 a 18,2
  pasos por segundo, con 9,2 imágenes. En la consola, 20,6 pasos de mediana (de 12 a
  30) y unas 10 imágenes. Si el
  registro dice «se descarta desde el bucle», el compilador integró `drawBefore` en
  quien la llama: el salto funciona igual y ahorra un poco menos.
- **Vía rápida de comandos.** El runtime escribe cada dato gráfico directo en el búfer
  de Biznaga, sin llamar a una función (`listas.py` cambia `pipeWrite`).
- **Matrices** (`matrices.h`). `PSMTXConcat` va con NEON sobre la memoria del juego,
  incluida la caché bloqueada.

El registro lleva una línea nueva, `pasos:`, con la velocidad real del juego y lo que
cuesta un paso con imagen y sin ella.

## Mapas de luz: ondas y granulado (0.1.9)

Las ondas de la estatua y el pelo, y el granulado que la 0.1.8 dejó en los personajes,
tenían dos causas. Los `_luz.bmp` de la consola las enseñaron: en vez de una esfera
suave se veían rayas.

- **Escala de la coordenada con etapas indirectas.** Una misma coordenada lee el mapa de
  normales (32x32) y nombra la rampa (64x4). Biznaga la normalizaba al tamaño de la rampa:
  la mitad en horizontal y ocho veces en vertical. Ahora va en texeles, como en la GPU de
  la Wii, y cada lectura la divide entre su propia textura. La máscara del desenfoque por
  distancia tenía el mismo fallo (85 veces en vertical).
- **Segunda matriz de las coordenadas.** `XF 0x1012` la activa y el SDK lo escribe en
  `__GXInitRevisionBits`, que el runtime deja vacía. Sin ella, la normal no se normalizaba
  ni pasaba por la matriz de entorno, y se dividía entre su propia Z. Biznaga arranca con
  ese registro encendido.

## Los dos fallos de las capturas (0.2.19)

Siete incidentes de la consola (docs/GLITCH.md). Tres son un personaje que se mueve rápido
a 9 imágenes por segundo. Los otros cuatro son dos fallos de Biznaga:

- **Un cuadro roto al cambiar la escala interna** (incidentes 1, 2 y 3: 100 → 90 % y
  90 → 100 %). Al cambiar la escala, todas las copias del EFB cambian de tamaño y sobran
  texturas viejas. A partir de nueve se borran a mitad del cuadro, y al borrarlas se olvida
  el estado de GL conocido. El recorte olvidado se daba por apagado, pero en GL seguía
  encendido: las copias siguientes salían cortadas por el último recorte y el resto era
  memoria sin escribir. La escena se repone desde una de esas copias. Ahora el recorte
  olvidado queda como «no se sabe» y se vuelve a poner. Puede pasar también sin cambio de
  escala, si un efecto cambia de tamaño con muchas texturas de sobra.
- **Banda gris a la derecha y abajo al abrir el manto** (incidente 7, continuo). Es la banda
  de la 0.1.8 con otra medida: el juego repone 448x255 de 608x340. El arreglo de entonces
  solo completaba el ancho; ahora también el alto. De dónde saca el juego ese tamaño sigue
  sin saberse. Cada medida nueva queda en el registro (`reposición de pantalla: …`).

`prueba_gles` reproduce los dos (`cambioDeEscala`, `reposicionEstrecha`): sin los arreglos
fallan todos los puntos del primer cuadro tras cada cambio de escala.

## Banda lateral, línea vertical y luz de la ropa (0.1.8)

- **Banda clara a la derecha.** EGG guarda la escena (608 px) antes de sus efectos y la
  repone con un cuadro. En la habitación de Link ese cuadro llega con 527 px: la escena
  sale encogida y a la derecha asoma lo que dejó el efecto. De dónde saca el juego ese
  ancho no se sabe todavía. Biznaga completa la reposición a la región guardada y lo
  apunta una vez en el registro (`reposición de pantalla: …`).
- **Línea vertical en el centro.** Por debajo del 100 % la escena se ampliaba antes de
  reponer la zona de trabajo de los efectos, porque ese cuadro parecía HUD. La fracción
  de píxel del borde quedaba sin cubrir. Reponer y sumar efectos ya va con la escena, y
  esas mezclas a pantalla completa cuestan menos.
- **Mallas con huesos.** Con índices de matriz de textura por vértice, la escala de la
  coordenada normal se aplicaba también a la que sale de la normal (mapas de luz). Cada
  coordenada lleva ahora la suya.
- Cada captura guarda un `_luz.bmp` con los mapas de luz del cuadro, y el `.txt` incluye
  las matrices de cada coordenada.

## Ruido por debajo del 100 % y tramos a 3 fps (0.1.7)

- El enfoque deja el EFB un rato en RGB8, con los bits de RGBA6 repartidos entre otros
  canales. Con la escala por debajo del 100 %, la escena se amplía antes de pintar el HUD
  y esa ampliación interpolaba los bits mezclados: ruido de colores en los bordes. Ahora
  se vuelve al formato correcto antes de ampliar y antes de presentar.
- El hilo de dibujo pintaba hasta cuatro cuadros atrasados y enseñaba solo el último.
  Si pintar uno costaba tanto como hacerlo, nunca se ponía al día. Ahora enseña cada
  cuadro que pinta y se salta los atrasados cuyas copias son pasos de un efecto (siempre
  se leen en su mismo cuadro).

## Las listas de comandos (0.1.6)

EGG graba al arrancar una lista (`GXBeginDisplayList`) con cada rectángulo de pantalla
completa, y la usa para casi todos sus efectos. El runtime devolvía su largo real, 11
bytes, y Biznaga lo recortaba a múltiplos de 32 como hace la GPU de la Wii: quedaba en 0
y no se dibujaba ninguno. Se veía la zona de trabajo de los efectos sin restaurar (cajas
negra y verde) y las franjas del 4:3 sin pintar. Ahora la lista se rellena a 32 bytes,
como en el SDK, y Biznaga lee el tamaño tal cual.

## Dos errores de la 0.1.4

- Un canal de color sin luces y con el material en registro se confundía con un canal
  sin usar, y valía negro con alfa 0. Lo que se mezclaba por alfa no se veía (las
  franjas negras del 4:3) y lo demás salía negro. EGG usa ese estado para casi todos
  sus cuadros de pantalla completa.
- Las copias de dos canales (RG8, GB8 y la profundidad Z16) llegaban con los canales
  al revés: el primero va en I y el segundo en A. El enfoque leía el byte medio de la
  profundidad en vez del alto.

Cada captura guarda al lado un `.txt` con los dibujos y copias de ese cuadro, en
orden, para saber qué pintó cada zona.

## Límites conocidos

- Las texturas CMPR se expanden a 16 bits: la Mali no lee ese formato. Cocinarlas
  a ASTC en la PC es el siguiente paso lógico.
- No están: relieve por coordenadas (*emboss*), ajuste lateral de niebla
  y paletas aplicadas sobre copias del EFB.
- `GXPeekZ` lo resuelve el runtime, no Biznaga.

## Pruebas

`scripts/probar.sh` escribe comandos GX sintéticos y mira los píxeles: orientación,
formatos de textura, luz, matrices, copias, conversiones, escala y cola. El TEV
se compara con una referencia entera independiente, con configuraciones al azar,
también redondeando a media precisión.

Mesa no reproduce los fallos del driver de ARM ni su velocidad. Lo que diga la
consola manda.

## Vigilante de atascos (0.2.6)

Si el juego deja de entregar imágenes, el hilo de dibujo lo anota en `launcher.log`
con renglones `[atasco]`: a los 4 y a los 10 segundos, y al salir con Select + Start.
Las cargas largas también paran la imagen; ahí sale después `el juego siguió tras …`.

- **Primer renglón.** `da vueltas sin parar` es un bucle que no acaba; `está esperando algo`, un hilo dormido.
- **`dónde` y `pila 0`-`3`.** Funciones en las que está y quién las llamó. Lo que se repite en las cuatro pilas es quien no termina. `func_XXXXXXXX` es la dirección en el juego.
- **`r0`…`f24`, `llamadas del juego`, `rN->`.** Registros, pila y datos apuntados del juego. El código traducido puede llevarlos algo atrasados.
- **`hilo`.** Los hilos del juego y qué espera cada uno.

Necesita el perfilador (`BIZNAGA_PERFIL`, encendido de fábrica) y `simbolos.txt`.

## Valores que no son números (0.2.7)

El congelamiento al andar con L1 pulsado en la sala de práctica era un bucle del propio
juego. `AnimSoundImpl::UpdateForward` avanza de cuadro en cuadro hasta llegar al actual
de la animación de Link; si ese cuadro es NaN («no es un número») no llega nunca. El
registro de la 0.2.6 lo muestra con la pila, el contador de vueltas y el NaN en memoria.
A la vez, el juego daba por hecho un espadazo hacia arriba que nadie había pedido.

- `biznaga/src/puente_ss.cpp`: un cuadro NaN no llega al bucle; ese sonido se omite.
- `biznaga/src/cordura.cpp`: al acabar cada paso, si un valor de Link pasó a NaN, vuelve al anterior, y su animación a un cuadro válido. Lo anota: `[nan] paso N, acción A->B: … +1274=0.5` (desplazamiento dentro del actor y valor repuesto). `BIZNAGA_CORDURA=0` apaga esta parte.
- `plataforma/runtime/ss_input.py`: el mando virtual tiembla 0,1 grados con la espada en la mano. Antes estaba perfectamente quieto, cosa imposible en una Wii. Es la explicación más probable de dónde nace el NaN, aún sin comprobar.

Desde la 0.2.8 no se tocan las parejas de ángulos de 16 bits, que a veces tienen la misma
forma que un NaN (`+1264`, la cabeza), y cada valor se anota como mucho tres veces. En la
0.2.7, `+395c` pasaba de menos infinito a NaN en cada paso de un espadazo con objetivo
fijado: es el candidato a origen, sin confirmar.

## El terreno del mapa (0.2.8)

Al abrir el mapa el juego dibuja el terreno, lo copia a una textura de 608x456 (RGB5A3) y
la pone en el recuadro `P_map_00` (`dLytMapCapture_c`). En los volcados de la 0.2.7 están
el dibujo y la copia, pero el recuadro sigue con su relleno de 16x16. Por qué el juego no
la cambia no se sabe todavía: esas funciones no están descifradas en la decompilación.

`biznaga/src/mapa.cpp` lo comprueba justo antes de dibujar el mapa: busca la textura en
`MapRelated` (o, si el juego ya la soltó, usa la última copia de ese tamaño) y la pone con
el mismo cambio que haría `TexMap::ReplaceImage`. Solo toca un recuadro que se llame
`P_map_00`. Lo anota al abrir el mapa: `[mapa] le pongo la del terreno: tenía … 16x16`,
con cuántas veces la pidió el juego y cuántas no la había. `BIZNAGA_MAPA=0` lo apaga.

## Las funciones más usadas, juntas (0.2.11)

El contador del procesador dice que entre el 44 y el 55 % del tiempo del juego se va en
esperar código. Unas 1000 funciones hacen el 93 % del trabajo, y estaban repartidas entre
77 000. `plataforma/orden.py` las junta:

1. `orden.py perfil` lee la tabla que `launcher.log` lleva al final (`== perfil de la
   partida`) y hace `plataforma/orden/SOUE01.txt`: primero lo común a todo, luego la
   lógica, la escena, el HUD y lo menos usado; dentro de cada parte, por dirección. El que
   va en el repositorio sale de seis partidas reales, con 869 865 muestras.
2. `orden.py fragmentos` copia esas funciones de los fragmentos traducidos a
   `salida/calientes`, con las pequeñas a las que llaman, para que sigan integradas.
3. Se compilan con las mismas opciones y cada una en su sección, y el enlazador las pone
   seguidas y delante. Lo ya compilado no se toca: sus copias quedan sin usar. Las
   funciones que Biznaga desvía no se copian.

`construir.sh` lo hace solo y dice cuántos KiB ocupan seguidas. `CALIENTES=0` vuelve al
ejecutable de antes; `CALIENTES_OPT` cambia sus opciones de compilación. Sin
archivo de orden para el disco (SOUP01, por ahora) no cambia nada.

**Resultado en la consola (sesión de 0.2.11):** nada apreciable. Con 600-700 dibujos por
imagen, 32,7 ms por paso contra 32,9 de la 0.2.9, y los mismos fallos de L1 de código (42
por mil instrucciones). Casi cada línea de código que se ejecuta falla en la L1: importa
cuánto código hay, no dónde está. Por eso desde la 0.2.13 esas funciones se compilan con
`-Os`; `CALIENTES_OPT= bash scripts/construir.sh` vuelve a las opciones de antes.

**Resultado de `-Os` (sesión de 0.2.13):** con 600-700 dibujos, 34,2 ms por paso contra 33,3
de la 0.2.11: nada que se note. Los fallos de L1 bajaron de 42 a 40 por mil, pero `-Os` dejó
fuera de línea las guardas de registros (`PpcNonvolatileFprGuard`), que pasaron del 0,33 al
1,4 % del hilo. La 0.2.14 mantiene `-Os` con `-inline-threshold=225`, el de `-O2`, para que
vuelvan a ir integradas.

## Decimales compactos en esas funciones (0.2.23)

Para dar el mismo resultado que la Wii, WiiCompiled mete dentro de cada operación decimal lo que
hace falta en casos que casi nunca se dan. `biznaga/include/biznaga_decimales.h`
(`BIZNAGA_DECIMALES`) lo cambia solo en las funciones más usadas:

- Multiplicadores de más de 24 bits, empates de redondeo y NaN: se detectan y se llama a la
  función de siempre, que ahora va aparte. Un `fmadds` ocupaba 260 bytes y ahora unos 50.
- Subnormales: la comprobación sobra en ARM64, que con `FPCR.FZ` los descarta antes de
  redondear, igual que la Wii. El runtime ya pone y quita ese modo cuando el juego lo pide.
- Guardar media pareja o una pareja sin conversión: se guarda directamente.

Los resultados son los mismos bit a bit. `scripts/probar_decimales.sh` compara cada operación con
la original en ARM64 emulado: 164 millones de comparaciones iguales. Única salvedad: con dos
operandos NaN a la vez, qué NaN sale depende del compilador, también en WiiCompiled.

**Resultado en la consola:** seis partidas automáticas (A, B, B, A, A, B) en el mismo sitio, con
unos 980 dibujos por imagen:

| | 0.2.22 | 0.2.23 |
|---|---|---|
| Pasos por segundo | 17,3 | 19,6 |
| Imágenes por segundo | 8,6 | 9,8 |
| p95 entre pasos | 80 ms | 72 ms |
| Funciones más usadas | 4664 KiB | 3577 KiB |

Los tres pares dieron +13,9, +11,1 y +14,6 %; la 0.2.22 contra sí misma varía hasta un 2,3 %. Los
seis registros, sin errores. Jugado después: imagen y controles, bien.

El hilo del juego sigue al 95 %. De su tiempo, un 31 % espera código y un 23 % espera datos.

`construir.sh` lo pone donde pone las páginas de 4 KiB. `DECIMALES=0` lo quita.

## Páginas de 4 KiB fijas en esas funciones (0.2.22)

En ARM64, WiiCompiled mira en cada acceso a la memoria del juego si las páginas del sistema
pasan de 4 KiB, y lleva pegado a cada acceso el camino lento por si acaso. En la consola miden
4 KiB siempre. `BIZNAGA_PAGINA4K` compila las funciones más usadas con
`MKW_GUEST_FLAT_FIXED_PAGE_SIZE=1`, que quita esa pregunta y ese código. El ejecutable lo
comprueba al arrancar y no sigue si las páginas miden otra cosa. Las escrituras a la GPU
siguen por su camino de siempre.

**Resultado en la consola:** seis partidas automáticas (A, B, B, A, A, B) con Link quieto en el
mismo sitio y unos 980 dibujos por imagen:

| | Antes | 0.2.22 |
|---|---|---|
| Pasos por segundo | 13,3 | 17,3 |
| Imágenes por segundo | 6,7 | 8,7 |
| Funciones más usadas | 8082 KiB | 4664 KiB |
| Fallos de L1 de código por mil instrucciones | unos 40 | unos 28 |

Los tres pares dieron +31,4, +29,6 y +29,5 %; lo de antes contra sí mismo varía hasta un 1,5 %.
Luego, 14 minutos de juego normal: 20 pasos por segundo de mediana, sin errores en el registro.

`construir.sh` lo pone solo donde hay lista de funciones (SOUE01). `PAGINA4K=0` lo quita.
`scripts/probar_pagina4k.sh` lo prueba en la PC sin el juego.

Desde esta versión `construir.sh` monta copias nuevas de lo que cambia y comprueba dentro del
contenedor que llegan enteras: Docker Desktop llegó a leer cortado un archivo que había crecido.

## Llamadas por puntero con guardas (0.2.14)

La memoria de destinos solo guardaba los que no hay que envolver. Los que conservan
registros buscaban en el registro cada vez, y `llamarLento` seguía en un 1,2 % del hilo.
Ahora tienen su propia tabla, y la principal pasa de 512 a 1024 entradas. Misma traza que
el runtime en 800 000 llamadas al azar, con destinos nativos y con guardas incluidos.

## El sonido, a la mitad de ritmo (0.2.13)

El sonido del juego (`nw4r/snd`, AX y el eco) ocupa un 16 % del hilo del juego. Una parte,
`VoiceManager::UpdateAllVoices`, entrega 333 veces por segundo el volumen, el eco y la
posición de cada voz, y es cerca del 6 %. Ahora lo hace una vez de cada dos, cada 6 ms. Las notas,
las envolventes, el tempo y la mezcla siguen igual. `BIZNAGA_VOCES=1` lo deja como en el
original; admite hasta 8. En la consola, las funciones de esa parte bajaron a la mitad (la
mayor, del 1,86 al 0,90 %).

## Medir bien (0.2.11)

- **Tiempo de GX.** Un tramo de lectura puede cerrar un cuadro a la mitad; antes todo el
  tramo se apuntaba al cuadro siguiente. Ahora se corta justo antes de entregarlo. El
  registro separa lo que hace el hilo de GX, lo que hace el del juego, lo que el juego
  espera y lo que cuesta un cuadro que no se enseña. `prueba_hilo` lo comprueba con un
  reloj que avanza un paso por dibujo.
- **Reloj de la GPU.** Cada medida cuenta una sola vez, con su cuadro y su modo, y se tiran
  las que el controlador marca como malas (`GL_GPU_DISJOINT_EXT`).
- **Sonda.** Las dos variantes que comparan geometría recortan a 1x1, y la escala no cambia
  mientras compara.
- **Memoria en uso.** Si la GPU no suelta los datos de un cuadro en medio segundo, o la
  espera falla, se pide memoria nueva en vez de escribir encima. Sale en el registro como
  `esperas fallidas`.
- **p95 entre pasos**, para ver tirones y no solo la media.
