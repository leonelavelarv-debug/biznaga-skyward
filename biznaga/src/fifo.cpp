// Intérprete de la FIFO: comandos GX -> cambios de estado y dibujos.
#include <pthread.h>
#include <stdlib.h>

#include <atomic>
#include <mutex>
#include <thread>

#include "cuadro.h"
#include "efectos.h"
#include "gx.h"
#include "perfil.h"
#include "tuna_gx.h"
#include "tuna_stats.h"

namespace bz {
namespace {
void ponerXf(u32 dir, u32 n, const u8* d) {
    // Un valor igual al que ya estaba no corta la corrida de dibujos.
    u32 toca = 0;
    for (u32 i = 0; i < n; i++, dir++) {
        const u32 v = be32(d + 4 * i);
        if (dir < 0x1000) {
            if (comoU32(gx.xfMem[dir]) == v) continue;
            if (!toca) cerrarCorrida();
            toca |= dir >= 0x600 && dir < 0x680 ? S_LUZ : S_GEO;
            gx.xfMem[dir] = comoFloat(v);
        } else if (dir >= 0x1000 && dir < 0x1100) {
            const u32 r = dir & 255;
            if (gx.xf[r] == v) continue;
            if (!toca) cerrarCorrida();
            if (r >= 0x0A && r <= 0x0D) toca |= S_LUZ;
            else if (r >= 0x1A && r <= 0x1F) toca |= S_GL | S_GEO;
            else if (r == 0x09 || (r >= 0x0E && r <= 0x12) || r == 0x3F || (r >= 0x40 && r < 0x58)) toca |= S_CLAVE | S_GEO;
            else toca |= S_GEO;
            gx.xf[r] = v;
        }
    }
    if (toca) ensuciar(toca);
}

void ponerCp(u32 r, u32 v) {
    u32* p = nullptr;
    const u32 n = r & 15;
    switch (r >> 4) {
    case 5: p = &gx.vcdLo; break;
    case 6: p = &gx.vcdHi; break;
    case 7: case 8: case 9: p = n < 8 ? &gx.vat[n][(r >> 4) - 7] : nullptr; break;
    case 0xA: p = &gx.arregloBase[n], v &= 0x1FFFFFFF; break;
    case 0xB: p = &gx.arregloPaso[n], v &= 255; break;
    default: return;  // índices de matriz: valen los de XF
    }
    if (!p || *p == v) return;
    cerrarCorrida();
    *p = v;
    if (r >> 4 < 0xA) ensuciar(S_TODO);
}

void ponerBp(u32 v) {
    const u32 r = v >> 24;
    if (r == 0xFE) {
        gx.bpMascara = v & 0xFFFFFF;
        return;
    }
    if (r == 0xFF) {  // no existe en la Wii: lo manda saltarDibujo()
        descartarCuadro();
        return;
    }
    const u32 viejo = gx.bp[r], nuevo = (viejo & ~gx.bpMascara) | (v & 0xFFFFFF & gx.bpMascara);
    gx.bpMascara = 0xFFFFFF;
    switch (r) {
    case 0x45:
        cerrarCorrida();
        if ((nuevo & 0xFFFF) == 2 && avisoIrq) avisoIrq(TUNA_GX_IRQ_PE_FINISH);
        return;
    case 0x47:
    case 0x48:
        cerrarCorrida();
        peToken = u16(nuevo);
        if (r == 0x48 && avisoIrq) avisoIrq(TUNA_GX_IRQ_PE_TOKEN);
        return;
    case 0x52: gx.bp[r] = nuevo; grabarCopia(nuevo); return;
    case 0x65: gx.bp[r] = nuevo; cargarPaleta(nuevo); return;
    case 0x66: ensuciar(S_TEX); return;  // el juego invalida la caché de texturas
    default: break;
    }
    if (r >= 0xE0 && r <= 0xE7) {
        u32& d = (nuevo & 0x800000 ? gx.tevKonst : gx.tevReg)[r - 0xE0];
        if (d == nuevo) return;
        cerrarCorrida();
        // El rango del registro forma parte de la clave.
        const bool rango = !(nuevo & 0x800000) && ((d ^ nuevo) & 0x700700);
        d = nuevo;
        ensuciar(rango ? S_PIX | S_CLAVE : S_PIX);
        return;
    }
    if (nuevo == viejo) return;
    cerrarCorrida();
    gx.bp[r] = nuevo;
    u32 q = 0;
    if (r == 0) q = S_CLAVE | S_GL;
    else if (r >= 0x06 && r <= 0x0E) q = S_PIX;
    else if (r >= 0x10 && r <= 0x2F) q = r == 0x20 || r == 0x21 ? S_GL : S_CLAVE;
    else if (r >= 0x30 && r <= 0x3F) q = S_GEO;
    else if (r >= 0x40 && r <= 0x43) q = S_GL;
    else if (r == 0x59) q = S_GL;
    else if (r >= 0x80 && r <= 0xBF) q = S_TEX | S_PIX | S_CLAVE;
    else if (r >= 0xC0 && r <= 0xDF) q = S_CLAVE;
    else if (r >= 0xEE && r <= 0xF4) q = r == 0xF1 || r == 0xF3 ? S_PIX | S_CLAVE : S_PIX;
    else if (r >= 0xF5 && r <= 0xFD) q = S_CLAVE;
    if (q) ensuciar(q);
}

int profundidad = 0;
}  // namespace

void procesar(const u8* d, size_t n, size_t* usados) {
    size_t i = 0;
    while (i < n) {
        const u8 op = d[i];
        const size_t queda = n - i;
        if (op >= 0x80) {
            if (queda < 3) break;
            const int vat = op & 7, prim = op >> 3 & 7;
            const u32 cuenta = be16(d + i + 1), paso = tamVertice(vat);
            if (queda < 3 + size_t(cuenta) * paso) break;
            if (cuenta && paso) grabarDibujo(prim, vat, cuenta, d + i + 3, paso);
            i += 3 + size_t(cuenta) * paso;
            continue;
        }
        switch (op) {
        case 0x08:
            if (queda < 6) goto fin;
            ponerCp(d[i + 1], be32(d + i + 2));
            i += 6;
            break;
        case 0x10: {
            if (queda < 5) goto fin;
            const u32 k = (be16(d + i + 1) & 15) + 1;
            if (queda < 5 + 4 * k) goto fin;
            ponerXf(be16(d + i + 3), k, d + i + 5);
            i += 5 + 4 * k;
            break;
        }
        case 0x20: case 0x28: case 0x30: case 0x38: {
            if (queda < 5) goto fin;
            const u32 a = 12 + ((op - 0x20) >> 3), ind = be16(d + i + 1), v = be16(d + i + 3), k = (v >> 12) + 1;
            if (const u8* p = memoria.ver(gx.arregloBase[a] + ind * gx.arregloPaso[a], 4 * k)) ponerXf(v & 0xFFF, k, p);
            i += 5;
            break;
        }
        case 0x40: {
            if (queda < 9) goto fin;
            const u32 dir = be32(d + i + 1), tam = be32(d + i + 5);
            const u8* p = memoria.ver(dir, tam);
            if (p && profundidad < 4) {
                profundidad++;
                size_t u;
                procesar(p, tam, &u);
                profundidad--;
            }
            i += 9;
            break;
        }
        case 0x61:
            if (queda < 5) goto fin;
            ponerBp(be32(d + i + 1));
            i += 5;
            break;
        case 0x48: cerrarCorrida(); i++; break;
        default: i++; break;  // 0x00 y desconocidos
        }
    }
fin:
    *usados = i;
}
}  // namespace bz

