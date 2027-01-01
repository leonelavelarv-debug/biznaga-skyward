// Biznaga: capa gráfica directa GX -> OpenGL ES 3.2 para la Mali-G31 (RG35XX H).
//
// API propia. El runtime del juego la usa a través de tuna_gx.h / tuna_host.h
// (la misma frontera C que ya conoce); aquí está lo que esas dos no tienen.
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Contadores del último cuadro dibujado.
typedef struct BiznagaCuenta {
    uint32_t dibujos, triangulos;
    uint32_t pases;            // veces que la GPU tuvo que abrir un framebuffer
    uint32_t copias, copiasOmitidas;
    uint32_t formatosHechos, formatosEvitados;
    uint32_t taller;           // dibujos llevados a la franja invisible
    uint32_t mallasFijas, mallasNuevas;
    uint32_t sinPrograma;      // dibujos saltados: su shader aún se compila
    uint32_t bytesSubidos;
    uint32_t unidos;           // dibujos ahorrados al unir los que se repiten
    uint32_t directas;         // copias pintadas de una vez en su textura
} BiznagaCuenta;
void biznaga_cuenta(BiznagaCuenta* out);

#ifdef __cplusplus
}
#endif
