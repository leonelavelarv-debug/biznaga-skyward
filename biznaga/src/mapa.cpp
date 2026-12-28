#include "mapa.h"

#include "gx.h"

namespace bz {
namespace {
constexpr u32 kPrincipal = 0x374;             // dLytMap_c -> dLytMapMain_c
constexpr u32 kVisible = kPrincipal + 0x8DBF;
constexpr u32 kPanel = kPrincipal + 0xF24 + 0x40;  // mMapCapture.mpPicture
constexpr u32 kTextura = 0x1A0 + 0x1E0;       // dStage_c -> MapRelated -> EGG::CpuTexture*

u32 be(const u8* p) { return u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3]; }
u32 be2(const u8* p) { return u32(p[0]) << 8 | p[1]; }
void pon2(u8* p, u32 v) { p[0] = u8(v >> 8), p[1] = u8(v); }
void pon4(u8* p, u32 v) { pon2(p, v >> 16), pon2(p + 2, v); }
bool enRam(u32 d) { return (d >> 28 & ~1u) == 8; }
u8* ver(u32 dir, u32 n) { return enRam(dir) && !(dir & 3) ? const_cast<u8*>(memoria.ver(dir, n)) : nullptr; }
u8* seguir(const u8* p, u32 n) { return ver(be(p), n); }
}  // namespace

int ponerMapa(u32 punteroMapa, u32 punteroEtapa) {
    static u32 vistos = 0, avisos = 0;  // qué se dijo ya desde que se abrió el mapa
    const u8* q = ver(punteroMapa, 4);
    const u8* mapa = q ? seguir(q, kVisible + 1) : nullptr;
    if (!mapa || mapa[kVisible] != 1) return vistos = 0, MAPA_NADA;
    // nw4r::lyt::Picture: material +28, tamaño +4C, nombre +BC.
    u8* panel = seguir(mapa + kPanel, 0xD0);
    u8* mat = panel && !memcmp(panel + 0xBC, "P_map_00", 9) ? seguir(panel + 0x28, 0x5C) : nullptr;
    u8* tex = mat && mat[0x3C] >> 4 ? seguir(mat + 0x40, 0x1C) : nullptr;  // TexMap 0

    int r = tex ? MAPA_SIN_TEXTURA : MAPA_RARO;
    u32 dir = 0, w = 0, h = 0, fmt = 5;
    const u8* e = ver(punteroEtapa, 4);
    const u8* etapa = tex && e ? seguir(e, kTextura + 4) : nullptr;
    if (const u8* t = etapa ? seguir(etapa + kTextura, 0x18) : nullptr) {
        const u32 d = be(t + 0x10);
        const u32 tw = be2(t + 4), th = be2(t + 6);
        if (enRam(d) && !(d & 31) && tw - 1 < 1024 && th - 1 < 1024 && t[9] <= 6) dir = d, w = tw, h = th, fmt = t[9], r = MAPA_PUESTA;
    }
    if (tex && !dir) {
        // El juego ya soltó la textura: sirve lo que se acaba de copiar.
        const u32 d = copiaMapa.dir, m = copiaMapa.medidas;
        if (d && copiaMapa.cuadro + 2 >= cuadroEnGrabacion()) dir = 0x80000000u | d, w = m >> 16, h = m & 0xFFFF, r = MAPA_PUESTA_COPIA;
    }
    const u32 imgAntes = tex ? be(tex) : 0, medAntes = tex ? be(tex + 8) : 0, fmtAntes = tex ? tex[0x18] >> 4 : 0;
    if (dir) {
        if ((imgAntes & 0x3FFFFFFF) == (dir & 0x3FFFFFFF) && medAntes == (w << 16 | h) && fmtAntes == fmt) {
            r = MAPA_BIEN;
        } else {
            pon4(tex, dir), pon4(tex + 8, w << 16 | h);
            tex[0x18] = u8(fmt << 4 | (tex[0x18] & 7));  // formato; sin niveles
            pon4(panel + 0x4C, comoU32(float(w))), pon4(panel + 0x50, comoU32(float(h)));
        }
    }
    if (!(vistos >> r & 1) && avisos < 24) {
        static const char* const que[] = {"", "ya tenía la del terreno", "le pongo la del terreno", "le pongo la última copia", "no hay textura del terreno", "el recuadro no es el esperado"};
        avisos++, vistos |= 1u << r;
        registro("[mapa] %s: tenía %08x %ux%u fmt %u, terreno %08x %ux%u fmt %u; visible %d alfa %d/%d; el juego la pidió %u veces, %u sin haberla", que[r],
                 imgAntes, medAntes >> 16, medAntes & 0xFFFF, fmtAntes, dir, w, h, fmt, panel ? panel[0xBB] & 1 : -1, panel ? panel[0xB8] : -1, panel ? panel[0xB9] : -1,
                 mapaPedidas.load(), mapaVacias.load());
    }
    return r;
}
}  // namespace bz
