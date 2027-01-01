// Unir dibujos seguidos que solo cambian de matriz y de color (docs/DIBUJO.md).
//
// La hierba, las partículas o el minimapa son cientos de dibujos iguales, y mandarlos uno a
// uno le cuesta a la CPU más que dibujarlos. Aquí se juntan en uno: las constantes de cada
// cual van en una ranura de un bloque común y el vértice dice cuál es la suya. El orden, las
// cuentas y el resultado son los mismos.
#pragma once
#include <mutex>

#include "cuadro.h"

namespace bz {
constexpr u32 kBytesLote = 16384;  // lo que toda GPU de GLES 3 admite en un bloque
extern std::atomic<bool> unirActivo;

// Qué shaders de lote están listos. El hilo que interpreta pregunta y el de dibujo los compila:
// hasta que uno está, sus dibujos van sueltos y no falta nada en pantalla.
struct Lotes {
    enum Estado : u8 { PEDIDO = 1, LISTO, FALLO };
    std::mutex c;
    std::unordered_map<u64, u8> estado;
    std::vector<ClaveTev> pedidos;
    bool listo(const ClaveTev& k);       // y si no se conocía, lo pide
    void olvidar();
};
extern Lotes lotes;

// Hilo que interpreta, con el cuadro ya completo.
void unirDibujos(Cuadro& c);
}  // namespace bz
