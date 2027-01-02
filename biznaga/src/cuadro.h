// Un cuadro grabado: lo que el hilo del juego entrega al hilo que dibuja.
// Ya viene resuelto (geometría decodificada, constantes en bloques UBO,
// estado GL empacado): dibujar no vuelve a mirar registros GX.
#pragma once
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "base.h"
#include "tev.h"

namespace bz {

// ------------------------------------------------------------- vértices --
// Todos los vértices empiezan con la posición de 4 componentes: xyz y, en w,
// la ranura de su matriz. Enteros de 16 bits cuando el juego los da así.
enum FormatoPos : u8 { P_FLOAT, P_S16, P_U16 };
enum FormatoUv : u8 { UV_NADA, UV_FLOAT, UV_S16, UV_U16 };
struct FormatoVtx {
    u8 pos = P_FLOAT;
    u8 nrm = 0;      // 1 normal, 3 normal + binormal + tangente
    u8 clr = 0;      // bit 0 color 0, bit 1 color 1
    u8 tmi = 0;      // índices de matriz de textura por vértice
    u8 uv[8] = {};
    u64 clave() const {
        u64 k = u64(pos) | u64(nrm) << 2 | u64(clr) << 4 | u64(tmi) << 6;
        for (int i = 0; i < 8; i++) k |= u64(uv[i]) << (8 + 2 * i);
        return k;
    }
    u32 tam() const {
        u32 t = pos == P_FLOAT ? 16 : 8;
        t += nrm * 4 + (clr & 1) * 4 + (clr >> 1) * 4 + tmi * 8;
        for (u8 u : uv) t += u == UV_FLOAT ? 8 : u ? 4 : 0;
        return t;
    }
};

// Geometría que se repite entre cuadros: se decodifica y se sube una vez.
struct Malla {
    FormatoVtx fmt;
    std::vector<u8> vtx;
    std::vector<u16> idx;
    u32 numVtx = 0, numIdx = 0;
    // Las pequeñas guardan su copia en memoria para poder unirlas con otras (lotes.h). Nadie la
    // toca después de crearla: la leen dos hilos.
    static constexpr u32 kChica = 128;
    // Hilo de dibujo
    u32 vbo = 0, ibo = 0;
    // Diagnóstico (glitch.h): de qué contenido salió, y si trae un vértice no finito.
    u64 ident = 0;
    bool revisada = false;
    u32 malVertice = 0, malValor = 0;  // vértice + 1
    ~Malla();
};

// ------------------------------------------------------------- texturas --
enum FormatoImg : u8 { I_R8, I_RG8, I_565, I_5551, I_RGBA8 };
inline u32 bytesPorTexel(FormatoImg f) { return f == I_R8 ? 1 : f == I_RGBA8 ? 4 : 2; }
struct Imagen {
    u32 ancho = 0, alto = 0, niveles = 1;
    FormatoImg fmt = I_RGBA8;
    std::vector<u8> px;  // todos los niveles; se libera al subir
    u32 tex = 0;         // hilo de dibujo
    u64 ident = 0;       // diagnóstico: de qué contenido salió
    ~Imagen();
};
void borrarLuego(u32 tex, u32 bufA, u32 bufB);

struct RefTex {
    std::shared_ptr<Imagen> img;  // o bien
    u32 copia = 0;                // dirección >> 5 de una copia del EFB
    u32 muestreo = 0;             // envolturas y filtros (ver gles.cpp)
};

// ------------------------------------------------------------ operaciones --
struct EstadoGl {
    u8 mezcla = 0, src = 0, dst = 0, resta = 0;  // factores GX
    u8 logica = 0;                               // 1: OR sobre RGB8
    u8 mascara = 0;                              // 1 color, 2 alfa
    u8 zPrueba = 0, zFunc = 0, zEscribe = 0;
    u8 cara = 0;                                 // 0 todas, 1 sin traseras, 2 sin delanteras, 3 ninguna
    u8 dstAlfa = 0, dstAlfaValor = 0;
    u8 pf = 0;                                   // formato del EFB (0 RGB8, 1 RGBA6, 2 RGB565)
    u8 relleno[3] = {};
    bool operator==(const EstadoGl& o) const { return !memcmp(this, &o, sizeof *this); }
};

struct Dibujo {
    u32 clave = 0;                    // índice en Cuadro::claves
    std::shared_ptr<Malla> malla;     // o geometría suelta en Cuadro::vtx/idx
    u64 vfmt = 0;
    u32 vtxByte = 0, idxPrimero = 0, idxCuenta = 0, vtxCuenta = 0;
    u32 geo = 0, luz = ~0u, pix = 0;  // bytes dentro de Cuadro::ubo
    u32 ranuras = 1;                  // matrices usadas en el bloque Geo
    EstadoGl gl;
    float vp[4] = {};                 // x, y, ancho, alto (EFB, origen arriba)
    Rect recorte;
    Rect toca;                        // píxeles que puede tocar (recorte ∩ caja)
    u32 tex[8];                       // índice en Cuadro::refs, ~0 sin usar
    u8 texUsadas = 0;
    u8 orto = 0;
    u8 primitiva = 0;                 // 0 triángulos, 1 líneas, 2 puntos
    u32 lote = 0, instancias = 1;     // dibujos unidos (lotes.h): cuántos, y si es repitiendo la malla
};

struct Copia {
    Rect origen;
    u32 destino = 0;    // dirección física >> 5
    bool xfb = false, mitad = false, intensidad = false, z = false;
    bool borra = false, borraColor = false, borraAlfa = false, borraZ = false;
    u8 formato = 0, pf = 0;
    float color[4] = {};
    float zBorrado = 1;
    u8 filtro[3] = {0, 64, 0};  // filtro vertical: arriba, centro, abajo (suma 64)
    float escalaY = 1;
};

struct Op {
    enum Tipo : u8 { DIBUJO, COPIA } tipo;
    u32 i;
};

struct Cuadro {
    std::vector<Op> ops;
    std::vector<Dibujo> dibujos;
    std::vector<Copia> copias;
    std::vector<ClaveTev> claves;
    std::vector<RefTex> refs;
    std::vector<u8> vtx, ubo;
    std::vector<u16> idx;
    u64 numero = 0;
    u32 copiasTex = 0;
    bool tieneXfb = false;
    u32 mallasFijas = 0, mallasNuevas = 0;
    u32 unidos = 0;          // dibujos ahorrados al unirlos
    bool conLotes = false;
    // Interpretar los comandos: en total, y de eso lo que hizo el hilo del juego.
    long long nsGx = 0, nsGxJuego = 0;
    void limpiar();
};

// Entrega de cuadros. Si la GPU se atrasa se dibuja el más nuevo, pero nunca
// se salta uno con copias a textura que los siguientes no repiten (serían
// texturas que el juego hace una sola vez), salvo que se sepa que son pasos
// intermedios de un efecto: siempre se leen en el mismo cuadro.
class Cola {
public:
    std::unique_ptr<Cuadro> publicar(std::unique_ptr<Cuadro> c);
    // Lo que queda por hacer con un cuadro ya leído (unir dibujos, publicarlo) no necesita la
    // memoria del juego: lo hace el hilo que interpreta mientras el del juego sigue.
    std::unique_ptr<Cuadro> entregar(std::unique_ptr<Cuadro> c, bool unir);
    void terminar();         // en el hilo que interpreta
    void esperarEntregas();  // hasta que no quede ninguna a medias
    std::shared_ptr<Cuadro> tomar();
    int pendientes();
    std::atomic<u32> tiradas{0};  // hechas y nunca vistas
private:
    std::mutex cerrojo;
    std::vector<std::shared_ptr<Cuadro>> lista;
    std::vector<std::shared_ptr<Cuadro>> usados;
    std::vector<std::unique_ptr<Cuadro>> limpios;
    std::vector<std::pair<std::unique_ptr<Cuadro>, bool>> aMedias;
    int enCamino = 0;
    std::condition_variable listo;
    // Por destino: en cuántos cuadros se copió y si alguno posterior lo leyó
    // sin rehacerlo. Las que nadie lee fuera son pasos de un efecto.
    struct Historia { u32 veces = 0; bool fuera = false; };
    std::unordered_map<u32, Historia> historia;
    void aprender(const Cuadro& c);
};
extern Cola cola;
// Despierta al hilo que interpreta; falso si no hay (fifo.cpp).
bool despertarLector();

// Alineación de los bloques UBO (la fija el hilo de dibujo al arrancar).
extern u32 alineaUbo;

// Hilo del juego (grabador.cpp)
void grabarDibujo(int prim, int vat, u32 cuenta, const u8* datos, u32 paso);
void cerrarCorrida();
void grabarCopia(u32 control);
void cargarPaleta(u32 reg);
void finDeCuadro();
// El cuadro en curso no se enseña: el juego no lo dibujó (salto.h).
void descartarCuadro();
void ensuciar(u32 bits);
u32 tamVertice(int vat);
u64 cuadroEnGrabacion();
// Para pruebas: olvida mallas, texturas y estado.
void reiniciarGrabador();
// Lo que el hilo del juego se queda parado en tuna_gx_flush, y en qué: esperar al
// lector, leer él lo que falte y recolocar la FIFO.
inline std::atomic<long long> esperaGx{0}, esperaTurno{0}, esperaLeer{0}, esperaCompactar{0};
// Un tramo de lectura de la FIFO, con el turno tomado. Si dentro se cierra un
// cuadro, lo de antes va a ese cuadro y lo de después al siguiente.
void empezarTramo(bool enJuego);
long long acabarTramo();
// Lo que costaron los cuadros descartados, que no llegan al hilo de dibujo.
inline std::atomic<long long> gxDescartado{0};
// Sube cuando se olvida alguna copia del EFB que otra imagen podría querer todavía.
inline std::atomic<u32> copiasPerdidas{0};
// Para pruebas: otro reloj, y cuántos dibujos se han grabado en total.
extern long long (*relojGx)();
u64 dibujosGrabados();
}  // namespace bz
