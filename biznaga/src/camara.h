// Cámara libre dentro del juego: envuelve dCameraGame_c::execute(), después de que el juego
// elija a quién mira y antes de updateView() y apply(), que sacan de esa vista el ángulo con
// el que anda Link, lo que se ve, el sonido y las matrices. No toca GX ni el HUD.
//
// `J` es el juego: el de verdad en puente_ss.cpp, uno de mentira en las pruebas. Le toca
//   u8* ver(u32 dir, u32 n)                       memoria, o nulo
//   bool cruza(V3f a, V3f b, V3f& donde)          linCrossAttentionTarget
//   V3f aparta(V3f pos, V3f mira, float radio)    fn_8007FE10
//   void entrega(u32 camara, const VistaJuego&)   setView
#pragma once
#include "base.h"
#include "orbita.h"

namespace bz {
struct Camara {
    // dCameraGame_c (d_camera_game.h): vista en +8, tabla virtual en +28, banderas en +58,
    // tendencia en +68.
    enum : u32 { kVista = 8, kTabla = 0x28, kBanderas = 0x58, kTendencia = 0x68, kTamano = 0x6C };
    static constexpr u32 kSeguirVista = 1, kSinSuavizar = 0x4000;   // lo que usa setWorldOffset
    Orbita o;
    int antes = 0, avisos = 0, n = 0;
    u32 ajena = ~0u - 1;
    bool dicha = false;

    static float lee(const u8* p) {
        const u32 v = be32(p);
        float f;
        memcpy(&f, &v, 4);
        return f;
    }
    static void escribe(u8* p, float f) {
        u32 v;
        memcpy(&v, &f, 4);
        for (int i = 0; i < 4; i++) p[i] = u8(v >> (24 - 8 * i));
    }
    static VistaJuego vista(const u8* c) {
        const u8* p = c + kVista;
        return {{lee(p), lee(p + 4), lee(p + 8)}, {lee(p + 12), lee(p + 16), lee(p + 20)}, lee(p + 24), lee(p + 28)};
    }
    template <class J> static V3f libre(J& j, V3f mira, V3f pos) {
        constexpr float margen = 20, radio = 15;
        const V3f d = pos - mira;
        const float r = d.largo();
        if (r < 1) return pos;
        const V3f u = d * (1 / r);
        V3f h, q = pos;
        if (j.cruza(mira, pos + u * margen, h) && h.sano()) q = mira + u * std::max(30.f, std::min(r, (h - mira).largo() - margen));
        // La esfera la separa de lo que quede a los lados y por encima.
        const V3f a = j.aparta(q, mira, radio), e = a - q;
        return a.sano() && e.largo() < 60 && (a - mira).largo() > 25 ? a : q;
    }
    // Tras el execute() original. `persigue`: corrió la cámara de seguimiento.
    template <class J> void paso(J& j, u32 este, const PedidoOrbita& q, bool persigue) {
        u8* c = j.ver(este, kTamano);
        if (!c || !(be32(c + kTabla) >> 31)) return;
        VistaJuego v = vista(c);
        const bool cambia = o.paso(q, persigue, v, [&](V3f mira, V3f pos) { return libre(j, mira, pos); });
        if (cambia && v.sana()) {
            escribe(c + kVista, v.pos.x), escribe(c + kVista + 4, v.pos.y), escribe(c + kVista + 8, v.pos.z);
            if (o.entregar) {
                // Lo mismo que hace el juego cuando mueve su cámara desde fuera.
                j.entrega(este, v);
                const u32 b = be32(c + kBanderas) | kSeguirVista | kSinSuavizar;
                for (int i = 0; i < 4; i++) c[kBanderas + i] = u8(b >> (24 - 8 * i));
            }
        }
        decir(q, persigue, be32(c + kTendencia));
    }
    void decir(const PedidoOrbita& q, bool persigue, u32 tendencia) {
        if (q.gira && !persigue && !q.fija && tendencia != ajena && avisos < 20) avisos++, ajena = tendencia, registro("[camara] L1 sin efecto: aquí el juego usa otra cámara (tendencia %d)", int(tendencia));
        if (o.estado == antes) return;
        static const char* const que[] = {"la del juego", "libre", "vuelve al juego"};
        if (o.estado == Orbita::Girando && !dicha) dicha = true, registro("[camara] primera vez: L1 y el derecho giran la cámara (distancia %.0f)", double(o.distancia()));
        if (++n <= 60) {
            if (antes == Orbita::Volviendo && o.estado == Orbita::Juego) registro("[camara] %s; al soltarla el juego estaba a %.0f grados", que[o.estado], double(o.medida));
            else registro("[camara] %s", que[o.estado]);
        }
        antes = o.estado;
    }
};
}  // namespace bz
