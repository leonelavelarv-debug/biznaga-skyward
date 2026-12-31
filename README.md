# Biznaga Skyward

Port nativo de Zelda: Skyward Sword (Europa SOUP01 o EE. UU. SOUE01) para la **Anbernic RG35XX H**
(KNULLI, PortMaster), con **Biznaga**: una capa gráfica nueva, escrita desde
cero para su Mali-G31.

No contiene código, datos ni imágenes de Nintendo. Todo sale de tu propio
disco, en tu PC, y ahí se queda.

## Estado (0.2.22)

| Parte | Estado |
|---|---|
| Biznaga: comandos GX → OpenGL ES 3.2 | Corre en la RG35XX H, menús y mundo abierto incluidos (0.1.9: 14 fps de mediana, de 8 a 27) |
| Video THP | Decodificador propio: 4 ms por cuadro en la consola |
| Enganche con el runtime | El runtime de WiiCompiled compila (x86) con Biznaga y no falta ningún símbolo |
| Juego completo con Biznaga | SOUE01 se puede jugar; el hilo del juego es el freno. con el salto de dibujo (L3+R3), 20,6 pasos por segundo de mediana (0.2.0) |
| Congelamiento al fijar con L1 | Un cuadro de animación NaN en un bucle que no acaba. Con la 0.2.7, una sesión entera en la consola sin colgarse, con L1 y la espada (docs/BIZNAGA.md) |
| Código del juego repartido por todo el ejecutable | Juntarlo (0.2.11) no dio más velocidad: con los mismos dibujos, los mismos ms por paso. Compilarlo más compacto (0.2.13) tampoco se nota por paso |
| Velocidad | 0.2.22: un 30 % más de pasos por segundo en la misma escena de la consola, de 13,3 a 17,3 con unos 980 dibujos (docs/BIZNAGA.md). En una partida de 14 minutos, 20 de mediana. Aún lejos de los 30 en las zonas cargadas |
| Sonido | A la mitad de ritmo (0.2.13): sus funciones bajaron a la mitad en el perfil de la consola |
| Espada de la piedra | Sale y se queda en alto; la partida siguió después (0.2.13) |
| Rayo celestial | R2 sostenido, o el stick derecho sostenido arriba, y un golpe al brillar (0.2.15). Simulado en PC; falta la consola |
| Sentido de los cortes | Hasta la 0.2.15 casi todos salían al revés del stick. Corregido en la 0.2.16; falta la consola |
| Controles | Distribución dolphin por defecto (0.2.17): L2 fija, X estocada, Y escudo, R1 giro, cruceta ← o L3 alforja (−, 0.2.20). `BIZNAGA_CONTROLES=clasico` vuelve a la anterior. 80 de 80 cortes y todas las combinaciones en `scripts/probar_mando.sh`; falta la consola |
| Elegir partida | El puntero responde al stick derecho sin abrir antes un menú. Hasta la 0.2.20 el port no reconocía esa pantalla. Corregido en la 0.2.21; el registro de la consola ya la reconoce |
| Fallos de un solo cuadro | Diagnóstico opcional, apagado por defecto (docs/GLITCH.md). Las capturas de la consola dieron con dos fallos, corregidos en la 0.2.19: la imagen rota al cambiar la escala interna y la banda gris al abrir el manto. Reproducidos y probados en PC; falta la consola |
| Mapa (Start) sin terreno | El recuadro seguía con la textura de relleno. El registro de la 0.2.11 dice que Biznaga le pone la del terreno; falta confirmarlo en pantalla |
| Lógica del juego, SOUP01 | La misma traducción que ya arranca en tuna-skyward |
| Lógica del juego, SOUE01 | Traducida y arrancada en la consola |

Qué es nuevo y qué no: la GPU, la ventana, la medición, el lanzador y los guiones
son nuevos. La traducción de PowerPC, el Wii Remote virtual y el enlace de los
módulos (`plataforma/`) vienen de tuna-skyward, sin su parte gráfica.

## Compilar (WSL)

Si ya compilaste `tuna-skyward`, se reutiliza esa compilación. Solo se compila
Biznaga y lo que la toca, y `tuna-skyward` no se modifica:

```bash
cd /mnt/c/biznaga-skyward
bash scripts/construir.sh
```

Desde cero, con tu disco en `C:\juegos\SOUP01\DATA`:

```bash
bash scripts/preparar.sh
bash scripts/construir.sh
```

Con el disco de EE. UU. en `C:\juegos\SOUE01\DATA` (siempre desde cero, porque el
código traducido del europeo no sirve para este):

```bash
bash scripts/preparar.sh SOUE01
bash scripts/construir.sh SOUE01
```

Es el disco que describe el decomp: si tu `main.dol` es la revisión 1.0, se usan
sus símbolos exactos. Cada disco tiene su volumen de Docker, y `salida/` guarda el
último que compilaste (`salida/juego.txt`).

## Instalar (PowerShell)

```powershell
cd C:\biznaga-skyward
powershell -ExecutionPolicy Bypass -File scripts\desplegar.ps1
```

Usa el disco y la partida de `tunaskyward` si ya están en la consola (la partida
se copia, la original no se toca). Si no, añade `-Datos C:\juegos\SOUP01\DATA`
(o `SOUE01`: debe ser el disco con que compilaste). Las partidas de cada disco van
aparte; al cambiar de uno a otro se guarda una y vuelve la otra.

## Primera prueba

1. Abre `ports/biznagaskyward/env.txt` y activa `BIZNAGA_SONDA=1`.
2. Entra a una zona donde vaya lento, deja la cámara quieta 40 segundos y sal
   con Select + Start.
3. Guarda `biznagaskyward/launcher.log`.

En el registro importa esto:

- `[gpu] antes: ...` y `ahora: ...`: a qué frecuencia estaba la GPU.
- `brillo de la pantalla`: cerca de 0 durante mucho rato es una pantalla negra.
- `video: ... ms cada uno`: lo que tarda cada cuadro de las cinemáticas.
- `CPU por hilo`: si `JUEGO` está cerca del 100 %, manda la lógica del juego; si no, espera.
- `[perfil]` y `perfil.txt`: qué funciones del juego gastan la CPU.
- `[sonda] desenfoque y resplandor cuestan ...`: lo que ganarías con `BIZNAGA_SIN`.
- `[sonda] manda ...`: si limitan los píxeles, la geometría o la CPU.
- La línea de cada 10 s con fps, milisegundos y MHz de la GPU.

La primera visita a cada zona compila shaders: algunos objetos tardan un
instante en aparecer. Quedan guardados para la siguiente vez.

## Opciones

En `env.txt` (ver `port/biznagaskyward/env.ejemplo.txt`). La más útil es
`BIZNAGA_ESCALA`: `auto` busca 30 fps bajando la resolución de la escena y deja
el HUD nítido; un número de 50 a 100 la fija.

## Documentos

- [docs/ANALISIS.md](docs/ANALISIS.md): qué aportó cada repositorio y por qué este camino
- [docs/BIZNAGA.md](docs/BIZNAGA.md): cómo funciona la capa gráfica
- [docs/CONTROLES.md](docs/CONTROLES.md): mandos
- [docs/GLITCH.md](docs/GLITCH.md): capturar fallos gráficos de un solo cuadro

Pruebas sin el juego: `bash scripts/probar.sh` (gráficos), `bash scripts/probar_mando.sh`
(controles) y `bash scripts/probar_glitch.sh` (captura de fallos).

Licencia: GPL-3.0 (el runtime de WiiCompiled lo es). Créditos: Señor Cactus.
Hecho con ayuda de IA.
