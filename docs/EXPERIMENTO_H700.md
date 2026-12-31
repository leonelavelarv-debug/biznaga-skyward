# Experimento de velocidad en la RG35XX H

Rama `experimental/h700-pgo`, desde `14373fb` (0.2.20) y puesta al día con la 0.2.23.

| Ronda | Cambio | Estado |
|---|---|---|
| 1 | Páginas de 4 KiB fijas | **PASA** en la consola: 13,3 → 17,4 pasos/s. Es lo normal desde la 0.2.22 |
| 2 | Decimales compactos (`DECIMALES=1`) | **PASA** en la consola: 17,3 → 19,6 pasos/s. Es lo normal desde la 0.2.23 |
| 3 | Direcciones compartidas (`DIRECCIONES=1`) | En el banco, bien. **Sin medir en la consola**: apagado en el ejecutable normal |

Cada dato lleva su origen: **[consola]** sale de un registro real, **[banco]** de código ARM64
ejecutado en un emulador en la PC, **[estimación]** de un modelo. Solo la consola decide.

## Línea base [consola]

Sesión de la 0.2.14, SOUE01, 622 tramos de 10 s (`launcher.log` del 29 de diciembre). Es la
última con `[cpu]`; la 0.2.15 a la 0.2.20 no cambian la ruta de rendimiento. Escala automática,
salto de dibujo encendido, CPU a 1512 MHz, 65 °C como mucho.

| A pie, dibujos por imagen | Tramos | Pasos/s | Imágenes/s | p95 entre pasos | Hilo del juego | Espera de código |
|---|---|---|---|---|---|---|
| 300-500 | 127 | 29,4 | 14,7 | 52 ms | 96 % | 52,7 % |
| 500-700 | 295 | 25,1 | 12,5 | 58 ms | 97 % | 47,9 % |
| 700-900 | 61 | 17,5 | 8,8 | 76 ms | 97 % | 43,7 % |
| 900-1200 | 21 | 19,9 | 9,9 | 70 ms | 97 % | 43,9 % |

- **Cadencia objetivo:** 30 pasos/s; `pasos: …/s de 30` la lee del propio juego.
- **Qué limita:** el hilo del juego. El de GX va al 20 %, el de dibujo al 40-57 %, la GPU tarda
  21-26 ms por imagen con 70-110 ms disponibles, y el juego espera a GX alrededor de 1 ms.
- **De qué se compone** el tramo de 900 dibujos, dos pasos y una imagen: mover y apuntar 32,4 +
  solo mover 21,9 + escena 16,5 + HUD 5,0 + huesos 1,2 + resto 2 x 11,0 = 99 ms. Medido: 100 ms.
- **Techo sin dibujar ninguna imagen:** 34 pasos/s de mediana y 25 en el peor 10 %. El dibujo
  solo no explica lo que falta: hace falta que el código del juego corra más rápido.
- **Por instrucciones:** 0,36 por ciclo, 41 fallos de la caché de código por mil, el 44 % del
  tiempo esperando código. El 85,5 % de las muestras es código traducido, muy repartido: la
  función que más gasta es un 1,8 % y las 1000 primeras, el 92,7 %.
- **Ruido** entre tramos seguidos iguales: 0,4 % de mediana, 1,3 % en el percentil 90.

Para pasar de 20 a 30 pasos/s cada paso debe costar un 33 % menos. De 25 a 30, un 17 %.

## Lo que se encontró

En ARM64, WiiCompiled comprueba en **cada** acceso del juego a memoria si las páginas de la
consola miden más de 4 KiB (`GuestFlat::RequiresCheckedAccess()`, en
`runtime/include/guest_abi/flat_memory.h`). En x86 la comprobación se resuelve al compilar;
en ARM64 es una variable global que se vuelve a leer tras cada escritura. Detrás va, en línea,
el acceso lento con sus tablas, que nunca se usa con páginas de 4 KiB. El compilador lo deja en
medio del código caliente y hay que saltarlo cada vez.

    ldrb w8, [x14]          ; ¿páginas grandes?
    cbz  w8, seguir         ; siempre salta
    lsr / ldr / cbz / add / ldur / …  ; nunca se ejecuta, pero ocupa la caché
    seguir: ldr w8, [x13, w0, uxtw]

