// Hilo del juego: comandos GX -> cuadro listo para dibujar.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <algorithm>
#include <atomic>
#include <unordered_map>
#include <unordered_set>

#include "cuadro.h"
#include "gx.h"
#include "lotes.h"
#include "mapa.h"
#include "texturas.h"

namespace bz {
Memoria memoria;
EstadoGx gx;
u16 peToken = 0;
void (*avisoIrq)(int) = nullptr;
Cola cola;
u32 alineaUbo = 64;

long long ahoraNs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000000LL + t.tv_nsec;
}
void registro(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char b[1024];
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    fprintf(stderr, "[biznaga] %s\n", b);
}
const char* opcionTexto(const char* n, const char* d) {
    const char* v = getenv(n);
    return v && *v ? v : d;
}
int opcion(const char* n, int d) {
    const char* v = opcionTexto(n, nullptr);
    return v ? atoi(v) : d;
}

void Cuadro::limpiar() {
    ops.clear(), dibujos.clear(), copias.clear(), claves.clear(), refs.clear(), vtx.clear(), ubo.clear(), idx.clear();
    copiasTex = mallasFijas = mallasNuevas = 0;
    tieneXfb = false;
    nsGx = nsGxJuego = 0;
    unidos = 0, conLotes = false;
}

// --------------------------------------------------------------- entrega --
constexpr u32 kVecesPaso = 30;
void Cola::aprender(const Cuadro& c) {
    std::unordered_map<u32, bool> hechas;
    u32 visto[8] = {};
    for (const Op& o : c.ops) {
        if (o.tipo == Op::COPIA) {
            if (!c.copias[o.i].xfb) hechas[c.copias[o.i].destino] = true;
            memset(visto, 0, sizeof visto);
            continue;
        }
        const Dibujo& d = c.dibujos[o.i];
        for (int t = 0; t < 8; t++) {
            if (!(d.texUsadas >> t & 1) || d.tex[t] == ~0u) continue;
            const u32 r = c.refs[d.tex[t]].copia;
            if (!r || r == visto[t]) continue;  // lo normal: la misma que el dibujo anterior
            visto[t] = r;
            if (!hechas.count(r & 0xFFFFFF)) historia[r & 0xFFFFFF].fuera = true;
        }
    }
    for (auto& h : hechas) historia[h.first].veces++;
    if (historia.size() > 1024) historia.clear();
}
std::unique_ptr<Cuadro> Cola::publicar(std::unique_ptr<Cuadro> c) {
    std::lock_guard<std::mutex> l(cerrojo);
    aprender(*c);
    lista.push_back(std::shared_ptr<Cuadro>(std::move(c)));
    // Un cuadro viejo sobra si los siguientes repiten todas sus copias.
    for (size_t i = 0; i + 1 < lista.size();) {
        bool sobra = true;
        for (const Copia& a : lista[i]->copias) {
            if (a.xfb) continue;
            const Historia& h = historia[a.destino];
            bool repetida = h.veces >= kVecesPaso && !h.fuera;
            for (size_t j = i + 1; j < lista.size() && !repetida; j++)
                for (const Copia& b : lista[j]->copias) repetida |= !b.xfb && b.destino == a.destino;
            if (!repetida) {
                sobra = false;
                break;
            }
        }
        if (sobra) {
            tiradas++;
            usados.push_back(lista[i]);
            lista.erase(lista.begin() + i);
        } else {
            i++;
        }
    }
    // Reciclar la memoria de un cuadro que ya nadie tenga.
    for (size_t i = 0; i < usados.size(); i++) {
        if (usados[i].use_count() != 1) continue;
        auto n = std::make_unique<Cuadro>();
        std::swap(*n, *usados[i]);
        usados.erase(usados.begin() + i);
        n->limpiar();
        return n;
    }
    if (usados.size() > 8) usados.erase(usados.begin());
    return std::make_unique<Cuadro>();
}
std::unique_ptr<Cuadro> Cola::entregar(std::unique_ptr<Cuadro> c, bool unir) {
    std::unique_ptr<Cuadro> n;
    {
        std::lock_guard<std::mutex> l(cerrojo);
        aMedias.emplace_back(std::move(c), unir);
        enCamino++;
        if (!limpios.empty()) n = std::move(limpios.back()), limpios.pop_back();
    }
    if (!despertarLector()) terminar();
    return n ? std::move(n) : std::make_unique<Cuadro>();
}
void Cola::terminar() {
    while (true) {
        std::pair<std::unique_ptr<Cuadro>, bool> t;
        {
            std::lock_guard<std::mutex> l(cerrojo);
            if (aMedias.empty()) return;
            t = std::move(aMedias.front());
            aMedias.erase(aMedias.begin());
        }
        if (t.second) {
            const long long t0 = relojGx();
            unirDibujos(*t.first);
            t.first->nsGx += relojGx() - t0;
        }
        auto n = publicar(std::move(t.first));
        {
            std::lock_guard<std::mutex> l(cerrojo);
            enCamino--;
            if (limpios.size() < 3) limpios.push_back(std::move(n));
        }
        listo.notify_all();
    }
}
void Cola::esperarEntregas() {
    std::unique_lock<std::mutex> l(cerrojo);
    listo.wait(l, [&] { return enCamino == 0; });
}
std::shared_ptr<Cuadro> Cola::tomar() {
    std::unique_lock<std::mutex> l(cerrojo);
    // Está a punto de salir: mejor esperarlo que perder un refresco.
    if (lista.empty() && enCamino) listo.wait_for(l, std::chrono::milliseconds(50), [&] { return !lista.empty() || !enCamino; });
    if (lista.empty()) return nullptr;
    auto c = lista.front();
    lista.erase(lista.begin());
    usados.push_back(c);
    return c;
}
int Cola::pendientes() {
    std::lock_guard<std::mutex> l(cerrojo);
    return int(lista.size()) + enCamino;
}

