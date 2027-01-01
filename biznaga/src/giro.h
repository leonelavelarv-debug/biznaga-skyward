#pragma once
// El giro de una charla que se quedaba a medias (los kikwis; «Kyui3Fall»).
//
// La orden 17 de una charla es «gira hacia…». El personaje apunta a quién mirar (+608 = 6, o 5 si es
// Link), pone +A34 en 1 y gira unos grados por paso; la charla espera a que +A34 sea 2. Pero los kikwis
// llevan además un sensor de «Link está a la vista» (+638): al quedar Link a más de 120° de donde miran,
// sueltan lo que miraban (fn_80047780 pone +608 a 0). Si era el giro de la charla, ya nadie lo acaba.
// Con Fay justo detrás hay que girar 180°: se paraba a los 14 pasos de 10° (registro del 1 ene, 4:22).
#include <cstdint>
template <class Ver> bool giroPendiente(Ver&& ver, uint32_t este, uint32_t eventos) {
    auto lee = [&](uint32_t d) -> uint32_t {
        const uint8_t* p = (d >> 28 & ~1u) == 8 && !(d & 3) ? ver(d, 4) : nullptr;
        return p ? uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3] : 0;
    };
    const uint32_t e = lee(eventos), estado = e ? lee(e + 0x184) : 0;
    if (!estado || estado == 7 || lee(este + 0xA34) != 1) return false;   // solo en una escena y girando
    const uint32_t modo = lee(este + 0x608);
    return (modo == 5 || modo == 6) && !(lee(este + 0x67C) >> modo & 1);  // y si la escena lo tiene permitido
}
