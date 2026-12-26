// Funciones del juego hechas en nativo sin retraducirlo: el enlazador
// (--wrap) manda aquí las llamadas a la función traducida. Si algo no cuadra
// se llama a la original, que sigue dentro del ejecutable.
#include "guest_abi/cpu_context.h"

#include "gx.h"
#include "texturas.h"
#include "thp.h"

using namespace bz;

#ifndef BIZNAGA_THP_DIR
#define BIZNAGA_THP_DIR 00000000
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
