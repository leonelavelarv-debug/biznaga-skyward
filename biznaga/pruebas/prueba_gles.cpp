// Pruebas de Biznaga sobre Mesa: comandos GX sintéticos -> píxeles.
#include <stdlib.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <string>

#include "contexto.h"
#include "../src/banco.h"
#include "../src/lotes.h"
#include "gxe.h"
#include "../src/efectos.h"
using namespace prueba;

static int fallos = 0;
#define VER(c, ...) do { if (!(c)) { fallos++; printf("  FALLA %s:%d %s  ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); puts(""); } } while (0)

static void orientacion() {
    puts("orientación, recorte y caras");
    limpiar();
    quad(10, 20, 30, 40, 0xFF0000FF);
    quad(600, 440, 40, 16, 0x00FF00FF);
    recorte(100, 100, 10, 10);
    quad(0, 0, 640, 456, 0x0000FFFF);
    recorte(0, 0, 640, 456);
    bp(0x00, 1 << 4 | 1 << 14);  // sin traseras; el quad es horario = delantero
    quad(200, 200, 20, 20, 0xFFFFFFFF);
    bp(0x00, 1 << 4 | 2 << 14);  // sin delanteras
    quad(300, 200, 20, 20, 0xFFFFFFFF);
    copiaXfb(false);
    auto im = cuadroListo();
    VER(cerca(im.en(10, 20), 0xFF0000) && cerca(im.en(39, 59), 0xFF0000) && cerca(im.en(9, 20), 0) && cerca(im.en(40, 60), 0), "rojo");
    VER(cerca(im.en(639, 455), 0x00FF00), "abajo a la derecha");
    VER(cerca(im.en(100, 100), 0x0000FF) && cerca(im.en(109, 109), 0x0000FF) && cerca(im.en(110, 110), 0), "recorte");
    VER(cerca(im.en(210, 210), 0xFFFFFF), "delantera %d", im.en(210, 210)[0]);
    VER(cerca(im.en(310, 210), 0), "trasera");
}

static void texturasGx() {
    puts("formatos de textura");
    limpiar();
    uvSi();
    auto& r = ram;
    // 8x8 de cada formato, dos mitades: arriba A, abajo B.
    auto pon16 = [&](u32 d, u16 v) { r[d] = u8(v >> 8), r[d + 1] = u8(v); };
    struct Caso { u32 fmt; u32 arriba, abajo; } casos[] = {{0, 0xAAAAAA, 0x333333}, {1, 0x808080, 0x202020}, {2, 0x555555, 0xCCCCCC}, {3, 0x646464, 0xC8C8C8},
                                                           {4, 0xFF0000, 0x00FF00}, {5, 0x0000FF, 0xFFFF00}, {6, 0x123456, 0x654321}, {14, 0xFF0000, 0x0000FF}, {9, 0x00FF00, 0xFF00FF}};
    u32 dir = 0x1000;
    int x = 0;
    for (auto& c : casos) {
        const u32 bytes = bz::u32(8 * 8 * 4);
        (void)bytes;
        for (int y = 0; y < 8; y++)
            for (int px = 0; px < 8; px++) {
                const bool ab = y >= 4;
                switch (c.fmt) {
                case 0: r[dir + y * 4 + px / 2] = ab ? 0x33 : 0xAA; break;
                case 1: r[dir + (y / 4) * 32 + (y & 3) * 8 + px] = ab ? 0x20 : 0x80; break;
                case 2: r[dir + (y / 4) * 32 + (y & 3) * 8 + px] = ab ? 0xFC : 0xF5; break;
                case 3: pon16(dir + ((y / 4) * 2 + px / 4) * 32 + ((y & 3) * 4 + (px & 3)) * 2, ab ? 0xFFC8 : 0xFF64); break;
                case 4: pon16(dir + ((y / 4) * 2 + px / 4) * 32 + ((y & 3) * 4 + (px & 3)) * 2, ab ? 0x07E0 : 0xF800); break;
                case 5: pon16(dir + ((y / 4) * 2 + px / 4) * 32 + ((y & 3) * 4 + (px & 3)) * 2, ab ? 0xFFE0 : 0x801F); break;
                case 6: {
                    const u32 b = dir + ((y / 4) * 2 + px / 4) * 64, i = (y & 3) * 4 + (px & 3), v = ab ? 0x654321 : 0x123456;
                    r[b + 2 * i] = 255, r[b + 2 * i + 1] = u8(v >> 16), r[b + 32 + 2 * i] = u8(v >> 8), r[b + 33 + 2 * i] = u8(v);
                    break;
                }
                case 14: {
                    const u32 b = dir + ((y / 4) * 2 + px / 4) * 8;
                    pon16(b, 0xF800), pon16(b + 2, 0x001F);
                    r[b + 4 + (y & 3)] = ab ? 0x55 : 0x00;
                    break;
                }
                case 9: r[dir + (y / 4) * 32 + (y & 3) * 8 + px] = ab ? 7 : 3; break;
                }
            }
        u32 tl = 0;
        if (c.fmt == 9) {
            pon16(0x800 + 6, 0x07E0), pon16(0x800 + 14, 0xF81F);
            bp(0x64, 0x800 >> 5), bp(0x65, 0 | 1 << 10);
            tl = 1 << 10;
        }
        tex(0, dir, 8, 8, c.fmt, 0, tl);
        quadUv(float(x), 0, 16, 16);
        x += 20, dir += 0x400;
    }
    // Mipmaps: el nivel 1 debe verse al reducir a la mitad.
    for (int i = 0; i < 256; i++) r[0x8000 + i] = 0xFF;
    for (int i = 0; i < 64; i++) r[0x8100 + i] = 0x40;
    tex(0, 0x8000, 16, 16, 1, 5 << 5 | 1 << 4), bp(0x84, 16 << 8);
    quadUv(0, 100, 8, 8);
    copiaXfb(false);
    auto im = cuadroListo();
    x = 0;
    for (auto& c : casos) {
        VER(cerca(im.en(x + 8, 3), c.arriba, 4), "fmt %u arriba %02x%02x%02x", c.fmt, im.en(x + 8, 3)[0], im.en(x + 8, 3)[1], im.en(x + 8, 3)[2]);
        VER(cerca(im.en(x + 8, 12), c.abajo, 4), "fmt %u abajo %02x%02x%02x", c.fmt, im.en(x + 8, 12)[0], im.en(x + 8, 12)[1], im.en(x + 8, 12)[2]);
        x += 20;
    }
    VER(cerca(im.en(4, 104), 0x404040), "mip %d", im.en(4, 104)[0]);
}

// ------------------------------------------------------ TEV de referencia --
// Aritmética entera del hardware, sin nada en común con tev.cpp.
struct Tev {
    int reg[4][4], k[4][4], ras[4], tx[4];
    static int s8b(int v) { return v & 255; }
};
static void tevSoft(const std::vector<u32>& C, const std::vector<u32>& A, const std::vector<u32>& K, Tev t, int out[4]) {
    int dc = 0, da = 0;
    for (size_t s = 0; s < C.size(); s++) {
        const u32 c = C[s], a = A[s];
        int kc[3], ka;
        const int sc = K[s] & 31, sa = K[s] >> 5 & 31;
        static const int fr[8] = {255, 223, 191, 159, 128, 96, 64, 32};
        for (int i = 0; i < 3; i++) kc[i] = sc < 8 ? fr[sc] : sc < 12 ? 0 : sc < 16 ? t.k[sc - 12][i] : t.k[sc & 3][(sc - 16) >> 2];
        ka = sa < 8 ? fr[sa] : sa < 16 ? 0 : t.k[sa & 3][(sa - 16) >> 2];
        auto ec = [&](int f, int i) {
            switch (f) {
            case 8: return t.tx[i];
            case 9: return t.tx[3];
            case 10: return t.ras[i];
            case 11: return t.ras[3];
            case 12: return 255;
            case 13: return 128;
            case 14: return kc[i];
            case 15: return 0;
            default: return f & 1 ? t.reg[f >> 1][3] : t.reg[f >> 1][i];
            }
        };
        auto ea = [&](int f) { return f < 4 ? t.reg[f][3] : f == 4 ? t.tx[3] : f == 5 ? t.ras[3] : f == 6 ? ka : 0; };
        auto op = [](int A, int B, int C, int D, int sg, int rs, int cl, int es) {
            A &= 255, B &= 255, C &= 255;
            C += C >> 7;
            int m = A * (256 - C) + B * C;
            const int bias = sg == 1 ? 128 : sg == 2 ? -128 : 0, sh = es == 3 ? 0 : es;
            int r = m << sh;
            r = (r + (es == 3 ? 0 : rs ? 127 : 128)) >> 8;
            int v = ((D + bias) << sh) + (rs ? -r : r);
            if (es == 3) v >>= 1;
            return cl ? std::clamp(v, 0, 255) : std::clamp(v, -1024, 1023);
        };
        int ca[3], cb[3], n[4];
        for (int i = 0; i < 3; i++) ca[i] = ec(c >> 12 & 15, i) & 255, cb[i] = ec(c >> 8 & 15, i) & 255;
        auto cmp = [&](u32 v, int i, bool alfa) {
            const int m = v >> 20 & 3, eq = v >> 18 & 1;
            int x, y;
            if (m == 0) x = ca[0], y = cb[0];
            else if (m == 1) x = ca[0] | ca[1] << 8, y = cb[0] | cb[1] << 8;
            else if (m == 2) x = ca[0] | ca[1] << 8 | ca[2] << 16, y = cb[0] | cb[1] << 8 | cb[2] << 16;
            else if (alfa) x = ea(v >> 13 & 7) & 255, y = ea(v >> 10 & 7) & 255;
            else x = ca[i], y = cb[i];
            return eq ? x == y : x > y;
        };
        for (int i = 0; i < 3; i++) {
            const int D = ec(c & 15, i), CC = ec(c >> 4 & 15, i);
            if ((c >> 16 & 3) == 3) {
                const int v = D + (cmp(c, i, false) ? CC & 255 : 0);
                n[i] = c >> 19 & 1 ? std::clamp(v, 0, 255) : std::clamp(v, -1024, 1023);
            } else {
                n[i] = op(ca[i], cb[i], CC, D, c >> 16 & 3, c >> 18 & 1, c >> 19 & 1, c >> 20 & 3);
            }
        }
        {
            const int D = ea(a >> 4 & 7), CC = ea(a >> 7 & 7);
            if ((a >> 16 & 3) == 3) {
                const int v = D + (cmp(a, 0, true) ? CC & 255 : 0);
                n[3] = a >> 19 & 1 ? std::clamp(v, 0, 255) : std::clamp(v, -1024, 1023);
            } else {
                n[3] = op(ea(a >> 13 & 7), ea(a >> 10 & 7), CC, D, a >> 16 & 3, a >> 18 & 1, a >> 19 & 1, a >> 20 & 3);
            }
        }
        dc = c >> 22 & 3, da = a >> 22 & 3;
        for (int i = 0; i < 3; i++) t.reg[dc][i] = n[i];
        t.reg[da][3] = n[3];
    }
    for (int i = 0; i < 3; i++) out[i] = t.reg[dc][i] & 255;
    out[3] = t.reg[da][3] & 255;
}