namespace {
std::unique_ptr<Cuadro> cuadro = std::make_unique<Cuadro>();
std::atomic<u64> numero{1};
u32 sucio = S_TODO;

// ------------------------------------------------------ copias del EFB --
// Direcciones cuyo contenido es una copia que vive en la GPU. La memoria de
// la Wii no se escribe: si el juego pone ahí otra cosa, su huella cambia.
struct CopiaViva {
    u32 bytes = 0;
    u32 pasos = 0, huellas[16] = {};
};
std::unordered_map<u32, CopiaViva> copiasVivas;
// Muestras de la memoria que ocuparía la copia (que nunca se escribe ahí): si
// cambian, la CPU puso otra textura en ese sitio.
void muestrear(u32 dir, u32 bytes, CopiaViva& c) {
    const u8* p = memoria.ver(dir, bytes);
    c.bytes = bytes, c.pasos = 0;
    if (!p) return;
    const u32 salto = bytes > 64 * 16 ? (bytes / 16) & ~31u : 32;
    for (u32 i = 0; i < 16 && i * salto + 32 <= bytes; i++) c.huellas[c.pasos++] = u32(huella(p + i * salto, 32, bytes));
}
bool sigueViva(u32 dir, const CopiaViva& c) {
    CopiaViva h;
    muestrear(dir, c.bytes, h);
    if (h.pasos != c.pasos) return false;
    u32 distintas = 0;
    for (u32 i = 0; i < h.pasos; i++) distintas += h.huellas[i] != c.huellas[i];
    // Una sola zona de 32 bytes puede ser un dato suelto de la CPU (cabeceras
    // de EGG); la imagen de la GPU sigue siendo la buena.
    return distintas <= (h.pasos >= 8 ? 1u : 0u);
}

// -------------------------------------------------------------- vértices --
struct Atributo {
    u8 tipo = A_NADA;    // TipoAtr
    u8 desp = 0;         // dentro del vértice del flujo
    u8 comp = 0, fmt = 0, corr = 0;
    u8 arreglo = 0;      // 0 pos, 1 nrm, 2-3 color, 4-11 uv
    u8 tamDato = 0;      // bytes en el arreglo o en el flujo
};
struct Lectura {
    Atributo pos, nrm[3], clr[2], uv[8];
    u8 pmi = 255;                 // desplazamiento del índice de matriz
    u8 tmi[8];                    // de los índices de matriz de textura
    u8 mascaraTmi = 0;
    u8 numNrm = 0;                // 0, 1 (normal) o 3
    u32 paso = 0;
    FormatoVtx fmt;
};
Lectura lecturas[8];
u8 lecturaLista = 0;

const u8 kTamComp[8] = {1, 1, 2, 2, 4, 4, 4, 4};
const u8 kTamColor[8] = {2, 3, 4, 2, 3, 4, 4, 4};

void prepararLectura(int v) {
    Lectura& L = lecturas[v];
    L = Lectura{};
    memset(L.tmi, 255, sizeof L.tmi);
    const u32 lo = gx.vcdLo, hi = gx.vcdHi, a = gx.vat[v][0], b = gx.vat[v][1], c = gx.vat[v][2];
    u32 d = 0;
    if (lo & 1) L.pmi = d++;
    for (int i = 0; i < 8; i++)
        if (lo >> (1 + i) & 1) L.tmi[i] = d++, L.mascaraTmi |= 1 << i;
    auto poner = [&](Atributo& at, u32 tipo, int arreglo, int comp, int fmt, int corr, int tam) {
        at.tipo = tipo;
        at.desp = d;
        at.arreglo = arreglo;
        at.comp = comp;
        at.fmt = fmt;
        at.corr = corr;
        at.tamDato = tam;
        d += tipo == A_DIRECTO ? tam : tipo == A_IND8 ? 1 : tipo == A_IND16 ? 2 : 0;
    };
    {
        const int fmt = a >> 1 & 7, comp = (a & 1) ? 3 : 2;
        poner(L.pos, lo >> 9 & 3, 0, comp, fmt, a >> 4 & 31, comp * kTamComp[fmt]);
        L.fmt.pos = fmt >= 4 ? P_FLOAT : fmt == 2 ? P_U16 : P_S16;
    }
    if (const u32 t = lo >> 11 & 3) {
        const int fmt = a >> 10 & 7;
        const bool nbt = a >> 9 & 1;
        L.numNrm = nbt ? 3 : 1;
        const int tam = 3 * kTamComp[fmt];
        if (nbt && t != A_DIRECTO && !(a >> 31)) {
            // Un índice para los tres vectores seguidos.
            poner(L.nrm[0], t, 1, 3, fmt, 0, tam);
            L.nrm[1] = L.nrm[2] = L.nrm[0];
            L.nrm[1].corr = 1, L.nrm[2].corr = 2;
        } else {
            for (int i = 0; i < L.numNrm; i++) poner(L.nrm[i], t, 1, 3, fmt, t == A_DIRECTO ? 0 : i, tam);
        }
        L.fmt.nrm = L.numNrm;
    }
    for (int i = 0; i < 2; i++) {
        if (const u32 t = lo >> (13 + 2 * i) & 3) {
            const int fmt = a >> (14 + 4 * i) & 7;
            poner(L.clr[i], t, 2 + i, a >> (13 + 4 * i) & 1, fmt, 0, kTamColor[fmt]);
            L.fmt.clr |= 1 << i;
        }
    }
    const u32 cnt[8] = {a >> 21, b, b >> 9, b >> 18, b >> 27, c >> 5, c >> 14, c >> 23};
    const u32 esc[8] = {a >> 25, b >> 4, b >> 13, b >> 22, c, c >> 9, c >> 18, c >> 27};
    for (int i = 0; i < 8; i++) {
        if (const u32 t = hi >> (2 * i) & 3) {
            const int comp = (cnt[i] & 1) ? 2 : 1, fmt = cnt[i] >> 1 & 7;
            poner(L.uv[i], t, 4 + i, comp, fmt, esc[i] & 31, comp * kTamComp[fmt]);
            L.fmt.uv[i] = fmt >= 4 ? UV_FLOAT : fmt == 2 ? UV_U16 : UV_S16;
        }
    }
    L.fmt.tmi = L.mascaraTmi ? 1 : 0;
    L.paso = d;
}
Lectura& lectura(int v) {
    if (!(lecturaLista >> v & 1)) {
        prepararLectura(v);
        lecturaLista |= 1 << v;
    }
    return lecturas[v];
}

// Recorre un atributo en todos los vértices: `f(origen, destino)`.
struct RangoMem { u32 dir = ~0u, fin = 0; };
template <class F>
bool recorrer(const Atributo& at, const u8* flujo, u32 paso, u32 n, u8* dst, u32 pasoDst, u32 extra, RangoMem* rango, F f) {
    if (at.tipo == A_DIRECTO) {
        for (u32 i = 0; i < n; i++) f(flujo + i * paso + at.desp, dst + i * pasoDst);
        return true;
    }
    const u32 base = gx.arregloBase[at.arreglo] + extra, salto = gx.arregloPaso[at.arreglo];
    u32 mn = ~0u, mx = 0;
    if (at.tipo == A_IND8) {
        for (u32 i = 0; i < n; i++) {
            const u32 k = flujo[i * paso + at.desp];
            mn = std::min(mn, k), mx = std::max(mx, k);
        }
    } else {
        for (u32 i = 0; i < n; i++) {
            const u32 k = be16(flujo + i * paso + at.desp);
            mn = std::min(mn, k), mx = std::max(mx, k);
        }
    }
    const u32 lo = base + mn * salto, bytes = (mx - mn) * salto + at.tamDato;
    const u8* m = memoria.ver(lo, bytes);
    if (!m) return false;
    if (rango) {
        RangoMem& r = rango[at.arreglo];
        r.dir = std::min(r.dir, lo), r.fin = std::max(r.fin, lo + bytes);
    }
    m -= size_t(mn) * salto;
    if (at.tipo == A_IND8) {
        for (u32 i = 0; i < n; i++) f(m + size_t(flujo[i * paso + at.desp]) * salto, dst + i * pasoDst);
    } else {
        for (u32 i = 0; i < n; i++) f(m + size_t(be16(flujo + i * paso + at.desp)) * salto, dst + i * pasoDst);
    }
    return true;
}
inline void poner16(u8* d, int v) {
    const s16 x = s16(v);
    memcpy(d, &x, 2);
}
inline s16 bes16(const u8* p) { return s16(be16(p)); }

u32 color(const u8* p, int fmt) {  // -> RGBA8 en memoria (R primero)
    auto e4 = [](u32 v) { return v * 17; };
    auto e5 = [](u32 v) { return v << 3 | v >> 2; };
    auto e6 = [](u32 v) { return v << 2 | v >> 4; };
    auto arma = [](u32 r, u32 g, u32 b, u32 a) { return r | g << 8 | b << 16 | a << 24; };
    switch (fmt) {
    case 0: {
        const u32 v = be16(p);
        return arma(e5(v >> 11), e6(v >> 5 & 63), e5(v & 31), 255);
    }
    case 1:
    case 2: return arma(p[0], p[1], p[2], 255);
    case 3: {
        const u32 v = be16(p);
        return arma(e4(v >> 12), e4(v >> 8 & 15), e4(v >> 4 & 15), e4(v & 15));
    }
    case 4: {
        const u32 v = p[0] << 16 | p[1] << 8 | p[2];
        return arma(e6(v >> 18), e6(v >> 12 & 63), e6(v >> 6 & 63), e6(v & 63));
    }
    default: return arma(p[0], p[1], p[2], p[3]);
    }
}

// Decodifica `n` vértices en `dst`. Una pasada por atributo.
bool decodificar(const Lectura& L, const u8* flujo, u32 n, u8* dst, RangoMem* rango) {
    const u32 pd = L.fmt.tam(), ps = L.paso;
    u32 d = 0;
    bool ok = true;
    const Atributo& P = L.pos;
    if (P.tipo == A_NADA) return false;
    const bool z = P.comp == 3;
    if (L.fmt.pos == P_FLOAT) {
        ok &= recorrer(P, flujo, ps, n, dst, pd, 0, rango, [z](const u8* s, u8* q) {
            u32 v[3] = {be32(s), be32(s + 4), z ? be32(s + 8) : 0};
            memcpy(q, v, 12);
        });
        d = 16;
    } else {
        if (P.fmt == 0)
            ok &= recorrer(P, flujo, ps, n, dst, pd, 0, rango, [z](const u8* s, u8* q) { poner16(q, s[0]), poner16(q + 2, s[1]), poner16(q + 4, z ? s[2] : 0); });
        else if (P.fmt == 1)
            ok &= recorrer(P, flujo, ps, n, dst, pd, 0, rango, [z](const u8* s, u8* q) { poner16(q, s8(s[0])), poner16(q + 2, s8(s[1])), poner16(q + 4, z ? s8(s[2]) : 0); });
        else
            ok &= recorrer(P, flujo, ps, n, dst, pd, 0, rango, [z](const u8* s, u8* q) { poner16(q, be16(s)), poner16(q + 2, be16(s + 2)), poner16(q + 4, z ? be16(s + 4) : 0); });
        d = 8;
    }
    // Ranura de matriz en w.
    for (u32 i = 0; i < n; i++) {
        const u32 r = L.pmi == 255 ? 0 : std::min<u32>((flujo[i * ps + L.pmi] & 63) / 3, kRanuras - 1);
        if (L.fmt.pos == P_FLOAT) {
            const float x = float(r);
            memcpy(dst + i * pd + 12, &x, 4);
        } else {
            poner16(dst + i * pd + 6, int(r));
        }
    }
    for (int k = 0; k < L.numNrm; k++) {
        const Atributo& N = L.nrm[k];
        const u32 extra = N.tipo == A_DIRECTO ? 0 : u32(N.corr) * N.tamDato;
        auto s8n = [](float v) { return u8(s8(std::lround(std::clamp(v, -1.f, 1.f) * 127))); };
        if (N.fmt <= 1) {
            ok &= recorrer(N, flujo, ps, n, dst + d, pd, extra, rango, [](const u8* s, u8* q) {
                for (int c = 0; c < 3; c++) q[c] = u8(s8(std::clamp(s8(s[c]) * 2, -127, 127)));
                q[3] = 0;
            });
        } else if (N.fmt <= 3) {
            ok &= recorrer(N, flujo, ps, n, dst + d, pd, extra, rango, [](const u8* s, u8* q) {
                for (int c = 0; c < 3; c++) q[c] = u8(s8(std::clamp((bes16(s + 2 * c) * 127 + 8192) >> 14, -127, 127)));
                q[3] = 0;
            });
        } else {
            ok &= recorrer(N, flujo, ps, n, dst + d, pd, extra, rango, [s8n](const u8* s, u8* q) {
                for (int c = 0; c < 3; c++) q[c] = s8n(comoFloat(be32(s + 4 * c)));
                q[3] = 0;
            });
        }
        d += 4;
    }
    for (int i = 0; i < 2; i++) {
        if (!(L.fmt.clr >> i & 1)) continue;
        const int fm = L.clr[i].fmt;
        const bool sinAlfa = !L.clr[i].comp;
        ok &= recorrer(L.clr[i], flujo, ps, n, dst + d, pd, 0, rango, [fm, sinAlfa](const u8* s, u8* q) {
            u32 v = color(s, fm);
            if (sinAlfa) v |= 0xFF000000u;
            memcpy(q, &v, 4);
        });
        d += 4;
    }
    for (int i = 0; i < 8; i++) {
        const Atributo& T = L.uv[i];
        if (!L.fmt.uv[i]) continue;
        const bool t = T.comp == 2;
        if (L.fmt.uv[i] == UV_FLOAT) {
            ok &= recorrer(T, flujo, ps, n, dst + d, pd, 0, rango, [t](const u8* s, u8* q) {
                const u32 v[2] = {be32(s), t ? be32(s + 4) : 0};
                memcpy(q, v, 8);
            });
            d += 8;
            continue;
        }
        if (T.fmt == 0) ok &= recorrer(T, flujo, ps, n, dst + d, pd, 0, rango, [t](const u8* s, u8* q) { poner16(q, s[0]), poner16(q + 2, t ? s[1] : 0); });
        else if (T.fmt == 1) ok &= recorrer(T, flujo, ps, n, dst + d, pd, 0, rango, [t](const u8* s, u8* q) { poner16(q, s8(s[0])), poner16(q + 2, t ? s8(s[1]) : 0); });
        else ok &= recorrer(T, flujo, ps, n, dst + d, pd, 0, rango, [t](const u8* s, u8* q) { poner16(q, be16(s)), poner16(q + 2, t ? be16(s + 2) : 0); });
        d += 4;
    }
    if (L.fmt.tmi) {
        for (u32 i = 0; i < n; i++)
            for (int k = 0; k < 8; k++) {
                const u32 fila = L.tmi[k] != 255 ? flujo[i * ps + L.tmi[k]] & 63
                                 : k < 4        ? gx.xf[0x18] >> (6 * (k + 1)) & 63
                                                : gx.xf[0x19] >> (6 * (k - 4)) & 63;
                dst[i * pd + d + k] = u8(fila / 3);
            }
    }
    return ok;
}

// Índices de triángulos (o líneas/puntos) para una primitiva GX.
void indexar(std::vector<u16>& o, int prim, u32 b, u32 n) {
    auto tri = [&](u32 x, u32 y, u32 z) { o.push_back(u16(b + x)), o.push_back(u16(b + y)), o.push_back(u16(b + z)); };
    switch (prim) {
    case 0:
    case 1:
        for (u32 i = 0; i + 3 < n; i += 4) tri(i, i + 1, i + 2), tri(i, i + 2, i + 3);
        break;
    case 2:
        for (u32 i = 0; i + 2 < n; i += 3) tri(i, i + 1, i + 2);
        break;
    case 3:
        for (u32 i = 0; i + 2 < n; i++) i & 1 ? tri(i + 1, i, i + 2) : tri(i, i + 1, i + 2);
        break;
    case 4:
        for (u32 i = 1; i + 1 < n; i++) tri(0, i, i + 1);
        break;
    case 5:
        for (u32 i = 0; i + 1 < n; i += 2) o.push_back(u16(b + i)), o.push_back(u16(b + i + 1));
        break;
    case 6:
        for (u32 i = 0; i + 1 < n; i++) o.push_back(u16(b + i)), o.push_back(u16(b + i + 1));
        break;
    default:
        for (u32 i = 0; i < n; i++) o.push_back(u16(b + i));
    }
}
int clasePrim(int prim) { return prim < 5 ? 0 : prim < 7 ? 1 : 2; }

// ---------------------------------------------------------------- mallas --
// Dibujos seguidos sin cambios de estado (las tiras de una forma de nw4r).
struct Tramo { int prim; u32 cuenta; const u8* datos; };
std::vector<Tramo> corrida;
int corridaVat = 0;
u32 corridaVtx = 0;

struct EntradaMalla {
    std::shared_ptr<Malla> malla;
    struct Zona { u32 dir, bytes; u64 h; } zona[12];
    int zonas = 0;
    u64 usado = 0;
    int cambios = 0;
};
std::unordered_map<u64, EntradaMalla> mallas;
size_t mallasBytes = 0;
constexpr u32 kMinMalla = 48;

u64 claveCorrida(const Lectura& L, int vat) {
    u64 h = huella(&gx.vcdLo, 8, u64(vat) + 1);
    h = huella(gx.vat[vat], 12, h);
    auto arr = [&](const Atributo& a) {
        if (a.tipo > A_DIRECTO) {
            const u32 v[2] = {gx.arregloBase[a.arreglo], gx.arregloPaso[a.arreglo]};
            h = huella(v, 8, h);
        }
    };
    arr(L.pos), arr(L.nrm[0]), arr(L.clr[0]), arr(L.clr[1]);
    for (auto& u : L.uv) arr(u);
    if (L.fmt.tmi) h = huella(&gx.xf[0x18], 8, h);
    for (const Tramo& t : corrida) h = huella(t.datos, size_t(t.cuenta) * L.paso, h + t.prim * 31 + t.cuenta);
    return h;
}

std::shared_ptr<Malla> construirMalla(const Lectura& L, EntradaMalla& e) {
    auto m = std::make_shared<Malla>();
    m->fmt = L.fmt;
    const u32 pd = L.fmt.tam();
    std::vector<u8> todo(size_t(corridaVtx) * pd);
    RangoMem rango[12];
    std::vector<u16> idx;
    u32 b = 0;
    for (const Tramo& t : corrida) {
        if (!decodificar(L, t.datos, t.cuenta, todo.data() + size_t(b) * pd, rango)) return nullptr;
        indexar(idx, t.prim, b, t.cuenta);
        b += t.cuenta;
    }
    // Vértices iguales, una sola vez: menos memoria y menos trabajo de vértice.
    u32 tam = 64;
    while (tam < b * 2) tam *= 2;
    std::vector<s32> tabla(tam, -1);
    std::vector<u16> nuevo(b);
    u32 n = 0;
    m->vtx.reserve(todo.size());
    for (u32 i = 0; i < b; i++) {
        const u8* v = todo.data() + size_t(i) * pd;
        u32 h = u32(huella(v, pd)) & (tam - 1);
        while (tabla[h] >= 0 && memcmp(m->vtx.data() + size_t(tabla[h]) * pd, v, pd)) h = (h + 1) & (tam - 1);
        if (tabla[h] < 0) {
            tabla[h] = s32(n++);
            m->vtx.insert(m->vtx.end(), v, v + pd);
        }
        nuevo[i] = u16(tabla[h]);
    }
    const bool tris = clasePrim(corrida[0].prim) == 0;
    m->idx.reserve(idx.size());
    if (tris) {
        for (size_t i = 0; i + 2 < idx.size(); i += 3) {
            const u16 x = nuevo[idx[i]], y = nuevo[idx[i + 1]], w = nuevo[idx[i + 2]];
            if (x != y && y != w && x != w) m->idx.push_back(x), m->idx.push_back(y), m->idx.push_back(w);
        }
    } else {
        for (u16 i : idx) m->idx.push_back(nuevo[i]);
    }
    m->numVtx = n;
    m->numIdx = u32(m->idx.size());
    e.zonas = 0;
    for (auto& r : rango)
        if (r.fin > r.dir) {
            const u8* p = memoria.ver(r.dir, r.fin - r.dir);
            e.zona[e.zonas++] = {r.dir, r.fin - r.dir, p ? huella(p, r.fin - r.dir) : 0};
        }
    return m;
}

std::shared_ptr<Malla> buscarMalla(const Lectura& L, int vat) {
    static const bool activa = opcion("BIZNAGA_MALLAS", 1);
    if (!activa || corridaVtx < kMinMalla || corridaVtx > 65535) return nullptr;
    const u64 clave = claveCorrida(L, vat);
    auto it = mallas.find(clave);
    if (it != mallas.end()) {
        EntradaMalla& e = it->second;
        e.usado = numero;
        if (e.cambios > 2) return nullptr;  // el juego la anima: sale más barato decodificar
        bool igual = e.malla != nullptr;
        for (int i = 0; i < e.zonas && igual; i++) {
            const u8* p = memoria.ver(e.zona[i].dir, e.zona[i].bytes);
            igual = p && huella(p, e.zona[i].bytes) == e.zona[i].h;
        }
        if (igual) {
            cuadro->mallasFijas++;
            return e.malla;
        }
        e.cambios++;
        if (e.malla) mallasBytes -= e.malla->numVtx * e.malla->fmt.tam();
        e.malla = e.cambios > 2 ? nullptr : construirMalla(L, e);
        if (e.malla) mallasBytes += e.malla->numVtx * e.malla->fmt.tam(), cuadro->mallasNuevas++, e.malla->ident = clave ^ u64(e.cambios) << 56;
        return e.malla;
    }
    EntradaMalla e;
    e.usado = numero;
    e.malla = construirMalla(L, e);
    auto m = e.malla;
    if (m) mallasBytes += m->numVtx * m->fmt.tam(), cuadro->mallasNuevas++, m->ident = clave;
    mallas.emplace(clave, std::move(e));
    return m;
}

void podarMallas() {
    static const size_t tope = size_t(opcion("BIZNAGA_MALLAS_MB", 24)) << 20;
    const u64 edad = mallasBytes > tope ? 30 : 600;
    for (auto it = mallas.begin(); it != mallas.end();) {
        if (it->second.usado + edad < numero) {
            if (it->second.malla) mallasBytes -= it->second.malla->numVtx * it->second.malla->fmt.tam();
            it = mallas.erase(it);
        } else {
            ++it;
        }
    }
}

struct Mat34 { float m[3][4]; };
// Estado resuelto del último dibujo.
struct Resuelto {
    ClaveTev clave;
    UsoTev uso;
    u32 regsPix = 255;
    u32 regs = 255;        // registros y constantes que lee el shader (registrosLote)
    u32 iClave = 0, pix = 0, luz = ~0u, geo = 0, ranuras = 1;
    bool pideLuz = false;
    EstadoGl gl;
    float vp[4] = {};
    Rect recorte;
    u32 tex[8];
    u64 fmt = ~0ull;
    float proy[4][4];
    Mat34 pos;             // para la caja de los dibujos sueltos
    bool orto = false;
    int vat = -1;
} act;

// ---------------------------------------------------- bloques de constantes --
struct Bloque { u64 h = 0; u32 pos = ~0u; };
std::unordered_map<u64, u32> bloques;  // contenido -> posición en el cuadro
u32 subirBloque(const void* p, size_t n) {
    const u64 h = huella(p, n, n);
    auto [it, nuevo] = bloques.try_emplace(h, 0);
    if (nuevo) {
        auto& v = cuadro->ubo;
        const size_t pos = (v.size() + alineaUbo - 1) & ~size_t(alineaUbo - 1);
        v.resize(pos + n);
        memcpy(v.data() + pos, p, n);
        it->second = u32(pos);
    }
    return it->second;
}

float gxFloat20(u32 v) {  // signo 1, exponente 8, mantisa 11
    return comoFloat((v >> 19 & 1) << 31 | (v >> 11 & 255) << 23 | (v & 0x7FF) << 12);
}
float s11(u32 v) { return float(s32(v << 21) >> 21); }
void color8(u32 v, float* o) {
    for (int i = 0; i < 4; i++) o[i] = float(v >> (24 - 8 * i) & 255) / 255.f;
}
// Un par BP E0/E1 -> registro TEV, en unidades de 255.
void registroTev(const u32* r, int i, float* o) {
    o[0] = s11(r[i * 2] & 0x7FF) / 255.f;
    o[3] = s11(r[i * 2] >> 12 & 0x7FF) / 255.f;
    o[2] = s11(r[i * 2 + 1] & 0x7FF) / 255.f;
    o[1] = s11(r[i * 2 + 1] >> 12 & 0x7FF) / 255.f;
}

u32 bloquePix() {
    BloquePix b;
    memset(&b, 0, sizeof b);
    for (int i = 0; i < 4; i++) registroTev(gx.tevReg, i, b.reg[i]), registroTev(gx.tevKonst, i, b.konst[i]);
    // Solo lo que esta clave lee: los restos de otros dibujos impedirían
    // reconocer bloques iguales (y mapas de luz sin cambios).
    const ClaveTev& k = act.clave;
    if (unirActivo.load(std::memory_order_relaxed))
        for (int r = 0; r < 8; r++)
            if (!(act.regs >> r & 1)) memset(r < 4 ? b.reg[r] : b.konst[r - 4], 0, 16);
    if (k.alfaPrueba != 0x3F) b.ref[0] = float(gx.bp[0xF3] & 255), b.ref[1] = float(gx.bp[0xF3] >> 8 & 255);
    if (k.zTex) b.ref[2] = float(gx.bp[0xF4] & 0xFFFFFF) / 16777215.f;
    if (k.niebla) {
        const u32 nc = gx.bp[0xF2];
        b.nieblaColor[0] = float(nc >> 16 & 255) / 255.f;
        b.nieblaColor[1] = float(nc >> 8 & 255) / 255.f;
        b.nieblaColor[2] = float(nc & 255) / 255.f;
        // ze = A / (B - (z >> s)) - C, todo dividido entre 2^24.
        b.niebla[0] = gxFloat20(gx.bp[0xEE]);
        b.niebla[1] = gxFloat20(gx.bp[0xF1]);
        b.niebla[2] = float(gx.bp[0xEF] & 0xFFFFFF) / 16777216.f;
        b.niebla[3] = std::ldexp(16777215.f / 16777216.f, -int(gx.bp[0xF0] & 31));
    }
    for (int m = 0; m < 3 && k.indirectas; m++) {
        const u32 A = gx.bp[6 + 3 * m], B = gx.bp[7 + 3 * m], C = gx.bp[8 + 3 * m];
        // 5 bits: el SDK reparte 6 entre las tres columnas, pero la GPU no mira el
        // de arriba. Con él, el agua leía la pantalla a miles de texeles.
        const int e = int((A >> 22 & 3) | (B >> 22 & 3) << 2 | (C >> 22 & 1) << 4) - 17;
        const float q = std::ldexp(1.f, e) / 1024.f;
        const u32 r[3] = {A, B, C};
        for (int j = 0; j < 3; j++) {
            b.indMtx[2 * m][j] = s11(r[j] & 0x7FF) * q;
            b.indMtx[2 * m + 1][j] = s11(r[j] >> 11 & 0x7FF) * q;
        }
        b.indMtx[2 * m][3] = std::ldexp(1.f, e) / 256.f;
    }
    for (int t = 0; t < 8; t++) {
        const int g = t < 4 ? t : t + 0x1C;
        if (k.indirectas) {
            const u32 im = gx.bp[0x88 + g];
            const float w = float((im & 0x3FF) + 1), h = float((im >> 10 & 0x3FF) + 1);
            b.tamTex[t][0] = w, b.tamTex[t][1] = h, b.tamTex[t][2] = 1 / w, b.tamTex[t][3] = 1 / h;
        }
        if (k.sesgoLod >> t & 1) b.sesgo[t >> 2][t & 3] = float(s8(gx.bp[0x80 + g] >> 9 & 255)) / 32.f;
    }
    return subirBloque(&b, sizeof b);
}

u32 bloqueLuz() {
    BloqueLuz b;
    for (int i = 0; i < 2; i++) color8(gx.xf[0x0C + i], b.material[i]), color8(gx.xf[0x0A + i], b.ambiente[i]);
    for (int i = 0; i < 8; i++) {
        const float* p = gx.xfMem + 0x600 + 16 * i;
        color8(comoU32(p[3]), b.luz[i][0]);
        for (int j = 0; j < 4; j++) {
            for (int c = 0; c < 3; c++) b.luz[i][1 + j][c] = p[4 + 3 * j + c];
            b.luz[i][1 + j][3] = 0;
        }
    }
    return subirBloque(&b, sizeof b);
}

Mat34 leerMat(u32 fila) {
    Mat34 r;
    memcpy(r.m, gx.xfMem + std::min<u32>(fila, 61) * 4, 48);
    return r;
}
Mat34 leerPost(u32 fila) {
    Mat34 r;
    memcpy(r.m, gx.xfMem + 0x500 + std::min<u32>(fila, 61) * 4, 48);
    return r;
}
Mat34 por(const Mat34& a, const Mat34& b) {  // a * [b; 0 0 0 1]
    Mat34 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + (j == 3 ? a.m[i][3] : 0);
    return r;
}

// Proyección GX con la profundidad de la vista y el origen arriba (la fila 0
// del framebuffer es la de arriba de la imagen: las copias no voltean nada).
void proyeccion(float o[4][4]) {
    const float* p = reinterpret_cast<const float*>(&gx.xf[0x20]);
    float m[4][4] = {};
    if (gx.xf[0x26] & 1) {
        m[0][0] = p[0], m[0][3] = p[1], m[1][1] = p[2], m[1][3] = p[3], m[2][2] = p[4], m[2][3] = p[5], m[3][3] = 1;
    } else {
        m[0][0] = p[0], m[0][2] = p[1], m[1][1] = p[2], m[1][2] = p[3], m[2][2] = p[4], m[2][3] = p[5], m[3][2] = -1;
    }
    const float zr = comoFloat(gx.xf[0x1C]) / 16777215.f, zf = comoFloat(gx.xf[0x1F]) / 16777215.f;
    const float sy = comoFloat(gx.xf[0x1B]) > 0 ? 1.f : -1.f, sx = comoFloat(gx.xf[0x1A]) < 0 ? -1.f : 1.f;
    for (int j = 0; j < 4; j++) {
        o[0][j] = m[0][j] * sx;
        o[1][j] = m[1][j] * sy;
        o[2][j] = 2 * (m[2][j] * zr + m[3][j] * zf) - m[3][j];
        o[3][j] = m[3][j];
    }
}

float escalaDe(const Atributo& a) { return a.fmt >= 4 ? 1.f : std::ldexp(1.f, -int(a.corr)); }

std::unordered_map<u64, u32> clavesCuadro;
// Simplificar una clave cuesta varios microsegundos y se repite en casi todos
// los dibujos: se guarda el resultado por clave sin simplificar.
struct Simplificada { ClaveTev k; UsoTev uso; u64 h; u32 regs; };
std::unordered_map<u64, Simplificada> simplificadas;

void resolverGl() {
    const u32 z = gx.bp[0x40], b = gx.bp[0x41], da = gx.bp[0x42], pf = gx.bp[0x43] & 7;
    EstadoGl e;
    e.pf = u8(pf == 3 || pf > 5 ? 0 : pf);
    e.mezcla = b & 1, e.src = b >> 8 & 7, e.dst = b >> 5 & 7, e.resta = b >> 11 & 1;
    if (e.resta) e.mezcla = 1;
    const bool logica = !e.mezcla && (b >> 1 & 1);
    const int op = b >> 12 & 15;
    e.mascara = u8((b >> 3 & 1) | (b >> 4 & 1) << 1);
    if (logica) {
        // COPY es escribir normal, NOOP es no escribir, OR necesita leer el
        // destino. CLEAR se hace con factores en cero.
        if (op == 5) e.mascara = 0;
        else if (op == 7 && pf == 0) e.logica = 1;
        else if (op == 0) e.mezcla = 1, e.src = 0, e.dst = 0;
    }
    if (e.pf != 1) e.mascara &= 1;  // sin canal alfa en el EFB
    if (e.mezcla && !e.resta && e.src == 1 && e.dst == 0) e.mezcla = 0;
    if (!e.mezcla) e.src = e.dst = 0;
    if (e.resta) e.src = e.dst = 1;
    e.zPrueba = z & 1, e.zFunc = z >> 1 & 7, e.zEscribe = (z >> 4 & 1) & (z & 1);
    if (e.zPrueba && e.zFunc == 7 && !e.zEscribe) e.zPrueba = 0;
    if (!e.zPrueba) e.zFunc = 0;
    e.cara = gx.bp[0] >> 14 & 3;
    e.dstAlfa = (da >> 8 & 1) && (e.mascara & 2);
    if (e.dstAlfa) e.dstAlfaValor = da & 255;
    act.gl = e;

    const float w = std::fabs(comoFloat(gx.xf[0x1A])), h = std::fabs(comoFloat(gx.xf[0x1B]));
    const int ox = int(gx.bp[0x59] & 0x3FF) * 2, oy = int(gx.bp[0x59] >> 10 & 0x3FF) * 2;
    act.vp[0] = comoFloat(gx.xf[0x1D]) - w - ox;
    act.vp[1] = comoFloat(gx.xf[0x1E]) - h - oy;
    act.vp[2] = 2 * w, act.vp[3] = 2 * h;
    Rect r{int(gx.bp[0x20] >> 12 & 0x7FF) - ox, int(gx.bp[0x20] & 0x7FF) - oy, int(gx.bp[0x21] >> 12 & 0x7FF) + 1 - ox,
           int(gx.bp[0x21] & 0x7FF) + 1 - oy};
    act.recorte = r.corte({0, 0, kEfbAncho, kEfbAlto});
}

void resolverClave(const Lectura& L) {
    ClaveTev k;
    const u32 gm = gx.bp[0];
    k.etapas = u8((gm >> 10 & 15) + 1);
    k.indirectas = u8(std::min<u32>(gm >> 16 & 7, 4));
    k.alfaPrueba = gx.bp[0xF3] >> 16 & 255;
    k.niebla = u8(gx.bp[0xF1] >> 20 & 15);
    k.zTex = (gx.bp[0xF5] >> 2 & 3) ? gx.bp[0xF5] & 15 : 0;
    k.logicaOr = act.gl.logica;
    const EstadoGl& e = act.gl;
    auto usaAlfaSrc = [](int fac) { return fac == 4 || fac == 5; };
    k.alfaViva = ((e.mascara & 2) && !e.dstAlfa) || (e.mezcla && !e.resta && (usaAlfaSrc(e.src) || usaAlfaSrc(e.dst)));
    for (int i = 0; i < 4; i++) {
        const u32 a = gx.tevReg[2 * i], b = gx.tevReg[2 * i + 1];
        if (!((a & 0x700) | (a >> 12 & 0x700) | (b & 0x700) | (b >> 12 & 0x700))) k.regAcotado |= 1 << i;
        const u32 lo = gx.bp[0xF6 + 2 * i], hi = gx.bp[0xF7 + 2 * i];
        k.canjes[i] = u8((lo & 15) | (hi & 15) << 4);
    }
    for (int s = 0; s < k.etapas; s++) {
        k.color[s] = gx.bp[0xC0 + 2 * s] & 0xFFFFFF;
        k.alfa[s] = gx.bp[0xC1 + 2 * s] & 0xFFFFFF;
        k.orden[s] = gx.bp[0x28 + s / 2] >> (12 * (s & 1)) & 0x3FF;
        k.ksel[s] = gx.bp[0xF6 + s / 2] >> (4 + 10 * (s & 1)) & 0x3FF;
        k.indCmd[s] = gx.bp[0x10 + s] & 0x1FFFFF;
    }
    k.indRef = gx.bp[0x27] & 0xFFFFFF;
    for (int i = 0; i < 4; i++) k.indEscala[i] = gx.bp[0x25 + i / 2] >> (8 * (i & 1)) & 255;
    for (int t = 0; t < 8; t++)
        if (gx.bp[0x80 + (t < 4 ? t : t + 0x1C)] >> 9 & 255) k.sesgoLod |= 1u << t;
    k.nrm = L.fmt.nrm, k.clr = L.fmt.clr, k.tmi = L.fmt.tmi, k.paleta = L.pmi != 255;
    for (int i = 0; i < 8; i++) k.uv |= (L.fmt.uv[i] ? 1 : 0) << i;
    k.canales = u8(std::min<u32>(gx.xf[9] & 3, 2));
    k.generadores = u8(std::min<u32>(gx.xf[0x3F] & 15, 8));
    for (int i = 0; i < 4; i++) k.canCtrl[i] = gx.xf[0x0E + i] & 0x7FFF;
    const bool doble = gx.xf[0x12] & 1;
    for (int i = 0; i < k.generadores; i++) {
        const u32 g = gx.xf[0x40 + i];
        const u32 mf = i < 4 ? gx.xf[0x18] >> (6 * (i + 1)) & 63 : gx.xf[0x19] >> (6 * (i - 4)) & 63;
        // El bit 0 (sin uso en XF) marca la coordenada como presente.
        k.gen[i] = u16((g & 0xFFE) | 1 | (doble && (gx.xf[0x50 + i] >> 8 & 1) ? 0x8000 : 0));
        if ((g >> 4 & 7) != 0) continue;
        // ¿La tercera componente siempre vale 1? Entonces no hay división.
        bool q = false;
        auto unidad = [](const float* f) { return f[0] == 0 && f[1] == 0 && f[2] == 0 && f[3] == 1; };
        if (doble) {
            const Mat34 P = leerPost(gx.xf[0x50 + i] & 63);
            q = !unidad(P.m[2]);
            // Con entrada (s, t, 1) una fila 0 0 1 0 también da 1.
            if (q && !(g >> 1 & 1) && !(gx.xf[0x50 + i] >> 8 & 1) && P.m[2][0] == 0 && P.m[2][1] == 0 && P.m[2][2] + P.m[2][3] == 1) q = false;
        } else if (g >> 1 & 1) {
            q = L.fmt.tmi || !unidad(leerMat(mf).m[2]);
        }
        if (q) k.proyectada |= 1 << i;
    }
    const u64 hk = huella(&k, sizeof k);
    auto si = simplificadas.find(hk);
    if (si == simplificadas.end()) {
        if (simplificadas.size() > 8192) simplificadas.clear();
        Simplificada x;
        x.uso = simplificar(k);
        x.k = k;
        x.h = huella(&k, sizeof k);
        x.regs = registrosLote(k);
        si = simplificadas.emplace(hk, x).first;
    }
    act.uso = si->second.uso, act.regs = si->second.regs;
    act.clave = si->second.k;
    const u64 h = si->second.h;
    auto [it, nuevo] = clavesCuadro.try_emplace(h, u32(cuadro->claves.size()));
    if (nuevo) cuadro->claves.push_back(act.clave);
    act.iClave = it->second;
    act.pideLuz = false;
    for (u16 c : act.clave.canCtrl) act.pideLuz |= c && c != 1;
}

void resolverGeo(const Lectura& L) {
    const ClaveTev& k = act.clave;
    const Disposicion d = disponer(k);
    static float g[256][4];
    proyeccion(act.proy);
    act.orto = gx.xf[0x26] & 1;
    const float ep = escalaDe(L.pos);
    auto escalada = [&](Mat34 m, float s) {
        for (auto& f : m.m) f[0] *= s, f[1] *= s, f[2] *= s;
        return m;
    };
    const u32 pf = gx.xf[0x18] & 63;
    act.pos = escalada(leerMat(pf), ep);
    if (!k.paleta) {
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++)
                g[i][j] = act.proy[i][0] * act.pos.m[0][j] + act.proy[i][1] * act.pos.m[1][j] + act.proy[i][2] * act.pos.m[2][j] + (j == 3 ? act.proy[i][3] : 0);
        if (d.vista >= 0) memcpy(g[d.vista], act.pos.m, 48);
        if (d.normal >= 0) {
            const u32 fn = std::min<u32>(pf & 31, 29);
            for (int i = 0; i < 3; i++) memcpy(g[d.normal + i], gx.xfMem + 0x400 + (fn + i) * 3, 12), g[d.normal + i][3] = 0;
        }
    } else {
        memcpy(g, act.proy, 64);
        for (int r = 0; r < kRanuras; r++) {
            const Mat34 m = escalada(leerMat(r * 3), ep);
            memcpy(g[d.paletaP + 3 * r], m.m, 48);
            if (d.paletaN >= 0) {
                const u32 fn = std::min<u32>((r * 3) & 31, 29);
                for (int i = 0; i < 3; i++) memcpy(g[d.paletaN + 3 * r + i], gx.xfMem + 0x400 + (fn + i) * 3, 12), g[d.paletaN + 3 * r + i][3] = 0;
            }
        }
    }
    const bool doble = gx.xf[0x12] & 1;
    for (int i = 0; i < k.generadores; i++) {
        const u32 gi = gx.xf[0x40 + i];
        if (!k.gen[i] || (gi >> 4 & 7) != 0) continue;
        const int src = gi >> 7 & 31;
        const bool stq = gi >> 1 & 1;
        // Escala del formato del vértice y del tamaño de textura (SU_SSIZE).
        float es = 1, et = 1, ez = 1;
        if (src == 0) es = et = ez = ep;
        else if (src >= 5 && src <= 12) es = et = escalaDe(L.uv[src - 5]);
        // Normalizada a la textura que lee; en texeles si hay etapas indirectas.
        float fs = 1, ft = 1;
        int mapa = -1;
        for (int s = 0; s < k.indirectas && mapa < 0; s++)
            if (int(k.indRef >> (6 * s + 3) & 7) == i) mapa = k.indRef >> (6 * s) & 7;
        for (int s = 0; s < k.etapas && mapa < 0; s++)
            if ((k.orden[s] >> 6 & 1) && int(k.orden[s] >> 3 & 7) == i) mapa = k.orden[s] & 7;
        if (mapa >= 0) {
            const u32 im = gx.bp[0x88 + (mapa < 4 ? mapa : mapa + 0x1C)];
            const u32 ss = gx.bp[0x30 + 2 * i] & 0xFFFF, st = gx.bp[0x31 + 2 * i] & 0xFFFF;
            const float w = float((im & 0x3FF) + 1), h = float((im >> 10 & 0x3FF) + 1);
            fs = ss ? float(ss + 1) : w, ft = st ? float(st + 1) : h;
            if (!k.indirectas) fs /= w, ft /= h;
        }
        auto tamTex = [&](Mat34& m) {
            for (int j = 0; j < 4; j++) m.m[0][j] *= fs, m.m[1][j] *= ft;
        };
        Mat34 P;
        if (doble) P = leerPost(gx.xf[0x50 + i] & 63);
        else P = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
        auto entrada = [&](Mat34 m) {
            for (auto& f : m.m) f[0] *= es, f[1] *= et, f[2] *= ez;
            if (!stq) m.m[2][0] = m.m[2][1] = m.m[2][2] = 0, m.m[2][3] = 1;
            return m;
        };
        const u32 mf = i < 4 ? gx.xf[0x18] >> (6 * (i + 1)) & 63 : gx.xf[0x19] >> (6 * (i - 4)) & 63;
        if (d.gen[i] >= 0) {
            Mat34 M = entrada(leerMat(mf));
            if (d.post[i] < 0) M = por(P, M), tamTex(M);
            memcpy(g[d.gen[i]], M.m, 48);
        }
        if (d.post[i] >= 0) {
            tamTex(P);
            memcpy(g[d.post[i]], P.m, 48);
        }
    }
    if (d.escUv >= 0)  // con índices por vértice, la escala va por coordenada
        for (int i = 0; i < 8; i++) {
            const int src = k.gen[i] >> 7 & 31;
            g[d.escUv + i / 4][i % 4] = !k.gen[i] ? 1.f : src == 0 ? ep : src >= 5 && src <= 12 ? escalaDe(L.uv[src - 5]) : 1.f;
        }
    if (d.xm >= 0)
        for (int r = 0; r < kRanuras; r++) {
            const Mat34 m = leerMat(r * 3);
            memcpy(g[d.xm + 3 * r], m.m, 48);
        }
    act.geo = subirBloque(g, size_t(d.total) * 16);
}

