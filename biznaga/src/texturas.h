// Texturas de la Wii -> formatos que la Mali lee sin convertir.
#pragma once
#include <memory>
#include <mutex>
#include <unordered_map>

#include "cuadro.h"

namespace bz {
struct TexPedida {
    u32 dir = 0, ancho = 0, alto = 0, fmt = 0, niveles = 1;
    const u8* paleta = nullptr;
    u32 paletaMax = 0, paletaFmt = 0;
};
// Bytes de una textura GX (un nivel), con sus bloques completos.
u32 bytesTextura(u32 fmt, u32 w, u32 h);
// Decodifica todos los niveles. `src` tiene al menos `bytes`.
bool decodificarTextura(Imagen& img, const TexPedida& p, const u8* src, u32 bytes);

class Texturas {
public:
    std::shared_ptr<Imagen> buscar(const TexPedida& p, u64 cuadro);
    void podar(u64 cuadro);
    // Alguien reescribió la textura que empieza en `dir`: no fiarse del muestreo.
    void anotarEscritura(u32 dir);
private:
    struct Entrada {
        std::shared_ptr<Imagen> img;
        u64 hTrozo[16] = {}, hMuestra = 0, hPaleta = 0;
        u32 bytes = 0, turno = 0;
        u64 revisada = 0, usada = 0;
        u32 escritura = 0;
    };
    std::unordered_map<u64, Entrada> mapa;
    std::unordered_map<u32, u32> escrituras;  // dirección física -> versión
    u32 version = 0;
    std::mutex cerrojo;  // de `escrituras`: avisa el hilo del juego
};
Texturas& texturas();
}  // namespace bz
