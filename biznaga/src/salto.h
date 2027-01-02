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
// `deuda` es lo que el juego va atrasado respecto a la pantalla. Dos cuidados, porque con una
// cuenta mal llevada salta una imagen de cada dos sin necesidad:
// - El reloj se mira al empezar la lógica, que en un paso con imagen llega después de mandarla:
//   se quita `dibujo`, o ese vaivén pasa por atraso.
// - El juego no recupera un refresco perdido: sigue a su ritmo desde ahí. Si el paso llegó a
//   tiempo y el hilo aún tuvo que esperar, ya no debe nada. Sin esto, tras una carga los pasos
//   normales (33,33 ms contra 33,37) devolvían la deuda a 1 ms por segundo: minuto y medio así.
// Un atraso mayor que un refresco (16,7 ms) se pierde: cámara lenta. Por eso el margen baja
// cuanto más cuesta un paso con imagen (`gasto`, medido sobre la marcha).
struct Salto {
    double deuda = 0, ultimo = -1, gasto = 33;
    double envio = 12;  // lo que suele tardar en mandar una imagen
    bool saltado = false, mando = false;
    u32 porAtraso = 0, porCola = 0;
    // Al empezar la lógica de un paso (ahora, en ms): ¿sobra su imagen? `dibujo`: lo que
    // este paso tardó en mandar la imagen anterior. `cola`: imágenes que esperan a la GPU.
    // `parado`: lo que el hilo durmió desde la vez anterior. `libre`: lo que le falta al hilo
    // de dibujo para acabar con todo lo que ya tiene.
    bool decidir(double ahora, bool activo, double dibujo = 0, int cola = 0, double parado = 0, double libre = 0) {
        constexpr double paso = 1000 / 29.97, espera = 3;
        const double inicio = ahora - dibujo, dt = ultimo < 0 ? paso : inicio - ultimo;
        ultimo = inicio;
        if (mando && dt < 100) gasto += (dt - parado - gasto) * .1;
        mando = dibujo > 0;
        if (mando && dibujo < 100) envio += (dibujo - envio) * .1;
        const double sobrecosto = gasto > paso ? gasto - paso : 0;
        const double margen = 11 - 2 * sobrecosto, umbral = margen > 6 ? 6 : margen;  // negativo: dos seguidas no caben
        if (dt > 400 || (dt < paso + 1 && parado > espera)) deuda = 0;
        else deuda += dt - paso, deuda = deuda < 0 ? 0 : deuda > 60 ? 60 : deuda;
        // Esta imagen se manda en el paso siguiente. Si aun la del otro llega antes de que el hilo
        // de dibujo quede libre, esta acabaría tirada: que no se haga. Con tres en la cola, el
        // runtime frena al juego.
        const bool atraso = deuda > umbral, llena = cola >= 3 || libre + dibujo > 2 * paso + envio;
        saltado = activo && !saltado && (atraso || llena);      // nunca dos seguidas
        if (saltado) (atraso ? porAtraso : porCola)++;
        return saltado;
    }
};
// Lo que hace el hilo del juego en cada paso, para el registro.
struct CuentaPasos {
    std::atomic<u32> pasos{0}, saltos{0}, dibujados{0};
    std::atomic<u32> porAtraso{0}, porCola{0}, conEspera{0};  // por qué se saltó; pasos que esperaron
    std::atomic<long long> nsParado{0};
    std::atomic<long long> nsConLista{0}, nsSinLista{0}, nsDibujo{0};
    // La escena 3D (con y sin nada que dibujar) y el cálculo de huesos.
    std::atomic<long long> nsEscena{0}, nsEscenaVacia{0}, nsHuesos{0};
    // Sombras y mapas de luz: rehechos y aprovechados (alterno.h).
    std::atomic<u32> sombras{0}, sombrasIguales{0}, luces{0}, lucesIguales{0};
    // El sonido atendido a mitad de paso (puente_ss.cpp).
    std::atomic<long long> nsSonido{0};
    std::atomic<u32> sonidos{0};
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
