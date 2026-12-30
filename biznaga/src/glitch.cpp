// Historial, detector, incidentes y escritor del diagnóstico de fallos. Sin OpenGL.
#include "glitch.h"

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>

namespace bz {
// ================================================================ detector ==
int bloquesX(int ancho) { return (ancho + 15) / 16; }
int bloquesY(int alto) { return (alto + 15) / 16; }

void difBloques(const u16* a, const u16* b, int w, int h, float* d) {
    const int nx = bloquesX(w), ny = bloquesY(h);
    std::fill(d, d + nx * ny, 0.f);
    for (int y = 0; y < h; y++) {
        float* o = d + y / 16 * nx;
        const u16 *p = a + size_t(y) * size_t(w), *q = b + size_t(y) * size_t(w);
        for (int bx = 0; bx < nx; bx++, p += 16, q += 16) {
            const int k = std::min(16, w - bx * 16);
            u32 c = 0, l = 0;
            // Todo cabe en 16 bits: 8 píxeles por vuelta en la Cortex-A53.
            for (int i = 0; i < k; i++) {
                const s16 ra = s16(p[i] >> 11), ga = s16(p[i] >> 5 & 63), ba = s16(p[i] & 31);
                const s16 rb = s16(q[i] >> 11), gb = s16(q[i] >> 5 & 63), bb = s16(q[i] & 31);
                const s16 dr = s16(ra - rb), dg = s16(ga - gb), db = s16(ba - bb);
                const s16 dl = s16(dr * 16 + dg * 20 + db * 8);
                c += u16(s16((dr < 0 ? -dr : dr) * 8 + (dg < 0 ? -dg : dg) * 4 + (db < 0 ? -db : db) * 8));
                l += u16(dl < 0 ? -dl : dl);
            }
            o[bx] += float(c) / 6 + float(l) / 16;  // mitad color (3 canales), mitad luminancia (x8)
        }
    }
    for (int by = 0; by < ny; by++)
        for (int bx = 0; bx < nx; bx++) d[by * nx + bx] /= float(std::min(16, w - bx * 16) * std::min(16, h - by * 16));
}

namespace {
int luz(u16 v) { return (v >> 11) * 2 + (v >> 5 & 63) * 5 / 2 + (v & 31); }  // 0-250 más o menos
// ¿Está este trozo de B en `o`, corrido? Devuelve la diferencia media del mejor sitio.
float buscar(const u16* B, const u16* o, int w, int h, int x, int y, int tam, int& mx, int& my) {
    float mejor = 1e9f;
    auto probar = [&](int dx, int dy) {
        if (y + dy < 0 || y + dy + tam > h || x + dx < 0 || x + dx + tam > w || abs(dx) + abs(dy) < 4) return;
        int s = 0;
        for (int j = 0; j < tam; j += 2)
            for (int i = 0; i < tam; i += 2)
                s += abs(luz(B[(y + j) * w + x + i]) - luz(o[(y + dy + j) * w + x + dx + i]));
        const float d = float(s) * 4 / float(tam * tam);
        if (d < mejor) mejor = d, mx = dx, my = dy;
    };
    for (int dy = -48; dy <= 48; dy += 2)
        for (int dx = -48; dx <= 48; dx += 2) probar(dx, dy);
    const int cx = mx, cy = my;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) probar(cx + dx, cy + dy);
    return mejor;
}
// Un objeto que cruza rápido también está solo en B, pero se le ve antes en un lado y
// después en el otro. Los trozos lisos no dicen nada: un agujero deja ver fondo liso.
bool seMueve(const u16* A, const u16* B, const u16* C, const float* dAB, const float* dBC, int w, int h, const std::vector<int>& grupo, const std::vector<float>& mapa) {
    const int nx = bloquesX(w);
    std::vector<int> v = grupo;
    std::sort(v.begin(), v.end(), [&](int x, int y) { return mapa[size_t(x)] > mapa[size_t(y)]; });
    if (v.size() > 4) v.resize(4);
    int si = 0, con = 0;
    for (int i : v) {
        const int x = i % nx * 16, y = i / nx * 16;
        if (x + 16 > w || y + 16 > h) continue;
        double s = 0, s2 = 0;
        for (int j = 0; j < 16; j++)
            for (int k = 0; k < 16; k++) {
                const double l = luz(B[(y + j) * w + x + k]);
                s += l, s2 += l * l;
            }
        if (s2 / 256 - s / 256 * s / 256 < 64) continue;  // desviación menor que 8: liso
        con++;
        int ax = 0, ay = 0, cx = 0, cy = 0;
        const float tope = .35f * std::min(dAB[i], dBC[i]);
        const bool enA = buscar(B, A, w, h, x, y, 16, ax, ay) <= tope, enC = buscar(B, C, w, h, x, y, 16, cx, cy) <= tope;
        if (!enA && !enC) continue;
        if (enA != enC) {
            // Entra o sale por un borde: en el otro cuadro le toca estar fuera de la imagen.
            const int ox = x - (enA ? ax : cx), oy = y - (enA ? ay : cy);
            si += ox < 0 || oy < 0 || ox + 16 > w || oy + 16 > h;
            continue;
        }
        if (abs(ax + cx) + abs(ay + cy) <= 10 + (abs(ax) + abs(ay)) * 3 / 10) si++;
    }
    return con && si * 2 >= con;
}
}  // namespace

