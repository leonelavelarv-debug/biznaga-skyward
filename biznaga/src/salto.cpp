#include "salto.h"

#include "texturas.h"

namespace bz {
CuentaPasos cuentaPasos;
std::atomic<int> saltoActivo{-1};
bool saltoEncendido() {
    int v = saltoActivo.load(std::memory_order_relaxed);
    if (v < 0) saltoActivo.store(v = opcion("BIZNAGA_SALTO", 1) != 0);
    return v;
}
void saltoCambiar() {
    const int v = !saltoEncendido();
    saltoActivo.store(v);
    registro("salto de dibujo: %s", v ? "encendido" : "apagado");
}
}  // namespace bz
