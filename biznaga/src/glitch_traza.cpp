// Resumen de las órdenes de un cuadro para el diagnóstico: se hace justo después de
// pintarlo, porque el Cuadro se suelta enseguida.
#include <algorithm>

#include "glitch.h"

namespace bz {
namespace {
bool noFinito(u32 v) { return (v & 0x7F800000) == 0x7F800000; }
u32 corta(u64 h) { return u32(h ^ h >> 32); }
u32 leer32(const u8* p) {
    u32 v;
    memcpy(&v, p, 4);
    return v;
}
u32 tamDe(u64 k) {
    FormatoVtx f;
    f.pos = k & 3, f.nrm = k >> 2 & 3, f.clr = k >> 4 & 3, f.tmi = k >> 6 & 1;
    for (int i = 0; i < 8; i++) f.uv[i] = k >> (8 + 2 * i) & 3;
    return f.tam();
}
s16 s(int v) { return s16(std::clamp(v, -32768, 32767)); }
u32 empacar(const EstadoGl& g) {
    return u32(g.mezcla & 1) | u32(g.src & 7) << 1 | u32(g.dst & 7) << 4 | u32(g.resta & 1) << 7 | u32(g.logica & 1) << 8 | u32(g.mascara & 3) << 9 | u32(g.zPrueba & 1) << 11 |
           u32(g.zFunc & 7) << 12 | u32(g.zEscribe & 1) << 15 | u32(g.cara & 3) << 16 | u32(g.dstAlfa & 1) << 18 | u32(g.pf & 3) << 19 | u32(g.dstAlfaValor) << 24;
}
}  // namespace

const char* nombreCampo(int c) {
    static const char* n[] = {"proyección", "posición", "normal", "coordenada de textura", "segunda matriz de textura", "matrices de huesos", "matrices de normales", "matrices de textura por vértice", "vértice"};
    return c >= 0 && c < 9 ? n[c] : "?";
}

void revisarMallas(const Cuadro& c) {
    for (const Dibujo& d : c.dibujos) {
        if (!d.malla || d.malla->vbo || d.malla->revisada) continue;
        Malla& m = *d.malla;
        m.revisada = true;
        if (m.fmt.pos != P_FLOAT) continue;
        const u32 t = m.fmt.tam();
        for (size_t i = 0; i + 12 <= m.vtx.size() && !m.malVertice; i += t)
            for (int k = 0; k < 3; k++)
                if (const u32 v = leer32(m.vtx.data() + i + 4 * k); noFinito(v)) {
                    m.malVertice = u32(i / t) + 1, m.malValor = v;
                    break;
                }
    }
}

void trazar(const Cuadro& c, const Ejecucion& e, Traza& t) {
    t.op.clear();
    t.total = u32(c.ops.size());
    t.malos = 0;
    // Una clave la usan muchos dibujos: su huella y su disposición, una sola vez.
    static std::vector<u32> hClave;
    static std::vector<Disposicion> disp;
    hClave.resize(c.claves.size()), disp.resize(c.claves.size());
    for (size_t i = 0; i < c.claves.size(); i++) hClave[i] = corta(huella(&c.claves[i], sizeof(ClaveTev))), disp[i] = disponer(c.claves[i]);
    // Dibujos seguidos comparten bloques de constantes.
    u32 uGeo = ~0u, uClave = ~0u, hMtx = 0, uPix = ~0u, uLuz = ~1u, hCte = 0;
    bool geoMalo = false;
    auto malo = [&](u32 orden, int campo, u32 indice, u32 v, const float* m, int n) {
        if (t.malos++ >= 8) return;
        ValorMalo& x = t.malo[t.malos - 1];
        x = {};
        x.orden = u16(orden), x.campo = u8(campo), x.indice = indice, x.valor = v;
        memcpy(x.m, m, size_t(n) * 4);
    };
    for (size_t k = 0; k < c.ops.size() && t.op.size() < Traza::kMax; k++) {
        const Op& o = c.ops[k];
        TrazaOp x;
        x.orden = u16(k);
        if (o.tipo == Op::COPIA) {
            const Copia& q = c.copias[o.i];
            x.bits = u8(1 | (q.xfb ? 8 : 0));
            x.suerte = o.i < e.copia.size() ? e.copia[o.i] : 0;
            x.r[0] = s(q.origen.x0), x.r[1] = s(q.origen.y0), x.r[2] = s(q.origen.x1), x.r[3] = s(q.origen.y1);
            x.tri = q.destino;
            x.gl = u32(q.formato) | u32(q.pf) << 8 | u32(q.borra) << 16 | u32(q.mitad) << 17 | u32(q.z) << 18 | u32(q.intensidad) << 19;
            x.cte = corta(huella(q.color, sizeof q.color, comoU32(q.zBorrado)));
            t.op.push_back(x);
            continue;
        }
        const Dibujo& d = c.dibujos[o.i];
        x.suerte = o.i < e.dibujo.size() ? e.dibujo[o.i] : 0;
        x.bits = u8((d.orto ? 2 : 0) | (d.malla ? 4 : 0));
        x.r[0] = s(d.toca.x0), x.r[1] = s(d.toca.y0), x.r[2] = s(d.toca.x1), x.r[3] = s(d.toca.y1);
        x.tri = d.idxCuenta / 3;
        x.shader = hClave[d.clave];
        u64 ht = 1;
        for (int i = 0; i < 8; i++) {
            if (!(d.texUsadas >> i & 1)) continue;
            if (d.tex[i] == ~0u) {
                x.bits |= 32, ht = ht * 31 + 7;
                continue;
            }
            const RefTex& r = c.refs[d.tex[i]];
            const u64 v[2] = {r.copia ? u64(r.copia & 0xFFFFFF) | 1ull << 40 : r.img ? r.img->ident : 0, u64(r.muestreo) | u64(i) << 32};
            ht = huella(v, sizeof v, ht);
        }
        x.tex = corta(ht);
        if (d.malla) {
            x.geo = corta(d.malla->ident);
            if (d.malla->malVertice) {
                const float v[3] = {comoFloat(d.malla->malValor), 0, 0};
                x.bits |= 16, malo(u32(k), 8, d.malla->malVertice - 1, d.malla->malValor, v, 3);
            }
        } else {
            const u32 tam = tamDe(d.vfmt);
            const u8* p = c.vtx.data() + d.vtxByte;
            const size_t n = size_t(d.vtxCuenta) * tam;
            x.geo = d.vtxByte + n <= c.vtx.size() ? corta(huella(p, n, d.vfmt)) : 0;
            if ((d.vfmt & 3) == P_FLOAT && x.geo)
                for (u32 i = 0; i < d.vtxCuenta && !(x.bits & 16); i++)
                    for (int q = 0; q < 3; q++)
                        if (const u32 v = leer32(p + size_t(i) * tam + 4 * q); noFinito(v)) {
                            float w[3];
                            memcpy(w, p + size_t(i) * tam, 12);
                            x.bits |= 16, malo(u32(k), 8, i, v, w, 3);
                            break;
                        }
        }
        // Matrices: solo las filas que esta clave usa; el resto del bloque no se escribe.
        if (d.geo != uGeo || d.clave != uClave) {
            const Disposicion& L = disp[d.clave];
            uGeo = d.geo, uClave = d.clave;
            geoMalo = false;
            u64 h = 3;
            const u8* g = c.ubo.data() + d.geo;
            auto filas = [&](int campo, int fila, int cuantas) {
                if (fila < 0 || size_t(d.geo) + size_t(fila + cuantas) * 16 > c.ubo.size()) return;
                h = huella(g + size_t(fila) * 16, size_t(cuantas) * 16, h);
                for (int i = 0; i < cuantas * 4; i++)
                    if (const u32 v = leer32(g + (size_t(fila) * 4 + size_t(i)) * 4); noFinito(v)) {
                        const int m = campo == 0 ? 0 : i / 12 * 12, hay = std::min(12, cuantas * 4 - m);
                        float w[12] = {};
                        memcpy(w, g + (size_t(fila) * 4 + size_t(m)) * 4, size_t(hay) * 4);
                        geoMalo = true;
                        malo(u32(k), campo, u32(i), v, w, 12);
                        break;
                    }
            };
            filas(0, 0, 4), filas(1, L.vista, 3), filas(2, L.normal, 3);
            for (int i = 0; i < 8; i++) filas(3, L.gen[i], 3), filas(4, L.post[i], 3);
            const int r = int(std::min<u32>(d.ranuras, kRanuras));
            filas(5, L.paletaP, 3 * r), filas(6, L.paletaN, 3 * r);
            hMtx = corta(h);
        }
        x.mtx = hMtx;
        if (geoMalo) x.bits |= 16;
        if (d.pix != uPix || d.luz != uLuz) {
            uPix = d.pix, uLuz = d.luz;
            u64 h = huella(c.ubo.data() + d.pix, sizeof(BloquePix), 5);
            if (d.luz != ~0u) h = huella(c.ubo.data() + d.luz, sizeof(BloqueLuz), h);
            hCte = corta(h);
        }
        x.cte = hCte;
        x.gl = empacar(d.gl);
        t.op.push_back(x);
    }
}
}  // namespace bz
