// Lo que Biznaga hace en lugar del juego: matrices y salto de dibujo.
#include <cstdio>
#include <cstdlib>
#include <vector>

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
int main() {
    matrices(), salto();
    puts(fallos ? "HAY FALLOS" : "TODO BIEN");
    return fallos != 0;
}
