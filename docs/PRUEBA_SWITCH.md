# Probar la rama de controles de Switch y cámara libre

Rama `experimental/switch-controls-camera`, sobre la 0.2.23 (`88ad8cd`). Tres commits que se
pueden revertir por separado: controles, cámara, y pruebas con documentación. Se instala aparte, en
`ports/biznagaskyward-switch`, con una copia de tu partida.

## Compilar (WSL)

```bash
cd /mnt/c/biznaga-skyward-switch
bash scripts/construir_switch.sh SOUE01
```

Usa un volumen de Docker propio, clonado del estable. Al final debe decir `cámara libre: integrada`.

## Copiar a la consola (PowerShell)

```powershell
cd C:\biznaga-skyward-switch
powershell -ExecutionPolicy Bypass -File scripts\desplegar_switch.ps1
```

La versión A de la comparación es la 0.2.23 que ya compilaste para la prueba de velocidad
(`C:\biznaga-skyward-h700-pgo\salida-exp\A`). Sin ella puedes jugar igual.

## 1. Jugar: «Biznaga Switch»

Lo que guardes aquí se queda aquí. Lista corta, en este orden:

1. Los ocho cortes; ← → ←; ↑ ↓ ↑; R3; L3 quieto y corriendo. Ninguno debe salir doble.
2. L1 + derecho: vuelta entera quieto, vuelta entera caminando, contra una pared, en un pasillo, al
   cruzar una puerta. Suelta L1 con el stick inclinado: Link no debe dar un tajo.
3. L1 y luego L2 frente a un enemigo.
4. Hablar con alguien y abrir una puerta mientras corres con B.
5. Start y Select, un toque cada uno; los dos juntos para salir. `launcher.log` dice `Start -> 1` o
   `Select -> +` al mandarlo y, si el juego no hizo caso, `el juego no abrió…`.
6. Pelícaro y caída: A, B, X, L2 y R2. Agua: A y L3. Sin la Escama del Dragón del Agua, Link solo nada
   por arriba, también en Wii.
7. Una bomba lanzada y otra rodada, y el arma de mira que tengas.

## 2. Velocidad: la prueba automática

```powershell
powershell -ExecutionPolicy Bypass -File scripts\probar_switch.ps1
```

Juega sola A, B, B, A, A, B con la misma partida, encuadre y ajustes, y una séptima en la que
gira la cámara 20 s de cada 24. Usa la entrada que grabaste para la prueba de velocidad; si no la
tienes, abre una vez «Biznaga Switch 1 grabar entrada». Deja `C:\registros\biznaga-switch-resultados.zip`.

`veredicto.txt` compara B con A: no pasa si baja más del 3 % en pasos o imágenes por segundo o sube
más del 5 % el p95 en alguna escena, ni si B se cierra mal o da errores que A no da. `giro.txt` es la
ruta de giro: va aparte porque otra vista es otra carga de dibujo y A no puede girar.

Qué prueba y qué no:

- La entrada repetida son muestras ya traducidas: sirve para comparar la velocidad, no los botones.
- El giro entra por el mando, así que sí pasa por el código nuevo. En su registro tiene que salir
  `[camara] primera vez: L1 y el derecho giran la cámara`. Es la prueba de que el desvío funciona en
  el juego de verdad.
- Al soltar L1, `al soltarla el juego estaba a N grados` dice si el juego aceptó la vista. Cerca de
  0, sí. Si es grande, la vuelta la está haciendo el reparto de 0,35 s, y hay que revisarlo.

## Estado

| | Comprobado en PC, simulado | Comprobado en la consola |
|---|---|---|
| Teclas, cortes, giros, remate, espada lenta | Sí | No |
| Contexto por los rótulos del juego | Sí, con un marcador que los borra como el de verdad | Los rótulos llegan (registro del 31 dic, 14:56) |
| Start y Select | Sí | Abren y cierran inventario y mapa (mismo registro). En una escena el juego no los deja |
| Diálogos con A | Sí | Pedían Start antes de A (31 dic); corregido, sin confirmar |
| Balancearse y saltar en enredaderas | Sí | Sí, responden bien (1 ene) |
| Equilibrio en la cuerda floja | Sí | Sí, responde bien y al lado correcto (1 ene) |
| Zarandear la cuerda floja | Sí, la sacudida sale | Se usó; falta confirmar que tira lo que hay en la cuerda |
| Escena con Fay parada en el Bosque de Farone (1 ene, 0:27) | No se reproduce aquí; causa sin conocer. Registro y salida con → probados con una escena de mentira | No |
| Rastreo (↑) | Sí | Dejaba a Link sin andar, y al mover el stick se cerraba la rueda (video del 31 dic); corregido, sin confirmar |
| Cámara: cuentas, paredes, transiciones | Sí | No |
| Cámara: el desvío enlaza y no altera registros ni pila | Sí, con el código real del puente | Sí: gira y vuelve, 14 veces. En 3 de 11 el juego quedó a 25-29 grados al soltarla |
| Cámara: el juego pasa por el desvío | `execute()`, la de seguimiento y las dos de paredes salen en los perfiles de tus pruebas de velocidad; `setView()` no, porque el juego solo la usa en escenas | No |
| Velocidad frente a la 0.2.23 | No se puede medir en PC | No |
| SOUP01 | Compila y decide por sus símbolos | No |

## Volver atrás

```powershell
powershell -ExecutionPolicy Bypass -File scripts\desplegar_switch.ps1 -Quitar
```

Y en WSL, `bash scripts/construir_switch.sh SOUE01 borrar`. La instalación normal, su partida, `main`
y `experimental/h700-pgo` no cambian en ningún momento. Para quitar solo la cámara, `git revert` de su
commit, o `BIZNAGA_CAMARA=0` en `env.txt` sin recompilar.