// ------------------------------------------------------ write-gather pipe --
// El juego escribe comandos y otro hilo los interpreta mientras tanto, como
// hacía la GPU de la Wii. tuna_gx_flush() espera a que todo esté leído: el
// runtime lo llama en GXFlush, GXDrawDone y GXCopyDisp, que es cuando el juego
// puede volver a tocar los datos que ya mandó. BIZNAGA_HILO_GX=0 lo apaga.
extern "C" {
uint8_t* tuna_gx_libre = nullptr;
uint8_t* tuna_gx_tope = nullptr;
}
namespace {
constexpr size_t kFifo = 8u << 20, kEntrega = 12u << 10;
bz::u8* fifo;
// Lo escrito acaba en tuna_gx_libre. El runtime escribe ahí directamente
// mientras no llegue a tuna_gx_tope, donde toca entregar o hacer sitio.
size_t entregado;                   // copia propia de `publicado`
std::atomic<size_t> publicado{0};   // hasta dónde puede leer el lector
std::atomic<bz::u32> aviso{0};
std::atomic<bool> quiere{false};    // el juego espera el turno
std::mutex& turno = *new std::mutex;  // protege `leido` y todo el grabador
std::mutex& rematando = *new std::mutex;  // el lector está con un cuadro ya leído
size_t leido;
bool hayLector, vaciando;
inline size_t lleno() { return size_t(tuna_gx_libre - fifo); }
// Solo el hilo del juego, y siempre que cambie `libre` a saltos o `entregado`.
inline void ponerLleno(size_t n) {
    tuna_gx_libre = fifo + n;
    const size_t fin = kFifo - 8;
    tuna_gx_tope = fifo + (hayLector ? std::min(fin, entregado + kEntrega) : fin);
}

// Con el turno tomado: interpreta lo que haya hasta `hasta`.
bool leerHasta(size_t hasta, bool enJuego) {
    if (hasta <= leido && !enJuego) return false;
    bz::empezarTramo(enJuego);
    size_t u = 0;
    if (hasta > leido) bz::procesar(fifo + leido, hasta - leido, &u);
    leido += u;
    if (enJuego) bz::cerrarCorrida();
    const long long ns = bz::acabarTramo();
    if (enJuego) bz::esperaLeer.fetch_add(ns, std::memory_order_relaxed);
    return u != 0;
}
void rematar() {
    std::lock_guard<std::mutex> l(rematando);
    bz::cola.terminar();
}
void lector() {
    pthread_setname_np(pthread_self(), "biznaga-gx");
    bz::u32 visto = 0;
    while (true) {
        aviso.wait(visto, std::memory_order_acquire);
        visto = aviso.load(std::memory_order_acquire);
        rematar();
        while (!quiere.load(std::memory_order_acquire)) {
            bool algo;
            {
                std::lock_guard<std::mutex> l(turno);
                // `publicado` se lee con el turno: vaciar() puede haberlo reiniciado.
                algo = leerHasta(publicado.load(std::memory_order_acquire), false);
            }
            rematar();
            if (!algo) break;
        }
    }
}
void vaciar() {
    if (!fifo || vaciando) return;
    static bz::u64 ultimo = 0;
    vaciando = true;
    if (lleno()) {
        const long long t0 = bz::ahoraNs();
        quiere.store(true, std::memory_order_release);
        {
            std::lock_guard<std::mutex> l(turno);
            bz::esperaTurno.fetch_add(bz::ahoraNs() - t0, std::memory_order_relaxed);
            // Lo que falte lo hace este hilo; las corridas apuntan a este búfer.
            leerHasta(lleno(), true);
            const long long t1 = bz::ahoraNs();
            const size_t queda = lleno() - leido;
            memmove(fifo, fifo + leido, queda);
            leido = 0, entregado = queda;
            ponerLleno(queda);
            publicado.store(queda, std::memory_order_release);
            bz::esperaCompactar.fetch_add(bz::ahoraNs() - t1, std::memory_order_relaxed);
        }
        quiere.store(false, std::memory_order_release);
        bz::esperaGx.fetch_add(bz::ahoraNs() - t0, std::memory_order_relaxed);
    }
    // Entre cuadros y en el hilo del juego: los efectos cambian punteros suyos.
    if (const bz::u64 n = bz::cuadroEnGrabacion(); n != ultimo) ultimo = n, bz::aplicarEfectos(n), bz::perfilHiloJuego();
    vaciando = false;
}
}  // namespace
bool bz::despertarLector() {
    if (!hayLector) return false;
    aviso.fetch_add(1, std::memory_order_release);
    aviso.notify_one();
    return true;
}
namespace {
inline void entregar() {
    if (lleno() - entregado < kEntrega || !hayLector) return;
    entregado = lleno();
    ponerLleno(entregado);
    publicado.store(entregado, std::memory_order_release);
    aviso.fetch_add(1, std::memory_order_release);
    aviso.notify_one();
}
void hacerSitio(size_t n) {
    vaciar();
    if (lleno() + n <= kFifo - 8) return;
    bz::registro("comando mayor que la FIFO: se descarta");
    std::lock_guard<std::mutex> l(turno);
    leido = entregado = 0, ponerLleno(0), publicado.store(0);
}
template <class T>
__attribute__((noinline)) void escribirLento(T v) {
    if (!fifo) return;
    if (lleno() + sizeof v > kFifo - 8) hacerSitio(sizeof v);
    memcpy(tuna_gx_libre, &v, sizeof v), tuna_gx_libre += sizeof v;
    entregar();
}
template <class T>
inline void escribirValor(T v) {
    if (__builtin_expect(tuna_gx_libre >= tuna_gx_tope, 0)) return escribirLento(v);
    memcpy(tuna_gx_libre, &v, sizeof v), tuna_gx_libre += sizeof v;
}
}  // namespace