static void tevAzar(int casos) {
    printf("TEV al azar contra la referencia entera (%d casos)\n", casos);
    std::mt19937 g(1234);
    auto R = [&](int n) { return int(g() % u32(n)); };
    int malos = 0, pares = 0, bordes = 0;
    for (int caso = 0; caso < casos;) {
        limpiar();
        struct Esp { int o[4]; bool fragil; std::string d; };
        std::vector<Esp> esp;
        for (int q = 0; q < 24 && caso < casos; q++, caso++) {
            const int n = 1 + R(4);
            // Las comparaciones y los desbordes de 8 bits dependen del último
            // bit: se generan con valores separados.
            Tev t;
            for (auto& r : t.reg)
                for (int& v : r) v = R(4) ? R(256) : R(1400) - 700;
            for (auto& r : t.k)
                for (int& v : r) v = R(256);
            for (int& v : t.ras) v = R(256);
            for (int& v : t.tx) v = R(256);
            std::vector<u32> C, A, K;
            for (int s = 0; s < n; s++) {
                TevC c{u32(R(16)), u32(R(16)), u32(R(16)), u32(R(16))}, a{u32(R(8)), u32(R(8)), u32(R(8)), u32(R(8))};
                for (TevC* p : {&c, &a}) p->sesgo = u32(R(10) == 0 ? 3 : R(3)), p->resta = u32(R(2)), p->recorta = u32(R(4) != 0), p->escala = u32(R(4)), p->dest = u32(R(4));
                C.push_back(tevC(c)), A.push_back(tevA(a)), K.push_back(u32(R(32)) | u32(R(32)) << 5);
            }
            Esp e;
            tevSoft(C, A, K, t, e.o);
            // ¿Un cambio de ±1 en las entradas mueve mucho la salida? Entonces
            // la media precisión también puede: no es un error del compilador.
            e.fragil = false;
            for (int z = 0; z < 48 && !e.fragil; z++) {
                Tev v = t;
                auto mueve = [&](int& x) { x = std::clamp(x + R(3) - 1, x < 0 ? -1024 : 0, x > 255 ? 1023 : 255); };
                for (auto& r : v.reg) for (int& x : r) mueve(x);
                for (auto& r : v.k) for (int& x : r) mueve(x);
                for (int& x : v.ras) mueve(x);
                for (int& x : v.tx) mueve(x);
                int o[4];
                tevSoft(C, A, K, v, o);
                for (int i = 0; i < 4; i++) e.fragil |= abs(o[i] - e.o[i]) > 24;
            }
            const u32 d = 0x100000 + u32(q) * 0x100;
            for (int i = 0; i < 16; i++) ram[d + 2 * i] = u8(t.tx[3]), ram[d + 2 * i + 1] = u8(t.tx[0]), ram[d + 32 + 2 * i] = u8(t.tx[1]), ram[d + 33 + 2 * i] = u8(t.tx[2]);
            uvSi();
            tex(0, d, 4, 4, 6);
            bp(0x00, 1 | 1 << 4 | u32(n - 1) << 10);
            for (int i = 0; i < 4; i++) {
                regTev(i, t.reg[i][0], t.reg[i][1], t.reg[i][2], t.reg[i][3]);
                regTev(i, t.k[i][0], t.k[i][1], t.k[i][2], t.k[i][3], true);
            }
            for (int s = 0; s < 4; s++) {
                const u32 sw[2] = {4, 14};
                bp(0x28 + s / 2, 0x40 | 0x40 << 12);
                bp(0xC0 + 2 * s, s < n ? C[s] : 0), bp(0xC1 + 2 * s, s < n ? A[s] : 0);
                const int b = s & ~1;
                bp(0xF6 + s / 2, sw[(s / 2) & 1] | (b < n ? K[b] << 4 : 0) | (b + 1 < n ? K[b + 1] << 14 : 0));
            }
            const float x = float(q % 6) * 16, y = float(q / 6) * 16;
            const u32 col = u32(t.ras[0]) << 24 | u32(t.ras[1]) << 16 | u32(t.ras[2]) << 8 | u32(t.ras[3]);
            quadUv(x, y, 8, 8, col);
            char b[256];
            { int k = snprintf(b, sizeof b, "n=%d", n); for (int s = 0; s < n; s++) k += snprintf(b + k, sizeof b - size_t(k), " [%06x %06x %03x]", C[size_t(s)], A[size_t(s)], K[size_t(s)]); }
            e.d = b;
            esp.push_back(e);
        }
        copiaXfb(false);
        auto im = cuadroListo();
        pintor().olvidarProgramas();
        for (size_t q = 0; q < esp.size(); q++) {
            const u8* p = im.en(int(q % 6) * 16 + 4, int(q / 6) * 16 + 4);
            int dif = 0;
            for (int i = 0; i < 4; i++) dif = std::max(dif, abs(p[i] - esp[q].o[i]));
            pares++;
            if (dif <= 6) continue;
            if (esp[q].fragil) {
                bordes++;
                continue;
            }
            if (malos++ < 6) printf("  %s: esperado %d,%d,%d,%d salió %d,%d,%d,%d\n", esp[q].d.c_str(), esp[q].o[0], esp[q].o[1], esp[q].o[2], esp[q].o[3], p[0], p[1], p[2], p[3]);
        }
    }
    printf("  %d comparados, %d distintos, %d en un borde de 8 bits\n", pares, malos, bordes);
    // Un desborde sin recorte (255 -> 256) depende del último bit de la suma:
    // en casos extremos al azar se tolera uno de cada 500.
    VER(malos * 500 <= pares, "%d", malos);
}

static void mallas3d() {
    puts("mallas indexadas, matrices, luz y caché");
    auto cuadroMalla = [&](bool cambia) {
        base();
        // Rejilla de 8x8 en s16 con normales y color por índice.
        const u32 vp = 0x20000, vn = 0x21000, dl = 0x22000;
        auto p16 = [&](u32 d, int v) { ram[d] = u8(v >> 8), ram[d + 1] = u8(v); };
        for (int y = 0; y < 9; y++)
            for (int x = 0; x < 9; x++) {
                const u32 d = vp + u32(y * 9 + x) * 6;
                p16(d, (x - 4) * 64), p16(d + 2, (y - 4) * 64), p16(d + 4, cambia && x == 4 && y == 4 ? 2000 : 0);
            }
        ram[vn] = 0, ram[vn + 1] = 0, ram[vn + 2] = 64;
        u32 d = dl;
        for (int y = 0; y < 8; y++) {
            ram[d++] = 0x99, ram[d++] = 0, ram[d++] = 18;  // tira, formato 1
            for (int x = 0; x < 9; x++)
                for (int k = 1; k >= 0; k--) p16(d, (y + k) * 9 + x), d += 2, ram[d++] = 0;
        }
        while (d & 31) ram[d++] = 0;
        cp(0x50, 3u << 9 | 2u << 11);
        cp(0x71, 1 | 3 << 1 | 6 << 4 | 1 << 10 | 1u << 30), cp(0x81, 0x80000000), cp(0x91, 0);
        cp(0xA0, vp), cp(0xB0, 6), cp(0xA1, vn), cp(0xB1, 3);
        persp(1.0f, 640.f / 456, 1, 1000);
        matriz(0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -10});
        xff(0x400, {1, 0, 0, 0, 1, 0, 0, 0, 1});
        // Una luz difusa blanca de frente, material gris, ambiente negro.
        xf(0x100A, {0x000000FF, 0x000000FF, 0x808080FF, 0x808080FF});
        xf(0x100E, {2 | 1 << 2 | 2 << 7, 0, 0, 0});
        xf(0x603, {0xFFFFFFFF}), xff(0x604, {1, 0, 0, 1, 0, 0, 0, 0, 1000, 0, 0, 0});
        bp(0x40, 1 | 3 << 1 | 1 << 4);
        b8(0x40), b32(dl), b32(d - dl);
        copiaXfb();
        return cuadroListo();
    };
    limpiar();
    auto a = cuadroMalla(false);
    VER(cerca(a.en(320, 228), 0x808080, 3), "centro %d", a.en(320, 228)[0]);
    VER(pintor().cuenta.mallasNuevas == 1 && pintor().cuenta.triangulos == 128, "nuevas %u tri %u", pintor().cuenta.mallasNuevas, pintor().cuenta.triangulos);
    a = cuadroMalla(false);
    VER(pintor().cuenta.mallasFijas == 1 && pintor().cuenta.mallasNuevas == 0 && cerca(a.en(320, 228), 0x808080, 3), "fija %u nuevas %u px %d", pintor().cuenta.mallasFijas, pintor().cuenta.mallasNuevas, a.en(320, 228)[0]);
    VER(pintor().cuenta.bytesSubidos < 4096, "subidos %u", pintor().cuenta.bytesSubidos);
    a = cuadroMalla(true);
    VER(pintor().cuenta.mallasNuevas == 1, "el cambio de vértices se detecta");
}

static void pielYEnvmap() {
    puts("paleta de matrices y coordenada desde la normal");
    limpiar();
    // Dos matrices: la ranura 1 desplaza 100 a la derecha.
    matriz(3, {1, 0, 0, 100, 0, 1, 0, 0, 0, 0, 1, 0});
    cp(0x50, 1 | 1u << 9 | 1u << 13);
    b8(0x80), b16(4);
    const float p[4][2] = {{10, 10}, {20, 10}, {20, 20}, {10, 20}};
    for (int i = 0; i < 4; i++) b8(3), bf(p[i][0]), bf(p[i][1]), bf(0), b32(0xFF8000FF);
    // Entorno: normal (0,0,1) normalizada y matriz post que la lleva a (.75,.25).
    cp(0x50, 1u << 9 | 1u << 11 | 1u << 13);
    cp(0x70, 1 | 4 << 1 | 4 << 10 | 1 << 13 | 5 << 14 | 1u << 30);
    for (int i = 0; i < 32; i++) ram[0x30000 + i] = 0;
    for (int y = 0; y < 4; y++) for (int x = 0; x < 8; x++) ram[0x30000 + y * 8 + x] = u8(y * 40 + x * 4);
    xf(0x103F, {1}), xf(0x1040, {1u << 1 | 1u << 2 | 1u << 7}), xf(0x1050, {0x100 | 0});
    xf(0x1018, {60u << 6, 0}), identidad(60);
    xff(0x500, {.5f, 0, 0, .75f + .01f, 0, .5f, 0, .25f + .05f, 0, 0, 0, 1});
    bp(0x00, 1 | 1 << 4), bp(0x28, 1 << 6), bp(0xC0, tevC({15, 15, 15, 8})), bp(0xC1, tevA({7, 7, 7, 4}));
    tex(0, 0x30000, 8, 4, 1);
    b8(0x80), b16(4);
    for (int i = 0; i < 4; i++) bf(p[i][0] + 200), bf(p[i][1]), bf(0), bf(0), bf(0), bf(5), b32(~0u);
    copiaXfb();
    auto im = cuadroListo();
    VER(cerca(im.en(115, 15), 0xFF8000) && cerca(im.en(15, 15), 0), "piel");
    const int v = 1 * 40 + 6 * 4;
    VER(cerca(im.en(215, 15), u32(v) * 0x010101), "entorno %d quería %d", im.en(215, 15)[0], v);
}

// Malla con índices de matriz de textura por vértice, una coordenada s16 con
// escala y otra sacada de la normal: la escala de la primera no debe tocar la
// segunda (ropa y pelo de los personajes, iluminados con mapas de luz).
static void matrizPorVertice() {
    puts("matriz de textura por vértice: UV con escala y normal a la vez");
    for (int cual : {0, 1}) {
        limpiar();
        for (int y = 0; y < 4; y++) for (int x = 0; x < 8; x++) ram[0x30000 + y * 8 + x] = u8(y * 40 + x * 4);
        // Índice para la coordenada 1; posición, normal y uv0 directos.
        cp(0x50, 1u << 2 | 1u << 9 | 1u << 11), cp(0x60, 1);
        cp(0x70, 1 | 4 << 1 | 4 << 10 | 1u << 21 | 3 << 22 | 8 << 25 | 1u << 30);
        xf(0x103F, {2}), xf(0x1040, {5u << 7, 1u << 1 | 1u << 2 | 1u << 7}), xf(0x1050, {61, 0});
        xf(0x1018, {60u << 6 | 60u << 12, 0});
        identidad(60), identidad(30);
        xff(0x500, {.5f, 0, 0, .5f, 0, .5f, 0, .5f, 0, 0, 0, 1});
        // Las dos coordenadas en uso: una etapa por cada una, y solo cuenta la última.
        bp(0x00, 2 | 1 << 4 | 1 << 10), bp(0x28, u32(!cual) << 3 | 1 << 6 | 7 << 7 | (u32(cual) << 3 | 1 << 6 | 7 << 7) << 12);
        bp(0xC0, tevC({15, 8, 14, 15})), bp(0xC1, tevA({7, 7, 7, 4})), bp(0xF6, 0x4 | 12 << 4), regTev(0, 0, 0, 0, 0, true);
        bp(0xC2, tevC({0, 15, 15, 8})), bp(0xC3, tevA({7, 7, 7, 4}));
        tex(0, 0x30000, 8, 4, 1);
        b8(0x80), b16(4);
        const float q[4][2] = {{10, 10}, {30, 10}, {30, 30}, {10, 30}};
        for (auto& v : q) b8(30), bf(v[0]), bf(v[1]), bf(0), bf(.55f), bf(-.3f), bf(.78f), b16(256 * 3 / 16), b16(256 * 5 / 8);
        copiaXfb();
        auto im = cuadroListo();
        const int v = cual ? 1 * 40 + 6 * 4 : 2 * 40 + 1 * 4;
        VER(cerca(im.en(20, 20), u32(v) * 0x010101), "coordenada %d: %d quería %d", cual, im.en(20, 20)[0], v);
    }
}