El núcleo 4.9 de KNULLI usa páginas de 4 KiB (ejecuta también programas ARM de 32 bits, que las
necesitan). El ejecutable lo comprueba al arrancar y no sigue si no es así.

## Tabla de decisión

Límite de una rutina que ocupa la parte `p` del hilo que manda: `1/(1-p)`.

| Candidato y ruta | Evidencia y coste actual | Ahorro plausible por paso | Riesgo, probabilidad e impacto | RAM y mantenimiento | Prueba para refutarlo | Reversión | Decisión |
|---|---|---|---|---|---|---|---|
| **Conservar la 0.2.20** | Tabla de arriba [consola] | 0 | Ninguno | 0 | — | — | Referencia A |
| **Páginas de 4 KiB fijas** en las ~1000 funciones más usadas (`MKW_GUEST_FLAT_FIXED_PAGE_SIZE`) | Una lectura y un salto por acceso más el camino lento en línea. [banco] 18 % de las instrucciones, 47 % de los fallos de L1 de código, 58 % del código | Desconocido en la consola. [estimación] 20-30 % | **Medio-bajo.** Mismo acceso que ya se ejecuta hoy; fallaría solo con páginas de más de 4 KiB, y eso se comprueba al arrancar | Menos código. Una opción de compilación | Si las funciones más usadas no ocupan bastante menos (lo dice `construir.sh`) o B no mejora un 5 % | Compilar sin la opción | **Implementar, apagado por defecto** |
| **PGO de Clang** en esas funciones | [banco] Solo: −8 % de instrucciones y −45 % de fallos. Encima de lo anterior: −3 % y −10 % | [estimación] ~6 % encima de lo anterior | **Medio.** Hay que entrenar en la consola, y un perfil viejo se ignora sin avisar porque WiiCompiled compila con `-w` | Contadores solo al entrenar. Repetir en cada versión | Repetir A/B sobre la variante ganadora | Compilar sin perfil | **Aplazado.** Hace falta entrenar sobre la variante que gane: el perfil de la actual no serviría |
| Volver a ordenar funciones, `-O2` en vez de `-Os` | Ya medido: 32,7 frente a 32,9 ms y 34,2 frente a 33,3 [consola]. `-O2` tras quitar la comprobación: mismos fallos [banco] | ~0 | Bajo | 0 | Hecha | — | Descartado |
| Adivinar el destino de las llamadas por puntero (`CALLR_IS` de MK8 Redux) | `InvokeIndirectCpu` 1,77 % + `llamarLento` 1,15 % [consola] | Máximo 3,0 % | Medio: un destino inesperado debe ir al despacho | Perfil por disco | Perfil tras aplicar lo anterior | — | Descartado por ahora: bajo el 5 % |
| Eco del sonido en otro hilo | 1,56 % [consola] | Máximo 1,6 % | Medio: orden del audio | Un hilo más | — | — | Descartado |
| Todo el sonido en otro núcleo | ~10,7 % con nombre [consola] | Máximo 12 % | **Alto.** Comparte memoria con el juego y depende de apagar interrupciones | Un hilo y sincronización | Mapa de qué memoria comparten | — | No en esta ronda |
| Huesos y matrices nativos (`CalcSkinning`, `CalcWorld`) | 1,53 % + 1,21 % [consola] | Máximo 2,8 %; realista 1-2 % | Medio: precisión de coma flotante | Dos funciones propias | Comparar bit a bit | `--wrap` | Descartado por ahora |
| Caché de geometría o de listas | GX va en su hilo, al 20 %; el juego lo espera ~1 ms de 100 [consola] | Máximo 1 % | Medio | RAM | — | — | Descartado: no limita |
| Resolución dinámica más agresiva | La GPU no limita [consola] | 0 en pasos/s | Pérdida visual | 0 | — | — | Descartado |
| Paginación propia (`pager.c`) | 731 MB libres al arrancar [consola] | 0 | **Alto** | Alto | — | — | Descartado: sobra memoria |
| Generador propio de ARM64 (`native.rs`, `tune.rs`) | — | Desconocido | **Alto**: cambio global del recompilador | Muy alto | — | — | No en esta ronda |
| Páginas grandes para el código | TLB de código: 1,6 % [consola]; el núcleo no las ofrece | Máximo 1,6 % | Medio | — | — | — | Descartado |
| Quitar el redondeo de subnormales de `PpcForceSingleValueInline` | Cinco instrucciones por operación | Desconocido | **Alto** si cambiara un solo bit | 0 | — | — | Se dejó fuera de la ronda 1. En la 2 se vio que en ARM64 no cambia ningún bit |

