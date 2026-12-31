// Prueba del mando sin el juego: el código real (captura de SDL, cola, KPAD virtual) con
// un reloj de mentira, un Link de mentira y un lector que mira la salida como el juego.
//   bash scripts/probar_mando.sh
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "sdl_falso.h"
struct CpuContext { uint32_t gpr[32]; };
static std::vector<uint8_t> M(0x1800000);
namespace Memory {
uint8_t* GetPointer(uint32_t a, uint32_t) { return a >= 0x80000000 && a < 0x81800000 ? &M[a - 0x80000000] : nullptr; }
void Write32(uint32_t a, uint32_t v) { auto* p = GetPointer(a, 4); p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }
void Write8(uint32_t a, uint8_t v) { *GetPointer(a, 1) = v; }
}
struct TranslatedFunctionRegistry { static void* FindByAddressPtr(uint32_t) { return nullptr; } };
void InvokeIndirectCpu(uint32_t, CpuContext*) {}
static bool selector = false;
extern "C" bool TunaSS_FileSelect() { return selector; }
// Lo que pad.cpp ya tiene alrededor de la captura.
static std::mutex g_padMutex;
static SDL_GameController mandoReal;
static SDL_GameController* g_ports[4] = {&mandoReal};
static bool g_swapAB = [] { const char* s = std::getenv("TUNA_PAD_SWAP_AB"); return s && std::strcmp(s, "0") != 0; }();
static bool g_keyboard = true;
static int InstanceId(SDL_GameController* p) { return p->id; }
#include "tuna_ss_input.h"
#include "captura.inc"
#include "acceso.inc"
#include "remoto.inc"

