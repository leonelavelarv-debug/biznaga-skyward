// Eco estándar de AXFX por tandas de 96 muestras, con el mismo resultado bit a
// bit que muestra por muestra: dentro de cada etapa el retardo es más largo que
// la tanda (o se parte en tramos), así que solo el filtro final va en serie.
// Lo usa ax_effects.cpp del runtime (plataforma/runtime/eco.py).
#pragma once
#include <cstdint>
#include <cstring>

namespace tuna_eco {
constexpr uint32_t N = 96;
inline float leer(uint32_t v) {
    v = __builtin_bswap32(v);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
inline uint32_t escribir(float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    return __builtin_bswap32(v);
}
// fctiwz: hacia cero, con tope; lo que no es número da el mínimo.
inline uint32_t entero(float v) {
    const int32_t i = v >= 2147483648.0f ? INT32_MAX : v >= -2147483648.0f ? static_cast<int32_t>(v) : INT32_MIN;
    return __builtin_bswap32(static_cast<uint32_t>(i));
}
#if defined(__clang__)
#define TUNA_ECO_EXACTO _Pragma("clang fp contract(off)")
#else
#define TUNA_ECO_EXACTO
#endif
// Recorre un anillo desde `pos`, en tramos sin dar la vuelta.
template <class Etapa>
inline uint32_t anillo(uint8_t* base, uint32_t pos, uint32_t largo, Etapa etapa) {
    uint32_t* const r = reinterpret_cast<uint32_t*>(base);
    for (uint32_t i = 0; i < N;) {
        const uint32_t n = N - i < largo - pos ? N - i : largo - pos;
        etapa(r + pos, i, n);
        i += n, pos += n;
        if (pos == largo) pos = 0;
    }
    return pos;
}
inline void peine(uint32_t* __restrict r, const float* __restrict in, float* __restrict sale, uint32_t n, float c) {
    TUNA_ECO_EXACTO
    for (uint32_t j = 0; j < n; j++) {
        const float t = leer(r[j]), vuelta = t * c;
        sale[j] = t;
        r[j] = escribir(in[j] + vuelta);
    }
}
inline void pasatodo(uint32_t* __restrict r, const float* __restrict in, float* __restrict sale, uint32_t n, float c) {
    TUNA_ECO_EXACTO
    for (uint32_t j = 0; j < n; j++) {
        const float t = leer(r[j]), vuelta = t * c, guarda = in[j] + vuelta;
        r[j] = escribir(guarda);
        const float ida = guarda * c;
        sale[j] = t - ida;
    }
}

// F es ReverbStd::Frame. Devuelve false (sin tocar nada) si algo no cuadra.
template <class F>
inline bool render(F& f, uint32_t* pos) {
    TUNA_ECO_EXACTO
    enum { kPre, kTemprano, kPeine1, kPeine2, kPaso1, kPaso2, kAnillos };
    for (int a = 0; a < 3; a++) {
        if (reinterpret_cast<uintptr_t>(f.main[a]) & 3) return false;
        for (int k = 0; k < kAnillos; k++)
            if ((k != kTemprano || f.hasEarly) && (reinterpret_cast<uintptr_t>(f.ring[k][a]) & 3)) return false;
        for (int b = 0; b < 3; b++)
            if (a != b && (f.main[a] == f.main[b] || (f.hasAuxOut && (f.auxOut[a] == f.main[b] || (f.hasAuxIn && f.auxOut[a] == f.auxIn[b]))))) return false;
    }
    uint32_t fin[kAnillos];
    for (int k = 0; k < kAnillos; k++) fin[k] = pos[k];
    for (int ch = 0; ch < 3; ch++) {
        float x[N], pre[N], exc[N], p1[N], p2[N], s1[N], s2[N];
        uint32_t cruda[N];
        std::memcpy(cruda, f.main[ch], sizeof cruda);
        for (uint32_t i = 0; i < N; i++) cruda[i] = __builtin_bswap32(cruda[i]);
        if (f.hasAuxIn) {
            uint32_t otra[N];
            std::memcpy(otra, f.auxIn[ch], sizeof otra);
            for (uint32_t i = 0; i < N; i++) cruda[i] += __builtin_bswap32(otra[i]);
        }
        for (uint32_t i = 0; i < N; i++) x[i] = static_cast<float>(static_cast<int32_t>(cruda[i]));

        const float cPre = f.preDelayCoef, c1 = f.comb1Coef, c2 = f.comb2Coef, cp = f.allpassCoef;
        fin[kPre] = anillo(f.ring[kPre][ch], pos[kPre], f.ringLength[kPre], [&](uint32_t* r, uint32_t i, uint32_t n) { peine(r, x + i, pre + i, n, cPre); });
        const float* e = x;
        if (f.hasEarly) {
            fin[kTemprano] = anillo(f.ring[kTemprano][ch], pos[kTemprano], f.ringLength[kTemprano], [&](uint32_t* r, uint32_t i, uint32_t n) {
                for (uint32_t j = 0; j < n; j++) exc[i + j] = leer(r[j]), r[j] = escribir(x[i + j]);
            });
            e = exc;
        }
        fin[kPeine1] = anillo(f.ring[kPeine1][ch], pos[kPeine1], f.ringLength[kPeine1], [&](uint32_t* r, uint32_t i, uint32_t n) { peine(r, e + i, p1 + i, n, c1); });
        fin[kPeine2] = anillo(f.ring[kPeine2][ch], pos[kPeine2], f.ringLength[kPeine2], [&](uint32_t* r, uint32_t i, uint32_t n) { peine(r, e + i, p2 + i, n, c2); });
        for (uint32_t i = 0; i < N; i++) p1[i] = p1[i] + p2[i];
        fin[kPaso1] = anillo(f.ring[kPaso1][ch], pos[kPaso1], f.ringLength[kPaso1], [&](uint32_t* r, uint32_t i, uint32_t n) { pasatodo(r, p1 + i, s1 + i, n, cp); });
        float ultimo = f.lastAllpass[ch];
        const float b = f.damping, a = f.oneMinusDamping;
        for (uint32_t i = 0; i < N; i++) {
            const float nuevo = a * s1[i], viejo = b * ultimo;
            s1[i] = ultimo = nuevo + viejo;
        }
        f.lastAllpass[ch] = ultimo;
        fin[kPaso2] = anillo(f.ring[kPaso2][ch], pos[kPaso2], f.ringLength[kPaso2], [&](uint32_t* r, uint32_t i, uint32_t n) { pasatodo(r, s1 + i, s2 + i, n, cp); });

        const float seco = f.dryScale, mojado = f.wetScale, gm = f.mainGain, ga = f.auxGain;
        for (uint32_t i = 0; i < N; i++) {
            const float d = pre[i] * seco, w = s2[i] * mojado;
            s2[i] = d + w;
        }
        for (uint32_t i = 0; i < N; i++) cruda[i] = entero(s2[i] * gm);
        std::memcpy(f.main[ch], cruda, sizeof cruda);
        if (f.hasAuxOut) {
            for (uint32_t i = 0; i < N; i++) cruda[i] = entero(s2[i] * ga);
            std::memcpy(f.auxOut[ch], cruda, sizeof cruda);
        }
    }
    for (int k = 0; k < kAnillos; k++) pos[k] = fin[k];
    return true;
}
}  // namespace tuna_eco
