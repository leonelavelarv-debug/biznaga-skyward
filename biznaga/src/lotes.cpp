#include "lotes.h"

#include <string.h>

namespace bz {
std::atomic<bool> unirActivo{false};
Lotes lotes;

bool Lotes::listo(const ClaveTev& k) {
    const u64 h = huella(&k, sizeof k);
    std::lock_guard<std::mutex> l(c);
    auto [it, nuevo] = estado.try_emplace(h, u8(PEDIDO));
    if (nuevo) pedidos.push_back(k);
    return it->second == LISTO;
}
void Lotes::olvidar() {
    std::lock_guard<std::mutex> l(c);
    estado.clear(), pedidos.clear();
}

namespace {
constexpr u32 kMinLote = 3, kMallaChica = Malla::kChica, kSueltosMax = 60000;

// Mirar qué lee un shader es generarlo: una vez por clave en toda la partida.
struct Fija { bool apta = false; u32 total = 0, regs = 0; ClaveTev lote; };
const Fija& mirar(const ClaveTev& k) {
    // Solo la usa el hilo que interpreta, que al salir puede seguir vivo: no se destruye.
    static auto& vistas = *new std::unordered_map<u64, Fija>;
    if (vistas.size() > 8192) vistas.clear();
    auto [it, nueva] = vistas.try_emplace(huella(&k, sizeof k));
    Fija& f = it->second;
    if (nueva) {
        f.apta = loteable(k);
        f.total = u32(disponer(k).total), f.regs = registrosLote(k);
        f.lote = k, f.lote.marcarLote();
    }
    return f;
}
struct DeClave {          // por clave del cuadro
    int apta = -1;        // -1 sin mirar, 0 no, 1 sí
    u32 total = 0, regs = 0, paso = 0, iLote = ~0u;
};
struct Unidor {
    Cuadro& c;
    std::vector<DeClave> info;
    std::vector<Dibujo> sale;
    std::vector<Op> ops;
    std::vector<u32> tanda;  // dibujos seguidos que pueden ir juntos

