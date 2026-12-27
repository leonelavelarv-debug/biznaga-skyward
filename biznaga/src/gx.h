// Estado de la GPU de la Wii tal como lo dejan los comandos GX.
#pragma once
#include "base.h"

namespace bz {

struct Memoria {
    u8* mem1 = nullptr;
    u8* mem2 = nullptr;
    u32 tam1 = 0, tam2 = 0;
    // Puntero a `n` bytes físicos, o nullptr si se salen de la RAM.
    const u8* ver(u32 dir, u32 n) const {
        dir &= 0x1FFFFFFF;
        if (dir < tam1) return n <= tam1 - dir ? mem1 + dir : nullptr;
        if (dir >= 0x10000000 && dir - 0x10000000 < tam2)
            return n <= tam2 - (dir - 0x10000000) ? mem2 + (dir - 0x10000000) : nullptr;
        return nullptr;
    }
};
extern Memoria memoria;

struct EstadoGx {
    u32 vcdLo = 0, vcdHi = 0;
    u32 vat[8][3] = {};
    u32 arregloBase[16] = {}, arregloPaso[16] = {};
    u32 bp[256] = {};
    u32 bpMascara = 0xFFFFFF;
    u32 tevReg[8] = {}, tevKonst[8] = {};  // BP E0..E7 según su bit 23
    u32 xf[256] = {};      // registros XF 0x1000..0x10FF
    float xfMem[4096] = {};  // matrices, normales, post y luces
    u8 tmem[1 << 20];      // solo la usan las paletas
    EstadoGx() {
        memset(tmem, 0, sizeof tmem);
        // La segunda matriz de las coordenadas está siempre activa en la Wii: la
        // enciende __GXInitRevisionBits, que el runtime deja vacía. Las filas 60
        // y 61 (post) son la identidad que usa el SDK.
        xf[0x12] = 1;
        for (int i = 0; i < 8; i++) xf[0x50 + i] = 61;
        for (int i = 0; i < 3; i++) xfMem[(60 + i) * 4 + i] = 1, xfMem[0x500 + (61 + i) * 4 + i] = 1;
    }
};

// Qué parte del estado cambió desde el último dibujo.
enum Sucio : u32 {
    S_GEO = 1,    // matrices, índices de matriz, proyección, generadores
    S_LUZ = 2,
    S_PIX = 4,    // registros TEV, konst, niebla, referencias
    S_CLAVE = 8,  // lo que cambia el código del shader
    S_TEX = 16,
    S_GL = 32,    // mezcla, profundidad, recorte, vista
    S_TODO = 63,
};

// Vértices: descripción de un atributo dentro del flujo de comandos.
enum TipoAtr : u8 { A_NADA, A_DIRECTO, A_IND8, A_IND16 };

void procesar(const u8* datos, size_t n, size_t* usados);
extern EstadoGx gx;
extern u16 peToken;
extern void (*avisoIrq)(int);
}  // namespace bz