// Un mapa de luz como los hace EGG: el mapa de normales de una esfera (32x32)
// desplaza la búsqueda en una rampa de 64x4, y las dos texturas comparten la
// coordenada 0, cuya escala es la del mapa de normales. Con la de la rampa
// salía rayado (ondas en la ropa, el pelo y las estatuas).
static void mapaDeLuzEsfera() {
    puts("mapa de luz: esfera de normales y rampa de otro tamaño");
    limpiar();
    auto c8 = [](float v) { return u8(std::clamp(v < 0 ? v * 128 + 127.5f : v * 127 + 128.5f, 0.f, 255.f)); };
    float nor[32][32][3];
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) {
            const float fx = float(x) + .5f - 16, fy = -(float(y) + .5f - 16), q = 256 - fx * fx - fy * fy, fz = q < 0 ? 0 : std::sqrt(q);
            const float l = std::sqrt(fx * fx + fy * fy + fz * fz);
            nor[y][x][0] = fx / l, nor[y][x][1] = fy / l, nor[y][x][2] = fz / l;
            u8* p = &ram[0xC0000 + (y / 4 * 8 + x / 4) * 64];
            const int i = (y % 4) * 4 + x % 4;
            p[i * 2] = p[i * 2 + 1] = c8(fx / l), p[33 + i * 2] = c8(fy / l), p[32 + i * 2] = c8(fz / l);
        }
    for (int x = 0; x < 64; x++)
        for (int y = 0; y < 4; y++) ram[0xD0000 + x / 8 * 32 + y * 8 + x % 8] = u8((x < 32 ? x + 32 : x - 32) * 4);
    const float luz[3] = {-.5f, -.6f, .62f};
    bp(0x43, 0), vista(0, 456, 608, 72), recorte(0, 456, 608, 72), orto(608, 72);
    uvSi();
    bp(0x00, 1 | 1 << 4 | 1 << 16), bp(0x27, 0), bp(0x25, 0), bp(0x30, 31), bp(0x31, 31);
    bp(0x28, 1 | 0 << 3 | 1 << 6 | 7 << 7);
    const int e = -1 + 17;
    u32 m[3];
    for (int i = 0; i < 3; i++) m[i] = u32(int(-luz[i] * .485f * 1024)) & 0x7FF;
    bp(0x06, m[0] | u32(e & 3) << 22), bp(0x07, m[1] | u32(e >> 2 & 3) << 22), bp(0x08, m[2] | u32(e >> 4 & 3) << 22);
    bp(0x10, 7 << 4 | 1 << 9 | 6 << 13 | 6 << 16);
    tex(0, 0xC0000, 32, 32, 6, 1 | 1 << 2), tex(1, 0xD0000, 64, 4, 1, 1 | 1 << 2 | 1 << 4 | 4 << 5);
    b8(0x80), b16(4);
    const float q[4][4] = {{0, 0, 0, 0}, {32, 0, .99f, 0}, {32, 32, .99f, .99f}, {0, 32, 0, .99f}};
    for (auto& v : q) bf(v[0]), bf(v[1]), bf(0), b32(~0u), bf(v[2]), bf(v[3]);
    copiaTex(0, 456, 32, 32, 0x40000, 6, true);
    bp(0x10, 0), bp(0x30, 0), bp(0x31, 0), bp(0x43, 1);
    base(), uvSi(), tex(0, 0x40000, 32, 32, 6), quadUv(0, 0, 32, 32), copiaXfb();
    auto im = cuadroListo();
    int peor = 0;
    for (int y = 1; y < 31; y++)
        for (int x = 1; x < 31; x++) {
            const float* n = nor[int((float(y) + .5f) * .99f)][int((float(x) + .5f) * .99f)];
            const float d = -(n[0] * luz[0] + n[1] * luz[1] + n[2] * luz[2]) * .485f * .5f * 127.5f;
            peor = std::max(peor, abs(im.en(x, y)[0] - int(std::clamp((d + 31.5f) * 4, 0.f, 252.f))));
        }
    VER(peor <= 6, "difiere hasta %d", peor);
}

// El agua: lee la pantalla ya pintada con la posición proyectada, y una textura
// de olas (I4) la mueve unos texeles.
static void aguaRefractada(float esc, bool ssize, int altoBit, int formato) {
    pintor().escala(esc);
    limpiar();
    bp(0x43, 1), vista(0, 58, 608, 340), recorte(0, 58, 608, 340), orto(608, 340);
    // Fondo: rojo según x, verde según y.
    for (int y = 0; y < 17; y++)
        for (int x = 0; x < 19; x++) quad(float(x * 32), float(y * 20), 32, 20, u32(x * 12 + 20) << 24 | u32(y * 12 + 20) << 16 | 0x40FF);
    copiaTex(0, 58, 608, 340, 0x100000, 6, false);
    for (int i = 0; i < 128 * 128 / 2; i++) ram[0xC0000 + i] = u8((i * 7 + i / 32) % 5 + 6) << 4 | u8((i * 3) % 5 + 6);
    uvSi();
    // Cámara como la del baño: posición de mundo -> texel de la copia.
    const float r[3][4] = {{-.1202f, 0, .9927f, 3810.4f}, {.2539f, .9667f, .03074f, -1777.7f}, {.9597f, -.2557f, .1162f, -3608.f}};
    const float f = 348.6f;
    xff(0, {r[0][0], r[0][1], r[0][2], r[0][3], r[1][0], r[1][1], r[1][2], r[1][3], -r[2][0], -r[2][1], -r[2][2], -r[2][3]});
    persp(2 * std::atan(170 / f), 608.f / 340, 10, 100000);
    std::vector<float> m(12);
    for (int j = 0; j < 4; j++) m[size_t(j)] = f / 608 * r[0][j] + .5f * r[2][j], m[size_t(4 + j)] = -f / 340 * r[1][j] + .5f * r[2][j], m[size_t(8 + j)] = r[2][j];
    xff(30 * 4, m);
    xff(33 * 4, {.01f, 0, 0, 0, 0, .01f, 0, 0, 0, 0, 0, 1});
    cp(0x50, 1 << 9 | 1 << 13), cp(0x60, 0);
    xf(0x1018, {0u | 30 << 6 | 33 << 12, 0}), xf(0x103F, {2}), xf(0x1040, {0x0007, 0x0007});
    bp(0x00, 2 | 1 << 4 | 1 << 16), bp(0x27, 1 | 1 << 3), bp(0x25, 0);
    bp(0x28, 0 | 0 << 3 | 1 << 6 | 7 << 7);
    // El juego puede mandar el exponente con el bit 5 puesto: la GPU no lo mira.
    // Con 5 bits por muestra los valores van de 0 a 31: ocho veces la matriz.
    const int e = (formato ? 20 : 17) | altoBit << 5;
    bp(0x06, 0x40 | u32(e & 3) << 22), bp(0x07, 0x40 << 11 | u32(e >> 2 & 3) << 22), bp(0x08, u32(e >> 4 & 3) << 22);
    bp(0x10, u32(formato) << 2 | (formato ? 0 : 7) << 4 | 1 << 9);
    tex(0, 0x100000, 608, 340, 6, 1 << 4), tex(1, 0xC0000, 128, 128, 0, 5 | 1 << 4);
    if (ssize) bp(0x30, 607), bp(0x31, 339), bp(0x32, 127), bp(0x33, 127);
    b8(0x80), b16(4);
    for (auto& v : {std::pair{-400.f, -400.f}, {400.f, -400.f}, {400.f, 400.f}, {-400.f, 400.f}}) bf(4739.f + v.first), bf(640.6f), bf(-3260.f + v.second), b32(~0u);
    bp(0x30, 0), bp(0x31, 0), bp(0x32, 0), bp(0x33, 0), bp(0x10, 0), bp(0x00, 1 | 1 << 4);
    copiaXfb(true, 608);
    auto im = cuadroListo();
    if (getenv("VER_VOLCADO")) volcar(*ultimoCuadro, stdout);
    int mal = 0;
    for (int y : {150, 218, 280, 320})
        for (int x : {220, 307, 400}) {
            const u8* c = im.en(int(float(x) * esc), int(float(y + 58) * esc));
            const int qr = x / 32 * 12 + 20, qg = y / 20 * 12 + 20;
            if (abs(c[0] - qr) > 14 || abs(c[1] - qg) > 14) mal++, printf("    (%d,%d) %02x%02x%02x quería %02x%02x\n", x, y, c[0], c[1], c[2], qr, qg);
        }
    VER(!mal, "escala %.1f ssize %d bit alto %d formato %d: %d puntos mal", double(esc), ssize, altoBit, formato, mal);
    pintor().escala(1);
}

// Paleta en MEM2 (los iconos del HUD): la dirección lleva 24 bits, no 21.
static void paletaMem2() {
    puts("paleta en MEM2");
    limpiar();
    uvSi();
    static std::vector<u8> mem2(4u << 20);
    tuna_gx_set_memory(ram.data(), u32(ram.size()), mem2.data(), u32(mem2.size()));
    const u32 dir = 0x90000, pal = 0x2A0800;
    for (int i = 0; i < 64; i++) ram[dir + i] = 5;
    ram[pal + 10] = 0xF8, ram[pal + 11] = 0x00;    // la misma dirección en MEM1: rojo
    mem2[pal + 10] = 0x07, mem2[pal + 11] = 0xE0;  // verde
    bp(0x64, (0x10000000 | pal) >> 5), bp(0x65, 0 | 1 << 10);
    tex(0, dir, 8, 8, 9, 0, 1 << 10), quadUv(0, 0, 32, 32);
    copiaXfb();
    auto im = cuadroListo();
    VER(cerca(im.en(16, 16), 0x00FF00), "salió %02x%02x%02x", im.en(16, 16)[0], im.en(16, 16)[1], im.en(16, 16)[2]);
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0);
}

// Salto de dibujo: el cuadro marcado no llega a la GPU y el siguiente sale bien.
static void cuadroDescartado() {
    puts("cuadro sin dibujar: se queda la imagen anterior");
    limpiar();
    quad(0, 0, 100, 100, 0xFF0000FF), copiaXfb();
    VER(cerca(cuadroListo().en(50, 50), 0xFF0000), "el primero");
    const u64 n = tuna_gx_recording_frame();
    bp(0xFF, 1);  // lo que manda puente_ss.cpp
    quad(0, 0, 100, 100, 0x00FF00FF), copiaTex(0, 0, 64, 64, 0x90000, 6, false), copiaXfb();
    tuna_gx_flush();
    cola.esperarEntregas();
    VER(cola.pendientes() == 0, "llegaron %d a la cola", cola.pendientes());
    VER(tuna_gx_recording_frame() == n + 1, "el paso del juego cuenta igual");
    quad(0, 0, 100, 100, 0x0000FFFF), copiaXfb();
    VER(cerca(cuadroListo().en(50, 50), 0x0000FF), "el siguiente");
}

// Una reposición de pantalla más pequeña que lo guardado se completa.
static void reposicionEstrecha(float esc) {
    printf("reposición de pantalla encogida, escala %.0f %%\n", double(esc * 100));
    // Medidas vistas en la consola: 527x340 (habitación de Link) y 448x255 (al abrir el
    // manto). La coordenada llega entera o recortada igual que el cuadro.
    for (auto [an, al] : {std::pair{527, 340}, {448, 255}, {600, 255}, {608, 255}, {200, 110}})
        for (bool entera : {true, false}) {
            limpiar();
            pintor().escala(esc);
            colorBorrado(0x000000FF), copiaXfb(true, 608), cuadroListo();
            base(), bp(0x40, 0), vista(0, 58, 608, 340), recorte(0, 58, 608, 340), orto(608, 340);
            for (int y = 0; y < 340; y += 85)
                for (int x = 0; x < 608; x += 76) quad(float(x), float(y), 76, 85, u32(30 + x / 3) << 24 | u32(40 + y / 2) << 16 | 0xFF);
            bp(0x41, 0), copiaTex(0, 58, 608, 340, 0xD0000, 6, true), bp(0x41, 0x18);
            quad(0, 0, 608, 340, 0xFFFFFFFF);
            uvSi(), tex(0, 0xD0000, 608, 340, 6);
            quadUv(0, 0, float(an), float(al), ~0u, entera ? 1.f : float(an) / 608, entera ? 1.f : float(al) / 340);
            base(), vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456), quad(10, 70, 20, 20, 0x00FF00FF);
            copiaXfb(true, 608);
            auto im = cuadroListo();
            for (int y : {30, 130, 200, 300})
                for (int x : {40, 120, 300, 420, 500, 580}) {
                    const u32 q = u32(30 + x / 76 * 76 / 3) << 16 | u32(40 + y / 85 * 85 / 2) << 8;
                    const u8* v = im.en(x, 58 + y);
                    VER(cerca(v, q, 3), "%dx%d %s en %d,%d: %02x%02x%02x quería %06x", an, al, entera ? "entera" : "recortada", x, y, v[0], v[1], v[2], q);
                }
        }
    // Un cuadro que repone solo un trozo del centro es otra cosa: no se toca.
    limpiar();
    pintor().escala(esc);
    colorBorrado(0x000000FF), copiaXfb(true, 608), cuadroListo();
    base(), bp(0x40, 0), vista(0, 58, 608, 340), recorte(0, 58, 608, 340), orto(608, 340);
    quad(0, 0, 608, 340, 0x3060A0FF);
    bp(0x41, 0), copiaTex(0, 58, 608, 340, 0xD0000, 6, true), bp(0x41, 0x18);
    quad(0, 0, 608, 340, 0xFFFFFFFF);
    uvSi(), tex(0, 0xD0000, 608, 340, 6), quadUv(80, 40, 448, 255);
    base(), vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456), quad(10, 70, 20, 20, 0x00FF00FF);
    copiaXfb(true, 608);
    auto im = cuadroListo();
    VER(cerca(im.en(580, 200), 0xFFFFFF) && cerca(im.en(300, 200), 0x3060A0), "trozo del centro");
    pintor().escala(1);
}

