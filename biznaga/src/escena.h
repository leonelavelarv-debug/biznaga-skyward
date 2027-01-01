// Vigilante de escenas. En una escena cada actor recibe órdenes de cuatro letras
// (ActorEventRelated::getCurrentEventCommand) y avisa al acabar la suya (advanceNext). Si uno no
// avisa, el juego sigue dibujando pero la escena no avanza nunca. Aquí se lleva la cuenta de
// quién falta: sale en launcher.log como `[escena]`, y el jugador puede darla por acabada.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace bz {
class Escena {
public:
    static constexpr uint32_t kPasosPorSegundo = 30, kParada = 10 * kPasosPorSegundo;
    // Después de preguntar el juego su orden. Devuelve si hay que darla por acabada.
    bool orden(uint32_t este, uint32_t cual) {
        Actor& a = busca(este);
        if (a.orden != cual || !a.visto) a.orden = cual, a.desde = paso, a.acabo = false, avance = paso;
        a.visto = paso;
        if (!a.pedido) return false;
        a.pedido = false;
        return !a.acabo;
    }
    void acabo(uint32_t este) {
        Actor& a = busca(este);
        if (!a.acabo) avance = paso;
        a.acabo = true, a.visto = paso;
    }
    // Una vez por paso. `ver(dir, n)` da memoria del juego o nulo; `eventos`, EventManager::sInstance.
    template <class Ver> bool mira(Ver&& ver, uint32_t eventos, bool libre, FILE* f) {
        paso++;
        auto lee = [&](uint32_t d) -> uint32_t { const uint8_t* p = (d >> 28 & ~1u) == 8 && !(d & 3) ? ver(d, 4) : nullptr; return p ? uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3] : 0; };
        const uint32_t e = lee(eventos), estado = e ? lee(e + 0x184) : 0;
        char n[33] = {};
        if (const uint8_t* p = estado ? ver(e + 0x94, 32) : nullptr) for (int i = 0; i < 32 && p[i] > 32 && p[i] < 127; i++) n[i] = char(p[i]);
        if (!estado || estado == 7 || !libre || strcmp(n, nombre)) { strcpy(nombre, n); avance = paso; dichos = 0; return parada_ = false; }
        const uint32_t lleva = paso - avance;
        if (!lleva) dichos = 0;
        parada_ = lleva >= kParada;
        if (dichos < 2 && lleva >= (dichos ? 4 * kParada : kParada) && lineas < 400) {
            dichos++;
            fprintf(f, "[escena] «%s» lleva %u s sin avanzar: estado=%u marcas=%08x\n", n, lleva / kPasosPorSegundo, estado, lee(e + 0x188));
            for (const Actor& a : actores) if (falta(a) || (enEscena(a) && a.acabo)) {
                char o[5] = {}; for (int i = 0; i < 4; i++) { const char c = char(a.orden >> (24 - 8 * i)); o[i] = c >= 32 && c < 127 ? c : '.'; }
                uint32_t quien = 0;
                for (uint32_t i = 0; i < 0x50 && !quien; i += 4) { const uint32_t w = lee(a.este + i); const uint8_t* p = (w >> 28 & ~1u) == 8 && !(w & 3) ? ver(w, 0xCC) : nullptr; if (p && p[10] == 1 && lee(lee(w + 0x60))) quien = w; }
                auto num = [&](uint32_t d) { const uint32_t u = lee(d); float v; memcpy(&v, &u, 4); return double(v); };
                fprintf(f, "[escena]   %08x perfil=%d (%.0f %.0f %.0f) orden=%s hace %u pasos, %s\n", a.este, quien ? int(lee(quien + 8) >> 16) : -1,
                        quien ? num(quien + 0xC0) : 0., quien ? num(quien + 0xC4) : 0., quien ? num(quien + 0xC8) : 0., o, paso - a.desde, a.acabo ? "acabada" : "SIN ACABAR");
                lineas++;
            }
        }
        return parada_;
    }
    // Da por acabado lo que falta, la próxima vez que cada actor pregunte. Solo si está parada.
    int pide(FILE* f) {
        if (!parada_) return 0;
        int n = 0;
        for (Actor& a : actores) if (falta(a)) a.pedido = true, n++;
        fprintf(f, "[escena] «%s»: el jugador pide seguir; faltaban %d\n", nombre, n);
        avance = paso, dichos = 0, parada_ = false;
        return n;
    }
private:
    struct Actor { uint32_t este = 0, orden = 0, desde = 0, visto = 0; bool acabo = false, pedido = false; } actores[48];
    uint32_t paso = 1, avance = 0;
    int dichos = 0, lineas = 0;
    bool parada_ = false;
    char nombre[33] = {};
    // Los que no están en la escena también preguntan, y reciben algo que no son cuatro letras.
    bool enEscena(const Actor& a) const {
        if (!a.este || paso - a.visto >= 5) return false;
        for (int i = 0; i < 4; i++) if (const uint32_t c = a.orden >> (8 * i) & 255; c < 32 || c > 126) return false;
        return true;
    }
    bool falta(const Actor& a) const { return enEscena(a) && !a.acabo; }
    Actor& busca(uint32_t este) {
        Actor* viejo = &actores[0];
        for (Actor& a : actores) { if (a.este == este) return a; if (a.visto < viejo->visto) viejo = &a; }
        *viejo = {}; viejo->este = este;
        return *viejo;
    }
};
}  // namespace bz