Hallazgo analizar(const u16* a, const u16* b, const u16* c, const float* dAB, const float* dBC, const float* dAC, int w, int h, const Umbrales& u) {
    const int nx = bloquesX(w), ny = bloquesY(h), n = nx * ny;
    Hallazgo r;
    r.mapa.assign(size_t(n), 0);
    int globales = 0;
    for (int i = 0; i < n; i++) {
        const float m = std::min(dAB[i], dBC[i]), p = m - dAC[i];
        if (p <= 0 || dAC[i] >= u.vecinos * m) continue;
        r.mapa[size_t(i)] = p;
        globales += p >= u.global;
    }
    // Grupos de bloques contiguos, también en diagonal; se queda el de más puntos.
    std::vector<u8> visto(static_cast<size_t>(n));
    std::vector<int> mejor, pila, grupo;
    float punt = 0;
    for (int i = 0; i < n; i++) {
        if (visto[size_t(i)] || r.mapa[size_t(i)] < u.bloque) continue;
        grupo.clear(), pila.assign(1, i), visto[size_t(i)] = 1;
        float s = 0;
        while (!pila.empty()) {
            const int k = pila.back();
            pila.pop_back();
            grupo.push_back(k), s += r.mapa[size_t(k)];
            for (int y = std::max(0, k / nx - 1); y <= std::min(ny - 1, k / nx + 1); y++)
                for (int x = std::max(0, k % nx - 1); x <= std::min(nx - 1, k % nx + 1); x++)
                    if (const size_t q = size_t(y * nx + x); !visto[q] && r.mapa[q] >= u.bloque) visto[q] = 1, pila.push_back(int(q));
        }
        if (s > punt) punt = s, mejor = grupo;
    }
    r.global = globales >= int(u.parteGlobal * float(n));
    if (r.global) {
        r.punt = r.pico = 0;
        for (float v : r.mapa) r.punt += v, r.pico = std::max(r.pico, v);
        r.hay = true, r.bloques = globales, r.r = {0, 0, w, h};
        return r;
    }
    if (mejor.empty()) {
        // Sin candidato: el mejor bloque, para ordenar cuadros en una marca manual.
        const size_t k = size_t(std::max_element(r.mapa.begin(), r.mapa.end()) - r.mapa.begin());
        r.punt = r.pico = r.mapa[k], r.bloques = r.punt > 0;
        mejor.assign(1, int(k));
    } else {
        r.punt = punt, r.bloques = int(mejor.size());
        for (int k : mejor) r.pico = std::max(r.pico, r.mapa[size_t(k)]);
        r.hay = (r.bloques >= 2 && punt >= u.grupo) || r.pico >= u.solo;
    }
    int x0 = nx, y0 = ny, x1 = 0, y1 = 0;
    for (int k : mejor) x0 = std::min(x0, k % nx), x1 = std::max(x1, k % nx + 1), y0 = std::min(y0, k / nx), y1 = std::max(y1, k / nx + 1);
    // Las filas van de abajo arriba; la región se cuenta desde arriba.
    r.r = {x0 * 16, std::max(0, h - y1 * 16), std::min(w, x1 * 16), h - y0 * 16};
    if (r.hay) r.movil = seMueve(a, b, c, dAB, dBC, w, h, mejor, r.mapa);
    return r;
}

