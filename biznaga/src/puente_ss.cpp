// Funciones del juego hechas en nativo sin retraducirlo: el enlazador
// (--wrap) manda aquí las llamadas a la función traducida. Si algo no cuadra
// se llama a la original, que sigue dentro del ejecutable.
#include <cstddef>
#include <cstdio>
#include <cstdlib>

#include <unistd.h>

#include "guest_abi/cpu_context.h"
#include "guest_abi/dispatch.h"
#include "guest_flat_memory.h"

#include "cordura.h"
#include "gx.h"
#include "mapa.h"
#include "matrices.h"
#include "perfil.h"
#include "salto.h"
#include "texturas.h"
#include "thp.h"

using namespace bz;

#ifdef BIZNAGA_PAGINA4K
// Las funciones más usadas se compilaron dando por hecho que cada página mide 4 KiB. Con
// páginas mayores perderían las protecciones del juego, así que ni se empieza. Va antes que
// los constructores del runtime y que cualquier código del juego.
__attribute__((constructor(101))) static void exigirPaginas4k() {
    const long n = sysconf(_SC_PAGESIZE);
    if (n == 4096) {
        fprintf(stderr, "[biznaga] accesos directos a memoria: páginas de 4 KiB comprobadas\n");
        return;
    }
    fprintf(stderr, "[biznaga] ERROR: este ejecutable es para páginas de 4 KiB y aquí miden %ld. Compila con PAGINA4K=0.\n", n);
    fflush(stderr);
    _Exit(4);
}
#endif

#ifndef BIZNAGA_THP_DIR
#define BIZNAGA_THP_DIR 00000000
#endif
#ifndef BIZNAGA_LISTA_DIR
#define BIZNAGA_LISTA_DIR 00000000
#endif
#ifndef BIZNAGA_BUCLE_DIR
#define BIZNAGA_BUCLE_DIR 00000000
#endif
#ifndef BIZNAGA_MATRIZ_DIR
#define BIZNAGA_MATRIZ_DIR 00000000
#endif
#ifndef BIZNAGA_ESCENA_DIR
#define BIZNAGA_ESCENA_DIR 00000000
#endif
#ifndef BIZNAGA_HUESOS_DIR
#define BIZNAGA_HUESOS_DIR 00000000
#endif
#ifndef BIZNAGA_PARO
#define BIZNAGA_PARO 0
#endif
#define PEGA2(a, b) a##b
#define PEGA(a, b) PEGA2(a, b)
#define CON_DIR(pre) PEGA(pre, BIZNAGA_THP_DIR)

using Traducida = void(CpuContext*);
// Según el mapa, la función se llama por su nombre o por su dirección.
extern "C" __attribute__((weak)) Traducida __real_THPVideoDecode;
extern "C" __attribute__((weak)) Traducida CON_DIR(__real_func_);

// THPVideoDecode(archivo, Y, U, V, trabajo)
static void video(CpuContext* c, Traducida* original) {
    static const bool activa = opcion("BIZNAGA_THP", 1);
    const long long t0 = ahoraNs();
    int r = -1;
    if (activa || !original) {
        const u32 dir = c->gpr[3];
        size_t n = 512 << 10;  // un cuadro nunca llega a tanto
        const u8* d = nullptr;
        while (n >= 256 && !(d = memoria.ver(dir, u32(n)))) n /= 2;
        Thp m;
        if (d) r = thpMedir(d, n, m);
        if (!r) {
            const u32 ty = m.ancho * ((m.alto + 3) & ~3u), tc = m.ancho / 2 * (((m.alto + 1) / 2 + 3) & ~3u);
            u8* p[3];
            for (int i = 0; i < 3; i++) p[i] = const_cast<u8*>(memoria.ver(c->gpr[4 + i], i ? tc : ty));
            r = p[0] && p[1] && p[2] ? thpDecodificar(d, n, p[0], p[1], p[2]) : -1;
            if (!r)
                for (int i = 0; i < 3; i++) texturas().anotarEscritura(c->gpr[4 + i]);
        }
        static bool dicho = false;
        if (!dicho) dicho = true, registro("video THP nativo: %ux%u, código %d", m.ancho, m.alto, r);
    }
    if (r && original) original(c);
    else c->gpr[3] = r ? 3 : 0;
    thpCuadros.fetch_add(1), thpNs.fetch_add(ahoraNs() - t0);
}
extern "C" void __wrap_THPVideoDecode(CpuContext* c) { video(c, __real_THPVideoDecode); }
extern "C" void CON_DIR(__wrap_func_)(CpuContext* c) { video(c, CON_DIR(__real_func_)); }

// Las de abajo solo existen con la dirección confirmada (CMakeLists.txt).
#define REAL(dir) PEGA(__real_func_, dir)
#define DESVIO(dir) PEGA(__wrap_func_, dir)

