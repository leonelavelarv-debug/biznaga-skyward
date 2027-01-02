// Lo que Biznaga hace en lugar del juego: matrices y salto de dibujo.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <cmath>

#include "cordura.h"
#include "gx.h"
#include "mapa.h"
#include "matrices.h"
#include "alterno.h"
#include "salto.h"
using namespace bz;

static int fallos = 0;
#define VER(c, ...) \
    do { if (!(c)) fallos++, printf("  FALLA %d %s  ", __LINE__, #c), printf(__VA_ARGS__), puts(""); } while (0)

static void matrices() {
    puts("PSMTXConcat");
    srand(7);
    for (int n = 0; n < 20000; n++) {
        float a[12], b[12];
        double q[12];
        u8 m[3][48];
        auto pon = [](u8* p, const float* f) {
            for (int i = 0; i < 12; i++) {
                const u32 v = __builtin_bswap32(comoU32(f[i]));
                memcpy(p + 4 * i, &v, 4);
            }
        };
        for (float& f : a) f = float(rand() % 20001 - 10000) / 977.f;
        for (float& f : b) f = float(rand() % 20001 - 10000) / 1301.f;
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 4; j++) {
                q[4 * i + j] = j == 3 ? a[4 * i + 3] : 0;
                for (int k = 0; k < 3; k++) q[4 * i + j] += double(a[4 * i + k]) * b[4 * k + j];
            }
        pon(m[0], a), pon(m[1], b);
        // El destino puede ser cualquiera de las dos entradas.
        u8* d = m[n % 3];
        multiplicarMatrices(m[0], m[1], d);
        for (int i = 0; i < 12; i++) {
            u32 v;
            memcpy(&v, d + 4 * i, 4);
            const double r = comoFloat(__builtin_bswap32(v));
            if (std::fabs(r - q[i]) > 1e-3) {
                VER(false, "n %d i %d: %g quería %g", n, i, r, q[i]);
                return;
            }
        }
    }
}

// El hilo del juego, simulado: manda la imagen anterior, decide, mueve, y espera a que hayan
// pasado dos refrescos desde que arrancó. Si llega tarde no espera, y el refresco que pierde no
// lo recupera. `tropiezo`: un atasco de esos ms en el segundo 2.
struct Marca { double pasos, imagenes; int seguidas; };
static Marca simular(double mover, double imagen, bool activo, double tropiezo = 0) {
    constexpr double refresco = 16.666;
    Salto s;
    double t = 0, parado = 0;
    long ultimo = 0;
    int pasos = 0, imagenes = 0, racha = 0, peor = 0;
    bool hay = false;  // el paso anterior dejó una imagen por mandar
    while (t < 20000) {
        const double dibujo = hay ? imagen : 0;
        const bool sobra = s.decidir(t + dibujo, activo, dibujo, 0, parado);
        hay = !sobra;
        double fin = t + dibujo + mover + (pasos % 7) * .3;
        if (tropiezo && t > 2000) fin += tropiezo, tropiezo = 0;
        const long k = long(fin / refresco);
        if (k - ultimo >= 2) ultimo = k, parado = 0, t = fin;
        else ultimo += 2, parado = ultimo * refresco - fin, t = ultimo * refresco;
        pasos++, imagenes += !sobra;
        racha = sobra ? racha + 1 : 0, peor = racha > peor ? racha : peor;
    }
    return {pasos / 20., imagenes / 20., peor};
}
static void salto() {
    puts("salto de dibujo");
    for (const auto& c : {std::pair{10., 15.}, {20., 20.}, {25., 25.}, {35., 38.}, {60., 60.}}) {
        const Marca no = simular(c.first, c.second, false), si = simular(c.first, c.second, true);
        printf("  mover %.0f ms, imagen %.0f ms: de %.1f pasos/s a %.1f, con %.1f imágenes/s\n", c.first, c.second, no.pasos, si.pasos, si.imagenes);
        VER(no.pasos == no.imagenes, "apagado no salta");
        VER(si.pasos >= no.pasos - .1, "nunca va más lento");
        VER(si.seguidas <= 1, "nunca dos seguidas");
    }
    const Marca bien = simular(10, 15, true);
    VER(bien.pasos == bien.imagenes, "si llega a 30 no salta: %.1f de %.1f", bien.imagenes, bien.pasos);
    // Lo medido en la consola: con imagen no llega por poco, sin ella le sobra. Hay que saltar
    // unas pocas, no una de cada dos.
    const Marca justo = simular(23.5, 12.5, true);
    VER(justo.pasos > 29.8 && justo.imagenes > 20, "justo: %.1f pasos y %.1f imágenes", justo.pasos, justo.imagenes);
    // Aunque la imagen cueste mucho, si saltando una de cada dos se llega, se llega a 30 pasos.
    for (const auto& c : {std::pair{20., 20.}, {24., 14.}, {22., 20.}}) {
        const Marca m = simular(c.first, c.second, true);
        VER(m.pasos > 29.7, "mover %.0f, imagen %.0f: %.1f pasos", c.first, c.second, m.pasos);
    }
    // Un atasco no deja el salto encendido (en la 0.1.5 duraba minuto y medio).
    for (double ms : {20., 60., 90., 250.}) {
        const Marca tras = simular(18, 10.3, true, ms);
        VER(tras.pasos - tras.imagenes < .2, "tras un atasco de %.0f ms: %.1f imágenes de %.1f", ms, tras.imagenes, tras.pasos);
    }
    // El vaivén de dibujar un paso sí y otro no, sin atraso, no es atraso.
    {
        Salto v;
        int k = 0;
        for (int i = 0; i < 200; i++) k += v.decidir(i * 1000 / 29.97 + (i % 2 ? 11.7 : 0), true, i % 2 ? 11.7 : 0);
        VER(k == 0, "el vaivén saltó %d", k);
    }
    // Con la cola de la GPU llena salta, pero nunca dos seguidas.
    {
        Salto v;
        int k = 0;
        for (int i = 0; i < 100; i++) k += v.decidir(i * 1000 / 29.97, true, 0, 3);
        VER(k == 50, "con la cola llena saltó %d de 100", k);
    }
    // Hilo de dibujo lento (46 ms): no se hacen imágenes que acabarían tiradas.
    {
        Salto v;
        double pinta = 0, media = 46, espera = -1;  // hasta cuándo pinta; la que espera
        int hechas = 0, vistas = 0, tiradas = 0;
        bool hay = false;
        for (int i = 0; i < 600; i++) {
            double t = i * 1000 / 29.97;
            auto avanza = [&](double a) { if (espera >= 0 && pinta <= a) pinta = (pinta > espera ? pinta : espera) + media, espera = -1, vistas++; };
            if (hay) {
                avanza(t += 9), hechas++;
                if (pinta <= t) pinta = t + media, vistas++;
                else tiradas += espera >= 0, espera = t;
            }
            avanza(t);
            hay = !v.decidir(t, true, hay ? 9 : 0, 1, 5, (pinta > t ? pinta - t : 0) + (espera >= 0 ? media : 0));
        }
        VER(!tiradas && vistas > 410, "46 ms: %d hechas, %d vistas, %d tiradas en 20 s", hechas, vistas, tiradas);
    }
    // Una carga larga no provoca saltos después.
    Salto s;
    double t = 0;
    int n = 0;
    s.decidir(t, true), s.decidir(t += 5000, true);
    for (int i = 0; i < 60; i++) n += s.decidir(t += 33.4, true);
    VER(n == 0, "tras una carga saltó %d", n);
}
// Link de mentira en la memoria del juego: un NaN no pasa al paso siguiente.
static void cordura() {
    puts("valores que no son números");
    static std::vector<u8> m(24u << 20);
    const Memoria antes = memoria;
    memoria = {}, memoria.mem1 = m.data(), memoria.tam1 = u32(m.size());
    auto pon = [&](u32 d, u32 v) { v = __builtin_bswap32(v), memcpy(&m[d - 0x80000000u], &v, 4); };
    auto lee = [&](u32 d) { u32 v; return memcpy(&v, &m[d - 0x80000000u], 4), __builtin_bswap32(v); };
    const u32 P = 0x8057578C, L = 0x80B7652C, A = 0x80C00000, W = 0x80C01000, NAN_ = 0x7FC00000;
    VER(!sanarLink(P), "sin Link");
    pon(P, L), pon(L + 8, 0x00C80100);
    for (u32 i = 0x100; i < 0x4500; i += 4) if (i != 0x36C) pon(L + i, comoU32(float(i)));
    for (u32 o = 0; o < 6; o++) pon(L + 0x728 + 0x38 * o + 4, A + 0x100 * o), pon(A + 0x100 * o + 0x18, comoU32(3.f)), pon(A + 0x100 * o + 0x1C, comoU32(1.5f));
    pon(L + 0x6C8, A + 0x800), pon(A + 0x818, 6), pon(A + 0x820, W);
    for (u32 i = 0; i < 6; i++) pon(W + 4 * i, comoU32(.5f));
    pon(L + 0x200, NAN_), pon(L + 0x204, 0xFFFFFFFF), pon(L + 0x208, 0xFFFF8000);
    VER(!sanarLink(P), "lo que nace NaN se deja");
    const std::vector<u8> bien(m.begin() + 0xB7652C, m.begin() + 0xB7652C + 0x4500);
    for (int v = 0; v < 3; v++) {
        VER(!sanarLink(P), "sin NaN no toca nada");
        pon(L + 0xC0, NAN_), pon(L + 0x1274, 0xFFC00000), pon(A + 0x118, NAN_), pon(A + 0x11C, NAN_), pon(W + 8, NAN_);
        VER(sanarLink(P) == 5, "repone cinco");
        VER(!memcmp(bien.data(), &m[L - 0x80000000u], bien.size()), "Link vuelve a estar como antes");
        VER(lee(A + 0x118) == lee(L + 0x760 + 0x30) && lee(A + 0x11C) == comoU32(1.f) && lee(W + 8) == 0, "animación %08x %08x", lee(A + 0x118), lee(A + 0x11C));
    }
    // Dos ángulos juntos con la misma forma que un NaN; y un infinito que pasa a NaN.
    pon(L + 0x1264, 0xFFBF0000), pon(L + 0x395C, 0xFF800000), sanarLink(P);
    pon(L + 0x1264, 0xFFC00000), pon(L + 0x395C, NAN_);
    VER(sanarLink(P) == 1 && lee(L + 0x1264) == 0xFFC00000 && lee(L + 0x395C) == 0xFF800000, "ángulo intacto, infinito repuesto");
    pon(L + 8, 0), pon(L + 0xC0, NAN_);
    VER(!sanarLink(P) && lee(L + 0xC0) == NAN_, "si no es Link no se toca");
    VER(!finito(NAN) && !finito(INFINITY) && !finito(-INFINITY) && finito(0) && finito(1e30) && finito(-1e-310), "finito");
    memoria = antes;
}
static void mapa() {
    puts("pantalla del mapa");
    static std::vector<u8> m1(24u << 20), m2(64u << 20);
    const Memoria antes = memoria;
    memoria = {}, memoria.mem1 = m1.data(), memoria.tam1 = u32(m1.size()), memoria.mem2 = m2.data(), memoria.tam2 = u32(m2.size());
    auto en = [&](u32 d) { return const_cast<u8*>(memoria.ver(d, 4)); };
    auto pon = [&](u32 d, u32 v) { v = __builtin_bswap32(v), memcpy(en(d), &v, 4); };
    auto lee = [&](u32 d) { u32 v; return memcpy(&v, en(d), 4), __builtin_bswap32(v); };
    const u32 PM = 0x805754B0, PE = 0x80575760, M = 0x90100004, E = 0x80900000, P = 0x90200000, MAT = 0x90201000, T = 0x90202000, C = 0x90300000, IMG = 0x91E29F40;
    VER(ponerMapa(PM, PE) == MAPA_NADA, "sin mapa");
    pon(PM, M), pon(PE, E);
    VER(ponerMapa(PM, PE) == MAPA_NADA, "mapa cerrado");
    *en(M + 0x374 + 0x8DBF) = 1;
    VER(ponerMapa(PM, PE) == MAPA_RARO, "sin recuadro");
    pon(M + 0x374 + 0xF64, P), pon(P + 0x28, MAT), memcpy(en(P + 0xBC), "P_map_0X", 9);
    pon(MAT + 0x3C, 0x11100200), pon(MAT + 0x40, T);
    auto relleno = [&] { pon(T, 0x90ABCD00), pon(T + 8, 16u << 16 | 16), pon(T + 0x18, 0x00180000), pon(P + 0x4C, comoU32(16.f)), pon(P + 0x50, comoU32(16.f)); };
    relleno();
    VER(ponerMapa(PM, PE) == MAPA_RARO && lee(T) == 0x90ABCD00, "otro recuadro no se toca");
    memcpy(en(P + 0xBC), "P_map_00", 9);
    VER(ponerMapa(PM, PE) == MAPA_SIN_TEXTURA && lee(T) == 0x90ABCD00, "sin textura no se toca");
    pon(E + 0x380, C), pon(C + 4, 608u << 16 | 456), pon(C + 8, 0x01050000), pon(C + 0x10, IMG);
    auto puesta = [&] { return lee(T) == IMG && lee(T + 8) == (608u << 16 | 456) && lee(T + 0x18) == 0x50180000 && lee(P + 0x4C) == comoU32(608.f) && lee(P + 0x50) == comoU32(456.f); };
    VER(ponerMapa(PM, PE) == MAPA_PUESTA && puesta(), "pone la del terreno");
    VER(ponerMapa(PM, PE) == MAPA_BIEN && puesta(), "y no la repite");
    relleno(), pon(E + 0x380, 0);
    VER(ponerMapa(PM, PE) == MAPA_SIN_TEXTURA, "ni textura ni copia");
    copiaMapa.dir = IMG & 0x1FFFFFFF, copiaMapa.medidas = 608u << 16 | 456, copiaMapa.cuadro = cuadroEnGrabacion();
    VER(ponerMapa(PM, PE) == MAPA_PUESTA_COPIA && puesta(), "pone la última copia: %08x", lee(T));
    memoria = antes;
}
// Una lista de sombras y unos mapas de luz de mentira, con la forma de los del juego.
static void alternar() {
    puts("sombras y luces alternas");
    std::vector<u8> m(0x4000);
    constexpr u32 B = 0x80000000u, S = B + 0x100, L = B + 0x1000;
    auto pon = [&](u32 d, u32 v) { v = __builtin_bswap32(v), memcpy(&m[d - B], &v, 4); };
    auto hija = [&](int k) { return B + 0x400 + 0x160 * u32(k); };
    auto ver = [&](u32 d, u32 n) -> const u8* { return d - B + n <= m.size() ? &m[d - B] : nullptr; };
    // Como cada paso: se vacía la lista y se apunta otra vez, quizá en otro orden. Cada hija: dueño y piezas.
    auto lista = [&](std::vector<std::pair<u32, int>> v) {
        for (size_t k = 0; k < v.size(); k++) {
            pon(hija(int(k)) + 4, k + 1 < v.size() ? hija(int(k) + 1) : 0), pon(hija(int(k)) + 0x10, v[k].first);
            m[hija(int(k)) - B + 0x159] = u8(v[k].second), m[hija(int(k)) - B + 0x15A] = 0xEE;
            memset(&m[hija(int(k)) - B + 0x18], 0xEE, 32);
        }
        pon(S + 0x44, v.empty() ? 0 : hija(0)), pon(S + 0x48, v.empty() ? 0 : hija(int(v.size()) - 1)), pon(S + 0x54, 0x90001000);
        pon(S + 0x4C, u32(v.size()) << 16);
    };
    auto ok = [](bool si, const char* que) { VER(si, "%s", que); };
    Alterno a;
    int dibujadas = 0, colocadas = 0;
    auto juego = [&] {  // drawAllShadows: a todas las coloca; a las que tienen piezas, textura y color
        int i = 0;
        for (u32 d = a.lee(ver, S + 0x44); d >= B; d = a.lee(ver, d + 4)) {
            colocadas++;
            if (!m[d - B + 0x159]) continue;
            dibujadas++, m[d - B + 0x15A] = u8(i++), memset(&m[d - B + 0x18], int(a.lee(ver, d + 0x10) & 255), 32);
        }
    };
    auto paso = [&](bool sobra = false) { a.imagen++, dibujadas = colocadas = 0, a.sombras(ver, S, sobra, juego); return dibujadas; };
    lista({{0x80123401, 5}, {0x80123402, 0}, {0x80123403, 3}});
    ok(paso() == 2, "la primera vez se dibujan");
    lista({{0x80123403, 3}, {0x80123401, 5}, {0x80123402, 0}});
    ok(paso() == 0 && colocadas == 3, "la segunda solo se colocan");
    const u8* p = &m[hija(0) - B];
    ok(p[0x159] == 3 && p[0x15A] == 1 && p[0x18] == 3 && p[0x37] == 3 && m[hija(1) - B + 0x159] == 5 && m[hija(1) - B + 0x15A] == 0 && m[hija(1) - B + 0x18] == 1,
       "cada una con su textura y su color, aunque cambie el orden");
    ok(m[hija(2) - B + 0x159] == 0 && m[hija(2) - B + 0x15A] == 0xEE, "a la que no tiene piezas no se la toca");
    ok(paso() == 2 && (lista({{0x80123401, 5}}), paso() == 0), "se van alternando; que falte una no importa");
    lista({{0x80123401, 5}}), paso(), lista({{0x80123401, 5}, {0x80123409, 1}});
    ok(paso() == 2, "si llega alguien nuevo, se dibujan");
    lista({{0x80123401, 4}, {0x80123409, 1}});
    ok(paso() == 2, "si cambian las piezas, también");
    a.perdidas++;
    ok(paso() == 2, "si la GPU olvidó alguna copia, también");
    ok(paso() == 0 && paso(true) == 2 && paso() == 2, "lo dibujado en una imagen que se tira no cuenta");
    lista({}), paso(), lista({{0x80123401, 4}});
    ok(paso() == 1, "después de no haber ninguna, se dibuja");
    pon(hija(0) + 4, 0x12345678);
    ok(paso() == 1, "con un enlace raro, como el juego");
    pon(hija(0) + 4, hija(0));
    a.cada = 2, a.imagen++;
    bool hecho = false;
    a.sombras(ver, S, false, [&] { hecho = true; });
    m[hija(0) - B + 0x159] = 0, hecho &= false;
    a.sombras(ver, S, false, [&] { hecho = true; });
    ok(hecho, "una lista sin fin no la cuelga");

    Alterno b;
    pon(L + 4, 0x50 << 24 | 13), pon(L + 8, 0x80300000);
    lista({{0x80123401, 5}});
    int juntas = 0, sombra = 0, luz = 0;
    auto hacer = [&] { sombra += m[hija(0) - B + 0x159] != 0; };
    for (int k = 0; k < 20; k++) {
        const int s = sombra, l = luz;
        b.imagen++, b.sombras(ver, S, false, hacer), luz += b.luces(ver, L, false);
        juntas += sombra > s && luz > l;
    }
    ok(sombra == 10 && luz == 11 && juntas == 1, "en una imagen las sombras y en la otra las luces");
    b.imagen++, b.luces(ver, L, false), b.imagen++;
    pon(L + 4, 0x50 << 24 | 12);
    ok(b.luces(ver, L, false) && (b.imagen++, !b.luces(ver, L, false)) && b.luces(ver, L + 0x40, false) && b.luces(ver, L, true) && b.luces(ver, L, false),
       "otra cantidad de mapas, otra zona o una imagen tirada: se hacen");
    b.cada = 1;
    ok((b.imagen++, b.luces(ver, L, false)) && b.luces(ver, L, false), "con 1, siempre");
}

int main() {
    matrices(), salto(), alternar(), cordura(), mapa();
    puts(fallos ? "HAY FALLOS" : "TODO BIEN");
    return fallos != 0;
}
