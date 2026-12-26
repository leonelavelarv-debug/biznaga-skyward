# Análisis de los repositorios

Revisión del 25-12-2026. Objetivo: Skyward Sword en una RG35XX H (4 × Cortex-A53,
Mali-G31 MP2, 1 GB de RAM, OpenGL ES 3.2, sin Vulkan en KNULLI).

## Los cinco repos pedidos

| Repo | Qué es | ¿Sirve como base? | Qué se aprovecha |
|---|---|---|---|
| zeldaret/tp | Decomp de Twilight Princess. No produce ports | No: es otro juego y otro motor gráfico (JSystem; SS usa nw4r + EGG) | Las partículas JPA de SS son de la misma familia: referencia si algún día se pasan a nativo |
| JoeyAW/TPVR | Fork de VR de Dusklight, el port de PC de TP | No: Windows y D3D12 | La idea de que un port así necesita el decomp completo |
| ZeldaWWHDRecomp | Recompilación estática de Wind Waker HD (Wii U) | No: exige Vulkan 1.3 | Traducir la API gráfica directo, sin emular la GPU; agrupar pases; detectar texturas que cambian |
| ZeldaWWHDRecomp-VR | El anterior con OpenXR en Windows | No | Nada propio para esta consola |
| SkyRecomp-VR | Skyward Sword **HD** (Switch) recompilado | No: ver abajo | Confirma el control de la espada con el stick derecho |

**SkyRecomp** parecía el atajo ideal: el código de Switch ya es ARM64. No cabe.
Su README pide 8 GB de RAM, unos 15 GB de disco y Vulkan 1.3, reserva 12.5 GB de
direcciones y traduce shaders de Maxwell. La consola tiene 1 GB. La versión de
Wii se hizo para 88 MB de RAM y una GPU de función fija: es la correcta.

## Ramasanjaya22/SkywardRecomp (añadido en 0.1.1)

La recompilación más completa de Skyward Sword **HD** (Switch), licencia MIT.
Tampoco sirve de base: pide Vulkan 1.3 y es otro juego por dentro (ARM64 y
shaders de Maxwell, frente a PowerPC y TEV). Pero comparte estructuras con la
versión de Wii, y su código señala tres cosas útiles. Biznaga las implementa a
su manera, sin copiar código:

| Idea | En Biznaga |
|---|---|
| El juego tiene un interruptor para sus efectos de distancia (`dLightEnv_c`) | Llevó a revisar `EGG::DrawPathBase` en el decomp de Wii: cada efecto comprueba si está activo. De ahí sale `BIZNAGA_SIN=dof,bloom` |
| Guarda qué variantes de shader usa el juego y las prepara antes de jugar | `cache/biznaga-claves.bin`: lo ya visto se compila en segundo plano |
| Un tirón de carga no es una escena pesada: no debe contar para el ritmo | La escala automática usa la mediana |

Pendiente, si hace falta: su recorrido automático de escenarios con la función
del propio juego (`triggerEntrance`), para medir y preparar shaders zona por zona.
No se tomó su interpolación de cuadros: cuesta más GPU de la que hay.

## Lo que decidió el diseño

**zeldaret/ss** (el decomp de Skyward Sword) no estaba en la lista y fue el más
útil. En `configure.py` hay 495 archivos con *matching* y 534 sin él: no alcanza
para compilar el juego en nativo, pero su motor gráfico (`nw4r/g3d`, `egg/gfx`)
está casi entero, y dice qué son las operaciones caras de cada cuadro:

- Las 13 copias de 32 × 32 en la fila 456 son **mapas de luz** de EGG
  (`LightTexture`, tamaño 0x20). Se dibujan debajo de la zona visible a
  propósito. Se pueden sacar de la escena sin cambiar el resultado.
- La región de 152 × 85 en (336, 224) es el **área de trabajo** del posproceso:
  640 − 304 y 528 − 304.
- El efecto de profundidad de campo cambia el formato del framebuffer a mitad
  del cuadro (`setPixelFormatGX`).

**tuna-skyward** aportó las mediciones en la consola: unos 9.2 fps, 90–97 ms de
dibujo, 300–800 lotes, unas 30 copias. Diez comparaciones sobre copias, subidas,
formatos y registros movieron el resultado menos de 1 fps.

## Hipótesis, de más a menos probable

Ninguna está confirmada en la consola. `BIZNAGA_SONDA=1` las separa.

1. **La GPU iba a baja frecuencia.** `pocket-native` documenta que KNULLI deja la
   Mali en 240 MHz. El lanzador de tuna-skyward solo sube la CPU.
2. **El costo por píxel.** Cada fragmento hacía el TEV con enteros de 32 bits y
   leía sus constantes de un storage buffer. Un cuello en los píxeles también
   explica que las otras optimizaciones no se notaran.
3. **Los pases.** Cada copia corta la escena, y una GPU por tiles la escribe y
   la relee entera.