## Ronda 1: resultado en la consola [consola]

Seis partidas automáticas (A B B A A B) en el mismo punto, 0.2.20, SOUE01, 900-1000 dibujos:

| | A | B, páginas fijas | |
|---|---|---|---|
| Pasos/s | 13,3 | 17,4 | +30,8 % |
| Imágenes/s | 6,7 | 8,7 | +29,9 % |
| p95 entre pasos | 104 ms | 80 ms | −23 % |
| Tiempo esperando código | 41 % | 34 % | |
| Las 1000 funciones más usadas | 8082 KiB | 4664 KiB | −42 % |

Par a par: +31,4, +29,6 y +29,5 %. A consigo misma varía 1,5 %. Jugando 14 minutos con B: mediana
de 20,4 pasos/s (25,9 con 500-700 dibujos, 16,1 con más de 1200), 59 °C y 343 MB libres como mínimo.
**Todavía no son 30.** Desde 17,4, cada paso debe costar un 42 % menos; desde 25,9, un 14 %.

## Ronda 2: qué se eligió y qué no

Con las páginas fijas, el hilo del juego sigue al 95 % y el código ocupa 5,5 veces lo que ocupaba en
la Wii. De ahí salen los candidatos:

| Candidato | Evidencia | Ahorro plausible | Riesgo | Decisión |
|---|---|---|---|---|
| Páginas fijas en **todas** las funciones | Las que no están en la lista gastan del 2,6 al 5 % [consola] | Como mucho un 2 % | Bajo, pero recompila las 77 000 funciones: horas | **Descartado**: no llega al 5 % |
| **Decimales compactos** en las más usadas | Un `fmadds` ocupaba 260 bytes y usa 50 | [banco] −7 a −9 % de instrucciones, −20 % de código | **Medio-bajo**: mismos bits, comprobado; apagado por defecto | **Implementar y medir** |
| Llamadas por puntero, eco, interrupciones | 2,3 %, 1,3 % y 1,7 % [consola] | 1-2 % cada una | Medio | Después, si hacen falta |
| PGO | Ver ronda 1 | ~6 % [estimación] | Medio | Después: el perfil debe salir del código que gane |

**Qué hace.** Para dar el mismo resultado que la Wii, WiiCompiled mete en cada operación decimal, en
línea, lo que hace falta en casos que casi nunca se dan. `biznaga/include/biznaga_decimales.h` lo
cambia solo en las funciones más usadas, sin tocar el runtime:

- Multiplicador con más de 24 bits o empate de redondeo: se detecta y se llama a la función de siempre.
- NaN en parejas: igual.
- Subnormales al pasar a simple: la comprobación sobra. Existe porque x86 redondea antes de decidir si
  un número es subnormal. La Wii decide antes, y ARM64 también, con el modo `FZ` que el runtime ya
  pone y quita a la vez que el de la Wii (`MkwApplyHostNiMode`).
- Guardar media pareja: ya es un simple y no hay nada que comprobar (`orden.py --decimales`).
- `psq_l` y `psq_st` sin conversión: ocho bytes al revés. Los demás formatos, a WiiCompiled.
- Lo que va a los registros de la GPU usa la misma llamada que antes.

**Comprobado [banco].** Cada operación contra la original, en ARM64 emulado, con y sin el modo de
subnormales, con valores al azar, empates, subnormales, infinitos y NaN: 164 millones de
comparaciones con `-Os` y otras tantas con `-O2`, todas iguales. Siete errores puestos a propósito,
los siete encontrados. Excepción anotada: con **dos** operandos NaN, el signo y los bits del NaN que
gana dependen de cómo ordene el compilador, también en WiiCompiled; ahí se exige que los dos den NaN.

