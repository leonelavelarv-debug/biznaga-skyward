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
        if (a.orden != cual || !a.visto) a.orden = cual, a.desde = paso, a.acabo = false, a.nueva = letras(cual), avance = letras(cual) ? paso : avance;
        a.visto = paso;
        if (!a.pedido) return false;
        a.pedido = false;
        return !a.acabo;
    }
    void acabo(uint32_t este) {
        Actor& a = busca(este);
        if (!a.acabo && letras(a.orden)) avance = paso;
        a.acabo = true, a.visto = paso;
    }
    // Una vez por paso. `ver(dir, n)` da memoria del juego o nulo; `eventos`, EventManager::sInstance;
    // `lista`, fManager_c::m_executeManage (0 si no se sabe).
    template <class Ver> bool mira(Ver&& ver, uint32_t eventos, uint32_t lista, bool libre, FILE* f) {
        paso++;
        auto lee = [&](uint32_t d) { return leeU(ver, d); };
        const uint32_t e = lee(eventos), estado = e ? lee(e + 0x184) : 0;
        char n[33] = {};
        if (const uint8_t* p = estado ? ver(e + 0x94, 32) : nullptr) for (int i = 0; i < 32 && p[i] > 32 && p[i] < 127; i++) n[i] = char(p[i]);
        const bool activa = estado && estado != 7;
        if (strcmp(n, nombre)) {
            if (activa && renglones < 1500) renglones++, fprintf(f, "[escena] empieza «%s»\n", n);
            strcpy(nombre, n); inicio = avance = paso; dichos = 0;
        }
        if (activa) for (Actor& a : actores) if (a.nueva) {
            a.nueva = false;
            if (renglones < 1500) { renglones++; char o[5]; texto(a.orden, o); fprintf(f, "[escena] %s perfil=%d\n", o, perfil(ver, dueno(ver, a.este))); }
        }
        // En el menú de guardar el juego espera al jugador: no es una parada, y seguir lo cerraría.
        if (!activa || !libre || !strcmp(nombre, "Save")) { avance = paso; dichos = 0; return parada_ = false; }
        const uint32_t lleva = paso - avance;
        if (!lleva) dichos = 0;
        parada_ = lleva >= kParada;
        // «tktn» es girarse hacia Link antes de hablar y «talk», la charla. Los kikwis se quedan en
        // las dos (registro del 1 de enero, 2:11) y avisar por ellos basta para que todo siga. Girarse
        // no llega a 2 s; una charla sin texto en pantalla ni nadie que avance, tampoco a 10.
        uint32_t plazo = 0;
        for (const Actor& a : actores) if (falta(a)) { const uint32_t p = a.orden == 0x746B746E ? 4 : a.orden == 0x74616C6B ? 10 : 0; if (!p) { plazo = 0; break; } if (p > plazo) plazo = p; }
        if (!automatico) plazo = 0;
        const uint32_t desde = plazo ? (plazo - 1) * kPasosPorSegundo : kParada;
        // Tres veces: dos pasos seguidos y casi un segundo después. Lo que cambie es lo que sigue vivo.
        if (dichos < 3 && lleva >= desde + (dichos == 2 ? 25 : dichos) && informes < 12) informe(ver, e, estado, lista, lleva, f);
        if (plazo && lleva >= plazo * kPasosPorSegundo) { parada_ = true; sigue("se sigue solo", f); return false; }
        return parada_;
    }
    // Da por acabado lo que falta, la próxima vez que cada actor pregunte. Solo si está parada.
    int pide(FILE* f) { return parada_ ? sigue("el jugador pide seguir", f) : 0; }
    bool automatico = true;
private:
    int sigue(const char* por, FILE* f) {
        int n = 0;
        for (Actor& a : actores) if (falta(a)) a.pedido = true, n++;
        fprintf(f, "[escena] «%s»: %s; faltaban %d\n", nombre, por, n);
        avance = paso, dichos = 0, parada_ = false, espera = paso;
        return n;
    }
public:
    // Los que faltaban y ya ni preguntan: devuelve uno para avisar por él, o 0.
    template <class Ver> uint32_t callado(Ver&& ver) {
        if (!espera || paso - espera < 5) return 0;
        for (Actor& a : actores) if (a.pedido) { a.pedido = false; if (falta(a) && dueno(ver, a.este)) return a.este; }
        espera = 0;
        return 0;
    }
