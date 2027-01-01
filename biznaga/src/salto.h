// Salto de dibujo: cuando la consola no llega, el juego hace dos pasos de
// lógica por cada imagen en vez de uno, y va menos a cámara lenta.
//
// Un paso de Skyward Sword: dibuja la lista del paso anterior, borra la lista,
// mueve el juego y apunta la lista nueva. Saltar una imagen es no apuntar en un
// paso y no dibujar en el siguiente; lo demás corre igual.
#pragma once
#include <atomic>

#include "gx.h"

namespace bz {
// Decide con el reloj. Aparte del runtime para poder probarlo.
//
// `deuda` es lo atrasado que va el juego de verdad: los pasos cortos la devuelven. Antes se
// miraba al empezar la lógica, que en un paso con imagen llega después de dibujarla, y se
// olvidaba solo la mitad: ese vaivén (45 y 21 ms) pasaba por atraso, y una vez que saltaba
// una imagen ya saltaba una de cada dos para siempre. Por eso se quita `dibujo`.
struct Salto {
    double deuda = 0, ultimo = -1;
    bool saltado = false;
    // Al empezar la lógica de un paso (ahora, en ms): ¿sobra su imagen? `dibujo`: lo que
    // este paso tardó en mandar la imagen anterior. `cola`: imágenes que esperan a la GPU.
    bool decidir(double ahora, bool activo, double dibujo = 0, int cola = 0) {
        constexpr double paso = 1000 / 29.97, umbral = 12;
        const double inicio = ahora - dibujo, dt = ultimo < 0 ? paso : inicio - ultimo;
        ultimo = inicio;
        // Una carga no es lentitud: no se recupera.
        deuda = dt > 400 ? 0 : deuda + dt - paso;
        deuda = deuda < 0 ? 0 : deuda > 120 ? 120 : deuda;
        // Nunca dos seguidas. Con tres en la cola el runtime frena al juego un retrazo entero.
        saltado = activo && !saltado && (deuda > umbral || cola >= 3);
        return saltado;
    }
};
// Lo que hace el hilo del juego en cada paso, para el registro.
struct CuentaPasos {
    std::atomic<u32> pasos{0}, saltos{0}, dibujados{0};
    std::atomic<long long> nsConLista{0}, nsSinLista{0}, nsDibujo{0};
    // La escena 3D (con y sin nada que dibujar) y el cálculo de huesos.
    std::atomic<long long> nsEscena{0}, nsEscenaVacia{0}, nsHuesos{0};
    // Tiempo entero de un paso al siguiente, en cajones de 2 ms.
    std::atomic<u32> entre[128] = {};
    void apuntarPaso(long long ns) { entre[ns < 0 ? 0 : ns >= 254000000 ? 127 : ns / 2000000]++; }
    // El 95 % de los pasos tardó menos que esto (ms). Vacía los cajones.
    double p95Pasos() {
        u32 v[128], total = 0, van = 0;
        for (int i = 0; i < 128; i++) total += v[i] = entre[i].exchange(0);
        if (!total) return 0;
        for (int i = 0; i < 128; i++)
            if ((van += v[i]) * 20 >= total * 19) return (i + 1) * 2;
        return 256;
    }
};
extern CuentaPasos cuentaPasos;
extern std::atomic<int> saltoActivo;  // -1: aún sin leer BIZNAGA_SALTO
bool saltoEncendido();
void saltoCambiar();
}  // namespace bz