| Banco, 90 clases, datos 7 / 11 / 16 | Páginas fijas | Más decimales | |
|---|---|---|---|
| Código | 1268 KiB | 1008 KiB | −20 % |
| Instrucciones (millones) | 2,11 / 3,34 / 4,84 | 1,96 / 3,06 / 4,39 | −7 / −9 / −9 % |
| Fallos de L1 de código (miles) | 88,7 / 141,5 / 208,5 | 80,2 / 127,0 / 187,5 | −10 % |
| Memoria final | | | igual (3 de 3) |

El banco usa funciones inventadas, con otra proporción de decimales que el juego y sin `psq`. No
predice cuánto subirán los pasos por segundo.

**Se descarta si** las 1000 funciones no bajan al menos un 5 % en el juego de verdad (lo dice
`experimento.sh`), o si B no pasa las reglas de `medir.py`, las mismas de la ronda 1.

## Ronda 2: resultado en la consola [consola]

Seis partidas automáticas en el mismo punto, 0.2.22 contra ella con decimales compactos:

| | A | B, decimales | |
|---|---|---|---|
| Pasos/s | 17,3 | 19,6 | +13,3 % |
| Imágenes/s | 8,6 | 9,8 | +14,0 % |
| p95 entre pasos | 80 ms | 72 ms | −10 % |
| Tiempo esperando código | 34 % | 31 % | |
| Las 1000 funciones más usadas | 4664 KiB | 3577 KiB | −23 % |

Par a par: +13,9, +11,1 y +14,6 %. A consigo misma varía 2,3 %. Seis cierres limpios, 57 °C.

## Ronda 3: de dónde viene la espera

Con la 0.2.23, por cada 1000 instrucciones hay 23 fallos de caché de código, 4,4 de datos y 5,3 que
llegan a la RAM. Cada fallo de datos cuesta unos 128 ciclos: son de RAM, no de la segunda caché
[estimación, a partir de los contadores]. Los dos remedios son menos código y menos accesos.

| Candidato | Evidencia [consola] | Riesgo | Decisión |
|---|---|---|---|
| Sonido en otro núcleo | 8,3 % del hilo del juego | **Alto**: el sonido supone que el juego no corre a la vez, y el runtime usa un solo hilo para los dos | Descartado |
| Llamadas por puntero | 5 % entre las tres funciones, casi todo inevitable | Medio | Después |
| Cámara, choques, clima… en C++ propio | Ninguna función pasa del 1,3 %; choques en total, 10 % | Alto y mucho trabajo por poco | Descartado por ahora |
| **Direcciones compartidas** | Leer un entero cuesta 4 instrucciones y guardarlo 7, en todo el código traducido | **Medio-bajo**: mismos bytes, comprobado; apagado por defecto | **Implementar y medir** |

**Qué hace.** El traductor escribe cada acceso como «registro + desplazamiento» en 32 bits y luego
suma la base de la memoria. Como esa suma podría dar la vuelta, el compilador la repite en cada
campo de un mismo objeto. `biznaga/include/biznaga_direcciones.h` suma la base al registro una vez,
y el desplazamiento va dentro de la instrucción. `orden.py --direcciones` cambia el texto del
traductor solo en el primer argumento de cada acceso. Además:

- Para saber si un guardado va a la GPU se mira un bit de la dirección en vez de comparar un rango.
  Ese bit no lo tiene ninguna dirección de la RAM; si está puesto, decide la función de WiiCompiled.
- Los decimales se leen y guardan directamente en su registro.
- Tres guardados seguidos en un objeto pasan de 21 instrucciones a 8.

**Qué cambia.** Nada, salvo que registro + desplazamiento pase de 4 GiB, que en la Wii es un acceso
inválido. Con desplazamiento negativo y fuera de la pila se deja la suma de siempre. En 30 registros
de la consola no hay ni un aviso de acceso fuera de la memoria.

