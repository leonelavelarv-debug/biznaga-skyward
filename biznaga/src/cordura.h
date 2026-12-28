// Valores «no es un número» en Link. Un solo cálculo inválido se contagia a todo lo
// que lo usa, y el juego no lo espera: el bucle de sonidos de la animación no acaba
// nunca si el cuadro es NaN. Aquí se anota dónde nació y se vuelve al valor anterior.
#pragma once
#include "base.h"
namespace bz {
inline bool finito(double v) {
    u64 b;
    memcpy(&b, &v, 8);
    return (b >> 52 & 0x7FF) != 0x7FF;
}
// Al acabar cada paso del juego. `punteroLink`: dónde guarda el juego la dirección de Link.
// Devuelve cuántos valores repuso.
int sanarLink(u32 punteroLink);
}  // namespace bz
