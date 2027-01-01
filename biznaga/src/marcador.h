// Lo que el juego enseña en pantalla, copiado antes de que lo borre: los rótulos de los
// botones y si está abierto el inventario o el mapa. Lo usa el mando (ss_natural.inc).
//
// Cada actor escribe su rótulo en su paso y el marcador, al dibujar, lo lee y deja la tabla en
// «nada». KPAD se lee al principio del paso siguiente: ahí ya no queda ninguno. Por eso se
// copia al entrar en dLytControlGame_c::execute(), que es quien mueve el marcador.
#pragma once
#include <cstdint>
struct BiznagaJuego {               // igual en ss_input.py
    uint32_t serie;                 // sube con cada copia
    uint32_t pantalla;              // 0 no se sabe, 1 jugando, 2 inventario, 3 mapa
    uint32_t banderas;              // METER_BTN_*: 20 el +, 80 el 1
    uint32_t dialogo;               // 1: hay una ventana de texto de las que se pasan con A
    uint32_t parada;                // 1: la escena lleva 10 s sin avanzar (escena.h)
    uint8_t rotulo[12];             // LytDoButtonRelated, por DoButton_e; 152 es nada
};
static_assert(sizeof(BiznagaJuego) == 32);

namespace bz {
// `ver(dir, n)` da memoria del juego o nulo. `este` es el dLytControlGame_c.
template <class Ver> void mirarJuego(Ver&& ver, uint32_t este, uint32_t tabla, uint32_t accion, uint32_t normal, BiznagaJuego& j) {
    auto lee = [&](uint32_t d) -> uint32_t { const uint8_t* p = (d >> 28 & ~1u) == 8 ? ver(d, 4) : nullptr; return p ? uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3] : 0; };
    constexpr uint8_t nada = 152;
    const uint32_t t = lee(tabla);
    for (uint32_t i = 0; i < 12; i++) {
        const uint32_t v = t ? lee(t + 4 + 4 * i) : nada;
        j.rotulo[i] = v < nada ? uint8_t(v) : nada;
    }
    // «Hablar», «abrir», «recoger»... llegan por el aviso junto a Link (dLytDobutton_c), y el
    // marcador los pone encima de los otros. El icono dice de qué botón son.
    if (const uint32_t a = accion ? lee(accion) : 0) {
        const uint32_t que = lee(a + 0x47C), icono = lee(a + 0x480);
        auto es = [&](std::initializer_list<uint32_t> l) { for (uint32_t x : l) if (x == icono) return true; return false; };
        if (que < 93) {
            if (es({0, 7, 11, 21, 26, 27, 28, 29, 31, 33, 34, 35, 39, 40})) j.rotulo[0] = uint8_t(que);
            if (es({8, 10, 30})) j.rotulo[2] = uint8_t(que);
            if (es({1, 2, 3, 4, 6, 12, 13, 14})) j.rotulo[5] = uint8_t(que);
            if (es({6, 9})) j.rotulo[6] = uint8_t(que);
        }
    }
    // Estados de dLytControlGame_c: Normal, cuatro del inventario y cuatro del mapa.
    const uint32_t e = normal ? lee(este + 0x9C) - normal : ~0u, n = e / 0x40;
    j.pantalla = e % 0x40 || n > 8 ? 0 : n == 0 ? 1 : n <= 4 ? 2 : 3;
    j.banderas = lee(este + 0xA8 + 0x13B50);
    // dLytMsgWindow_c va dentro: +728 es la ventana puesta (nula al cerrarse) y +72C..+744 las de
    // hablar, Link, Fay, letreros, piedras, objetos y escenas. Las demás son avisos que no esperan.
    const uint32_t v = este + 0x13C10, puesta = lee(v + 0x728);
    j.dialogo = 0;
    for (uint32_t i = 0; puesta && i < 7; i++) if (lee(v + 0x72C + 4 * i) == puesta) j.dialogo = 1;
    j.serie++;
}
}  // namespace bz