**Comprobado [banco].** Cada acceso contra el original en ARM64 emulado, en todas las zonas de
memoria y en los bordes de la GPU: mismos bytes, mismos valores y mismas llamadas a la GPU, con
`-Os` y con `-O2`. De siete errores puestos a propósito, los siete encontrados.

| Banco, 90 clases, datos 7 / 11 / 16 | 0.2.23 | Más direcciones | |
|---|---|---|---|
| Código | 1008 KiB | 870 KiB | −14 % |
| Instrucciones (millones) | 1,96 / 3,06 / 4,39 | 1,70 / 2,65 / 3,79 | −13 / −13 / −14 % |
| Fallos de L1 de código (miles) | 80,2 / 127,0 / 187,5 | 66,8 / 105,9 / 156,2 | −17 % |
| Memoria final | | | igual (3 de 3) |

Las funciones del banco son inventadas: no predice cuánto subirán los pasos por segundo. **Se
descarta** con las mismas reglas de las rondas anteriores.

## Qué aporta MK8 Redux

Revisión `189db8a` (0.2.0).

| Archivo | Qué hace | Aquí |
|---|---|---|
| `Makefile` (`train`, `game.o`) | PGO de Clang entrenado en carreras; el autor da un 10 % sobre gcc y otro 11 % uniendo archivos con ThinLTO | El método encaja; sus cifras son de otro juego y otro compilador |
| `profile.rs` | Cuentas por bloque y destinos de las llamadas por puntero, sin código | Es otra cosa que `perfil.txt` (muestras por función) y que un `.profdata` |
| `place.rs` | Ordena bloques y agrupa funciones por quién llama a quién | Biznaga ya agrupa funciones sin ganancia. Lo que falta es sacar lo que no se usa de **dentro** de ellas, y eso hace la opción elegida |
| `native.rs`, `tune.rs` | Genera ARM64 y lo ordena para un A55 | Fuera de alcance |
| `native.c` | Funciones del juego a mano y reparto entre los tres núcleos de la Wii U | Skyward Sword usa un solo núcleo invitado |
| `guest_gpu.h` | Cachés de shaders y geometría | Biznaga ya tiene las suyas y GX no limita |
| `pager.c` | Comprime memoria del juego | La Wii usa 88 MB; no hace falta |

Su comentario en `guest_gpu.h` coincide con lo medido aquí: estas consolas esperan a la memoria
más de lo que calculan.

## Banco de la ronda 1

Lo que sigue es el banco de `plataforma/pruebas/banco`:
funciones inventadas con forma de juego, pasadas al estilo del traductor, con las ayudas y las
opciones reales y ejecutadas en ARM64 emulado con una caché de código de 32 KB. Dice si el código
es equivalente y más pequeño. No dice cuánto correrá el juego.

| Banco | Funciones | Instrucciones | Fallos de L1 de código por mil | Código | Memoria final |
|---|---|---|---|---|---|
| Páginas fijas, 12 clases | 99 | −18 % | 62 → 36 | 409 → 171 KiB | igual (3 de 3) |
| Páginas fijas, 60 clases | 483 | −18 % | 65 → 42 | 2031 → 846 KiB | igual (3 de 3) |
| Páginas fijas, 90 clases | 723 | −18 % | 66 → 43 | 3045 → 1268 KiB | igual (3 de 3) |
| Solo PGO, 90 clases | 723 | −8,5 % | 66 → 39 | 3045 → 2776 KiB | igual |
| Páginas fijas y PGO, 90 clases | 723 | −20 % | 66 → 40 | 3045 → 1334 KiB | igual |

El PGO se entrenó con otros datos y se guardó, combinó y usó con las herramientas de Clang 18,
también en ARM64 emulado. **Al retomarlo hay que saber esto:** el juego termina con `_Exit`, que no
guarda los contadores (hay que llamar a `__llvm_profile_write_file` al cerrar); la imagen de Docker
no pide `libclang-rt-18-dev`, que trae el runtime de perfiles; y el código traducido se compila con
`-w`, así que un perfil viejo no da ningún aviso.

## Compilar y probar

