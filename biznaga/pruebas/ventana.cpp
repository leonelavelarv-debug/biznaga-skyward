// Extremo a extremo: un hilo hace de juego y el principal abre la ventana.
//   ventana [segundos]
#include <math.h>
#include <stdlib.h>
#include <unistd.h>

#include <thread>

#include "gxe.h"
#include "tuna_host.h"
#include "tuna_stats.h"
using namespace prueba;

int main(int argc, char** argv) {
    const int seg = argc > 1 ? atoi(argv[1]) : 6, carga = argc > 2 ? atoi(argv[2]) : 1;
    TunaHostConfig c{};
    c.width = 640, c.height = 480, c.vsync = 1, c.cacheDir = "/tmp/biznaga-prueba/cache";
    if (system("mkdir -p /tmp/biznaga-prueba")) return 1;
    if (!tuna_host_init(&c)) return printf("%s\n", tuna_host_error()), 1;
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0), tuna_gx_init();
    volatile int fin = 0;
    std::thread juego([&] {
        for (int i = 0; i < seg * 30; i++) {
            const float a = float(i) * .05f;
            base();
            persp(1, 1.4f, 1, 1000);
            bp(0x40, 1 | 3 << 1 | 1 << 4);
            for (int k = 0; k < 60 * carga; k++) {
                const float b = a + float(k) * .105f;
                matriz(0, {cosf(b), 0, sinf(b), 6 * cosf(b), 0, 1, 0, sinf(b * 3), -sinf(b), 0, cosf(b), -15 + 6 * sinf(b)});
                quad(-1, 1, 2, -2, u32(k * 4) << 24 | 0x80C0FF, 0);
            }
            // Dos mapas de luz en la franja: salen en el _luz.bmp de la captura.
            bp(0x40, 0), identidad(0), bp(0x43, 0), vista(0, 456, 608, 72), recorte(0, 456, 608, 72), orto(608, 72);
            for (int m = 0; m < 2; m++) quad(float(m * 32), 0, 32, 16, m ? 0x20FF20FF : 0xFF2020FF), copiaTex(m * 32, 456, 32, 32, 0x40000 + u32(m) * 0x1000, 6, true);
            bp(0x43, 1), vista(0, 0, 640, 456), recorte(0, 0, 640, 456);
            bp(0x40, 0), identidad(0), orto(640, 456);
            quad(20, 20, 200, 12, 0xFFC040FF);
            copiaXfb(true, 608, 456);  // como Skyward Sword
            tuna_gx_flush();
            while (port_tuna_renderer_lag() >= port_tuna_sync_lag()) usleep(1000);
            usleep(20000);
        }
        fin = 1;
    });
    const int r = tuna_host_run(&fin);
    juego.join();
    printf("salida %d, presentados %llu\n", r, (unsigned long long)tuna_host_presented_frames());
    BiznagaCuenta q;
    biznaga_cuenta(&q);
    printf("dibujos %u triángulos %u pases %u\n", q.dibujos, q.triangulos, q.pases);
    tuna_host_shutdown();
    return tuna_host_presented_frames() > 10 && q.dibujos == u32(60 * carga + 1) ? 0 : 1;
}
