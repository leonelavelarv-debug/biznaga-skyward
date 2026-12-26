// Muestreo de la CPU del hilo del juego (BIZNAGA_PERFIL=0 lo apaga): qué funciones se
// llevan el tiempo. Los nombres salen de simbolos.txt, junto al ejecutable.
#pragma once
#include <atomic>

#include "base.h"
namespace bz {
inline std::atomic<int> hiloJuego{0};  // su número de hilo
void perfilHiloJuego();               // la llama el hilo del juego en cada cuadro
void perfilInforme(double segundos);  // vuelca lo acumulado al registro
}  // namespace bz
