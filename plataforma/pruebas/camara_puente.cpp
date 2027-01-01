// El desvío de la cámara de verdad (biznaga/src/puente_ss.cpp), enlazado con --wrap como en el
// ejecutable y con los encabezados del traductor. Las funciones del juego son de mentira, con
// las direcciones de SOUE01; lo que se comprueba es que se las llame bien y sin dejar rastro.
//   bash scripts/probar_camara.sh        (con WS, la carpeta de WiiCompiled)
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <algorithm>
#include <cstring>

#include "guest_abi/cpu_context.h"
#include "gx.h"
#include "perfil.h"

using namespace bz;
constexpr u32 kCam = 0x80300000, kSigue = 0x805A0EC8, kPila = 0x80700000;
extern CpuContext ctx;
extern int nExec, nCruza, nAparta, nPon;
extern bool sigue, pared;
extern float radioVisto, giraJuego;
u8* m(u32 d);
float leeF(u32 d);
void ponF(u32 d, float f);
inline u32 leeU(u32 d) { return be32(m(d)); }
inline void ponU(u32 d, u32 v) { for (int i = 0; i < 4; i++) m(d)[i] = u8(v >> (24 - 8 * i)); }

#ifdef JUEGO   // ---------------------------------------- lo que haría el código traducido
CpuContext ctx{};
int nExec, nCruza, nAparta, nPon;
bool sigue = true, pared = false;
float radioVisto = 0, giraJuego = 3.14159265f;
static u8 ram[0x1800000];
extern "C" const uint8_t kMkwGuestRegion = 0;
u8* m(u32 d) { return ram + (d & 0x1FFFFFF); }
float leeF(u32 d) { return comoFloat(be32(m(d))); }
static void pon32(u32 d, u32 v) { ponU(d, v); }
void ponF(u32 d, float f) { pon32(d, comoU32(f)); }
struct Arranque { Arranque() { memoria.mem1 = ram, memoria.tam1 = sizeof ram; pon32(kCam + 0x28, 0x8050E9D0); } } arranque;
static void ensucia(CpuContext* c) {   // lo que una función puede dejar roto
    for (int i : {0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12}) c->gpr[i] = 0xDEAD0000u + u32(i);
    for (int i = 0; i < 14; i++) c->fpr[i].d = -7.5 * i;
    c->lr = 1, c->ctr = 2, c->cr = 3, c->xer = 4;
}
extern "C" void func_8007EAD0(CpuContext* c) {   // dCameraGame_c::execute
    const u32 este = c->gpr[3];
    nExec++;
    if (sigue) pon32(kSigue + 0x24, be32(m(kSigue + 0x24)) + 1);
    const float v[8] = {400 * std::sin(giraJuego), 200, 400 * std::cos(giraJuego), 0, 120, 0, 60, 0};
    for (int i = 0; i < 8; i++) ponF(este + 8 + 4 * u32(i), v[i]);
    ensucia(c);
    c->gpr[3] = 1;
}
extern "C" void func_8007F6B0(CpuContext* c) {   // linCrossAttentionTarget(de, a, donde)
    nCruza++;
    const u32 de = c->gpr[3], a = c->gpr[4], res = c->gpr[5], sp = c->gpr[1];
    pon32(sp + 4, c->lr), pon32(sp - 0x100, sp);          // guarda LR y abre su marco, como todas
    const float z0 = leeF(de + 8), z1 = leeF(a + 8);
    const bool choca = pared && z1 > 100;
    if (choca) { const float t = (100 - z0) / (z1 - z0); for (u32 i = 0; i < 12; i += 4) ponF(res + i, leeF(de + i) + (leeF(a + i) - leeF(de + i)) * t); }
    ensucia(c);
    c->gpr[3] = choca;
}
extern "C" void func_8007FE10(CpuContext* c) {   // fn_8007FE10(salida, pos, mira, radio)
    nAparta++;
    radioVisto = float(c->fpr[1].d);
    const u32 s = c->gpr[3], p = c->gpr[4];
    if (leeF(c->gpr[5] + 4) != 120) printf("  FALLA: el objetivo llega mal\n"), nAparta = -999;
    for (u32 i = 0; i < 12; i += 4) ponF(s + i, leeF(p + i) + (i == 4 ? 2.f : 0.f));
    ensucia(c);
}
extern "C" void func_80082020(CpuContext* c) {   // dCameraGame_c::setView(vista)
    nPon++;
    const u32 este = c->gpr[3], v = c->gpr[4];
    memcpy(m(este + 8), m(v), 0x20), memcpy(m(este + 0x38), m(v), 0x20);
    giraJuego = std::atan2(leeF(v) - leeF(v + 12), leeF(v + 8) - leeF(v + 20));
    ensucia(c);
}
// dLytControlGame_c::execute(): mueve el marcador, que lee los rótulos y los borra.
extern "C" void func_802CF550(CpuContext* c) {
    if (c->gpr[3] != 0x81000000u || leeU(leeU(0x80575478) + 4) != 16) printf("  FALLA: al marcador no le llega lo suyo\n");
    for (u32 i = 0; i < 12; i++) ponU(leeU(0x80575478) + 4 + 4 * i, 152);
    ensucia(c);
}
// ActorEventRelated: la orden sale de +40 y advanceNext() deja su marca en +44.
extern "C" void func_8009CF10(CpuContext* c) { const u32 r = leeU(c->gpr[3] + 0x40); ensucia(c); c->gpr[3] = r; }
extern "C" void func_8009D060(CpuContext* c) { ponU(c->gpr[3] + 0x44, leeU(c->gpr[3] + 0x44) + 1); ensucia(c); }
// fn_80047780: deja de mirar a quien miraba.
extern "C" void func_80047780(CpuContext* c) { ponU(c->gpr[3] + 0x608, 0); ensucia(c); }
#else          // ---------------------------------------- la prueba
extern "C" void func_8009CF10(CpuContext*);
extern "C" void func_8009D060(CpuContext*);
extern "C" void func_80047780(CpuContext*);
extern "C" void BiznagaSeguir();
extern "C" void func_8007EAD0(CpuContext*);
extern "C" void func_802CF550(CpuContext*);
#include "marcador.h"
extern "C" const BiznagaJuego* BiznagaMirar();
void InvokeIndirectCpu(u32 dir, CpuContext* c);
static u32 bits = 1, epoca = 1;
static float ejeX = 0, ejeY = 0;
extern "C" void TunaSS_Camara(u32* e, float* x) { e[0] = bits, e[1] = epoca, e[2] = 0, x[0] = ejeX, x[1] = ejeY; }
static int malos = 0;
#define OK(x) do { if (!(x)) malos++, printf("  FALLA línea %d: %s\n", __LINE__, #x); } while (0)
static float gira() { return std::atan2(leeF(kCam + 8), leeF(kCam + 16)); }
static void espera(double ms) { const long long t = ahoraNs(); while (double(ahoraNs() - t) < ms * 1e6) {} }
static void paso(bool virtual_ = false) {
    for (int i = 0; i < 32; i++) ctx.gpr[i] = 0x11110000u + u32(i), ctx.fpr[i].d = 1000 + i;
    ctx.gpr[1] = kPila, ctx.gpr[3] = kCam;
    static u8 antes[0x1000];
    memcpy(antes, m(kPila), sizeof antes);
    if (virtual_) InvokeIndirectCpu(0x8007EAD0, &ctx); else func_8007EAD0(&ctx);
    OK(ctx.gpr[1] == kPila && ctx.gpr[3] == 1 && ctx.gpr[0] == 0xDEAD0000u && ctx.lr == 1 && ctx.ctr == 2 && ctx.cr == 3 && ctx.xer == 4);
    for (int i = 13; i < 32; i++) OK(ctx.gpr[i] == 0x11110000u + u32(i));
    for (int i = 14; i < 32; i++) OK(ctx.fpr[i].d == 1000 + i);
    OK(!memcmp(antes, m(kPila), sizeof antes));   // la pila de quien llamó, intacta
}
int main() {
    // Los rótulos se copian antes de que el marcador los borre.
    OK(!BiznagaMirar());
    ponU(0x80575478, 0x80901000), ponU(0x80575468, 0), ponU(0x8100009C, 0x805B7E00), ponU(0x810000A8 + 0x13B50, 0xF7F);
    for (u32 i = 0; i < 12; i++) ponU(0x80901004 + 4 * i, i ? 152 : 16);
    auto marcador = [] { ctx.gpr[1] = kPila, ctx.gpr[3] = 0x81000000u; func_802CF550(&ctx); return BiznagaMirar(); };
    const BiznagaJuego* j = marcador();
    OK(j && j->serie == 1 && j->rotulo[0] == 16 && j->rotulo[1] == 152 && j->pantalla == 1 && j->banderas == 0xF7F && leeU(0x80901004) == 152);
    ponU(0x80901004, 16), ponU(0x8100009C, 0x805B7EC0), ponU(0x80575468, 0x80902000), ponU(0x8090247C, 85), ponU(0x80902480, 3);
    j = marcador(); OK(j->serie == 2 && j->pantalla == 2 && j->rotulo[5] == 85);
    ponU(0x80901004, 16), ponU(0x8100009C, 0x805B7FC0), ponU(0x8090247C, 94);
    j = marcador(); OK(j->pantalla == 3 && j->rotulo[5] == 152 && !j->dialogo);
    ponU(0x80901004, 16), ponU(0x81013C10 + 0x728, 0x80905000), ponU(0x81013C10 + 0x730, 0x80905000); OK(marcador()->dialogo == 1);
    ponU(0x80901004, 16), ponU(0x81013C10 + 0x730, 0), ponU(0x81013C10 + 0x74C, 0x80905000); OK(marcador()->dialogo == 0);   // aviso suelto
    ponU(0x80901004, 16), ponU(0x8100009C, 0x80123456); OK(marcador()->pantalla == 0);
    // Escena parada: dos actores en ella, uno ya acabó; otro de fuera también pregunta.
    {
        const u32 ev = 0x80A00000, fay = 0x80A01000, link = 0x80A01100, puerta = 0x80A01200, actor = 0x80A02000;
        ponU(0x80575378, ev), ponU(ev + 0x184, 3), memcpy(m(ev + 0x94), "KikwiFi", 8);
        ponU(fay + 4, 0x80A02800), ponU(fay + 0x10, actor), ponU(actor + 8, 0x01370100), ponU(actor + 0x60, 0x81FC6320);   // su tabla, en un REL que `ver` no da
        ponU(fay + 0x40, 0x4D4F5645), ponU(link + 0x40, 0x57414954), ponU(puerta + 0x40, 0x3F3F3F3F);   // MOVE, WAIT, ????
        // Lista de actores del juego: Link, un kikwi cerca y otro actor lejos.
        const u32 nodos = 0x80A04000; const u32 otros[3] = {0x80A05000, 0x80A07000, 0x80A09000}, perfiles[3] = {200, 234, 77};
        ponU(0x805B84FC, nodos);
        for (u32 i = 0; i < 3; i++) { ponU(nodos + 16 * i + 4, i < 2 ? nodos + 16 * i + 16 : 0), ponU(nodos + 16 * i + 8, otros[i]), ponU(otros[i] + 8, perfiles[i] << 16 | 0x100), ponU(otros[i] + 0x60, i == 1 ? 0x81FC7000 : 0x80501C00); ponF(otros[i] + 0xC0, i == 2 ? 9000.f : 100.f * float(i)); }
        ponU(otros[1] + 0x800, 0xC0FFEE);
        ponU(0x8100009C, 0x805B7E00);
        auto pregunta = [](u32 d) { ctx.gpr[1] = kPila, ctx.gpr[3] = d; func_8009CF10(&ctx); return ctx.gpr[3]; };
        auto corre = [&](int n) { const BiznagaJuego* q = nullptr; for (int i = 0; i < n; i++) { ponU(0x80901004, 16); OK(pregunta(fay) == 0x4D4F5645 || n < 0); pregunta(link), pregunta(puerta); q = marcador(); } return q; };
        corre(1); ctx.gpr[3] = link; func_8009D060(&ctx);
        OK(!corre(200)->parada); BiznagaSeguir(); corre(3); OK(!leeU(fay + 0x44));        // antes de tiempo no hace nada
        OK(corre(150)->parada == 1 && !leeU(fay + 0x44));
        BiznagaSeguir(); OK(!corre(1)->parada); corre(20);
        OK(leeU(fay + 0x44) == 1 && leeU(link + 0x44) == 1 && !leeU(puerta + 0x44));      // solo el que faltaba, y una vez
        ponU(fay + 0x40, 0x57414954); ponU(0x80901004, 16); OK(pregunta(fay) == 0x57414954);   // sigue la escena
        // Uno que se queda a medias y ya ni pregunta: se avisa por él, una vez y sin tocar registros.
        for (int i = 0; i < 400; i++) ponU(0x80901004, 16), pregunta(link), marcador();
        const u32 antes = leeU(fay + 0x44); OK(BiznagaMirar()->parada == 1); BiznagaSeguir();
        for (int i = 0; i < 20; i++) ponU(0x80901004, 16), pregunta(link), marcador();
        OK(leeU(fay + 0x44) == antes + 1 && leeU(link + 0x44) == 1);
        for (int i = 0; i < 200; i++) ponU(0x80901004, 16), pregunta(fay), marcador();
        // En el menú de guardar se puede estar lo que se quiera, y → no lo cierra.
        memcpy(m(ev + 0x94), "Save\0\0\0", 8), ponU(fay + 0x40, 0x61637430), ponU(fay + 0x44, 0);
        for (int i = 0; i < 400; i++) { ponU(0x80901004, 16), pregunta(fay); OK(!marcador()->parada); } BiznagaSeguir();
        for (int i = 0; i < 20; i++) ponU(0x80901004, 16), pregunta(fay), marcador(); OK(!leeU(fay + 0x44));
        memcpy(m(ev + 0x94), "KikwiFi", 8);
        // El kikwi que no acaba de girarse: sigue solo a los 4 s. En la charla, a los 10 y sin texto.
        auto cuanto = [&](u32 o, bool texto) { ponU(fay + 0x40, o), ponU(fay + 0x44, 0); for (int i = 1; i < 900; i++) { ponU(0x81013C10 + 0x728, texto ? 0x80905000 : 0), ponU(0x81013C10 + 0x730, texto ? 0x80905000 : 0); ponU(0x80901004, 16), pregunta(fay), pregunta(puerta), marcador(); if (leeU(fay + 0x44)) return i; } return 0; };
        for (int v = 0; v < 2; v++) { int i = cuanto(0x746B746E, false); OK(i > 115 && i < 130); i = cuanto(0x74616C6B, false); OK(i > 295 && i < 310); }
        OK(!cuanto(0x746B746E, true)); OK(!cuanto(0x4D4F5645, false)); OK(!leeU(puerta + 0x44));
        ponU(0x81013C10 + 0x728, 0x80905000), ponU(0x81013C10 + 0x730, 0x80905000); for (int i = 0; i < 400; i++) { ponU(0x80901004, 16); OK(!marcador()->parada); }   // leyendo un texto no está parada
        ponU(0x81013C10 + 0x728, 0), ponU(0x81013C10 + 0x730, 0), ponU(ev + 0x184, 0); for (int i = 0; i < 400; i++) { ponU(0x80901004, 16); OK(!marcador()->parada); }  // ni jugando
    }
    // El giro del kikwi, con las reglas y los números de su código y del registro del 1 de enero (4:22):
    // de Link (94,31°) a Fay (-86,2°), 10° por paso, y a más de 120° de Link (94,6° desde su cabeza) suelta lo que miraba.
    {
        const u32 ev = 0x80A00000, kikwi = 0x80A10000;
        auto gira = [&](u32 estado, u32 modo, u32 marcas, float destino, double& rumbo) {
            ponU(ev + 0x184, estado), ponU(kikwi + 0xA34, 1), ponU(kikwi + 0x608, modo), ponU(kikwi + 0x67C, marcas);
            auto corto = [](double a) { return std::remainder(a, 360.); };
            bool aVista = true; int pasos = 0;
            auto avanza = [&] { if (leeU(kikwi + 0xA34) != 1) return; const double f = corto(destino - rumbo); pasos++; if (std::fabs(f) <= 1820 * 180 / 32768.) rumbo = destino, ponU(kikwi + 0xA34, 2); else rumbo += std::copysign(1820 * 180 / 32768., f); };
            for (int i = 0; i < 60 && leeU(kikwi + 0xA34) == 1; i++) {
                if (aVista && std::fabs(corto(94.6 - rumbo)) > 120.006) { aVista = false; avanza(); ctx.gpr[1] = kPila, ctx.gpr[3] = kikwi; func_80047780(&ctx); }
                if (leeU(kikwi + 0x608)) avanza();
            }
            return pasos;
        };
        double r = 94.31; const bool puesto = !getenv("BIZNAGA_GIRO");
        int n = gira(2, 6, 0xFF9F, -86.2f, r);
        if (puesto) OK(n == 18 && leeU(kikwi + 0xA34) == 2 && leeU(kikwi + 0x608) == 6);
        else printf("  sin el arreglo: %d pasos, mira a %.1f, estado %u\n", n, std::remainder(r, 360.), leeU(kikwi + 0xA34));
        // Fuera de una escena, sin permiso de la escena o sin giro a medias, lo suelta como siempre.
        r = 94.31, gira(0, 6, 0xFF9F, -86.2f, r); OK(!leeU(kikwi + 0x608)); r = 94.31, gira(7, 6, 0xFF9F, -86.2f, r); OK(!leeU(kikwi + 0x608));
        r = 94.31, gira(2, 4, 0xFF9F, -86.2f, r); OK(!leeU(kikwi + 0x608)); r = 94.31, gira(2, 6, 0xFFFF, -86.2f, r); OK(!leeU(kikwi + 0x608));
        ponU(ev + 0x184, 2), ponU(kikwi + 0xA34, 2), ponU(kikwi + 0x608, 6), ctx.gpr[1] = kPila, ctx.gpr[3] = kikwi; func_80047780(&ctx); OK(!leeU(kikwi + 0x608));
        ponU(ev + 0x184, 0);
    }
    paso(); OK(nExec == 1 && !nCruza && !nAparta && !nPon);
    espera(20), paso(true); OK(nExec == 2);
    const float g0 = gira();
    bits = 3, ejeX = 1; for (int i = 0; i < 15; i++) espera(30), paso(i & 1);
    OK(nCruza == 15 && nAparta == 15 && !nPon && radioVisto == 15); OK(std::fabs(gira() - g0) > .5f);
    pared = true, ejeX = 1; float z = -1e9f; for (int i = 0; i < 80; i++) espera(30), paso(), z = std::max(z, leeF(kCam + 16)); OK(z > 40 && z < 100);
    pared = false, ejeX = 0; for (int i = 0; i < 40; i++) espera(30), paso();
    const float g1 = gira(); bits = 1; espera(30), paso(); OK(nPon == 1 && (be32(m(kCam + 0x58)) & 0x4001) == 0x4001);
    for (int i = 0; i < 20; i++) espera(30), paso(); OK(std::fabs(gira() - g1) < .02f && nPon == 1);
    sigue = false, bits = 3, ejeX = 1; const int c = nCruza; const float g2 = gira(); for (int i = 0; i < 10; i++) espera(30), paso(); OK(nCruza == c && std::fabs(gira() - g2) < .001f);
    sigue = true;
    // Lo que cuesta.
    auto mide = [](int n) { const long long t = ahoraNs(); for (int i = 0; i < n; i++) ctx.gpr[1] = kPila, ctx.gpr[3] = kCam, func_8007EAD0(&ctx); return double(ahoraNs() - t) / n; };
    bits = 1, ejeX = 0, espera(600), mide(1000); const double sin = mide(200000); bits = 3, ejeX = .5f; const double con = mide(200000);
    printf("  en esta PC: %.0f ns por paso sin L1 y %.0f ns con L1, con colisiones de mentira\n", sin, con);
    puts(malos ? "FALLOS" : "TODO BIEN");
    return malos != 0;
}
#endif