#ifdef BIZNAGA_CON_MAPA
static bool conMapa() {
    static const bool si = opcion("BIZNAGA_MAPA", 1);
    return si;
}
// MapRelated::fn_801B5970(GXTexObj*): da la textura del terreno, o falso si no la hay.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_TERRENO_DIR);
extern "C" void DESVIO(BIZNAGA_TERRENO_DIR)(CpuContext* c) {
    REAL(BIZNAGA_TERRENO_DIR)(c);
    mapaPedidas++;
    if (!(c->gpr[3] & 255)) mapaVacias++;
}
#endif

// Dónde está el puntero a los rótulos de los botones, para el mando (ss_natural.inc). Con
// 0 el mando no los usa.
#ifndef BIZNAGA_ROTULOS
#define BIZNAGA_ROTULOS 0
#endif
extern "C" u32 BiznagaRotulos() { return BIZNAGA_ROTULOS; }

#ifdef BIZNAGA_VOCES_DIR
// VoiceManager::UpdateAllVoices(): pasa volumen, eco y posición de cada voz al
// mezclador, 333 veces por segundo. Era un 6 % del hilo del juego. Las notas, las
// envolventes y el tiempo se calculan aparte y siguen igual: solo se entrega a la
// mitad de ritmo, cada 6 ms.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_VOCES_DIR);
extern "C" void DESVIO(BIZNAGA_VOCES_DIR)(CpuContext* c) {
    static const u32 cada = u32(std::max(1, std::min(8, opcion("BIZNAGA_VOCES", 2))));
    static u32 n = 0;
    if (n++ % cada == 0) REAL(BIZNAGA_VOCES_DIR)(c);
}
#endif

#ifdef BIZNAGA_CON_SALTO
#include "tuna_gx.h"
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_LISTA_DIR);
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_BUCLE_DIR);
static bool imagenSobra = false;  // solo el hilo del juego
// El cuadro que se está mandando no se enseña: sigue la imagen anterior.
static void descartarImagen() {
    imagenSobra = false;
    tuna_gx_pipe_u8(0x61), tuna_gx_pipe_u32(0xFF000001);
    cuentaPasos.saltos++;
}

// d2d::drawBefore(): dibuja todo lo apuntado en el paso anterior (escena, HUD).
// Quien la llama borra las listas después, se dibujen o no.
extern "C" void DESVIO(BIZNAGA_LISTA_DIR)(CpuContext* c) {
    if (imagenSobra) return descartarImagen();
#ifdef BIZNAGA_CON_MAPA
    if (conMapa()) ponerMapa(BIZNAGA_MAPA, BIZNAGA_ETAPA);
#endif
    const EnFase f(F_HUD);
    const long long t0 = ahoraNs();
    REAL(BIZNAGA_LISTA_DIR)(c);
    cuentaPasos.nsDibujo += ahoraNs() - t0, cuentaPasos.dibujados++;
}
#ifdef BIZNAGA_CON_ESCENA
// La escena 3D va aparte de drawBefore(), en una función que el juego registra.
// En un paso sin imagen no hay nada apuntado y lo que mande se tira: no se llama
// (BIZNAGA_ESCENA_VACIA=1 la llama igual). m3d::calcWorld() coloca los huesos
// después de mover; aquí solo se mide.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_ESCENA_DIR);
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_HUESOS_DIR);
extern "C" void DESVIO(BIZNAGA_ESCENA_DIR)(CpuContext* c) {
    static const bool vacia = opcion("BIZNAGA_ESCENA_VACIA", 0);
    if (imagenSobra && !vacia) return;
    const EnFase f(F_ESCENA);
    const long long t0 = ahoraNs();
    REAL(BIZNAGA_ESCENA_DIR)(c);
    (imagenSobra ? cuentaPasos.nsEscenaVacia : cuentaPasos.nsEscena) += ahoraNs() - t0;
}
extern "C" void DESVIO(BIZNAGA_HUESOS_DIR)(CpuContext* c) {
    const EnFase f(F_HUESOS);
    const long long t0 = ahoraNs();
    REAL(BIZNAGA_HUESOS_DIR)(c);
    cuentaPasos.nsHuesos += ahoraNs() - t0;
}
#endif
// fManager_c::mainLoop(): crea, mueve y apunta los actores. El juego tiene su
// propia bandera para no apuntarlos, y él nunca la enciende.
extern "C" void DESVIO(BIZNAGA_BUCLE_DIR)(CpuContext* c) {
    static Salto salto;
    constexpr u32 kDibujo = 1u << 4;  // PROC_FLAG_DRAW
    // Para el vigilante (perfil.cpp), que los lee por posición.
    static_assert(offsetof(CpuContext, lr) == 33 * 4 && offsetof(CpuContext, fpr) == 38 * 4 && sizeof(PPC_FPR) == 8);
    registrosJuego.store(reinterpret_cast<const u32*>(c), std::memory_order_relaxed);
    const long long t0 = ahoraNs();
    static long long anterior = 0;
    if (anterior) cuentaPasos.apuntarPaso(t0 - anterior);
    anterior = t0;
    u8* p = const_cast<u8*>(memoria.ver(BIZNAGA_PARO, 4));
    // El compilador pudo meter drawBefore() dentro de quien la llama, y entonces
    // no pasa por el desvío: dibujó una lista vacía en este mismo cuadro, que
    // acaba al empezar el paso siguiente. Aún se puede descartar aquí.
    if (imagenSobra) {
        static bool dicho = false;
        if (!dicho) dicho = true, registro("salto de dibujo: se descarta desde el bucle");
        descartarImagen();
    }
    const bool sobra = salto.decidir(double(t0) * 1e-6, saltoEncendido() && p);
    if (sobra) p[3] |= kDibujo;
    const EnFase f(sobra ? F_MOVER : F_APUNTAR);
    REAL(BIZNAGA_BUCLE_DIR)(c);
#ifdef BIZNAGA_CON_CORDURA
    static const bool cuerda = opcion("BIZNAGA_CORDURA", 1);
    if (cuerda) sanarLink(BIZNAGA_LINK);
#endif
    if (sobra) p[3] &= u8(~kDibujo), imagenSobra = true;
    (sobra ? cuentaPasos.nsSinLista : cuentaPasos.nsConLista) += ahoraNs() - t0;
    cuentaPasos.pasos++;
}
#endif