// Cambiar la escala con muchas copias vivas: todas cambian de tamaño, sobran texturas y se
// borran a mitad del cuadro. El primer cuadro a la escala nueva debe salir igual que los demás.
// Incidentes 1 y 2 de la consola (100 -> 90 % y 90 -> 100 %).
static void cambioDeEscala() {
    puts("primer cuadro después de cambiar la escala, con muchas copias");
    auto cuadro = [&] {
        base(), bp(0x43, 1), vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456);
        for (int y = 0; y < 456; y += 57)
            for (int x = 0; x < 608; x += 76) quad(float(x), float(y), 76, 57, u32(30 + x / 3) << 24 | u32(40 + y / 3) << 16 | 0x50FF);
        // Copias pequeñas de tamaños distintos, como las de los efectos, y la escena entera.
        for (int i = 0; i < 15; i++) {
            recorte(200 + i, 200, 40, 30);
            quad(215, 210, 4, 4, 0xFF0000FF);  // el recorte pequeño queda puesto antes de copiar
            if (i < 14) copiaTex(0, 0, 100 + 16 * i, 80 + 8 * i, 0x100000 + u32(i) * 0x40000, 6, false);
            else copiaTex(0, 0, 608, 456, 0x600000, 6, false);
        }
        recorte(0, 0, 608, 456);
        quad(0, 0, 608, 456, 0xFFFFFFFF);
        uvSi(), tex(0, 0x600000, 608, 456, 6), quadUv(0, 0, 608, 456);
        base(), vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456), quad(4, 4, 8, 8, 0x00FF00FF);
        copiaXfb(true, 608);
        return cuadroListo();
    };
    limpiar();
    pintor().escala(1);
    colorBorrado(0x000000FF), copiaXfb(true, 608), cuadroListo();
    for (float e : {1.f, .9f, 1.f, .8f, .5f, 1.f})
        for (int n = 0; n < 3; n++) {
            pintor().escala(e);
            auto im = cuadro();
            int mal = 0;
            // Con el HUD nítido la imagen sale a tamaño completo a cualquier escala.
            for (int y = 28; y < 456; y += 57)
                for (int x = 38; x < 608; x += 76) mal += !cerca(im.en(x, y), u32(30 + x / 76 * 76 / 3) << 16 | u32(40 + y / 57 * 57 / 3) << 8 | 0x50, 3);
            VER(!mal, "al %.0f %%, cuadro %d tras el cambio: %d de 64 puntos mal", double(e * 100), n, mal);
        }
    pintor().escala(1);
}

// Lo que hace EGG con sus mapas de luz: en la fila 456, 13 losas de 32x32
// dibujadas por capas y copiadas, y la escena leyéndolas.
static void mapasDeLuz(int cuadros, bool conEscena) {
    for (int n = 0; n < cuadros; n++) {
        base();
        if (conEscena) quad(0, 0, 640, 228, 0x204060FF);
        bp(0x43, 0);
        vista(0, 456, 640, 72), recorte(0, 456, 640, 72), orto(640, 72);
        for (int i = 0; i < 13; i++) {
            quad(float(i * 32), 0, 32, 32, u32(i * 16) << 24 | 0x004000FF);
            bp(0x41, 0x18 | 1 | 1 << 5 | 1 << 8);
            quad(float(i * 32 + 8), 8, 16, 16, 0x000080FF);
            bp(0x41, 0x18);
            copiaTex(i * 32, 456, 32, 32, 0x40000 + u32(i) * 0x1000, 6, false);
        }
        bp(0x43, 1);
        vista(0, 0, 640, 456), recorte(0, 0, 640, 456), orto(640, 456);
        uvSi();
        for (int i = 0; i < 13; i++) {
            tex(0, 0x40000 + u32(i) * 0x1000, 32, 32, 6);
            quadUv(float(i * 40), 300, 32, 32);
        }
        copiaXfb();
    }
}
// Las sombras en unas imágenes y los mapas de luz en otras (alterno.h): cada textura sigue siendo la última que se hizo.
static void alternas() {
    puts("sombras y mapas de luz en imágenes alternas");
    limpiar();
    u32 sombra = 0, luz = 0;
    const auto perdidas = copiasPerdidas.load();
    for (int n = 0; n < 14; n++) {
        pintor().escala(n < 8 ? 1 : n < 11 ? .8f : .9f);
        base();
        if (n % 2 == 0) {  // la silueta: 256 x 256 a la mitad, desenfocada y otra vez a la misma textura
            sombra = (0x30u + u32(n) * 8) << 24 | 0x80FFFF;
            vista(0, 0, 256, 256), recorte(0, 0, 256, 256), orto(256, 256);
            quad(0, 0, 256, 256, 0x000000FF), quad(64, 64, 128, 128, sombra);
            copiaTex(0, 0, 256, 256, 0xA0000, 6, false, true);
            tex(0, 0xA0000, 128, 128, 6), uvSi(), quadUv(0, 0, 256, 256);
            copiaTex(0, 0, 256, 256, 0xA0000, 6, true, true);
        } else {
            luz = (0x20u + u32(n) * 8) << 8 | 0x900000FF;
            vista(0, 456, 640, 72), recorte(0, 456, 640, 72), orto(640, 72);
            for (int i = 0; i < 13; i++) quad(float(i * 32), 0, 32, 32, luz), copiaTex(i * 32, 456, 32, 32, 0x40000 + u32(i) * 0x1000, 6, true);
        }
        vista(0, 0, 640, 456), recorte(0, 0, 640, 456), orto(640, 456);
        base(), quad(0, 0, 640, 456, 0x102030FF);
        uvSi();
        tex(0, 0xA0000, 128, 128, 6), quadUv(200, 100, 128, 128);
        if (n) for (int i = 0; i < 13; i++) tex(0, 0x40000 + u32(i) * 0x1000, 32, 32, 6), quadUv(float(i * 40), 300, 32, 32);
        copiaXfb();
        const auto im = cuadroListo();
        VER(cerca(im.en(264, 164), sombra >> 8) && cerca(im.en(210, 110), 0) && cerca(im.en(20, 20), 0x102030), "imagen %d, sombra", n);
        if (n) for (int i = 0; i < 13; i++) VER(cerca(im.en(i * 40 + 16, 316), luz >> 8), "imagen %d, mapa %d", n, i);
    }
    VER(copiasPerdidas.load() == perdidas, "ninguna se olvida por el camino");
    pintor().escala(1);
}
static void franja() {
    puts("mapas de luz en la franja invisible");
    limpiar();
    mapasDeLuz(1, true);
    auto im = cuadroListo();
    if (getenv("VERBOSO"))
        for (int i = 0; i < 13; i++) printf("%d: %02x%02x%02x / %02x%02x%02x\n", i, im.en(i * 40 + 2, 302)[0], im.en(i * 40 + 2, 302)[1], im.en(i * 40 + 2, 302)[2], im.en(i * 40 + 16, 316)[0], im.en(i * 40 + 16, 316)[1], im.en(i * 40 + 16, 316)[2]);
    for (int i = 0; i < 13; i++) {
        VER(cerca(im.en(i * 40 + 2, 302), u32(i * 16) << 16 | 0x4000), "losa %d", i);
        VER(cerca(im.en(i * 40 + 16, 316), u32(i * 16) << 16 | 0x4080), "centro %d", i);
    }
    VER(cerca(im.en(300, 100), 0x204060), "la escena sigue");
    // 1 pase de franja + 13 copias + 1 de escena (abrir la escena cuenta).
    VER(pintor().cuenta.pases <= 15 && pintor().cuenta.taller == 26, "pases %u taller %u", pintor().cuenta.pases, pintor().cuenta.taller);
    VER(pintor().cuenta.formatosHechos == 0, "conversiones %u", pintor().cuenta.formatosHechos);
    mapasDeLuz(1, true);
    im = cuadroListo();
    VER(pintor().cuenta.copias == 0 && pintor().cuenta.pases == 1, "repetido: copias %u pases %u", pintor().cuenta.copias, pintor().cuenta.pases);
    VER(cerca(im.en(5 * 40 + 16, 316), 0x504080), "repetido, contenido");
}

static void formatosEfb() {
    puts("RGB8 <-> RGBA6, OR y alfa de destino");
    limpiar();
    bp(0x43, 0);
    quad(0, 0, 640, 456, 0xA355C1FF);
    // OR de 0x3E sobre el azul en una zona.
    bp(0x41, 0x18 | 2 | 7 << 12);
    quad(0, 0, 100, 100, 0x00003EFF);
    bp(0x41, 0x18);
    // Al pasar a RGBA6 el alfa son los 6 bits bajos del azul.
    bp(0x43, 1);
    copiaTex(0, 0, 64, 64, 0x50000, 7, false);     // A8 dentro de la zona
    copiaTex(200, 200, 64, 64, 0x54000, 7, false);  // y fuera
    bp(0x43, 0);
    copiaTex(200, 200, 64, 64, 0x58000, 6, false);  // de vuelta: el RGB original
    uvSi();
    tex(0, 0x50000, 64, 64, 1), quadUv(300, 0, 32, 32);
    tex(0, 0x54000, 64, 64, 1), quadUv(340, 0, 32, 32);
    tex(0, 0x58000, 64, 64, 6), quadUv(380, 0, 32, 32);
    copiaXfb();
    auto im = cuadroListo();
    auto seis = [](u32 v) { v &= 63; return (v << 2 | v >> 4) * 0x010101u; };
    if (lecturaDst != LD_NADA) VER(cerca(im.en(310, 10), seis(0xC1 | 0x3E), 1), "OR %d", im.en(310, 10)[0]);
    VER(cerca(im.en(350, 10), seis(0xC1), 1), "alfa %d", im.en(350, 10)[0]);
    VER(cerca(im.en(390, 10), 0xA355C1, 1), "vuelta %02x%02x%02x", im.en(390, 10)[0], im.en(390, 10)[1], im.en(390, 10)[2]);
    // Ida y vuelta sin dibujar en medio: ninguna conversión.
    limpiar();
    bp(0x43, 0), quad(0, 0, 640, 456, 0xA355C1FF);
    bp(0x43, 1), bp(0x43, 0), quad(0, 0, 10, 10, 0xFFFFFFFF);
    copiaXfb();
    im = cuadroListo();
    VER(pintor().cuenta.formatosHechos == 0 && cerca(im.en(50, 50), 0xA355C1), "ida y vuelta");
}

static void copiasZ() {
    puts("copias de profundidad, mitad e intensidad");
    limpiar();
    bp(0x40, 1 | 7 << 1 | 1 << 4);
    // Orto: z de ventana = 1 - z (proyección -1, 0 con lejos 1).
    quad(0, 0, 640, 456, 0xFFFFFFFF, .5f);
    bp(0x40, 0);
    bp(0x43, 3);
    copiaTex(0, 0, 64, 64, 0x60000, 6, false);
    copiaTex(0, 0, 64, 64, 0x64000, 1, false);
    bp(0x43, 1);
    quad(0, 0, 64, 64, 0xFF0000FF), quad(64, 0, 64, 64, 0x0000FFFF);
    copiaTex(0, 0, 128, 64, 0x68000, 6, false, true);
    uvSi();
    tex(0, 0x60000, 64, 64, 6), quadUv(300, 0, 32, 32);
    tex(0, 0x64000, 64, 64, 1), quadUv(340, 0, 32, 32);
    tex(0, 0x68000, 64, 32, 6), quadUv(400, 0, 64, 32);
    copiaXfb();
    auto im = cuadroListo();
    VER(abs(im.en(310, 10)[0] - 127) <= 1, "z alto %d,%d,%d", im.en(310, 10)[0], im.en(310, 10)[1], im.en(310, 10)[2]);
    VER(abs(im.en(350, 10)[0] - 127) <= 1, "z8 %d", im.en(350, 10)[0]);
    VER(cerca(im.en(410, 10), 0xFF0000) && cerca(im.en(450, 10), 0x0000FF), "mitad");
}