u32 agregarRef(RefTex r) {
    // Pocas por cuadro se repiten seguidas; una búsqueda corta basta.
    auto& v = cuadro->refs;
    for (size_t i = v.size(), n = 0; i > 0 && n < 24; i--, n++)
        if (v[i - 1].img == r.img && v[i - 1].copia == r.copia && v[i - 1].muestreo == r.muestreo) return u32(i - 1);
    v.push_back(std::move(r));
    return u32(v.size() - 1);
}

void resolverTex() {
    for (int t = 0; t < 8; t++) {
        act.tex[t] = ~0u;
        if (!(act.uso.texturas >> t & 1)) continue;
        const int g = t < 4 ? t : t + 0x1C;
        const u32 m0 = gx.bp[0x80 + g], m1 = gx.bp[0x84 + g], im = gx.bp[0x88 + g], dir = (gx.bp[0x94 + g] & 0xFFFFFF) << 5, tl = gx.bp[0x98 + g];
        RefTex r;
        auto cv = copiasVivas.find(dir);
        if (cv != copiasVivas.end() && sigueViva(dir, cv->second)) {
            r.copia = dir >> 5 | 0x80000000u;
        } else {
            if (cv != copiasVivas.end()) copiasVivas.erase(cv), copiasPerdidas++;
            TexPedida p;
            p.dir = dir;
            p.ancho = (im & 0x3FF) + 1, p.alto = (im >> 10 & 0x3FF) + 1, p.fmt = im >> 20 & 15;
            const bool mips = (m0 >> 5 & 3) != 0;
            p.niveles = mips ? 1 + std::min<u32>((m1 >> 8 & 255) / 16, 10) : 1;
            p.paleta = gx.tmem + 0x80000 + ((tl & 0x3FF) << 9);
            p.paletaMax = u32(sizeof gx.tmem - 0x80000 - ((tl & 0x3FF) << 9));
            p.paletaFmt = tl >> 10 & 3;
            r.img = texturas().buscar(p, numero);
            if (!r.img) continue;
        }
        // envolturas (4 bits), ampliación, reducción (3), hay niveles
        r.muestreo = (m0 & 31) | (m0 >> 5 & 7) << 5 | (r.img && r.img->niveles > 1 ? 256u : 0u);
        act.tex[t] = agregarRef(std::move(r));
    }
}

