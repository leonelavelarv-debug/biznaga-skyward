# Controles de la RG35XX H

Un solo esquema: el de **Skyward Sword HD en modo botones**, con la cámara libre en L1. Sale
siempre, con lanzador o sin él, y no hay nada que configurar. Lo de los perfiles anteriores
(`BIZNAGA_CONTROLES`, `TUNA_SS_ESPADA`, `TUNA_PAD_LAYOUT`, `TUNA_PAD_SWAP_AB`, `TUNA_SS_CORTE`,
`layout.txt`) se ignora; tus archivos no se tocan. `launcher.log` lo dice una vez:
`[ss-pad] controles=switch`.

A está a la derecha, B abajo, X arriba e Y a la izquierda.

| Entrada | A pie |
|---|---|
| Stick izquierdo | Caminar. |
| Stick derecho | Despacio, coloca la espada. De golpe, corta en ocho direcciones. |
| ← → ← o → ← → rápido | Giro horizontal. |
| ↑ ↓ ↑ rápido | Giro vertical. Con L2 y el enemigo en el suelo, remate. |
| Derecho arriba, sostenido | Alza la espada para el rayo. Al brillar, cualquier corte lo dispara. |
| L1 + stick derecho | Cámara libre, quieto o caminando. |
| L2 | Centrar la cámara o fijar un objetivo. |
| A | Hablar, abrir, recoger, confirmar. Con L2 y una dirección, salto o esquiva. |
| B | En marcha, correr. Quieto, cancelar o guardar la espada. |
| X | Lira. |
| Y | Centrar, solo en menús y miras. |
| L3 | Escudo; corriendo, voltereta. |
| R3 | Estocada. |
| R1 sostenido | Alforja: elige con el derecho y suelta. |
| R2 | Herramienta: un toque la saca, sostenido abre la rueda. |
| Cruceta ↑ / ↓ / → | Primera persona y rastreo / Fay / ayuda del juego. |
| Start / Select | Inventario / mapa. Se abren al soltar, o a los 0,6 s si lo mantienes. |
| Start + Select, 1,5 s | Salir a KNULLI. Pulsados con menos de 0,6 s entre uno y otro, no abren nada. |

| En | Se maneja así |
|---|---|
| Pelícaro | Izquierdo dirige, A aletea, B frena, X ataca o acelera, L2 mira abajo, R2 se baja. |
| Caída | Izquierdo dirige, R2 abre la paravela, ↓ llama al pelícaro. |
| Agua | Izquierdo dirige, A bucea y nada, L3 impulso. Bucear pide la Escama del Dragón del Agua. |
| Miras (arco, tirachinas, muros) | Derecho apunta, R2 o A carga y suelta, Y centra, B guarda. |
| Bombas | Derecho arriba y R2 lanza; abajo y R2 la hace rodar. A la deja. |
| Escarabajo | Izquierdo dirige, R2 agarra o suelta, B vuelve. |
| Barca | Izquierdo dirige, R2 saca el cañón; con él fuera, derecho apunta y R2 dispara. B lo guarda. |
| Vagoneta | Izquierdo inclina, R2 salta. |
| Cuerda colgante | Derecho arriba y abajo (o R2 varias veces) balancea. Izquierdo sube y baja, B para, A se suelta. |
| Enredadera | Izquierdo trepa. Derecho salta hacia ese lado; R2, hacia donde apunte el izquierdo, o arriba. |
| Cuerda floja | Izquierdo camina. Derecho a los lados ladea el mando: llévalo al contrario de donde se cae Link. Derecho arriba o abajo, o R2, zarandea la cuerda. Si va al revés, `BIZNAGA_EQUILIBRIO=inverso` en `env.txt`. |
| Lira | Derecho de lado a lado. X o B la guarda. |
| Cerraduras | Derecho gira en dos ejes, izquierdo en el tercero, Y vuelve al principio, A o R2 encaja. |
| Menús y teclado de nombre | Derecho mueve el puntero, R1 afina, Y centra, A confirma, B vuelve. Cruceta, como en Wii. |