#ifdef BIZNAGA_CON_MATRIZ
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_MATRIZ_DIR);
// PSMTXConcat(a, b, ab)
extern "C" void DESVIO(BIZNAGA_MATRIZ_DIR)(CpuContext* c) {
    // g3d calcula muchas en la caché bloqueada (16 KiB en 0xE0000000), que no es
    // la memoria principal. Cualquier otro sitio, por la original.
    static const u8* const cerrada = GuestFlat::RawPointer(0xE0000000);
    auto ver = [](u32 dir) -> const u8* {
        if ((dir >> 28 & ~5u) == 8) return memoria.ver(dir, 48);
        return cerrada && dir - 0xE0000000u <= 0x4000 - 48 ? cerrada + (dir - 0xE0000000u) : nullptr;
    };
    const u8 *a = ver(c->gpr[3]), *b = ver(c->gpr[4]), *ab = ver(c->gpr[5]);
    if (a && b && ab) multiplicarMatrices(a, b, const_cast<u8*>(ab));
    else REAL(BIZNAGA_MATRIZ_DIR)(c);
}
#endif

// Llamadas por puntero (métodos virtuales): unas miles por paso. El runtime busca el
// destino en una tabla de cientos de KiB, casi siempre fuera de la caché. Aquí se
// recuerdan los últimos en 16 KiB por hilo, y aparte los que hay que envolver para
// conservar registros. Lo que el registro publica ya no cambia.
extern "C" __attribute__((weak)) void __real__Z17InvokeIndirectCpujP10CpuContext(u32, CpuContext*);
namespace {
struct Destino {
    u32 clave;  // dirección + 1: vacío no coincide con nada
    void (*entrada)(CpuContext*);
};
constexpr u32 kDestinos = 1024;
thread_local Destino destinos[kDestinos];
struct ConGuarda {
    u32 clave, mascara;
    void (*entrada)(CpuContext*);
    bool enteros;
};
constexpr u32 kConGuarda = 256;
thread_local ConGuarda conGuarda[kConGuarda];

#ifdef BIZNAGA_CON_CORDURA
// dSndSourceAnimSound_c::setFrame(cuadro): suena lo que toca hasta ese cuadro. Con
// un NaN el bucle no llega nunca y el juego se congela.
void (*sonidoOriginal)(CpuContext*);
bool cuadroMalo(CpuContext* c) {
    if (finito(c->fpr[1].d)) return false;
    static int dicho = 0;
    if (dicho < 6) dicho++, registro("[nan] sonido de animación con un cuadro que no es un número (fuente %08x): se omite", u32(c->gpr[3]));
    return true;
}
void sonidoAnim(CpuContext* c) {
    if (!cuadroMalo(c)) sonidoOriginal(c);
}
#endif
#ifdef BIZNAGA_CON_MAPA
// dLytMapMain_c::draw(): el terreno de este cuadro ya está copiado.
void (*mapaOriginal)(CpuContext*);
void mapaDibujo(CpuContext* c) {
    if (conMapa()) ponerMapa(BIZNAGA_MAPA, BIZNAGA_ETAPA);
    mapaOriginal(c);
}
#endif
// Los que tienen algo que hacer aquí antes de entrar no se saltan este camino.
constexpr bool desviado([[maybe_unused]] u32 dir) {
#ifdef BIZNAGA_CON_CORDURA
    if (dir == BIZNAGA_SONIDO) return true;
#endif
#ifdef BIZNAGA_CON_MAPA
    if (dir == BIZNAGA_DIBUJO) return true;
#endif
    return false;
}
__attribute__((noinline)) void llamarLento(u32 dir, CpuContext* c, Destino& d) {
    ConGuarda& g = conGuarda[(dir >> 2) * 2654435761u >> 24];
    if (g.clave == dir + 1 && TryGetCpuContext() == c) {
        // Lo mismo que TryDispatchRawCpuTarget, sin buscar en el registro.
        RecompMod::ScopedTranslatedExecutionAddress marca(dir);
        PpcNonvolatileGprGuard enteros(c, g.enteros);
        PpcNonvolatileFprGuard decimales(c, g.mascara);
        return g.entrada(c);
    }
    const RawDispatchRecord* r = TranslatedFunctionRegistry::FindRawByAddressPtr(dir);
    const bool vale = dir && r && r->entry && r->address == dir && !GuestRegion::Is<0x8023BD38u>(dir);
    if (vale && !r->preserveNonvolatileGprs && !r->nonvolatileFprWriteMask) d.clave = dir + 1, d.entrada = r->entry;
    else if (vale && !desviado(dir)) g = {dir + 1, r->nonvolatileFprWriteMask, r->entry, r->preserveNonvolatileGprs};
#ifdef BIZNAGA_CON_CORDURA
    if (dir == BIZNAGA_SONIDO) {
        if (d.clave == dir + 1) sonidoOriginal = r->entry, d.entrada = sonidoAnim;
        if (cuadroMalo(c)) return;
    }
#endif
#ifdef BIZNAGA_CON_MAPA
    if (dir == BIZNAGA_DIBUJO) {
        if (d.clave == dir + 1) mapaOriginal = r->entry, d.entrada = mapaDibujo;
        if (conMapa()) ponerMapa(BIZNAGA_MAPA, BIZNAGA_ETAPA);
    }
#endif
    __real__Z17InvokeIndirectCpujP10CpuContext(dir, c);
}
inline __attribute__((always_inline)) void llamar(u32 dir, CpuContext* c) {
    Destino& d = destinos[(dir >> 2) * 2654435761u >> 22];
    if (__builtin_expect(d.clave != dir + 1 || TryGetCpuContext() != c, 0)) return llamarLento(dir, c, d);
    RecompMod::ScopedTranslatedExecutionAddress marca(dir);
    d.entrada(c);
}
}  // namespace
extern "C" void __wrap__Z17InvokeIndirectCpujP10CpuContext(u32 dir, CpuContext* c) { llamar(dir, c); }