// Caja en píxeles de unos vértices sueltos. Solo para proyección ortográfica
// (ahí es exacta); en 3D vale el recorte entero.
Rect cajaOrto(const Lectura& L, const u8* v, u32 n, u32 pd) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (u32 i = 0; i < n; i++) {
        float p[3];
        const u8* q = v + size_t(i) * pd;
        if (L.fmt.pos == P_FLOAT) {
            memcpy(p, q, 12);
        } else {
            for (int c = 0; c < 3; c++) {
                u16 x;
                memcpy(&x, q + 2 * c, 2);
                p[c] = L.fmt.pos == P_U16 ? float(x) : float(s16(x));
            }
        }
        float w[3];
        for (int r = 0; r < 3; r++) w[r] = act.pos.m[r][0] * p[0] + act.pos.m[r][1] * p[1] + act.pos.m[r][2] * p[2] + act.pos.m[r][3];
        const float cx = act.proy[0][0] * w[0] + act.proy[0][3], cy = act.proy[1][1] * w[1] + act.proy[1][3];
        x0 = std::min(x0, cx), x1 = std::max(x1, cx), y0 = std::min(y0, cy), y1 = std::max(y1, cy);
    }
    auto px = [](float c, float o, float t) { return o + (c + 1) * .5f * t; };
    auto lim = [](float f) { return int(std::clamp(f, -4096.f, 4096.f)); };
    // Un borde a menos de una centésima de píxel no llega al centro del vecino.
    constexpr float m = .01f;
    return {lim(std::floor(px(x0, act.vp[0], act.vp[2]) + m)), lim(std::floor(px(y0, act.vp[1], act.vp[3]) + m)),
            lim(std::ceil(px(x1, act.vp[0], act.vp[2]) - m)), lim(std::ceil(px(y1, act.vp[1], act.vp[3]) - m))};
}
}  // namespace