- **Una pulsación, una cosa.** Qué hace una tecla se decide al apretarla y dura hasta soltarla,
  aunque cambie la pantalla. Un botón que ya venía apretado no confirma ni dispara nada.
- **B y A no se pisan.** B no corre si el juego dice que A haría otra cosa (hablar, abrir). Y si
  A solo serviría para correr, A no hace nada. Si el juego no anuncia nada para A, sale como un
  toque aunque la mantengas: en Wii, A sostenida es correr.
- **Las ruedas y el rastreo duran lo que su tecla.** El juego deja encendido el bit del rastreo al
  soltar ↑; desde entonces manda el control a pie, con el derecho despacio para buscar. ↑ otra vez
  se lo pide de nuevo al juego y A guarda la espada.
- **En la rueda del rastreo la mano va despacio** (unos 0,2 s de punta a punta). De golpe, el juego
  lo toma por un espadazo y la cierra con ↑ puesta. Mantén ↑, lleva el derecho al objetivo, suelta ↑
  y después el stick: al soltar ↑ el objetivo ya no cambia.
- **En diálogos y escenas A pasa el texto y B cancela**, aunque el rótulo de A siga diciendo
  «correr». Con la ventana puesta el derecho señala la respuesta y no saca la espada.
- **Si una escena se queda parada**: si es alguien que no acaba de girarse o de hablar, sigue sola a
  los 4 o 10 s (`BIZNAGA_ESCENA_AUTO=0` lo apaga). En otro caso, mantén → 2 segundos. Solo responde tras 10 s sin que nadie
  avance ni haya texto, y da por acabada la acción que falta. No sustituye al arreglo: manda
  `launcher.log`, que dice con `[escena]` quién se quedó esperando.
- **El derecho espera al centro** después de una rueda, un menú, una mira o la cámara.
- **Ya no hay atajos.** L3, R3 y → con otra tecla no cambian el salto de dibujo, la resolución
  ni guardan capturas, tampoco con `TUNA_DEBUG=1`. Esas acciones siguen en el código, sin botón
  (`biznaga/src/acciones.h` y `saltoCambiar()`), para el menú de ajustes. `BIZNAGA_SALTO`,
  `BIZNAGA_ESCALA`, `BIZNAGA_GLITCH` y `BIZNAGA_FOTOS` funcionan igual en `env.txt`.

El teclado de la PC pasa por lo mismo: X, Z, C, S son A, B, X, Y; W y E, los clics; A y D, L1 y
R1; V y F, L2 y R2; IJKL, la cruceta; flechas y teclado numérico, los sticks.

## Cámara libre

Con L1 sostenido, el derecho gira alrededor de Link sin tope y sube o baja entre −24 y 69
grados. No se atraviesan paredes: la cámara se acerca y, al despejarse, se aparta poco a poco.
Al soltar L1 se queda donde está y el juego sigue desde ahí. L2 siempre manda.

Solo actúa cuando el juego usa su cámara de seguimiento normal. En escenas, conversaciones,
menús, vuelo, agua, miras, rastreo y en las salas con cámara propia, manda la del juego. Si L1 no
hace nada en un sitio donde esperabas que girara, `launcher.log` lo dice (`[camara] L1 sin
efecto`, con el número de tendencia): con eso se puede ampliar.

## De dónde sale el contexto

El juego guarda qué hace cada botón, pero su marcador borra esa tabla al dibujar, antes de que el
mando la lea en el paso siguiente. `biznaga/src/marcador.h` la copia al entrar en
`dLytControlGame_c::execute()`, junto con la pantalla abierta (jugando, inventario o mapa). Hasta el
31 de diciembre el mando leía la tabla ya borrada: por eso A hacía correr a Link y no buceaba.

| En `env.txt` | |
|---|---|
| `BIZNAGA_CAMARA_VEL=100` | Velocidad en %, de 40 a 250. |
| `BIZNAGA_CAMARA_INVERTIR_X=1`, `…_Y=1` | Ejes al revés. |
| `BIZNAGA_CAMARA=0` | Deja solo la del juego. |

