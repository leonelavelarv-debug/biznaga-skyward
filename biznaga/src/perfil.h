// Muestreo de la CPU del hilo del juego (BIZNAGA_PERFIL=0 lo apaga): qué funciones se
// llevan el tiempo. Los nombres salen de simbolos.txt, junto al ejecutable.
#pragma once
#include <signal.h>

#include <atomic>

#include "base.h"
namespace bz {
inline std::atomic<int> hiloJuego{0};  // su número de hilo
// En qué anda el juego (lo pone puente_ss.cpp): cada muestra se anota en su parte.
enum Fase { F_RESTO, F_MOVER, F_APUNTAR, F_ESCENA, F_HUD, F_HUESOS, kFases };
inline volatile sig_atomic_t faseJuego = F_RESTO;
struct EnFase {
    sig_atomic_t antes = faseJuego;
    explicit EnFase(Fase f) { faseJuego = f; }
    ~EnFase() { faseJuego = antes; }
};
void perfilHiloJuego();               // la llama el hilo del juego en cada cuadro
void perfilInforme(double segundos);  // vuelca lo acumulado al registro
// Vigilante: si el juego deja de dar imágenes, dice dónde está parado. Lo llama el hilo de dibujo.
void perfilMarca();                    // desde aquí cuentan las muestras del atasco
void perfilAtasco(double segundos);    // vuelca pila, registros e hilos ([atasco])
inline std::atomic<const u32*> registrosJuego{nullptr};  // CpuContext del bucle (lo pone puente_ss.cpp)
}  // namespace bz
