# Experimento de velocidad en la RG35XX H

Rama `experimental/h700-pgo`, desde `14373fb` (0.2.20). Nada de esto está activado en el
ejecutable normal: `scripts/construir.sh` sin opciones nuevas compila lo mismo que antes.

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
| Quitar el redondeo de subnormales de `PpcForceSingleValueInline` | Cinco instrucciones por operación | Desconocido | **Alto**: precisión de coma flotante | 0 | — | — | No se toca |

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
