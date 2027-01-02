// Funciones del juego hechas en nativo sin retraducirlo: el enlazador
// (--wrap) manda aquí las llamadas a la función traducida. Si algo no cuadra
// se llama a la original, que sigue dentro del ejecutable.
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include <unistd.h>

#include "guest_abi/cpu_context.h"
#include "guest_abi/dispatch.h"
#include "guest_flat_memory.h"

#include "alterno.h"
#include "camara.h"
#include "cordura.h"
#include "escena.h"
#include "giro.h"
#include "marcador.h"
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

// El sonido, a mitad de paso. En la Wii una interrupción cada 3 ms entrega un trozo de sonido y pide mezclar el
// siguiente. Aquí solo se atendía cuando el juego ya no tenía nada que hacer: unos once trozos de golpe por paso, y
// cada uno esperaba sentado a que otro hilo acabara de mezclar el anterior (de 2 a 6 ms por paso). Atendiéndolo
// mientras el juego trabaja, las dos cosas van a la vez. Se hace al entrar en funciones del juego que se llaman a
// menudo, que es donde cualquier otra función del motor podría cambiar de hilo.
void Audio_HLE_PollDeferred() __attribute__((weak));
bool OS_HLE_InterruptsEnabled() noexcept __attribute__((weak));
bool VI_HLE_IsAdvancingRetrace() __attribute__((weak));
extern "C" __attribute__((weak)) void SelectThread_801a9c08(CpuContext*);
extern "C" __attribute__((weak)) int32_t OS__DisableInterrupts_801a65ac();
extern "C" __attribute__((weak)) int32_t OS__RestoreInterrupts_801a65d4(int32_t);
static long long nsSonido = 0;  // solo el hilo del juego
static void atenderSonido(CpuContext* c) {
    static const bool quiere = opcion("BIZNAGA_SONIDO", 1) && Audio_HLE_PollDeferred && OS_HLE_InterruptsEnabled && VI_HLE_IsAdvancingRetrace &&
                               SelectThread_801a9c08 && OS__DisableInterrupts_801a65ac && OS__RestoreInterrupts_801a65d4;
    static long long ultima = 0;
    static bool dentro = false, dicho = false;
    if (!dicho) dicho = true, registro("sonido: se atiende %s", quiere ? "a mitad de paso" : opcion("BIZNAGA_SONIDO", 1) ? "como antes: falta una función del motor" : "como antes (BIZNAGA_SONIDO=0)");
    if (!quiere || dentro) return;
    const long long t0 = ahoraNs();
    if (t0 - ultima < 1500000) return;
    { static u32 n = 0, a = 0, b = 0; a += !OS_HLE_InterruptsEnabled(), b += VI_HLE_IsAdvancingRetrace(); if (++n % 50000 == 1) registro("sonido: %u intentos, %u sin interrupciones, %u en refresco", n, a, b); }
    if (!OS_HLE_InterruptsEnabled() || VI_HLE_IsAdvancingRetrace()) return;
    ultima = t0, dentro = true;
    const EnFase f(F_RESTO);
    const CpuContext guarda = *c;
    Audio_HLE_PollDeferred();
    // El hilo de sonido del juego tiene más prioridad: si hay algo para él, corre ahora. Su buzón es de cuatro avisos.
    const int32_t nivel = OS__DisableInterrupts_801a65ac();
    c->gpr[3] = 0;
    SelectThread_801a9c08(c);
    OS__RestoreInterrupts_801a65d4(nivel);
    *c = guarda;
    dentro = false;
    const long long ns = ahoraNs() - t0;
    nsSonido += ns;
    cuentaPasos.nsSonido.fetch_add(ns, std::memory_order_relaxed), cuentaPasos.sonidos.fetch_add(1, std::memory_order_relaxed);
}
#ifdef BIZNAGA_ACTOR_DIR
// dAcBase_c::preExecute(): una vez por actor y paso.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_ACTOR_DIR);
extern "C" void DESVIO(BIZNAGA_ACTOR_DIR)(CpuContext* c) {
    atenderSonido(c);
    REAL(BIZNAGA_ACTOR_DIR)(c);
}
#endif
#ifdef BIZNAGA_MODELO_DIR
// nw4r::g3d::DrawResMdlDirectly(): una vez por modelo dibujado.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_MODELO_DIR);
extern "C" void DESVIO(BIZNAGA_MODELO_DIR)(CpuContext* c) {
    atenderSonido(c);
    REAL(BIZNAGA_MODELO_DIR)(c);
}
#endif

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

