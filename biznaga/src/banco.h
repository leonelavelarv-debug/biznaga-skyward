// Medir el hilo de dibujo (BIZNAGA_BANCO=1, docs/DIBUJO.md). Apagado no hace nada.
#pragma once
#include <stdio.h>
#include <time.h>

#include "pintor.h"

namespace bz {
// Dibujar desde un vértice dado es de OpenGL ES 3.2: se le pide al driver al arrancar en vez
// de enlazarlo, porque si su biblioteca no lo trae el juego ni abriría.
struct DesdeVertice {
    void (*dibujar)(unsigned modo, int n, unsigned tipo, const void* idx, int base) = nullptr;
    void (*rango)(unsigned modo, unsigned ini, unsigned fin, int n, unsigned tipo, const void* idx, int base) = nullptr;
    bool hay() const { return dibujar && rango; }
    void buscar();
};
extern DesdeVertice desdeVertice;

// Reloj barato: se lee miles de veces en un cuadro.
inline u64 tic() {
#if defined(__aarch64__)
    u64 t;
    asm volatile("mrs %0, cntvct_el0" : "=r"(t));
    return t;
#else
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return u64(t.tv_sec) * 1000000000ull + u64(t.tv_nsec);
#endif
}
inline double nsPorTic() {
#if defined(__aarch64__)
    u64 f;
    asm("mrs %0, cntfrq_el0" : "=r"(f));
    return f ? 1e9 / double(f) : 0;
#else
    return 1;
#endif
}
// CPU gastada por el hilo que llama, en ms.
inline double msCpuHilo() {
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return double(t.tv_sec) * 1e3 + double(t.tv_nsec) * 1e-6;
}

// En qué se va un cuadro. Solo se mide uno de cada ocho: leer el reloj también cuesta.
enum Trozo : u8 { T_PREPARAR, T_SUBIR, T_PLAN, T_PASE, T_COPIA, T_ESTADO, T_PROGRAMA, T_TEXTURA, T_CONSTANTES, T_VERTICES, T_PRIMERO, T_SUELTO, T_MALLA, T_FIN, T_TOTAL };
struct Cronos {
    bool mide = false;
    u64 antes = 0;
    double t[T_TOTAL] = {};
    u32 veces[T_TOTAL] = {};
    u32 cuadros = 0;
    void empezar() { mide = true, antes = tic(), cuadros++; }
    void hasta(Trozo k, u32 n = 1) {  // lo que va desde la última marca es de `k`
        if (!mide) return;
        const u64 a = tic();
        const u64 d = a - antes;
        if (d < u64(1) << 40) t[k] += double(d), veces[k] += n;
        antes = a;
    }
};
extern Cronos cronos;

// Lo que le cuesta al driver cada tipo de orden, con órdenes inventadas.
void bancoDriver();
// Qué podría unirse en un cuadro.
struct Parecidos { u32 sueltos = 0, mallas = 0, unirSueltos = 0, unirMallas = 0, grupos = 0, opacos = 0, gruposOpacos = 0, copiasFranja = 0, copiasEscena = 0; };
Parecidos parecidos(const Cuadro& c, const PlanCuadro& p);

// Turna los ajustes con el juego en marcha y va diciendo cuál gasta menos.
struct Banco {
    bool activo = false;
    void iniciar();
    void antesDePintar(const Cuadro& c);
    void despuesDePintar(const Cuadro& c, const BiznagaCuenta& q);
    void informe();
private:
    static constexpr int kTurnos = 3;
    int ajuste = 0, enTurno = 0;
    double cpu0 = 0;
    struct Suma { double ms = 0, dibujos = 0; u32 n = 0; } suma[kTurnos], total[kTurnos];
    Parecidos p;
    u32 vistos = 0;
    u32 nParecidos = 0, maxDibujos = 0;
    long usr0 = 0, sis0 = 0;
};
extern Banco banco;
}  // namespace bz
