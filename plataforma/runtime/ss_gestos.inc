#ifndef SS_GESTOS
#define SS_GESTOS   // va en los dos archivos del runtime: pad.cpp y tuna_ss_*.cpp
// Lo que la cola añade a los botones. El resto del campo son las teclas (0x7fff).
constexpr uint32_t kSSTeclas = 0x7fff;
constexpr uint32_t kSSReset = 1u << 31;    // primera muestra tras perder el foco o el mando
constexpr uint32_t kSSCentro = 1u << 15;   // el stick derecho pasó por el centro
constexpr uint32_t kSSCorte = 1u << 16, kSSGiroH = 2u << 16, kSSGiroV = 3u << 16, kSSGesto = 3u << 16;
constexpr int kSSDir = 18;                 // tres bits: 0 derecha, 2 arriba, 4 izquierda, 6 abajo
#endif