#ifdef BIZNAGA_CON_PUNTERO
// __ptmf_scall: llama a un puntero a método. r12 apunta a {ajuste, tabla, función}.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_PUNTERO_DIR);
extern "C" void DESVIO(BIZNAGA_PUNTERO_DIR)(CpuContext* c) {
    static const u8* const cero = GuestFlat::RawPointer(0);
    constexpr u32 kFinModulos = 0x82400000;
    // MEM1 (y los módulos, que el runtime pone justo encima) o MEM2, con caché.
    const auto sirve = [](u32 d) { return d - 0x80000000u < kFinModulos - 0x80000000u - 12 || d - 0x90000000u < 0x08000000u - 12; };
    const auto lee = [](u32 d) {
        u32 v;
        memcpy(&v, cero + d, 4);
        return __builtin_bswap32(v);
    };
    const u32 p = u32(c->gpr[12]);
    if (!cero || !sirve(p)) return REAL(BIZNAGA_PUNTERO_DIR)(c);
    const u32 ajuste = lee(p), tabla = lee(p + 4), este = u32(c->gpr[3]) + ajuste;
    u32 f = lee(p + 8);
    if (int32_t(tabla) >= 0) {
        const u32 dt = este + f;
        if (!sirve(dt)) return REAL(BIZNAGA_PUNTERO_DIR)(c);
        const u32 t = lee(dt) + tabla;
        if (!sirve(t)) return REAL(BIZNAGA_PUNTERO_DIR)(c);
        f = lee(t);
    }
    c->gpr[0] = ajuste, c->gpr[11] = tabla, c->gpr[3] = este, c->gpr[12] = f, c->ctr = f;
    llamar(f, c);
}
#endif