static void resolucion() {
    puts("escala interna y HUD nítido");
    limpiar();
    pintor().escala(.5f);
    auto escena = [] {
        base();
        persp(1.f, 640.f / 456, 1, 1000);
        matriz(0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -10});
        bp(0x40, 1 | 3 << 1 | 1 << 4);
        quad(-3, 1, 6, -2, 0x00FF00FF);
        bp(0x40, 0), identidad(0), orto(640, 456);
        quad(101, 51, 1, 1, 0xFF0000FF);  // un píxel de HUD
        copiaXfb();
    };
    escena();
    auto im = cuadroListo();
    VER(cerca(im.en(101, 51), 0xFF0000) && cerca(im.en(102, 51), 0) && cerca(im.en(100, 51), 0), "HUD a tamaño nativo");
    VER(cerca(im.en(320, 228), 0x00FF00), "escena");
    limpiar(), mapasDeLuz(1, true);
    im = cuadroListo();
    VER(cerca(im.en(5 * 40 + 16, 316), 0x504080), "mapas de luz a escala");
    pintor().escala(1);
    limpiar();
}

static void alfaYNiebla() {
    puts("prueba de alfa, mezcla y niebla");
    limpiar();
    bp(0xF3, 128 | 4 << 16 | 7 << 19);  // alfa > 128
    quad(0, 0, 10, 10, 0xFFFFFF80), quad(10, 0, 10, 10, 0xFFFFFF81);
    bp(0xF3, 0x3F0000);
    quad(20, 0, 10, 10, 0x000000FF);
    bp(0x41, 0x18 | 1 | 5 << 5 | 4 << 8);
    quad(20, 0, 10, 10, 0xFFFFFF40);
    bp(0x41, 0x18);
    // Niebla lineal ortográfica: ze = a*z - c con a=1 c=0, color azul.
    bp(0xEE, 127 << 11), bp(0xF1, 1 << 20 | 2 << 21), bp(0xF2, 0x0000FF);
    quad(30, 0, 10, 10, 0xFF0000FF, .75f);
    copiaXfb();
    auto im = cuadroListo();
    VER(cerca(im.en(5, 5), 0) && cerca(im.en(15, 5), 0xFFFFFF), "alfa");
    VER(cerca(im.en(25, 5), 0x404040), "mezcla %d", im.en(25, 5)[0]);
    VER(cerca(im.en(35, 5), 0xBF0040, 3), "niebla %02x%02x%02x", im.en(35, 5)[0], im.en(35, 5)[1], im.en(35, 5)[2]);
}

static void colaCuadros() {
    puts("cuadros saltados con copias de una sola vez");
    limpiar();
    quad(0, 0, 32, 32, 0xFF00FFFF);
    copiaTex(0, 0, 32, 32, 0x70000, 6, true);
    copiaXfb();
    base(), copiaXfb();
    base(), uvSi(), tex(0, 0x70000, 32, 32, 6), quadUv(0, 0, 32, 32), copiaXfb();
    tuna_gx_flush();
    cola.esperarEntregas();
    VER(cola.pendientes() == 2, "pendientes %d", cola.pendientes());
    auto im = cuadroListo();
    VER(cerca(im.en(10, 10), 0xFF00FF), "la copia única llega");
}

static void efectos() {
    puts("apagar efectos del juego");
    limpiar();
    const u32 dir[5] = {0x80174900, 0x804A2D20, 0x804A3050, 0x804A1150, 0x804A1370};
    auto pon = [&](u32 d, u32 v) { v = __builtin_bswap32(v), memcpy(&ram[d], &v, 4); };
    auto lee = [&](u32 d) { return be32(&ram[d]); };
    // Tablas como las del juego y un señuelo: la función suelta, sin su par.
    pon(0x56EE60, dir[0]), pon(0x56EF68, dir[1]), pon(0x56EF6C, dir[2]), pon(0x56EEF0, dir[3]), pon(0x56EEF4, dir[4]), pon(0x123400, dir[1]);
    ponerDireccionesEfectos(dir);
    aplicarEfectos(1);
    VER(efectosDisponibles() == 3, "%u", efectosDisponibles());
    pedirSinEfectos(EF_DOF), aplicarEfectos(2);
    VER(lee(0x56EF68) == dir[0] && lee(0x56EF6C) == dir[0] && lee(0x56EEF0) == dir[3] && lee(0x123400) == dir[1], "solo el desenfoque");
    pedirSinEfectos(0), aplicarEfectos(3);
    VER(lee(0x56EF68) == dir[1] && lee(0x56EF6C) == dir[2], "vuelve");
    // Dos copias de la tabla: ante la duda no se toca nada.
    pon(0x600000, dir[1]), pon(0x600004, dir[2]);
    ponerDireccionesEfectos(dir), pedirSinEfectos(EF_DOF), aplicarEfectos(1), aplicarEfectos(2);
    VER(!(efectosDisponibles() & EF_DOF) && lee(0x56EF68) == dir[1], "ambiguo");
    pedirSinEfectos(0);
    const u32 nada[5] = {};
    ponerDireccionesEfectos(nada);
}

// El juego copia 608x456, no los 640 del EFB, y borra al copiar. La imagen debe
// llegar a la pantalla y el cuadro siguiente debe empezar limpio.
static void anchoDelJuego() {
    puts("copia a pantalla de 608 y de tamaños raros, con borrado");
    for (auto [w, h] : {std::pair{608, 456}, {640, 456}, {608, 448}, {512, 448}, {320, 240}}) {
        for (float esc : {1.f, .5f}) {
            limpiar();
            pintor().escala(esc);
            colorBorrado(0x000000FF);
            copiaXfb(true, w, h), cuadroListo();
            base(), vista(0, 0, float(w), float(h)), orto(float(w), float(h)), recorte(0, 0, w, h);
            quad(0, 0, float(w), float(h), 0x30A0F0FF, .5f);
            colorBorrado(0x102030FF);
            copiaXfb(true, w, h);
            auto im = cuadroListo();
            const auto& p = pintor().pantalla();
            VER(p.tex && p.u1 > p.u0, "hay salida");
            // Con el HUD nítido la salida va a tamaño completo; si no, a escala.
            VER(fabsf(p.u1 - float(w) / 640) < .01f || fabsf(p.u1 - float(w) / 640 * esc) < .01f, "borde u1 %f", double(p.u1));
            VER(cerca(im.en(10, 10), 0x30A0F0) && cerca(im.en(int(float(w) * esc) - 4, int(float(h) * esc) - 4), 0x30A0F0), "%dx%d al %.0f %%: %02X%02X%02X", w, h, double(esc) * 100, im.en(10, 10)[0], im.en(10, 10)[1], im.en(10, 10)[2]);
            // Cuadro siguiente: solo un cuadrado; el resto, el color de borrado.
            base(), quad(100, 100, 20, 20, 0xFFFFFFFF), copiaXfb(true, w, h);
            im = cuadroListo();
            VER(cerca(im.en(int(float(w) * esc * .9f), int(float(h) * esc * .9f)), 0x102030), "borrado del siguiente %02X%02X%02X", im.en(int(float(w) * esc * .9f), int(float(h) * esc * .9f))[0], im.en(int(float(w) * esc * .9f), int(float(h) * esc * .9f))[1], im.en(int(float(w) * esc * .9f), int(float(h) * esc * .9f))[2]);
        }
    }
    pintor().escala(1);
}

// Una cinemática como la dibuja el reproductor THP del SDK: tres texturas I8
// (Y, U, V) y cuatro etapas que las pasan a RGB. Encima, texto con mezcla.
static void videoThp() {
    puts("video THP (YUV en cuatro etapas) y texto encima");
    const int W = 640, H = 448;
    for (int caso = 0; caso < 6; caso++) {
        limpiar();
        const u32 rgb[6] = {0x000000, 0xFFFFFF, 0xC04020, 0x2060C0, 0x808080, 0x104010};
        const float R = float(rgb[caso] >> 16 & 255), G = float(rgb[caso] >> 8 & 255), B = float(rgb[caso] & 255);
        const float Y = .299f * R + .587f * G + .114f * B, U = 128 + .564f * (B - Y), V = 128 + .713f * (R - Y);
        memset(&ram[0x100000], int(Y + .5f), size_t(W) * H);
        memset(&ram[0x180000], int(U + .5f), size_t(W) * H / 4);
        memset(&ram[0x1A0000], int(V + .5f), size_t(W) * H / 4);
        bp(0x43, 1), bp(0x40, 1 | 7 << 1), bp(0x41, 1 << 3 | 1 << 2);
        orto(640, 456);
        cp(0x50, 1u << 9), cp(0x60, 1);
        cp(0x77, 1 | 3 << 1 | 1u << 21 | 2 << 22 | 1u << 30);  // pos s16, uv0 u16
        xf(0x1009, {0}), xf(0x103F, {2}), xf(0x1040, {5 << 7, 5 << 7}), xf(0x1018, {60u << 6 | 60u << 12, 0});
        identidad(60);
        bp(0x00, 2 | 3 << 10);
        tex(0, 0x100000, W, H, 1), tex(1, 0x180000, W / 2, H / 2, 1), tex(2, 0x1A0000, W / 2, H / 2, 1);
        bp(0x28, (1 | 1 << 3 | 1 << 6 | 7 << 7) | (2 | 1 << 3 | 1 << 6 | 7 << 7) << 12);
        bp(0x29, (0 | 0 << 3 | 1 << 6 | 7 << 7) | (7 | 7 << 3 | 0 << 6 | 7 << 7) << 12);
        // entradas de color: 0 PREV, 1 APREV, 2 C0, 8 TEXC, 12 ONE, 14 KONST, 15 ZERO
        bp(0xC0, tevC({15, 8, 14, 2, 0, 0, 0, 0})), bp(0xC1, tevA({7, 4, 6, 1, 0, 1, 0, 0}));
        bp(0xC2, tevC({15, 8, 14, 0, 0, 0, 0, 1})), bp(0xC3, tevA({7, 4, 6, 0, 0, 1, 0, 0}));
        bp(0xC4, tevC({15, 8, 12, 0, 0, 0, 1, 0})), bp(0xC5, tevA({4, 7, 7, 0, 0, 0, 1, 0}));
        bp(0xC6, tevC({1, 0, 14, 15, 0, 0, 1, 0})), bp(0xC7, tevA({7, 7, 7, 7, 0, 0, 1, 0}));
        regTev(1, -0x5A, 0, -0x72, 0x87);
        regTev(0, 0, 0, 0xE2, 0x58, true), regTev(1, 0xB3, 0, 0, 0xB6, true), regTev(2, 0xFF, 0, 0xFF, 0x80, true);
        // K0..K3 y sus alfas (12..15 color, 28..31 alfa) junto a las tablas de canales
        bp(0xF6, 4 | 12 << 4 | 28 << 9 | 13 << 14 | 29 << 19), bp(0xF7, 14 | 14 << 14);
        b8(0x87), b16(4);
        const int q[4][4] = {{0, 4, 0, 0}, {640, 4, 1, 0}, {640, 452, 1, 1}, {0, 452, 0, 1}};
        for (auto& v : q) b16(u16(v[0])), b16(u16(v[1])), b16(0), b16(u16(v[2])), b16(u16(v[3]));
        // Texto: alfa de textura, mezcla normal.
        base();
        bp(0x41, 1 | 1 << 3 | 1 << 4 | 5 << 5 | 4 << 8);
        quad(100, 380, 40, 20, 0xFFFF00FF);
        copiaXfb(true, 608, 456);
        auto im = cuadroListo();
        VER(cerca(im.en(320, 200), rgb[caso], 6), "video %06X -> %02X%02X%02X", rgb[caso], im.en(320, 200)[0], im.en(320, 200)[1], im.en(320, 200)[2]);
        VER(cerca(im.en(120, 390), 0xFFFF00), "texto %02X%02X%02X", im.en(120, 390)[0], im.en(120, 390)[1], im.en(120, 390)[2]);
    }
}

