// Lo que Biznaga hace en lugar del juego: matrices y salto de dibujo.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <cmath>

#include "cordura.h"
#include "gx.h"
#include "matrices.h"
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

// Reloj simulado: `mover` cada paso, `imagen` solo si se dibuja; el juego no
// pasa de 30 pasos por segundo.
struct Marca { double pasos, imagenes; int seguidas; };
static Marca simular(double mover, double imagen, bool activo) {
    Salto s;
    double t = 0;
    int pasos = 0, imagenes = 0, racha = 0, peor = 0;
    while (t < 20000) {
        const bool sobra = s.decidir(t, activo);
        const double ms = mover + (sobra ? 0 : imagen) + (pasos % 7) * .3;
        t += ms < 1000 / 29.97 ? 1000 / 29.97 : ms;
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
    pon(L + 8, 0), pon(L + 0xC0, NAN_);
    VER(!sanarLink(P) && lee(L + 0xC0) == NAN_, "si no es Link no se toca");
    VER(!finito(NAN) && !finito(INFINITY) && !finito(-INFINITY) && finito(0) && finito(1e30) && finito(-1e-310), "finito");
    memoria = antes;
}
int main() {
    matrices(), salto(), cordura();
    puts(fallos ? "HAY FALLOS" : "TODO BIEN");
    return fallos != 0;
}
