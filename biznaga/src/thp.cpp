// THP: JPEG base 4:2:0 sin bytes de relleno tras 0xFF y sin marcas RST en el
// flujo. Escrito para la A53: Huffman con tabla de 9 bits y transformada AAN
// de 8 columnas a la vez con vectores del compilador (NEON).
#include "thp.h"

#include <math.h>

#include <memory>

namespace bz {
namespace {
typedef float F8 __attribute__((vector_size(32), aligned(16)));
typedef s32 I8x __attribute__((vector_size(32), aligned(16)));

constexpr u8 kZigzag[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
                            35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
constexpr double kAan[8] = {1.0, 1.387039845, 1.306562965, 1.175875602, 1.0, 0.785694958, 0.541196100, 0.275899379};

struct Huffman {
    u16 rapida[512];   // largo << 8 | símbolo; 0 si el código pasa de 9 bits
    s32 maximo[18];    // último código de cada largo, alineado a 16 bits
    s32 resta[17];
    u8 valor[256];
    bool vale = false;
    bool armar(const u8* cuentas, const u8* v, int total) {
        memcpy(valor, v, size_t(total));
        memset(rapida, 0, sizeof rapida);
        u32 codigo = 0;
        int k = 0;
        for (int l = 1; l <= 16; l++) {
            resta[l] = k - s32(codigo);
            for (int i = 0; i < cuentas[l - 1]; i++, k++, codigo++) {
                if (codigo >= 1u << l) return false;
                if (l <= 9)
                    for (u32 j = codigo << (9 - l), f = j + (1u << (9 - l)); j < f; j++) rapida[j] = u16(l << 8 | valor[k]);
            }
            maximo[l] = cuentas[l - 1] ? s32(codigo << (16 - l)) : 0;  // límite exclusivo
            codigo <<= 1;
        }
        maximo[17] = 0x7FFFFFFF;
        return vale = true;
    }
};

struct Bits {
    const u8 *p, *fin;
    u64 v = 0;  // los bits válidos, arriba
    int n = 0;
    inline void llenar() {
        if (p + 8 <= fin) {  // ocho bytes de una vez
            u64 x;
            memcpy(&x, p, 8);
            x = __builtin_bswap64(x);
            v |= x >> n;
            p += (63 - n) >> 3;
            n |= 56;
            return;
        }
        while (n <= 56) v |= u64(p < fin ? *p : 0) << (56 - n), p++, n += 8;
    }
    inline u32 ver(int k) const { return u32(v >> (64 - k)); }
    inline void saltar(int k) { v <<= k, n -= k; }
    void alinear() { saltar(n & 7); }
    bool agotado() const { return p > fin + 16; }
};
inline int simbolo(Bits& b, const Huffman& h) {
    const u16 r = h.rapida[b.ver(9)];
    if (r) {
        b.saltar(r >> 8);
        return r & 255;
    }
    const s32 c = s32(b.ver(16));
    int l = 10;
    while (l < 17 && c >= h.maximo[l]) l++;
    if (l > 16) return -1;
    b.saltar(l);
    return h.valor[((c >> (16 - l)) + h.resta[l]) & 255];
}
inline int extender(Bits& b, int k) {
    const int x = int(b.ver(k));
    b.saltar(k);
    return x < 1 << (k - 1) ? x - (1 << k) + 1 : x;
}

struct Componente {
    int cuant = 0, dc = 0, ac = 0, previo = 0;
};
struct Estado {
    Huffman h[4][2];
    alignas(16) float q[4][64];
    bool hayQ[4] = {};
    Componente c[3];
    u32 ancho = 0, alto = 0, cadaRst = 0;
    const u8* datos = nullptr;
};

inline void trasponer(F8* m) {
    alignas(16) float a[64], b[64];
    memcpy(a, m, sizeof a);
    for (int i = 0; i < 8; i++)
        for (int j = 0; j < 8; j++) b[i * 8 + j] = a[j * 8 + i];
    memcpy(m, b, sizeof b);
}
// Una pasada AAN sobre las 8 columnas.
inline void pasada(F8* m) {
    F8 t0 = m[0], t1 = m[2], t2 = m[4], t3 = m[6];
    F8 t10 = t0 + t2, t11 = t0 - t2, t13 = t1 + t3, t12 = (t1 - t3) * 1.414213562f - t13;
    t0 = t10 + t13, t3 = t10 - t13, t1 = t11 + t12, t2 = t11 - t12;
    F8 t4 = m[1], t5 = m[3], t6 = m[5], t7 = m[7];
    const F8 z13 = t6 + t5, z10 = t6 - t5, z11 = t4 + t7, z12 = t4 - t7;
    t7 = z11 + z13;
    t11 = (z11 - z13) * 1.414213562f;
    const F8 z5 = (z10 + z12) * 1.847759065f;
    t10 = 1.082392200f * z12 - z5;
    t12 = -2.613125930f * z10 + z5;
    t6 = t12 - t7, t5 = t11 - t6, t4 = t10 + t5;
    m[0] = t0 + t7, m[7] = t0 - t7, m[1] = t1 + t6, m[6] = t1 - t6;
    m[2] = t2 + t5, m[5] = t2 - t5, m[4] = t3 + t4, m[3] = t3 - t4;
}
inline u8 acotar(int v) { return u8(v < 0 ? 0 : v > 255 ? 255 : v); }

// Coeficientes -> 8x8 píxeles, en dos baldosas: las filas 0-3 en `a` y las 4-7 en `b`.
void bloque(const s16* k, const float* q, int ultimo, u8* a, u8* b, bool conB) {
    if (!ultimo) {
        const u8 v = acotar(int(lrintf(float(k[0]) * q[0])) + 128);
        memset(a, v, 32);
        if (conB) memset(b, v, 32);
        return;
    }
    alignas(16) float f[64];
    for (int i = 0; i < 64; i++) f[i] = float(k[i]) * q[i];
    F8 m[8];
    memcpy(m, f, sizeof m);
    pasada(m), trasponer(m), pasada(m), trasponer(m);
    alignas(16) s32 x[64];
    for (int i = 0; i < 8; i++) {
        const I8x r = __builtin_convertvector(m[i] + 1024.5f, I8x) - (1024 - 128);
        memcpy(x + 8 * i, &r, 32);
    }
    for (int i = 0; i < 32; i++) a[i] = acotar(x[i]);
    if (conB) for (int i = 0; i < 32; i++) b[i] = acotar(x[32 + i]);
}

// Un bloque de coeficientes; devuelve la posición del último, o -1.
inline int leerBloque(Bits& b, Componente& c, const Huffman& dc, const Huffman& ac, s16* k) {
    memset(k, 0, 128);
    b.llenar();
    int s = simbolo(b, dc);
    if (s < 0 || s > 15) return -1;
    if (s) b.llenar(), c.previo += extender(b, s);
    k[0] = s16(c.previo);
    int ultimo = 0;
    for (int i = 1; i < 64; i++) {
        b.llenar();
        s = simbolo(b, ac);
        if (s < 0) return -1;
        const int bits = s & 15, ceros = s >> 4;
        if (!bits) {
            if (ceros != 15) break;
            i += 15;
            continue;
        }
        i += ceros;
        if (i > 63) return -1;
        k[kZigzag[i]] = s16(extender(b, bits));
        ultimo = i;
    }
    return ultimo;
}

int cabecera(Estado& e, const u8* p, size_t n) {
    const u8* fin = p + n;
    auto queda = [&](size_t k) { return size_t(fin - p) >= k; };
    while (true) {
        if (!queda(2)) return 3;
        if (*p++ != 255) return 3;
        while (queda(1) && *p == 255) p++;
        if (!queda(3)) return 3;
        const u8 m = *p++;
        if (m == 0xD8) continue;
        const size_t largo = size_t(p[0]) << 8 | p[1];
        if (largo < 2 || !queda(largo)) return 3;
        const u8 *q = p + 2, *f = p + largo;
        if (m == 0xC4) {
            while (q < f) {
                if (f - q < 17) return 3;
                const int id = q[0] & 15, ac = q[0] >> 4;
                int total = 0;
                for (int i = 1; i <= 16; i++) total += q[i];
                if (id > 3 || ac > 1 || total > 256 || f - q < 17 + total) return 3;
                if (!e.h[id][ac].armar(q + 1, q + 17, total)) return 3;
                q += 17 + total;
            }
        } else if (m == 0xDB) {
            while (q < f) {
                if (f - q < 65 || q[0] > 3) return 3;
                float* t = e.q[q[0]];
                for (int i = 0; i < 64; i++) t[kZigzag[i]] = q[1 + i];
                for (int i = 0; i < 64; i++) t[i] = float(double(t[i]) * kAan[i >> 3] * kAan[i & 7] / 8.0);
                e.hayQ[q[0]] = true;
                q += 65;
            }
        } else if (m == 0xC0) {
            if (f - q < 15) return 3;
            if (q[0] != 8) return 10;
            e.alto = u32(q[1]) << 8 | q[2], e.ancho = u32(q[3]) << 8 | q[4];
            if (q[5] != 3) return 12;
            for (int i = 0; i < 3; i++) {
                if (q[7 + 3 * i] != (i ? 0x11 : 0x22)) return 19;
                e.c[i].cuant = q[8 + 3 * i] & 3;
            }
        } else if (m == 0xDD) {
            if (f - q < 2) return 3;
            e.cadaRst = u32(q[0]) << 8 | q[1];
        } else if (m == 0xDA) {
            if (f - q < 10) return 3;
            if (q[0] != 3) return 12;
            for (int i = 0; i < 3; i++) {
                const u8 t = q[2 + 2 * i];
                e.c[i].dc = t >> 4 & 3, e.c[i].ac = t & 3;
                if (!e.h[e.c[i].dc][0].vale || !e.h[e.c[i].ac][1].vale || !e.hayQ[e.c[i].cuant]) return 15;
            }
            if (!e.ancho || !e.alto || e.ancho > 1024 || e.alto > 1024 || (e.ancho & 15)) return 11;
            e.datos = f;
            return 0;
        } else if ((m < 0xE0 || m > 0xEF) && m != 0xFE) {
            return 11;
        }
        p = f;
    }
}
}  // namespace

int thpMedir(const u8* d, size_t n, Thp& t) {
    static thread_local std::unique_ptr<Estado> e = std::make_unique<Estado>();
    *e = Estado{};
    const int r = cabecera(*e, d, n);
    t.ancho = e->ancho, t.alto = e->alto;
    return r;
}

int thpDecodificar(const u8* d, size_t n, u8* py, u8* pu, u8* pv) {
    static thread_local std::unique_ptr<Estado> pe = std::make_unique<Estado>();
    Estado& e = *pe;
    e = Estado{};
    if (const int r = cabecera(e, d, n)) return r;
    Bits b{e.datos, d + n};
    alignas(16) s16 k[64];
    const u32 w = e.ancho, filas = (e.alto + 15) / 16, cols = w / 16;
    // Paso entre filas de baldosas: 4 líneas del plano.
    const size_t sy = size_t(w) * 4, sc = size_t(w) * 2;
    const u32 bajoY = (e.alto + 3) / 4, bajoC = ((e.alto + 1) / 2 + 3) / 4;  // filas de baldosas que existen
    alignas(16) u8 basura[32];
    u32 faltan = e.cadaRst;
    for (u32 f = 0; f < filas; f++)
        for (u32 c = 0; c < cols; c++) {
            for (int i = 0; i < 6; i++) {
                Componente& o = e.c[i < 4 ? 0 : i - 3];
                const int u = leerBloque(b, o, e.h[o.dc][0], e.h[o.ac][1], k);
                if (u < 0 || b.agotado()) return 3;
                const bool luz = i < 4;
                const u32 t = luz ? f * 4 + u32(i >> 1) * 2 : f * 2, max = luz ? bajoY : bajoC;
                const size_t x = luz ? (size_t(c) * 2 + (i & 1)) * 32 : size_t(c) * 32;
                u8* base = (luz ? py : i == 4 ? pu : pv) + x + t * (luz ? sy : sc);
                bloque(k, e.q[o.cuant], u, t < max ? base : basura, base + (luz ? sy : sc), t + 1 < max);
            }
            if (e.cadaRst && --faltan == 0) {
                faltan = e.cadaRst;
                b.alinear();
                for (auto& o : e.c) o.previo = 0;
            }
        }
    return 0;
}
}  // namespace bz