// =============================================================== historial ==
struct Glitch::Taller {
    std::mutex c;
    std::condition_variable cv;
    std::deque<std::unique_ptr<Incidente>> cola;
    int escribiendo = 0;
    bool fin = false, cortar = false, muerto = false;
    std::atomic<u64> escritos{0}, fallidos{0};
    std::string ruta;
    std::thread hilo;
};
namespace {
u64 espacio(const char* ruta) {
    struct statvfs s;
    return statvfs(ruta, &s) ? ~0ull : u64(s.f_bavail) * s.f_frsize;
}
bool crearRuta(const std::string& r) {
    for (size_t i = 1; i <= r.size(); i++)
        if (i == r.size() || r[i] == '/') {
            const std::string p = r.substr(0, i);
            if (mkdir(p.c_str(), 0755) && errno != EEXIST) return false;
        }
    return true;
}
}  // namespace

Glitch::Glitch(ConfigGlitch c) : cfg(std::move(c)), taller(new Taller) {
    if (!cfg.libre) cfg.libre = espacio;
    char s[32];
    const time_t t = time(nullptr);
    tm l{};
    localtime_r(&t, &l);
    strftime(s, sizeof s, "%Y%m%d_%H%M%S", &l);
    sesion = s;
    const size_t n = size_t(bloquesX(cfg.ancho) * bloquesY(cfg.alto));
    dAB.resize(n), dBC.resize(n), dAC.resize(n);
    // El historial de siempre, de una vez: durante el juego no se pide memoria. El resto,
    // solo mientras un incidente espera a la tarjeta.
    for (int i = 0; i < kAnillo + 3; i++) {
        todas.push_back(std::make_unique<Muestra>());
        todas.back()->px.resize(size_t(cfg.ancho) * size_t(cfg.alto));
        todas.back()->traza.op.reserve(Traza::kMax);
    }
    Taller* T = taller;
    // El hilo no toca el objeto Glitch: si la tarjeta se atasca al salir, se queda solo.
    T->hilo = std::thread([T, conf = cfg, ses = sesion] {
        pthread_setname_np(pthread_self(), "biznaga-fallos");
#ifdef SYS_gettid
        setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#endif
        std::unique_lock<std::mutex> l(T->c);
        while (true) {
            T->cv.wait(l, [&] { return T->fin || !T->cola.empty(); });
            if (T->cola.empty()) break;
            std::unique_ptr<Incidente> i = std::move(T->cola.front());
            T->cola.pop_front();
            T->escribiendo = 1;
            l.unlock();
            bool ok = false;
            std::string dir, resumen;
            if (!crearRuta(conf.carpeta)) registro("[glitch] no pude crear %s: %s", conf.carpeta.c_str(), strerror(errno));
            else if (conf.libre(conf.carpeta.c_str()) < conf.minimoLibre) registro("[glitch] queda poco espacio en la tarjeta: el incidente %d no se guarda", i->id);
            else {
                // Dos sesiones en el mismo segundo no comparten carpeta.
                bool hecha = false;
                for (int k = 0; k < 26 && !hecha; k++) {
                    char n[16];
                    snprintf(n, sizeof n, k ? "_%03d%c" : "_%03d", i->id, 'a' + k);
                    dir = conf.carpeta + "/" + ses + n;
                    hecha = !mkdir(dir.c_str(), 0755);
                    if (!hecha && errno != EEXIST) break;
                }
                if (hecha) ok = escribirPaquete(*i, conf, dir, [&] {
                    if (conf.alEscribir) conf.alEscribir();
                    std::lock_guard<std::mutex> g(T->c);
                    return !T->cortar;
                }, resumen);
                if (ok) registro("[glitch] incidente %d guardado: %s | %s", i->id, dir.c_str(), resumen.c_str());
                else registro("[glitch] incidente %d INCOMPLETO en %s: %s", i->id, dir.c_str(), resumen.empty() ? strerror(errno) : resumen.c_str());
            }
            for (Muestra* s : i->muestras) s->usos--;
            i.reset();
            l.lock();
            ok ? T->escritos++ : T->fallidos++;
            if (ok) T->ruta = dir;
            T->escribiendo = 0;
            T->cv.notify_all();
        }
        T->muerto = true;
        T->cv.notify_all();
    });
}
Glitch::~Glitch() {
    cerrar(4);
    if (!taller) {
        // El escritor sigue atascado con estas muestras: se quedan.
        for (auto& m : todas) (void)m.release();
        return;
    }
    delete taller;
}