namespace {
constexpr uint32_t A = 0x80500000, S = 0x80600000, SDA = 0x80580000;
CpuContext ctx{};
int malos = 0, dichas = 0;
#define OK(x) do { if (!(x)) { malos++; if (dichas++ < 40) printf("  FALLA línea %d: %s\n", __LINE__, #x); } } while (0)
float F(uint32_t a) { uint32_t u = SSBe32(Memory::GetPointer(a, 4)); float f; memcpy(&f, &u, 4); return f; }
uint32_t U(uint32_t a) { return SSBe32(Memory::GetPointer(a, 4)); }
void accion(uint32_t v) { Memory::Write32(A + 0x36c, v); }
void estado(uint32_t v) { Memory::Write32(A + 0x348, v); }
void banderas(uint32_t v) { Memory::Write32(A + 0x364, v); }
void montura(int v) { Memory::Write8(A + 0x339, uint8_t(v)); }

// ---- lo que el juego vería en cada lectura
struct Visto { int cortes[8]{}, estocadas = 0, giroH = 0, giroV = 0, remates = 0, escudo = 0, aleteos = 0; std::map<uint32_t, int> pulsos;
    int total() const { int t = estocadas + giroH + giroV + remates; for (int c : cortes) t += c; return t; }
    int cortesTodos() const { int t = 0; for (int c : cortes) t += c; return t; } } v;
float yawA = 0, pitchA = 0;
int quieto = 0, quietoFs = 0, quietoAle = 0;
uint32_t ultimoGesto = 0;
void mirar() {
    const uint32_t trig = U(S + kTrig);
    for (int i = 0; i < 16; i++) if (trig >> i & 1) v.pulsos[1u << i]++;
    const V3 z{F(S + kMplsZ), F(S + kMplsZ + 4), F(S + kMplsZ + 8)};
    const float pitch = std::asin(std::max(-1.f, std::min(1.f, z.y))), yaw = g.yaw;
    const float dp = pitch - pitchA, dy = yaw - yawA;
    pitchA = pitch, yawA = yaw;
    const V3 fs{F(S + kFsAcc), F(S + kFsAcc + 4) + 1, F(S + kFsAcc + 8)};
    // Aceleración sin la gravedad que marca la postura.
    const float cp = std::cos(g.pitch);
    const V3 a{-F(S + kAcc) - cp * std::sin(g.roll), -F(S + kAcc + 4) - cp * std::cos(g.roll), -F(S + kAcc + 8) - std::sin(g.pitch)};
    if (quieto) quieto--;
    if (quietoFs) quietoFs--;
    if (quietoAle) quietoAle--;
    const bool dos = std::fabs(fs.x) + std::fabs(fs.y) + std::fabs(fs.z) > 2 && std::fabs(a.x) + std::fabs(a.y) + std::fabs(a.z) > 2;
    if (dos) {
        if (!quieto) { ultimoGesto = reloj; (std::fabs(fs.z) > 2 ? v.remates : std::fabs(fs.y) > 2 ? v.giroV : v.giroH)++; }
        quieto = 3;
        return;
    }
    if (std::fabs(fs.x) > 2) { if (!quietoFs) v.escudo++, ultimoGesto = reloj; quietoFs = 4; }
    if (n.mode == Mode::Bird && std::fabs(a.y) > 2) { if (!quietoAle) v.aleteos++; quietoAle = 5; }
    if (n.mode != Mode::Foot) return;
    if (std::fabs(a.z) > 2) { if (!quieto) v.estocadas++, ultimoGesto = reloj; quieto = 3; return; }
    if (!quieto && dp * dp + dy * dy > .3f * .3f) {
        v.cortes[(int(std::lround(std::atan2(dp, -dy) * 4 / kPi)) + 8) % 8]++;
        ultimoGesto = reloj;
        quieto = 3;
    }
}
// ---- el tiempo: SDL entrega cada `tPinta` ms, el juego lee cada `tJuego`
int tPinta = 1, tJuego = 33, lecturas = 1;
uint32_t sigPinta = 0, sigJuego = 0;
std::vector<SDL_Event> cola;
std::function<void()> juego;   // un juego de mentira que mira cada lectura
void entregar() {
    for (auto& e : cola) { e.common.timestamp = reloj; std::lock_guard<std::mutex> l(g_padMutex); SSEventLocked(e); }   // SDL sella al recoger
    cola.clear();
    std::lock_guard<std::mutex> l(g_padMutex);
    TunaSS_CaptureRawLocked(g_ports[0]);
}
void ms(int k) {
    while (k--) {
        reloj++;
        if (reloj >= sigPinta) entregar(), sigPinta = reloj + tPinta;
        if (reloj >= sigJuego) {
            sigJuego = reloj + tJuego;
            for (int i = 0; i < lecturas; i++) { ctx.gpr[13] = SDA; ReadImpl(&ctx, 0, S, 1, 0); mirar(); if (juego) juego(); }
        }
    }
}
// ---- el mando físico, por letras
enum Tecla { tA, tB, tX, tY, L1, R1, L2, R2, L3, R3, ARR, ABA, IZQ, DER, START, SELECT };
bool xbox = false;
void eje(int i, float f) { SDL_Event e; e.type = SDL_CONTROLLERAXISMOTION; e.caxis.axis = uint8_t(i); e.caxis.value = mandoReal.eje[i] = Sint16(f * 32767); cola.push_back(e); }
void tecla(Tecla t, bool baja) {
    if (t == L2 || t == R2) return eje(t == L2 ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT, baja ? 1 : 0);
    int b = 0;
    switch (t) {
    case tA: b = xbox ? SDL_CONTROLLER_BUTTON_A : SDL_CONTROLLER_BUTTON_B; break;
    case tB: b = xbox ? SDL_CONTROLLER_BUTTON_B : SDL_CONTROLLER_BUTTON_A; break;
    case tX: b = xbox ? SDL_CONTROLLER_BUTTON_X : SDL_CONTROLLER_BUTTON_Y; break;
    case tY: b = xbox ? SDL_CONTROLLER_BUTTON_Y : SDL_CONTROLLER_BUTTON_X; break;
    case L1: b = SDL_CONTROLLER_BUTTON_LEFTSHOULDER; break;
    case R1: b = SDL_CONTROLLER_BUTTON_RIGHTSHOULDER; break;
    case L3: b = SDL_CONTROLLER_BUTTON_LEFTSTICK; break;
    case R3: b = SDL_CONTROLLER_BUTTON_RIGHTSTICK; break;
    case ARR: b = SDL_CONTROLLER_BUTTON_DPAD_UP; break;
    case ABA: b = SDL_CONTROLLER_BUTTON_DPAD_DOWN; break;
    case IZQ: b = SDL_CONTROLLER_BUTTON_DPAD_LEFT; break;
    case DER: b = SDL_CONTROLLER_BUTTON_DPAD_RIGHT; break;
    case START: b = SDL_CONTROLLER_BUTTON_START; break;
    default: b = SDL_CONTROLLER_BUTTON_BACK;
    }
    SDL_Event e; e.type = baja ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP; e.cbutton.button = uint8_t(b);
    mandoReal.boton[b] = baja; cola.push_back(e);
}
void der(float x, float y) { eje(SDL_CONTROLLER_AXIS_RIGHTX, x); eje(SDL_CONTROLLER_AXIS_RIGHTY, -y); }
void izq(float x, float y) { eje(SDL_CONTROLLER_AXIS_LEFTX, x); eje(SDL_CONTROLLER_AXIS_LEFTY, -y); }
void toque(Tecla t, int d = 60) { tecla(t, true); ms(d); tecla(t, false); }
void limpiar() {
    for (int t = tA; t <= SELECT; t++) if (t == L2 || t == R2 || mandoReal.boton[0] || true) tecla(Tecla(t), false);
    der(0, 0); izq(0, 0); accion(0); estado(0); banderas(0x90081185); montura(0); selector = false;
    ms(1500);
    toque(DER, 400);   // por si quedó un modo a mano: → + A
    ms(100); tecla(DER, true); ms(350); tecla(tA, true); ms(80); tecla(tA, false); tecla(DER, false); ms(1200);
    v = {};
}
uint32_t hold() { return U(S + kHold); }
void parte(const char* t) { printf("%-52s", t); fflush(stdout); dichas = 0; }
void fin(int antes) { printf("%s\n", malos == antes ? "bien" : "MAL"); }
#define PARTE(t) for (int antes_ = malos, una_ = (parte(t), limpiar(), 1); una_; una_ = 0, fin(antes_))
void link() { Memory::Write32(A + 8, 0x00c80100); Memory::Write32(A + 0x60, 0x80500800); Memory::Write32(SDA + 0x100, A); banderas(0x90081185); }

void flick(int d, int dentro = 90) { der(std::cos(d * kPi / 4), std::sin(d * kPi / 4)); ms(dentro); der(0, 0); }

void dolphin() {
    PARTE("botones a pie") {
        tecla(L2, true); ms(100); OK(hold() == kWZ); tecla(L2, false); ms(80);
        tecla(L1, true); ms(100); OK(hold() == kWC); tecla(L1, false); ms(80);
        tecla(tB, true); ms(100); OK(hold() == kWB); tecla(tB, false); ms(80);
        tecla(tA, true); izq(0, 1); ms(100); OK(hold() == kWA && F(S + kFsStick + 4) > .9f); tecla(L2, true); ms(80); OK(hold() == (kWA | kWZ)); tecla(L2, false); tecla(tA, false); izq(0, 0); ms(80);
        toque(IZQ, 200); ms(100); OK(v.pulsos[kWMinus] == 1 && v.pulsos[kWB] == 1 && !v.pulsos[kW1] && !v.pulsos[kWLeft]);
        tecla(L3, true); ms(250); OK(hold() == kWMinus); tecla(L3, false); ms(100); OK(!hold());
        toque(ABA); ms(80); OK(v.pulsos[kWDown] == 1); toque(R3, 200); ms(150);
        OK(!v.total() && !v.escudo);
        toque(START); ms(80); OK(v.pulsos[kW1] == 1 && n.mode == Mode::Menu); v = {}; tecla(IZQ, true); ms(200); OK(hold() == kWLeft && !v.pulsos[kWMinus]); tecla(IZQ, false); ms(80); v.pulsos[kW1] = 1; toque(START); ms(80); OK(v.pulsos[kW1] == 2 && n.mode == Mode::Foot);
        toque(SELECT); ms(80); OK(v.pulsos[kWPlus] == 1 && n.mode == Mode::Menu); toque(tB); ms(80); OK(n.mode == Mode::Foot);
        toque(DER, 80); ms(80); OK(v.pulsos[kW2] == 1); toque(DER, 80); ms(80); OK(v.pulsos[kW2] == 2);
    }
    PARTE("estocada, escudo y giro: uno por orden") {
        for (int i = 0; i < 10; i++) toque(tX, 200), ms(400);
        OK(v.estocadas == 10 && v.total() == 10 && !v.escudo);
        tecla(L2, true); ms(100); toque(tX, 200); ms(400); OK(v.estocadas == 11); tecla(L2, false); ms(100); v = {};
        for (int i = 0; i < 10; i++) toque(tY, 200), ms(400);
        OK(v.escudo == 10 && !v.total()); v = {};
        for (int i = 0; i < 10; i++) toque(R1, 200), ms(500);
        OK(v.giroH == 10 && v.total() == 10 && !v.escudo);
    }
    PARTE("ocho direcciones, diez veces cada una") {
        for (int k = 0; k < 10; k++) for (int d = 0; d < 8; d++) { const int c = v.cortes[d]; flick(d, 60 + 37 * k); ms(700); OK(v.cortes[d] == c + 1); }
        printf("[%d de 80] ", v.cortesTodos()); OK(v.total() == 80);
        v = {}; for (int d = 0; d < 8; d++) if (d != 2) { der(std::cos(d * kPi / 4), std::sin(d * kPi / 4)); ms(3000); der(0, 0); ms(800); } OK(v.total() == 7);
    }
    PARTE("giro vertical y remate en cualquier orden") {
        for (int orden = 0; orden < 2; orden++) for (int hueco : {0, 5, 15, 25}) for (int fase = 0; fase < 33; fase += 4) {
            v = {}; ms(fase);
            if (orden) { tecla(R1, true); ms(hueco); der(0, -1); } else { der(0, -1); ms(hueco); tecla(R1, true); }
            ms(200); tecla(R1, false); der(0, 0); ms(700); OK(v.giroV == 1 && v.total() == 1);
            v = {}; tecla(L2, true); ms(100 + fase);
            if (orden) { tecla(R1, true); ms(hueco); der(0, -1); } else { der(0, -1); ms(hueco); tecla(R1, true); }
            ms(200); tecla(R1, false); der(0, 0); tecla(L2, false); ms(700); OK(v.remates == 1 && v.total() == 1);
        }
        v = {}; tecla(L2, true); der(0, -1); tecla(R1, true); ms(200); tecla(R1, false); der(0, 0); tecla(L2, false); ms(700); OK(v.remates == 1 && v.total() == 1);
        v = {}; tecla(L2, true); ms(80); der(0, 1); tecla(R1, true); ms(200); tecla(R1, false); der(0, 0); tecla(L2, false); ms(700); OK(v.giroV == 1 && v.total() == 1);
    }
    PARTE("R2: rayo y postura") {
        tecla(R2, true); ms(1200); OK(pitchA > 1.4f && !v.total()); estado(1u << 20); ms(200); tecla(R2, false); ms(800); OK(pitchA > 1.4f);
        toque(tY); ms(300); OK(v.escudo == 1 && pitchA > 1.4f); flick(6); ms(60); OK(v.cortes[6] == 1); estado(0); ms(900); OK(v.total() == 1 && std::fabs(pitchA) < .1f);
        v = {}; der(1, 0); ms(10); tecla(R2, true); ms(60); v = {};
        for (int i = 0; i < 200; i++) { der(std::cos(i * .1f), std::sin(i * .1f)); ms(20); } OK(!v.estocadas && !v.giroH && !v.giroV && !v.remates); OK(n.posture && !g.sw.len);
        der(0, 0); ms(60); tecla(R2, false); ms(900); v = {}; ms(500); OK(!v.total());
        // el stick sostenido arriba también la alza, sin otro corte
        der(0, 1); ms(2500); OK(v.total() == 1 && pitchA > 1.4f); der(0, 0); ms(1000);
    }
    PARTE("clics: L3 + R3 no hace nada más") {
        for (int orden = 0; orden < 2; orden++) for (int hueco : {0, 30, 80, 110}) for (int suelta = 0; suelta < 2; suelta++) {
            n.mode = Mode::Auto; v = {}; tecla(orden ? L3 : R3, true); ms(hueco); tecla(orden ? R3 : L3, true); ms(300);
            tecla(suelta ? L3 : R3, false); ms(120); tecla(suelta ? R3 : L3, false); ms(300); OK(!v.pulsos[kWMinus] && !v.total());
        }
        v = {}; toque(L3, 40); ms(200); OK(v.pulsos[kWMinus] == 1);
        v = {}; tecla(L3, true); ms(400); toque(R3, 80); ms(200); OK(hold() == kWMinus && v.pulsos[kWMinus] == 1); tecla(L3, false); ms(200);
    }
    PARTE("mira") {
        estado(0x40000); ms(200); OK(n.mode == Mode::Aim); der(1, .5f); ms(400); OK(g.yaw < -.1f && g.pitch > .02f); der(0, 0); ms(200); const float y0 = g.yaw; ms(300); OK(g.yaw == y0);
        tecla(R3, true); ms(250); OK(g.yaw == 0 && g.pitch == 0); tecla(R3, false); ms(100); OK(!v.total() && !v.pulsos[kWMinus]);
        tecla(R2, true); ms(100); OK(hold() == kWA); tecla(R2, false); ms(100); tecla(L2, true); ms(100); OK(hold() == kWZ); tecla(L2, false); ms(100);
        v = {}; toque(tX); ms(100); OK(!v.total());
    }
    PARTE("ruedas") {
        // ← con la rueda de B abierta no mete un − en medio.
        tecla(tB, true); ms(160); estado(0x80); ms(60); v = {}; toque(IZQ, 200); ms(60); OK(!v.pulsos[kWMinus] && hold() == kWB); tecla(tB, false); estado(0); ms(300); v = {};
        for (Tecla t : {tB, IZQ, L3}) {
            tecla(t, true); ms(160); estado(t != tB ? 0x100 : 0x80); ms(60); OK(n.mode == Mode::Wheel); OK(hold() == uint32_t(t != tB ? kWMinus : kWB));
            der(-.7f, .7f); ms(150); const float y = g.yaw, p = g.pitch; OK(y > .3f && p > .2f); tecla(t, false); der(.3f, -.3f); ms(40); OK(g.yaw == y && g.pitch == p);
            der(-.9f, .3f); estado(0); v = {}; ms(900); OK(n.mode == Mode::Foot && !v.total()); der(0, 0); ms(300); flick(0); ms(500); OK(v.cortes[0] == 1 && v.total() == 1);
        }
        tecla(L1, true); ms(100); estado(1u << 23); izq(1, 0); ms(150); OK(g.yaw < -.4f && F(S + kFsStick) == 0); izq(0, 0); der(-1, 0); ms(150); OK(g.yaw > .4f); der(0, 0); tecla(L1, false); estado(0); ms(300);
    }
    PARTE("nada residual al cambiar de modo") {
        const struct { std::function<void()> a, b; } pasos[] = {
            {[] { selector = true; }, [] { selector = false; }}, {[] { estado(0x80); }, [] { estado(0x40000); }},
            {[] { estado(0x40000); }, [] { estado(0); }}, {[] { montura(2); }, [] { montura(0); }}, {[] { banderas(0x40000); }, [] { banderas(0x90081185); }}};
        for (auto& p : pasos) for (int d = 0; d < 8; d++) for (int r2 = 0; r2 < 2; r2++) {
            p.a(); ms(200); der(std::cos(d * kPi / 4), std::sin(d * kPi / 4)); if (r2) tecla(R2, true); ms(150); p.b(); ms(50); v = {}; const float y = g.yaw, q = g.pitch; ms(900);
            OK(!v.total() && !v.escudo && !v.pulsos[kWA]); if (n.mode == Mode::Aim) OK(g.yaw == y && g.pitch == q); OK(n.mode != Mode::Foot || std::fabs(g.pitch) < .05f);
            der(0, 0); if (r2) tecla(R2, false); estado(0); ms(700);
        }
    }
    PARTE("título y elegir partida, con Link de fondo") {
        selector = true; ms(200);                                   // Link sigue ahí, a pie
        const float x0 = F(S + kPos), y0 = F(S + kPos + 4);
        der(1, 0); ms(300); der(0, 0); ms(300); const float x1 = F(S + kPos); OK(x1 > x0 + .15f);
        ms(500); OK(F(S + kPos) == x1);                             // al soltar se queda
        der(0, -1); ms(300); der(0, 0); ms(300); OK(std::fabs(F(S + kPos + 4) - y0) > .15f);
        OK(!v.total() && !v.escudo); v = {};
        toque(tA); ms(100); OK(v.pulsos[kWA] == 1 && F(S + kPos) == x1); toque(tB); ms(100); OK(v.pulsos[kWB] == 1);
        toque(IZQ); toque(ARR); ms(100); OK(v.pulsos[kWLeft] == 1 && v.pulsos[kWUp] == 1 && !v.pulsos[kWMinus]);
        selector = false; ms(400); v = {}; OK(n.mode == Mode::Foot);  // empieza la partida
        toque(tX, 200); ms(400); OK(v.estocadas == 1); flick(0); ms(700); OK(v.cortes[0] == 1);
    }
    PARTE("vuelo y agua") {
        montura(2); ms(200); OK(n.mode == Mode::Bird); for (int i = 0; i < 10; i++) toque(tA, 150), ms(350); OK(v.aleteos == 10 && !v.pulsos[kWA]);
        tecla(tB, true); ms(80); OK(hold() == kWB); tecla(tB, false); der(1, 0); ms(400); OK(g.roll > .9f); der(0, 1); ms(400); OK(g.pitch > .9f && std::fabs(g.roll) < .1f); der(0, 0); izq(1, 0); ms(400); OK(std::fabs(g.roll) < .05f && F(S + kFsStick) > .9f); izq(0, 0);
        montura(0); banderas(0x40000); ms(300); OK(n.mode == Mode::Swim); v = {}; toque(tY); ms(200); OK(v.escudo == 1); tecla(tA, true); der(0, -1); ms(400); OK(hold() == kWA && g.pitch < -.9f); tecla(tA, false); der(0, 0);
    }
    PARTE("salir y atajos con la derecha") {
        tecla(START, true); ms(40); tecla(SELECT, true); ms(200); OK(!hold()); const int s = salidas; ms(1500); OK(salidas == s + 1); tecla(START, false); tecla(SELECT, false); ms(300);
        v = {}; tecla(DER, true); ms(300); tecla(ABA, true); ms(200); OK(hold() == kWMinus); tecla(ABA, false); ms(100); OK(!hold()); tecla(DER, false); ms(150); OK(!v.pulsos[kW2] && !v.pulsos[kWDown] && !v.pulsos[kWRight]);
        tecla(DER, true); ms(300); tecla(tB, true); ms(100); OK(n.mode == Mode::Bomb && !hold()); tecla(tB, false); tecla(DER, false); ms(100);
        tecla(DER, true); ms(300); tecla(tA, true); ms(100); tecla(tA, false); tecla(DER, false); ms(100); OK(n.forced == Mode::Auto && n.mode == Mode::Foot && !v.pulsos[kWA]);
    }
    PARTE("foco, desconexión y reconexión") {
        for (int caso = 0; caso < 2; caso++) {
            tecla(tB, true); tecla(L2, true); der(1, 0); ms(100); ms(600); v = {}; SDL_Event e;
            if (caso) { e.type = SDL_CONTROLLERDEVICEREMOVED; cola.push_back(e); ms(2); g_ports[0] = nullptr; ms(200); OK(!hold()); }
            else { e.type = SDL_WINDOWEVENT; e.window.event = SDL_WINDOWEVENT_FOCUS_LOST; cola.push_back(e); ms(2); }
            if (caso) g_ports[0] = &mandoReal;
            ms(300); OK(!v.total()); if (!caso) OK(!hold());
            tecla(tB, false); tecla(L2, false); der(0, 0); ms(300); OK(!hold() && !v.total()); flick(4); ms(600); OK(v.cortes[4] == 1 && v.total() == 1); toque(tX); ms(400); OK(v.estocadas == 1);
        }
        selector = true; ms(100); der(1, 1); ms(200); const float x = n.menu.x; OK(x > .05f); SDL_Event e; e.type = SDL_WINDOWEVENT; e.window.event = SDL_WINDOWEVENT_FOCUS_LOST; cola.push_back(e); ms(40); const float x1 = n.menu.x; ms(300); OK(n.menu.x == x1); der(0, 0); selector = false; ms(100);
    }
    PARTE("espada de la piedra (acción 9b)") {
        accion(0x9b); banderas(0x80006101); ms(600); OK(n.mode == Mode::Pull && pitchA < -1.4f);
        tecla(R2, true); ms(33 * 60); banderas(0x80006001); ms(33 * 60); banderas(0x80006101); ms(1000); OK(n.out && pitchA > 1.4f);
        accion(0); banderas(0x90081185); ms(1500); OK(n.mode == Mode::Foot && pitchA > 1.4f && !v.cortesTodos()); tecla(R2, false);
    }
}

// La misma secuencia con SDL y el juego a distinto ritmo.
struct Res { Visto v; float x, y; double lat; int nLat; };
Res secuencia(int pinta, int juego, int lec) {
    tPinta = pinta, tJuego = juego, lecturas = lec; limpiar();
    double lat = 0; int k = 0;
    auto med = [&](auto f) { const uint32_t t = reloj; ultimoGesto = 0; f(); ms(900); if (ultimoGesto) lat += ultimoGesto - t, k++; };
    for (int d = 0; d < 8; d++) med([&] { flick(d, 60); });
    for (int i = 0; i < 4; i++) med([&] { toque(tX, 30); }), med([&] { toque(tY, 30); }), med([&] { toque(R1, 30); });
    for (int i = 0; i < 4; i++) med([&] { tecla(L2, true); der(0, -1); tecla(R1, true); ms(60); tecla(R1, false); der(0, 0); tecla(L2, false); });
    Res r{v, 0, 0, k ? lat / k : 0, k};
    selector = true; ms(300); toque(R3, 200); ms(300); der(.7f, .45f); ms(500); der(0, 0); ms(300); r.x = n.menu.x, r.y = n.menu.y; selector = false; ms(200);
    return r;
}
void ritmos() {
    PARTE("mismo resultado a distinto ritmo") {
        printf("\n    imagen  juego  lecturas | cortes estoc. escudo giros remates | cursor          | espera media\n");
        const struct { int p, j, l; const char* t; } casos[] = {{1, 33, 1, ""}, {33, 33, 1, ""}, {50, 33, 1, ""}, {67, 33, 1, ""}, {100, 33, 1, ""},
            {33, 50, 1, ""}, {50, 50, 1, ""}, {67, 67, 1, ""}, {100, 100, 1, ""}, {50, 33, 2, "dos lecturas"}, {250, 50, 1, "ráfagas de 250 ms"}};
        for (auto& c : casos) {
            Res r = secuencia(c.p, c.j, c.l);
            printf("    %4d ms %4d ms %4d     | %4d %6d %6d %5d %6d   | %.3f, %.3f    | %3.0f ms %s\n", c.p, c.j, c.l, r.v.cortesTodos(), r.v.estocadas, r.v.escudo, r.v.giroH + r.v.giroV, r.v.remates, r.x, r.y, r.lat, c.t);
            for (int d = 0; d < 8; d++) OK(r.v.cortes[d] == 1);
            // El cursor puede variar lo que dura una entrega y una lectura al empezar y al soltar.
            if (c.p <= 100) OK(std::fabs(r.x - .312f) < .7f * 1.05f * .001f * float(c.p + c.j) + .02f);
            OK(r.v.estocadas == 4 && r.v.escudo == 4 && r.v.giroH == 4 && !r.v.giroV && r.v.remates == 4);
        }
        tPinta = 1, tJuego = 33, lecturas = 1;
        printf("%52s", "");
    }
}
void depurador() {
    PARTE("con el depurador, L3 y R3 son suyos") {
        tecla(L3, true); ms(300); OK(!hold()); tecla(L3, false); toque(R3, 200); ms(200); OK(!v.total() && !v.pulsos[kWMinus]);
        tecla(DER, true); ms(300); tecla(ABA, true); ms(100); OK(hold() == kWMinus); tecla(ABA, false); tecla(DER, false); ms(200);
        tecla(IZQ, true); ms(200); OK(hold() == kWMinus); tecla(IZQ, false); ms(200); OK(!hold());
        estado(0x40000); ms(200); der(1, 0); ms(300); der(0, 0); ms(100); OK(g.yaw < -.05f); tecla(DER, true); ms(300); tecla(ARR, true); ms(100); OK(g.yaw == 0 && !hold()); tecla(ARR, false); tecla(DER, false); ms(100); OK(!v.pulsos[kW2] && !v.pulsos[kWUp]);
    }
}
void clasico() {
    PARTE("clásico: los botones de siempre") {
        tecla(L1, true); ms(100); OK(hold() == kWZ); tecla(L1, false); ms(80); tecla(tX, true); ms(100); OK(hold() == kWC); tecla(tX, false); ms(80); tecla(L2, true); ms(100); OK(hold() == kWB); tecla(L2, false); ms(80);
        tecla(SELECT, true); ms(100); OK(hold() == kWMinus); tecla(SELECT, false); ms(80);
        v = {}; toque(R3); ms(400); OK(v.estocadas == 1 && v.total() == 1); toque(R1); ms(300); OK(v.escudo == 1); toque(tY); ms(500); OK(v.giroH == 1); toque(L3); ms(500); OK(v.giroV == 1 && v.total() == 3);
        tecla(L1, true); ms(60); toque(L3); ms(500); OK(v.remates == 1); tecla(L1, false); toque(IZQ); ms(80); OK(v.pulsos[kW1] == 1); toque(IZQ); ms(80); toque(START); ms(80); OK(v.pulsos[kWPlus] == 1); toque(START); ms(100);
        v = {}; for (int d = 0; d < 8; d++) { flick(d); ms(700); OK(v.cortes[d] == 1); } OK(v.total() == 8);
        montura(2); ms(200); izq(1, 0); ms(400); OK(g.roll > .9f); izq(0, 0); montura(0);
    }
}
// ---- grabar la entrada a la partida y repetirla (ss_guion.inc)
volatile std::sig_atomic_t cerrado = 0;
void sitio(float x, float z) { auto w = [](uint32_t a, float f) { uint32_t u; memcpy(&u, &f, 4); Memory::Write32(a, u); }; w(A + 0xc0, x); w(A + 0xc8, z); }
// Título con Link de fondo, pantalla de archivos con el puntero, carga y partida.
struct Mundo {
    int carga; float x; uint32_t t0 = reloj; int fase = 0, aciertos = 0, errores = 0, toquesA = 0; bool habia = false;
    void hay(bool b) { if (b) Memory::Write32(SDA + 0x100, A); else Memory::Write32(SDA + 0x100, 0); }
    void operator()() {
        const uint32_t t = reloj - t0, trig = U(S + kTrig);
        const float px = F(S + kPos), py = F(S + kPos + 4);
        if (trig & kWA) toquesA++;
        switch (fase) {
        case 0: if (t > uint32_t(1500 + carga)) hay(true), fase = 1, t0 = reloj; break;                                  // aviso y carga
        case 1: if (trig & kWA) (t > 1500 ? (fase = 2, aciertos++) : errores++), t0 = reloj; break;                       // título
        case 2: if (trig & kWA) { if (t > 800 && std::fabs(px - .5f) < .12f && std::fabs(py - .3f) < .12f) fase = 3, aciertos++, t0 = reloj; else errores++; } break;
        case 3: if (trig & kWA) { if (t > 500) hay(false), fase = 4, aciertos++, t0 = reloj; else errores++; } break;       // «empezar»
        case 4: if (t > uint32_t(2000 + 2 * carga)) hay(true), sitio(x, -400), fase = 5, t0 = reloj; break;
        }
    }
};
int guionGraba() {
    Mundo m{0, 500}; m.hay(false); sitio(0, 0);
    juego = [&] { m(); };
    ms(5000); toque(tA, 90); ms(1500);
    toque(SELECT, 90); ms(400);                       // el panel que da el puntero
    der(1, 0); for (int i = 0; i < 4000 && F(S + kPos) < .47f; i++) ms(1); der(0, 0); ms(200);
    der(0, -1); for (int i = 0; i < 4000 && std::fabs(F(S + kPos + 4)) < .27f; i++) ms(1); der(0, 0); ms(300);
    printf("puntero %.2f %.2f\n", F(S + kPos), F(S + kPos + 4));
    toque(tA, 70); ms(1200); toque(tA, 70);
    ms(9000); tecla(START, true); ms(120); tecla(SELECT, true); ms(1700);
    printf("fase %d aciertos %d errores %d salidas %d\n", m.fase, m.aciertos, m.errores, salidas);
    return !(m.fase == 5 && m.aciertos == 3 && !m.errores);
}
int guionRepite(int lee, int carga, float x, bool estorbo) {
    std::signal(SIGTERM, [](int) { cerrado = 1; });
    Mundo m{carga, x}; m.hay(false); sitio(0, 0); tJuego = lee;
    juego = [&] { m(); };
    const uint32_t t0 = reloj;
    while (!cerrado && reloj - t0 < 400000) { ms(10); if (estorbo && reloj % 700 < 10) toque(tA, 60), izq(1, 0); }
    printf("lee cada %3d ms, carga +%4d: fase %d, aciertos %d, errores %d, %u s, %s\n", lee, carga, m.fase, m.aciertos, m.errores, (reloj - t0) / 1000, cerrado ? "cerrado" : "SIN CERRAR");
    return !(m.fase == 5 && m.aciertos == 3 && !m.errores && m.toquesA == 3 && cerrado);
}
} // namespace

