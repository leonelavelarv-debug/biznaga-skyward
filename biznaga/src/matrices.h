// PSMTXConcat (rvl/mtx): ab = a * b, matrices 3x4 en memoria de la Wii
// (big-endian). Mismo orden de operaciones y mismos redondeos que el original,
// que usa multiplicación y suma fundidas en simple precisión.
#pragma once
#include <cmath>
#include <cstring>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#include "gx.h"

namespace bz {
inline void multiplicarMatrices(const u8* a, const u8* b, u8* ab) {
#if defined(__ARM_NEON)
    auto lee = [](const u8* p) { return vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))); };
    const float32x4_t b0 = lee(b), b1 = lee(b + 16), b2 = lee(b + 32);
    const float32x4_t unidad = vsetq_lane_f32(1.f, vdupq_n_f32(0), 3);
    const float32x4_t A[3] = {lee(a), lee(a + 16), lee(a + 32)};
    for (int i = 0; i < 3; i++) {
        float32x4_t r = vmulq_laneq_f32(b0, A[i], 0);
        r = vfmaq_laneq_f32(r, b1, A[i], 1);
        r = vfmaq_laneq_f32(r, b2, A[i], 2);
        // Solo la mitad derecha lleva la traslación.
        const float32x4_t t = vfmaq_laneq_f32(r, unidad, A[i], 3);
        r = vcombine_f32(vget_low_f32(r), vget_high_f32(t));
        vst1q_u8(ab + 16 * i, vrev32q_u8(vreinterpretq_u8_f32(r)));
    }
#else
    float A[12], B[12];
    auto lee = [](const u8* p, float* m) {
        for (int i = 0; i < 12; i++) {
            u32 v;
            memcpy(&v, p + 4 * i, 4);
            m[i] = comoFloat(__builtin_bswap32(v));
        }
    };
    lee(a, A), lee(b, B);
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++) {
            float r = B[j] * A[4 * i];
            r = std::fmaf(B[4 + j], A[4 * i + 1], r), r = std::fmaf(B[8 + j], A[4 * i + 2], r);
            if (j >= 2) r = std::fmaf(j == 3 ? 1.f : 0.f, A[4 * i + 3], r);
            const u32 v = __builtin_bswap32(comoU32(r));
            memcpy(ab + 4 * (4 * i + j), &v, 4);
        }
#endif
}
}  // namespace bz