// Lo que hace EGG con los efectos: guarda la esquina del EFB, dibuja encima y
// la restaura con un cuadro texturizado de material en registro.
static void restauraEfb(float esc) {
    printf("zona de trabajo del EFB: guardar, ensuciar y restaurar, escala %.0f %%\n", double(esc * 100));
    limpiar();
    // SCREEN_VTX_LU: posiciones y coordenadas de un byte, con índice.
    const u8 lu[8] = {0, 0, 1, 0, 1, 1, 0, 1};
    memcpy(&ram[0x3000], lu, 8);
    auto pantalla = [&](bool conTex, u32 material) {
        cp(0x50, 2u << 9), cp(0x60, conTex ? 2 : 0);
        cp(0x70, 0u | 0u << 1 | 1u << 21 | 0u << 22 | 1u << 30);
        cp(0xA0, 0x3000), cp(0xB0, 2), cp(0xA4, 0x3000), cp(0xB4, 2);
        xf(0x1009, {1}), xf(0x100E, {2u << 7 | 3u << 9, 0, 2u << 7 | 3u << 9, 0});
        xf(0x100C, {material});
        xf(0x103F, {conTex ? 1u : 0u}), xf(0x1040, {5 << 7}), xf(0x1018, {60u << 6, 0}), identidad(60);
        bp(0x00, u32(conTex) | 1 << 4 | 1 << 14);
        bp(0x28, conTex ? 1u << 6 : 7u);
        if (conTex) bp(0xC0, tevC({15, 8, 10, 15})), bp(0xC1, tevA({7, 4, 5, 7}));
        else bp(0xC0, tevC({15, 15, 15, 10})), bp(0xC1, tevA({7, 7, 7, 5}));
        bp(0x40, 0);
    };
    // Igual que DL_16 y DL_17: una lista cuyo tamaño no es múltiplo de 32.
    // Detrás hay basura, que no debe leerse.
    auto cuadroPantalla = [](bool conTex) {
        const u32 dir = conTex ? 0x3100 : 0x3180;
        u8* l = &ram[dir];
        memset(l, 0x98, 64);
        u32 n = 0;
        l[n++] = 0x80, l[n++] = 0, l[n++] = 4;
        for (u8 i = 0; i < 4; i++) {
            l[n++] = i;
            if (conTex) l[n++] = i;
        }
        b8(0x40), b32(dir), b32(n);
    };
    for (int pf : {0, 1}) {
        limpiar();
        pintor().escala(esc);
        colorBorrado(0x000000FF), copiaXfb(true, 608), cuadroListo();
        bp(0x43, u32(pf));
        vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456);
        quad(0, 0, 608, 456, 0x4080C0FF);
        bp(0x41, 0), copiaTex(336, 224, 272, 232, 0x90000, 6, true), bp(0x41, 0x18);
        vista(336, 224, 608, 456), recorte(336, 224, 304, 304), orto(608, 456);
        quad(0, 0, 170, 304, 0x00FF00FF);
        bp(0x41, 0), copiaTex(336, 224, 170, 304, 0xD0000, 6, true), bp(0x41, 0x18);
        quad(0, 0, 152, 85, 0x000000FF);
        vista(336, 224, 272, 232), recorte(336, 224, 272, 232), orto(608, 456);
        matriz(0, {608, 0, 0, 0, 0, 456, 0, 0, 0, 0, 1, 0});
        pantalla(true, 0xFFFFFFFF);
        tex(0, 0x90000, 272, 232, 6);
        cuadroPantalla(true);
        // Franja lisa con otro color de material.
        vista(0, 0, 608, 58), recorte(0, 0, 608, 58);
        // Mezcla por alfa, como las franjas del 4:3: sin alfa no se verían.
        pantalla(false, 0x204060FF);
        bp(0x41, 0x18 | 1 | 5 << 5 | 4 << 8);
        cuadroPantalla(false);
        copiaXfb(true, 608);
        auto im = cuadroListo();
        if (pf == 0) {
            // La lista del cuadro nombra el guardado y la restauración.
            char* t = nullptr;
            size_t n = 0;
            FILE* f = open_memstream(&t, &n);
            volcar(*ultimoCuadro, f);
            fclose(f);
            VER(strstr(t, "C0 (336,224)-(608,456) -> 004800") && strstr(t, "copia 004800") && strstr(t, "8000") && strstr(t, "PANTALLA"), "volcado:\n%s", t);
            if (getenv("VER_VOLCADO")) puts(t);
            free(t);
        }
        for (int y : {222, 224, 225, 240, 300, 400, 450})
            for (int x : {333, 334, 335, 336, 337, 340, 480, 500, 600}) VER(cerca(im.en(x, y), 0x4080C0, 3), "pf %d (%d,%d) %02x%02x%02x", pf, x, y, im.en(x, y)[0], im.en(x, y)[1], im.en(x, y)[2]);
        VER(cerca(im.en(100, 20), 0x204060, 3), "pf %d franja %02x%02x%02x", pf, im.en(100, 20)[0], im.en(100, 20)[1], im.en(100, 20)[2]);
    }
    pintor().escala(1);
}

// La máscara de enfoque de EGG: la profundidad copiada como Z16 desplaza la
// búsqueda en una rampa verde (cerca) → rojo (lejos).
static void mascaraEnfoque(int caso, bool conCopiaPrevia) {
    limpiar();
    vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456);
    colorBorrado(0x000000FF), copiaXfb(true, 608), cuadroListo();
    bp(0x40, 1 | 7 << 1 | 1 << 4), bp(0x41, 0x18), bp(0x43, 0);
    quad(0, 0, 304, 456, 0x808080FF, 1 - 0.01f), quad(304, 0, 304, 456, 0x404040FF, 1 - 0.998f);
    for (int x = 0; x < 64; x++) {  // RGBA8 de 64x2 en bloques de 4x4
        u8* b = &ram[0xC0000 + x / 4 * 64];
        for (int y = 0; y < 2; y++) {
            const int i = y * 4 + x % 4, v = x * 255 / 63;
            b[i * 2] = 255, b[i * 2 + 1] = u8(v), b[32 + i * 2] = u8(255 - v), b[33 + i * 2] = 0;
        }
    }
    if (conCopiaPrevia) bp(0x41, 0), copiaTex(336, 224, 272, 232, 0x90000, 6, true), bp(0x41, 0x18);
    bp(0x40, 1 | 7 << 1), bp(0x41, 0), bp(0x43, 3);
    copiaTex(0, 0, 608, 456, 0x100000, 0xB, true);
    bp(0x43, 0), bp(0x41, 0x18), bp(0x40, 0);
    // Material: índice con el mapa 0, rampa en el 2, sin coordenada normal.
    vista(336, 224, 608, 456), recorte(336, 224, 304, 304);
    uvSi();
    bp(0x00, 1 | 1 << 4 | 1 << 16);
    bp(0x27, 0), bp(0x25, 0);
    bp(0x28, 2 | 0 << 3 | 1 << 6 | 7 << 7);
    // Matriz {0, 0.5, 0; 0, 0, 0} con escala -1, o {v/256, v} con escala -2.
    const int e = (caso ? -1 : -2) + 17;
    const float m0 = caso ? 0.f : 1.f / 512, m1 = .5f;
    bp(0x06, u32(int(m0 * 1024)) | u32(e & 3) << 22), bp(0x07, u32(int(m1 * 1024)) | u32(e >> 2 & 3) << 22), bp(0x08, u32(e >> 4 & 3) << 22);
    bp(0x10, 1 << 9 | 6 << 13 | 6 << 16);
    tex(0, 0x100000, 608, 456, 3), tex(2, 0xC0000, 64, 2, 6);
    bp(0x30, 607), bp(0x31, 455);  // el tamaño de la que se lee, no el de la rampa
    quadUv(0, 0, 200, 150);
    bp(0x30, 0), bp(0x31, 0);
    bp(0x10, 0), bp(0x00, 1 | 1 << 4);
    copiaXfb(true, 608);
    auto im = cuadroListo();
    VER(im.en(360, 300)[1] > 240 && im.en(360, 300)[0] < 16, "caso %d cerca %02x%02x%02x", caso, im.en(360, 300)[0], im.en(360, 300)[1], im.en(360, 300)[2]);
    if (caso) VER(im.en(500, 300)[0] > 240 && im.en(500, 300)[1] < 16, "caso %d lejos %02x%02x%02x", caso, im.en(500, 300)[0], im.en(500, 300)[1], im.en(500, 300)[2]);
    // Los dos bytes de la copia, vistos como IA8: alto en I, medio en A.
}
static void copiasDeDosCanales() {
    puts("copias RG8, GB8 y Z16 leídas como IA8; máscara de enfoque");
    limpiar();
    bp(0x43, 0), quad(0, 0, 640, 456, 0x20408060);
    copiaTex(0, 0, 64, 64, 0x60000, 0xB, false), copiaTex(0, 0, 64, 64, 0x64000, 0xC, false);
    bp(0x40, 1 | 7 << 1 | 1 << 4), quad(0, 0, 640, 456, 0x20408060, 1 - float(0x123456) / 16777215.f), bp(0x40, 0);
    bp(0x43, 3), copiaTex(0, 0, 64, 64, 0x68000, 0xB, false), bp(0x43, 0);
    uvSi();
    const u32 dir[3] = {0x60000, 0x64000, 0x68000};
    for (int i = 0; i < 3; i++) {
        tex(0, dir[i], 64, 64, 3);
        bp(0xC0, tevC({15, 15, 15, 8})), quadUv(float(i * 80), 0, 32, 32);
        bp(0xC0, tevC({15, 15, 15, 9})), quadUv(float(i * 80 + 40), 0, 32, 32);
    }
    copiaXfb();
    auto im = cuadroListo();
    const int I[3] = {0x20, 0x40, 0x12}, A[3] = {0x40, 0x80, 0x34};
    for (int i = 0; i < 3; i++)
        VER(abs(im.en(i * 80 + 10, 10)[0] - I[i]) <= 1 && abs(im.en(i * 80 + 50, 10)[0] - A[i]) <= 1, "%d: I %02x A %02x", i, im.en(i * 80 + 10, 10)[0], im.en(i * 80 + 50, 10)[0]);
    for (int caso : {0, 2})
        for (bool previa : {false, true}) mascaraEnfoque(caso, previa);
}

// DrawPathDOF: la profundidad pasa al alfa del EFB sin tocar el color. Se copia
// la Z, se borra el alfa y un cuadro en RGB8 con textura Z, niebla azul y OR
// deja en los 6 bits bajos (el alfa de RGBA6) la distancia.
static void profundidadEnAlfa(float esc) {
    printf("profundidad en el alfa (enfoque), escala %.0f %%\n", double(esc * 100));
    limpiar();
    pintor().escala(esc);
    vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456);
    colorBorrado(0x000000FF), copiaXfb(true, 608), cuadroListo();
    Imagen2 antes, luego;
    auto colorNi = [] {
        cp(0x60, 0), xf(0x103F, {0}), bp(0x00, 1 << 4), bp(0x28, 0);
        bp(0xC0, tevC({15, 15, 15, 10})), bp(0xC1, tevA({7, 7, 7, 5}));
    };
    for (int vuelta = 0; vuelta < 2; vuelta++) {
        vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456);
        bp(0xF5, 0), bp(0xF1, 0), bp(0x43, 1), bp(0x42, 0);
        colorNi(), bp(0x40, 1 | 7 << 1 | 1 << 4), bp(0x41, 0x18);
        for (int x = 0; x < 608; x += 4)
            for (int y = 58; y < 398; y += 85)
                quad(float(x), float(y), 4, 85, u32(x * 255 / 607) << 24 | u32((y - 58) * 3 / 5 + x / 8) << 16 | u32(255 - x / 3) << 8 | 0x90, 1 - float(x) / 607);
        if (vuelta) {
            vista(0, 58, 608, 340), recorte(0, 58, 608, 340);
            bp(0x40, 1 | 7 << 1), bp(0x41, 0);
            copiaTex(336, 224, 272, 232, 0x90000, 6, true);
            bp(0x41, 0x10), colorBorrado(0), copiaTex(0, 58, 608, 340, 0xD0000, 6, true, true);
            bp(0x43, 3), copiaTex(0, 58, 608, 340, 0x100000, 6, false);
            bp(0x43, 0), bp(0x40, 0), bp(0x41, 0x08 | 2 | 7 << 12);
            uvSi(), bp(0x00, 1 | 1 << 4 | 1 << 14);
            tex(0, 0x100000, 608, 340, 6);
            bp(0xC0, tevC({15, 15, 15, 15})), bp(0xC1, tevA({7, 7, 7, 7}));
            bp(0xF4, 0), bp(0xF5, 2 | 2 << 2);
            bp(0xEE, 0x3F800), bp(0xEF, 0), bp(0xF0, 0), bp(0xF1, 1 << 20 | 2 << 21), bp(0xF2, 0x00003F);
            quadUv(0, 0, 608, 456);
            bp(0xF5, 0), bp(0xF1, 0), bp(0x43, 1), bp(0x41, 0x18);
            copiaTex(0, 58, 608, 340, 0x100000, 7, false, true);
            // Los demás efectos acaban en RGB8, en la esquina que se restaura.
            colorNi();
            bp(0x43, 0), vista(336, 224, 608, 340), recorte(336, 224, 152, 85), quad(0, 0, 608, 456, 0x102030FF);
            copiaTex(336, 224, 152, 85, 0xD0000, 6, false);
            bp(0x43, 1), vista(336, 224, 272, 232), recorte(336, 224, 272, 232);
            uvSi(), tex(0, 0x90000, 272, 232, 6), quadUv(0, 0, 608, 456);
        }
        vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456);
        // Un HUD mínimo: la salida sale siempre a tamaño completo.
        base(), bp(0x43, 1), vista(0, 0, 608, 456), recorte(0, 0, 608, 456), orto(608, 456), quad(0, 0, 4, 4, 0xFF);
        (vuelta ? luego : antes) = (copiaXfb(true, 608), cuadroListo());
    }
    if (getenv("VER_ALFA"))
        for (auto* q : {&antes, &luego}) {
            FILE* f = fopen(q == &antes ? "/tmp/bz/antes.rgba" : "/tmp/bz/luego.rgba", "wb");
            fwrite(q->px.data(), 1, q->px.size(), f), fclose(f), printf("%d %d\n", q->w, q->h);
        }
    // La primera va a la escala de la escena y la otra lleva el HUD nítido, a
    // tamaño completo: se comparan en el mismo punto del EFB, lejos de bordes.
    int peor = 0, malos = 0;
    for (int y = 62; y < 392; y += 3)
        for (int x = 8; x < 600; x += 3) {
            if ((y - 58) % 85 < 4 || (y - 58) % 85 > 80 || abs(x - 336) < 4 || abs(y - 224) < 4) continue;
            for (int i = 0; i < 3; i++) {
                const int d = abs(int(antes.en(x, y)[i]) - int(luego.en(x, y)[i]));
                peor = std::max(peor, d), malos += d > 10;
            }
        }
    VER(malos == 0, "el color cambia hasta %d (%d puntos)", peor, malos);
    // Y el alfa copiado crece con la distancia.
    uvSi();
    tex(0, 0x100000, 304, 170, 1), quadUv(0, 0, 608, 456), base(), bp(0x40, 0), quad(0, 0, 4, 4, 0xFF);
    copiaXfb(true, 608);
    auto im = cuadroListo();
    if (lecturaDst != LD_NADA) for (int x : {40, 200, 400, 580}) VER(abs(im.en(x, 100)[0] - x * 255 / 607) <= 7, "x %d: %d", x, im.en(x, 100)[0]);
    pintor().escala(1);
}

