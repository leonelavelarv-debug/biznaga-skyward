// Apagar efectos de pantalla completa del propio juego.
//
// EGG dibuja el desenfoque (DrawPathDOF) y el resplandor (DrawPathBloom) desde
// dos funciones virtuales, y el juego ya contempla que estén apagados. Biznaga
// cambia esas dos entradas de la tabla virtual, en la RAM de la Wii, por una
// función del juego que no hace nada. No toca código ni archivos, y se puede
// deshacer en cualquier cuadro.
#pragma once
#include "base.h"

namespace bz {
enum Efecto : u32 { EF_DOF = 1, EF_BLOOM = 2 };

// Lee las direcciones (efectos.txt, hecho en tu PC por plataforma/efectos.py).
void cargarEfectos(const char* ruta);
// Qué efectos apagar a partir del próximo cuadro (cualquier hilo).
void pedirSinEfectos(u32 cuales);
u32 sinEfectosPedidos();
// Efectos localizados en la RAM del juego.
u32 efectosDisponibles();
// Hilo del juego, entre cuadros: nunca a mitad de un efecto.
void aplicarEfectos(u64 cuadro);
void ponerDireccionesEfectos(const u32 dir[5]);  // pruebas
}  // namespace bz
