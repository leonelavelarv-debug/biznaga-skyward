#include "texturas.h"

#include <algorithm>

#include "gx.h"

namespace bz {
namespace {
struct FormatoGx { u8 bw, bh, bytes; };  // bloque y bytes por bloque
FormatoGx info(u32 f) {
    switch (f) {
    case 0: case 8: return {8, 8, 32};
    case 1: case 2: case 9: return {8, 4, 32};
    case 6: return {4, 4, 64};
    case 14: return {8, 8, 32};
    default: return {4, 4, 32};
    }
}
inline u16 a565(u32 r, u32 g, u32 b) { return u16(r >> 3 << 11 | g >> 2 << 5 | b >> 3); }
inline u16 a5551(u32 r, u32 g, u32 b, bool a) { return u16(r >> 3 << 11 | g >> 3 << 6 | b >> 3 << 1 | u32(a)); }
inline u32 rgba(u32 r, u32 g, u32 b, u32 a) { return r | g << 8 | b << 16 | a << 24; }
u32 de565(u32 v) {
    const u32 r = v >> 11, g = v >> 5 & 63, b = v & 31;
    return rgba(r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, 255);
}
u32 de5a3(u32 v) {
    if (v & 0x8000) {
        const u32 r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31;
        return rgba(r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2, 255);
    }
    const u32 a = v >> 12 & 7;
    return rgba((v >> 8 & 15) * 17, (v >> 4 & 15) * 17, (v & 15) * 17, a << 5 | a << 2 | a >> 1);
}
u32 dePaleta(u32 v, u32 fmt) {
    if (fmt == 0) return rgba(v & 255, v & 255, v & 255, v >> 8);
    return fmt == 1 ? de565(v) : de5a3(v);
}
u32 texelesNivel(u32 d, u32 n) { return std::max<u32>(d >> n, 1); }

// Un nivel a RGBA8 (formatos con paleta, RGB5A3, CMPR, RGBA8).
void aRgba(const TexPedida& p, const u8* s, u32 w, u32 h, u32* o) {
    const FormatoGx f = info(p.fmt);
    for (u32 by = 0; by < h; by += f.bh)
        for (u32 bx = 0; bx < w; bx += f.bw, s += f.bytes) {
            auto pon = [&](u32 x, u32 y, u32 v) {
                if (bx + x < w && by + y < h) o[(by + y) * w + bx + x] = v;
            };
            switch (p.fmt) {
            case 5:
                for (u32 i = 0; i < 16; i++) pon(i & 3, i >> 2, de5a3(be16(s + 2 * i)));
                break;
            case 6:
                for (u32 i = 0; i < 16; i++) pon(i & 3, i >> 2, rgba(s[2 * i + 1], s[32 + 2 * i], s[33 + 2 * i], s[2 * i]));
                break;
            case 8:
            case 9:
            case 10: {
                const u32 n = f.bw * f.bh;
                for (u32 i = 0; i < n; i++) {
                    const u32 k = p.fmt == 8 ? (s[i >> 1] >> (i & 1 ? 0 : 4)) & 15 : p.fmt == 9 ? s[i] : be16(s + 2 * i) & 0x3FFF;
                    const u32 v = 2 * k + 2 <= p.paletaMax ? be16(p.paleta + 2 * k) : 0;
                    pon(i % f.bw, i / f.bw, dePaleta(v, p.paletaFmt));
                }
                break;
            }
            case 14:
                for (u32 b = 0; b < 4; b++) {
                    const u8* q = s + 8 * b;
                    const u32 c0 = be16(q), c1 = be16(q + 2);
                    u32 c[4] = {de565(c0), de565(c1), 0, 0};
                    auto mez = [&](int x, int y, int d) {
                        u32 r = 0xFF000000u;
                        for (int k = 0; k < 24; k += 8) r |= ((c[0] >> k & 255) * x + (c[1] >> k & 255) * y) / d << k;
                        return r;
                    };
                    if (c0 > c1) c[2] = mez(5, 3, 8), c[3] = mez(3, 5, 8);
                    else c[2] = mez(1, 1, 2), c[3] = c[2] & 0xFFFFFF;
                    for (u32 y = 0; y < 4; y++)
                        for (u32 x = 0; x < 4; x++) pon((b & 1) * 4 + x, (b >> 1) * 4 + y, c[q[4 + y] >> (6 - 2 * x) & 3]);
                }
                break;
            default: break;
            }
        }
}
}  // namespace

u32 bytesTextura(u32 fmt, u32 w, u32 h) {
    const FormatoGx f = info(fmt);
    return ((w + f.bw - 1) / f.bw) * ((h + f.bh - 1) / f.bh) * f.bytes;
}

bool decodificarTextura(Imagen& img, const TexPedida& p, const u8* src, u32 bytes) {
    img.ancho = p.ancho, img.alto = p.alto;
    u32 niveles = 0, usados = 0, texeles = 0;
    for (u32 n = 0; n < p.niveles; n++) {
        const u32 w = texelesNivel(p.ancho, n), h = texelesNivel(p.alto, n), b = bytesTextura(p.fmt, w, h);
        if (usados + b > bytes) break;
        usados += b, texeles += w * h, niveles++;
        if (w == 1 && h == 1) break;
    }
    if (!niveles) return false;
    img.niveles = niveles;
    const bool directo = p.fmt <= 4;
    if (directo) {
        // Intensidad y RGB565 salen en su tamaño: la GPU reparte los canales.
        img.fmt = p.fmt <= 1 ? I_R8 : p.fmt <= 3 ? I_RG8 : I_565;
        img.px.assign(size_t(texeles) * bytesPorTexel(img.fmt), 0);
        u8* o = img.px.data();
        const u8* s = src;
        for (u32 n = 0; n < niveles; n++) {
            const u32 w = texelesNivel(p.ancho, n), h = texelesNivel(p.alto, n);
            const FormatoGx f = info(p.fmt);
            for (u32 by = 0; by < h; by += f.bh)
                for (u32 bx = 0; bx < w; bx += f.bw, s += f.bytes) {
                    const u32 mx = std::min<u32>(f.bw, w - bx), my = std::min<u32>(f.bh, h - by);
                    for (u32 y = 0; y < my; y++) {
                        u8* d = o + ((by + y) * w + bx) * bytesPorTexel(img.fmt);
                        for (u32 x = 0; x < mx; x++) {
                            const u32 i = y * f.bw + x;
                            switch (p.fmt) {
                            case 0: d[x] = u8(((s[i >> 1] >> (i & 1 ? 0 : 4)) & 15) * 17); break;
                            case 1: d[x] = s[i]; break;
                            case 2: d[2 * x] = u8((s[i] & 15) * 17), d[2 * x + 1] = u8((s[i] >> 4) * 17); break;
                            case 3: d[2 * x] = s[2 * i + 1], d[2 * x + 1] = s[2 * i]; break;
                            default: {
                                const u16 v = be16(s + 2 * i);
                                memcpy(d + 2 * x, &v, 2);
                            }
                            }
                        }
                    }
                }
            o += size_t(w) * h * bytesPorTexel(img.fmt);
        }
        return true;
    }
    std::vector<u32> t(texeles);
    {
        const u8* s = src;
        u32* o = t.data();
        for (u32 n = 0; n < niveles; n++) {
            const u32 w = texelesNivel(p.ancho, n), h = texelesNivel(p.alto, n);
            aRgba(p, s, w, h, o);
            s += bytesTextura(p.fmt, w, h), o += w * h;
        }
    }
    // 16 bits por texel si no se pierde nada importante: mitad de memoria y
    // de tráfico. RGBA8 de verdad (fuentes, degradados) se respeta.
    bool opaca = true, alfa1 = true;
    for (u32 v : t) opaca &= v >> 24 == 255, alfa1 &= v >> 24 == 255 || v >> 24 == 0;
    const bool quince = p.fmt == 5 || p.fmt == 14 || (p.fmt >= 8 && p.fmt <= 10 && p.paletaFmt);
    if (quince && opaca) img.fmt = I_565;
    else if (quince && alfa1) img.fmt = I_5551;
    else img.fmt = I_RGBA8;
    img.px.resize(size_t(texeles) * bytesPorTexel(img.fmt));
    if (img.fmt == I_RGBA8) {
        memcpy(img.px.data(), t.data(), img.px.size());
    } else {
        for (u32 i = 0; i < texeles; i++) {
            const u32 v = t[i], r = v & 255, g = v >> 8 & 255, b = v >> 16 & 255;
            const u16 x = img.fmt == I_565 ? a565(r, g, b) : a5551(r, g, b, v >> 24);
            memcpy(img.px.data() + 2 * i, &x, 2);
        }
    }
    return true;
}

std::shared_ptr<Imagen> Texturas::buscar(const TexPedida& p, u64 cuadro) {
    u32 bytes = 0;
    for (u32 n = 0; n < p.niveles; n++) bytes += bytesTextura(p.fmt, texelesNivel(p.ancho, n), texelesNivel(p.alto, n));
    const u8* src = memoria.ver(p.dir, bytes);
    if (!src) {
        bytes = bytesTextura(p.fmt, p.ancho, p.alto);
        if (!(src = memoria.ver(p.dir, bytes))) return nullptr;
    }
    const u32 k[4] = {p.dir, p.ancho | p.alto << 12 | p.fmt << 24, p.niveles | p.paletaFmt << 8, 0};
    u64 hp = 0;
    if (p.fmt >= 8 && p.fmt <= 10) hp = huella(p.paleta, std::min<u32>(p.fmt == 8 ? 32 : p.fmt == 9 ? 512 : 32768, p.paletaMax), 7);
    const u64 clave = huella(k, sizeof k, hp);
    Entrada& e = mapa[clave];
    e.usada = cuadro;
    if (e.img && e.revisada == cuadro) return e.img;
    e.revisada = cuadro;
    u32 escrita = 0;
    {
        std::lock_guard<std::mutex> l(cerrojo);
        if (!escrituras.empty())
            if (auto w = escrituras.find(p.dir & 0x1FFFFFFF); w != escrituras.end()) escrita = w->second;
    }
    if (escrita) {
        {
            // Cuadro de video: se sabe si cambió sin mirar los datos.
            if (e.img && e.escritura == escrita) return e.img;
            auto img = std::make_shared<Imagen>();
            if (!decodificarTextura(*img, p, src, bytes)) return nullptr;
            e.escritura = escrita, e.hMuestra = 0;
            img->ident = clave ^ u64(escrita) << 32;
            e.bytes = u32(img->px.size());
            return e.img = img;
        }
    }
    // Revisar megas de texturas en cada cuadro costaría milisegundos: 32
    // líneas repartidas detectan una carga nueva, y además un dieciseisavo
    // completo por cuadro atrapa cualquier cambio pequeño.
    const u32 trozo = (bytes + 15) / 16;
    auto hTrozo = [&](u32 i) { return i * trozo < bytes ? huella(src + i * trozo, std::min(trozo, bytes - i * trozo)) : 0; };
    u64 hm = bytes;
    const u32 salto = std::max<u32>(bytes / 32 & ~31u, 32);
    for (u32 i = 0; i < 32 && i * salto + 32 <= bytes; i++) hm = huella(src + i * salto, 32, hm);
    if (e.img && e.hMuestra == hm) {
        const u32 t = e.turno++ & 15;
        if (hTrozo(t) == e.hTrozo[t]) return e.img;
    }
    auto img = std::make_shared<Imagen>();
    if (!decodificarTextura(*img, p, src, bytes)) return nullptr;
    e.hMuestra = hm;
    img->ident = huella(&hm, 8, clave);
    for (u32 i = 0; i < 16; i++) e.hTrozo[i] = hTrozo(i);
    e.bytes = u32(img->px.size());
    e.img = img;
    return img;
}

void Texturas::anotarEscritura(u32 dir) {
    std::lock_guard<std::mutex> l(cerrojo);
    if (escrituras.size() > 64) escrituras.clear();  // otro video, otras direcciones
    escrituras[dir & 0x1FFFFFFF] = ++version;
}

void Texturas::podar(u64 cuadro) {
    size_t total = 0;
    for (auto& [k, e] : mapa) total += e.bytes;
    static const size_t tope = size_t(opcion("BIZNAGA_TEXTURAS_MB", 64)) << 20;
    const u64 edad = total > tope ? 60 : 1200;
    for (auto it = mapa.begin(); it != mapa.end();) it = it->second.usada + edad < cuadro ? mapa.erase(it) : std::next(it);
}
Texturas& texturas() {
    static Texturas t;
    return t;
}
}  // namespace bz