extern "C" {
void tuna_gx_set_memory(uint8_t* m1, uint32_t t1, uint8_t* m2, uint32_t t2) { bz::memoria = {m1, m2, t1, t2}; }
void tuna_gx_init(void) {
    if (fifo) return;
    fifo = static_cast<bz::u8*>(malloc(kFifo));
    hayLector = bz::opcion("BIZNAGA_HILO_GX", 1);
    ponerLleno(0);
    if (!hayLector) return;
    std::thread(lector).detach();
    // Al salir, que el lector no toque objetos ya destruidos.
    atexit([] { rematando.lock(), turno.lock(); });
}
void tuna_gx_pipe_u8(uint8_t v) { escribirValor(v); }
void tuna_gx_pipe_u16(uint16_t v) { escribirValor(uint16_t(__builtin_bswap16(v))); }
void tuna_gx_pipe_u32(uint32_t v) { escribirValor(uint32_t(__builtin_bswap32(v))); }
void tuna_gx_pipe_f32(float v) { tuna_gx_pipe_u32(bz::comoU32(v)); }
void tuna_gx_pipe_bytes(const uint8_t* d, size_t n) {
    while (n) {
        const size_t k = n < 65536 ? n : 65536;
        if (!fifo) return;
        if (lleno() + k > kFifo - 8) hacerSitio(k);
        memcpy(tuna_gx_libre, d, k), tuna_gx_libre += k;
        entregar();
        d += k, n -= k;
    }
}
void tuna_gx_flush(void) { vaciar(); }
void tuna_gx_end_frame(void) {
    vaciar();
    {
        std::lock_guard<std::mutex> l(turno);
        bz::finDeCuadro();
    }
    vaciar();
}
void tuna_gx_set_irq_callback(void (*cb)(int)) { bz::avisoIrq = cb; }
uint16_t tuna_gx_pe_token(void) { return bz::peToken; }
uint64_t tuna_gx_recording_frame(void) { return bz::cuadroEnGrabacion(); }
}