namespace {
// EGG guarda la escena entera antes de sus efectos de pantalla y luego la
// repone con un cuadro. En algunos momentos de Skyward Sword ese cuadro llega más
// pequeño que lo guardado (527x340 en la habitación de Link, 448x255 al abrir el
// manto, de 608x340): a la derecha y abajo asoma lo que dejó el efecto. Lo que se
// guardó de una región se repone en esa misma región.
void ensancharReposicion(Dibujo& d, const Lectura& L, const u8* v, u32 pd) {
    const ClaveTev& k = act.clave;
    if (k.etapas != 1 || k.color[0] != 0x08FFF8 || k.indirectas || d.gl.mezcla || d.gl.logica || d.gl.zPrueba || !(d.gl.mascara & 1)) return;
    int t = 0;
    while (t < 8 && !(d.texUsadas >> t & 1)) t++;
    if (t == 8 || d.texUsadas != 1 << t || d.tex[t] == ~0u) return;
    const u32 dir = cuadro->refs[d.tex[t]].copia & 0xFFFFFF;
    if (!dir) return;
    const Copia* q = nullptr;
    for (size_t i = cuadro->copias.size(); i-- > 0 && !q;)
        if (cuadro->copias[i].destino == dir) q = &cuadro->copias[i];
    if (!q || q->mitad || q->z || q->formato != 6) return;
    const Rect& r = q->origen;
    const int an = r.x1 - r.x0, al = r.y1 - r.y0, hechoX = d.toca.x1 - r.x0, hechoY = d.toca.y1 - r.y0;
    if (an < 512 || al < 224 || d.toca.x0 != r.x0 || d.toca.y0 != r.y0 || hechoX * 4 < an || hechoY * 4 < al) return;
    const bool faltaX = hechoX < an - 1, faltaY = hechoY < al - 1;
    if (!faltaX && !faltaY) return;
    if (std::lround(d.vp[0]) != r.x0 || std::lround(d.vp[2]) != an) return;
    if (faltaY && (std::lround(d.vp[1]) != r.y0 || std::lround(d.vp[3]) != al)) return;
    const Disposicion p = disponer(k);
    std::vector<float> g(size_t(p.total) * 4);
    memcpy(g.data(), cuadro->ubo.data() + d.geo, g.size() * 4);
    auto fila = [&](int n, const float* e) { return g[n * 4] * e[0] + g[n * 4 + 1] * e[1] + g[n * 4 + 2] * e[2] + g[n * 4 + 3] * e[3]; };
    int gen = 0;
    while (gen < k.generadores && !k.gen[gen]) gen++;
    if (gen == k.generadores || p.gen[gen] < 0 || p.post[gen] >= 0) return;
    const int src = k.gen[gen] >> 7 & 31;
    u32 du = L.fmt.pos == P_FLOAT ? 16 : 8;
    du += 4 * L.fmt.nrm + 4 * ((L.fmt.clr & 1) + (L.fmt.clr >> 1 & 1));
    if (src != 0) {
        if (src < 5 || src > 12 || !L.fmt.uv[src - 5]) return;
        for (int i = 0; i < src - 5; i++) du += L.fmt.uv[i] == UV_NADA ? 0 : L.fmt.uv[i] == UV_FLOAT ? 8 : 4;
    }
    float x1 = -9, y1 = -9, u0 = 9, u1 = -9, v0 = 9, v1 = -9;
    for (u32 i = 0; i < 4; i++) {
        const u8* b = v + size_t(i) * pd;
        auto num = [&](const u8* a, int c, bool real, bool sin) {
            if (real) return comoFloat(*reinterpret_cast<const u32*>(a + 4 * c));
            u16 h;
            memcpy(&h, a + 2 * c, 2);
            return sin ? float(h) : float(s16(h));
        };
        float e[4] = {0, 0, 0, 1};
        for (int c = 0; c < 3; c++) e[c] = num(b, c, L.fmt.pos == P_FLOAT, L.fmt.pos == P_U16);
        x1 = std::max(x1, fila(0, e)), y1 = std::max(y1, fila(1, e));
        if (src) e[0] = num(b + du, 0, L.fmt.uv[src - 5] == UV_FLOAT, L.fmt.uv[src - 5] == UV_U16), e[1] = num(b + du, 1, L.fmt.uv[src - 5] == UV_FLOAT, L.fmt.uv[src - 5] == UV_U16), e[2] = 1;
        const float u = fila(p.gen[gen], e), w = fila(p.gen[gen] + 1, e);
        u0 = std::min(u0, u), u1 = std::max(u1, u), v0 = std::min(v0, w), v1 = std::max(v1, w);
    }
    if (faltaX && (!(x1 > -1) || std::abs(u0) > .01f || !(u1 > .2f))) return;
    if (faltaY && (!(y1 > -1) || std::abs(v0) > .01f || !(v1 > .2f))) return;
    // Cada medida distinta, una vez: el juego la cambia según el momento.
    static u32 dichas[8], cuantas = 0;
    const u32 medida = u32(hechoX) << 16 | u32(hechoY);
    if (cuantas < 8 && std::find(dichas, dichas + cuantas, medida) == dichas + cuantas) {
        dichas[cuantas++] = medida;
        registro("reposición de pantalla: %.2fx%.2f de %dx%d px (u hasta %.4f, v hasta %.4f), se completa", double((x1 + 1) * .5f * d.vp[2]),
                 double((y1 + 1) * .5f * d.vp[3]), an, al, double(u1), double(v1));
    }
    // El origen está arriba a la izquierda en los dos ejes (-1): se estira desde ahí.
    auto estirar = [&](int fPos, int fTex, float fin, float hasta) {
        const float f = 2 / (fin + 1);
        for (int j = 0; j < 4; j++) g[fPos * 4 + j] *= f, g[fTex * 4 + j] /= hasta;
        g[fPos * 4 + 3] += f - 1;
    };
    if (faltaX) estirar(0, p.gen[gen], x1, u1), d.toca.x1 = r.x1;
    if (faltaY) estirar(1, p.gen[gen] + 1, y1, v1), d.toca.y1 = r.y1;
    d.geo = subirBloque(g.data(), g.size() * 4);
}
}  // namespace

