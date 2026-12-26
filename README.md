# Biznaga Skyward

Port nativo de Zelda: Skyward Sword (Europa, SOUP01) para la **Anbernic RG35XX H**
(KNULLI, PortMaster), con **Biznaga**: una capa gráfica nueva, escrita desde
cero para su Mali-G31.

No contiene código, datos ni imágenes de Nintendo. Todo sale de tu propio
disco, en tu PC, y ahí se queda.

## Estado (0.1.0)

| Parte | Estado |
|---|---|
| Biznaga: comandos GX → OpenGL ES 3.2 | Probada en PC con Mesa. **Sin probar en la consola** |
| Enganche con el runtime | El runtime de WiiCompiled compila (x86) con Biznaga y no falta ningún símbolo |
| Juego completo con Biznaga | Por compilar en tu PC: aquí no hay disco |
| Lógica del juego | La misma traducción que ya arranca en tuna-skyward |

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

## Instalar (PowerShell)

```powershell
cd C:\biznaga-skyward
powershell -ExecutionPolicy Bypass -File scripts\desplegar.ps1
```

Usa el disco y la partida de `tunaskyward` si ya están en la consola (la partida
se copia, la original no se toca). Si no, añade `-Datos C:\juegos\SOUP01\DATA`.

## Primera prueba

1. Abre `ports/biznagaskyward/env.txt` y activa `BIZNAGA_SONDA=1`.
2. Entra a una zona donde vaya lento, deja la cámara quieta 40 segundos y sal
   con Select + Start.
3. Guarda `biznagaskyward/launcher.log`.

En el registro importan tres cosas:

- `[gpu] antes: ...` y `ahora: ...`: a qué frecuencia estaba la GPU.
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

Pruebas sin el juego: `bash scripts/probar.sh`.

Licencia: GPL-3.0 (el runtime de WiiCompiled lo es). Créditos: Señor Cactus.
Hecho con ayuda de IA.
