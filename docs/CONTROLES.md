# Mando contextual de la RG35XX H

El lanzador de PortMaster activa el perfil **natural**. Si conservas un env.txt con otra opción, edita la línea existente y reinicia el port.

```ini
TUNA_SS_ESPADA=natural
TUNA_DEBUG=0
TUNA_SS_TRAZA=1
```

Para jugar sin registros adicionales quita la línea de traza. Para volver al comportamiento anterior usa `TUNA_SS_ESPADA=stick` o `botones`. En PC sigue activo `stick` por omisión. Los clics L3 y R3 del mando quedan reservados al depurador cuando está activo.

## Botones Nintendo y Xbox

En `biznagaskyward/env.txt` usa una sola línea, `TUNA_PAD_LAYOUT=nintendo` o `TUNA_PAD_LAYOUT=xbox`, y vuelve a abrir el port. También puedes copiar el archivo `layout.txt` de una carpeta de `biznagaskyward/perfiles` directamente a `biznagaskyward/`. La opción de env.txt tiene prioridad. Sin selección explícita se mantiene la combinación anterior de perfil y TUNA_PAD_SWAP_AB. Con el perfil natural y sin inversión se usa Nintendo.

| Acción en el perfil natural | Nintendo | Xbox |
|---|---|---|
| A para confirmar o correr | Derecha | Abajo |
| B para cancelar | Abajo | Derecha |
| X para rastrear | Arriba | Izquierda |
| Y para el giro horizontal | Izquierda | Arriba |

Usa la distribución física de tu mando. El ajuste se aplica al puerto 1, mantiene los sticks y gatillos y presupone que SDL2 identifica los botones por posición. El nombre del fabricante no determina el perfil. La guía de MotionPlus usa las mismas letras. El teclado de PC conserva sus teclas.

## Ayuda de MotionPlus

La opción de video de la pantalla de partida solicita otro programa de Wii. En KNULLI se abre una guía local del perfil natural. Avanza con A o derecha y retrocede con izquierda. B o el final de la guía reinician el port en el título. Select + Start durante la guía vuelve a KNULLI. En la PC, scripts/arrancar.sh vuelve al título una vez. El reproductor original de Wii no se ejecuta.

El registro de arranque automático de MotionPlus no debe abrir la guía. En ejecutables nuevos solo la petición manual devuelve el código 86. El visor de compatibilidad también reconoce el aviso manual completo de versiones anteriores. El port procesa SIGTERM como un cierre normal. No se crea un guardado al salir. Si no hay visor, el ejecutable nuevo vuelve al título mediante el lanzador.

## Seleccionar partida y escribir el nombre

El selector de partida y el teclado usan el puntero relativo de Tuna Galaxy 2. Funciona con los perfiles `natural`, `stick` y `botones`, tanto en layout Nintendo como Xbox. Al salir se conserva tu perfil de partida. El perfil natural usa también este control en las demás pantallas que reconoce como menú.

- Mueve el **stick derecho** y suéltalo sobre la opción o la letra. El puntero se detiene ahí. Cada eje filtra el ruido por separado para que puedas recorrer una fila sin desviarte.
- Mantén **R1** para afinar. Para centrar, suelta el stick y pulsa **R3** con la depuración desactivada.
- Confirma con **A o R2**. Si confirmas con el stick inclinado, suéltalo antes de moverlo otra vez.
- El stick izquierdo queda neutro en estos menús. La cruceta conserva la navegación de Wii.

En `ports/biznagaskyward/launcher.log`, busca `menu relativo Galaxy 2 selector=1` al cargar el selector y `selector=0` al descargarlo. El port obtiene el ID de `d_lyt_file_select` de tu disco. Mientras ese módulo está activo, el jugador del fondo no activa el control de la espada. El perfil natural también dispone del atajo → + R3 en otros menús. Para volver al modo automático, pulsa → + A.

