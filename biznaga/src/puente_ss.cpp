// Funciones del juego hechas en nativo sin retraducirlo: el enlazador
// (--wrap) manda aquí las llamadas a la función traducida. Si algo no cuadra
// se llama a la original, que sigue dentro del ejecutable.
#include "guest_abi/cpu_context.h"
#include "guest_flat_memory.h"

#include "gx.h"
#include "matrices.h"
#include "salto.h"
#include "texturas.h"
#include "thp.h"

using namespace bz;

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
    const long long t0 = ahoraNs();
    REAL(BIZNAGA_LISTA_DIR)(c);
    cuentaPasos.nsDibujo += ahoraNs() - t0, cuentaPasos.dibujados++;
}
#ifdef BIZNAGA_CON_ESCENA
// Solo miden: la escena 3D va aparte de drawBefore(), en una función que el juego
// registra, y m3d::calcWorld() coloca los huesos después de mover.
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_ESCENA_DIR);
extern "C" __attribute__((weak)) Traducida REAL(BIZNAGA_HUESOS_DIR);
extern "C" void DESVIO(BIZNAGA_ESCENA_DIR)(CpuContext* c) {
    const long long t0 = ahoraNs();
    REAL(BIZNAGA_ESCENA_DIR)(c);
    (imagenSobra ? cuentaPasos.nsEscenaVacia : cuentaPasos.nsEscena) += ahoraNs() - t0;
}
extern "C" void DESVIO(BIZNAGA_HUESOS_DIR)(CpuContext* c) {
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
    const long long t0 = ahoraNs();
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
    REAL(BIZNAGA_BUCLE_DIR)(c);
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
