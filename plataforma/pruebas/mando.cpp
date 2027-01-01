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
// Los rótulos de los botones, por el mismo código que en la consola (biznaga/src/marcador.h).
// sinRotulos: disco sin dirección confirmada.
static const bool sinRotulos = std::getenv("PRUEBA_SIN_ROTULOS") != nullptr;
#define BiznagaJuego JuegoPuente
#include "../../biznaga/src/marcador.h"
#undef BiznagaJuego
struct BiznagaJuego;
static JuegoPuente visto{};
static int seguidas = 0; static uint32_t escenaParada = 0;
extern "C" void BiznagaSeguir() { seguidas++; escenaParada = 0; }
extern "C" const BiznagaJuego* BiznagaMirar() { return sinRotulos || !visto.serie ? nullptr : reinterpret_cast<const BiznagaJuego*>(&visto); }
// Lo que pad.cpp ya tiene alrededor de la captura.
static std::mutex g_padMutex;
static SDL_GameController mandoReal;
static SDL_GameController* g_ports[4] = {&mandoReal};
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
// Un paso del juego después de leer el mando: los actores ponen sus rótulos, pasa el marcador
// (aquí se copian) y los borra. La lectura siguiente nunca encuentra la tabla puesta.
constexpr uint32_t TABLA = 0x80521000, AVISO = 0x80523000, CONTROL = 0x80700000, NORMAL = 0x805B7E00;
uint32_t quiere[kRotulos], avisoQue = 94, avisoIcono = 41, pantalla = 0, ventana = 0, permite = ~0u;   // pantalla: 0 Normal, 1-4 inventario, 5-8 mapa
bool obedece = false, marcadorVivo = true;   // obedece: 1 y + abren y cierran de verdad
void ms(int k);
void rotulo(int boton, uint32_t v = kNada) { quiere[boton] = v; ms(70); }   // el juego lo pone en un paso y el mando lo ve en el siguiente
void rotulos() { for (auto& q : quiere) q = kNada; avisoQue = 94, avisoIcono = 41, pantalla = 0, ventana = 0, permite = ~0u, obedece = false, marcadorVivo = true; }
void pasoDelJuego() {
    if (!marcadorVivo) return;
    const uint32_t trig = SSBe32(Memory::GetPointer(S + kTrig, 4));
    if (obedece) { if (trig & kW1) pantalla = pantalla ? 0 : 3; else if (trig & kWPlus) pantalla = pantalla ? 0 : 7; else if (trig & kWB) pantalla = 0; }
    Memory::Write32(0x80520000, TABLA); Memory::Write32(0x80520004, AVISO); Memory::Write32(TABLA, 0x80522000);
    for (int i = 0; i < kRotulos; i++) Memory::Write32(TABLA + 4 + 4 * i, quiere[i]);
    Memory::Write32(AVISO + 0x47C, avisoQue); Memory::Write32(AVISO + 0x480, avisoIcono);
    Memory::Write32(CONTROL + 0x9C, NORMAL + 0x40 * pantalla); Memory::Write32(CONTROL + 0xA8 + 0x13B50, permite);
    // ventana: 0 ninguna, 1-7 de las que esperan A, 8 y 9 avisos sueltos
    for (int i = 1; i <= 9; i++) Memory::Write32(CONTROL + 0x13C10 + 0x728 + 4 * i, i == int(ventana) ? 0x80900000 : 0);
    Memory::Write32(CONTROL + 0x13C10 + 0x728, ventana ? 0x80900000 : 0);
    bz::mirarJuego([](uint32_t d, uint32_t n) { return Memory::GetPointer(d, n); }, CONTROL, 0x80520000, 0x80520004, NORMAL, visto);
    visto.parada = escenaParada;
    for (int i = 0; i < kRotulos; i++) Memory::Write32(TABLA + 4 + 4 * i, kNada);
}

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
            for (int i = 0; i < lecturas; i++) { ctx.gpr[13] = SDA; ReadImpl(&ctx, 0, S, 1, 0); mirar(); pasoDelJuego(); if (juego) juego(); }
        }
    }
}
// ---- el mando físico, por letras
enum Tecla { tA, tB, tX, tY, L1, R1, L2, R2, L3, R3, ARR, ABA, IZQ, DER, START, SELECT };
void eje(int i, float f) { SDL_Event e; e.type = SDL_CONTROLLERAXISMOTION; e.caxis.axis = uint8_t(i); e.caxis.value = mandoReal.eje[i] = Sint16(f * 32767); cola.push_back(e); }
void tecla(Tecla t, bool baja) {
    if (t == L2 || t == R2) return eje(t == L2 ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT, baja ? 1 : 0);
    int b = 0;
    switch (t) {
    case tA: b = SDL_CONTROLLER_BUTTON_B; break;
    case tB: b = SDL_CONTROLLER_BUTTON_A; break;
    case tX: b = SDL_CONTROLLER_BUTTON_Y; break;
    case tY: b = SDL_CONTROLLER_BUTTON_X; break;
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
    der(0, 0); izq(0, 0); accion(0); estado(0); banderas(0x90081185); montura(0); rotulos(); selector = false;
    ms(1500);
    v = {};
}
uint32_t hold() { return U(S + kHold); }
void parte(const char* t) { printf("%-52s", t); fflush(stdout); dichas = 0; }
void fin(int antes) { printf("%s\n", malos == antes ? "bien" : "MAL"); }
#define PARTE(t) for (int antes_ = malos, una_ = (parte(t), limpiar(), 1); una_; una_ = 0, fin(antes_))
void link() { Memory::Write32(A + 8, 0x00c80100); Memory::Write32(A + 0x60, 0x80500800); Memory::Write32(SDA + 0x100, A); banderas(0x90081185); }

void flick(int d, int dentro = 90) { der(std::cos(d * kPi / 4), std::sin(d * kPi / 4)); ms(dentro); der(0, 0); }

// Ida y vuelta por un eje: medio ciclo de `m` ms. `salto`: de un extremo al otro, sin nada en medio.
void vaiven(float x, float y, int golpes, int m, bool salto) {
    for (int i = 0; i < golpes; i++) {
        const float s = i & 1 ? -1.f : 1.f;
        if (!salto) for (int k = 1; k <= 4; k++) { const float f = (i ? -s : 0) + (s - (i ? -s : 0)) * k / 5; der(x * f, y * f); ms(m / 8); }
        der(x * s, y * s); ms(salto ? m : m / 2);
    }
    der(0, 0);
}
bool cam(uint32_t b) { return camara.bits & b; }

void controles() {
    PARTE("botones a pie") {
        tecla(L2, true); ms(100); OK(hold() == kWZ && cam(4)); tecla(L2, false); ms(80);
        tecla(L1, true); ms(100); OK(!hold() && cam(2)); tecla(L1, false); ms(80);
        tecla(R1, true); ms(250); OK(hold() == kWMinus); tecla(R1, false); ms(80);
        tecla(R2, true); ms(100); OK(hold() == kWB); tecla(R2, false); ms(80);
        tecla(ARR, true); ms(100); OK(hold() == kWC); tecla(ARR, false); ms(80);
        toque(tA, 100); ms(200); OK(v.pulsos[kWA] == 1 && !hold());
        toque(ABA); ms(80); toque(DER, 80); ms(80); toque(DER, 80); ms(80); toque(IZQ, 200); toque(tY, 200); ms(100);
        OK(v.pulsos[kWDown] == 1 && v.pulsos[kW2] == 2 && !v.pulsos[kWLeft] && !v.pulsos[kWRight] && !v.pulsos[kW1] && !v.pulsos[kWUp]);
        OK(!v.total() && !v.escudo);
        toque(START); ms(150); OK(v.pulsos[kW1] == 1 && n.mode == Mode::Menu); tecla(IZQ, true); ms(200); OK(hold() == kWLeft); tecla(IZQ, false); ms(80);
        toque(START); ms(150); OK(v.pulsos[kW1] == 2 && n.mode == Mode::Foot);
        toque(SELECT); ms(150); OK(v.pulsos[kWPlus] == 1 && n.mode == Mode::Menu); v = {}; toque(tB); ms(80); OK(n.mode == Mode::Foot && v.pulsos[kWB] == 1 && !v.pulsos[kWA]);
        ms(300); toque(tX); ms(100); OK(v.pulsos[kWUp] == 1);
    }
    PARTE("A interactúa, B corre, cancela o guarda") {
        estado(4);   // espada guardada
        tecla(tB, true); ms(200); OK(!hold()); izq(0, 1); ms(100); OK(hold() == kWA && F(S + kFsStick + 4) > .9f); ms(500); OK(v.pulsos[kWA] == 1); izq(0, 0); tecla(tB, false); ms(100); OK(!hold()); v = {};
        izq(0, 1); ms(200); toque(tB, 300); ms(100); OK(v.pulsos[kWA] == 1); v = {};
        if (!sinRotulos) {
            rotulo(rA, 16); toque(tB, 300); ms(100); OK(!v.pulsos[kWA]);              // «hablar»: B no habla
            tecla(tB, true); ms(100); rotulo(rA, 95); ms(100); OK(hold() == kWA); rotulo(rA, 16); ms(200); OK(v.pulsos[kWA] == 1); tecla(tB, false); ms(80); v = {};
            toque(tA); ms(80); OK(v.pulsos[kWA] == 1); rotulo(rA, 95); v = {}; toque(tA, 200); ms(80); OK(!v.pulsos[kWA]);   // «correr»: A no corre
        }
        tecla(L2, true); ms(60); v = {}; toque(tA, 100); ms(80); OK(v.pulsos[kWA] == 1); v = {}; toque(tB, 200); ms(80); OK(!v.pulsos[kWA]); tecla(L2, false);   // fijado: A salta, B no
        izq(0, 0); rotulo(rA); estado(0); ms(200); v = {}; toque(tB); ms(80); OK(v.pulsos[kWA] == 1);          // espada fuera: B la guarda
        estado(4); if (!sinRotulos) { rotulo(rB, 131); v = {}; toque(tB); ms(80); OK(v.pulsos[kWB] == 1 && !v.pulsos[kWA]); }
        // Corriendo se abre una conversación: B no confirma ni cancela nada.
        rotulo(rB); izq(0, 1); tecla(tB, true); ms(200); banderas(0x90081585); v = {}; ms(400); OK(n.mode == Mode::Menu && !hold() && !v.pulsos[kWA] && !v.pulsos[kWB]); tecla(tB, false);
    }
    PARTE("estocada y escudo: uno por orden") {
        for (int i = 0; i < 10; i++) toque(R3, 200), ms(400);
        OK(v.estocadas == 10 && v.total() == 10 && !v.escudo);
        tecla(L2, true); ms(100); toque(R3, 200); ms(400); OK(v.estocadas == 11); tecla(L2, false); ms(100); v = {};
        for (int i = 0; i < 10; i++) toque(L3, 200), ms(400);
        OK(v.escudo == 10 && !v.total());
    }
    PARTE("L3 y R3 llegan solos y a la vez, en la primera lectura") {
        for (int orden = 0; orden < 2; orden++) for (int hueco : {0, 80, 119, 120, 200}) for (int suelta = 0; suelta < 2; suelta++) {
            v = {}; const uint32_t t = reloj; tecla(orden ? L3 : R3, true); ms(tJuego + 2); OK(orden ? v.escudo == 1 : v.estocadas == 1); OK(ultimoGesto - t <= uint32_t(tJuego + 1));
            if (hueco > tJuego + 2) ms(hueco - tJuego - 2);
            tecla(orden ? R3 : L3, true); ms(300); tecla(suelta ? L3 : R3, false); ms(60); tecla(suelta ? R3 : L3, false); ms(400);
            OK(v.escudo == 1 && v.estocadas == 1 && v.total() == 1 && v.pulsos.empty());
            v = {}; tecla(L3, true); tecla(R3, true); ms(300); tecla(L3, false); tecla(R3, false); ms(400); OK(v.escudo == 1 && v.total() == 1 && v.pulsos.empty());
        }
    }
    PARTE("ocho direcciones, diez veces cada una") {
        for (int k = 0; k < 10; k++) for (int d = 0; d < 8; d++) { const int c = v.cortes[d]; flick(d, 60 + 37 * k); ms(700); OK(v.cortes[d] == c + 1); }
        printf("[%d de 80] ", v.cortesTodos()); OK(v.total() == 80);
        v = {}; for (int d = 0; d < 8; d++) if (d != 2) { der(std::cos(d * kPi / 4), std::sin(d * kPi / 4)); ms(3000); der(0, 0); ms(800); } OK(v.total() == 7);
    }
    PARTE("de un extremo al otro sin pasar por el centro") {
        for (int eje = 0; eje < 2; eje++) for (int salto = 0; salto < 2; salto++) for (int fase = 0; fase < 33; fase += 6) {
            v = {}; ms(fase); const float x = eje ? 0 : 1, y = eje ? 1 : 0;
            der(x, -y); ms(320); vaiven(-x, y, 1, 80, salto); ms(900);
            OK(v.cortes[eje ? 6 : 0] == 1 && v.cortes[eje ? 2 : 4] == 1 && v.total() == 2);
        }
    }
    PARTE("lento coloca la espada; rápido corta") {
        for (int d = 0; d < 8; d++) {
            const float a = d * kPi / 4; v = {};
            for (int k = 1; k <= 20; k++) der(std::cos(a) * k / 20, std::sin(a) * k / 20), ms(25);
            ms(400); if (d != 2) OK(!v.total() && std::fabs(g.yaw + 1.45f * std::cos(a)) < .1f && std::fabs(g.pitch - 1.56f * std::sin(a)) < .1f);
            for (int k = 20; k >= 0; k--) der(std::cos(a) * k / 20, std::sin(a) * k / 20), ms(25);
            ms(500); OK(!v.total() && std::fabs(g.yaw) < .05f && std::fabs(g.pitch) < .05f);
        }
        v = {}; for (int k = 0; k <= 20; k++) der(0, -k / 20.f), ms(20);
        for (int i = 0; i < 300; i++) { der(std::sin(i * .06f), -std::cos(i * .06f)); ms(20); } OK(!v.total());   // círculos
        for (int k = 20; k >= 0; k--) der(.5f * k / 20, 0), ms(20);
    }
    PARTE("giros y remate") {
        for (int m : {60, 90, 130}) for (int salto = 0; salto < 2; salto++) for (int lado = 0; lado < 3; lado++) for (int fase = 0; fase < 33; fase += 8) {
            v = {}; ms(fase); lado < 2 ? vaiven(lado ? 1 : -1, 0, 3, m, salto) : vaiven(0, 1, 3, m, salto); ms(1200);
            OK(v.giroH == (lado < 2) && v.giroV == (lado == 2) && !v.remates && v.cortesTodos() <= 2 && !v.estocadas);
        }
        for (int caso = 0; caso < 3; caso++) {   // en pie, en el suelo, en el suelo sin L2
            rotulo(rMando, caso ? 67 : kNada); v = {}; if (caso < 2) tecla(L2, true); ms(100); vaiven(0, 1, 3, 90, false); ms(1200); tecla(L2, false); ms(100);
            const bool remate = caso == 1 || (sinRotulos && caso == 0);
            OK(v.remates == remate && v.giroV == !remate && !v.giroH);
        }
        rotulo(rMando); v = {}; for (int i = 0; i < 4; i++) { flick(i & 1 ? 0 : 4, 60); ms(420); } OK(!v.giroH && v.cortesTodos() == 4);   // cortes alternos, sin prisa
        v = {}; vaiven(1, 0, 6, 80, false); ms(1200); OK(v.giroH == 2);
    }
    PARTE("rayo celestial") {
        der(0, 1); ms(1500); OK(v.total() == 1 && v.cortes[2] == 1 && pitchA > 1.4f); estado(1u << 20); ms(200); der(0, 0); ms(600); OK(pitchA > 1.4f && v.total() == 1);
        toque(L3); ms(300); OK(v.escudo == 1 && pitchA > 1.4f); v = {}; flick(6); ms(60); OK(v.cortes[6] == 1); estado(0); ms(900); OK(v.total() == 1 && std::fabs(pitchA) < .1f);
        // De arriba abajo de una vez, y con la estocada.
        for (int k = 0; k < 2; k++) { v = {}; der(0, 1); ms(1500); estado(1u << 20); ms(150); v = {}; if (k) toque(R3); else vaiven(0, -1, 1, 80, true); ms(120); estado(0); ms(900); OK(v.total() == 1 && (k ? v.estocadas : v.cortes[6]) == 1); der(0, 0); ms(500); }
        v = {}; der(0, 1); ms(700); der(0, 0); ms(1000); OK(v.total() == 1 && std::fabs(pitchA) < .1f);   // sin cargar, baja
    }
    PARTE("L1: el derecho es la cámara, no la espada") {
        tecla(L1, true); ms(60); izq(0, 1);
        for (int d = 0; d < 8; d++) { flick(d, 120); OK(cam(2)); ms(300); } vaiven(1, 0, 6, 80, false); vaiven(0, 1, 6, 80, true); der(0, 1); ms(1200);
        OK(!v.total() && !v.escudo && v.pulsos.empty() && std::fabs(g.pitch) < .05f && std::fabs(g.yaw) < .05f && camara.y > .9f && F(S + kFsStick + 4) > .9f);
        tecla(L1, false); ms(600); OK(!cam(2) && !v.total() && std::fabs(g.pitch) < .05f);          // suelto con el stick inclinado: espera al centro
        der(0, -1); ms(400); OK(!v.total() && std::fabs(g.pitch) < .05f); der(0, 0); ms(100); flick(4); ms(700); OK(v.cortes[4] == 1 && v.total() == 1);
        v = {}; der(-1, 0); ms(40); tecla(L1, true); ms(600); OK(v.total() <= 1); v = {}; ms(300); OK(!v.total()); der(0, 0); tecla(L1, false); ms(300);   // un golpe a medias no queda pendiente
        tecla(L1, true); ms(80); tecla(L2, true); ms(80); OK(!cam(2) && cam(4) && hold() == kWZ); der(1, 0); ms(200); tecla(L2, false); ms(80); OK(cam(2)); der(0, 0); tecla(L1, false); izq(0, 0); ms(100);
        estado(1u << 28); ms(80); OK(cam(4)); estado(0);
        banderas(0x90081585); tecla(L1, true); ms(120); OK(!cam(1) && !cam(2) && cam(8)); banderas(0x90081185); tecla(L1, false); ms(80);
        for (int k = 0; k < 4; k++) { if (k == 0) montura(2); if (k == 1) banderas(0x40000); if (k == 2) estado(0x40000); if (k == 3) accion(0x9b); tecla(L1, true); ms(120); OK(!cam(1) && !cam(2)); tecla(L1, false); montura(0); banderas(0x90081185); estado(0); accion(0); ms(400); }
    }
    PARTE("mira") {
        estado(0x40000); ms(200); OK(n.mode == Mode::Aim); der(1, 0); ms(300); der(0, 0); ms(100); const float y0 = g.yaw; OK(y0 < -.05f); ms(600); OK(g.yaw == y0); toque(tY); ms(150); OK(g.yaw == 0);
        v = {}; toque(R2, 200); ms(60); OK(v.pulsos[kWA] == 1 && !v.total()); toque(tA, 200); ms(60); OK(v.pulsos[kWA] == 2); toque(tB); ms(80); OK(v.pulsos[kWC] == 1);   // sin objeto, B deja de mirar
        estado(0x80040000u); ms(100); v = {}; toque(tB); ms(80); OK(v.pulsos[kWB] == 1); if (!sinRotulos) { rotulo(rB, 127); rotulo(rA, 48); v = {}; toque(R2, 200); ms(80); OK(v.pulsos[kWA] == 1); }
        // R2 saca el arco y sigue abajo al aparecer la mira: no dispara.
        rotulo(rB); rotulo(rA); estado(0); ms(400); tecla(R2, true); ms(200); v = {}; estado(0x80040000u); ms(400); OK(!v.pulsos[kWA] && hold() == kWB); tecla(R2, false); ms(80); toque(R2, 200); ms(80); OK(v.pulsos[kWA] == 1);
    }
    PARTE("ruedas") {
        for (Tecla t : {R2, R1}) {
            tecla(t, true); ms(160); estado(t == R1 ? 0x100 : 0x80); ms(60); OK(n.mode == Mode::Wheel); OK(hold() == uint32_t(t == R1 ? kWMinus : kWB)); v = {}; toque(IZQ, 100); toque(tB, 100); ms(60); OK(!v.pulsos[kWMinus] && !v.pulsos[kWB]);
            der(-.7f, .7f); ms(150); const float y = g.yaw, p = g.pitch; OK(y > .3f && p > .2f); tecla(t, false); der(.3f, -.3f); ms(40); OK(g.yaw == y && g.pitch == p);
            der(-.9f, .3f); estado(0); v = {}; ms(900); OK(n.mode == Mode::Foot && !v.total()); der(0, 0); ms(300); flick(0); ms(500); OK(v.cortes[0] == 1 && v.total() == 1);
        }
        tecla(ARR, true); ms(100); estado(1u << 23); izq(1, 0); ms(350); OK(g.yaw < -.4f && F(S + kFsStick) == 0); izq(0, 0); der(-1, 0); ms(450); OK(g.yaw > .4f); der(0, 0); tecla(ARR, false); estado(0); ms(300);
    }
    // Registro del 31 de diciembre, 14:56: tras usar el rastreo, el bit 23 se quedó encendido y
    // Link no podía andar, guardar la espada ni abrir nada hasta salir del juego.
    PARTE("el bit del rastreo no deja a Link quieto") {
        tecla(ARR, true); ms(200); estado(1u << 23); ms(200); OK(n.mode == Mode::Wheel && hold() == kWC); tecla(ARR, false); ms(300);
        OK(n.mode == Mode::Foot); izq(0, 1); ms(200); OK(F(S + kFsStick + 4) > .9f);
        tecla(tB, true); ms(300); OK(hold() == kWA); tecla(tB, false); izq(0, 0); ms(200);
        if (!sinRotulos) { rotulo(rA, 41); v = {}; toque(tA); ms(100); OK(v.pulsos[kWA] == 1); rotulo(rA); }
        v = {}; flick(0); ms(500); OK(v.cortes[0] == 1 && v.total() == 1);
        v = {}; toque(R2); ms(100); OK(v.pulsos[kWB] == 1 && n.mode == Mode::Foot); v = {}; toque(R1); ms(100); OK(v.pulsos[kWMinus] == 1);
        v = {}; toque(ARR); ms(100); OK(v.pulsos[kWC] == 1 && !v.pulsos[kWUp]);   // y ↑ lo vuelve a quitar
        v = {}; toque(START); ms(300); OK(v.pulsos[kW1] == 1); toque(tB); ms(300);
        ms(300); tecla(L1, true); der(1, 0); ms(200); OK(cam(2)); der(0, 0); tecla(L1, false);
        // Lo mismo si el juego se deja puesto el de una rueda.
        estado(0x100); ms(200); izq(0, 1); ms(900); OK(n.mode == Mode::Foot && F(S + kFsStick + 4) > .9f); izq(0, 0); estado(0); ms(200);
    }
    // Video del 31 de diciembre: con ↑ puesta, mover el stick señalaba a Zelda y cerraba la rueda.
    PARTE("rastreo: elegir con el stick sin que parezca un espadazo") {
        auto camaraJuego = [](uint32_t c) { Memory::Write32(A + 0x368, c); };
        for (int caso = sinRotulos ? 1 : 0; caso < 2; caso++) for (int d = 0; d < 5; d++) {   // caso 0: con rótulo y sin bit; 1: con el bit 23
            const float ang = d * kPi / 4, X = std::cos(ang), Y = std::sin(ang);
            if (!caso) rotulo(rC, 82);
            float giro = 0, y0 = g.yaw, p0 = g.pitch; bool suelta = false; v = {};
            auto pasa = [&](int k, bool c) { for (int i = 0; i < k; i += 5) { ms(5); giro = std::max({giro, std::fabs(g.yaw - y0), std::fabs(g.pitch - p0)}); y0 = g.yaw, p0 = g.pitch; if (c && !(hold() & kWC)) suelta = true; } };
            tecla(ARR, true); ms(70); pasa(100, true); if (caso) estado(1u << 23); camaraJuego(0x40); pasa(500, true); OK(n.mode == Mode::Wheel && std::fabs(g.pitch) < .02f);
            der(X, Y); pasa(500, true); der(0, 0); pasa(200, true); der(X, Y); pasa(600, true);
            OK(std::fabs(g.yaw + .59f * X) < .06f && g.pitch > (d == 2 ? .42f : .2f)); OK(!suelta && v.pulsos[kWC] == 1 && !v.total());
            const float y = g.yaw, p = g.pitch; tecla(ARR, false); der(0, 0); pasa(120, false); OK(g.yaw == y && g.pitch == p && !(hold() & kWC));   // al soltar no cambia de objetivo
            estado(0); pasa(900, false); OK(n.mode == Mode::Aim && std::fabs(g.pitch) < .03f && !n.ease);
            der(1, 0); pasa(300, false); OK(g.yaw < -.1f); der(0, 0); pasa(200, false);      // y ya se busca con el derecho
            OK(giro < .1001f && !v.total() && !v.escudo); camaraJuego(0); rotulo(rC); ms(700); OK(n.mode == Mode::Foot);
        }
        if (!sinRotulos) { rotulo(rC, 81); tecla(ARR, true); ms(200); camaraJuego(0x40); ms(200); OK(n.mode == Mode::Aim); tecla(ARR, false); camaraJuego(0); rotulo(rC); ms(500); }   // solo mirar
    }
    // 31 de diciembre, 18:54: para pasar un diálogo había que pulsar Start y luego A.
    PARTE("diálogos y escenas: A pasa el texto y B cancela, sin Start") {
        for (int caso = 0; caso < 4; caso++) for (int anda = 0; anda < 2; anda++) {
            // 0 hablar; 1 escena sin ventana; 2 hablar sin que cambie la acción; 3 ventana con el inventario permitido
            if (sinRotulos && caso > 1) continue;
            accion(caso < 2 ? 0x58 : 0); permite = caso < 3 ? 0xfffffa0c : ~0u; ventana = caso == 1 ? 0 : 1; rotulo(rA, 95); izq(0, anda ? 1.f : 0.f); ms(200); v = {};
            for (int i = 1; i <= 4; i++) { toque(tA, 90); ms(120); OK(v.pulsos[kWA] == i && !hold()); }
            for (int i = 1; i <= 3; i++) { toque(tB, 90); ms(120); OK(v.pulsos[kWB] == i && v.pulsos[kWA] == 4 && !hold()); }
            OK(!v.pulsos[kW1] && !v.pulsos[kWPlus]);
            if (!sinRotulos && (caso == 0 || caso == 2)) { OK(n.mode == Mode::Menu); flick(0); ms(400); OK(!v.total()); der(1, 0); ms(300); der(0, 0); }   // elegir respuesta no saca la espada
            toque(tX); ms(100); OK(!n.harp);
            // Al acabar, todo vuelve: A no corre y B sí.
            accion(0); permite = ~0u; ventana = 0; ms(250); OK(n.mode == Mode::Foot && !n.talk); v = {};
            izq(0, 1); ms(200); tecla(tA, true); ms(500); OK(!hold()); tecla(tA, false); tecla(tB, true); ms(300); OK(hold() == kWA); tecla(tB, false); izq(0, 0); rotulo(rA); ms(200);
        }
        // Escena parada: → durante 2 s la hace seguir; un toque, o sin estar parada, no.
        if (!sinRotulos) {
            accion(0x58); permite = 0xfffffa0c; ms(200); seguidas = 0; tecla(DER, true); ms(3000); OK(!seguidas); escenaParada = 1; ms(1500); OK(!seguidas); tecla(DER, false); ms(100);
            tecla(DER, true); ms(1000); tecla(DER, false); ms(100); OK(!seguidas); tecla(DER, true); ms(2300); OK(seguidas == 1); ms(3000); OK(seguidas == 1); tecla(DER, false); accion(0); permite = ~0u; ms(300);
        }
        if (!sinRotulos) { ventana = 8; ms(150); OK(!n.talk && n.mode == Mode::Foot); ventana = 9; ms(150); OK(!n.talk); ventana = 0; ms(100); }   // un aviso suelto no quita el control
        if (!sinRotulos) { montura(2); ventana = 1; permite = 0xfffffa0c; ms(200); v = {}; toque(tA, 90); ms(100); OK(v.pulsos[kWA] == 1 && !v.aleteos); montura(0); ventana = 0; permite = ~0u; ms(300); }
    }
    // Fotos del 31 de diciembre: «Balancearse» en la cuerda y «Saltar» en la enredadera.
    PARTE("cuerda y enredadera: balancearse y saltar") {
        float lx = 0, ly = 0, yMax = 0, yMin = 0, pMax = 0, pMin = 0, sac = 0;
        auto mide = [&](int k) { for (int i = 0; i < k; i += 5) { ms(5);
            const float a = F(S + kFsStick), b = F(S + kFsStick + 4); if (a * a + b * b > lx * lx + ly * ly) lx = a, ly = b;
            yMax = std::max(yMax, g.yaw), yMin = std::min(yMin, g.yaw), pMax = std::max(pMax, g.pitch), pMin = std::min(pMin, g.pitch);
            sac = std::max(sac, std::fabs(F(S + kAcc)) + std::fabs(F(S + kAcc + 4)) + std::fabs(F(S + kAcc + 8))); } };
        auto cero = [&] { lx = ly = yMax = yMin = pMax = pMin = sac = 0; };
        // Enredadera: las ocho direcciones, deprisa y despacio.
        estado(4); banderas(0x10010); ms(300); OK(n.mode == Mode::Rope);
        for (int lento = 0; lento < 2; lento++) for (int d = 0; d < 8; d++) {
            const float X = std::cos(d * kPi / 4), Y = std::sin(d * kPi / 4); cero();
            if (lento) for (int i = 1; i <= 20; i++) der(X * i / 20, Y * i / 20), mide(15); else der(X, Y);
            mide(330); OK(lx * X + ly * Y > .9f && sac > 2.5f);
            if (std::fabs(X) > .5f) OK((X > 0 ? -yMin : yMax) > .6f); if (std::fabs(Y) > .5f) OK((Y > 0 ? pMax : -pMin) > .6f);
            cero(); mide(600); OK(lx * lx + ly * ly < .01f && sac < 2.2f);   // sostenido, un solo salto
            der(0, 0); cero(); mide(900); OK(sac < 2.2f && std::fabs(g.pitch) + std::fabs(g.yaw) < .1f);
        }
        cero(); toque(R2); mide(200); OK(ly > .9f && pMax > .6f); mide(800);
        izq(1, 0); ms(100); cero(); toque(R2); mide(200); OK(yMin < -.6f && lx > .9f); izq(0, 0); mide(800);
        v = {}; toque(tA); ms(100); OK(v.pulsos[kWA] == 1);                   // A: lo que diga el juego
        // Cuerda: arriba y abajo sin parar, sin mover el izquierdo.
        banderas(0x400000); ms(300); OK(n.mode == Mode::Rope); int golpes = 0;
        for (int i = 0; i < 8; i++) { cero(); der(0, i & 1 ? -1.f : 1.f); mide(300); if (sac > 2.5f && (i & 1 ? -pMin : pMax) > .6f) golpes++; OK(lx * lx + ly * ly < .01f); }
        OK(golpes == 8); der(0, 0); mide(900);
        for (int i = 0; i < 4; i++) { cero(); toque(R2); mide(250); OK(sac > 2.5f); mide(250); }
        v = {}; toque(tB); ms(100); OK(v.pulsos[kWB] == 1); v = {}; toque(tA); ms(100); OK(v.pulsos[kWA] == 1);   // parar y soltarse
        // Escalera: el derecho no hace nada. Y al bajar, no sale un espadazo.
        banderas(0x20000); ms(300); cero(); der(0, 1); mide(300); OK(sac < 2.2f && std::fabs(g.pitch) < .1f); der(0, 0); ms(300);
        banderas(0x10000); ms(200); der(0, 1); ms(60); v = {}; banderas(0); ms(600); OK(n.mode == Mode::Foot && !v.total()); der(0, 0); estado(0); ms(900);
    }
    // Fotos del 31 de diciembre, 22:09: «Mantener equilibrio» y «Zarandear».
    PARTE("cuerda floja: ladear el mando de pie y zarandear") {
        estado(4); izq(0, 1); banderas(0x800000); ms(700); OK(n.mode == Mode::Balance);
        auto eje = [](int o, int i) { return F(S + o + 4 * i); };
        OK(eje(kMplsZ, 1) > .85f && std::fabs(eje(kMplsX, 1)) < .01f);          // de pie y derecho
        for (float d : {1.f, -1.f, .7f, -.7f}) {
            der(d, 0); ms(500);
            // X del mando es su izquierda: ladearlo a la derecha la sube, y la punta cae a ese lado.
            const float q = std::sin(n.lean); OK(n.lean * d > .35f && std::fabs(eje(kMplsX, 1) - q) < .01f && eje(kMplsZ, 0) * d < -.3f && eje(kMplsZ, 1) > .4f);
            OK(std::fabs(eje(kMplsX, 0) - std::cos(n.lean)) < .01f && std::fabs(eje(kMplsX, 2)) < .01f);    // inclinado de verdad, sin retorcer
            OK(std::fabs(F(S + kAcc) + q) < .01f && std::fabs(F(S + kAcc + 8) + eje(kMplsZ, 1)) < .01f);        // la gravedad dice lo mismo
            OK(F(S + kFsStick + 4) > .9f);                                                                // y sigue andando
        }
        der(0, 0); ms(500); OK(std::fabs(n.lean) < .01f);
        for (int modo = 0; modo < 3; modo++) {
            float baja = 9, sac = 0; int veces = 0; const int antes = n.lines;
            if (modo == 2) tecla(R2, true); else der(0, modo ? -1.f : 1.f);
            for (int i = 0; i < 200; i++) { ms(5); baja = std::min(baja, eje(kMplsZ, 1)); sac = std::max(sac, std::fabs(F(S + kAcc + 4))); veces = std::max(veces, n.lines - antes); OK(std::fabs(n.lean) < .01f); }
            OK(baja < .1f && sac > 3 && !n.jostle && eje(kMplsZ, 1) > .85f);      // una sola, y vuelve a estar de pie
            if (modo == 2) tecla(R2, false); der(0, 0); ms(300);
        }
        der(1, 0); ms(400); toque(R2); ms(500); OK(n.lean > .9f); der(0, 0);    // zarandear no quita el equilibrio
        v = {}; banderas(0); izq(0, 0); ms(1500); OK(n.mode == Mode::Foot && !v.total() && std::fabs(g.pitch) + std::fabs(g.yaw) + std::fabs(g.roll) < .2f); estado(0); ms(300);
    }
    PARTE("nada residual al cambiar de modo") {
        const struct { std::function<void()> a, b; } pasos[] = {
            {[] { selector = true; }, [] { selector = false; }}, {[] { estado(0x80); }, [] { estado(0x40000); }},
            {[] { estado(0x40000); }, [] { estado(0); }}, {[] { montura(2); }, [] { montura(0); }}, {[] { banderas(0x40000); }, [] { banderas(0x90081185); }},
            {[] { banderas(0x90081585); }, [] { banderas(0x90081185); }}};
        for (auto& p : pasos) for (int d = 0; d < 8; d++) for (int r2 = 0; r2 < 2; r2++) {
            p.a(); ms(200); der(std::cos(d * kPi / 4), std::sin(d * kPi / 4)); if (r2) tecla(R2, true); ms(150); p.b(); ms(50); v = {}; const float y = g.yaw, q = g.pitch; ms(900);
            OK(!v.total() && !v.escudo && !v.pulsos[kWA] && !v.pulsos[kWB]); if (n.mode == Mode::Aim) OK(g.yaw == y && g.pitch == q); OK(n.mode != Mode::Foot || std::fabs(g.pitch) < .05f);
            der(0, 0); if (r2) tecla(R2, false); estado(0); ms(700);
        }
        // Una tecla sostenida no se vuelve otra cosa al cambiar la pantalla.
        for (Tecla t : {tA, tX, tY, R1, L2, ARR, L3, R3}) { tecla(t, true); ms(150); v = {}; banderas(0x90081585); ms(200); montura(2); ms(200); montura(0); banderas(0x90081185); ms(300); OK(v.pulsos.empty() && !v.total() && !v.escudo && !v.aleteos); tecla(t, false); ms(300); if (n.panel || n.harp) toque(tB), ms(200); }
    }
    PARTE("título y elegir partida, con Link de fondo") {
        selector = true; ms(200);                                   // Link sigue ahí, a pie
        const float x0 = F(S + kPos), y0 = F(S + kPos + 4);
        der(1, 0); ms(300); der(0, 0); ms(300); const float x1 = F(S + kPos); OK(x1 > x0 + .15f);
        ms(500); OK(F(S + kPos) == x1);                             // al soltar se queda
        der(0, -1); ms(300); der(0, 0); ms(300); OK(std::fabs(F(S + kPos + 4) - y0) > .15f);
        OK(!v.total() && !v.escudo); v = {};
        toque(tA); ms(100); OK(v.pulsos[kWA] == 1 && F(S + kPos) == x1); toque(tB); ms(100); OK(v.pulsos[kWB] == 1);
        toque(IZQ); toque(ARR); toque(DER); ms(100); OK(v.pulsos[kWLeft] == 1 && v.pulsos[kWUp] == 1 && v.pulsos[kWRight] == 1 && !v.pulsos[kWMinus]);
        tecla(R1, true); const float f0 = n.menu.x; der(-1, 0); ms(300); der(0, 0); ms(60); const float fino = f0 - n.menu.x; tecla(R1, false); OK(fino > .01f && fino < .08f);
        toque(tY); ms(100); OK(n.menu.x == 0 && n.menu.y == 0);
        selector = false; ms(400); v = {}; OK(n.mode == Mode::Foot);  // empieza la partida
        toque(R3, 200); ms(400); OK(v.estocadas == 1); flick(0); ms(700); OK(v.cortes[0] == 1);
    }
    PARTE("vuelo y caída") {
        montura(2); ms(200); OK(n.mode == Mode::Bird); for (int i = 0; i < 10; i++) toque(tA, 150), ms(350); OK(v.aleteos == 10 && !v.pulsos[kWA]);
        tecla(tB, true); ms(80); OK(hold() == kWB); tecla(tB, false); ms(60); tecla(tX, true); ms(80); OK(hold() == kWA); tecla(tX, false); ms(60); tecla(L2, true); ms(80); OK(hold() == kWZ); tecla(L2, false); ms(60);
        izq(1, 0); ms(400); OK(g.roll > .9f); izq(0, 1); ms(400); OK(g.pitch > .9f && std::fabs(g.roll) < .1f); izq(0, 0); ms(300); der(1, 0); ms(400); OK(std::fabs(g.roll) < .05f); der(0, 0);
        v = {}; toque(R2); ms(80); OK(v.pulsos[kWDown] == 1); if (!sinRotulos) { rotulo(rAbajo, 107); rotulo(rB, 68); v = {}; toque(R2); ms(80); OK(v.pulsos[kWB] == 1 && !v.pulsos[kWDown]); rotulos(); }   // desmonta el botón que diga el juego
        montura(0); accion(0x13); ms(200); OK(n.mode == Mode::Fall); v = {}; toque(R2); ms(80); OK(v.pulsos[kWB] == 1); if (!sinRotulos) { rotulo(rA, 40); v = {}; toque(R2); ms(80); OK(v.pulsos[kWA] == 1); }
        rotulos(); v = {}; toque(ABA); ms(80); OK(v.pulsos[kWDown] == 1); izq(-1, 0); ms(400); OK(g.roll > .9f); izq(0, 0);
    }
    PARTE("agua, vagoneta, barca, cuerdas y equilibrio") {
        banderas(0x40000); ms(300); OK(n.mode == Mode::Swim); v = {}; toque(L3); ms(200); OK(v.escudo == 1); tecla(tA, true); izq(0, -1); ms(400); OK(hold() == kWA && g.pitch < -.9f && F(S + kFsStick + 4) < -.9f); tecla(tA, false); izq(0, 0);
        banderas(0x90081185); montura(1); ms(200); izq(1, 0); ms(300); OK(n.mode == Mode::Cart && g.roll < -.9f); izq(0, 0);
        montura(3); ms(200); izq(1, 0); ms(300); OK(n.mode == Mode::Boat && g.roll < -.9f); izq(0, 0); v = {}; toque(R2); ms(100); OK(v.pulsos[kWB] == 1); if (!sinRotulos) rotulo(rB, 144); ms(100); OK(n.cannon); der(1, 0); ms(300); der(0, 0); ms(60); OK(g.yaw < -.05f); v = {}; toque(R2); ms(80); OK(v.pulsos[kWA] == 1); toque(tB); rotulo(rB, 143); ms(150); OK(v.pulsos[kWB] == 1 && !n.cannon); rotulos();
        montura(0); banderas(0x20000); ms(200); OK(n.mode == Mode::Rope); v = {}; toque(tB); ms(80); OK(v.pulsos[kWB] == 1);
        banderas(0x800000); ms(200); der(1, 0); ms(300); OK(n.mode == Mode::Balance); der(0, 0);
    }
    PARTE("herramientas, bombas, lira y cerraduras por su rótulo") {
        if (sinRotulos) break;
        estado(0x80000000u); ms(200); OK(n.mode == Mode::Gesture); rotulo(rA, 20); v = {}; tecla(R2, true); ms(200); OK(hold() == kWA); tecla(R2, false); ms(80); rotulo(rA); rotulo(rMando, 60); v = {}; toque(R2); ms(80); OK(v.pulsos.empty() && n.watch); ms(400); rotulo(rB, 104); v = {}; toque(tB); ms(80); OK(v.pulsos[kWB] == 1);
        rotulos(); estado(0); rotulo(rMando, 6); ms(200); OK(n.mode == Mode::Bomb); der(0, 1); ms(300); OK(g.pitch > 1.2f); v = {}; toque(R2, 100); ms(100); OK(v.pulsos.empty() && n.impulse == -1); der(0, -1); ms(300); toque(R2, 100); ms(100); OK(n.impulse == 1); der(0, 0);
        rotulos(); rotulo(rA, 6); ms(200); v = {}; toque(R2); ms(80); OK(n.mode == Mode::Bomb && v.pulsos[kWA] == 1);
        rotulos(); ms(200); toque(tX); rotulo(rMando, 69); ms(200); OK(n.mode == Mode::Harp); v = {}; der(-1, 0); ms(300); OK(hold() == kWA && g.yaw > .9f); der(1, 0); ms(300); OK(g.yaw < -.9f && n.mode == Mode::Harp); der(0, 0); ms(100); OK(!hold()); toque(tX); rotulos(); ms(300); OK(n.mode == Mode::Foot && !v.total());
        rotulo(rZ, 129); ms(200); OK(n.mode == Mode::Lock); der(.8f, 0); ms(300); der(0, 0); OK(g.yaw < -.1f); izq(-1, 0); ms(300); izq(0, 0); ms(60); OK(g.roll > .1f && F(S + kFsStick) == 0); v = {}; toque(tY); ms(80); OK(g.yaw == 0 && g.roll == 0 && v.pulsos[kWC] == 1); toque(R2); ms(80); OK(v.pulsos[kWA] == 1);
        rotulos(); rotulo(rA, 43); ms(200); OK(n.mode == Mode::Foot);   // «meter» de pie junto a la puerta: Link sigue andando
    }
    // Lo que falló en la consola el 31 de diciembre.
    PARTE("A sostenida nunca hace correr; B sí") {
        for (int espada = 0; espada < 2; espada++) for (uint32_t r : {uint32_t(kNada), 95u, 25u, 100u}) {
            estado(espada ? 0 : 4); rotulo(rA, r); izq(0, 1); ms(200); v = {}; tecla(tA, true); ms(200); OK(!hold()); ms(800); OK(!hold() && v.pulsos[kWA] <= 1); tecla(tA, false); ms(100);
            izq(0, 0); ms(100); tecla(tA, true); ms(300); izq(0, 1); ms(300); OK(!hold()); tecla(tA, false); ms(100);   // al revés: A primero y luego andar
        }
        estado(4); v = {}; tecla(tB, true); ms(900); OK(hold() == kWA); tecla(tB, false); ms(100); OK(!hold());
        if (!sinRotulos) { avisoQue = 28, avisoIcono = 0; ms(100); tecla(tA, true); ms(600); OK(hold() == kWA); tecla(tA, false); ms(80); OK(!hold()); }   // «recoger», por el aviso junto a Link
        izq(0, 0);
    }
    PARTE("Start y Select abren y cierran, y se sostienen") {
        obedece = !sinRotulos;
        for (Tecla t : {START, SELECT}) for (int dura : {20, 60, 150, 500, 900}) {
            const uint32_t w = t == START ? kW1 : kWPlus; int abajo = 0; v = {};
            for (int vez = 1; vez <= 2; vez++) {
                tecla(t, true); for (int i = 0; i < dura; i += 10) ms(10), abajo += (hold() & w) != 0; tecla(t, false); for (int i = 0; i < 400; i += 10) ms(10), abajo += (hold() & w) != 0;
                OK(v.pulsos[w] == vez && !hold() && (n.mode == Mode::Menu) == (vez == 1)); if (!sinRotulos) OK((pantalla != 0) == (vez == 1));
            }
            OK(abajo >= 30); ms(200);
        }
        if (!sinRotulos) {
            // Si el juego no lo abre (una escena), el mando no se queda creyendo que hay un menú.
            obedece = false; toque(START); ms(400); OK(n.mode == Mode::Menu); ms(1800); OK(n.mode == Mode::Foot && !n.panel);
            pantalla = 7; ms(100); OK(n.mode == Mode::Menu); pantalla = 0; ms(100); OK(n.mode == Mode::Foot);   // lo abrió el juego solo
            rotulo(rA, 16); ms(100); marcadorVivo = false; ms(600); OK(!SSRotulos().hay);                      // una carga: lo copiado caduca
        }
    }
    PARTE("en el agua, A bucea") {
        banderas(0x40104); accion(0x50);
        auto golpe = [&](Tecla t) { float menos = 9; tecla(t, true); for (int i = 0; i < 40; i++) { ms(10); menos = std::min(menos, g.pitch); } return menos; };
        ms(300); OK(n.mode == Mode::Swim); n.sawDive = false;
        OK(golpe(tA) < -.9f && hold() == kWA); tecla(tA, false); ms(500); OK(!hold() && std::fabs(g.pitch) < .1f);
        izq(0, 1); ms(300); OK(golpe(tA) < -.8f && hold() == kWA); ms(500); OK(g.pitch > .9f); tecla(tA, false); izq(0, 0); ms(500);   // después el stick vuelve a mandar
        if (!sinRotulos) {
            rotulo(rMando, 85); ms(100); OK(n.sawDive); OK(golpe(tA) < -.9f); tecla(tA, false); ms(500); v = {}; OK(golpe(ABA) < -.9f && !v.pulsos[kWDown]); tecla(ABA, false); ms(500);
            rotulo(rMando); rotulo(rAbajo, 85); ms(100); v = {}; OK(golpe(tA) > -.2f && v.pulsos[kWDown] == 1 && v.pulsos[kWA] == 1); tecla(tA, false); ms(400);
            rotulo(rAbajo); ms(100); OK(golpe(tA) > -.2f && hold() == kWA); tecla(tA, false); ms(300);   // ya buceando: A nada, sin golpe
        }
        n.sawDive = false;
    }
    PARTE("salir: Select + Start") {
        for (int orden = 0; orden < 2; orden++) for (int hueco : {0, 40, 400}) {
            v = {}; const int s = salidas; tecla(orden ? START : SELECT, true); ms(hueco); tecla(orden ? SELECT : START, true); ms(200); OK(!hold()); ms(1500); OK(salidas == s + 1); tecla(START, false); ms(50); tecla(SELECT, false); ms(300);
            OK(!v.pulsos[kW1] && !v.pulsos[kWPlus] && n.mode == Mode::Foot);
        }
        v = {}; const int s = salidas; tecla(START, true); tecla(SELECT, true); ms(1300); tecla(START, false); ms(60); tecla(SELECT, false); ms(300); OK(salidas == s && v.pulsos.empty());
    }
    PARTE("la derecha ya no cambia nada") {
        for (Tecla t : {tA, tB, tX, tY, L1, R1, L2, R2, L3, R3, ARR, ABA}) { tecla(DER, true); ms(300); toque(t); ms(80); tecla(DER, false); ms(200); toque(tB); ms(300); OK(n.mode == Mode::Foot || n.mode == Mode::Harp); if (n.mode == Mode::Harp) toque(tB); ms(300); }
    }
    PARTE("foco, desconexión y reconexión") {
        for (int caso = 0; caso < 2; caso++) {
            tecla(R2, true); tecla(L2, true); der(1, 0); ms(100); ms(600); v = {}; SDL_Event e; const uint32_t ep = camara.epoca;
            if (caso) { e.type = SDL_CONTROLLERDEVICEREMOVED; cola.push_back(e); ms(2); g_ports[0] = nullptr; ms(200); OK(!hold()); }
            else { e.type = SDL_WINDOWEVENT; e.window.event = SDL_WINDOWEVENT_FOCUS_LOST; cola.push_back(e); ms(2); }
            if (caso) g_ports[0] = &mandoReal;
            ms(300); OK(!v.total() && camara.epoca != ep); if (!caso) OK(!hold());
            tecla(R2, false); tecla(L2, false); der(0, 0); ms(300); OK(!hold() && !v.total()); flick(4); ms(600); OK(v.cortes[4] == 1 && v.total() == 1); toque(R3); ms(400); OK(v.estocadas == 1);
        }
        selector = true; ms(100); der(1, 1); ms(200); const float x = n.menu.x; OK(x > .05f); SDL_Event e; e.type = SDL_WINDOWEVENT; e.window.event = SDL_WINDOWEVENT_FOCUS_LOST; cola.push_back(e); ms(40); const float x1 = n.menu.x; ms(300); OK(n.menu.x == x1); der(0, 0); selector = false; ms(100);
    }
    PARTE("espada de la piedra (acción 9b)") {
        accion(0x9b); banderas(0x80006101); ms(600); OK(n.mode == Mode::Pull && pitchA < -1.4f);
        der(0, 1); ms(33 * 60); banderas(0x80006001); ms(33 * 60); banderas(0x80006101); ms(1000); OK(n.out && pitchA > 1.4f);
        accion(0); banderas(0x90081185); ms(1500); OK(n.mode == Mode::Foot && pitchA > 1.4f && !v.cortesTodos()); der(0, 0);
    }
    PARTE("teclado de la PC, por el mismo camino") {
        auto t = [](SDL_Scancode k, bool b) { teclas[k] = b; };
        t(SDL_SCANCODE_F, true); ms(100); OK(hold() == kWB); t(SDL_SCANCODE_F, false); ms(80); t(SDL_SCANCODE_V, true); ms(100); OK(hold() == kWZ); t(SDL_SCANCODE_V, false); ms(80);
        t(SDL_SCANCODE_KP_4, true); ms(80); t(SDL_SCANCODE_KP_4, false); ms(600); OK(v.cortes[4] == 1 && v.total() == 1); t(SDL_SCANCODE_A, true); t(SDL_SCANCODE_KP_6, true); ms(300); OK(cam(2) && camara.x == 1 && v.total() == 1); t(SDL_SCANCODE_A, false); t(SDL_SCANCODE_KP_6, false); ms(100);
    }
}

// La misma secuencia con SDL y el juego a distinto ritmo.
struct Res { Visto v; float x, y; double lat; int nLat; };
Res secuencia(int pinta, int juego, int lec) {
    tPinta = pinta, tJuego = juego, lecturas = lec; limpiar();
    double lat = 0; int k = 0;
    auto med = [&](auto f) { const uint32_t t = reloj; ultimoGesto = 0; f(); ms(1100); if (ultimoGesto) lat += ultimoGesto - t, k++; };
    for (int d = 0; d < 8; d++) med([&] { flick(d, 60); });
    for (int i = 0; i < 4; i++) med([&] { toque(R3, 30); }), med([&] { toque(L3, 30); });
    Visto cortes = v; v = {};
    for (int i = 0; i < 4; i++) vaiven(1, 0, 3, 90, false), ms(1400);
    tecla(L2, true); rotulo(rMando, 67);
    for (int i = 0; i < 4; i++) vaiven(0, 1, 3, 90, false), ms(1400);
    tecla(L2, false); rotulo(rMando);
    cortes.giroH = v.giroH, cortes.giroV = v.giroV, cortes.remates = v.remates;
    Res r{cortes, 0, 0, k ? lat / k : 0, k};
    selector = true; ms(300); toque(tY, 200); ms(300); der(.7f, .45f); ms(500); der(0, 0); ms(300); r.x = n.menu.x, r.y = n.menu.y; selector = false; ms(200);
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
        case 3: if (trig & kWA) { if (t > 500) hay(false), pantalla = 0, fase = 4, aciertos++, t0 = reloj; else errores++; } break;       // «empezar»
        case 4: if (t > uint32_t(2000 + 2 * carga)) hay(true), sitio(x, -400), fase = 5, t0 = reloj; break;
        }
    }
};
int guionGraba() {
    Mundo m{0, 500}; m.hay(false); sitio(0, 0); obedece = true;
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
    Mundo m{carga, x}; m.hay(false); sitio(0, 0); tJuego = lee; obedece = true;
    juego = [&] { m(); };
    const uint32_t t0 = reloj;
    while (!cerrado && reloj - t0 < 400000) { ms(10); if (estorbo && reloj % 700 < 10) toque(tA, 60), izq(1, 0); }
    printf("lee cada %3d ms, carga +%4d: fase %d, aciertos %d, errores %d, %u s, %s\n", lee, carga, m.fase, m.aciertos, m.errores, (reloj - t0) / 1000, cerrado ? "cerrado" : "SIN CERRAR");
    return !(m.fase == 5 && m.aciertos == 3 && !m.errores && m.toquesA == 3 && cerrado);
}
// Con BIZNAGA_GUION_GIRO=1, la espera gira la cámara y no mueve la espada.
int guionGiro() {
    std::signal(SIGTERM, [](int) { cerrado = 1; });
    Mundo m{0, 500}; m.hay(false); sitio(0, 0); obedece = true;
    juego = [&] { m(); };
    int gira = 0, no = 0; const uint32_t t0 = reloj;
    while (!cerrado && reloj - t0 < 400000) { ms(10); if (guion().fase == Guion::Mide) { if (gira + no == 0) v = {}; (camara.bits & 2 && camara.x > .6f ? gira : no)++; } }
    printf("gira %d de %d vistazos, %d golpes\n", gira, gira + no, v.total());
    return !(cerrado && gira > no * 3 && no > 50 && !v.total() && v.pulsos.empty());
}
} // namespace