u32 tamVertice(int vat) { return lectura(vat).paso; }
u64 cuadroEnGrabacion() { return numero; }

void ensuciar(u32 bits) {
    if (!corrida.empty()) cerrarCorrida();
    sucio |= bits;
    if (bits == S_TODO) lecturaLista = 0;
}

void grabarDibujo(int prim, int vat, u32 cuenta, const u8* datos, u32) {
    if (!corrida.empty() && (vat != corridaVat || clasePrim(prim) != clasePrim(corrida[0].prim) || corridaVtx + cuenta > 65000)) cerrarCorrida();
    if (corrida.empty()) corridaVat = vat, corridaVtx = 0;
    corrida.push_back({prim, cuenta, datos});
    corridaVtx += cuenta;
}

void cerrarCorrida() {
    if (corrida.empty()) return;
    const Lectura& L = lectura(corridaVat);
    const u64 fmt = L.fmt.clave() | u64(L.pmi != 255) << 40;
    if (act.fmt != fmt || act.vat != corridaVat) sucio |= S_CLAVE | S_GEO, act.fmt = fmt, act.vat = corridaVat;
    if (sucio & S_GL) resolverGl(), sucio |= S_CLAVE;
    if (sucio & (S_CLAVE | S_GEO)) resolverClave(L), sucio |= S_GEO | S_TEX;
    if (act.pideLuz && ((sucio & S_LUZ) || act.luz == ~0u)) act.luz = bloqueLuz(), sucio &= ~u32(S_LUZ);
    // Otro shader puede leer registros que el bloque anterior dejó a cero.
    if ((sucio & (S_PIX | S_TEX)) || act.regs != act.regsPix) act.pix = bloquePix(), act.regsPix = act.regs;
    if (sucio & S_TEX) resolverTex();
    if (sucio & S_GEO) resolverGeo(L);
    sucio &= S_LUZ;

    Dibujo d;
    d.gl = act.gl;
    d.recorte = act.recorte;
    const bool nada = d.recorte.vacio() || d.gl.cara == 3 || (!d.gl.mascara && !d.gl.zEscribe) || act.vp[2] <= 0 || act.vp[3] <= 0;
    if (nada) {
        corrida.clear();
        return;
    }
    d.clave = act.iClave;
    d.vfmt = L.fmt.clave();
    d.geo = act.geo, d.luz = act.pideLuz ? act.luz : ~0u, d.pix = act.pix;
    memcpy(d.vp, act.vp, sizeof d.vp);
    memcpy(d.tex, act.tex, sizeof d.tex);
    d.texUsadas = act.uso.texturas;
    d.orto = act.orto;
    d.primitiva = u8(clasePrim(corrida[0].prim));
    d.toca = d.recorte;
    if ((d.malla = buscarMalla(L, corridaVat))) {
        d.idxCuenta = d.malla->numIdx;
        d.vtxCuenta = d.malla->numVtx;
    } else {
        auto& v = cuadro->vtx;
        const u32 pd = L.fmt.tam();
        const size_t base = (v.size() + pd - 1) / pd * pd;
        v.resize(base + size_t(corridaVtx) * pd);
        d.vtxByte = u32(base);
        d.idxPrimero = u32(cuadro->idx.size());
        u32 b = 0;
        bool ok = true;
        for (const Tramo& t : corrida) {
            ok &= decodificar(L, t.datos, t.cuenta, v.data() + base + size_t(b) * pd, nullptr);
            indexar(cuadro->idx, t.prim, b, t.cuenta);
            b += t.cuenta;
        }
        d.idxCuenta = u32(cuadro->idx.size()) - d.idxPrimero;
        d.vtxCuenta = b;
        if (!ok) {
            v.resize(base), cuadro->idx.resize(d.idxPrimero), corrida.clear();
            return;
        }
        if (act.orto && !act.clave.paleta && b <= 16) {
            d.toca = cajaOrto(L, v.data() + base, b, pd).corte(d.recorte);
            if (d.toca.vacio()) {
                v.resize(base), cuadro->idx.resize(d.idxPrimero), corrida.clear();
                return;
            }
            if (b == 4) ensancharReposicion(d, L, v.data() + base, pd);
        }
        // Unir con el dibujo anterior si solo cambia la geometría.
        if (!cuadro->ops.empty() && cuadro->ops.back().tipo == Op::DIBUJO) {
            Dibujo& a = cuadro->dibujos.back();
            if (!a.malla && a.clave == d.clave && a.vfmt == d.vfmt && a.geo == d.geo && a.luz == d.luz && a.pix == d.pix && a.gl == d.gl &&
                a.primitiva == d.primitiva && !memcmp(a.vp, d.vp, sizeof a.vp) && !memcmp(&a.recorte, &d.recorte, sizeof(Rect)) &&
                !memcmp(a.tex, d.tex, sizeof a.tex) && !d.gl.logica && a.vtxByte + a.vtxCuenta * pd == d.vtxByte && a.vtxCuenta + b < 65000) {
                for (u32 i = d.idxPrimero; i < cuadro->idx.size(); i++) cuadro->idx[i] = u16(cuadro->idx[i] + a.vtxCuenta);
                a.vtxCuenta += b, a.idxCuenta += d.idxCuenta;
                a.toca = {std::min(a.toca.x0, d.toca.x0), std::min(a.toca.y0, d.toca.y0), std::max(a.toca.x1, d.toca.x1), std::max(a.toca.y1, d.toca.y1)};
                corrida.clear();
                return;
            }
        }
    }
    corrida.clear();
    if (!d.idxCuenta) return;
    cuadro->ops.push_back({Op::DIBUJO, u32(cuadro->dibujos.size())});
    cuadro->dibujos.push_back(std::move(d));
}

