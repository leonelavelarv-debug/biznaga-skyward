// Tipos, registro y utilidades comunes de Biznaga.
#pragma once
#include <stdint.h>
#include <string.h>

#include <cmath>
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
#include <arm_acle.h>
#endif

namespace bz {
using u8 = uint8_t;
using s8 = int8_t;
using u16 = uint16_t;
using s16 = int16_t;
using u32 = uint32_t;
using s32 = int32_t;
using u64 = uint64_t;

// El EFB de la Wii. Las filas 456..527 nunca llegan a la pantalla: el juego
// las usa de borrador (EGG dibuja ahí sus mapas de luz de 32x32).
constexpr int kEfbAncho = 640, kEfbAlto = 528, kEscenaAlto = 456;
constexpr int kTallerAlto = kEfbAlto - kEscenaAlto;

inline u16 be16(const u8* p) { return u16(p[0] << 8 | p[1]); }
inline u32 be32(const u8* p) {
    u32 v;
    memcpy(&v, p, 4);
    return __builtin_bswap32(v);
}
inline float comoFloat(u32 v) {
    float f;
    memcpy(&f, &v, 4);
    return f;
}
inline u32 comoU32(float f) {
    u32 v;
    memcpy(&v, &f, 4);
    return v;
}

// Huella de 64 bits. En la Cortex-A53 usa las instrucciones CRC32 en dos
// carriles; en la PC, una mezcla por multiplicación. Los valores no se
// comparan entre máquinas.
inline u64 huella(const void* datos, size_t n, u64 semilla = 0x9E3779B97F4A7C15ull) {
    const u8* p = static_cast<const u8*>(datos);
#if defined(__aarch64__) && defined(__ARM_FEATURE_CRC32)
    u32 a = u32(semilla), b = u32(semilla >> 32) ^ u32(n);
    for (; n >= 16; n -= 16, p += 16) {
        u64 x, y;
        memcpy(&x, p, 8);
        memcpy(&y, p + 8, 8);
        a = __crc32cd(a, x);
        b = __crc32cd(b, y ^ (x << 17 | x >> 47));
    }
    for (; n >= 8; n -= 8, p += 8) {
        u64 x;
        memcpy(&x, p, 8);
        a = __crc32cd(a, x);
        b = __crc32d(b, x);
    }
    for (; n; n--, p++) a = __crc32cb(a, *p), b = __crc32b(b, *p);
    return u64(b) << 32 | a;
#else
    u64 h = semilla ^ (n * 0xFF51AFD7ED558CCDull);
    auto mezcla = [](u64 x) {
        x ^= x >> 32;
        x *= 0xD6E8FEB86659FD93ull;
        return x ^ (x >> 29);
    };
    for (; n >= 8; n -= 8, p += 8) {
        u64 x;
        memcpy(&x, p, 8);
        h = mezcla(h ^ x) * 0x9FB21C651E98DF25ull;
    }
    u64 x = 0;
    if (n) memcpy(&x, p, n);
    return mezcla(h ^ x);
#endif
}

long long ahoraNs();
void registro(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
// Variable de entorno como número (o `def` si falta o está vacía).
int opcion(const char* nombre, int def);
const char* opcionTexto(const char* nombre, const char* def);

struct Rect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool vacio() const { return x1 <= x0 || y1 <= y0; }
    bool contiene(const Rect& o) const { return o.x0 >= x0 && o.y0 >= y0 && o.x1 <= x1 && o.y1 <= y1; }
    bool toca(const Rect& o) const { return x0 < o.x1 && o.x0 < x1 && y0 < o.y1 && o.y0 < y1; }
    Rect corte(const Rect& o) const {
        Rect r{x0 > o.x0 ? x0 : o.x0, y0 > o.y0 ? y0 : o.y0, x1 < o.x1 ? x1 : o.x1, y1 < o.y1 ? y1 : o.y1};
        if (r.x1 < r.x0) r.x1 = r.x0;
        if (r.y1 < r.y0) r.y1 = r.y0;
        return r;
    }
};
}  // namespace bz
