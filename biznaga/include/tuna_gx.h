// Frontera C entre el runtime del juego y la GPU. Los nombres son los que el
// runtime ya llama; la implementación es Biznaga.
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void tuna_gx_set_memory(uint8_t* mem1, uint32_t mem1Size, uint8_t* mem2, uint32_t mem2Size);
void tuna_gx_init(void);
// Vía rápida: mientras libre < tope hay sitio para 4 bytes en `libre`.
extern uint8_t* tuna_gx_libre;
extern uint8_t* tuna_gx_tope;
void tuna_gx_pipe_u8(uint8_t v);
void tuna_gx_pipe_u16(uint16_t v);
void tuna_gx_pipe_u32(uint32_t v);
void tuna_gx_pipe_f32(float v);
void tuna_gx_pipe_bytes(const uint8_t* data, size_t n);
void tuna_gx_flush(void);
void tuna_gx_end_frame(void);
enum { TUNA_GX_IRQ_PE_TOKEN = 0, TUNA_GX_IRQ_PE_FINISH = 1 };
void tuna_gx_set_irq_callback(void (*callback)(int irq));
uint16_t tuna_gx_pe_token(void);
uint64_t tuna_gx_recording_frame(void);
#ifdef __cplusplus
}
#endif