**Dónde se integra.** `--wrap` sobre `dCameraGame_c::execute()` (`puente_ss.cpp`, `camara.h`,
`orbita.h`): después de que el juego elija a quién mira y antes de que saque de esa vista el
ángulo con el que anda Link, lo visible, el sonido y las matrices. Las paredes son las
consultas de cámara del propio juego y la vuelta se hace con su `setView()`. Cinco direcciones,
que salen del `symbols.txt` de cada disco; con las cinco confirmadas o con ninguna:

| Símbolo | SOUE01 |
|---|---|
| `execute__13dCameraGame_cFv` | 8007EAD0 |
| `setView__13dCameraGame_cFRC7CamView` | 80082020 |
| `linCrossAttentionTarget__FRC7mVec3_cRC7mVec3_cR7mVec3_c` | 8007F6B0 |
| `fn_8007FE10__FR7mVec3_cR7mVec3_cR7mVec3_cf` | 8007FE10 |
| `camHandler01` (el manejador de seguimiento) | 805A0EC8 |

En SOUP01 se usan las de su `symbols.txt` si están confirmadas. Las copiadas de otra región
(`puerto:`) no valen: la compilación avisa `cámara libre pendiente en este disco` y queda la del
juego.

## Cómo sabe qué estás haciendo

Lee al actor de Link (monturas, ruedas, acción en curso) y los **rótulos que el juego pone junto
a cada botón** (`LytDoButtonRelated`): «lanzar», «rasguear», «mirar abajo», «saltar», «paravela»…
Es la idea que tiene el propio juego de qué hace cada tecla, así que R2 en el pelícaro pulsa el
botón que diga «saltar», sea cual sea. Los modos a mano (→ + botón) ya no hacen falta. La
dirección también sale de cada disco; si falta, se usan las teclas de Wii de siempre.

Si una situación no se reconoce, `launcher.log` trae lo necesario: `[ss-pad] modo=…`, y la
primera vez que sale cada rótulo en cada modo, `[ss-pad] rótulo: modo=… boton=… accion=…`. Las
opciones `TUNA_SS_ACCION_BOMBA`, `…_GLIFO`, `…_LIRA`, `…_MIRA` y `…_GESTO` siguen valiendo para
asociar a mano un número de acción visto en el registro.

Sin confirmar en la consola, con lo que haría falta para cerrarlo:

| Caso | De dónde sale hoy | Qué mirar en `launcher.log` |
|---|---|---|
| Bajarse del pelícaro, paravela, mirar abajo | rótulo; si no hay, ↓, B y Z de Wii | `rótulo: modo=5` y `modo=6` |
| Lanzar y rodar bombas | rótulo 6 u 8 en A o en el mando | `modo=bomba` al sacar una |
| Cerraduras de jefe | rótulos 129 y 130 | `modo=cerradura` al encajar la llave |
| Dibujar en un muro | rótulo 18 en A | `modo=apuntar` delante del muro |
| Lira | rótulo 69; si no, la tecla X | `modo=arpa` |
| Remate | rótulo 67 con L2 | `[ss-pad] remate` y `el juego: golpe remate` |

## Espada

Los golpes se reconocen con cada evento del stick, no con cada lectura del juego, así que un ida
y vuelta rápido no se pierde aunque la imagen vaya a tirones. Es corte lo que va del centro al
borde en menos de 130 ms, o de un borde al contrario en lo mismo; más lento, la espada solo
acompaña. Para repetir, el stick vuelve al 30 %. Un corte no espera a ver si viene un giro: los dos
primeros golpes salen como cortes y el tercero, si llega antes de 0,56 s, es el giro.

## Los cortes van hacia donde apunta el stick (0.2.16)

En los registros de seis partidas, cerca del 80 % de los cortes salía al revés: stick arriba,
corte hacia abajo. Cada gesto empezaba llevando la espada de golpe al lado contrario, y el
juego leía ese salto. En la partida de la 0.2.14 el modo de vuelo quedó puesto a mano con
Link a pie, y el stick izquierdo giraba la espada sin salto ni aceleración: 56 de 57 golpes
salieron del lado correcto. Ahora todos los cortes se hacen así.

