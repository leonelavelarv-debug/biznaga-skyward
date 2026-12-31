#pragma once
// Accesos a la memoria del juego con la dirección compartida. Va después de biznaga_decimales.h y,
// como él, solo se incluye al compilar las funciones más usadas.
//
// El traductor escribe cada acceso como «registro + desplazamiento» en 32 bits y luego suma la
// base de la memoria. Como esa suma podría dar la vuelta, el compilador la repite en cada campo de
// un mismo objeto: cuatro instrucciones para leer un entero y siete para guardarlo. Aquí la base se
// suma al registro una sola vez y el desplazamiento va dentro de la instrucción. orden.py cambia
// el texto `(r4 + 8)` por `bz_mem::D<8>{r4}`; todo lo demás sale de los tipos.
//
// Solo cambia algo si registro + desplazamiento pasa de 4 GiB, que en la Wii es un acceso
// inválido. Con desplazamiento negativo y fuera de la pila se deja la suma de siempre, para que un
// puntero nulo siga cayendo en el mismo sitio.
#include "biznaga_decimales.h"

#if defined(__aarch64__) && defined(__clang__) && defined(MKW_GUEST_FLAT_FIXED_PAGE_SIZE)
namespace bz_mem {
// Pila: la dirección sale de r1, que nunca es nulo.
template <int N, bool Pila = false> struct D {
    uint32_t r;
    BZ_YA operator uint32_t() const { return r + uint32_t(N); }
};
using bz_dec::sitio;
static_assert(GuestFlat::kFixedFlatGuestBase == 0x1000000000u);
// En ensamblador para que el compilador no junte la base con el desplazamiento: saldría una
// constante de dos instrucciones por campo. Sin «volatile», así que sí reutiliza el resultado.
BZ_YA uint8_t* base(uint32_t r) {
    uint8_t* h;
    __asm__("orr %0, %1, #0x1000000000" : "=r"(h) : "r"(uint64_t(r)));
    return h;
}
template <int N, bool Pila> BZ_YA uint8_t* sitio(D<N, Pila> d) {
    if constexpr (N >= 0 || Pila) return base(d.r) + N;
    else return MKW_FLAT_GUEST_BASE + uint32_t(d);
}
// Los registros de la GPU están en 0xCC000000..0xCDFFFFFF. Ese bit no lo tiene ninguna dirección
// de la RAM ni de la caché bloqueada, así que basta con mirarlo. Con un desplazamiento de 16 bits,
// si el resultado cae en la GPU el registro también lo tiene: de 0xCBFF8000 a 0xCE007FFF.
constexpr uint32_t kGpu = 1u << 27;
BZ_YA bool quizaGpu(uint32_t p) { return p & kGpu; }
template <int N, bool Pila> BZ_YA bool quizaGpu(D<N, Pila> d) {
    static_assert(N >= -32768 && N <= 32767);
    return !Pila && (d.r & kGpu);
}
template <int N, bool Pila> BZ_YA bool cercaGpu(D<N, Pila> d) { return quizaGpu(d); }
// Con ese bit, lo decide todo la función de WiiCompiled.
__attribute__((noinline, cold)) inline void lejos8(uint32_t p, uint8_t v) { MemoryInline::FlatWrite8(p, v); }
__attribute__((noinline, cold)) inline void lejos16(uint32_t p, uint16_t v) { MemoryInline::FlatWrite16(p, v); }
__attribute__((noinline, cold)) inline void lejos32(uint32_t p, uint32_t v) { MemoryInline::FlatWrite32(p, v); }
__attribute__((noinline, cold)) inline void lejos64(uint32_t p, double v) { MemoryInline::FlatWriteFloat64(p, v); }
__attribute__((noinline, cold)) inline void lejosF(uint32_t p, double v) { MemoryInline::BzFlatWriteFloat32(p, v); }
template <int N, bool Pila> BZ_YA void guardaLejos(D<N, Pila> d, double v) { lejosF(d, v); }

template <typename T> BZ_YA T saca(const uint8_t* h) { T v; std::memcpy(&v, h, sizeof v); return v; }
template <typename T> BZ_YA void mete(uint8_t* h, T v) { std::memcpy(h, &v, sizeof v); }
} // namespace bz_mem