size_t Glitch::bytes() const {
    size_t n = 0;
    for (auto& s : todas) n += sizeof *s + s->px.capacity() * 2 + s->traza.op.capacity() * sizeof(TrazaOp);
    return n;
}
int Glitch::pendientes() {
    std::lock_guard<std::mutex> l(taller->c);
    return int(taller->cola.size()) + taller->escribiendo;
}
bool Glitch::ocioso() { return abiertos.empty() && !pendientes(); }
u64 Glitch::escritos() const { return taller ? taller->escritos.load() : cuenta.escritos; }
std::string Glitch::ultimaRuta() {
    std::lock_guard<std::mutex> l(taller->c);
    return taller->ruta;
}

Muestra* Glitch::libreMuestra() {
    for (auto& s : todas)
        if (!s->usos.load(std::memory_order_acquire)) return s.get();
    if (todas.size() >= size_t(kMuestras)) return nullptr;
    todas.push_back(std::make_unique<Muestra>());
    todas.back()->px.resize(size_t(cfg.ancho) * size_t(cfg.alto));
    todas.back()->traza.op.reserve(Traza::kMax);
    return todas.back().get();
}

Muestra* Glitch::presentar(const MetaCuadro& m) {
    pres++;
    while (anillo.size() >= size_t(kAnillo)) anillo.front()->usos--, anillo.pop_front();
    if (m.sonda >= 0 && !dichoSonda) dichoSonda = true, registro("[glitch] BIZNAGA_SONDA cambia lo que se dibuja: esos cuadros no se analizan");
    Muestra* s = libreMuestra();
    if (!s) {
        // Todo lo demás lo protege un incidente: esta se pierde, no se pisa ninguna.
        cuenta.sinSitio++;
        revisarAbiertos();
        return nullptr;
    }
    s->pres = pres, s->m = m, s->msGpu = -1, s->estado = Muestra::PENDIENTE, s->motivo = "", s->congelada = false;
    s->traza.op.clear(), s->traza.total = 0, s->traza.malos = 0;
    s->usos = 1;
    anillo.push_back(s);
    for (auto& i : abiertos)
        if (pres >= i->desde && pres <= i->hasta) s->usos++, i->muestras.push_back(s);
    return s;
}
void Glitch::lista(Muestra* s) {
    s->estado = Muestra::LISTA;
    ver();
    revisarAbiertos();
}
void Glitch::perdida(Muestra* s, const char* motivo) {
    s->estado = Muestra::PERDIDA, s->motivo = motivo;
    cuenta.perdidas++;
    ver();
    revisarAbiertos();
}
void Glitch::gpu(u64 gx, double ms) {
    for (auto s = anillo.rbegin(); s != anillo.rend(); ++s)
        if ((*s)->m.gx == gx && (*s)->m.nueva) {
            if (!(*s)->congelada) (*s)->msGpu = ms;
            return;
        }
}

