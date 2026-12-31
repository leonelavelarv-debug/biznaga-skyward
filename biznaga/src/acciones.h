// Acciones manuales que antes colgaban de L3, R3 y TUNA_DEBUG. Ningún botón del mando las
// llama: esperan al menú de ajustes. Se piden desde cualquier hilo y las cumple el de dibujo.
// El salto de dibujo tiene la suya en salto.h (saltoCambiar). F11 y F12 siguen en el teclado.
#pragma once
namespace bz {
void accionCaptura();      // una foto de la siguiente imagen
void accionEscala();       // la resolución interna siguiente, a mano
void accionMarcarFallo();  // guarda el historial de BIZNAGA_GLITCH; apagado no hace nada
}  // namespace bz