private:
    struct Actor { uint32_t este = 0, orden = 0, desde = 0, visto = 0; bool acabo = false, pedido = false, nueva = false; } actores[48];
    uint32_t paso = 1, avance = 0, inicio = 0, espera = 0;
    int dichos = 0, informes = 0, renglones = 0;
    bool parada_ = false;
    char nombre[33] = {};

    template <class Ver> static uint32_t leeU(Ver&& ver, uint32_t d) {
        const uint8_t* p = (d >> 28 & ~1u) == 8 && !(d & 3) ? ver(d, 4) : nullptr;
        return p ? uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3] : 0;
    }
    template <class Ver> static double leeF(Ver&& ver, uint32_t d) { const uint32_t u = leeU(ver, d); float v; memcpy(&v, &u, 4); return v; }
    // fBase_c vivo: ACTIVE en +A y tabla virtual en +60.
    template <class Ver> static bool esActor(Ver&& ver, uint32_t w) { const uint8_t* p = (w >> 28 & ~1u) == 8 && !(w & 3) ? ver(w, 0xCC) : nullptr; if (!p || p[10] > 1 || (p[8] << 8 | p[9]) > 0x300) return false;
        // La tabla no se lee: la de los que vienen en su propio REL (los kikwis) está por encima de
        // 0x81800000, fuera de lo que da `ver`. Basta con que apunte al ejecutable o a los REL.
        const uint32_t vt = leeU(ver, w + 0x60); return vt >= 0x80004000 && vt < 0x82800000 && !(vt & 3); }
    template <class Ver> static uint32_t dueno(Ver&& ver, uint32_t este) {
        const uint32_t w = leeU(ver, este + 0x10);   // siempre ahí; los que son del propio juego llevan cero
        return esActor(ver, w) ? w : 0;
    }
    template <class Ver> static int perfil(Ver&& ver, uint32_t a) { return a ? int(leeU(ver, a + 8) >> 16) : -1; }
    // Los que no están en la escena también preguntan, y reciben «????» (o basura).
    static bool letras(uint32_t v) { if (v == 0x3F3F3F3F) return false; for (int i = 0; i < 4; i++) if (const uint32_t c = v >> (8 * i) & 255; c < 32 || c > 126) return false; return true; }
    static void texto(uint32_t v, char* o) { for (int i = 0; i < 4; i++) o[i] = char(v >> (24 - 8 * i)); o[4] = 0; }
    bool enEscena(const Actor& a) const { return a.este && a.visto && a.visto >= inicio && letras(a.orden); }
    bool falta(const Actor& a) const { return enEscena(a) && !a.acabo; }
    template <class Ver> static void vuelca(Ver&& ver, const char* que, uint32_t d, uint32_t n, FILE* f) {
        for (uint32_t i = 0; i < n; i += 64) {
            fprintf(f, "[escena] =%s %08x+%03x", que, d, i);
            for (uint32_t k = 0; k < 64; k += 4) { const uint32_t v = leeU(ver, d + i + k); v ? fprintf(f, " %x", v) : fprintf(f, " ."); }
            fputc('\n', f);
        }
    }
    template <class Ver> void informe(Ver&& ver, uint32_t e, uint32_t estado, uint32_t lista, uint32_t lleva, FILE* f) {
        dichos++, informes++;
        fprintf(f, "[escena] «%s» lleva %u s sin avanzar: estado=%u marcas=%08x\n", nombre, lleva / kPasosPorSegundo, estado, leeU(ver, e + 0x188));
        uint32_t ver_[8]; int nv = 0;
        for (const Actor& a : actores) if (enEscena(a)) {
            char o[5]; texto(a.orden, o);
            const uint32_t q = dueno(ver, a.este);
            fprintf(f, "[escena]   %08x perfil=%d (%.0f %.0f %.0f) orden=%s hace %u pasos, %s%s\n", a.este, perfil(ver, q), q ? leeF(ver, q + 0xC0) : 0., q ? leeF(ver, q + 0xC4) : 0., q ? leeF(ver, q + 0xC8) : 0.,
                    o, paso - a.desde, a.acabo ? "acabada" : "SIN ACABAR", paso - a.visto >= 5 ? ", ya no pregunta" : "");
            if (!a.acabo) { vuelca(ver, "orden", a.este, 0x50, f); if (q && nv < 6) ver_[nv++] = q; }
        }
        vuelca(ver, "eventos", e, 0x1A0, f);
        const bool deFuera = nv > 0;   // ya se sabe quién es: los demás, solo el nombre
        // Quién más anda cerca de Link, esté o no en la escena.
        double lx = 0, lz = 0;
        for (int vuelta = 0; vuelta < 2; vuelta++) {
            int dicho = 0;
            uint32_t nodo = lista ? leeU(ver, lista) : 0;
            for (int i = 0; nodo && i < 1000; i++, nodo = leeU(ver, nodo + 4)) {
                const uint32_t q = leeU(ver, nodo + 8);
                if (!esActor(ver, q)) continue;
                const int p = perfil(ver, q);
                const double x = leeF(ver, q + 0xC0), z = leeF(ver, q + 0xC8);
                if (!vuelta) { if (p == 200) { lx = x, lz = z; break; } continue; }
                if ((x - lx) * (x - lx) + (z - lz) * (z - lz) > 1500. * 1500. || dicho++ >= 40) continue;
                fprintf(f, "[escena]   cerca: %08x perfil=%d (%.0f %.0f %.0f) datos=%08x\n", q, p, x, leeF(ver, q + 0xC4), z, leeU(ver, q + 4));
                const bool ya = [&] { for (int k = 0; k < nv; k++) if (ver_[k] == q) return true; return false; }();
                if (!ya && !deFuera && nv < 8 && ((p >= 233 && p <= 238) || p == 259 || p == 260)) ver_[nv++] = q;   // kikwis y Fay
            }
        }
        for (int k = 0; k < nv; k++) { char t[16]; snprintf(t, sizeof t, "actor%d", perfil(ver, ver_[k])); vuelca(ver, t, ver_[k], 0x1000, f); }
    }
    Actor& busca(uint32_t este) {
        Actor* viejo = &actores[0];
        for (Actor& a : actores) { if (a.este == este) return a; if (a.visto < viejo->visto) viejo = &a; }
        *viejo = {}; viejo->este = este;
        return *viejo;
    }
};
}  // namespace bz
