// Muestreo de la CPU del hilo del juego (BIZNAGA_PERFIL=1): qué funciones se
// llevan el tiempo. Los nombres salen de simbolos.txt, junto al ejecutable.
#pragma once
#include "base.h"
namespace bz {
void perfilHiloJuego();               // la llama el hilo del juego en cada cuadro
void perfilInforme(double segundos);  // vuelca lo acumulado al registro
}  // namespace bz
