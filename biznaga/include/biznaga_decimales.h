#pragma once
// Coma flotante de las funciones más usadas del juego, con los casos raros fuera de línea.
//
// WiiCompiled reproduce el redondeo de la Wii con exactitud. Para eso mete en cada operación,
// en línea, lo que hace falta en casos que casi nunca se dan: multiplicadores con más de 24
// bits, empates de redondeo y resultados subnormales. Un fmadds ocupaba más de 250 bytes y de
// ellos se usan unos 60. En un procesador que espera más al código que a otra cosa, estorban.
//
// Aquí la operación comprueba si está en un caso raro y, si lo está, llama a la función de
// WiiCompiled de siempre. El resultado es el mismo bit a bit (prueba_decimales.cpp). Se incluye
// a la fuerza solo al compilar esas funciones: los nombres se cambian con macros y el runtime
// no se toca.
#include "guest_abi/guest_abi.h"

#include <cstring>

#if defined(__aarch64__) && defined(__clang__)
namespace bz_dec {
#define BZ_YA __attribute__((always_inline)) inline
#define BZ_RARO __attribute__((noinline, cold, preserve_all)) inline
#define BZ_CASI_NUNCA(x) __builtin_expect(!!(x), 0)

BZ_RARO double fmadds(double a, double c, double b) { return PpcFmaddsInline(a, c, b); }
BZ_RARO double fmsubs(double a, double c, double b) { return PpcFmsubsInline(a, c, b); }
BZ_RARO double fnmadds(double a, double c, double b) { return PpcFnmaddsInline(a, c, b); }
BZ_RARO double fnmsubs(double a, double c, double b) { return PpcFnmsubsInline(a, c, b); }
BZ_RARO double fmuls(double a, double c) { return PpcFmulsInline(a, c); }
BZ_RARO uint32_t bits(double v) { return MemoryInline::ConvertPpcDoubleToSingleBits(v); }

// Los 28 bits bajos a cero: no hay nada que redondear a 25 bits. Es así siempre que el valor
// viene de una operación o de una carga de simple precisión.
BZ_YA bool largo(double c) { return (PpcBitCastToU64Inline(c) & 0x0FFFFFFFull) != 0; }
// Justo a medio camino entre dos simples: hay que mirar qué se perdió antes.
BZ_YA bool empate(uint64_t r) { return (r & 0x1FFFFFFFull) == 0x10000000ull; }

BZ_YA double fmaddsYa(double a, double c, double b) {
    const double r = __builtin_fma(a, c, b);
    const uint64_t u = PpcBitCastToU64Inline(r);
    if (BZ_CASI_NUNCA(largo(c)) || BZ_CASI_NUNCA(empate(u))) return fmadds(a, c, b);
    return static_cast<double>(static_cast<float>(r));
}
BZ_YA double fmsubsYa(double a, double c, double b) {
    const double r = __builtin_fma(a, c, -b);
    const uint64_t u = PpcBitCastToU64Inline(r);
    if (BZ_CASI_NUNCA(largo(c)) || BZ_CASI_NUNCA(empate(u))) return fmsubs(a, c, b);
    return static_cast<double>(static_cast<float>(r));
}
// En las negadas, un NaN conserva su signo: al camino de siempre.
BZ_YA bool noNumero(uint64_t r) { return (r << 1) > 0xFFE0000000000000ull; }
BZ_YA double fnmaddsYa(double a, double c, double b) {
    const double r = __builtin_fma(a, c, b);
    const uint64_t u = PpcBitCastToU64Inline(r);
    if (BZ_CASI_NUNCA(largo(c)) || BZ_CASI_NUNCA(empate(u)) || BZ_CASI_NUNCA(noNumero(u))) return fnmadds(a, c, b);
    return static_cast<double>(-static_cast<float>(r));
}
BZ_YA double fnmsubsYa(double a, double c, double b) {
    const double r = __builtin_fma(a, c, -b);
    const uint64_t u = PpcBitCastToU64Inline(r);
    if (BZ_CASI_NUNCA(largo(c)) || BZ_CASI_NUNCA(empate(u)) || BZ_CASI_NUNCA(noNumero(u))) return fnmsubs(a, c, b);
    return static_cast<double>(-static_cast<float>(r));
}
BZ_YA double fmulsYa(double a, double c) {
    const double r = a * c;
    if (BZ_CASI_NUNCA(largo(c))) return fmuls(a, c);
    return static_cast<double>(static_cast<float>(r));
}
// La Wii descarta los subnormales antes de redondear. WiiCompiled lo comprueba en cada operación
// porque x86 redondea antes; ARM64 hace lo mismo que la Wii en cuanto FPCR.FZ está puesto, y
// MkwApplyHostNiMode lo pone y lo quita a la vez que ese modo. Aquí basta con convertir.
BZ_YA float simpleYa(double v) {
    return static_cast<float>(v);
}
// stfs: si pasar a simple y volver da lo mismo, los bits son los del simple. Subnormales, NaN y
// valores con más precisión no vuelven igual y van a la conversión de siempre. En ensamblador
// para que el compilador no deduzca que la ida y vuelta sobra.
BZ_YA uint32_t bitsYa(double v) {
    float s;
    uint64_t igual;   // comparado como entero: con fcmp un doble subnormal pasaría por cero
    __asm__("fcvt %s0, %d2\n\tfcvt d31, %s0\n\tcmeq d31, d31, %d2\n\tfmov %1, d31" : "=&w"(s), "=r"(igual) : "w"(v) : "v31");
    if (BZ_CASI_NUNCA(!igual)) return bits(v);
    return PpcBitCastToU32Inline(s);
}
// stfs de una mitad de pareja: ya es un simple, así que no hay nada que comprobar. La ida y
// vuelta se hace igual porque quita los subnormales y calla los NaN como la conversión de antes.
// orden.py pone mitad() donde el traductor escribió PPC_PsToScalarInline dentro de un stfs.
struct Mitad { float s; };
BZ_YA Mitad mitad(double pareja) {
    float s;
    __asm__("fcvt d31, %s1\n\tfcvt %s0, d31" : "=w"(s) : "w"(PpcGetPs0Inline(pareja)) : "v31");
    return {s};
}
BZ_YA double valor(Mitad m) { return static_cast<double>(m.s); }
BZ_YA double valor(double v) { return v; }
BZ_YA uint32_t bitsYa(Mitad m) { return PpcBitCastToU32Inline(m.s); }
// Al revés en el registro decimal: pasar por uno entero cuesta varios ciclos.
BZ_YA void pon32(uint8_t* h, uint32_t bits) {
    const uint32_t w = vget_lane_u32(vreinterpret_u32_u8(vrev32_u8(vreinterpret_u8_u32(vdup_n_u32(bits)))), 0);
    std::memcpy(h, &w, sizeof w);
}

// Parejas: solo hay que arreglar el resultado si alguna mitad es NaN.
BZ_YA bool parNaN(PpcPairVec r) {
    uint32x2_t iguales;   // en ensamblador: el compilador lo convierte en tres comparaciones
    __asm__("fcmeq %0.2s, %1.2s, %1.2s" : "=w"(iguales) : "w"(r));
    return vget_lane_u64(vreinterpret_u64_u32(iguales), 0) != ~0ull;
}
#define BZ_PAR3(nombre, original, cuenta)                                                          \
    BZ_RARO double nombre(double a, double c, double b) { return original(a, c, b); }              \
    BZ_YA double nombre##Ya(double da, double dc, double db) {                                     \
        const PpcPairVec a = PpcPsToM128Inline(da), c = PpcPsToM128Inline(dc), b = PpcPsToM128Inline(db); \
        const PpcPairVec r = cuenta;                                                               \
        if (BZ_CASI_NUNCA(parNaN(r))) return nombre(da, dc, db);                                   \
        return PpcM128ToPsInline(r);                                                               \
    }
