// Decodificador de video THP (el JPEG por cuadros de la Wii) en nativo.
#pragma once
#include <atomic>

#include "base.h"

namespace bz {
// Decodifica un cuadro a tres planos I8 en baldosas GX de 8x4 (4:2:0).
// `n` es cuánto se puede leer. Devuelve 0 o el mismo código de error que el
// THPVideoDecode del SDK. Los planos llevan ancho x alto (redondeado a 4) y la
// mitad de cada lado para U y V: compruébalo con thpMedir() antes.
struct Thp {
    u32 ancho = 0, alto = 0;
};
int thpMedir(const u8* d, size_t n, Thp& t);
int thpDecodificar(const u8* d, size_t n, u8* y, u8* u, u8* v);
// Para el registro: cuadros de video y tiempo desde el último informe.
inline std::atomic<u32> thpCuadros{0};
inline std::atomic<long long> thpNs{0};
}  // namespace bz
