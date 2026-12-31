// Ventana, bucle de cuadro y eventos (hilo principal). Implementa Biznaga.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct TunaHostConfig {
    const char* title;
    int width, height;
    int fullscreen;
    int vsync;
    int efbScale;          // sin uso: la resolución la fija BIZNAGA_ESCALA
    const char* cacheDir;  // caché de programas
} TunaHostConfig;
int tuna_host_init(const TunaHostConfig* config);
const char* tuna_host_error(void);
void tuna_host_shutdown(void);
typedef void (*TunaHostEventCallback)(const void* sdlEvent, void* user);
typedef void (*TunaHostInputCallback)(void* user);
void tuna_host_set_event_callback(TunaHostEventCallback callback, void* user);
void tuna_host_set_input_callback(TunaHostInputCallback callback, void* user);
int tuna_host_run(volatile int* done);
void tuna_host_request_quit(void);
int tuna_host_quit_requested(void);
void tuna_host_set_black(int black);
void tuna_host_debug_buttons(int l3, int r3);  // la llama el runtime; no hace nada
void tuna_host_surface_size(uint32_t* width, uint32_t* height);
uint64_t tuna_host_presented_frames(void);
#ifdef __cplusplus
}
#endif