int main(int c, char** a) {
    const std::string que = c > 1 ? a[1] : "arranque";
    link(); rotulos();
    if (que.rfind("guion", 0) == 0) return que == "guion-graba" ? guionGraba() : que == "guion-giro" ? guionGiro() : guionRepite(std::atoi(a[2]), std::atoi(a[3]), float(std::atof(a[4])), c > 5);
    ms(500);
    if (que == "arranque") {
        // Lo que distingue este esquema de los anteriores.
        tecla(L2, true); ms(120); const uint32_t dosL = hold(); tecla(L2, false); ms(120); tecla(R1, true); ms(120); const uint32_t unR = hold(); tecla(R1, false); ms(120);
        tecla(L1, true); ms(120); const bool gira = cam(2) && !hold(); tecla(L1, false); ms(120); v = {}; toque(tA, 120); ms(120); const uint32_t conA = v.pulsos[kWA] == 1 ? kWA : 0;
        v = {}; toque(R3); ms(400); const int es = v.estocadas; v = {}; toque(L3); ms(400); const int esc = v.escudo;
        printf("L2=%s L1=%s R1=%s A=%s R3=%s L3=%s\n", dosL == kWZ ? "fija" : "?", gira ? "cámara" : "?", unR == kWMinus ? "alforja" : "?", conA == kWA ? "acción" : "?", es == 1 ? "estocada" : "?", esc == 1 ? "escudo" : "?");
        return 0;
    }
    controles();
    if (!sinRotulos) ritmos();
    printf("%s\n", malos ? "FALLOS" : "TODO BIEN");
    return malos != 0;
}
