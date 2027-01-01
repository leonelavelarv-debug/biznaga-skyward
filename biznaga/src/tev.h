// Compilador TEV: del estado GX a GLSL ES pensado para la Mali-G31.
//
// Un shader GX traducido al pie de la letra (enteros de 32 bits, constantes
// leídas de un storage buffer por píxel) cuesta cientos de operaciones en una
// Bifrost. Aquí:
//   - todo el color va en media precisión (fp16: la G31 hace dos por ciclo);
//   - se calcula hacia atrás qué etapas, texturas y coordenadas llegan a la
//     pantalla; lo demás no se emite;
//   - cada registro lleva su rango: solo se recorta o se envuelve a 8 bits
//     cuando el valor puede salirse;
//   - las constantes están en UBO con posición fija (en Mali van a registros
//     de uniformes, sin accesos a memoria por píxel).
#pragma once
#include <string>

#include "base.h"

namespace bz {

constexpr unsigned short kMaterialReg = 0x8000;
struct ClaveTev {
    // Píxel
    u8 etapas = 1, indirectas = 0;
    u8 alfaPrueba = 0x3F;   // f0 | f1 << 3 | lógica << 6 (0x3F: siempre pasa)
    u8 niebla = 0;          // bit 0 ortográfica, bits 1-3 tipo
    u8 zTex = 0;            // tipo | op << 2
    u8 logicaOr = 0;
    u8 alfaViva = 1;        // el alfa de salida se usa
    u8 regAcotado = 0;      // bit n: el registro n empieza en 0..255
    u8 canjes[4] = {};      // tablas de intercambio de canales
    u8 indEscala[4] = {};
    u32 color[16] = {}, alfa[16] = {};
    u16 orden[16] = {};     // mapa | coord << 3 | activa << 6 | canal << 7
    u16 ksel[16] = {};      // kcolor | kalfa << 5
    u32 indCmd[16] = {};
    u32 indRef = 0;
    u32 sesgoLod = 0;       // bit n: la textura n lleva sesgo
    // Vértice
    u8 nrm = 0, clr = 0, tmi = 0, paleta = 0;
    u8 uv = 0;              // bit n: hay coordenada n en el vértice
    u8 canales = 0, generadores = 0, proyectada = 0;  // proyectada: bit n
    u16 canCtrl[4] = {};    // color0, color1, alfa0, alfa1; kMaterialReg: registro sin luces
    u16 gen[8] = {};        // XF 0x40+n (12 bits) | normaliza << 15

    bool operator==(const ClaveTev& o) const { return !memcmp(this, &o, sizeof *this); }
    // Variante para dibujos unidos (lotes.h). Va en un bit libre: así la clave mide lo mismo y
    // los shaders ya guardados siguen valiendo.
    bool lote() const { return logicaOr & 2; }
    void marcarLote() { logicaOr |= 2; }
};
static_assert(sizeof(ClaveTev) % 4 == 0, "sin relleno");

// Deja la clave en su forma mínima (borra lo que no afecta al resultado) y
// devuelve qué texturas se muestrean.
struct UsoTev {
    u8 texturas = 0, coords = 0, rasteriza = 0;  // rasteriza: bit 0/1 color, 2/3 alfa
};
UsoTev simplificar(ClaveTev& k);

// Posición (en vec4) de cada parte del bloque Geo para una clave.
struct Disposicion {
    int proy = 0;       // 4
    int vista = -1;     // 3 si hacen falta posición de vista o paleta
    int normal = -1;    // 3
    int gen[8];         // 3 por coordenada
    int post[8];        // 3 si normaliza
    int paletaP = -1, paletaN = -1;  // 3 * kRanuras
    int escUv = -1;     // escala de la entrada de cada coordenada, con xm
    int xm = -1;        // 3 * kRanuras (índices de matriz de textura)
    int total = 0;
};
constexpr int kRanuras = 22;  // XF tiene 64 filas: 21 matrices de 3 y pico
Disposicion disponer(const ClaveTev& k);

// Constantes por píxel (bloque Pix, std140).
struct BloquePix {
    float reg[4][4];
    float konst[4][4];
    float ref[4];          // ref0, ref1 (0..255), sesgo Z (0..1)
    float nieblaColor[4];
    float niebla[4];       // ze = x / (y - z * w) - z': ver tev.cpp
    float indMtx[6][4];
    float tamTex[8][4];    // ancho, alto, 1/ancho, 1/alto
    float sesgo[2][4];
};
struct BloqueLuz {
    float material[2][4], ambiente[2][4];
    float luz[8][5][4];    // color, coseno, distancia, posición, dirección
};

enum LecturaDst { LD_NADA, LD_EXT, LD_ARM };  // leer el píxel del framebuffer
extern LecturaDst lecturaDst;
// Pruebas: redondea a fp16 tras cada paso. Mesa calcula "mediump" en 32 bits;
// así se ve en la PC el error que tendrá la Mali.
extern bool emularFp16;

// Lotes: ¿esta clave admite la variante?, y qué registros (bits 0-3) y constantes (4-7) del
// bloque Pix lee su shader de píxeles: esos viajan en la ranura de cada dibujo.
bool loteable(const ClaveTev& k);
u32 registrosLote(const ClaveTev& k);

std::string fuenteVertices(const ClaveTev& k);
std::string fuentePixeles(const ClaveTev& k);
}  // namespace bz
