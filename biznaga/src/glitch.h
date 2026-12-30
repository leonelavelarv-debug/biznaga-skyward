// Diagnóstico de fallos de un solo cuadro (BIZNAGA_GLITCH). Apagado no reserva nada.
//
// Guarda en RAM las últimas imágenes que salieron a la pantalla, reducidas, con lo que
// pintó cada una. Una marca (R3 con TUNA_DEBUG=1, F11 en la PC) o el detector conservan
// ese historial y las cinco siguientes, y otro hilo lo escribe en la tarjeta.
//
//   hilo de dibujo: presentar -> [lectura de la GPU] -> lista/perdida -> detector
//   hilo escritor:  paquete en Capturas/Glitches/<sesión>_<id>/
//
// glitch.cpp no usa OpenGL: la lectura está en glitch_gl.cpp y las trazas en glitch_traza.cpp.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "biznaga.h"
#include "cuadro.h"

namespace bz {

// ------------------------------------------------------------------ trazas --
// Qué pasó con cada orden del cuadro al ejecutarla (lo rellena Pintor::pintar).
enum Suerte : u8 { SU_HECHO = 1, SU_SIN_SHADER = 2, SU_SIN_AREA = 4, SU_FRANJA_IGUAL = 8, SU_SOBRA = 16, SU_SONDA = 32 };
struct Ejecucion {
    std::vector<u8> dibujo, copia;
    void empezar(size_t nd, size_t nc) { dibujo.assign(nd, 0), copia.assign(nc, 0); }
};
// Una orden GX resumida. Las huellas valen para comparar cuadros de la misma sesión: salen
// del contenido, no de índices ni punteros.
struct TrazaOp {
    u16 orden = 0;             // puesto en el cuadro: índice local
    u8 suerte = 0;
    u8 bits = 0;               // 1 copia, 2 2D, 4 malla fija, 8 copia a pantalla, 16 valor no finito, 32 sin textura
    s16 r[4] = {};             // píxeles del EFB que puede tocar: x0 y0 x1 y1
    u32 tri = 0;               // triángulos; en una copia, la dirección de destino >> 5
    u32 shader = 0, tex = 0, geo = 0, mtx = 0, cte = 0;
    u32 gl = 0;                // estado de mezcla, profundidad y máscara, empacado
};
struct ValorMalo {
    u16 orden = 0;
    u8 campo = 0;              // índice en nombreCampo()
    u32 indice = 0, valor = 0;
    float m[12] = {};          // la matriz, o el vértice, donde estaba
};
struct Traza {
    static constexpr u32 kMax = 1152;
    std::vector<TrazaOp> op;
    u32 total = 0;             // las que había; si op.size() < total, está truncada
    ValorMalo malo[8];
    u32 malos = 0;             // cuántos hubo (se guardan 8)
};
const char* nombreCampo(int c);
// Antes de pintar: las mallas sueltan sus vértices al subirse, y ahí se revisan.
void revisarMallas(const Cuadro& c);
void trazar(const Cuadro& c, const Ejecucion& e, Traza& t);

// ---------------------------------------------------------------- muestras --
struct MetaCuadro {
    double t = 0;              // reloj monotónico, s
    u64 gx = 0;                // Cuadro::numero; 0 si no hubo cuadro
    bool nueva = false;        // false: la misma imagen otra vez
    bool negra = false;        // el juego pidió pantalla negra
    bool intervenida = false;  // una captura normal repintó la escena
    bool video = false;
    int sonda = -1;            // modo de BIZNAGA_SONDA; -1 apagada
    bool salto = false;
    u32 saltados = 0;          // imágenes que el juego no dibujó desde la anterior
    float escala = 1;
    BiznagaCuenta cuenta{};
    double msPintar = 0;
    u32 sinSoltar = 0;         // esperas fallidas, acumuladas
    u32 glError = 0;
    int pant[2] = {640, 480};  // tamaño real de la pantalla
    int vp[4] = {0, 0, 640, 480};  // dónde cae la imagen en ella
    Rect efb{0, 0, 640, 456};  // y de qué zona del EFB sale
    bool volteada = false;
};
struct Muestra {
    enum Estado : u8 { PENDIENTE, LISTA, PERDIDA };
    u64 pres = 0;
    MetaCuadro m;
    double msGpu = -1;
    Estado estado = PENDIENTE;
    const char* motivo = "";   // de la pérdida
    std::vector<u16> px;       // RGB565, fila 0 abajo (como la da glReadPixels)
    Traza traza;
    std::atomic<int> usos{0};  // historial, lectura en curso e incidentes
    bool congelada = false;    // ya la tiene el escritor
};

// ---------------------------------------------------------------- detector --
struct Umbrales {
    float bloque = 18;         // un bloque cuenta desde aquí (0-255)
    float grupo = 50;          // suma de un grupo de dos o más bloques contiguos
    float solo = 45;           // un bloque aislado
    float global = 10;         // destello: casi todos los bloques desde aquí
    float parteGlobal = .7f;
    float vecinos = .5f;       // A y C se parecen si d(A,C) < esto * min(d(A,B), d(B,C))
};
struct Hallazgo {
    bool hay = false, global = false, movil = false;
    float punt = 0, pico = 0;  // suma del grupo y su mejor bloque
    int bloques = 0;
    Rect r;                    // en la miniatura, origen arriba a la izquierda
    std::vector<float> mapa;   // puntuación por bloque, fila 0 abajo
};
int bloquesX(int ancho);
int bloquesY(int alto);
// Diferencia media por bloque de 16x16, 0-255: mitad color, mitad luminancia.
void difBloques(const u16* a, const u16* b, int w, int h, float* d);
Hallazgo analizar(const u16* a, const u16* b, const u16* c, const float* dAB, const float* dBC, const float* dAC, int w, int h, const Umbrales& u);

// -------------------------------------------------------------- incidentes --
struct Marca { u64 pres = 0; double t = 0; bool firme = false; int asa = 0; };
struct Candidato { u64 pres = 0; Hallazgo h; };
struct Incidente {
    int id = 0;
    bool automatico = false;   // lo abrió el detector
    u64 desde = 0, hasta = 0;
    std::vector<Marca> marcas;
    std::vector<Candidato> autos;
    std::vector<Muestra*> muestras;
    bool alSalir = false;
    u32 agrupados = 0;
};
struct ConfigGlitch {
    int modo = 0, maximo = 5;
    int ancho = 320, alto = 240;
    std::string carpeta;       // .../Capturas/Glitches
    std::string version, region;
    double pausa = 3;          // segundos entre incidentes automáticos
    Umbrales umbral;
    u64 minimoLibre = 48ull << 20;
    // Para pruebas: espacio libre, y un freno entre archivo y archivo.
    std::function<u64(const char*)> libre;
    std::function<void()> alEscribir;
};
constexpr int kAntes = 29, kDespues = 5;
constexpr int kAnillo = 36;    // 30 + C + lo que tarda una lectura de la GPU
constexpr int kMuestras = 72;  // historial y un incidente entero a la vez

class Glitch {
public:
    explicit Glitch(ConfigGlitch c);
    ~Glitch();
    // --- hilo de dibujo ---
    // Apunta una presentación. nullptr si no queda memoria: cuenta como perdida.
    Muestra* presentar(const MetaCuadro& m);
    void lista(Muestra* s);                       // ya tiene px
    void perdida(Muestra* s, const char* motivo);
    void usar(Muestra* s) { s->usos++; }
    void soltar(Muestra* s) { s->usos--; }
    void gpu(u64 gx, double ms);                  // medida tardía
    int marcar(double t);                         // devuelve un asa, 0 si no cabe
    void confirmar(int asa);
    void retirar(int asa);
    // Cierra lo abierto y espera al escritor como mucho `segundos`.
    void cerrar(double segundos);
    u64 presentadas() const { return pres; }
    const ConfigGlitch& config() const { return cfg; }
    // Para el registro y las pruebas.
    struct Cuenta {
        u64 perdidas = 0, sinSitio = 0, detectados = 0, enPausa = 0, moviles = 0, porTope = 0, porCola = 0, manualesNo = 0, escritos = 0, fallidos = 0;
    } cuenta;
    double msDetector = 0;
    size_t bytes() const;                         // RAM reservada por el historial
    bool ocioso();                                // nada abierto ni por escribir
    u64 escritos() const;
    std::string ultimaRuta();
private:
    ConfigGlitch cfg;
    std::string sesion;
    u64 pres = 0;
    std::vector<std::unique_ptr<Muestra>> todas;
    std::deque<Muestra*> anillo;
    std::vector<std::unique_ptr<Incidente>> abiertos;
    int sigId = 1, sigAsa = 1, autos = 0, manuales = 0;
    double tAuto = -1e9;
    bool dichoTope = false, dichoSonda = false;
    // Detector, por orden de presentación.
    u64 porVer = 1;
    Muestra *a = nullptr, *b = nullptr;
    std::vector<float> dAB, dBC, dAC;
    void fijar(Muestra*& p, Muestra* s);
    void ver();
    void candidato(Muestra* B, Hallazgo&& h);
    Muestra* libreMuestra();
    Incidente* abrir(u64 centro, bool automatico);
    void reunir(Incidente& i);
    void revisarAbiertos();
    void encolar(std::unique_ptr<Incidente> i);
    void descartar(Incidente& i);
    int pendientes();
    // Escritor.
    struct Taller;
    Taller* taller;
};
// Un trío de presentaciones distintas y seguidas en una lista ordenada, o -1.
bool sirve(const Muestra& s);
struct Vecinos { int a = -1, c = -1; };
Vecinos vecinos(const std::vector<Muestra*>& v, int b);
// Escribe el paquete entero en `dir` (ya creado). `seguir` corta entre archivos.
bool escribirPaquete(const Incidente& i, const ConfigGlitch& c, const std::string& dir, const std::function<bool()>& seguir, std::string& resumen);

// ------------------------------------------------------------------ lector --
// glitch_gl.cpp: reduce el framebuffer 0 y lo trae con tres PBO, sin esperar nunca.
class LectorPantalla {
public:
    bool iniciar(int ancho, int alto, bool forzarRgba = false);
    void cerrar();
    // Tras presentar y antes del intercambio. Falso: los tres están ocupados.
    bool pedir(Muestra* s, int w, int h);
    // Recoge lo que la GPU ya terminó, en orden. `ns`: espera por cada valla (solo al salir).
    void recoger(Glitch& g, u64 ns = 0);
    int enCurso() const { return n; }
    bool directo565() const { return es565; }
    size_t bytesGpu() const;
    double msPedir = 0, msRecoger = 0;
    // Para pruebas: sustituye a glClientWaitSync.
    std::function<u32(void*, u64)> esperar;
private:
    static constexpr int kPbo = 3;
    struct Hueco { u32 pbo = 0; void* valla = nullptr; Muestra* s = nullptr; } h[kPbo];
    int ini = 0, n = 0, ancho = 0, alto = 0;
    u32 fbo = 0, rb = 0;
    bool es565 = false;
    int revisar = 3;
};
}  // namespace bz