#define BZ_PAR2(nombre, original, cuenta)                                                          \
    BZ_RARO double nombre(double a, double b) { return original(a, b); }                           \
    BZ_YA double nombre##Ya(double da, double db) {                                                \
        const PpcPairVec a = PpcPsToM128Inline(da), b = PpcPsToM128Inline(db);                     \
        const PpcPairVec r = cuenta;                                                               \
        if (BZ_CASI_NUNCA(parNaN(r))) return nombre(da, db);                                       \
        return PpcM128ToPsInline(r);                                                               \
    }
BZ_PAR3(psmadd, PPC_PsMaddInline, vfma_f32(b, a, c))
BZ_PAR3(psmsub, PPC_PsMsubInline, vfma_f32(vneg_f32(b), a, c))
BZ_PAR3(psnmadd, PPC_PsNmaddInline, vneg_f32(vfma_f32(b, a, c)))
BZ_PAR3(psnmsub, PPC_PsNmsubInline, vneg_f32(vfma_f32(vneg_f32(b), a, c)))
BZ_PAR3(psmadds0, PPC_PsMadds0Inline, vfma_lane_f32(b, a, c, 1))
BZ_PAR3(psmadds1, PPC_PsMadds1Inline, vfma_lane_f32(b, a, c, 0))
BZ_PAR2(psadd, PPC_PsAddInline, vadd_f32(a, b))
BZ_PAR2(pssub, PPC_PsSubInline, vsub_f32(a, b))
BZ_PAR2(psmul, PPC_PsMulInline, vmul_f32(a, b))
BZ_PAR2(psmuls0, PPC_PsMuls0Inline, vmul_lane_f32(a, b, 1))
BZ_PAR2(psmuls1, PPC_PsMuls1Inline, vmul_lane_f32(a, b, 0))
#undef BZ_PAR2
#undef BZ_PAR3
} // namespace bz_dec