// Los rótulos de los botones y la pantalla abierta, para el mando (marcador.h). Sin la
// dirección, el mando recibe nulo y no los usa.
#ifdef BIZNAGA_CONTROL_DIR
static BiznagaJuego juegoVisto{};
#ifdef BIZNAGA_ORDEN_DIR
static Escena escena;
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_AVANZA_DIR);
// Como si el actor hubiera terminado. Quien llamó sigue con lo suyo y sus registros.
static void avisarPor(CpuContext* c, u32 este) {
    if (!este) return;
    const CpuContext guarda = *c;
    c->gpr[3] = este;
    escena.acabo(este);
    REAL(BIZNAGA_AVANZA_DIR)(c);
    *c = guarda;
}
#endif
extern "C" const BiznagaJuego* BiznagaMirar() { return juegoVisto.serie ? &juegoVisto : nullptr; }
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_CONTROL_DIR);
extern "C" void DESVIO(BIZNAGA_CONTROL_DIR)(CpuContext* c) {
    mirarJuego([](u32 d, u32 n) { return memoria.ver(d, n); }, c->gpr[3], BIZNAGA_ROTULOS, BIZNAGA_ACCION, BIZNAGA_NORMAL, juegoVisto);
#ifdef BIZNAGA_ORDEN_DIR
    auto ver = [](u32 d, u32 n) { return memoria.ver(d, n); };
    static const bool automatico = opcion("BIZNAGA_ESCENA_AUTO", 1);
    escena.automatico = automatico;
    avisarPor(c, escena.callado(ver));
    juegoVisto.parada = escena.mira(ver, BIZNAGA_EVENTOS, BIZNAGA_LISTA_ACTORES, juegoVisto.pantalla == 1 && !juegoVisto.dialogo, stderr);
#endif
    REAL(BIZNAGA_CONTROL_DIR)(c);
}
#else
extern "C" const BiznagaJuego* BiznagaMirar() { return nullptr; }
#endif
#ifdef BIZNAGA_ORDEN_DIR
// ActorEventRelated::advanceNext() y getCurrentEventCommand(): quién acabó y quién falta.
extern "C" void DESVIO(BIZNAGA_AVANZA_DIR)(CpuContext* c) {
    escena.acabo(c->gpr[3]);
    REAL(BIZNAGA_AVANZA_DIR)(c);
}
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_ORDEN_DIR);
extern "C" void DESVIO(BIZNAGA_ORDEN_DIR)(CpuContext* c) {
    const u32 este = c->gpr[3];
    REAL(BIZNAGA_ORDEN_DIR)(c);
    if (escena.orden(este, c->gpr[3])) avisarPor(c, este);
}
#ifdef BIZNAGA_SUELTA_DIR
// Deja de mirar a quien miraba. A medio giro de una charla, no: nunca acabaría (giro.h).
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_SUELTA_DIR);
extern "C" void DESVIO(BIZNAGA_SUELTA_DIR)(CpuContext* c) {
    static const bool arreglo = opcion("BIZNAGA_GIRO", 1);
    const u32 este = c->gpr[3];
    if (arreglo && giroPendiente([](u32 d, u32 n) { return memoria.ver(d, n); }, este, BIZNAGA_EVENTOS)) {
        static int dichos = 0;
        if (dichos++ < 50) fprintf(stderr, "[escena] %08x gira sin ver a Link: sigue hasta acabar\n", este);
        return;
    }
    REAL(BIZNAGA_SUELTA_DIR)(c);
}
#endif
extern "C" void BiznagaSeguir() { escena.pide(stderr); }
#else
extern "C" void BiznagaSeguir() {}
#endif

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
#include "tuna_stats.h"
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_LISTA_DIR);
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_BUCLE_DIR);
static bool imagenSobra = false;  // solo el hilo del juego
static long long cpuHiloNs() {  // solo avanza mientras este hilo corre
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return t.tv_sec * 1000000000ll + t.tv_nsec;
}
static long long nsImagen = 0;    // lo que este paso lleva gastado en mandar su imagen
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
    atenderSonido(c);
    const EnFase f(F_HUD);
    const long long t0 = ahoraNs() - nsSonido;
    REAL(BIZNAGA_LISTA_DIR)(c);
    const long long ns = ahoraNs() - nsSonido - t0;
    nsImagen += ns;
    cuentaPasos.nsDibujo += ns, cuentaPasos.dibujados++;
}
#ifdef BIZNAGA_CON_ESCENA
// La escena 3D va aparte de drawBefore(), en una función que el juego registra.
// En un paso sin imagen no hay nada apuntado y lo que mande se tira: no se llama
// (BIZNAGA_ESCENA_VACIA=1 la llama igual). m3d::calcWorld() coloca los huesos
// después de mover; aquí solo se mide.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_ESCENA_DIR);
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_HUESOS_DIR);
static Alterno& alterno();
extern "C" void DESVIO(BIZNAGA_ESCENA_DIR)(CpuContext* c) {
    static const bool vacia = opcion("BIZNAGA_ESCENA_VACIA", 0);
    if (imagenSobra && !vacia) return;
    if (!imagenSobra) alterno().imagen++;
    atenderSonido(c);
    const EnFase f(F_ESCENA);
    const long long t0 = ahoraNs() - nsSonido;
    REAL(BIZNAGA_ESCENA_DIR)(c);
    const long long ns = ahoraNs() - nsSonido - t0;
    nsImagen += ns;
    (imagenSobra ? cuentaPasos.nsEscenaVacia : cuentaPasos.nsEscena) += ns;
}
// Las sombras y los mapas de luz, en imágenes alternas (alterno.h). Con BIZNAGA_CADA=1, en todas.
static Alterno& alterno() {
    static Alterno a = [] {
        Alterno x;
        x.cada = u32(std::max(1, std::min(6, opcion("BIZNAGA_CADA", 2))));
        return x;
    }();
    return a;
}
#ifdef BIZNAGA_SOMBRAS_DIR
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_SOMBRAS_DIR);
extern "C" void DESVIO(BIZNAGA_SOMBRAS_DIR)(CpuContext* c) {
    Alterno& a = alterno();
    a.perdidas = copiasPerdidas.load(std::memory_order_relaxed);
    a.sombras([](u32 d, u32 n) { return memoria.ver(d, n); }, c->gpr[3], imagenSobra, [&] { REAL(BIZNAGA_SOMBRAS_DIR)(c); });
    cuentaPasos.sombras.store(a.sombrasHechas), cuentaPasos.sombrasIguales.store(a.sombrasIguales);
}
#endif
#ifdef BIZNAGA_LUCES_DIR
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_LUCES_DIR);
#define LLAMA(dir) PEGA(func_, dir)
extern "C" __attribute__((weak)) Traducida LLAMA(BIZNAGA_ESTADO_DIR);  // EGG::StateGX::resetGXCache()
extern "C" void DESVIO(BIZNAGA_LUCES_DIR)(CpuContext* c) {
    Alterno& a = alterno();
    a.perdidas = copiasPerdidas.load(std::memory_order_relaxed);
    if (a.luces([](u32 d, u32 n) { return memoria.ver(d, n); }, c->gpr[3], imagenSobra)) REAL(BIZNAGA_LUCES_DIR)(c);
    else LLAMA(BIZNAGA_ESTADO_DIR)(c);  // lo que esa función deja puesto para la escena (color, alfa y tramado)
    cuentaPasos.luces.store(a.lucesHechas), cuentaPasos.lucesIguales.store(a.lucesIguales);
}
#endif
extern "C" void DESVIO(BIZNAGA_HUESOS_DIR)(CpuContext* c) {
    atenderSonido(c);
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
    const long long cpu = cpuHiloNs();
    static long long anterior = 0, cpuAntes = 0;
    long long parado = 0;
    if (anterior) {
        cuentaPasos.apuntarPaso(t0 - anterior);
        parado = std::max(0ll, (t0 - anterior) - (cpu - cpuAntes));
        cuentaPasos.nsParado += parado, cuentaPasos.conEspera += parado > 3000000;
    }
    anterior = t0, cpuAntes = cpu;
    u8* p = const_cast<u8*>(memoria.ver(BIZNAGA_PARO, 4));
    // El compilador pudo meter drawBefore() dentro de quien la llama, y entonces
    // no pasa por el desvío: dibujó una lista vacía en este mismo cuadro, que
    // acaba al empezar el paso siguiente. Aún se puede descartar aquí.
    if (imagenSobra) {
        static bool dicho = false;
        if (!dicho) dicho = true, registro("salto de dibujo: se descarta desde el bucle");
        descartarImagen();
    }
    const bool sobra = salto.decidir(double(t0) * 1e-6, saltoEncendido() && p, double(nsImagen) * 1e-6, port_tuna_renderer_lag(), double(parado) * 1e-6, port_tuna_renderer_free());
    cuentaPasos.porAtraso.store(salto.porAtraso), cuentaPasos.porCola.store(salto.porCola);
    nsImagen = 0;
    if (sobra) p[3] |= kDibujo;
    const long long sonido = nsSonido;
    const EnFase f(sobra ? F_MOVER : F_APUNTAR);
    REAL(BIZNAGA_BUCLE_DIR)(c);
#ifdef BIZNAGA_CON_CORDURA
    static const bool cuerda = opcion("BIZNAGA_CORDURA", 1);
    if (cuerda) sanarLink(BIZNAGA_LINK);
#endif
    if (sobra) p[3] &= u8(~kDibujo), imagenSobra = true;
    (sobra ? cuentaPasos.nsSinLista : cuentaPasos.nsConLista) += ahoraNs() - t0 - (nsSonido - sonido);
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

#ifdef BIZNAGA_CON_CAMARA
// dCameraGame_c::execute(): solo corre la de la cámara activa, una vez por paso. Las demás
// (eventos, mapa, ascensores) son otras clases y no pasan por aquí. Es virtual, pero la
// tabla de funciones también se enlaza a este desvío.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_CAMARA_DIR);
extern "C" __attribute__((weak)) void TunaSS_Camara(u32* estado, float* eje);  // ss_input.py
namespace {
struct JuegoReal {
    CpuContext* c;
    u8* ver(u32 dir, u32 n) const { return (dir >> 28 & ~1u) == 8 && !(dir & 3) ? const_cast<u8*>(memoria.ver(dir, n)) : nullptr; }
    static constexpr u32 kHueco = 0xA0, kA = 0x40, kB = 0x60, kC = 0x70;
    // Una función del juego con los argumentos en su pila. No deja rastro en los registros.
    template <class F> void llama(u32 dir, F&& prepara) {
        const u32 sp = c->gpr[1], nuevo = (sp - kHueco) & ~31u;
        u8* p = ver(nuevo, kHueco);
        if (!p) return;
        const CpuContext guarda = *c;
        for (int i = 0; i < 4; i++) p[i] = u8(sp >> (24 - 8 * i));
        c->gpr[1] = nuevo;
        prepara(p, nuevo);
        llamar(dir, c);
        const u32 r3 = c->gpr[3];
        *c = guarda;
        devuelto = r3;
    }
    u32 devuelto = 0;
    static void pon(u8* p, V3f v) { Camara::escribe(p, v.x), Camara::escribe(p + 4, v.y), Camara::escribe(p + 8, v.z); }
    static V3f saca(const u8* p) { return {Camara::lee(p), Camara::lee(p + 4), Camara::lee(p + 8)}; }
    bool cruza(V3f a, V3f b, V3f& donde) {
        const u8* q = nullptr;
        devuelto = 0;
        llama(BIZNAGA_CRUZA, [&](u8* p, u32 d) {
            pon(p + kA, a), pon(p + kB, b), pon(p + kC, b);
            c->gpr[3] = d + kA, c->gpr[4] = d + kB, c->gpr[5] = d + kC;
            q = p + kC;
        });
        if (!q || !(devuelto & 255)) return false;
        donde = saca(q);
        return true;
    }
    V3f aparta(V3f pos, V3f mira, float radio) {
        const u8* q = nullptr;
        llama(BIZNAGA_APARTA, [&](u8* p, u32 d) {
            pon(p + kA, pos), pon(p + kB, pos), pon(p + kC, mira);
            c->gpr[3] = d + kA, c->gpr[4] = d + kB, c->gpr[5] = d + kC, c->fpr[1].d = double(radio);
            q = p + kA;
        });
        return q ? saca(q) : pos;
    }
    void entrega(u32 este, const VistaJuego& v) {
        llama(BIZNAGA_PONVISTA, [&](u8* p, u32 d) {
            pon(p + kA, v.pos), pon(p + kA + 12, v.mira), Camara::escribe(p + kA + 24, v.campo), Camara::escribe(p + kA + 28, v.ladeo);
            c->gpr[3] = este, c->gpr[4] = d + kA;
        });
    }
};
}  // namespace
extern "C" void DESVIO(BIZNAGA_CAMARA_DIR)(CpuContext* c) {
    static Camara camara;
    static const bool activa = [] {
        if (!TunaSS_Camara || !opcion("BIZNAGA_CAMARA", 1)) return registro("[camara] libre: apagada"), false;
        const float vel = float(std::max(40, std::min(250, opcion("BIZNAGA_CAMARA_VEL", 100)))) * .01f;
        camara.o.aj.velGira *= vel, camara.o.aj.velSube *= vel;
        if (opcion("BIZNAGA_CAMARA_INVERTIR_X", 0)) camara.o.aj.invX = -1;
        if (opcion("BIZNAGA_CAMARA_INVERTIR_Y", 0)) camara.o.aj.invY = -1;
        return true;
    }();
    if (!activa) return REAL(BIZNAGA_CAMARA_DIR)(c);
    // El juego tiene trece manejadores y suma uno en el que ejecuta. Solo se interviene con el
    // de seguimiento (camHandler01): fijado, salas con cámara propia, cuerdas o primera persona
    // son otros, y se quedan como están.
    const u32 este = c->gpr[3];
    const u8* cuenta = memoria.ver(BIZNAGA_SIGUE + 0x24, 4);
    const u32 antes = cuenta ? be32(cuenta) : 0;
    REAL(BIZNAGA_CAMARA_DIR)(c);
    u32 e[3];
    float eje[2];
    TunaSS_Camara(e, eje);
    PedidoOrbita q;
    q.apie = e[0] & 1, q.gira = e[0] & 2, q.fija = e[0] & 4, q.pausa = e[0] & 8;
    q.epoca = e[1], q.x = eje[0], q.y = eje[1], q.ms = double(ahoraNs()) * 1e-6;
    JuegoReal j{c};
    camara.paso(j, este, q, cuenta && be32(cuenta) != antes);
}
#endif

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
