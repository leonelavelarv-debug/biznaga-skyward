// El hilo lector de la FIFO debe dar exactamente lo mismo que leer en el sitio.
//   prueba_hilo           repite todo con BIZNAGA_HILO_GX=0 y compara
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "contexto.h"
#include "gxe.h"
#include "../src/base.h"
#include "../src/cuadro.h"
#include "../src/lotes.h"
#include "../src/pintor.h"
using namespace prueba;
using namespace bz;

static u64 correr(bool imagen) {
    // Con la unión encendida y los shaders de lote dados por listos.
    unirActivo = true;
    u64 unidos = 0;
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
            bp(0x40, (k / 20 & 1) | 3 << 1 | 1 << 4);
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
            h = h * 31 + c->dibujos.size() + c->ops.size() * 7 + c->unidos * 13;
            unidos += c->unidos;
        }
        std::lock_guard<std::mutex> l(lotes.c);
        for (auto& e : lotes.estado) e.second = Lotes::LISTO;
        lotes.pedidos.clear();
        (void)imagen;
    }
    if (!unidos) fputs("  MAL no unió nada\n", stderr), exit(1);
    return h;
}
// Con un reloj que avanza 1000 ns por dibujo grabado, el tiempo de cada cuadro
// tiene que ser exactamente el de sus dibujos.
static int medicion() {
    int mal = 0;
    auto ver = [&](bool ok, const char* q, long long a, long long b) {
        if (!ok) mal++, printf("  MAL %s: %lld en vez de %lld\n", q, a, b);
    };
    const bool conHilo = getenv("BIZNAGA_HILO_GX")[0] == '1';
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0), tuna_gx_init();
    relojGx = [] { return (long long)(dibujosGrabados()) * 1000; };
    base(), copiaXfb(true, 608, 456), tuna_gx_flush();
    while (cola.tomar()) {}
    const int cuantos[4] = {1800, 1, 2000, 1};
    u32 destino = 0x200000;
    for (int cada : {1, 4, 3}) {          // cuadros por entrega
        for (int trozo : {0, 97, 700}) {  // vaciar también a mitad de cuadro
            long long enJuego = 0, total = 0;
            for (int f = 0; f < 12; f += cada) {
                for (int i = 0; i < cada; i++) {
                    for (int k = 0; k < cuantos[(f + i) % 4]; k++) {
                        matriz(0, {1, 0, 0, float(k % 500), 0, 1, 0, float(k % 400), 0, 0, 1, 0});
                        quad(0, 0, 8, 8, 0xFFFFFFFF);
                        if (trozo && k % trozo == trozo - 1) tuna_gx_flush();
                    }
                    // Una copia propia, para que la cola no se salte el cuadro.
                    copiaTex(0, 0, 32, 32, destino += 0x1000, 6, false);
                    copiaXfb(true, 608, 456);
                }
                tuna_gx_flush();
                for (int i = 0; i < cada; i++) {
                    auto c = cola.tomar();
                    if (!c) return puts("  MAL falta un cuadro"), 1;
                    const long long n = cuantos[(f + i) % 4];
                    ver((long long)c->dibujos.size() == n, "dibujos", (long long)c->dibujos.size(), n);
                    ver(c->nsGx == n * 1000, "tiempo del cuadro", c->nsGx, n * 1000);
                    ver(conHilo ? c->nsGxJuego <= c->nsGx : c->nsGxJuego == c->nsGx, "parte del juego", c->nsGxJuego, c->nsGx);
                    enJuego += c->nsGxJuego, total += c->nsGx;
                }
            }
            (void)enJuego, (void)total;
        }
    }
    // Un cuadro descartado no ensucia al siguiente.
    gxDescartado = 0;
    descartarCuadro();
    for (int n : {300, 2}) {
        for (int k = 0; k < n; k++) matriz(0, {1, 0, 0, float(k), 0, 1, 0, 0, 0, 0, 1, 0}), quad(0, 0, 8, 8, 0xFFFFFFFF);
        copiaXfb(true, 608, 456), tuna_gx_flush();
    }
    auto c = cola.tomar();
    ver(c && c->nsGx == 2000, "tras un descarte", c ? c->nsGx : -1, 2000);
    ver(gxDescartado == 300000, "descartado", gxDescartado, 300000);
    return mal != 0;
}
int main(int argc, char** argv) {
    if (argc > 1 && argv[1][0] == 'm') return medicion();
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
    for (int i = 0; i < 2; i++) {
        setenv("BIZNAGA_HILO_GX", i ? "1" : "0", 1);
        if (system((std::string(argv[0]) + " m").c_str())) return printf("MAL la medición con el hilo %s\n", i ? "encendido" : "apagado"), 1;
    }
    const bool ok = !strcmp(r[0], r[1]);
    printf("%s", ok ? "TODO BIEN\n" : "DISTINTO con el hilo\n");
    return !ok;
}