namespace MemoryInline {
template <typename A> BZ_YA uint8_t BzFlatRead8(A a) { return *bz_mem::sitio(a); }
template <typename A> BZ_YA uint16_t BzFlatRead16(A a) { return __builtin_bswap16(bz_mem::saca<uint16_t>(bz_mem::sitio(a))); }
template <typename A> BZ_YA uint32_t BzFlatRead32(A a) { return __builtin_bswap32(bz_mem::saca<uint32_t>(bz_mem::sitio(a))); }
// Los decimales se dan la vuelta en su propio registro, sin pasar por uno entero.
template <typename A> BZ_YA float BzFlatReadFloat32(A a) {
    const uint32x2_t v = vset_lane_u32(bz_mem::saca<uint32_t>(bz_mem::sitio(a)), vdup_n_u32(0), 0);
    return vget_lane_f32(vreinterpret_f32_u8(vrev32_u8(vreinterpret_u8_u32(v))), 0);
}
template <typename A> BZ_YA double BzFlatReadFloat64(A a) {
    return vget_lane_f64(vreinterpret_f64_u8(vrev64_u8(bz_mem::saca<uint8x8_t>(bz_mem::sitio(a)))), 0);
}
template <typename A> BZ_YA void BzFlatWrite8(A a, uint8_t v) {
    if (BZ_CASI_NUNCA(bz_mem::quizaGpu(a))) return bz_mem::lejos8(a, v);
    *bz_mem::sitio(a) = v;
}
template <typename A> BZ_YA void BzFlatWrite16(A a, uint16_t v) {
    if (BZ_CASI_NUNCA(bz_mem::quizaGpu(a))) return bz_mem::lejos16(a, v);
    bz_mem::mete(bz_mem::sitio(a), __builtin_bswap16(v));
}
template <typename A> BZ_YA void BzFlatWrite32(A a, uint32_t v) {
    if (BZ_CASI_NUNCA(bz_mem::quizaGpu(a))) return bz_mem::lejos32(a, v);
    bz_mem::mete(bz_mem::sitio(a), __builtin_bswap32(v));
}
template <typename A> BZ_YA void BzFlatWriteFloat64(A a, double v) {
    if (BZ_CASI_NUNCA(bz_mem::quizaGpu(a))) return bz_mem::lejos64(a, v);
    bz_mem::mete(bz_mem::sitio(a), vrev64_u8(vreinterpret_u8_f64(vdup_n_f64(v))));
}
template <typename A> BZ_YA void BzFlatWriteRam8(A a, uint8_t v) { *bz_mem::sitio(a) = v; }
template <typename A> BZ_YA void BzFlatWriteRam16(A a, uint16_t v) { bz_mem::mete(bz_mem::sitio(a), __builtin_bswap16(v)); }
template <typename A> BZ_YA void BzFlatWriteRam32(A a, uint32_t v) { bz_mem::mete(bz_mem::sitio(a), __builtin_bswap32(v)); }
template <typename A> BZ_YA void BzFlatWriteRamFloat64(A a, double v) { bz_mem::mete(bz_mem::sitio(a), vrev64_u8(vreinterpret_u8_f64(vdup_n_f64(v)))); }
} // namespace MemoryInline
#define FlatRead8 BzFlatRead8
#define FlatRead16 BzFlatRead16
#define FlatRead32 BzFlatRead32
#define FlatReadFloat32 BzFlatReadFloat32
#define FlatReadFloat64 BzFlatReadFloat64
#define FlatWrite8 BzFlatWrite8
#define FlatWrite16 BzFlatWrite16
#define FlatWrite32 BzFlatWrite32
#define FlatWriteFloat64 BzFlatWriteFloat64
#define FlatWriteRam8 BzFlatWriteRam8
#define FlatWriteRam16 BzFlatWriteRam16
#define FlatWriteRam32 BzFlatWriteRam32
#define FlatWriteRamFloat64 BzFlatWriteRamFloat64
#endif
