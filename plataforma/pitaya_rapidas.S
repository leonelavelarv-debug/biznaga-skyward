// Funciones del juego muy repetidas, escritas a mano para el Cortex-A53. plataforma/pitaya.py las pone en lugar
// de las originales («directa») si symbols.txt las tiene con el tamaño esperado. Registros: docs/DISENO.md de Pitaya.
//   r0 w8 · r3-r10 w0-w7 · r11 w9 · r23-r31 w19-w27 · r14-r22 en el contexto (x28) · f0-f13 v0-v13
//   libres: x16-x18, x29, v28-v31 y los que el convenio de la Wii da por perdidos tras una llamada
#include "macros.inc"
#define BASE 0x1000000000 // --base de scripts/construir.sh. Va con orr: si ya está puesta, no cambia nada
#define UNOS 0x0101010101010101
#define ALTOS 0x8080808080808080

    .text
// PSMTXConcat(a, b, ab): las mismas cuentas y en el mismo orden que la original (biznaga/src/matrices.h).
func biz_matriz
    orr x16, x0, #BASE
    orr x17, x1, #BASE
    orr x18, x2, #BASE
    ldp q0, q1, [x16]
    ldp q4, q5, [x17]
    ldr q2, [x16, #32]
    ldr q6, [x17, #32]
    rev32 v0.16b, v0.16b
    rev32 v4.16b, v4.16b
    rev32 v1.16b, v1.16b
    rev32 v5.16b, v5.16b
    rev32 v2.16b, v2.16b
    rev32 v6.16b, v6.16b
    fmov v7.2s, #1.0
    fmul v28.4s, v4.4s, v0.s[0]
    fmul v29.4s, v4.4s, v1.s[0]
    fmul v30.4s, v4.4s, v2.s[0]
    ushr d7, d7, #32
    fmla v28.4s, v5.4s, v0.s[1]
    shl d7, d7, #32 // (0, 1): solo la mitad derecha lleva la traslación
    fmla v29.4s, v5.4s, v1.s[1]
    fmla v30.4s, v5.4s, v2.s[1]
    fmla v28.4s, v6.4s, v0.s[2]
    fmla v29.4s, v6.4s, v1.s[2]
    fmla v30.4s, v6.4s, v2.s[2]
    dup v8.2d, v28.d[1]
    dup v9.2d, v29.d[1]
    dup v10.2d, v30.d[1]
    fmla v8.2s, v7.2s, v0.s[3]
    fmla v9.2s, v7.2s, v1.s[3]
    fmla v10.2s, v7.2s, v2.s[3]
    mov v28.d[1], v8.d[0]
    mov v29.d[1], v9.d[0]
    mov v30.d[1], v10.d[0]
    rev32 v28.16b, v28.16b
    rev32 v29.16b, v29.16b
    rev32 v30.16b, v30.16b
    stp q28, q29, [x18]
    str q30, [x18, #32]
    ret

// PSMTXMultVec(m, v, r): (m0·x + m2·z) + (m1·y + m3)
func biz_vector
    orr x16, x0, #BASE
    orr x17, x1, #BASE
    orr x18, x2, #BASE
    ldp q0, q1, [x16]
    ldr d4, [x17]
    ldr s5, [x17, #8]
    ldr q2, [x16, #32]
    fmov v7.2s, #1.0
    rev32 v0.16b, v0.16b
    rev32 v4.16b, v4.16b
    rev32 v1.16b, v1.16b
    rev32 v5.16b, v5.16b
    rev32 v2.16b, v2.16b
    mov v5.s[1], v7.s[0]
    dup v28.2d, v0.d[1]
    dup v29.2d, v1.d[1]
    dup v30.2d, v2.d[1]
    fmul v0.2s, v0.2s, v4.2s
    fmul v1.2s, v1.2s, v4.2s
    fmul v2.2s, v2.2s, v4.2s
    fmla v0.2s, v28.2s, v5.2s
    fmla v1.2s, v29.2s, v5.2s
    fmla v2.2s, v30.2s, v5.2s
    zip1 v3.2s, v0.2s, v1.2s
    zip2 v4.2s, v0.2s, v1.2s
    dup v6.2s, v2.s[1]
    fadd v3.2s, v3.2s, v4.2s
    fadd v2.2s, v2.2s, v6.2s
    rev32 v3.16b, v3.16b
    rev32 v2.16b, v2.16b
    str d3, [x18]
    str s2, [x18, #8]
    ret

func biz_copia // PSMTXCopy(de, a)
    orr x16, x0, #BASE
    orr x17, x1, #BASE
    ldp q28, q29, [x16]
    ldr q30, [x16, #32]
    stp q28, q29, [x17]
    str q30, [x17, #32]
    ret

// strlen: de ocho en ocho y alineado, que así nunca se sale de la página.
func biz_largo
    orr x16, x0, #BASE
    and x17, x16, #~7
    mov x8, #UNOS
    ldr x18, [x17], #8
    lsl w29, w16, #3
    mov x0, #-1
    lsl x0, x0, x29 // cuenta módulo 64
    orn x18, x18, x0 // lo de antes del principio no es el cero que se busca
1:  sub x29, x18, x8
    bic x29, x29, x18
    ands x29, x29, #ALTOS
    b.ne 2f
    ldr x18, [x17], #8
    b 1b
2:  rev x29, x29
    clz x29, x29
    sub x17, x17, #8
    sub x0, x17, x16
    add w0, w0, w29, lsr #3
    ret

// Compara hasta w2 letras o el final. x16, x17: dónde; x4: UNOS. Deja w0 = diferencia de la primera distinta.
.macro comparar
1:  and w18, w16, #4095 // una lectura de ocho no puede cruzar a otra página
    and w29, w17, #4095
    orr w18, w18, w29 // más exigente que mirar los dos por separado, pero en menos pasos
    cmp w18, #4088
    b.hi 3f
    cmp w2, #8
    b.lo 3f
    ldr x18, [x16], #8
    ldr x29, [x17], #8
    sub w2, w2, #8
    sub x8, x18, x4
    eor x3, x18, x29
    bic x8, x8, x18
    and x8, x8, #ALTOS
    orr x8, x8, x3
    cbz x8, 1b
    rev x8, x8
    clz x8, x8
    and x8, x8, #~7
    lsr x18, x18, x8
    lsr x29, x29, x8
    and w0, w18, #255
    and w29, w29, #255
    sub w0, w0, w29
    b 5f
3:  cbz w2, 4f // de una en una: queda poco o se acaba la página
    ldrb w18, [x16], #1
    ldrb w29, [x17], #1
    sub w2, w2, #1
    subs w0, w18, w29
    b.ne 5f
    cbz w18, 5f
    tst w2, #7
    b.ne 3b
    b 1b
4:  mov w0, wzr
5:
.endm
func biz_iguales_n // strncmp(a, b, n)
    orr x16, x0, #BASE
    orr x17, x1, #BASE
    mov x4, #UNOS
    comparar
    ret
func biz_iguales // strequals(a, b): mismo largo y mismas letras; falso si b es nulo
    cbz w1, 9f
    orr x16, x0, #BASE
    orr x17, x1, #BASE
    mov x4, #UNOS
    mov w2, #-1
    comparar
    cmp w0, #0
    cset w0, eq
    ret
9:  mov w0, wzr
    ret

// _savegpr_N y _restgpr_N: rN…r31 en la pila, acabando en r11. Solo estas dos tocan ese trozo, así que los
// números van tal cual, sin voltearlos, y de dos en dos. pitaya.py comprueba que siempre van en pareja.
func biz_guarda_14
    orr x16, x9, #BASE
    ldp x17, x18, [x28, #56]
    stp x17, x18, [x16, #-72]
    ldp x17, x18, [x28, #72]
    stp x17, x18, [x16, #-56]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_15
    orr x16, x9, #BASE
    ldr w17, [x28, #60]
    stur w17, [x16, #-68]
    ldp x17, x18, [x28, #64]
    stp x17, x18, [x16, #-64]
    ldr x17, [x28, #80]
    stur x17, [x16, #-48]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_16
    orr x16, x9, #BASE
    ldp x17, x18, [x28, #64]
    stp x17, x18, [x16, #-64]
    ldr x17, [x28, #80]
    stur x17, [x16, #-48]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_17
    orr x16, x9, #BASE
    ldr w17, [x28, #68]
    stur w17, [x16, #-60]
    ldp x17, x18, [x28, #72]
    stp x17, x18, [x16, #-56]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_18
    orr x16, x9, #BASE
    ldp x17, x18, [x28, #72]
    stp x17, x18, [x16, #-56]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_19
    orr x16, x9, #BASE
    ldr w17, [x28, #76]
    stur w17, [x16, #-52]
    ldr x17, [x28, #80]
    stur x17, [x16, #-48]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_20
    orr x16, x9, #BASE
    ldr x17, [x28, #80]
    stur x17, [x16, #-48]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_21
    orr x16, x9, #BASE
    ldr w17, [x28, #84]
    stur w17, [x16, #-44]
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_22
    orr x16, x9, #BASE
    ldr w17, [x28, #88]
    stur w17, [x16, #-40]
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_23
    orr x16, x9, #BASE
    stp w19, w20, [x16, #-36]
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_24
    orr x16, x9, #BASE
    stp w20, w21, [x16, #-32]
    stp w22, w23, [x16, #-24]
    stp w24, w25, [x16, #-16]
    stp w26, w27, [x16, #-8]
    ret
func biz_guarda_25
    orr x16, x9, #BASE
    stp w21, w22, [x16, #-28]
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_26
    orr x16, x9, #BASE
    stp w22, w23, [x16, #-24]
    stp w24, w25, [x16, #-16]
    stp w26, w27, [x16, #-8]
    ret
func biz_guarda_27
    orr x16, x9, #BASE
    stp w23, w24, [x16, #-20]
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_28
    orr x16, x9, #BASE
    stp w24, w25, [x16, #-16]
    stp w26, w27, [x16, #-8]
    ret
func biz_guarda_29
    orr x16, x9, #BASE
    stp w25, w26, [x16, #-12]
    stur w27, [x16, #-4]
    ret
func biz_guarda_30
    orr x16, x9, #BASE
    stp w26, w27, [x16, #-8]
    ret
func biz_guarda_31
    orr x16, x9, #BASE
    stur w27, [x16, #-4]
    ret
func biz_repone_14
    orr x16, x9, #BASE
    ldp x17, x18, [x16, #-72]
    stp x17, x18, [x28, #56]
    ldp x17, x18, [x16, #-56]
    stp x17, x18, [x28, #72]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_15
    orr x16, x9, #BASE
    ldur w17, [x16, #-68]
    str w17, [x28, #60]
    ldp x17, x18, [x16, #-64]
    stp x17, x18, [x28, #64]
    ldur x17, [x16, #-48]
    str x17, [x28, #80]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_16
    orr x16, x9, #BASE
    ldp x17, x18, [x16, #-64]
    stp x17, x18, [x28, #64]
    ldur x17, [x16, #-48]
    str x17, [x28, #80]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_17
    orr x16, x9, #BASE
    ldur w17, [x16, #-60]
    str w17, [x28, #68]
    ldp x17, x18, [x16, #-56]
    stp x17, x18, [x28, #72]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_18
    orr x16, x9, #BASE
    ldp x17, x18, [x16, #-56]
    stp x17, x18, [x28, #72]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_19
    orr x16, x9, #BASE
    ldur w17, [x16, #-52]
    str w17, [x28, #76]
    ldur x17, [x16, #-48]
    str x17, [x28, #80]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_20
    orr x16, x9, #BASE
    ldur x17, [x16, #-48]
    str x17, [x28, #80]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_21
    orr x16, x9, #BASE
    ldur w17, [x16, #-44]
    str w17, [x28, #84]
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_22
    orr x16, x9, #BASE
    ldur w17, [x16, #-40]
    str w17, [x28, #88]
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_23
    orr x16, x9, #BASE
    ldp w19, w20, [x16, #-36]
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_24
    orr x16, x9, #BASE
    ldp w20, w21, [x16, #-32]
    ldp w22, w23, [x16, #-24]
    ldp w24, w25, [x16, #-16]
    ldp w26, w27, [x16, #-8]
    ret
func biz_repone_25
    orr x16, x9, #BASE
    ldp w21, w22, [x16, #-28]
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_26
    orr x16, x9, #BASE
    ldp w22, w23, [x16, #-24]
    ldp w24, w25, [x16, #-16]
    ldp w26, w27, [x16, #-8]
    ret
func biz_repone_27
    orr x16, x9, #BASE
    ldp w23, w24, [x16, #-20]
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_28
    orr x16, x9, #BASE
    ldp w24, w25, [x16, #-16]
    ldp w26, w27, [x16, #-8]
    ret
func biz_repone_29
    orr x16, x9, #BASE
    ldp w25, w26, [x16, #-12]
    ldur w27, [x16, #-4]
    ret
func biz_repone_30
    orr x16, x9, #BASE
    ldp w26, w27, [x16, #-8]
    ret
func biz_repone_31
    orr x16, x9, #BASE
    ldur w27, [x16, #-4]
    ret
    .section .note.GNU-stack,"",%progbits