// Dónde está una dirección del juego y si puede ser un registro de la GPU (0xCC000000..0xCDFFFFFF).
// biznaga_direcciones.h añade su versión para «registro + desplazamiento».
namespace bz_dec {
BZ_YA uint8_t* sitio(uint32_t p) { return MKW_FLAT_GUEST_BASE + p; }
BZ_YA bool quizaGpu(uint32_t p) { return MemoryInline::FlatWriteNeedsPolicy(p); }
BZ_YA bool cercaGpu(uint32_t p) { return (p + 8) >> 26 == 0x33; }   // ocho bytes, con margen
BZ_YA void guardaLejos(uint32_t p, double v) { MemoryInline::WriteFloat32Slow(p, v); }
}
namespace MemoryInline {
// Hacia la GPU no es raro (vértices y matrices): la llamada de siempre, sin guardar todo.
template <typename A, typename V> BZ_YA void BzFlatWriteFloat32(A address, V value) {
    using bz_dec::sitio; using bz_dec::quizaGpu; using bz_dec::guardaLejos;
    if (GuestFlat::RequiresCheckedAccess()) { FlatWriteFloat32(address, bz_dec::valor(value)); return; }
    if (BZ_CASI_NUNCA(quizaGpu(address))) { guardaLejos(address, bz_dec::valor(value)); return; }
    bz_dec::pon32(sitio(address), bz_dec::bitsYa(value));
}
template <typename A, typename V> BZ_YA void BzFlatWriteRamFloat32(A address, V value) {
    using bz_dec::sitio;
    bz_dec::pon32(sitio(address), bz_dec::bitsYa(value));
}
template <typename V> BZ_YA void BzWriteResolvedFloat32(uint8_t* r, uint32_t o, uint32_t a, V value) {
    if (BZ_CASI_NUNCA(!r)) { WriteResolvedFallbackFloat32(a, bz_dec::valor(value)); return; }
    bz_dec::pon32(r + o, bz_dec::bitsYa(value));
}
} // namespace MemoryInline

