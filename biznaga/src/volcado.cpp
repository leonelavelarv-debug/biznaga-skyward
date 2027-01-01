// Lista legible de lo que un cuadro dibuja y copia, para acompañar a una
// captura: con ella se sabe qué orden pintó cada zona sin tener la consola.
// Solo estado y direcciones; ni texturas ni geometría del juego.
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <vector>

#include "pintor.h"

namespace bz {
namespace {
u32 rgba(const float* c) {
    u32 v = 0;
    for (int i = 0; i < 4; i++) v = v << 8 | u32(std::clamp(c[i] * 255.f + .5f, 0.f, 255.f));
    return v;
}
}  // namespace

void volcar(const Cuadro& c, FILE* f) {
    const PlanCuadro p = planificar(c);
    std::vector<bool> omitida(c.copias.size());
    for (const Paso& s : p.pasos)
        if (s.tipo == Paso::COPIA) omitida[s.copia] = s.omitida;
    fprintf(f, "cuadro %llu: %zu dibujos, %zu copias, %zu estados\n", static_cast<unsigned long long>(c.numero), c.dibujos.size(), c.copias.size(), c.claves.size());
    u32 iguales = 0;
    const Dibujo* a = nullptr;
    auto cerrar = [&] {
        if (iguales) fprintf(f, "      y %u más con el mismo estado\n", iguales);
        iguales = 0, a = nullptr;
    };
    for (const Op& o : c.ops) {
        if (o.tipo != Op::DIBUJO) {
            cerrar();
            const Copia& q = c.copias[o.i];
            fprintf(f, "C%u (%d,%d)-(%d,%d) -> %06x fmt %d%s%s%s pf %d%s borra %d%d%d %08x z %.4f filtro %d/%d/%d%s\n", o.i, q.origen.x0, q.origen.y0, q.origen.x1,
                    q.origen.y1, q.destino, q.formato, q.z ? " Z" : "", q.intensidad ? " I" : "", q.mitad ? " mitad" : "", q.pf, q.xfb ? " PANTALLA" : "",
                    q.borra && q.borraColor, q.borra && q.borraAlfa, q.borra && q.borraZ, rgba(q.color), double(q.zBorrado), q.filtro[0], q.filtro[1], q.filtro[2],
                    omitida[o.i] ? " (omitida)" : "");
            continue;
        }
        const Dibujo& d = c.dibujos[o.i];
        // Las mallas 3D seguidas con el mismo estado se cuentan juntas.
        if (a && !d.orto && !d.lote && !a->lote && a->clave == d.clave && a->gl == d.gl && !memcmp(a->vp, d.vp, sizeof d.vp) && !memcmp(&a->recorte, &d.recorte, sizeof(Rect))) {
            iguales++;
            continue;
        }
        cerrar();
        a = &d;
        const ClaveTev& k = c.claves[d.clave];
        const EstadoGl& g = d.gl;
        if (d.lote) fprintf(f, "L%u: %u dibujos unidos%s\n", o.i, d.lote, d.instancias > 1 ? " (la misma malla)" : "");
        fprintf(f, "D%u %s tri %u toca (%d,%d)-(%d,%d) vp %.0f,%.0f,%.0f,%.0f pf %d mezcla %d %d/%d%s masc %d z %d%d%d cara %d alfa %d:%d%s\n", o.i, d.orto ? "2D" : "3D",
                d.idxCuenta / 3, d.toca.x0, d.toca.y0, d.toca.x1, d.toca.y1, double(d.vp[0]), double(d.vp[1]), double(d.vp[2]), double(d.vp[3]), g.pf, g.mezcla, g.src, g.dst,
                g.resta ? " resta" : "", g.mascara, g.zPrueba, g.zFunc, g.zEscribe, g.cara, g.dstAlfa, g.dstAlfaValor, g.logica ? " OR" : "");
        BloquePix b;
        memcpy(&b, c.ubo.data() + d.pix, sizeof b);
        fprintf(f, "   canal %04x %04x %04x %04x prueba %02x ref %.0f %.0f ztex %d ind %d reg %08x %08x %08x %08x k %08x %08x %08x %08x", k.canCtrl[0], k.canCtrl[1], k.canCtrl[2],
                k.canCtrl[3], k.alfaPrueba, double(b.ref[0]), double(b.ref[1]), k.zTex, k.indirectas, rgba(b.reg[0]), rgba(b.reg[1]), rgba(b.reg[2]), rgba(b.reg[3]),
                rgba(b.konst[0]), rgba(b.konst[1]), rgba(b.konst[2]), rgba(b.konst[3]));
        if (d.luz != ~0u) {
            BloqueLuz l;
            memcpy(&l, c.ubo.data() + d.luz, sizeof l);
            fprintf(f, " material %08x %08x", rgba(l.material[0]), rgba(l.material[1]));
        }
        fprintf(f, "\n   tev");
        for (int s = 0; s < k.etapas; s++) fprintf(f, " %06x/%06x/%03x", k.color[s], k.alfa[s], k.orden[s]);
        fprintf(f, "\n");
        if (k.indirectas) {
            fprintf(f, "   indirecta ref %06x escala %02x %02x orden", k.indRef, k.indEscala[0], k.indEscala[1]);
            for (int s = 0; s < k.etapas; s++) fprintf(f, " %06x", k.indCmd[s]);
            for (int m = 0; m < 6; m++) fprintf(f, "%s%.5g %.5g %.5g %.5g", m ? " | " : " matriz ", double(b.indMtx[m][0]), double(b.indMtx[m][1]), double(b.indMtx[m][2]), double(b.indMtx[m][3]));
            for (int t = 0; t < 8; t++)
                if (d.texUsadas >> t & 1) fprintf(f, " t%d %gx%g %.6g %.6g", t, double(b.tamTex[t][0]), double(b.tamTex[t][1]), double(b.tamTex[t][2]), double(b.tamTex[t][3]));
            fprintf(f, "\n");
        }
        for (int t = 0; t < 8; t++) {
            if (!(d.texUsadas >> t & 1)) continue;
            if (d.tex[t] == ~0u) {
                fprintf(f, "   t%d SIN TEXTURA\n", t);
                continue;
            }
            const RefTex& r = c.refs[d.tex[t]];
            if (r.copia) fprintf(f, "   t%d copia %06x muestreo %x\n", t, r.copia & 0xFFFFFF, r.muestreo);
            else if (r.img) fprintf(f, "   t%d imagen %ux%u fmt %d muestreo %x\n", t, r.img->ancho, r.img->alto, int(r.img->fmt), r.muestreo);
        }
        // Coordenadas: de dónde salen y por qué matrices pasan.
        const Disposicion p2 = disponer(k);
        std::vector<float> m(size_t(p2.total) * 4);
        memcpy(m.data(), c.ubo.data() + d.geo, m.size() * 4);
        auto filas = [&](const char* n, int i) {
            if (i < 0) return;
            fprintf(f, " %s", n);
            for (int j = 0; j < 12; j++) fprintf(f, "%s%.4g", j % 4 ? " " : j ? " | " : " ", double(m[size_t(i) * 4 + size_t(j)]));
        };
        for (int i = 0; i < k.generadores; i++) {
            if (!k.gen[i]) continue;
            fprintf(f, "   uv%d %04x q %d hueso %d normal %d", i, k.gen[i], k.proyectada >> i & 1, k.tmi, k.nrm);
            filas("M", p2.gen[i]), filas("P", p2.post[i]);
            fprintf(f, "\n");
        }
    }
    cerrar();
}
}  // namespace bz