    DeClave& de(u32 i) {
        DeClave& d = info[i];
        if (d.apta >= 0) return d;
        const Fija& k = mirar(c.claves[i]);
        d.apta = 0;
        if (!k.apta) return d;
        d.regs = k.regs, d.total = k.total;
        d.paso = d.total + u32(__builtin_popcount(d.regs));
        if (!lotes.listo(k.lote)) return d;
        d.iLote = u32(c.claves.size());
        d.apta = 1;
        c.claves.push_back(k.lote);  // no toca `info`: los índices nuevos no se consultan
        return d;
    }
    bool mismaTextura(const Dibujo& a, const Dibujo& b) const {
        if (a.texUsadas != b.texUsadas) return false;
        for (int t = 0; t < 8; t++) {
            if (!(a.texUsadas >> t & 1) || a.tex[t] == b.tex[t]) continue;
            if (a.tex[t] == ~0u || b.tex[t] == ~0u) return false;
            const RefTex &x = c.refs[a.tex[t]], &y = c.refs[b.tex[t]];
            if (x.img != y.img || x.copia != y.copia || x.muestreo != y.muestreo) return false;
        }
        return true;
    }
    bool entra(const Dibujo& d) {  // ¿puede ir en algún lote?
        if (d.gl.logica || d.toca.y1 > kEscenaAlto || !de(d.clave).apta) return false;
        // Un cuadro 2D que lee una copia puede ser un paso de un efecto: el plan mira su caja.
        if (d.orto)
            for (int t = 0; t < 8; t++)
                if ((d.texUsadas >> t & 1) && d.tex[t] != ~0u && c.refs[d.tex[t]].copia) return false;
        return true;
    }
    bool juntos(const Dibujo& a, const Dibujo& b) const {
        constexpr size_t cola = offsetof(BloquePix, ref);  // los registros van en la ranura
        return a.clave == b.clave && a.vfmt == b.vfmt && a.luz == b.luz && a.primitiva == b.primitiva && a.orto == b.orto && a.gl == b.gl && !memcmp(a.vp, b.vp, sizeof a.vp) &&
               !memcmp(&a.recorte, &b.recorte, sizeof(Rect)) && mismaTextura(a, b) &&
               (a.pix == b.pix || !memcmp(c.ubo.data() + a.pix + cola, c.ubo.data() + b.pix + cola, sizeof(BloquePix) - cola));
    }
    void echar(Dibujo&& d) {
        ops.push_back({Op::DIBUJO, u32(sale.size())});
        sale.push_back(std::move(d));
    }
    // Las constantes de tanda[i..i+n), una ranura cada uno.
    u32 ranuras(size_t i, u32 n) {
        const DeClave& k = info[c.dibujos[tanda[i]].clave];
        const size_t pos = (c.ubo.size() + alineaUbo - 1) & ~size_t(alineaUbo - 1);
        c.ubo.resize(pos + size_t(n) * k.paso * 16);
        u8* o = c.ubo.data() + pos;
        for (u32 j = 0; j < n; j++) {
            const Dibujo& d = c.dibujos[tanda[i + j]];
            memcpy(o, c.ubo.data() + d.geo, k.total * 16), o += k.total * 16;
            for (u32 r = 0; r < 8; r++)
                if (k.regs >> r & 1) memcpy(o, c.ubo.data() + d.pix + r * 16, 16), o += 16;
        }
        return u32(pos);
    }
    void base(Dibujo& d, size_t i, u32 n) {
        d.geo = ranuras(i, n);
        d.lote = n;
        for (u32 j = 1; j < n; j++) {
            const Rect& t = c.dibujos[tanda[i + j]].toca;
            d.toca = {std::min(d.toca.x0, t.x0), std::min(d.toca.y0, t.y0), std::max(d.toca.x1, t.x1), std::max(d.toca.y1, t.y1)};
        }
        d.clave = info[d.clave].iLote;
        c.unidos += n - 1;
    }
    void repetida(size_t i, u32 n) {  // la misma malla n veces
        Dibujo d = c.dibujos[tanda[i]];
        base(d, i, n);
        d.instancias = n;
        echar(std::move(d));
    }
    static void ponerRanura(u8* v, u32 n, u32 pd, bool real, u32 r) {
        const float f = float(r);
        const s16 s = s16(r);
        if (real) for (u32 i = 0; i < n; i++) memcpy(v + size_t(i) * pd + 12, &f, 4);
        else for (u32 i = 0; i < n; i++) memcpy(v + size_t(i) * pd + 6, &s, 2);
    }
    void sueltos(size_t i, u32 n) {  // vértices seguidos en el búfer del cuadro
        if (n < kMinLote) {
            for (u32 j = 0; j < n; j++) echar(Dibujo(c.dibujos[tanda[i + j]]));
            return;
        }
        Dibujo d = c.dibujos[tanda[i]];
        const bool real = (d.vfmt & 3) == P_FLOAT;
        u32 pd = 0, vt = 0, ix = 0;
        bool seguidos = true;
        {
            FormatoVtx f;
            f.pos = d.vfmt & 3, f.nrm = d.vfmt >> 2 & 3, f.clr = d.vfmt >> 4 & 3, f.tmi = d.vfmt >> 6 & 1;
            for (int u = 0; u < 8; u++) f.uv[u] = d.vfmt >> (8 + 2 * u) & 3;
            pd = f.tam();
        }
        for (u32 j = 0; j < n; j++) {
            const Dibujo& x = c.dibujos[tanda[i + j]];
            seguidos &= !x.malla && x.vtxByte == d.vtxByte + vt * pd && x.idxPrimero == d.idxPrimero + ix;
            vt += x.vtxCuenta, ix += x.idxCuenta;
        }
        u32 vb = d.vtxByte, ib = d.idxPrimero;
        if (!seguidos) {
            vb = u32((c.vtx.size() + pd - 1) / pd * pd), ib = u32(c.idx.size());
            c.vtx.resize(vb + size_t(vt) * pd), c.idx.resize(ib + size_t(ix));
        }
        u32 v0 = 0, i0 = 0;
        for (u32 j = 0; j < n; j++) {
            const Dibujo& x = c.dibujos[tanda[i + j]];
            u8* v = c.vtx.data() + vb + size_t(v0) * pd;
            u16* q = c.idx.data() + ib + i0;
            if (!seguidos) {
                memcpy(v, x.malla ? x.malla->vtx.data() : c.vtx.data() + x.vtxByte, size_t(x.vtxCuenta) * pd);
                memcpy(q, x.malla ? x.malla->idx.data() : c.idx.data() + x.idxPrimero, size_t(x.idxCuenta) * 2);
            }
            ponerRanura(v, x.vtxCuenta, pd, real, j);
            if (v0) for (u32 e = 0; e < x.idxCuenta; e++) q[e] = u16(q[e] + v0);
            v0 += x.vtxCuenta, i0 += x.idxCuenta;
        }
        base(d, i, n);
        d.malla.reset();
        d.vtxByte = vb, d.idxPrimero = ib, d.vtxCuenta = vt, d.idxCuenta = ix;
        echar(std::move(d));
    }
    void soltar() {
        if (tanda.empty()) return;
        const size_t n = tanda.size();
        if (n == 1) {
            echar(std::move(c.dibujos[tanda[0]]));
            tanda.clear();
            return;
        }
        const u32 caben = kBytesLote / 16 / info[c.dibujos[tanda[0]].clave].paso;
        size_t desde = 0;  // sueltos que esperan: [desde, i)
        u32 vtx = 0;
        auto echarSueltos = [&](size_t hasta) {
            if (hasta > desde) sueltos(desde, u32(hasta - desde));
            desde = hasta, vtx = 0;
        };
        for (size_t i = 0; i < n;) {
            const Dibujo& d = c.dibujos[tanda[i]];
            size_t j = i + 1;
            if (d.malla)
                while (j < n && j - i < caben && c.dibujos[tanda[j]].malla == d.malla) j++;
            const bool chica = !d.malla || d.malla->numVtx <= kMallaChica;
            if (d.malla && (j - i >= kMinLote || !chica)) {
                echarSueltos(i);
                if (j - i > 1) repetida(i, u32(j - i));
                else echar(Dibujo(d));
                i = j, desde = i;
                continue;
            }
            if (i - desde >= caben || vtx + d.vtxCuenta > kSueltosMax) echarSueltos(i);
            vtx += d.vtxCuenta;
            i++;
        }
        echarSueltos(n);
        tanda.clear();
    }
    void correr() {
        for (const Op& o : c.ops) {
            if (o.tipo != Op::DIBUJO) {
                soltar();
                ops.push_back(o);
                continue;
            }
            const Dibujo& d = c.dibujos[o.i];
            if (!entra(d)) {
                soltar();
                echar(std::move(c.dibujos[o.i]));
                continue;
            }
            if (!tanda.empty() && !juntos(c.dibujos[tanda[0]], d)) soltar();
            tanda.push_back(o.i);
        }
        soltar();
        c.ops.swap(ops), c.dibujos.swap(sale);
    }
};
}  // namespace

void unirDibujos(Cuadro& c) {
    if (c.dibujos.size() < kMinLote) return;
    // La memoria se guarda de un cuadro a otro: solo entra aquí el hilo que interpreta.
    static auto& sale = *new std::vector<Dibujo>;
    static auto& ops = *new std::vector<Op>;
    Unidor u{c, {}, std::move(sale), std::move(ops), {}};
    u.info.resize(c.claves.size());
    u.sale.reserve(c.dibujos.size() + c.dibujos.size() / 4), u.ops.reserve(c.ops.size() + c.ops.size() / 4);
    u.correr();
    sale = std::move(u.sale), ops = std::move(u.ops);  // correr() los cambió por los del cuadro
    sale.clear(), ops.clear();
    c.conLotes = true;
}
}  // namespace bz
