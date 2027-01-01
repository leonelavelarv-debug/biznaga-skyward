// Medición y freno del juego que consulta el runtime (vi.cpp).
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void port_tuna_prof_thread(const char* name);
void port_tuna_prof_report(double seconds);
int port_tuna_renderer_lag(void);   // cuadros que esperan a la GPU
double port_tuna_renderer_free(void);  // ms hasta que el hilo de dibujo acabe con lo que tiene
int port_tuna_sync_lag(void);       // tope antes de frenar al juego
void port_tuna_note_wait(void);
uint32_t port_tuna_renderer_waits(void);
#ifdef __cplusplus
}
#endif