void grabarCopia(u32 ctrl) {
    cerrarCorrida();
    Copia c;
    const u32 tl = gx.bp[0x49], wh = gx.bp[0x4A];
    c.origen = {int(tl & 0x3FF), int(tl >> 10 & 0x3FF), 0, 0};
    c.origen.x1 = c.origen.x0 + int(wh & 0x3FF) + 1;
    c.origen.y1 = c.origen.y0 + int(wh >> 10 & 0x3FF) + 1;
    c.origen = c.origen.corte({0, 0, kEfbAncho, kEfbAlto});
    c.destino = gx.bp[0x4B] & 0xFFFFFF;
    c.xfb = ctrl >> 14 & 1;
    c.mitad = ctrl >> 9 & 1;
    c.intensidad = ctrl >> 15 & 1;
    const u32 f = ctrl >> 3 & 15;
    c.formato = u8(f >> 1 | (f & 1) << 3);
    c.pf = gx.bp[0x43] & 7;
    c.z = c.pf == 3;
    if (c.z || c.pf > 5) c.pf = act.gl.pf;
    c.borra = ctrl >> 11 & 1;
    c.borraColor = gx.bp[0x41] >> 3 & 1;
    c.borraAlfa = (gx.bp[0x41] >> 4 & 1);
    c.borraZ = gx.bp[0x40] >> 4 & 1;
    const u32 ar = gx.bp[0x4F], gb = gx.bp[0x50];
    c.color[0] = float(ar & 255) / 255.f, c.color[3] = float(ar >> 8 & 255) / 255.f;
    c.color[1] = float(gb >> 8 & 255) / 255.f, c.color[2] = float(gb & 255) / 255.f;
    c.zBorrado = float(gx.bp[0x51] & 0xFFFFFF) / 16777215.f;
    // Siete tomas del hardware: dos líneas arriba, tres en la propia, dos abajo.
    const u32 f0 = gx.bp[0x53], f1 = gx.bp[0x54];
    const int arriba = int((f0 & 63) + (f0 >> 6 & 63)), centro = int((f0 >> 12 & 63) + (f0 >> 18 & 63) + (f1 & 63)),
              abajo = int((f1 >> 6 & 63) + (f1 >> 12 & 63));
    if (arriba + centro + abajo > 0 && !c.z) c.filtro[0] = u8(arriba), c.filtro[1] = u8(std::min(centro, 255)), c.filtro[2] = u8(abajo);
    if (c.xfb) c.filtro[0] = c.filtro[2] = 0, c.filtro[1] = 64;  // sin el filtro antiparpadeo de la tele
    if (c.origen.vacio()) return;
    if (c.xfb) {
        cuadro->tieneXfb = true;
    } else {
        const u32 w = u32(c.origen.x1 - c.origen.x0) >> c.mitad, h = u32(c.origen.y1 - c.origen.y0) >> c.mitad;
        const u32 dir = c.destino << 5;
        const u32 bytes = bytesTextura(c.formato == 9 || c.formato == 10 || c.formato == 7 || c.formato == 8 ? 1 : c.formato >= 11 ? 3 : c.formato, w, h);
        muestrear(dir, bytes, copiasVivas[dir]);
        if (c.formato == 5 && w >= 600 && h >= 400) copiaMapa.dir = dir, copiaMapa.medidas = w << 16 | h, copiaMapa.cuadro = u64(numero);
        cuadro->copiasTex++;
        sucio |= S_TEX;
    }
    cuadro->ops.push_back({Op::COPIA, u32(cuadro->copias.size())});
    cuadro->copias.push_back(c);
    // La copia a pantalla cierra el cuadro.
    if (c.xfb) finDeCuadro();
}