Opciones de **compilación** (cambian el ejecutable): `PAGINA4K`, `DECIMALES`, `DIRECCIONES`, `AISLADO`, `VARIANTE`, `CALIENTES`,
`CALIENTES_OPT`. Opciones al **arrancar** (`env.experimento.txt` en la consola): `BIZNAGA_ESCALA`,
`BIZNAGA_SALTO`, `BIZNAGA_SONDA`…

```powershell
cd C:\biznaga-skyward-h700-pgo
wsl bash scripts/experimento.sh SOUE01
powershell -ExecutionPolicy Bypass -File scripts\desplegar_exp.ps1
```

`experimento.sh` compila A (como la normal) y B, y compara lo que ocupan las 1000 funciones más
usadas del juego de verdad. Es la primera prueba para refutar la idea: si B no baja al menos un
5 %, avisa y no hace falta seguir. SOUP01 no entra: no tiene lista de funciones ni medidas.

En la consola aparecen «Biznaga EXP A actual» y «Biznaga EXP B direcciones». Leen el disco de la
instalación normal y usan una **copia** de la partida, que se restaura en cada arranque.

### Sesión A/B automática

1. En el juego normal, guarda en el sitio donde peor va y sal.
2. En la consola abre **Biznaga EXP 1 grabar entrada**: carga la partida como siempre, deja a Link
   quieto cinco segundos y sal con Select + Start. Se hace una sola vez por partida guardada.
3. Deja la consola enchufada y, en la PC:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\probar_consola.ps1
```

Abre en la consola **Biznaga EXP 2 prueba automatica**, espera unos 25 minutos, recoge los registros
por Samba, los compara y deja `C:\registros\biznaga-resultados.zip`. Samba solo copia archivos; para
abrir el juego usa el servicio de red del menú de KNULLI (puerto 1234), que hay que permitir en
Ajustes del sistema, opciones de desarrollador, acceso web público, y reiniciar. Cualquiera en tu
wifi podrá entonces manejar ese menú: apágalo al terminar. Sin ese permiso, abre la entrada 2 a mano
y el comando sigue solo.

- Se repite lo que recibió el juego, un 25 % más despacio, y se cuenta desde que Link aparece o
  desaparece (`plataforma/runtime/ss_guion.inc`). El mando no influye, salvo Select + Start, que corta.
- Cada partida dice en el registro si llegó al sitio grabado. Si no llega, no cuenta: va a
  `registros/fallidos` y se repite una vez.
- Mide 160 s por partida, y `medir.py` solo usa lo que va entre «en el sitio» y «fin».
- El código va en A y en B, apagado si no están `BIZNAGA_GUION` o `BIZNAGA_GUION_GRABAR`.

4. Falta lo que no mide un número: arranca B y juega normal 15 minutos, con zonas distintas,
   combate, mapa y manto.

A mano: A, B, B, A, A, B, dos minutos quieto en cada una; luego `desplegar_exp.ps1 -Traer C:\registros`.

El veredicto usa las reglas fijadas en `plataforma/medir.py` antes de medir B.

### Volver atrás

La instalación normal no cambia. `desplegar_exp.ps1 -Quitar` borra lo del experimento en la
consola, y `wsl bash scripts/experimento.sh SOUE01 borrar`, sus volúmenes y salidas en la PC.

## Pruebas

`probar.sh`, `probar_mando.sh` y `probar_glitch.sh` pasan igual en `main` y en la rama. Nuevas:
`probar_pagina4k.sh`, `probar_decimales.sh` y `probar_direcciones.sh` (código ARM64 con y sin cada opción),
`probar_experimento.sh` (aislamiento, con Docker y consola simulados) y `plataforma/pruebas/prueba_medir.py` (el veredicto).

En una máquina virtual que anuncia un procesador con AVX512-FP16 y no lo tiene, Mesa se cierra con
«Illegal instruction», también en `main`: `GALLIUM_OVERRIDE_CPU_CAPS=avx`.

**Sin hacer aquí, en la ronda 3:** la compilación ARM64 completa del juego y todo lo que pide la
consola (velocidad, temperatura, memoria, imagen, sonido, controles, partidas y 15 minutos de juego).