int main(int c, char** a) {
    const std::string que = c > 1 ? a[1] : "arranque";
    xbox = !TunaSS_LayoutNintendo();
    if (que.rfind("guion", 0) == 0) { link(); return que == "guion-graba" ? guionGraba() : guionRepite(std::atoi(a[2]), std::atoi(a[3]), float(std::atof(a[4])), c > 5); }
    link(); ms(500);
    const int e = BiznagaControles();
    if (que == "arranque") {
        // Con las letras de cada mando, qué botón fija objetivo: es lo que distingue los esquemas.
        tecla(L2, true); ms(120); const uint32_t con2 = hold(); tecla(L2, false); ms(120); tecla(L1, true); ms(120); const uint32_t con1 = hold(); tecla(L1, false); ms(120);
        v = {}; toque(tX); ms(400); const int es = v.estocadas; v = {}; toque(tY); ms(400); const int esc = v.escudo;
        estado(0x40000); ms(200); der(1, 0); ms(300); der(0, 0); ms(100); const bool movio = g.yaw != 0; toque(R3, 200); ms(200); const bool centro = movio && g.yaw == 0;
        printf("L2=%s L1=%s X=%s Y=%s R3=%s\n", con2 == kWZ ? "fija" : con2 == kWB ? "B" : "?", con1 == kWZ ? "fija" : con1 == kWC ? "C" : "?", es == 1 ? "estocada" : "?", esc == 1 ? "escudo" : "?", centro ? "recentra" : "?");
        return 0;
    }
    if (que == "depurador") depurador();
    else if (e == 2) dolphin(), ritmos();
    if (e == 1) clasico();
    printf("%s\n", malos ? "FALLOS" : "TODO BIEN");
    return malos != 0;
}