// Un cuadro atrasado cuyas copias son pasos de un efecto se puede saltar aunque
// el siguiente no las repita; si alguna vez se leyó fuera de su cuadro, no.
// La GPU no suelta los búferes a tiempo, o la espera falla: la imagen no cambia.
static void esperasDeGpu() {
    puts("esperas de la GPU: a tiempo, sin acabar y con error");
    auto escena = [](int f) {
        limpiar();
        for (int k = 0; k < 200; k++) quad(float((k * 37 + f * 5) % 600), float((k * 53 + f * 3) % 440), 30, 20, (u32(k) * 0x1234567u + u32(f) * 99u) | 255);
        copiaXfb();
        return cuadroListo();
    };
    std::vector<u32> buena;
    for (int f = 0; f < 9; f++) { const auto im = escena(f); buena.push_back(u32(huella(im.px.data(), im.px.size(), 1))); }
    using Espera = u32 (*)(void*, u64);
    const Espera casos[3] = {[](void* v, u64 ns) -> u32 { return glClientWaitSync(GLsync(v), GL_SYNC_FLUSH_COMMANDS_BIT, ns); },
                             [](void*, u64) -> u32 { return GL_TIMEOUT_EXPIRED; }, [](void*, u64) -> u32 { return GL_WAIT_FAILED; }};
    for (int i = 0; i < 3; i++) {
        const u32 antes = pintor().sinSoltar;
        pintor().esperarGpu = casos[i];
        int distintas = 0;
        for (int f = 0; f < 9; f++) {
            const auto im = escena(f);
            distintas += u32(huella(im.px.data(), im.px.size(), 1)) != buena[size_t(f)];
        }
        VER(!distintas, "caso %d: %d imágenes distintas", i, distintas);
        VER(pintor().sinSoltar - antes == (i ? 9u : 0u), "caso %d: %u avisos", i, pintor().sinSoltar - antes);
    }
    pintor().esperarGpu = nullptr;
}

static void cuadrosAtrasados() {
    puts("cuadros atrasados: copias de paso y copias que perduran");
    for (bool fuera : {false, true}) {
        limpiar();
        const u32 dir = fuera ? 0x7A000 : 0x7E000;
        auto conPaso = [&] {
            quad(0, 0, 64, 64, 0x3060C0FF), copiaTex(0, 0, 64, 64, dir, 6, false);
            uvSi(), tex(0, dir, 64, 64, 6), quadUv(100, 0, 64, 64), base(), copiaXfb();
        };
        for (int i = 0; i < 40; i++) conPaso(), cuadroListo();
        if (fuera) uvSi(), tex(0, dir, 64, 64, 6), quadUv(100, 0, 64, 64), base(), copiaXfb(), cuadroListo();
        conPaso();
        quad(0, 0, 640, 456, 0x808080FF), copiaXfb();
        tuna_gx_flush();
        cola.esperarEntregas();
        VER(cola.pendientes() == (fuera ? 2 : 1), "fuera %d: pendientes %d", fuera, cola.pendientes());
        cuadroListo();
    }
}

// Las formas de mandar los dibujos a GL (Pintor::Ajuste) no cambian ni un píxel: cuadros al
// azar que pintan en la franja, copian, borran y leen lo copiado, con cada combinación.
static void leerCopia(u32 dir, std::vector<u8>& px) {
    int w = 0, h = 0;
    const GLuint t = pintor().texturaCopia(dir, &w, &h);
    if (!t) return;
    GLuint f;
    glGenFramebuffers(1, &f), glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    const size_t a = px.size();
    px.resize(a + size_t(w) * size_t(h) * 4 + 8);
    memcpy(&px[a], &w, 4), memcpy(&px[a + 4], &h, 4);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, &px[a + 8]);
    glBindFramebuffer(GL_FRAMEBUFFER, 0), glDeleteFramebuffers(1, &f);
}
// Con `exacto`, una textura cae siempre texel a píxel: sin interpolar, la posición en la que
// se pinta no puede cambiar ni un redondeo.
static void cuadroFranja(std::mt19937& r, bool caotico, bool exacto) {
    auto al = [&](int n) { return int(r() % u32(n)); };
    auto estado = [&](int pf) {
        bp(0x43, u32(pf));
        const bool mezcla = al(3) == 0;
        bp(0x41, 0x18 | (mezcla ? 1u | u32(al(8)) << 5 | u32(al(8)) << 8 : 0) | (al(8) == 0 ? 1u << 11 : 0));
        bp(0x40, al(3) == 0 ? 1u | u32(caotico ? al(8) : 7) << 1 | u32(al(2)) << 4 : 0);
        bp(0x42, al(9) == 0 ? 0x100u | u32(al(256)) : 0);
    };
    auto pinta = [&](float x, float y, float w, float h) {
        if (al(2)) uvSi(), tex(0, 0x40000 + u32(al(12)) * 0x4000, 32, 32, 6, exacto ? 0 : 1 << 4 | 4 << 5), exacto ? quadUv(x, y, w, h, r() | 0x40, 0, 0) : quadUv(x, y, w, h, r() | 0x40);
        else xf(0x1018, {0, 0}), xf(0x103F, {0}), cp(0x60, 0), bp(0x00, 1 << 4), bp(0x28, 7 << 7), bp(0xC0, tevC({15, 15, 15, 10})), bp(0xC1, tevA({7, 7, 7, 5})), quad(x, y, w, h, r(), -float(al(100)) / 100);
    };
    base();
    int pf = caotico ? al(2) : al(5) == 0;
    vista(0, 456, 640, 72), recorte(0, 456, 640, 72), orto(640, 72);
    const int grupos = 6 + al(6);
    u32 dir = 0;
    for (int g = 0; g < grupos; g++) {
        // Todos en el mismo trozo, o cada uno en el suyo y las copias seguidas.
        const bool mismo = al(2);
        const int n = 1 + al(5), lado = 8 << al(3);
        std::vector<int> px;
        if (caotico && al(4) == 0) pf = al(2);
        auto copia = [&](int x) {
            const u32 fmt = al(4) ? 6u : (const u32[]){4, 5, 0, 3, 1}[al(5)];
            const bool filtro = al(15) == 0;
            if (caotico && al(3) == 0) colorBorrado(r(), r() & 0xFFFFFF);
            else if (!caotico) colorBorrado(0x000000FF);
            bp(0x41, 0x18), bp(0x40, al(6) ? 0x10 : 0), bp(0x43, u32(pf));
            bp(0x53, filtro ? 8 | 8 << 6 | 10 << 12 | 12 << 18 : 21 << 12 | 22 << 18), bp(0x54, filtro ? 10 | 8 << 6 | 8 << 12 : 21);
            copiaTex(x, 456, lado, lado, 0x40000 + (caotico ? u32(al(12)) : dir++ % 12) * 0x4000, fmt, al(8) != 0, al(12) == 0);
        };
        for (int i = 0; i < n; i++) {
            const int x = mismo ? 0 : i * lado;
            const int dib = 1 + al(3);
            for (int k = 0; k < dib; k++) {
                estado(pf);
                if (caotico && al(10) == 0) pinta(float(al(200)), float(al(40)), float(al(100) + 1), float(al(30) + 1));
                else if (al(2)) pinta(float(x), 0, float(lado), float(lado));
                else recorte(x, 456, lado, lado), pinta(float(x - al(5)), float(-al(5)), float(lado + al(9)), float(lado + al(9))), recorte(0, 456, 640, 72);
            }
            mismo ? copia(x) : px.push_back(x);
        }
        for (int x : px) copia(x);
        if (al(4) == 0) {  // la escena lee lo que hay hasta ahora
            estado(pf), vista(0, 0, 640, 456), recorte(0, 0, 640, 456), orto(640, 456);
            pinta(float(al(600)), float(al(400)), 40, 40);
            if (caotico && al(3) == 0) recorte(0, 0, 640, 528), pinta(float(al(600)), 440, 40, 30);
            if (al(3) == 0) copiaTex(al(100), al(100), 32, 32, 0x40000 + u32(al(12)) * 0x4000, 6, al(2));
            vista(0, 456, 640, 72), recorte(0, 456, 640, 72), orto(640, 72);
        }
    }
    bp(0x53, 21 << 12 | 22 << 18), bp(0x54, 21), bp(0x43, u32(pf)), bp(0x40, 0), bp(0x41, 0x18), bp(0x42, 0);
    vista(0, 0, 640, 456), recorte(0, 0, 640, 456), orto(640, 456), uvSi();
    for (int i = 0; i < 12; i++) tex(0, 0x40000 + u32(i) * 0x4000, 32, 32, 6), quadUv(float(i % 4) * 150, float(i / 4) * 140, 130, 130);
    copiaXfb();
}
static void mismaImagen(int casos, bool exacto) {
    printf("formas de mandar los dibujos: %d partidas al azar, %s\n", casos, exacto ? "sin interpolar (iguales byte a byte)" : "con texturas estiradas");
    const u32 antes = pintor().ajustes;
    u32 directas = 0, pases[2] = {}, distintos = 0, bytes = 0;
    int peor = 0;
    pintor().escala(1);
    for (int caso = 0; caso < casos; caso++) {
        std::vector<u8> ref;
        for (u32 aj : {0u, u32(Pintor::AJ_RANGO), u32(Pintor::AJ_BASE), u32(Pintor::AJ_PASES), u32(Pintor::AJ_TODO)}) {
            pintor().ajustes = aj;
            limpiar();
            std::vector<u8> v;
            for (int c = 0; c < 4; c++) {
                // El segundo y el tercero, iguales: ahí actúa la franja repetida.
                std::mt19937 r(u32(caso * 16 + (c == 2 ? 1 : c)));
                cuadroFranja(r, caso % 3 == 2, exacto);
                auto im = cuadroListo();
                v.insert(v.end(), im.px.begin(), im.px.end());
                for (u32 k = 0; k < 12; k++) leerCopia(0x40000 + k * 0x4000, v);
                if (aj == Pintor::AJ_PASES) directas += pintor().cuenta.directas, pases[1] += pintor().cuenta.pases;
                if (!aj) pases[0] += pintor().cuenta.pases;
            }
            if (!aj) ref = std::move(v);
            else if (v != ref) {
                int mas = v.size() == ref.size() ? 0 : 255;
                for (size_t i = 0; i < v.size() && mas < 255; i++)
                    if (v[i] != ref[i]) mas = std::max(mas, abs(v[i] - ref[i])), bytes++;
                peor = std::max(peor, mas);
                if (distintos++ < 5) printf("  partida %d, ajuste %u: hasta %d de diferencia\n", caso, aj, mas);
            }
        }
    }
    printf("  %u copias pintadas directamente; pases %u -> %u; %u distintas (%u bytes, hasta %d)\n", directas, pases[0], pases[1], distintos, bytes, peor);
    VER(!glGetError(), "error de GL");
    // Interpolar en otra posición de pantalla redondea distinto: un par de niveles como mucho.
    VER(exacto ? !distintos : peor <= 4, "%u partidas distintas, hasta %d", distintos, peor);
    VER(directas > u32(casos) * 4, "casi ninguna copia fue directa: la prueba no prueba nada");
    pintor().ajustes = antes;
}

