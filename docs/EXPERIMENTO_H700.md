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

## Resultados

**Velocidad en la consola: sin medir.** Lo que sigue es el banco de `plataforma/pruebas/banco`:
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

Opciones de **compilación** (cambian el ejecutable): `PAGINA4K`, `AISLADO`, `VARIANTE`, `CALIENTES`,
`CALIENTES_OPT`. Opciones al **arrancar** (`env.experimento.txt` en la consola): `BIZNAGA_ESCALA`,
`BIZNAGA_SALTO`, `BIZNAGA_SONDA`…

```powershell
cd C:\biznaga-skyward-h700-pgo
wsl bash scripts/experimento.sh SOUE01
powershell -ExecutionPolicy Bypass -File scripts\desplegar_exp.ps1
```

`experimento.sh` compila A (como la normal) y B, y compara lo que ocupan las 1000 funciones más
usadas del juego de verdad. Es la primera prueba para refutar la idea: si B no baja al menos un
10 %, avisa y no hace falta seguir. SOUP01 no entra: no tiene lista de funciones ni medidas.

En la consola aparecen «Biznaga EXP A actual» y «Biznaga EXP B paginas 4K». Leen el disco de la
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
`probar_pagina4k.sh` (código ARM64 con y sin la opción), `probar_experimento.sh` (aislamiento, con
Docker y consola simulados) y `plataforma/pruebas/prueba_medir.py` (el veredicto).

En una máquina virtual que anuncia un procesador con AVX512-FP16 y no lo tiene, Mesa se cierra con
«Illegal instruction», también en `main`: `GALLIUM_OVERRIDE_CPU_CAPS=avx`.

**Sin hacer aquí:** ejecutar los `.ps1`, la entrada grabada con el juego de verdad, la compilación ARM64 completa del juego y todo lo que pide la consola (velocidad,
temperatura, memoria, imagen, sonido, controles, partidas y la prueba de 15 minutos).