void cargarPaleta(u32 reg) {
    // 24 bits como en la Wii: con los 21 de GameCube, las paletas de MEM2 (los
    // iconos del HUD) salían de otro sitio.
    const u32 dir = (gx.bp[0x64] & 0xFFFFFF) << 5, dst = (reg & 0x3FF) << 9, n = (reg >> 10 & 0x7FF) * 32;
    if (0x80000 + dst + n > sizeof gx.tmem) return;
    if (const u8* p = memoria.ver(dir, n)) memcpy(gx.tmem + 0x80000 + dst, p, n);
    ensuciar(S_TEX);
}

namespace {
bool descartar = false;
long long tramo = 0, tramoTotal = 0;
bool hayTramo = false, tramoJuego = false;
u64 dibujosAntes = 0;
void cortarTramo() {
    if (!hayTramo) return;
    const long long t = relojGx(), d = t - tramo;
    cuadro->nsGx += d, tramoTotal += d, tramo = t;
    if (tramoJuego) cuadro->nsGxJuego += d;
}
}
long long (*relojGx)() = ahoraNs;
void empezarTramo(bool enJuego) { hayTramo = true, tramoJuego = enJuego, tramoTotal = 0, tramo = relojGx(); }
long long acabarTramo() {
    cortarTramo(), hayTramo = false;
    return tramoTotal;
}
u64 dibujosGrabados() { return dibujosAntes + cuadro->dibujos.size(); }
void descartarCuadro() { descartar = true; }
void finDeCuadro() {
    cerrarCorrida();
    if (cuadro->ops.empty()) return;
    cuadro->numero = numero;
    numero++;
    cortarTramo();  // antes de entregarlo: después ya es de otro hilo
    dibujosAntes += cuadro->dibujos.size();
    if (descartar) {
        // Se queda en pantalla la imagen anterior. Lo que copiara a textura no
        // existe en la GPU: que nadie lo busque ahí.
        descartar = false;
        for (const Copia& c : cuadro->copias)
            if (!c.xfb) copiasPerdidas += u32(copiasVivas.erase(c.destino << 5));
        gxDescartado.fetch_add(cuadro->nsGx, std::memory_order_relaxed);
        cuadro->limpiar();
    } else {
        cuadro = cola.entregar(std::move(cuadro), unirActivo.load(std::memory_order_relaxed));
    }
    bloques.clear();
    clavesCuadro.clear();
    act.luz = ~0u;
    act.fmt = ~0ull;
    sucio = S_TODO;
    if (numero % 16 == 0) podarMallas(), texturas().podar(numero);
    if (copiasVivas.size() > 512) copiasVivas.clear(), copiasPerdidas++;
}

void reiniciarGrabador() {
    cola.esperarEntregas();
    corrida.clear();
    cuadro = std::make_unique<Cuadro>();
    bloques.clear(), clavesCuadro.clear(), mallas.clear(), copiasVivas.clear(), copiasPerdidas++;
    mallasBytes = 0;
    act = Resuelto{};
    sucio = S_TODO;
    lecturaLista = 0;
    gx = EstadoGx{};
    descartar = false;
}
}  // namespace bz
