// La pantalla del mapa (Start). El juego dibuja el terreno, lo copia a una textura y la
// pone en el recuadro P_map_00. Si ese último paso no ocurre queda la textura de relleno
// de 16x16 y el mapa sale en blanco. Aquí se comprueba y se pone la que toca.
#pragma once
#include <atomic>

#include "base.h"
namespace bz {
// Última copia de pantalla casi entera en RGB5A3 (la que usa el mapa) y en qué cuadro fue.
struct CopiaMapa {
    std::atomic<u32> dir{0}, medidas{0};  // dirección física; ancho << 16 | alto
    std::atomic<u64> cuadro{0};
};
inline CopiaMapa copiaMapa;
u64 cuadroEnGrabacion();  // grabador.cpp
// Cuántas veces pidió el juego la textura del terreno y cuántas no la había.
inline std::atomic<u32> mapaPedidas{0}, mapaVacias{0};
enum : int { MAPA_NADA, MAPA_BIEN, MAPA_PUESTA, MAPA_PUESTA_COPIA, MAPA_SIN_TEXTURA, MAPA_RARO };
// `punteroMapa`: dónde guarda el juego la dirección de dLytMap_c; `punteroEtapa`, la de dStage_c.
int ponerMapa(u32 punteroMapa, u32 punteroEtapa);
}  // namespace bz
