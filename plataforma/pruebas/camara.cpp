// La cámara libre sin el juego: orbita.h y camara.h con un Link, un cuarto y una cámara de
// seguimiento de mentira. Comprueba cuentas e integración simulada; que el juego de verdad
// pase por aquí solo lo dice launcher.log de la consola.
//   bash scripts/probar_camara.sh
#include <cstdarg>
#include <cstdio>
#include <vector>

#include "camara.h"
using namespace bz;
namespace bz { int dichos = 0; void registro(const char* f, ...) { dichos++; if (getenv("VER")) { va_list a; va_start(a, f); vprintf(f, a), puts(""); va_end(a); } } }
static int malos = 0, avisados = 0;
#define OK(x, ...) do { if (!(x)) { malos++; if (avisados++ < 30) printf("  FALLA línea %d: %s ", __LINE__, #x), printf(" " __VA_ARGS__), puts(""); } } while (0)
constexpr float kG = 57.29578f;

struct Caja { V3f a, b; };   // sólido
struct Mundo {
    V3f lo{-5000, 0, -5000}, hi{5000, 3000, 5000};   // el cuarto por dentro
    std::vector<Caja> solidos;
    V3f link; float mirando = 0;                     // hacia dónde anda
    // cámara de seguimiento: se pone detrás poco a poco
    float r = 400, sube = .26f, gira = 3.14159265f, lento = .06f;
    bool obedece = true, malo = false;
    int choques = 0, entregas = 0, empujes = 0;
    u8 mem[0x200]{};
    static constexpr u32 kCam = 0x80100000;
    Camara cam; PedidoOrbita q; bool persigue = true; bool puesta = false;
    Mundo() { mem[Camara::kTabla] = 0x80; q.apie = true; q.epoca = 1; }
    u8* ver(u32 d, u32) { return mem + (d - kCam); }
    bool cruza(V3f a, V3f b, V3f& donde) {
        choques++;
        float t = 1; const V3f d = b - a;
        auto plano = [&](float o, float v, float m) { if (std::fabs(v) > 1e-6f) { const float k = (m - o) / v; if (k >= 0 && k < t) t = k; } };
        plano(a.x, d.x, d.x > 0 ? hi.x : lo.x), plano(a.y, d.y, d.y > 0 ? hi.y : lo.y), plano(a.z, d.z, d.z > 0 ? hi.z : lo.z);
        for (auto& s : solidos) {
            float e = 0, f = 1; bool no = false;
            auto eje = [&](float o, float v, float l, float h) { if (std::fabs(v) < 1e-6f) { no |= o < l || o > h; return; } float p = (l - o) / v, r = (h - o) / v; if (p > r) std::swap(p, r); e = std::max(e, p), f = std::min(f, r); };
            eje(a.x, d.x, s.a.x, s.b.x), eje(a.y, d.y, s.a.y, s.b.y), eje(a.z, d.z, s.a.z, s.b.z);
            if (!no && e <= f && e < t) t = e;
        }
        if (t >= 1) return false;
        donde = a + d * t;
        return true;
    }
    V3f aparta(V3f p, V3f, float radio) {
        empujes++;
        return {std::clamp(p.x, lo.x + radio, hi.x - radio), std::clamp(p.y, lo.y + radio, hi.y - radio), std::clamp(p.z, lo.z + radio, hi.z - radio)};
    }
    void entrega(u32, const VistaJuego& v) { entregas++; if (!obedece) return; const Polar p = Polar::de(v.pos - v.mira); r = std::max(p.r, 1.f), sube = p.sube, gira = p.gira; }
    // Un paso del juego: su execute() y después el nuestro.
    VistaJuego paso(float ms, int veces = 1) {
        q.ms += ms;
        VistaJuego v;
        for (int i = 0; i < veces; i++) {
            if (i == 0) gira += vuelta(mirando + 3.14159265f - gira) * lento, r += (400 - r) * .1f, sube += (.26f - sube) * .1f;
            v.mira = link + V3f{0, 120, 0};
            V3f h; v.pos = v.mira + Polar{r, sube, gira}.punto();
            if (cruza(v.mira, v.pos, h)) v.pos = h;
            v.campo = 60;
            u8* p = mem + 8;
            for (float f : {v.pos.x, v.pos.y, v.pos.z, v.mira.x, v.mira.y, v.mira.z, malo ? NAN : v.campo, v.ladeo}) Camara::escribe(p, f), p += 4;
            cam.paso(*this, kCam, q, persigue);
            v = Camara::vista(mem);
        }
        return v;
    }
    bool dentro(V3f p) const {
        if (p.x < lo.x - 1 || p.x > hi.x + 1 || p.y < lo.y - 1 || p.y > hi.y + 1 || p.z < lo.z - 1 || p.z > hi.z + 1) return false;
        for (auto& s : solidos) if (p.x > s.a.x && p.x < s.b.x && p.y > s.a.y && p.y < s.b.y && p.z > s.a.z && p.z < s.b.z) return false;
        return true;
    }
    void quieta(int n = 60) { for (int i = 0; i < n; i++) paso(33); }
    void suelta() { q.gira = q.fija = q.pausa = false, q.x = q.y = 0; }
};
static float azimut(const VistaJuego& v) { return Polar::de(v.pos - v.mira).gira; }
static float altura(const VistaJuego& v) { return Polar::de(v.pos - v.mira).sube; }
static float lejos(const VistaJuego& a, const VistaJuego& b) { return std::max(std::fabs(vuelta(azimut(a) - azimut(b))), std::fabs(altura(a) - altura(b))) * kG; }
static void parte(const char* t) { static int antes = 0; static bool una = false; if (una) puts(malos == antes ? "bien" : "MAL"); antes = malos, una = t; if (t) printf("%-62s", t); }

