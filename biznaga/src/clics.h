// L3 y R3 en el hilo de la ventana. Juntos cambian el salto de dibujo; R3 solo puede ser
// la marca del diagnóstico de fallos (glitch.h). Aparte de SDL para poder probarlo.
#pragma once
#include "base.h"

namespace bz {
constexpr u32 kClicMs = 120;  // la misma ventana que kClickMs en ss_natural.inc
struct Clics {
    bool ventana = false;  // dolphin: solo cuentan juntos si llegan en 120 ms
    bool marcas = false;   // R3 solo pide una marca
    enum : int { NADA = 0, SALTO = 1, MARCA = 2, CONFIRMA = 4, CANCELA = 8 };
    bool l3 = false, r3 = false, pend = false;
    u32 tL = 0, tR = 0;
    // Una pulsación o una suelta, con su reloj. La marca sale al pulsar R3, para que el
    // historial quede fijado en ese momento, y después se confirma o se retira.
    int boton(bool esL3, bool baja, u32 ms) {
        int q = NADA;
        if (esL3) l3 = baja, tL = ms;
        else {
            r3 = baja, tR = ms;
            if (baja && marcas && !pend && !l3Estorba(ms)) pend = true, q |= MARCA;
        }
        if (l3 && r3) {
            const bool junto = !ventana || (tL > tR ? tL - tR : tR - tL) < kClicMs;
            if (junto) {
                q |= SALTO;
                if (pend) pend = false, q |= CANCELA;
            }
            l3 = r3 = false;
        }
        return q;
    }
    // En cada vuelta: 120 ms después de lo último que hizo R3 ya no puede ser la combinación.
    // Sin ventana, L3 puede llegar mientras R3 siga abajo: se espera a que lo suelten.
    int reloj(u32 ms) {
        if (!pend || ms - tR < kClicMs || (!ventana && r3)) return NADA;
        pend = false;
        return CONFIRMA;
    }
private:
    bool l3Estorba(u32 ms) const { return l3 && (!ventana || ms - tL < kClicMs); }
};
}  // namespace bz
