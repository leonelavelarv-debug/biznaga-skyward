// Hilo de dibujo: ejecuta un Cuadro en la Mali.
#pragma once
#include <stdio.h>

#include <memory>
#include <vector>

#include "biznaga.h"
#include "cuadro.h"

namespace bz {

// ------------------------------------------------------------------- plan --
// Orden de trabajo de un cuadro. Cada cambio de framebuffer obliga a una GPU
// por tiles a escribir y releer la escena entera, así que se ordena para que
// la escena se corte lo menos posible.
struct Paso {
    enum Tipo : u8 { ESCENA, TALLER, COPIA } tipo;
    std::vector<u32> dibujos;  // ESCENA / TALLER
    u32 copia = 0;             // COPIA
    bool omitida = false;      // la copia no hace falta (sí su borrado)
};
struct PlanCuadro {
    std::vector<Paso> pasos;
    u32 dibujosTaller = 0, omitidas = 0;
    // HUD: desde este dibujo del último paso ESCENA, todo es 2D plano.
    int pasoHud = -1;
    u32 desdeHud = 0;
};
PlanCuadro planificar(const Cuadro& c);
void volcar(const Cuadro& c, FILE* f);  // volcado.cpp

// Prueba de cuello de botella (BIZNAGA_SONDA=1).
enum Sonda : int { SO_NORMAL, SO_SIN_PIXELES, SO_SIN_GEOMETRIA, SO_MEDIA, SO_SIN_COPIAS, SO_SIN_EFECTOS, SO_N };
const char* nombreSonda(int s);

struct Ejecucion;  // glitch.h

struct Pantalla {
    u32 tex = 0;
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;  // v0 arriba
};

class Pintor {
public:
    bool iniciar(const char* carpetaCache);
    void cerrar();
    void shaders(u32& listos, u32& esperan, u32& preparados);
    void pintar(const std::shared_ptr<Cuadro>& c);
    const Pantalla& pantalla() const { return salida; }
    void escala(float e) { escalaPedida = e; }
    float escala() const { return escalaPedida; }
    void sonda(int s) { modoSonda = s; }
    BiznagaCuenta cuenta{};
    // Milisegundos de GPU del último cuadro medido (-1: el driver no lo da).
    double msGpu = -1;
    // De qué cuadro y con qué modo de la sonda es, y cuántas medidas válidas van:
    // si no cambió, `msGpu` es la de antes.
    u64 msGpuCuadro = 0, msGpuMedidas = 0;
    // Lo que el hilo pasa sin gastar CPU, según lo que estaba pidiendo.
    enum Zona : u8 { Z_ANTES, Z_RELOJ, Z_FRANJA, Z_COPIAS, Z_ESCENA, Z_HUD, Z_FINAL, Z_TOTAL };
    float msParado[Z_TOTAL] = {};
    // A quién esperaba: lo que trabajó el hilo del driver durante los parones de más de 1 ms,
    // cuántos hubo y en cuántos acabó la GPU el cuadro anterior.
    float msParones = 0, msDriver = 0;
    u32 parones = 0, paronesGpu = 0;
    int hiloDriver = 0;  // su tid; 0: no se sabe
    int msGpuModo = 0;
    // Veces que la GPU no soltó los búferes a tiempo y hubo que pedir otros.
    u32 sinSoltar = 0;
    // Diagnóstico: dónde apuntar qué pasó con cada orden; nullptr no apunta nada.
    Ejecucion* ejecucion = nullptr;
    // Cómo se mandan los dibujos a GL. La imagen es la misma con todos.
    enum Ajuste : u32 {
        AJ_RANGO = 1,  // decir qué vértices usa cada dibujo
        AJ_BASE = 2,   // no volver a enlazar el búfer de vértices por dibujo
        AJ_PASES = 4,  // mapas de luz directos en su textura, y borrados juntos
        AJ_UNIR = 8,   // juntar dibujos que solo cambian de matriz y color (lotes.h)
        AJ_TODO = 15,
    };
    u32 ajustes = 0;
    static u32 ajustesPedidos() { return u32(opcion("BIZNAGA_DIBUJO", AJ_TODO)) & AJ_TODO; }
    // Para pruebas: sustituye a glClientWaitSync.
    u32 (*esperarGpu)(void* valla, u64 ns) = nullptr;
    // Lee la escena (pruebas y capturas): RGBA8, fila 0 arriba.
    void leer(std::vector<u8>& px, int& w, int& h);
    // Textura de una copia (pruebas); 0 si no existe.
    u32 texturaCopia(u32 dir, int* w, int* h);
    void olvidarProgramas();
    void olvidar();  // pruebas: superficies y copias a su estado inicial
private:
    Pantalla salida;
    float escalaPedida = 1;
    int modoSonda = 0;
};
Pintor& pintor();
}  // namespace bz
