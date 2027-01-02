// Las sombras y los mapas de luz, en imágenes alternas.
//
// En cada imagen el juego dibuja la silueta de Link y de quien esté cerca, pieza por pieza, en una textura aparte
// (unos 84 dibujos y dos copias; mShadow_c::drawAllShadows), y luego una docena de mapas de luz de 32 x 32, cada uno
// en su pase (LightTextureManager::drawAndCaptureTexture). Esas texturas siguen en la GPU de una imagen a otra, así
// que en una se rehacen las sombras y en la siguiente las luces.
//
// La sombra no se queda atrás: su sitio, su tamaño y de dónde viene se calculan siempre. Solo la postura del contorno
// es la de la imagen anterior.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace bz {
struct Alterno {
    using u8 = uint8_t;
    using u32 = uint32_t;
    u32 cada = 2;       // 1: en todas, como el juego
    u32 imagen = 0;     // la que se está mandando
    u32 perdidas = 0;   // copias que la capa gráfica ha olvidado; si cambia, se rehace todo
    u32 sombrasHechas = 0, sombrasIguales = 0, lucesHechas = 0, lucesIguales = 0;

    // ---- Sombras. Datos de mShadow_c: +44 primera, +4E dónde va el enlace, +54 las texturas. De cada hija: +10 de
    // quién es, +18 su textura (GXTexObj), +159 cuántas piezas, +15A en qué color de la textura está.
    struct Hija {
        u32 duenio;
        u8 piezas, color, tex[32];
    };
    std::vector<Hija> guardadas;
    u32 sombrasDe = 0, sombrasEn = 0, sombrasImagen = 0, sombrasPerdidas = 0;

    template <class Ver> static u32 lee(Ver&& ver, u32 d) {
        const u8* p = (d >> 28 & ~1u) == 8 && !(d & 3) ? ver(d, 4) : nullptr;
        return p ? u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3] : 0;
    }
    // ver(dirección, bytes) -> memoria del juego, o nulo. hacer(): la función del juego. sobra: esta imagen se tira.
    template <class Ver, class Hacer> void sombras(Ver&& ver, u32 este, bool sobra, Hacer&& hacer) {
        std::vector<u8*>& h = hijas;
        h.clear();
        bool vale = cada > 1 && !sobra && (lee(ver, este + 0x4C) & 0xFFFF) == 0;
        int vistas = 0;
        for (u32 d = vale ? lee(ver, este + 0x44) : 0; d; d = lee(ver, d + 4)) {
            u8* p = (d >> 28 & ~1u) == 8 && !(d & 3) ? const_cast<u8*>(ver(d, 0x15C)) : nullptr;
            if (!p || ++vistas > 64) {
                vale = false;
                break;
            }
            if (p[0x159]) h.push_back(p);
        }
        if (!vale) {
            guardadas.clear();
            return hacer();
        }
        const u32 en = lee(ver, este + 0x54);
        bool igual = !h.empty() && sombrasDe == este && sombrasEn == en && sombrasPerdidas == perdidas && imagen - sombrasImagen < cada;
        for (size_t k = 0; igual && k < h.size(); k++) igual = busca(h[k]) != nullptr;
        if (!igual) {
            hacer();
            guardadas.clear();
            if (h.empty()) return;
            for (const u8* p : h) guardadas.push_back(copia(p));
            sombrasDe = este, sombrasEn = en, sombrasPerdidas = perdidas, sombrasImagen = imagen, sombrasHechas++;
            return;
        }
        // Sin piezas, la función coloca cada sombra y no dibuja nada.
        for (size_t k = 0; k < h.size(); k++) piezas[k] = h[k][0x159], h[k][0x159] = 0;
        hacer();
        for (size_t k = 0; k < h.size(); k++) {
            u8* p = h[k];
            p[0x159] = piezas[k];
            const Hija* g = busca(p);
            p[0x15A] = g->color;
            memcpy(p + 0x18, g->tex, 32);
        }
        sombrasIguales++;
    }

    // ---- Mapas de luz. De LightTextureManager: +4 opciones, +6 cuántos, +8 cuáles. Dice si hay que hacerlos.
    struct Luces {
        u32 este = 0, cuantos = 0, cuales = 0, imagen = 0, perdidas = 0;
    };
    Luces luz[4];
    u32 turnoLuz = 0;
    template <class Ver> bool luces(Ver&& ver, u32 este, bool sobra) {
        Luces a{este, lee(ver, este + 4), lee(ver, este + 8), imagen, perdidas};
        Luces* g = nullptr;
        for (Luces& x : luz)
            if (x.este == este) g = &x;
        if (cada < 2 || sobra) {
            if (g) *g = {};
            return true;
        }
        if (g && a.cuantos == g->cuantos && a.cuales == g->cuales && perdidas == g->perdidas && imagen - g->imagen < cada) return lucesIguales++, false;
        if (!g) g = &luz[turnoLuz++ % 4];
        // Si les ha tocado en la misma imagen que a las sombras, la próxima vez una antes.
        if (!guardadas.empty() && sombrasImagen == imagen) a.imagen--;
        *g = a, lucesHechas++;
        return true;
    }

private:
    std::vector<uint8_t*> hijas;
    u8 piezas[64] = {};
    const Hija* busca(const u8* p) const {
        for (const Hija& g : guardadas)
            if (!memcmp(&g.duenio, p + 0x10, 4) && g.piezas == p[0x159]) return &g;
        return nullptr;
    }
    static Hija copia(const u8* p) {
        Hija g;
        memcpy(&g.duenio, p + 0x10, 4);
        g.piezas = p[0x159], g.color = p[0x15A];
        memcpy(g.tex, p + 0x18, 32);
        return g;
    }
};
}  // namespace bz