#if defined(MKW_GUEST_FLAT_FIXED_PAGE_SIZE)
// psq_l y psq_st en simple precisión: matrices, vectores y los registros que cada función guarda
// en la pila al entrar. Con el tipo 0 en el GQR es leer o escribir ocho bytes al revés, salvo que
// haya un NaN o, al guardar, un subnormal. Los demás formatos siguen en WiiCompiled.
namespace bz_dec {
BZ_RARO double leidoRaro(double v) { return PpcBitCastToDoubleInline(PpcLoadPairPsqFloatBitsPackedInline(PpcBitCastToU64Inline(v))); }
BZ_RARO void guardaRaro(uint32_t p, double v) { PpcStorePairPsqFloatFastInline(p, v); }
// Hacia la GPU no es raro: llamada normal, que no guarda todos los registros.
template <uint32_t W> __attribute__((noinline, cold)) inline void guardaGpu(uint32_t p, double v) {
    if constexpr (W == 0u) PpcStorePairPsqFloatFastInline(p, v); else PpcStoreSinglePsqFloatFastInline(p, v);
}
BZ_RARO void guardaPilaRaro(uint32_t p, double v) { PpcStorePairPsqFloatStackInline(p, v); }
BZ_RARO void guardaUnoRaro(uint32_t p, double v) { PpcStoreSinglePsqFloatFastInline(p, v); }
BZ_RARO void guardaUnoPilaRaro(uint32_t p, double v) { PpcStoreSinglePsqFloatStackInline(p, v); }

BZ_YA double leeDos(const uint8_t* h) {
    uint8x8_t b;
    std::memcpy(&b, h, sizeof b);
    const PpcPairVec v = vreinterpret_f32_u8(vrev64_u8(b));
    if (BZ_CASI_NUNCA(parNaN(v))) return leidoRaro(PpcM128ToPsInline(v));
    return PpcM128ToPsInline(v);
}
BZ_YA double leeUno(const uint8_t* h) {
    uint32_t w;
    std::memcpy(&w, h, sizeof w);
    return PpcBitCastToDoubleInline(uint64_t(__builtin_bswap32(w)) << 32 | 0x3F800000u);
}
// Las dos mitades son normales, infinitas o cero: se guardan tal cual.
BZ_YA bool parRaro(PpcPairVec v) {
    const uint32x2_t normal = vcage_f32(v, vreinterpret_f32_u32(vdup_n_u32(0x00800000u)));
    const uint32x2_t cero = vceqz_u32(vshl_n_u32(vreinterpret_u32_f32(v), 1));
    return vget_lane_u64(vreinterpret_u64_u32(vorr_u32(normal, cero)), 0) != ~0ull;
}
BZ_YA void ponDos(uint8_t* h, PpcPairVec v) {
    const uint8x8_t b = vrev64_u8(vreinterpret_u8_f32(v));
    std::memcpy(h, &b, sizeof b);
}
BZ_YA void ponUno(uint8_t* h, PpcPairVec v) {
    const uint32_t w = __builtin_bswap32(vget_lane_u32(vreinterpret_u32_f32(v), 1));
    std::memcpy(h, &w, sizeof w);
}
template <uint32_t W, bool Pila, typename P> BZ_YA double lee(P p) { return W == 0u ? leeDos(sitio(p)) : leeUno(sitio(p)); }
template <uint32_t W, bool Pila, typename P> BZ_YA void pon(P p, double d) {
    const PpcPairVec v = PpcPsToM128Inline(d);
    if constexpr (!Pila) if (BZ_CASI_NUNCA(cercaGpu(p))) { guardaGpu<W>(p, d); return; }
    if (BZ_CASI_NUNCA(parRaro(v))) {
        if constexpr (W == 0u) { if constexpr (Pila) guardaPilaRaro(p, d); else guardaRaro(p, d); }
        else { if constexpr (Pila) guardaUnoPilaRaro(p, d); else guardaUnoRaro(p, d); }
        return;
    }
    if constexpr (W == 0u) ponDos(sitio(p), v); else ponUno(sitio(p), v);
}
// Con una pareja la escala también tiene que ser cero; con uno solo no se mira. Como en WiiCompiled.
template <uint32_t W> BZ_YA bool leeSimple(uint32_t gqr) { return W == 0u ? gqr >> 16 == 0 : (gqr >> 16 & 7u) == 0; }
template <uint32_t W> BZ_YA bool ponSimple(uint32_t gqr) { return W == 0u ? (gqr & 0xFFFFu) == 0 : (gqr & 7u) == 0; }

template <uint32_t W, uint32_t I = 0u, typename P> BZ_YA double psqLGqr(uint32_t gqr, P p) {
    if (__builtin_expect(leeSimple<W>(gqr), 1)) return lee<W, false>(p);
    return PPC_PsqLGeneric<W, I>(gqr, p);
}
template <uint32_t W, uint32_t I = 0u, typename P> BZ_YA double psqLGqr(CpuContext*, uint32_t gqr, P p) { return psqLGqr<W, I>(gqr, p); }
template <uint32_t W, uint32_t I, typename P> BZ_YA double psqL(CpuContext* c, P p) { return psqLGqr<W, I>(c->gqr[I], p); }
template <uint32_t W, uint32_t I, typename P> BZ_YA double psqL(P p) { return psqL<W, I>(TryGetCpuContext(), p); }
template <uint32_t W, uint32_t I, typename P> BZ_YA double psqLPila(CpuContext* c, P p) {
    const uint32_t gqr = c->gqr[I];
    if (__builtin_expect(leeSimple<W>(gqr), 1)) return lee<W, true>(p);
    return PPC_PsqLStackGeneric<W, I>(gqr, p);
}
template <uint32_t W, uint32_t I, typename P> BZ_YA double psqLPila(P p) { return psqLPila<W, I>(TryGetCpuContext(), p); }
template <uint32_t W, uint32_t I, uint32_t G, typename P> BZ_YA double psqLSabido(CpuContext* c, P p) {
    if constexpr ((G >> 16 & 7u) == 0u) return lee<W, false>(p); else return PPC_PsqLKnownInline<W, I, G>(c, p);
}
template <uint32_t W, uint32_t I, uint32_t G, typename P> BZ_YA double psqLPilaSabido(CpuContext* c, P p) {
    if constexpr ((G >> 16 & 7u) == 0u) return lee<W, true>(p); else return PPC_PsqLKnownStackInline<W, I, G>(c, p);
}

template <uint32_t W, uint32_t I = 0u, typename P> BZ_YA void psqStGqr(uint32_t gqr, P p, double v) {
    if (__builtin_expect(ponSimple<W>(gqr), 1)) pon<W, false>(p, v); else PPC_PsqStGeneric<W, I>(gqr, p, v);
}
template <uint32_t W, uint32_t I = 0u, typename P> BZ_YA void psqStGqr(CpuContext*, uint32_t gqr, P p, double v) { psqStGqr<W, I>(gqr, p, v); }
template <uint32_t W, uint32_t I, typename P> BZ_YA void psqSt(CpuContext* c, P p, double v) { psqStGqr<W, I>(c->gqr[I], p, v); }
template <uint32_t W, uint32_t I, typename P> BZ_YA void psqSt(P p, double v) { psqSt<W, I>(TryGetCpuContext(), p, v); }
template <uint32_t W, uint32_t I, typename P> BZ_YA void psqStPila(CpuContext* c, P p, double v) {
    const uint32_t gqr = c->gqr[I];
    if (__builtin_expect(ponSimple<W>(gqr), 1)) pon<W, true>(p, v); else PPC_PsqStStackGeneric<W, I>(gqr, p, v);
}
template <uint32_t W, uint32_t I, typename P> BZ_YA void psqStPila(P p, double v) { psqStPila<W, I>(TryGetCpuContext(), p, v); }
template <uint32_t W, uint32_t I, uint32_t G, typename P> BZ_YA void psqStSabido(CpuContext* c, P p, double v) {
    if constexpr ((G & 7u) == 0u) pon<W, false>(p, v); else PPC_PsqStKnownInline<W, I, G>(c, p, v);
}
template <uint32_t W, uint32_t I, uint32_t G, typename P> BZ_YA void psqStPilaSabido(CpuContext* c, P p, double v) {
    if constexpr ((G & 7u) == 0u) pon<W, true>(p, v); else PPC_PsqStKnownStackInline<W, I, G>(c, p, v);
}

// Con la dirección ya resuelta: ni GPU ni pila, solo el puntero.
BZ_RARO void resueltoRaro(uint8_t* h, uint32_t o, uint32_t p, double v) { PpcStorePairPsqFloatResolvedInline(h, o, p, v); }
BZ_RARO void resueltoUnoRaro(uint8_t* h, uint32_t o, uint32_t p, double v) { PpcStoreSinglePsqFloatResolvedInline(h, o, p, v); }
template <uint32_t W> BZ_YA void ponResuelto(uint8_t* h, uint32_t o, uint32_t p, double d) {
    const PpcPairVec v = PpcPsToM128Inline(d);
    if (BZ_CASI_NUNCA(parRaro(v))) { if constexpr (W == 0u) resueltoRaro(h, o, p, d); else resueltoUnoRaro(h, o, p, d); return; }
    if constexpr (W == 0u) ponDos(h + o, v); else ponUno(h + o, v);
}
template <uint32_t W, uint32_t I> BZ_YA double psqLResuelto(CpuContext* c, uint8_t* h, uint32_t o, uint32_t p) {
    if (BZ_CASI_NUNCA(!h)) return PPC_PsqL(p, W, I);
    const uint32_t gqr = c->gqr[I];
    if (__builtin_expect(leeSimple<W>(gqr), 1)) return W == 0u ? leeDos(h + o) : leeUno(h + o);
    return PPC_PsqLResolvedGeneric<W, I>(gqr, h, o, p);
}
template <uint32_t W, uint32_t I> BZ_YA void psqStResuelto(CpuContext* c, uint8_t* h, uint32_t o, uint32_t p, double v) {
    if (BZ_CASI_NUNCA(!h)) { PPC_PsqSt(p, v, W, I); return; }
    const uint32_t gqr = c->gqr[I];
    if (__builtin_expect(ponSimple<W>(gqr), 1)) ponResuelto<W>(h, o, p, v); else PPC_PsqStResolvedGeneric<W, I>(gqr, h, o, p, v);
}
} // namespace bz_dec
#define PPC_PsqLInline bz_dec::psqL
#define PPC_PsqLGqrInline bz_dec::psqLGqr
#define PPC_PsqLStackInline bz_dec::psqLPila
#define PPC_PsqLKnownInline bz_dec::psqLSabido
#define PPC_PsqLKnownStackInline bz_dec::psqLPilaSabido
#define PPC_PsqLResolvedInline bz_dec::psqLResuelto
#define PPC_PsqStInline bz_dec::psqSt
#define PPC_PsqStGqrInline bz_dec::psqStGqr
#define PPC_PsqStStackInline bz_dec::psqStPila
#define PPC_PsqStKnownInline bz_dec::psqStSabido
#define PPC_PsqStKnownStackInline bz_dec::psqStPilaSabido
#define PPC_PsqStResolvedInline bz_dec::psqStResuelto
#endif

