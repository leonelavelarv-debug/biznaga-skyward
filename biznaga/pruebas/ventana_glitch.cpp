// El diagnóstico de fallos con la ventana de verdad (anfitrion.cpp): opciones, que L3 y R3 ya
// no hacen nada, las acciones sin botón, F11, F12, fotos y salida. Un hilo hace de juego. Lo usa scripts/probar_glitch.sh.
//   ventana_glitch <carpeta> <guion>    guion: letras, una cada 30 cuadros
//     r R3 suelto   l L3 suelto   j k L3 y R3 a la vez, en los dos órdenes, a 0, 80, 119,
//     120 y 200 ms   F F11   f F12   . nada
//     s salto, e escala, m marca y c foto por su acción
//     x F12 y a los siete cuadros F11   D el cuadro 15 de ese tramo sale roto
//     Q salir enseguida   S F11 y salir a los tres cuadros
#include <SDL.h>
#include <math.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

#include <string>
#include <thread>

#include "gxe.h"
#include "acciones.h"
#include "salto.h"
#include "tuna_host.h"
#include "tuna_stats.h"
using namespace prueba;

static std::atomic<int> l3{0}, r3{0};
static void boton(int b, bool baja) {
    (b == SDL_CONTROLLER_BUTTON_LEFTSTICK ? l3 : r3) = baja;
    SDL_Event e{};
    e.type = baja ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    e.cbutton.button = u8(b);
    SDL_PushEvent(&e);
}
static void tecla(SDL_Keycode k) {
    SDL_Event e{};
    e.type = SDL_KEYDOWN, e.key.keysym.sym = k;
    SDL_PushEvent(&e);
}
int main(int n, char** a) {
    if (n < 3) return 2;
    const std::string dir = a[1], guion = a[2], cache = dir + "/cache";
    mkdir(dir.c_str(), 0755);
    TunaHostConfig c{};
    c.width = 640, c.height = 480, c.vsync = 0, c.cacheDir = cache.c_str();
    if (!tuna_host_init(&c)) return printf("%s\n", tuna_host_error()), 77;
    // Lo mismo que hace hle/input/pad.cpp en cada vuelta.
    tuna_host_set_input_callback([](void*) { tuna_host_debug_buttons(l3, r3); }, nullptr);
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0), tuna_gx_init();
    volatile int fin = 0;
    std::atomic<long long> pedido{0};
    std::thread([&] {
        constexpr int L = SDL_CONTROLLER_BUTTON_LEFTSTICK, R = SDL_CONTROLLER_BUTTON_RIGHTSTICK;
        for (int i = 0; i < int(guion.size()) * 30; i++) {
            const char q = guion[size_t(i / 30)];
            const int k = i % 30;
            if ((q == 'r' || q == 'l') && k == 5) boton(q == 'r' ? R : L, true);
            if ((q == 'r' || q == 'l') && k == 7) boton(q == 'r' ? R : L, false);
            if ((q == 'j' || q == 'k') && k == 5)
                for (int hueco : {0, 80, 119, 120, 200}) {
                    boton(q == 'j' ? L : R, true), usleep(useconds_t(hueco) * 1000), boton(q == 'j' ? R : L, true);
                    usleep(30000), boton(L, false), boton(R, false), usleep(30000);
                }
            if (q == 's' && k == 5) saltoCambiar();
            if (q == 'e' && k == 5) accionEscala();
            if (q == 'm' && k == 5) accionMarcarFallo();
            if (q == 'c' && k == 5) accionCaptura();
            if (q == 'F' && k == 5) tecla(SDLK_F11);
            if ((q == 'f' || q == 'x') && k == 5) tecla(SDLK_F12);
            if (q == 'x' && k == 12) tecla(SDLK_F11);
            if (q == 'S' && k == 5) tecla(SDLK_F11);
            if ((q == 'Q' && k == 0) || (q == 'S' && k == 8)) {
                pedido = ahoraNs();
                SDL_Event e{};
                e.type = SDL_QUIT;
                SDL_PushEvent(&e);
            }
            cuentaPasos.pasos++, cuentaPasos.saltos += i % 3 == 0;
            base();
            persp(1, 1.4f, 1, 1000), bp(0x40, 1 | 3 << 1 | 1 << 4);
            for (int m = 0; m < 40; m++) {
                const float b = float(i) * .02f + float(m) * .157f;
                matriz(0, {1, 0, 0, 7 * cosf(b), 0, 1, 0, 4 * sinf(b), 0, 0, 1, -16});
                quad(-1, 1, 2, -2, u32(40 + m * 5) << 24 | 0x80C0FF, 0);
            }
            bp(0x40, 0), identidad(0), orto(640, 456);
            quad(20, 20, 200, 12, 0xFFC040FF);
            if (q == 'D' && k == 15) quad(250, 180, 140, 100, 0xFF00FFFF);
            copiaXfb(true, 608, 456);
            tuna_gx_flush();
            while (port_tuna_renderer_lag() >= 2) usleep(500);
            usleep(12000);
        }
        fin = 1;
    }).detach();
    const int r = tuna_host_run(&fin);
    printf("sale %d, presentados %llu", r, static_cast<unsigned long long>(tuna_host_presented_frames()));
    if (pedido) printf(", cerrar tardó %.2f s", double(ahoraNs() - pedido) * 1e-9);
    puts("");
    fflush(nullptr);
    _exit(0);
}
