// Escritor de comandos GX para las pruebas (sin datos del juego).
#pragma once
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#include "../src/pintor.h"
#include "../src/gx.h"
#include "tuna_gx.h"

namespace prueba {
using namespace bz;
inline std::vector<u8> ram(24u << 20);
inline void b8(u8 v) { tuna_gx_pipe_u8(v); }
inline void b16(u16 v) { tuna_gx_pipe_u16(v); }
inline void b32(u32 v) { tuna_gx_pipe_u32(v); }
inline void bf(float v) { tuna_gx_pipe_f32(v); }
inline void bp(u32 r, u32 v) { b8(0x61), b32(r << 24 | (v & 0xFFFFFF)); }
inline void cp(u32 r, u32 v) { b8(0x08), b8(u8(r)), b32(v); }
inline void xf(u32 dir, std::vector<u32> v) {
    b8(0x10), b32(u32(v.size() - 1) << 16 | dir);
    for (u32 x : v) b32(x);
}
inline void xff(u32 dir, std::vector<float> v) {
    std::vector<u32> u;
    for (float x : v) u.push_back(comoU32(x));
    xf(dir, u);
}
inline void vista(float x, float y, float w, float h) {
    xff(0x101A, {w / 2, -h / 2, 16777215.f, x + w / 2 + 342, y + h / 2 + 342, 16777215.f});
}
inline void recorte(int x, int y, int w, int h) {
    bp(0x20, u32(y + 342) | u32(x + 342) << 12);
    bp(0x21, u32(y + h + 341) | u32(x + w + 341) << 12);
    bp(0x59, 171 | 171 << 10);
}
// Ortográfica con (0,0) arriba a la izquierda y tamaño w x h.
inline void orto(float w, float h) {
    xff(0x1020, {2 / w, -1, -2 / h, 1, -1.f, 0});
    xf(0x1026, {1});
}
inline void persp(float fov, float asp, float n, float f) {
    const float t = 1 / tanf(fov / 2);
    xff(0x1020, {t / asp, 0, t, 0, -n / (f - n), -f * n / (f - n)});
    xf(0x1026, {0});
}
inline void matriz(int fila, std::vector<float> m) { xff(u32(fila) * 4, m); }
inline void identidad(int fila) { matriz(fila, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}); }
struct TevC { u32 a, b, c, d, sesgo = 0, resta = 0, recorta = 1, escala = 0, dest = 0; };
inline u32 tevC(TevC t) { return t.d | t.c << 4 | t.b << 8 | t.a << 12 | t.sesgo << 16 | t.resta << 18 | t.recorta << 19 | t.escala << 20 | t.dest << 22; }
inline u32 tevA(TevC t, u32 rs = 0, u32 ts = 0) {
    return rs | ts << 2 | t.d << 4 | t.c << 7 | t.b << 10 | t.a << 13 | t.sesgo << 16 | t.resta << 18 | t.recorta << 19 | t.escala << 20 | t.dest << 22;
}
inline void regTev(int i, int r, int gg, int b, int a, bool konst = false) {
    const u32 k = konst ? 0x800000u : 0;
    bp(0xE0 + 2 * i, (u32(r) & 0x7FF) | (u32(a) & 0x7FF) << 12 | k);
    bp(0xE1 + 2 * i, (u32(b) & 0x7FF) | (u32(gg) & 0x7FF) << 12 | k);
}
// Estado de partida: una etapa que saca el color rasterizado del vértice.
inline void base() {
    cp(0x50, 1u << 9 | 1u << 13);            // posición y color directos
    cp(0x60, 0);
    cp(0x70, 1 | 4 << 1 | 1 << 13 | 5 << 14 | 1 << 21 | 4 << 22 | 1u << 30);  // xyz float, rgba8, uv0 float
    cp(0x80, 0x80000000), cp(0x90, 0);
    bp(0xFE, 0xFFFFFF);
    bp(0x00, 1 << 4);
    xf(0x1009, {1}), xf(0x103F, {0});
    xf(0x100E, {1, 1, 1, 1}), xf(0x1050, {61, 61, 61, 61, 61, 61, 61, 61});  // 0x1012 no se toca: el juego tampoco
    xf(0x1018, {0, 0});
    identidad(0);
    bp(0x40, 0), bp(0x41, 0x18), bp(0x42, 0), bp(0x43, 1);
    bp(0xF3, 0x3F0000), bp(0xF1, 0), bp(0xF5, 0), bp(0xF4, 0);
    const u32 lo[4] = {4, 14, 0, 0};
    bp(0xF6, 0x4), bp(0xF7, 0xE);
    for (int i = 1; i < 4; i++) bp(0xF6 + 2 * i, lo[0]), bp(0xF7 + 2 * i, lo[1]);
    bp(0x28, 7 | 0 << 7);
    bp(0xC0, tevC({15, 15, 15, 10})), bp(0xC1, tevA({7, 7, 7, 5}));
    bp(0x53, 0 | 0 << 6 | 21 << 12 | 22 << 18), bp(0x54, 21);
    bp(0x4F, 0), bp(0x50, 0), bp(0x51, 0xFFFFFF);
    vista(0, 0, 640, 456), recorte(0, 0, 640, 456), orto(640, 456);
}
inline void quad(float x, float y, float w, float h, u32 rgba, float z = 0) {
    b8(0x80), b16(4);
    const float p[4][2] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    for (auto& q : p) bf(q[0]), bf(q[1]), bf(z), b32(rgba);
}
// Con coordenada de textura 0 (activa el atributo con uvSi()).
inline void uvSi() {
    cp(0x60, 1), xf(0x103F, {1}), xf(0x1040, {5 << 7});
    xf(0x1018, {60u << 6, 0});
    identidad(60);
    bp(0x00, 1 | 1 << 4);
    bp(0x28, 0 | 0 << 3 | 1 << 6 | 0 << 7);
    bp(0xC0, tevC({15, 15, 15, 8})), bp(0xC1, tevA({7, 7, 7, 4}));
}
inline void quadUv(float x, float y, float w, float h, u32 rgba = 0xFFFFFFFF, float u1 = 1, float v1 = 1) {
    b8(0x80), b16(4);
    const float p[4][4] = {{x, y, 0, 0}, {x + w, y, u1, 0}, {x + w, y + h, u1, v1}, {x, y + h, 0, v1}};
    for (auto& q : p) bf(q[0]), bf(q[1]), bf(0), b32(rgba), bf(q[2]), bf(q[3]);
}
inline void tex(int u, u32 dir, int w, int h, u32 fmt, u32 modo = 0, u32 tlut = 0) {
    const u32 g = u < 4 ? u : u + 0x1C;
    bp(0x80 + g, modo), bp(0x84 + g, 0);
    bp(0x88 + g, u32(w - 1) | u32(h - 1) << 10 | fmt << 20);
    bp(0x94 + g, dir >> 5), bp(0x98 + g, tlut);
}
inline void copiaTex(int x, int y, int w, int h, u32 dir, u32 fmt, bool borra, bool mitad = false) {
    bp(0x49, u32(x) | u32(y) << 10), bp(0x4A, u32(w - 1) | u32(h - 1) << 10), bp(0x4B, dir >> 5);
    bp(0x52, (fmt & 8 ? 1u : 0u) << 3 | (fmt & 7) << 4 | u32(mitad) << 9 | u32(borra) << 11);
}
inline void colorBorrado(u32 rgba, u32 z = 0xFFFFFF) {
    bp(0x4F, (rgba >> 24) | (rgba & 255) << 8), bp(0x50, (rgba >> 8 & 255) | (rgba >> 16 & 255) << 8), bp(0x51, z);
}
inline void copiaXfb(bool borra = true, int ancho = 640, int alto = 456) {
    bp(0x40, 0x1F), bp(0x41, 0x18);
    bp(0x49, 0), bp(0x4A, u32(ancho - 1) | u32(alto - 1) << 10), bp(0x4B, 0x10000);
    bp(0x52, 1 << 14 | u32(borra) << 11);
}
struct Imagen2 {
    std::vector<u8> px;
    int w = 0, h = 0;
    const u8* en(int x, int y) const { return &px[(size_t(y) * w + x) * 4]; }
};
inline std::shared_ptr<Cuadro> ultimoCuadro;
inline Imagen2 cuadroListo() {
    tuna_gx_flush();
    Imagen2 r;
    while (auto c = cola.tomar()) pintor().pintar(c), ultimoCuadro = c;
    pintor().leer(r.px, r.w, r.h);
    return r;
}
inline void limpiar() {
    while (cola.tomar()) {}
    reiniciarGrabador();
    pintor().olvidar();
    base();
}
inline bool cerca(const u8* p, u32 rgb, int tol = 2) {
    return abs(p[0] - int(rgb >> 16 & 255)) <= tol && abs(p[1] - int(rgb >> 8 & 255)) <= tol && abs(p[2] - int(rgb & 255)) <= tol;
}
}  // namespace prueba