bool sirve(const Muestra& s) {
    return s.estado == Muestra::LISTA && !s.m.intervenida && s.m.sonda < 0 && !s.m.negra && !s.m.video && s.m.gx;
}
// El detector retiene los dos cuadros con los que compara.
void Glitch::fijar(Muestra*& p, Muestra* s) {
    if (s) s->usos++;
    if (p) p->usos--;
    p = s;
}
// En orden de presentación aunque las lecturas lleguen tarde; se para en la primera que falte.
void Glitch::ver() {
    if (cfg.modo < 2) return;
    const double t0 = double(ahoraNs()) * 1e-6;
    for (Muestra* s : anillo) {
        if (s->pres < porVer) continue;
        if (s->estado == Muestra::PENDIENTE) break;
        const bool hueco = s->pres != porVer;  // una que no cupo
        porVer = s->pres + 1;
        if (hueco) fijar(a, nullptr), fijar(b, nullptr);
        // Repetir la misma imagen no es un cuadro nuevo ni un hueco.
        if (!s->m.nueva && s->estado == Muestra::LISTA && !s->m.intervenida && !s->m.negra) continue;
        if (!sirve(*s)) {
            fijar(a, nullptr), fijar(b, nullptr);
            continue;
        }
        if (b) {
            difBloques(b->px.data(), s->px.data(), cfg.ancho, cfg.alto, dBC.data());
            if (a) {
                difBloques(a->px.data(), s->px.data(), cfg.ancho, cfg.alto, dAC.data());
                Hallazgo h = analizar(a->px.data(), b->px.data(), s->px.data(), dAB.data(), dBC.data(), dAC.data(), cfg.ancho, cfg.alto, cfg.umbral);
                if (h.hay) candidato(b, std::move(h));
            }
            std::swap(dAB, dBC);
        }
        fijar(a, b), fijar(b, s);
    }
    msDetector += double(ahoraNs()) * 1e-6 - t0;
}

void Glitch::candidato(Muestra* B, Hallazgo&& h) {
    if (h.movil) {
        cuenta.moviles++;
        return;
    }
    cuenta.detectados++;
    for (auto& i : abiertos)
        if (B->pres >= i->desde && B->pres <= i->hasta) {
            // Coincide con una marca o con otro candidato: es el mismo suceso.
            if (i->autos.size() < 8) i->autos.push_back({B->pres, std::move(h)});
            else i->agrupados++;
            i->hasta = std::max(i->hasta, std::min(B->pres + kDespues, i->desde + 45));
            return;
        }
    if (B->m.t - tAuto < cfg.pausa) {
        cuenta.enPausa++;
        return;
    }
    if (autos >= cfg.maximo) {
        cuenta.porTope++;
        if (!dichoTope) dichoTope = true, registro("[glitch] ya hay %d incidentes automáticos (BIZNAGA_GLITCH_MAX): los siguientes no se guardan; la marca manual sigue", autos);
        return;
    }
    // Con uno pendiente, el sitio que queda es para una marca manual.
    if (!abiertos.empty() || pendientes()) {
        cuenta.porCola++;
        registro("[glitch] candidato en la presentación %llu sin guardar: el anterior aún se escribe", static_cast<unsigned long long>(B->pres));
        return;
    }
    autos++, tAuto = B->m.t;
    Incidente* i = abrir(B->pres, true);
    registro("[glitch] incidente %d: candidato en la presentación %llu (cuadro GX %llu), %s, %.0f puntos en %d bloques", i->id, static_cast<unsigned long long>(B->pres),
             static_cast<unsigned long long>(B->m.gx), h.global ? "destello de pantalla completa" : "parche local", double(h.punt), h.bloques);
    i->autos.push_back({B->pres, std::move(h)});
}

