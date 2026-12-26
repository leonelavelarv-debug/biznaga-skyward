// El hilo lector de la FIFO debe dar exactamente lo mismo que leer en el sitio.
//   prueba_hilo           repite todo con BIZNAGA_HILO_GX=0 y compara
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "contexto.h"
#include "gxe.h"
#include "../src/base.h"
#include "../src/cuadro.h"
#include "../src/pintor.h"
using namespace prueba;
using namespace bz;

static u64 correr(bool imagen) {
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0), tuna_gx_init();
    u64 h = 1;
    u32 s = 7;
    auto az = [&] { return s = s * 1664525u + 1013904223u; };
    for (int f = 0; f < 40; f++) {
        // Datos en memoria que cambian solo tras un flush, como en el juego.
        for (int i = 0; i < 64 * 64; i++) ram[0x100000 + size_t(i)] = u8(az() >> 24);
        for (int k = 0; k < 700; k++) {
            base(), orto(640, 456), identidad(0);
            matriz(0, {1, 0, 0, float(az() % 500), 0, 1, 0, float(az() % 400), 0, 0, 1, 0});
            bp(0x40, (k & 1) | 3 << 1 | 1 << 4);
            quad(0, 0, float(4 + az() % 90), float(4 + az() % 50), az() | 255);
            if (k % 97 == 0) tuna_gx_flush();
        }
        copiaXfb(true, 608, 456);
        tuna_gx_flush();
        std::shared_ptr<Cuadro> c;
        while (auto n = cola.tomar()) {
            c = n;
            h = huella(c->vtx.data(), c->vtx.size(), h);
            h = huella(c->idx.data(), c->idx.size() * 2, h);
            h = huella(c->ubo.data(), c->ubo.size(), h);
            h = h * 31 + c->dibujos.size() + c->ops.size() * 7;
        }
        (void)imagen;
    }
    return h;
}
int main(int argc, char** argv) {
    if (argc > 1) {
        const long long t = ahoraNs();
        const u64 h = correr(false);
        fprintf(stderr, "  %s hilo: %.1f ms por cuadro, %.1f parado en flush\n", getenv("BIZNAGA_HILO_GX")[0] == '1' ? "con" : "sin", double(ahoraNs() - t) / 40e6, double(esperaGx.load()) / 40e6);
        printf("%016llx\n", (unsigned long long)h);
        return 0;
    }
    char r[2][64] = {};
    for (int i = 0; i < 2; i++) {
        setenv("BIZNAGA_HILO_GX", i ? "1" : "0", 1);
        const std::string o = std::string(argv[0]) + " x";
        FILE* p = popen(o.c_str(), "r");
        if (!p || !fgets(r[i], sizeof r[i], p)) return puts("no corrió"), 1;
        if (pclose(p)) return puts("salió con error"), 1;
    }
    const bool ok = !strcmp(r[0], r[1]);
    printf("%s", ok ? "TODO BIEN\n" : "DISTINTO con el hilo\n");
    return !ok;
}
