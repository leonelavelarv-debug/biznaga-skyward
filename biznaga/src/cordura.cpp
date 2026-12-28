#include "cordura.h"

#include <cmath>
#include <string>
#include <vector>

#include "gx.h"

namespace bz {
namespace {
constexpr u32 kTam = 0x4500;             // el actor de Link; mide algo más
constexpr u32 kAccion = 0x36C;
constexpr u32 kMezcla = 0x6C4;           // m3d::anmChrBlend_c
constexpr u32 kAnim[] = {0x728, 0x760, 0x798, 0x7D0, 0x808, 0x840, 0x490, 0x52C, 0x68C};  // m3d::anmChr_c
constexpr u32 kCuadroAntes = 0x30;       // fanm_c::mCurrentFrame
constexpr u32 kCuadro = 0x18, kPaso = 0x1C;  // FrameCtrl dentro de AnmObjChrRes

u32 be(const u8* p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3]; }
void ponBe(u8* p, u32 v) { p[0] = u8(v >> 24), p[1] = u8(v >> 16), p[2] = u8(v >> 8), p[3] = u8(v); }
float real(u32 v) {
    float f;
    memcpy(&f, &v, 4);
    return f;
}
// Solo el NaN que fabrica el procesador, con cualquier signo: otros patrones
// parecidos son enteros negativos.
bool nan(u32 v) { return (v & 0x7FFFFFFF) == 0x7FC00000; }
// ¿Era un número de verdad? Dos ángulos de 16 bits juntos (la cabeza, +1264) pasan a
// veces por 7FC0 0000 o FFC0 0000 sin ser un NaN.
bool numeroCreible(float f) {
    const float a = std::fabs(f);
    return a == 0 || std::isinf(f) || (a > 1e-12f && a < 1e12f);
}
u8* ver(u32 dir, u32 n) { return dir - 0x80000000u < 0x20000000u && !(dir & 3) ? const_cast<u8*>(memoria.ver(dir, n)) : nullptr; }
}  // namespace

int sanarLink(u32 punteroLink) {
    static u32 link = 0;
    static std::vector<u8> antes;
    static u32 paso = 0, avisos = 0;
    static u32 dichas[kTam / 4];  // un mismo valor puede fallar en cada paso
    paso++;
    const u8* q = ver(punteroLink, 4);
    const u32 dir = q ? be(q) : 0;
    u8* p = dir ? ver(dir, kTam) : nullptr;
    // fBase_c: jugador (200), activo.
    if (!p || be(p + 8) != 0x00C80100) return link = 0, 0;
    const bool mismo = dir == link;
    link = dir;
    std::string l;
    int n = 0;
    const u32 accion = be(p + kAccion), accionAntes = mismo ? be(antes.data() + kAccion) : accion;
    auto anotar = [&](const char* fmt, auto... v) {
        char b[80];
        if (l.size() < 1200) snprintf(b, sizeof b, fmt, v...), l += b;
    };
    for (u32 i = 0; i < kTam; i += 4) {
        u32 w;
        memcpy(&w, p + i, 4);
        if ((w & 0xFFFFFF7F) != 0x0000C07F) continue;  // 7FC00000 o FFC00000, visto al revés
        const u32 a = mismo ? be(antes.data() + i) : 0x7FC00000;
        if (nan(a) || !numeroCreible(real(a))) continue;  // nació así, o no era un número
        ponBe(p + i, a);
        n++;
        if (dichas[i / 4]++ < 3) anotar(" +%x=%g", i, double(real(a)));
    }
    for (const u32 o : kAnim) {
        u8* a = ver(be(p + o + 4), 0x20);
        if (!a) continue;
        if (nan(be(a + kCuadro))) {
            const u32 v = be(p + o + kCuadroAntes);
            ponBe(a + kCuadro, finito(double(real(v))) ? v : 0);
            n++, anotar(" cuadro@%x", o);
        }
        if (nan(be(a + kPaso))) ponBe(a + kPaso, 0x3F800000), n++, anotar(" ritmo@%x", o);
    }
    if (const u8* m = ver(be(p + kMezcla + 4), 0x24)) {
        const u32 k = be(m + 0x18);
        if (u8* w = k && k <= 8 ? ver(be(m + 0x20), k * 4) : nullptr)
            for (u32 i = 0; i < k; i++)
                if (nan(be(w + 4 * i))) ponBe(w + 4 * i, 0), n++, anotar(" peso%u", i);
    }
    if (!l.empty() && avisos < 40) {
        avisos++;
        registro("[nan] paso %u, acción %x->%x: %d valores repuestos:%s", paso, accionAntes, accion, n, l.c_str());
    }
    antes.assign(p, p + kTam);
    return n;
}
}  // namespace bz