// Sin argumentos: así una coma dentro de <...> no parte la llamada.
#define PPC_Fmadds bz_dec::fmaddsYa
#define PPC_Fmsubs bz_dec::fmsubsYa
#define PPC_Fnmadds bz_dec::fnmaddsYa
#define PPC_Fnmsubs bz_dec::fnmsubsYa
#define PpcFmulsInline bz_dec::fmulsYa
#define PpcForceSingleValueInline bz_dec::simpleYa
#define FlatWriteFloat32 BzFlatWriteFloat32
#define FlatWriteRamFloat32 BzFlatWriteRamFloat32
#define WriteResolvedFloat32 BzWriteResolvedFloat32
#define PPC_PsMaddInline bz_dec::psmaddYa
#define PPC_PsMsubInline bz_dec::psmsubYa
#define PPC_PsNmaddInline bz_dec::psnmaddYa
#define PPC_PsNmsubInline bz_dec::psnmsubYa
#define PPC_PsMadds0Inline bz_dec::psmadds0Ya
#define PPC_PsMadds1Inline bz_dec::psmadds1Ya
#define PPC_PsAddInline bz_dec::psaddYa
#define PPC_PsSubInline bz_dec::pssubYa
#define PPC_PsMulInline bz_dec::psmulYa
#define PPC_PsMuls0Inline bz_dec::psmuls0Ya
#define PPC_PsMuls1Inline bz_dec::psmuls1Ya
#endif