## Sacar la espada de la piedra (0.2.10)

La acción 9b es la de Link agarrando la espada. Hasta la 0.2.9 se trataba como «a pie»:
el mando nunca apuntaba al suelo con A sostenida y a la vez daba el tirón. En el registro,
A sí agarraba la espada (`flags` pasa de 80006101 a 80006001), pero girar el mando con el
modo cerradura no la sacaba: faltaba la aceleración. En la consola salió
con empujar y sacar (paso 122 de la 0.2.11), así que desde la 0.2.13 va primero, y los
otros tirones quedan detrás. En la 0.2.13 salió otra vez con ese tirón, pero en su segunda
vuelta (paso 125), no en la primera (paso 34). El bit 100 de `flags` se apaga al agarrarla y vuelve al salir:
en ese momento el gesto la alza sin esperar más.

Cuando el juego pide alzarla al cielo, la acción sigue siendo 9b. En la 0.2.11 el gesto la
subía 2 s y la volvía a bajar justo cuando empezaba a brillar (medido en un video de la
consola). Desde la 0.2.12 se queda arriba mientras se sostenga el stick, y si la escena
cambia de acción con ella en alto, no se cae.

Ahora el gesto lo hace el derecho hacia arriba, o R2. En alto y con el stick suelto, abajo o R3 da
el tajo. B cancela y vuelve a empezar por el tirón.

## Elegir partida y escribir el nombre

El puntero es relativo, como en Tuna Galaxy 2: se mueve con el derecho y se queda donde lo sueltas.
Cada eje filtra el ruido por su cuenta, y va por reloj, así que dos lecturas de la misma muestra no
avanzan el doble. Si confirmas con el stick inclinado, suéltalo antes de moverlo otra vez. En
`env.txt`: `TUNA_SS_MENU_VEL=70` (30 a 150) y `TUNA_ZONA_DER=26` (0 a 40).

## Ayuda de MotionPlus

La opción de video de la pantalla de partida solicita otro programa de Wii. En KNULLI se abre una guía local del perfil natural. Avanza con A o derecha y retrocede con izquierda. B o el final de la guía reinician el port en el título. Select + Start durante la guía vuelve a KNULLI. En la PC, scripts/arrancar.sh vuelve al título una vez. El reproductor original de Wii no se ejecuta.

El registro de arranque automático de MotionPlus no debe abrir la guía. En ejecutables nuevos solo la petición manual devuelve el código 86. El visor de compatibilidad también reconoce el aviso manual completo de versiones anteriores. El port procesa SIGTERM como un cierre normal. No se crea un guardado al salir. Si no hay visor, el ejecutable nuevo vuelve al título mediante el lanzador.

## Cómo se prueba

- `bash scripts/probar_mando.sh` ejecuta el código real (captura de SDL, cola y KPAD virtual) con
  un reloj y un Link simulados: botones, 80 cortes, giros, cambios de modo, pérdida de foco, la
  misma secuencia con la imagen de 1 a 250 ms, configuraciones viejas y el lanzador.
- `bash scripts/probar_camara.sh` prueba las cuentas de la cámara, un cuarto con paredes
  simulado y el desvío de verdad enlazado con `--wrap`.
- `bash scripts/probar_glitch.sh` comprueba que L3 y R3 no cambian nada en la ventana.

Ninguna sabe si el juego acepta un gesto ni si la cámara pasa por donde debe: eso lo dice la
consola. Cómo hacerlo está en [PRUEBA_SWITCH.md](PRUEBA_SWITCH.md).

Al pulsar Select + Start, `launcher.log` recibe la «caja negra»: los últimos 400 cambios de
botones, modo, rótulos de A y B y estado de Link (renglones `[caja]`). Si Link no camina, el mando
creía abierto un panel: sostén el izquierdo un segundo y vuelve solo.