Incidente* Glitch::abrir(u64 centro, bool automatico) {
    auto i = std::make_unique<Incidente>();
    i->id = sigId++;
    i->automatico = automatico;
    i->desde = centro > u64(kAntes) ? centro - kAntes : 1;
    i->hasta = centro + kDespues;
    reunir(*i);
    abiertos.push_back(std::move(i));
    return abiertos.back().get();
}
void Glitch::reunir(Incidente& i) {
    for (Muestra* s : anillo)
        if (s->pres >= i.desde && s->pres <= i.hasta && std::find(i.muestras.begin(), i.muestras.end(), s) == i.muestras.end()) s->usos++, i.muestras.push_back(s);
    std::sort(i.muestras.begin(), i.muestras.end(), [](Muestra* x, Muestra* y) { return x->pres < y->pres; });
}
int Glitch::marcar(double t) {
    if (!pres) return 0;
    for (auto& i : abiertos)
        if (pres <= i->hasta && i->marcas.size() < 4 && pres + kDespues - i->desde <= 45) {
            i->desde = std::min(i->desde, pres > u64(kAntes) ? pres - kAntes : 1);
            i->hasta = std::max(i->hasta, pres + kDespues);
            reunir(*i);
            i->marcas.push_back({pres, t, false, sigAsa});
            registro("[glitch] marca manual en la presentación %llu, dentro del incidente %d", static_cast<unsigned long long>(pres), i->id);
            return sigAsa++;
        }
    if (int(abiertos.size()) + pendientes() >= 2 || manuales >= 40) {
        cuenta.manualesNo++;
        registro("[glitch] marca sin guardar: %s", manuales >= 40 ? "ya hay 40 en esta sesión" : "los anteriores aún se escriben");
        return 0;
    }
    manuales++;
    Incidente* i = abrir(pres, false);
    i->marcas.push_back({pres, t, false, sigAsa});
    registro("[glitch] incidente %d: marca manual en la presentación %llu", i->id, static_cast<unsigned long long>(pres));
    return sigAsa++;
}
void Glitch::confirmar(int asa) {
    for (auto& i : abiertos)
        for (Marca& m : i->marcas)
            if (m.asa == asa) m.firme = true;
    revisarAbiertos();
}
void Glitch::retirar(int asa) {
    for (size_t k = 0; k < abiertos.size(); k++) {
        Incidente& i = *abiertos[k];
        auto m = std::find_if(i.marcas.begin(), i.marcas.end(), [&](const Marca& x) { return x.asa == asa; });
        if (m == i.marcas.end()) continue;
        i.marcas.erase(m);
        if (i.marcas.empty() && i.autos.empty()) {
            registro("[glitch] incidente %d retirado: era L3 + R3", i.id);
            manuales--;
            descartar(i);
            abiertos.erase(abiertos.begin() + long(k));
        }
        break;
    }
    revisarAbiertos();
}
void Glitch::descartar(Incidente& i) {
    for (Muestra* s : i.muestras) s->usos--;
    i.muestras.clear();
}
void Glitch::revisarAbiertos() {
    for (size_t k = 0; k < abiertos.size();) {
        Incidente& i = *abiertos[k];
        bool listo = pres >= i.hasta;
        for (const Marca& m : i.marcas) listo &= m.firme;
        // En automático el detector debe haber pasado ya por toda la ventana.
        if (listo && cfg.modo >= 2 && porVer <= i.hasta && !i.muestras.empty() && porVer <= i.muestras.back()->pres) listo = false;
        for (const Muestra* s : i.muestras) listo &= s->estado != Muestra::PENDIENTE;
        if (!listo) {
            k++;
            continue;
        }
        encolar(std::move(abiertos[k]));
        abiertos.erase(abiertos.begin() + long(k));
    }
}
void Glitch::encolar(std::unique_ptr<Incidente> i) {
    for (Muestra* s : i->muestras) s->congelada = true;
    {
        std::lock_guard<std::mutex> l(taller->c);
        taller->cola.push_back(std::move(i));
    }
    taller->cv.notify_all();
}
void Glitch::cerrar(double segundos) {
    if (!taller || !taller->hilo.joinable()) return;
    for (auto& i : abiertos) {
        i->alSalir = pres < i->hasta;
        for (Marca& m : i->marcas) m.firme = true;
        for (Muestra* s : i->muestras)
            if (s->estado == Muestra::PENDIENTE) s->estado = Muestra::PERDIDA, s->motivo = "sin terminar al salir";
        encolar(std::move(i));
    }
    abiertos.clear();
    std::unique_lock<std::mutex> l(taller->c);
    const auto T = [](double s) { return std::chrono::milliseconds(long(s * 1000)); };
    taller->fin = true;
    taller->cv.notify_all();
    if (!taller->cv.wait_for(l, T(segundos), [&] { return taller->muerto; })) {
        registro("[glitch] la tarjeta tarda: el último paquete queda incompleto");
        taller->cortar = true;
        taller->cv.wait_for(l, T(.5), [&] { return taller->muerto; });
    }
    cuenta.escritos = taller->escritos, cuenta.fallidos = taller->fallidos;
    const bool muerto = taller->muerto;
    l.unlock();
    if (muerto) taller->hilo.join();
    else taller->hilo.detach(), taller = nullptr;  // no se libera: lo sigue usando
}
}  // namespace bz
