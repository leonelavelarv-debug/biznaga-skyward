#include <algorithm>
#include <unordered_map>
#include <unordered_set>

#include "pintor.h"

namespace bz {
namespace {
struct Planificador {
    const Cuadro& c;
    PlanCuadro p;
    std::vector<u32> escena;                 // dibujos que esperan
    std::unordered_set<u32> leeEscena;       // copias que esos dibujos leen
    std::vector<u32> tDib, tCop;             // franja: dibujos y copias que esperan
    std::vector<Paso> taller;                // pasos de la franja ya ordenados
    std::vector<bool> sobra;                 // por copia

    template <class F>
    void leidas(const Dibujo& d, F f) {
        for (int t = 0; t < 8; t++)
            if ((d.texUsadas >> t & 1) && d.tex[t] != ~0u && c.refs[d.tex[t]].copia) f(c.refs[d.tex[t]].copia & 0xFFFFFF);
    }
    // Copias que nadie lee antes de que otra las sobrescriba.
    void marcarSobrantes() {
        sobra.assign(c.copias.size(), false);
        std::unordered_map<u32, bool> luego;  // destino -> ¿leído antes de la siguiente escritura?
        for (size_t i = c.ops.size(); i-- > 0;) {
            const Op& o = c.ops[i];
            if (o.tipo == Op::DIBUJO) {
                leidas(c.dibujos[o.i], [&](u32 d) { luego[d] = true; });
            } else if (!c.copias[o.i].xfb) {
                const u32 d = c.copias[o.i].destino;
                auto it = luego.find(d);
                sobra[o.i] = it != luego.end() && !it->second;
                luego[d] = false;
            }
        }
    }
    void soltarCopiasTaller() {
        if (tCop.empty()) return;
        soltarDibujosTaller();
        for (u32 k : tCop) {
            Paso s{Paso::COPIA, {}, k, sobra[k]};
            taller.push_back(std::move(s));
        }
        tCop.clear();
    }
    void soltarDibujosTaller() {
        if (tDib.empty()) return;
        taller.push_back({Paso::TALLER, std::move(tDib), 0, false});
        tDib.clear();
    }
    void soltar() {
        soltarCopiasTaller();
        soltarDibujosTaller();
        for (auto& s : taller) p.pasos.push_back(std::move(s));
        taller.clear();
        if (!escena.empty()) p.pasos.push_back({Paso::ESCENA, std::move(escena), 0, false});
        escena.clear();
        leeEscena.clear();
    }
    void dibujo(u32 i) {
        const Dibujo& d = c.dibujos[i];
        const bool enFranja = d.toca.y1 > kEscenaAlto, enEscena = d.toca.y0 < kEscenaAlto;
        if (enFranja) {
            // Una copia que espera se adelanta si este dibujo pisa su región
            // o lee su resultado.
            bool choca = false;
            for (u32 k : tCop) {
                const Copia& q = c.copias[k];
                choca |= q.origen.toca(d.toca);
                leidas(d, [&](u32 a) { choca |= a == q.destino; });
            }
            if (choca) soltarCopiasTaller();
            tDib.push_back(i);
            p.dibujosTaller++;
        }
        if (enEscena) {
            escena.push_back(i);
            leidas(d, [&](u32 a) { leeEscena.insert(a); });
        }
    }
    void copia(u32 i) {
        const Copia& q = c.copias[i];
        if (q.origen.y0 >= kEscenaAlto && !q.z) {
            // La franja se ejecuta antes que la escena pendiente: solo vale si
            // la escena no leyó ya la versión anterior de esa textura.
            if (leeEscena.count(q.destino)) soltar();
            for (u32 k : tCop)
                if (c.copias[k].destino == q.destino || (c.copias[k].borra && c.copias[k].origen.toca(q.origen))) {
                    soltarCopiasTaller();
                    break;
                }
            tCop.push_back(i);
            return;
        }
        soltar();
        p.pasos.push_back({Paso::COPIA, {}, i, !q.xfb && sobra[i]});
    }
    void hud() {
        // El HUD: cola de dibujos 2D sin profundidad ni alfa de destino, justo
        // antes de la copia a pantalla que borra el EFB.
        if (p.pasos.size() < 2) return;
        const Paso& fin = p.pasos.back();
        if (fin.tipo != Paso::COPIA) return;
        const Copia& q = c.copias[fin.copia];
        if (!q.xfb || !q.borra || !q.borraColor) return;
        const int e = int(p.pasos.size()) - 2;
        const Paso& s = p.pasos[e];
        if (s.tipo != Paso::ESCENA) return;
        u32 j = u32(s.dibujos.size());
        while (j > 0) {
            const Dibujo& d = c.dibujos[s.dibujos[j - 1]];
            const bool alfaDst = d.gl.mezcla && (d.gl.src >= 6 || d.gl.dst >= 6);
            if (!d.orto || (d.gl.zPrueba && d.gl.zFunc != 7) || alfaDst || d.gl.logica || d.gl.pf != c.dibujos[s.dibujos.back()].gl.pf) break;
            // Reponer una zona guardada o sumar un efecto es parte de la escena:
            // va a su misma escala. Reponerla después de ampliar dejaba sin
            // cubrir la fracción de píxel del borde (una línea vertical).
            if ((d.toca.x1 - d.toca.x0) * (d.toca.y1 - d.toca.y0) >= kEfbAncho * kEscenaAlto / 8) {
                bool lee = false;
                leidas(d, [&](u32) { lee = true; });
                if (lee) break;
            }
            j--;
        }
        if (j < s.dibujos.size()) p.pasoHud = e, p.desdeHud = j;
    }
};
}  // namespace

PlanCuadro planificar(const Cuadro& c) {
    Planificador P{c, {}, {}, {}, {}, {}, {}, {}};
    P.marcarSobrantes();
    for (const Op& o : c.ops) o.tipo == Op::DIBUJO ? P.dibujo(o.i) : P.copia(o.i);
    P.soltar();
    P.hud();
    for (const Paso& s : P.p.pasos) P.p.omitidas += s.omitida;
    return std::move(P.p);
}

const char* nombreSonda(int s) {
    static const char* n[SO_N] = {"normal", "sin píxeles", "sin geometría", "media resolución", "sin copias", "sin desenfoque"};
    return s >= 0 && s < SO_N ? n[s] : "?";
}
}  // namespace bz