// Escenas con cientos de dibujos repetidos (hierba, partículas, un minimapa) entre otros que
// no se dejan unir. Unidos o no, la imagen es la misma.
static void cuadroRepetido(std::mt19937& r) {
    auto al = [&](int n) { return int(r() % u32(n)); };
    auto fl = [&](float a, float b) { return a + (b - a) * float(r() % 1000) / 999; };
    base();
    for (int i = 0; i < 64 * 64 * 2; i++) ram[0x80000 + i] = u8(r());
    // Mallas de varios tamaños: índices de 16 bits a un arreglo de posiciones.
    std::vector<std::vector<std::vector<float>>> formas;
    for (int m = 0; m < 6; m++) {
        std::vector<std::vector<float>> q;
        const int n = (const int[]){4, 12, 48, 60, 144, 240}[m];
        for (int i = 0; i < n; i += 4) {
            const float x = fl(-1, 1), y = fl(-1, 1), z = fl(-1, 1), w = fl(.2f, 1);
            q.push_back({x, y, z}), q.push_back({x + w, y, z}), q.push_back({x + w, y + w, z}), q.push_back({x, y + w, z});
        }
        formas.push_back(q);
    }
    for (int i = 0; i < 2; i++) {  // dos luces
        xff(0x600 + 16 * i, {0, 0, 0, 0, 1, 0, 0, 1, 0, .0f, fl(-5, 5), fl(-5, 5), fl(-5, 5), 0, 0, 1});
        xf(0x603 + 16 * i, {u32(r()) | 0xFF});
    }
    const int tandas = 6 + al(8);
    for (int t = 0; t < tandas; t++) {
        const bool tres = al(4) != 0, luz = tres && al(3) == 0, conTex = al(2), mallas = al(2), variada = al(4) == 0;
        const int pf = al(6) ? 1 : 0;
        bp(0x43, u32(pf));
        vista(0, 0, 640, 456), recorte(0, 0, 640, 456);
        if (tres) persp(1, 1.4f, 1, 1000);
        else orto(640, 456);
        // Vértice: posición float, normal con luz, color, y textura a veces.
        cp(0x50, 1u << 9 | (luz ? 1u << 11 : 0) | 1u << 13), cp(0x60, conTex);
        cp(0x70, 1 | 4 << 1 | 4 << 10 | 1 << 13 | 5 << 14 | 1 << 21 | 4 << 22 | 1u << 30);
        xf(0x103F, {u32(conTex)}), xf(0x1040, {5 << 7}), xf(0x1018, {60u << 6, 0}), identidad(60);
        xf(0x100A, {0x202020FF, 0x202020FF, 0xFFFFFFFF, 0xFFFFFFFF});
        const u32 canal = luz ? 1u | 2 | 3u << 2 | 2u << 7 | 1u << 9 | 1u << 10 : 1u;
        xf(0x100E, {canal, 1, 1, 1});
        // Dos etapas: textura o color por constante, y un registro sumado.
        const int etapas = 1 + al(2);
        bp(0x00, u32(conTex) | 1 << 4 | u32(etapas - 1) << 10);
        bp(0x28, (conTex ? 0u | 0 << 3 | 1 << 6 | 0 << 7 : 7u | 0 << 7) | (7u | 0 << 7) << 12);
        const u32 b = al(3) == 0 ? 14u : 10u;
        bp(0xC0, tevC({15, conTex ? 8u : 12u, b, 15})), bp(0xC1, tevA({7, conTex ? 4u : 5u, al(2) ? 6u : 5u, 7}));
        bp(0xC2, tevC({0, al(2) ? 2u : 4u, al(2) ? 14u : 10u, 15})), bp(0xC3, tevA({7, 7, 7, 0}));
        bp(0xF6, 0x4 | 12u << 4 | 28u << 9 | u32(12 + al(4)) << 14 | 28u << 19);
        const bool mezcla = al(2);
        bp(0x41, 0x18 | (mezcla ? 1u | u32(4 + al(2)) << 8 | u32(1 + al(5)) << 5 : 0));
        bp(0x40, tres ? 1u | 3 << 1 | u32(!mezcla) << 4 : 0);
        const bool recorta = al(3) == 0;
        bp(0xF3, recorta ? 0x260000u | 100 : 0x3F0000);
        if (conTex) tex(0, 0x80000 + u32(al(2)) * 0x800, 32, 32, 4, 1 << 4 | 4 << 5);
        const int veces = 1 + al(mallas ? 90 : 150), forma = mallas ? 2 + al(4) : al(2);
        for (int i = 0; i < veces; i++) {
            const float a = fl(0, 6.28f), s = tres ? fl(.3f, 1.5f) : fl(5, 30);
            matriz(0, {s * cosf(a), -s * sinf(a), 0, tres ? fl(-8, 8) : fl(0, 640), s * sinf(a), s * cosf(a), 0, tres ? fl(-6, 6) : fl(0, 456), 0, 0, s, tres ? fl(-25, -8) : 0});
            if (luz) xff(0x400, {cosf(a), -sinf(a), 0, sinf(a), cosf(a), 0, 0, 0, 1});
            if (al(3) == 0) regTev(1, al(256), al(256), al(256), al(256));
            if (al(3) == 0) regTev(al(4), al(256), al(256), al(256), al(256), true);
            // Cambios a mitad de la tanda que obligan a cortarla.
            if (recorta && al(12) == 0) bp(0xF3, 0x260000u | u32(al(200)));
            if (luz && al(12) == 0) xf(0x603 + 16 * u32(al(2)), {u32(r()) | 0xFF});
            if (al(25) == 0) bp(0xC2, tevC({0, al(2) ? 2u : 4u, al(2) ? 14u : 10u, 15}));
            if (al(40) == 0) bp(0x42, al(2) ? 0x100u | 77 : 0);
            if (al(30) == 0 && conTex) tex(0, 0x80000 + u32(al(2)) * 0x800, 32, 32, 4, 1 << 4 | 4 << 5);
            const auto& f = formas[size_t(variada ? al(6) : forma)];
            b8(0x80), b16(u16(f.size()));
            u32 tono = 0x80FF40C0;
            for (size_t v = 0; v < f.size(); v++) {
                for (float x : f[v]) bf(x);
                if (luz) bf(0), bf(.6f), bf(.8f);
                b32(tono = tono * 1103515245u + 12345u);
                if (conTex) bf(float(v % 4 == 1 || v % 4 == 2)), bf(float(v % 4 > 1));
            }
        }
        bp(0x42, 0);
        if (al(5) == 0) copiaTex(al(300), al(200), 64, 64, 0x90000, 6, al(2));
    }
    bp(0x43, 1), copiaXfb();
}
static void unirNoCambia(int casos) {
    printf("unir dibujos repetidos: %d partidas al azar\n", casos);
    const u32 antes = pintor().ajustes;
    u32 sin = 0, con = 0, distintas = 0, unidos = 0, rep = 0;
    int peor = 0;
    for (int caso = 0; caso < casos; caso++) {
        pintor().escala(caso & 1 ? .9f : 1.f);
        std::vector<u8> ref;
        for (u32 aj : {0u, u32(Pintor::AJ_UNIR), u32(Pintor::AJ_TODO)}) {
            pintor().ajustes = aj, unirActivo = aj & Pintor::AJ_UNIR;
            limpiar();
            std::vector<u8> v;
            for (int c = 0; c < 3; c++) {
                // El mismo dos veces: la primera pide los shaders y la segunda ya une.
                std::mt19937 r(u32(caso * 8 + c / 2));
                cuadroRepetido(r);
                auto im = cuadroListo();
                v.insert(v.end(), im.px.begin(), im.px.end());
                leerCopia(0x90000, v);
                if (!aj) sin += pintor().cuenta.dibujos;
                else if (aj == Pintor::AJ_UNIR) {
                    con += pintor().cuenta.dibujos, unidos += pintor().cuenta.unidos;
                    for (const Dibujo& d : ultimoCuadro->dibujos) rep += d.instancias > 1;
                }
            }
            if (!aj) ref = std::move(v);
            else if (v != ref) {
                int mas = v.size() == ref.size() ? 0 : 255, nb = 0;
                for (size_t i = 0; i < v.size() && i < ref.size(); i++) mas = std::max(mas, abs(v[i] - ref[i])), nb += v[i] != ref[i];
                peor = std::max(peor, mas);
                if (distintas++ < 6) printf("  partida %d, ajuste %u: %d bytes, hasta %d\n", caso, aj, nb, mas);
            }
        }
    }
    printf("  %u dibujos -> %u (%u unidos, %u mallas repetidas); %u distintas, hasta %d\n", sin, con, unidos, rep, distintas, peor);
    VER(!distintas && !glGetError(), "%u partidas distintas", distintas);
    VER(con * 2 < sin && rep > u32(casos), "casi no une: la prueba no prueba nada");
    pintor().ajustes = antes, unirActivo = antes & Pintor::AJ_UNIR;
    pintor().escala(1);
}

// BIZNAGA_BANCO=1: medir no deja nada cambiado en GL ni en la imagen.
static void bancoNoEstorba() {
    puts("medir el hilo de dibujo no cambia la imagen");
    const u32 antes = pintor().ajustes;
    auto uno = [&](int c) {
        std::mt19937 r(u32(c % 5) + 900);
        base();
        for (int i = 0; i < 320; i++) bp(0x42, i & 1 ? 0x100 : 0), quad(float(i % 64) * 10, float(i / 64) * 10, 8, 8, r());
        cuadroFranja(r, false, true);
        return cuadroListo();
    };
    limpiar();
    std::vector<Imagen2> ref;
    for (int c = 0; c < 10; c++) ref.push_back(uno(c));
    setenv("BIZNAGA_BANCO", "2", 1), setenv("TUNA_GAMEDIR", "/tmp", 1);
    banco.iniciar();
    VER(banco.activo && !glGetError(), "el ensayo del driver dejó un error");
    limpiar();
    int mal = 0;
    for (int c = 0; c < 260; c++) {
        std::mt19937 r(u32(c % 5) + 900);
        base();
        for (int i = 0; i < 320; i++) bp(0x42, i & 1 ? 0x100 : 0), quad(float(i % 64) * 10, float(i / 64) * 10, 8, 8, r());
        cuadroFranja(r, false, true);
        tuna_gx_flush();
        auto q = cola.tomar();
        banco.antesDePintar(*q);
        pintor().pintar(q);
        banco.despuesDePintar(*q, pintor().cuenta);
        Imagen2 im;
        pintor().leer(im.px, im.w, im.h);
        if (c >= 5) mal += im.px != ref[size_t(5 + c % 5)].px;
    }
    banco.informe();
    banco.activo = false, cronos.mide = false, unsetenv("BIZNAGA_BANCO");
    VER(!mal && !glGetError(), "%d cuadros distintos", mal);
    unirActivo = antes & Pintor::AJ_UNIR;
    pintor().ajustes = antes;
}

int main(int argc, char** argv) {
    setenv("BIZNAGA_SHADERS_ESPERA", "1", 1);
    setvbuf(stdout, nullptr, _IOLBF, 0);
    if (!contextoSinVentana()) return puts("sin EGL"), 77;
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0);
    tuna_gx_init();
    if (!pintor().iniciar(getenv("CACHE"))) return puts("no arrancó"), 1;
    if (getenv("SOLO_AJUSTES")) return mismaImagen(atoi(getenv("SOLO_AJUSTES")), true), mismaImagen(atoi(getenv("SOLO_AJUSTES")), false), unirNoCambia(atoi(getenv("SOLO_AJUSTES"))), bancoNoEstorba(), pintor().cerrar(), fallos ? 1 : 0;
    orientacion();
    texturasGx();
    alfaYNiebla();
    mallas3d();
    pielYEnvmap();
    matrizPorVertice();
    mapaDeLuzEsfera();
    cuadroDescartado();
    paletaMem2();
    puts("agua: refracción de la pantalla con olas");
    for (float e : {1.f, .8f})
        for (bool ss : {true, false})
            for (int b : {0, 1})
                for (int fm : {0, 1}) aguaRefractada(e, ss, b, fm);
    for (float e : {1.f, .9f}) reposicionEstrecha(e);
    cambioDeEscala();
    franja();
    alternas();
    formatosEfb();
    copiasZ();
    resolucion();
    colaCuadros();
    efectos();
    anchoDelJuego();
    for (float e : {1.f, .9f, .8f, .7f}) restauraEfb(e);
    copiasDeDosCanales();
    cuadrosAtrasados();
    esperasDeGpu();
    for (float e : {1.f, .9f}) profundidadEnAlfa(e);
    videoThp();
    mismaImagen(60, true), mismaImagen(60, false);
    unirNoCambia(40);
    bancoNoEstorba();
    const int casos = argc > 1 ? atoi(argv[1]) : 480;
    tevAzar(casos);
    puts("lo mismo, redondeando a media precisión como la Mali");
    emularFp16 = true;
    pintor().olvidarProgramas();
    tevAzar(casos);
    emularFp16 = false;
    VER(glGetError() == GL_NO_ERROR, "error GL");
    pintor().cerrar();
    printf(fallos ? "%d FALLOS\n" : "TODO BIEN\n", fallos);
    return fallos != 0;
}