El puntero suma hasta 0,035 por eje por actualización al 100 % y usa el reloj de SDL para evitar pasos duplicados. Envía la misma posición a KPAD y a la [proyección MotionPlus](https://github.com/zeldaret/ss/blob/e272dd717cbdc1b43b2a2302bad57a6dda8e05d9/src/d/d_pad.cpp). Falta validar la calibración de SOUP01 en la consola.

En `env.txt`, usa `TUNA_SS_MENU_VEL=70` para ir un 30 % más despacio. Se admiten valores de 30 a 150. Si falta, se usa `TUNA_PUNTERO_VEL` en el mismo intervalo o 100. La zona muerta por eje es del 26 %. Puedes ajustarla con `TUNA_ZONA_DER` entre 0 y 40. Reinicia el port para aplicar estos ajustes. Solo afectan al puntero de menú.

## Durante la partida

| Situación | Control físico | Respuesta virtual |
|---|---|---|
| Pantalla inicial, menús y objetos con mira | Derecho, R3, A o R2 | Desplazar puntero, centrar, confirmar. Al soltar el stick, el puntero permanece quieto. |
| A pie | Izquierdo, A, B | Caminar, acción o carrera, cancelar u objeto B. |
| Cámara y defensa | L1, R1 | Z para centrar o fijar. Un impulso de Nunchuk por pulsación de R1. |
| Combate | Derecho desde el centro, R3 | Un gesto al llegar al 78 % en una de ocho direcciones. Regresa al 25 % para repetir. R3 da una estocada. |
| Postura | R2 + derecho | Movimiento continuo para círculos o carga. La postura elevada persiste al soltar si el juego ha indicado carga. |
| Giros | Y a la izquierda, L3, L1 + L3 | Giro horizontal, vertical, gesto conjunto para el remate. |
| Objetos y alforja | L2 o Select sostenido + derecho | B o −. Al abrirse la rueda, el stick señala el sector. Suelta el botón para confirmar. |
| Rastreo | X arriba + izquierdo | C y sector de búsqueda. En la vista de rastreo usa el derecho. |
| Mapa, equipo, ayuda | Start, ←, toque de → | +, 1 y 2. Vuelve con el mismo atajo o B. La navegación en menús conserva las direcciones. |
| Lira | ↑, luego R2 + derecho | Sacar la lira, mantener A y barrer de lado a lado. B o ↑ cancela el modo local. |
| Pelícaro | Izquierdo, A, B, R2 | Dirigir, aletear, frenar, enviar A de Wii. Desde la 0.2.9 izquierda y derecha van al revés que antes; `TUNA_SS_PELICARO=normal` en env.txt lo deshace. |
| Caída y escarabajo | Izquierdo, B | Inclinación, paracaídas o regreso según la actividad. ↓ conserva su función de Wii. |
| Agua | Izquierdo, A, R1 | Mover e inclinar, acción de buceo, impulso del Nunchuk. |
| Cuerda floja | Izquierdo y derecho | Desplazarse y mantener el equilibrio. |
| Cuerda colgante, enredaderas | Izquierdo, R2, A | Orientar, enviar impulso, soltar. |
| Vagón | Izquierdo, B, R2 | Inclinación, freno, salto. |
| Barca | Izquierdo, A, B, derecho, R2 | Dirigir, acelerar, cambiar a la mira del cañón, apuntar y confirmar. |
| Pedestal | R2 + derecho | Mantener A y mover verticalmente. |
| Sacar la espada de la piedra | Derecho hacia arriba, o R2 | Un toque basta: el mando apunta al suelo, mantiene A, empuja y saca, y la alza en cuanto sale. Sostenido, se queda con la espada en alto; con un toque, unos 8 s. Después, otro toque la alza directo. En alto y con el stick suelto, abajo o Y da el tajo. B cancela y vuelve a empezar por el tirón. A sola solo agarra la espada. |
| Salida | Select + Start durante 1,5 s | Regresar a KNULLI. |

## Cuando la detección falle

Mantén **→** y pulsa una segunda tecla. Suelta las dos. El cambio es local y no modifica el inventario. Selecciona **→ + A** para volver a automático. El cambio de actor también restablece el modo automático. La rueda del juego conserva prioridad.

| Atajo | Modo |
|---|---|
| → + L1 | A pie, incluso si el registro muestra actor cero. |
| → + R1 | Mira. También sirve para dibujar en un muro con R2. |
| → + B | Bomba ya equipada. Arriba o abajo prepara la postura. R2 emite el gesto. |
| → + Y | Cerradura. Derecho para dos ejes, L1/R1 para girar en el tercero, X para restablecer, Y para Z y A para colocar. |
| → + X | Vuelo. |
| → + L2 o R2 | Lira o agua, respectivamente. |
| → + L3 o R3 | Gesto de herramienta o puntero de menú, respectivamente. |

## Si Link no responde (0.2.5)

Los cambios del mando de la 0.2.4 no llegaban al ejecutable: `construir.sh` no los
copiaba al runtime. Ahora lo hace `plataforma/runtime/mando.py`, y la compilación se
detiene si el ejecutable no lleva el mando de su versión. `launcher.log` debe decir
`mando` seguido de la versión instalada.

Al pulsar Select + Start, `launcher.log` recibe la «caja negra»: los últimos 400
cambios de botones, modo del mando y estado de Link (renglones `[caja]`). Desde la
0.2.6 sale también si el juego se congela.

- **La imagen no se mueve en absoluto.** No es el mando: el juego está parado. Espera 15 segundos, sal con Select + Start y manda `launcher.log` (renglones `[atasco]`, explicados en BIZNAGA.md).

- **No camina ni ataca.** El mando creía abierto el mapa, el equipo o la ayuda (Start, ← o →). Sostén el stick izquierdo un segundo: si Link se mueve, el mando vuelve solo al modo a pie. B hace lo mismo.
- **Camina pero no ataca.** ↑ activó el modo de la lira. Un golpe del stick derecho sin R2 lo quita; el siguiente ya es un espadazo.
- `launcher.log` anota sin pedir nada cada cambio de modo y, tras cada gesto, `el juego: golpe …` con lo que Link hizo de verdad. Con `BIZNAGA_FOTOS=1`, al salir se guarda la última imagen.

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

## Comprobación en SOUP01

1. Abre una partida. En `ports/biznagaskyward/launcher.log` busca `natural v2` y las líneas `[ss-pad]`. El título debería mostrar `modo=menu`. Al poder caminar, busca `modo=pie` y un `actor` distinto de cero. Si sigue en cero, prueba → + L1.
2. Prueba las dos diagonales y mantén la palanca en el borde. Cuenta un solo gesto. Selecciona un objeto y suelta L2 antes de centrar el derecho. Comprueba que no aparece otro gesto ni se mueve la mira al cerrar la rueda.
3. Comprueba un vuelo y una caída por separado. En el registro deberían distinguirse `modo=vuelo` y `modo=caida`. Verifica que A solo produce un aleteo por pulsación.
4. Para asociar una acción que hayas observado con certeza, copia el valor hexadecimal de `accion` en una de las opciones `TUNA_SS_ACCION_BOMBA`, `TUNA_SS_ACCION_GLIFO`, `TUNA_SS_ACCION_LIRA`, `TUNA_SS_ACCION_MIRA` o `TUNA_SS_ACCION_GESTO` de env.txt. Reinicia el port. Evita IDs que también aparezcan al caminar. Borra la línea para desactivar la asociación.

## Alcance

La detección lee memoria del invitado en el hilo de KPAD. Busca un puntero válido desde r13 en una ventana de 64 KiB, conserva su ubicación y vuelve a validar el actor al leerlo. Si falta o hay varios candidatos, usa el puntero de menú y reintenta cada 30 lecturas. Las ruedas, monturas y actividades usan campos de [d_player_act.h](https://github.com/zeldaret/ss/blob/e272dd717cbdc1b43b2a2302bad57a6dda8e05d9/include/d/d_player_act.h). Algunas señales de cámara se basan en [observaciones comunitarias](https://github.com/lepelog/skywardsword-tools/wiki/Player-Actor) y son tentativas.

Mapa, equipo, ayuda, lira y cañón se deducen de pulsaciones. Pueden quedar desincronizados si el juego ignora una orden; desde la 0.2.5 se corrigen al caminar o golpear. Las bombas y los glifos requieren atajo o ID confirmado. Se conserva la cámara de Wii. Las pruebas de PC usan memoria y eventos simulados. Queda pendiente comprobar los estados y ajustar sensibilidad y duración en el dispositivo real.