int main() {
    parte("cuentas: polares, vuelta y signos");
    for (float g = -9; g < 9; g += .37f) for (float s = -1.2f; s < 1.3f; s += .2f) { const Polar p = Polar::de(Polar{321, s, g}.punto()); OK(std::fabs(p.r - 321) < .01f && std::fabs(p.sube - s) < 1e-4f && std::fabs(vuelta(p.gira - g)) < 1e-4f); }
    {
        Mundo m; m.quieta(); const VistaJuego a = m.paso(33); m.q.gira = true, m.q.x = 1; VistaJuego b; for (int i = 0; i < 6; i++) b = m.paso(33);
        const V3f f = a.mira - a.pos, g = b.mira - b.pos, der{-f.z, 0, f.x}; OK(g.x * der.x + g.z * der.z > 0);   // el stick a la derecha mira a la derecha
        m.q.x = 0, m.q.y = 1; const VistaJuego c = m.paso(33); VistaJuego d; for (int i = 0; i < 6; i++) d = m.paso(33); OK((d.mira - d.pos).y > (c.mira - c.pos).y);   // arriba mira arriba
        Mundo n; n.cam.o.aj.invX = -1; n.quieta(); n.q.gira = true, n.q.x = 1; for (int i = 0; i < 6; i++) b = n.paso(33); const V3f h = b.mira - b.pos; OK(h.x * der.x + h.z * der.z < 0);
    }
    parte("al apretar L1 no salta, ni con el stick quieto se mueve");
    { Mundo m; m.quieta(); const VistaJuego a = m.paso(33); m.q.gira = true; for (int i = 0; i < 90; i++) { const VistaJuego b = m.paso(33); OK((b.pos - a.pos).largo() < 1); } m.q.x = .17f; const VistaJuego c = m.paso(33); OK((c.pos - a.pos).largo() < 1); OK(c.campo == 60 && c.ladeo == 0); }
    parte("vueltas completas, sin cortes y a la misma distancia");
    {
        Mundo m; m.quieta(); m.q.gira = true; for (float s : {1.f, -1.f}) { m.q.x = s; float total = 0; VistaJuego a = m.paso(33); for (int i = 0; i < 400; i++) { const VistaJuego b = m.paso(33); const float d = vuelta(azimut(b) - azimut(a)); OK(std::fabs(d) < 2.95f * .033f + .01f); OK(std::fabs((b.pos - b.mira).largo() - 400) < 2); total += d; a = b; } OK(total * -s > 6.283f * 5, "(%.0f grados)", total * kG); }
    }
    parte("mismo giro con pasos de 16 a 100 ms, y con pasos desiguales");
    {
        auto gira = [](std::vector<float> pasos, float tot) { Mundo m; m.quieta(); m.q.gira = true, m.q.x = .6f; float t = 0, sum = 0; VistaJuego a = m.paso(33); size_t i = 0; while (t < tot) { const float d = std::min(pasos[i++ % pasos.size()], tot - t); const VistaJuego b = m.paso(d); sum += vuelta(azimut(b) - azimut(a)), a = b, t += d; } return sum; };
        const float ref = gira({1}, 1500);
        for (auto& p : std::vector<std::vector<float>>{{16}, {33}, {50}, {67}, {100}, {16, 100, 33}, {90, 10}, {50, 50, 17, 80}}) OK(std::fabs(gira(p, 1500) / ref - 1) < .04f, "(%.3f)", gira(p, 1500) / ref);
    }
    parte("dos execute() en el mismo instante no giran el doble");
    { Mundo a, b; for (Mundo* m : {&a, &b}) m->quieta(), m->q.gira = true, m->q.x = 1; VistaJuego u, w; for (int i = 0; i < 20; i++) u = a.paso(33, 1), w = b.paso(33, 2); OK(lejos(u, w) < .01f); }
    parte("la inclinación tiene límite y no invierte los ejes");
    for (float s : {1.f, -1.f}) { Mundo m; m.lo.y = -5000; m.quieta(); m.q.gira = true, m.q.y = s; VistaJuego v; for (int i = 0; i < 200; i++) { v = m.paso(33); OK(altura(v) > -.43f && altura(v) < 1.21f); } OK(s > 0 ? altura(v) < -.40f : altura(v) > 1.18f); m.q.y = 0, m.q.x = 1; const float g = azimut(v); v = m.paso(33); v = m.paso(33); OK(vuelta(azimut(v) - g) < 0); }
    parte("pausas de 250 ms y de 5 s con L1 y el stick puestos");
    for (float p : {250.f, 5000.f}) { Mundo m; m.quieta(); m.q.gira = true, m.q.x = 1; for (int i = 0; i < 20; i++) m.paso(33); const VistaJuego a = m.paso(33), b = m.paso(p); OK(lejos(a, b) < 2.95f * .1f * kG); if (p > 500) OK(lejos(a, b) < .5f); const VistaJuego c = m.paso(33); OK(lejos(b, c) < 7); }
    parte("con un menú encima la órbita espera, no se pierde");
    { Mundo m; m.quieta(); m.q.gira = true, m.q.x = 1; for (int i = 0; i < 25; i++) m.paso(33); m.q.x = 0; m.quieta(12); const VistaJuego a = m.paso(33); m.q.apie = false, m.q.gira = false, m.q.pausa = true, m.q.x = 1; VistaJuego b; for (int i = 0; i < 40; i++) b = m.paso(33); OK(lejos(a, b) < .5f); m.q.apie = true, m.q.pausa = false, m.q.gira = true, m.q.x = 0; OK(lejos(a, m.paso(33)) < .5f && !m.entregas); }
    parte("al soltar L1: el juego sigue desde esa vista");
    { Mundo m; m.quieta(); m.lento = 0; m.q.gira = true, m.q.x = 1; for (int i = 0; i < 30; i++) m.paso(33); m.q.x = 0; m.quieta(12); const VistaJuego a = m.paso(33); m.suelta(); for (int i = 0; i < 40; i++) OK(std::fabs(vuelta(azimut(m.paso(33)) - azimut(a))) * kG < 1); OK(m.entregas == 1); OK((Camara::vista(m.mem).pos - a.pos).largo() < 90); OK((be32(m.mem + 0x58) & 0x4001) == 0x4001); }
    parte("...y si el juego no hiciera caso, vuelve sin saltos");
    for (int giro : {10, 30, 55}) { Mundo m; m.obedece = false; m.quieta(); m.q.gira = true, m.q.x = 1; for (int i = 0; i < giro; i++) m.paso(33); VistaJuego a = m.paso(33); m.suelta(); const float total = std::fabs(vuelta(azimut(a) - (3.14159265f))) * kG; float peor = 0; for (int i = 0; i < 40; i++) { const VistaJuego b = m.paso(33); peor = std::max(peor, lejos(a, b)); OK((b.pos - b.mira).largo() > 300); a = b; } OK(peor < total * .16f + 6, "(peor paso %.0f de %.0f)", peor, total); OK(m.cam.o.estado == Orbita::Juego && std::fabs(vuelta(azimut(a) - 3.14159265f)) < .02f); }
    parte("L2 manda: de L1 a L2 y con las dos a la vez");
    { Mundo m; m.quieta(); m.q.gira = true, m.q.x = 1; for (int i = 0; i < 20; i++) m.paso(33); m.q.gira = false, m.q.fija = true; VistaJuego a = m.paso(33); for (int i = 0; i < 12; i++) { const VistaJuego b = m.paso(33); OK(lejos(a, b) < 60); a = b; } OK(m.cam.o.estado == Orbita::Juego && !m.entregas); m.q.gira = true, m.q.x = 1; const VistaJuego b = m.paso(33), c = m.paso(33); OK(lejos(b, c) < 1); }
    parte("caminar y girar a la vez");
    { Mundo m; m.quieta(); m.q.gira = true, m.q.x = 1; VistaJuego a = m.paso(33); float t = 0; for (int i = 0; i < 200; i++) { m.mirando = azimut(a) + 3.14159265f; m.link = m.link + V3f{std::sin(m.mirando), 0, std::cos(m.mirando)} * 14; const VistaJuego b = m.paso(33); OK(std::fabs((b.pos - b.mira).largo() - 400) < 3); t += vuelta(azimut(b) - azimut(a)); a = b; } OK(t < -12); }
    parte("pared, rincón, pasillo, techo y puerta: nunca al otro lado");
    for (int sala = 0; sala < 5; sala++) {
        Mundo m;
        if (sala == 0) m.hi.z = 60;
        if (sala == 1) m.hi.z = 60, m.hi.x = 60;
        if (sala == 2) m.hi.z = 9000, m.lo.x = -90, m.hi.x = 90, m.hi.y = 260;
        if (sala == 3) m.hi.y = 170;
        if (sala == 4) m.solidos = {{{-4000, 0, 150}, {-70, 3000, 190}}, {{70, 0, 150}, {4000, 3000, 190}}};
        m.quieta(); m.q.gira = true; VistaJuego a = m.paso(33); float minimo = 1e9f;
        for (int i = 0; i < 900; i++) {
            m.q.x = i < 450 ? 1 : -1, m.q.y = .8f * std::sin(i * .07f);
            if (sala == 2) m.link.z += 8, m.mirando = 0;
            if (sala == 4) m.link.z = 300 * std::sin(i * .01f);
            const VistaJuego b = m.paso(i % 50 == 7 ? 250 : 33); const float r = (b.pos - b.mira).largo();
            OK(m.dentro(b.pos), "(sala %d: %.0f %.0f %.0f)", sala, b.pos.x, b.pos.y, b.pos.z); OK(r > 24 && r < 402); minimo = std::min(minimo, r);
            V3f h; OK(!m.cruza(b.mira, b.pos, h) || (h - b.pos).largo() < 2);
            a = b;
        }
        OK(minimo < 200); m.suelta(); for (int i = 0; i < 40; i++) OK(m.dentro(m.paso(33).pos));
    }
    parte("al despejarse se aparta poco a poco");
    { Mundo m; m.quieta(); m.hi.x = 80; m.lento = 0; m.q.gira = true, m.q.x = -1; VistaJuego a; for (int i = 0; i < 400; i++) { a = m.paso(33); if ((a.pos - a.mira).largo() < 110) break; } const float r0 = (a.pos - a.mira).largo(); OK(r0 < 110); m.q.x = 0; m.quieta(8); a = m.paso(33); m.hi.x = 5000; float r = (a.pos - a.mira).largo(); for (int i = 0; i < 60; i++) { const float s = (m.paso(33).pos - a.mira).largo(); OK(s >= r - .5f && s - r < 60); r = s; } OK(r > 395); }
    parte("cede: cámara fija, otro modo, escena; y no toca nada parada");
    {
        Mundo m; m.quieta(); m.q.gira = true, m.q.x = 1; for (int i = 0; i < 20; i++) m.paso(33); m.persigue = false; m.quieta(12); const int c = m.entregas; const VistaJuego a = m.paso(33); m.cam.o.estado == Orbita::Juego ? void() : void(malos++); OK(c == 0); OK(std::fabs(vuelta(azimut(a) - m.gira)) < .01f);
        Mundo n; n.quieta(); const int antes = n.empujes; for (int i = 0; i < 50; i++) n.paso(33); OK(n.empujes == antes);                       // sin L1 ni una consulta de paredes de más
        u8 copia[0x200]; n.q.apie = false, n.q.gira = true, n.q.x = 1; memcpy(copia, n.mem, sizeof copia); n.lento = 0; n.paso(33); OK(!memcmp(copia + 0x28, n.mem + 0x28, 0x1d0));
    }
    parte("otra sala, otro Link o el mando perdido: empieza de nuevo");
    { Mundo m; m.quieta(); m.q.gira = true, m.q.x = 1; for (int i = 0; i < 20; i++) m.paso(33); m.q.epoca++; m.q.x = 0; const VistaJuego a = m.paso(33); OK(std::fabs(vuelta(azimut(a) - m.gira)) < .02f); m.q.x = 1; for (int i = 0; i < 20; i++) m.paso(33); m.link = {4000, 0, 4000}; m.q.x = 0; const VistaJuego b = m.paso(33); OK(std::fabs(vuelta(azimut(b) - m.gira)) < .02f); }
    parte("valores que no son números: no se toca la vista");
    { Mundo m; m.quieta(); m.q.gira = true, m.q.x = 1; for (int i = 0; i < 10; i++) m.paso(33); m.malo = true; m.paso(33); OK(m.cam.o.estado == Orbita::Juego); m.malo = false; for (int i = 0; i < 20; i++) OK(m.paso(33).sana()); m.link = {NAN, 0, 0}; m.paso(33); m.link = {}; OK(m.paso(33).sana()); }
    parte("el registro no se llena");
    { dichos = 0; Mundo m; m.quieta(); for (int k = 0; k < 500; k++) { m.q.gira = k & 1, m.q.x = 1; for (int i = 0; i < 20; i++) m.paso(33); } OK(dichos < 70, "(%d)", dichos); }
    parte(nullptr);
    puts(malos ? "FALLOS" : "TODO BIEN");
    return malos != 0;
}
