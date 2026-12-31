"""Wii Remote virtual de Skyward Sword: Wii Remote + Nunchuk + Wii MotionPlus.

Skyward Sword solo juega con Wii MotionPlus y Nunchuk. El runtime de Tuna Kart
presenta el teclado y los mandos como mando de GameCube, y solo hay Wii
Remote si hay uno real por Bluetooth. Aquí el canal 1 es siempre un Wii
Remote con MotionPlus y Nunchuk (WPAD_DEV_MPLS_PT_FS) y las lecturas de KPAD
(KPADStatus de 0xF0 bytes con los campos de MotionPlus) salen del mando de la
PC o de la consola:

* hle/input/pad.cpp (copia del runtime): en el hilo principal, junto con la
  instantánea del mando de GameCube, se guarda una instantánea "cruda" del
  puerto 1 (botones, los dos sticks y los gatillos, más el teclado);
* tuna_ss_<pid>.cpp: WPADProbe, KPADRead/KPADReadEx, KPADEnableMpls y
  compañía, con un modelo de la postura del Wii Remote (giro y cabeceo), sus
  espadazos (velocidad angular de MotionPlus y aceleración) y el Nunchuk.

Espada (TUNA_SS_ESPADA):
* "natural": perfil contextual y gestos de ocho direcciones. Es el de la consola aunque
  no se elija nada, con la distribución "dolphin" (BIZNAGA_CONTROLES=clasico: la anterior).
* "stick" (por omisión en la PC): el stick derecho es la dirección del corte; al
  soltarlo se da el golpe. Con R2 (o F) el stick derecho apunta.
* "botones": el stick derecho siempre apunta; con R2 (o F) apretado, la
  cruceta da el corte en esa dirección y A la estocada.
"""
import os
import re
from pathlib import Path

HEADER = r"""// Generado por tuna-skyward/tools/runtime/ss_input.py: no editar a mano.
// Instantánea "cruda" del puerto 1 para el Wii Remote virtual de Skyward Sword.
#pragma once
#include <cstdint>

enum TunaSSRawButton : uint32_t {
    kTunaSSSouth = 1u << 0,   // A (Xbox) / X del teclado
    kTunaSSEast = 1u << 1,    // B / Z
    kTunaSSWest = 1u << 2,    // X / C
    kTunaSSNorth = 1u << 3,   // Y / S
    kTunaSSStart = 1u << 4,   // Start / Enter
    kTunaSSBack = 1u << 5,    // Select / Q
    kTunaSSGuide = 1u << 6,   // Guide / H
    kTunaSSLStick = 1u << 7,  // L3 / W
    kTunaSSRStick = 1u << 8,  // R3 / E, teclado numérico 5 o 0
    kTunaSSLShoulder = 1u << 9,   // L1 / A
    kTunaSSRShoulder = 1u << 10,  // R1 / D o Shift
    kTunaSSUp = 1u << 11,     // cruceta / I
    kTunaSSDown = 1u << 12,   // K
    kTunaSSLeft = 1u << 13,   // J
    kTunaSSRight = 1u << 14,  // L
};

struct TunaSSRaw {
    uint32_t buttons;
    uint32_t ms;  // reloj SDL del perfil natural y del selector de partida
    float lx, ly;   // stick izquierdo, -1..1, y hacia arriba
    float rx, ry;   // stick derecho
    float lt, rt;   // gatillos 0..1 (V y F en el teclado)
};

extern "C" void TunaSS_ReadRaw(TunaSSRaw* out, bool menu = false);
"""

PAD_CAPTURE = Path(__file__).with_name("ss_pad.inc").read_text(encoding="utf-8") + r"""
// tuna skyward: instantánea "cruda" del puerto 1 para el Wii Remote virtual
// (tuna_ss_*.cpp). Se toma en el hilo principal con g_padMutex tomado.
TunaSSRaw g_ssRaw{};

float TunaSSAxis(SDL_GameController* pad, SDL_GameControllerAxis axis) {
    const float v = static_cast<float>(SDL_GameControllerGetAxis(pad, axis)) / 32767.0f;
    return std::max(-1.0f, std::min(1.0f, v));
}

void TunaSS_CaptureRawLocked(SDL_GameController* pad) {
    TunaSSRaw r{};
    if (pad != nullptr) {
        for (int i = 0; i <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT; ++i) {
            const auto button = static_cast<SDL_GameControllerButton>(i);
            if (SDL_GameControllerGetButton(pad, button)) r.buttons |= SSPadBit(i);
        }
        r.lx = TunaSSAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        r.ly = -TunaSSAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
        r.rx = TunaSSAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX);
        r.ry = -TunaSSAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY);
        r.lt = std::max(0.0f, TunaSSAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT));
        r.rt = std::max(0.0f, TunaSSAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
    }
    if (g_keyboard) {
        int count = 0;
        const Uint8* k = SDL_GetKeyboardState(&count);
        auto down = [k, count](SDL_Scancode sc) { return k != nullptr && sc < count && k[sc] != 0; };
        if (down(SDL_SCANCODE_X)) r.buttons |= kTunaSSSouth;
        if (down(SDL_SCANCODE_Z)) r.buttons |= kTunaSSEast;
        if (down(SDL_SCANCODE_C)) r.buttons |= kTunaSSWest;
        if (down(SDL_SCANCODE_S)) r.buttons |= kTunaSSNorth;
        if (down(SDL_SCANCODE_RETURN) || down(SDL_SCANCODE_KP_ENTER)) r.buttons |= kTunaSSStart;
        if (down(SDL_SCANCODE_Q)) r.buttons |= kTunaSSBack;
        if (down(SDL_SCANCODE_H)) r.buttons |= kTunaSSGuide;
        if (down(SDL_SCANCODE_W)) r.buttons |= kTunaSSLStick;
        if (down(SDL_SCANCODE_E) || down(SDL_SCANCODE_KP_5) || down(SDL_SCANCODE_KP_0)) r.buttons |= kTunaSSRStick;
        if (down(SDL_SCANCODE_A)) r.buttons |= kTunaSSLShoulder;
        if (down(SDL_SCANCODE_D) || down(SDL_SCANCODE_LSHIFT) || down(SDL_SCANCODE_RSHIFT)) r.buttons |= kTunaSSRShoulder;
        if (down(SDL_SCANCODE_I)) r.buttons |= kTunaSSUp;
        if (down(SDL_SCANCODE_K)) r.buttons |= kTunaSSDown;
        if (down(SDL_SCANCODE_J)) r.buttons |= kTunaSSLeft;
        if (down(SDL_SCANCODE_L)) r.buttons |= kTunaSSRight;
        auto axis = [&down](SDL_Scancode neg, SDL_Scancode pos) {
            return (down(pos) ? 1.0f : 0.0f) - (down(neg) ? 1.0f : 0.0f);
        };
        const float lx = axis(SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT), ly = axis(SDL_SCANCODE_DOWN, SDL_SCANCODE_UP);
        const float rx = axis(SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_6), ry = axis(SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_8);
        if (lx != 0.0f || ly != 0.0f) { r.lx = lx; r.ly = ly; }
        if (rx != 0.0f || ry != 0.0f) { r.rx = rx; r.ry = ry; }
        if (down(SDL_SCANCODE_V)) r.lt = 1.0f;
        if (down(SDL_SCANCODE_F)) r.rt = 1.0f;
    }
    // Salir: Select + Start (− y + del Wii Remote) apretados 1,5 s cierra el juego, como
    // Tuna Galaxy 2. En la consola no hay otra forma de volver a KNULLI.
    static Uint32 quitSince = 0;
    static bool quitHeld = false, quitSent = false;
    const bool quitDown = (r.buttons & kTunaSSStart) && (r.buttons & kTunaSSBack);
    if (!quitDown) {
        quitHeld = false;
        quitSent = false;
    } else if (!quitSent) {
        const Uint32 now = SDL_GetTicks();
        if (!quitHeld) {
            quitHeld = true;
            quitSince = now;
        }
        if (now - quitSince >= 1500u) {
            SDL_Event quit{};
            quit.type = SDL_QUIT;
            if (SDL_PushEvent(&quit) == 1) {
                quitSent = true;
                SDL_Log("[tuna-ss] Select + Start: saliendo");
            }
        }
    }
    g_ssRaw = r;
    if (SSNaturalPad()) ssInputs.push(r, SDL_GetTicks());
}

"""

PAD_ACCESSOR = r"""
// tuna skyward: el Wii Remote virtual lee aquí (hilo del juego).
extern "C" void TunaSS_ReadRaw(TunaSSRaw* out, bool menu)
{
    std::lock_guard<std::mutex> lock(g_padMutex);
    if (SSNaturalPad()) *out = ssInputs.read(SDL_GetTicks(), menu);
    else {
        *out = g_ssRaw;
        if (menu) out->ms = SDL_GetTicks();
    }
}
"""

PAD_MARK = "tuna skyward: instantánea \"cruda\""
SNAP_RX = re.compile(r'^([ \t]*)g_snapshot\[port\]\s*=\s*s;', re.M)
MAIN_RX = re.compile(r'^// -+ hilo principal \(SDL2\) --', re.M)


def patch_pad(dst_rt):
    """Copia del runtime: la instantánea cruda en hle/input/pad.cpp y el encabezado."""
    with open(os.path.join(dst_rt, "include", "tuna_ss_input.h"), "w", encoding="utf-8") as fh:
        fh.write(HEADER)
    path = os.path.join(dst_rt, "src", "hle", "input", "pad.cpp")
    if not os.path.isfile(path):
        raise SystemExit("no hay src/hle/input/pad.cpp en la copia del runtime (¿Tuna Kart sin su overlay?)")
    with open(path, encoding="utf-8") as fh:
        text = fh.read()
    if PAD_MARK in text:
        return "ya estaba"
    if not SNAP_RX.search(text) or not MAIN_RX.search(text) or "g_padMutex" not in text:
        raise SystemExit("hle/input/pad.cpp cambió: no encuentro g_snapshot[port] = s; ni la sección del hilo "
                         "principal (el Wii Remote virtual necesita la versión de Tuna Kart)")
    text = text.replace('#include "tuna_input.h"', '#include "tuna_input.h"\n#include "tuna_ss_input.h"', 1)
    if "void TunaInput_HandleSdlEvent(" not in text:
        raise SystemExit("pad.cpp cambió: falta TunaInput_HandleSdlEvent")
    anchor = "    if (ev.type == SDL_CONTROLLERDEVICEADDED) {"
    if text.count(anchor) != 1:
        raise SystemExit("pad.cpp cambió: no encuentro el punto de entrada de eventos SDL")
    text = text.replace(anchor, "    SSEventLocked(ev);\n" + anchor)
    text = MAIN_RX.sub(lambda m: PAD_CAPTURE.lstrip("\n") + m.group(0), text, count=1)
    text = SNAP_RX.sub(lambda m: "%sif (port == 0) {\n%s    TunaSS_CaptureRawLocked(pad && SDL_GameControllerGetAttached(pad) "
                       "? pad : nullptr);\n%s}\n%s" % (m.group(1), m.group(1), m.group(1), m.group(0)), text, count=1)
    text = text.rstrip("\n") + "\n" + PAD_ACCESSOR
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(text)
    return "aplicado"


# Lo que va dentro de tuna_ss_<pid>.cpp (sin .format: llaves normales).
CPP = r"""
// ---------------------------------------------------------------------------
// Wii Remote virtual: Wii Remote + Nunchuk + Wii MotionPlus en el canal 1.
// ---------------------------------------------------------------------------
#include "tuna_ss_input.h"

#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

extern "C" bool TunaSS_FileSelect();
extern "C" int TunaSS_LayoutNintendo();   // hle/input/pad.cpp

// Qué controles se usan. Lo consultan este archivo, pad.cpp y Biznaga; la regla vive aquí.
//   1. BIZNAGA_CONTROLES=dolphin o clasico    2. TUNA_SS_ESPADA=stick o botones
//   3. cualquier otra cosa: dolphin (en la PC sin TUNA_SS_ESPADA sigue el teclado de siempre)
#ifndef BIZNAGA_CONSOLA
#ifdef __aarch64__
#define BIZNAGA_CONSOLA 1
#else
#define BIZNAGA_CONSOLA 0
#endif
#endif
struct BiznagaEsquema { int tipo; const char *nombre, *origen; };   // 2 dolphin, 1 clasico, 0 otro
static const BiznagaEsquema& BiznagaElegido() {
    static const BiznagaEsquema e = []() -> BiznagaEsquema {
        const char* c = std::getenv("BIZNAGA_CONTROLES");
        const char* s = std::getenv("TUNA_SS_ESPADA");
        auto es = [](const char* a, const char* b) { return a && std::strcmp(a, b) == 0; };
        if (es(c, "dolphin")) return {2, "dolphin", "BIZNAGA_CONTROLES"};
        if (es(c, "clasico")) return {1, "clasico", "BIZNAGA_CONTROLES"};
        if (c && *c) std::fprintf(stderr, "[ss-pad] BIZNAGA_CONTROLES=%s no existe (dolphin o clasico): no se usa\n", c);
        if (es(s, "stick")) return {0, "stick", "TUNA_SS_ESPADA"};
        if (es(s, "botones")) return {0, "botones", "TUNA_SS_ESPADA"};
        if (!BIZNAGA_CONSOLA && !es(s, "natural")) return {0, "stick", "pc"};
        return {2, "dolphin", "predeterminado"};
    }();
    return e;
}
extern "C" int BiznagaControles() { return BiznagaElegido().tipo; }

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kDt = 1.0f / 60.0f;

// KPADStatus de este SDK (0xF0 bytes, con MotionPlus).
[[maybe_unused]] constexpr uint32_t kKpadSize = 0xF0;
[[maybe_unused]] constexpr uint32_t kHold = 0x00, kTrig = 0x04, kRelease = 0x08, kAcc = 0x0C, kAccValue = 0x18, kAccSpeed = 0x1C,
                   kPos = 0x20, kVec = 0x28, kSpeed = 0x30, kHorizon = 0x34, kHoriVec = 0x3C, kHoriSpeed = 0x44,
                   kDist = 0x48, kDistVec = 0x4C, kDistSpeed = 0x50, kAccVertical = 0x54, kDevType = 0x5C,
                   kWpadErr = 0x5D, kDpdValid = 0x5E, kDataFormat = 0x5F, kFsStick = 0x60, kFsAcc = 0x68,
                   kFsAccValue = 0x74, kFsAccSpeed = 0x78, kMplsRot = 0xB0, kMplsAngle = 0xBC, kMplsX = 0xC8,
                   kMplsY = 0xD4, kMplsZ = 0xE0, kMplsTail = 0xEC;

[[maybe_unused]] constexpr uint32_t kDevMplsPtFs = 6, kDevNotFound = 253;
[[maybe_unused]] constexpr int32_t kErrOk = 0, kErrNoController = -1;
[[maybe_unused]] constexpr uint32_t kMplsStatusPtFs = 5;

// Botones del Wii Remote (y Z/C del Nunchuk) en KPADStatus.hold.
[[maybe_unused]] constexpr uint32_t kWLeft = 0x0001, kWRight = 0x0002, kWDown = 0x0004, kWUp = 0x0008, kWPlus = 0x0010,
                   kW2 = 0x0100, kW1 = 0x0200, kWB = 0x0400, kWA = 0x0800, kWMinus = 0x1000, kWZ = 0x2000,
                   kWC = 0x4000, kWHome = 0x8000;

struct V3 { float x, y, z; };

void WF(uint32_t a, float f) { uint32_t u; std::memcpy(&u, &f, 4); Memory::Write32(a, u); }
void WV(uint32_t a, V3 v) { WF(a, v.x); WF(a + 4, v.y); WF(a + 8, v.z); }

enum class Espada { Stick, Botones, Natural };

struct Swing {
    int frame = 0, len = 0;      // len == 0: no hay espadazo en curso
    float mx = 0, my = 0;        // dirección del movimiento en ejes del Wii Remote (x a la izquierda, y arriba)
    bool stab = false, spin = false;
    float yaw0 = 0, pitch0 = 0, yaw1 = 0, pitch1 = 0;
};

struct State {
    std::mutex mu;
    bool init = false;
    Espada modo = Espada::Stick;
    float invX = 1, invY = 1;
    uint32_t prevRaw = 0, prevHold = 0, consumed = 0;
    float yaw = 0, pitch = 0, roll = 0;           // postura: giro (+ a la izquierda) y cabeceo (+ arriba), radianes
    V3 angle{0, 0, 0};
    float posX = 0, posY = 0;
    bool charging = false;
    float chargeX = 0, chargeY = 0, chargeMag = 0;
    Swing sw;
    int shake = 0;
    bool mpls = false;
    int mplsStage = 0, mplsTimer = 0;   // 1: falta avisar 0; 2: esperando; 3: listo
    uint32_t controlCb[4] = {0, 0, 0, 0};
    int logged = 0;
} g;

void InitLocked() {
    if (g.init) return;
    g.init = true;
    const auto& e = BiznagaElegido();
    g.modo = e.tipo ? Espada::Natural : std::strcmp(e.nombre, "botones") == 0 ? Espada::Botones : Espada::Stick;
    const char* ix = std::getenv("TUNA_SS_INVERTIR_X");
    const char* iy = std::getenv("TUNA_SS_INVERTIR_Y");
    g.invX = (ix && std::strcmp(ix, "1") == 0) ? -1.0f : 1.0f;
    g.invY = (iy && std::strcmp(iy, "1") == 0) ? -1.0f : 1.0f;
    std::fprintf(stderr, "[tuna-ss] Wii Remote virtual (MotionPlus + Nunchuk) en el canal 1; mando 0.2.20; espada: %s\n",
                 g.modo == Espada::Natural ? "natural v2" : g.modo == Espada::Stick ? "stick derecho (soltar = golpe)" : "R2 + cruceta / R2 + A");
    std::fprintf(stderr, "[ss-pad] controles=%s origen=%s layout=%s\n", e.nombre, e.origen,
                 TunaSS_LayoutNintendo() ? "nintendo" : "xbox");
}

float Dz(float v) { return std::fabs(v) < 0.15f ? 0.0f : v; }
float Clamp(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
float Approach(float v, float target, float k) { return v + (target - v) * k; }

void StartSwing(float mx, float my, bool stab, bool spin) {
    Swing s;
    s.len = 6;
    s.stab = stab;
    s.spin = spin;
    if (!stab) {
        const float n = std::sqrt(mx * mx + my * my);
        s.mx = n > 0 ? mx / n : 0;
        s.my = n > 0 ? my / n : 0;
        s.yaw0 = -0.6f * s.mx;   s.pitch0 = -0.6f * s.my;   // empieza del lado contrario
        s.yaw1 = 0.8f * s.mx;    s.pitch1 = 0.8f * s.my;
    }
    g.sw = s;
    if (g.logged < 200) {
        ++g.logged;
        std::fprintf(stderr, "[tuna-ss] espadazo %s (x=%.2f y=%.2f)\n",
                     stab ? "estocada" : spin ? "giratorio" : "corte", s.mx, s.my);
    }
}

// La dirección del stick es la del corte: a la derecha en pantalla es -x del Wii Remote.
void Slash(float cx, float cy) { StartSwing(-cx, cy, false, false); }

void AimLocked(float rx, float ry) {
    g.yaw = Clamp(g.yaw - rx * 2.2f * kDt, -0.9f, 0.9f);
    g.pitch = Clamp(g.pitch + ry * 1.8f * kDt, -0.7f, 0.7f);
}

""" + Path(__file__).with_name("ss_natural.inc").read_text(encoding="utf-8") + r"""
// Una vuelta: botones, espada y postura. Devuelve los botones del Wii Remote.
uint32_t StepLocked(const TunaSSRaw& r, V3& rot, V3& accOut, V3& fsAcc) {
    const uint32_t pressed = r.buttons & ~g.prevRaw;
    g.prevRaw = r.buttons;
    const float rx = Dz(r.rx) * g.invX, ry = Dz(r.ry) * g.invY;
    const bool rt = r.rt > 0.5f;

    uint32_t hold = 0;
    if (r.buttons & kTunaSSSouth) hold |= kWA;
    if (r.buttons & kTunaSSEast) hold |= kWB;
    if (r.buttons & kTunaSSWest) hold |= kWC;
    if (r.buttons & kTunaSSNorth) hold |= kW1;
    if (r.lt > 0.5f) hold |= kW2;
    if (r.buttons & kTunaSSStart) hold |= kWPlus;
    if (r.buttons & kTunaSSBack) hold |= kWMinus;
    if (r.buttons & kTunaSSGuide) hold |= kWHome;
    if (r.buttons & kTunaSSLShoulder) hold |= kWZ;
    if (r.buttons & kTunaSSUp) hold |= kWUp;
    if (r.buttons & kTunaSSDown) hold |= kWDown;
    if (r.buttons & kTunaSSLeft) hold |= kWLeft;
    if (r.buttons & kTunaSSRight) hold |= kWRight;

    // El gesto dura varias muestras. No reenviar la misma pulsación como
    // A o cruceta al segundo cuadro, ni al soltar R2 antes que el botón.
    constexpr uint32_t actionMask = kWUp | kWDown | kWLeft | kWRight | kWA;
    g.consumed &= hold;
    if (g.modo == Espada::Botones && rt) g.consumed |= hold & actionMask;
    hold &= ~g.consumed;

    const float yawPrev = g.yaw, pitchPrev = g.pitch;
    if (g.sw.len == 0) {
        if (g.modo == Espada::Stick) {
            if (rt) {
                AimLocked(rx, ry);
                g.charging = false;
                g.chargeMag = 0;
            } else {
                const float mag = std::sqrt(rx * rx + ry * ry);
                if (mag > 0.35f) {
                    if (mag >= g.chargeMag - 0.05f) { g.chargeX = rx / mag; g.chargeY = ry / mag; }
                    g.chargeMag = std::max(g.chargeMag, mag);
                    g.charging = true;
                    g.yaw = Approach(g.yaw, 0.5f * g.chargeX * mag, 0.35f);      // se prepara del lado contrario
                    g.pitch = Approach(g.pitch, -0.5f * g.chargeY * mag, 0.35f);
                } else {
                    if (g.charging && g.chargeMag > 0.7f) Slash(g.chargeX, g.chargeY);
                    g.charging = false;
                    g.chargeMag = 0;
                    g.yaw = Approach(g.yaw, 0.0f, 0.12f);
                    g.pitch = Approach(g.pitch, 0.0f, 0.12f);
                }
            }
            if (pressed & kTunaSSRStick) StartSwing(0, 0, true, false);
        } else {
            AimLocked(rx, ry);
            if (rt) {
                if (pressed & kTunaSSUp) Slash(0, 1);
                else if (pressed & kTunaSSDown) Slash(0, -1);
                else if (pressed & kTunaSSLeft) Slash(-1, 0);
                else if (pressed & kTunaSSRight) Slash(1, 0);
                else if (pressed & kTunaSSSouth) StartSwing(0, 0, true, false);
            }
        }
        if (pressed & kTunaSSLStick) StartSwing(1, 0, false, true);   // giratorio: los dos a la vez
    }

    // aceleración cinemática (ejes del Wii Remote) del espadazo en curso
    V3 a{0, 0, 0}, fa{0, 0, 0};
    rot = {0, 0, 0};
    if (g.sw.len > 0) {
        Swing& s = g.sw;
        const int k = s.frame;
        const float t = static_cast<float>(k + 1) / static_cast<float>(s.len);
        if (s.stab) {
            const float az = k < 2 ? 3.0f : k < 4 ? -5.0f : 0.0f;
            a = {0, 0, az};
            g.yaw = Approach(g.yaw, 0.0f, 0.5f);
            g.pitch = Approach(g.pitch, 0.0f, 0.5f);
        } else {
            const float amp = k < 2 ? 4.0f : k < 4 ? -4.5f : k < 5 ? -1.0f : 0.0f;
            a = {amp * s.mx, amp * s.my, 0};
            g.yaw = s.yaw0 + (s.yaw1 - s.yaw0) * t;
            g.pitch = s.pitch0 + (s.pitch1 - s.pitch0) * t;
            rot.y = 4.0f * s.mx;    // girar hacia la izquierda: +Y
            rot.x = -4.0f * s.my;   // levantar la punta: -X
            if (s.spin) fa = {amp * s.mx, 0, 0};
        }
        if (++s.frame >= s.len) s = Swing{};
    } else {
        rot.y = (g.yaw - yawPrev) / (2 * kPi * kDt);
        rot.x = -(g.pitch - pitchPrev) / (2 * kPi * kDt);
    }

    // Nunchuk: R1 (D o Shift) lo agita (escudo)
    if (r.buttons & kTunaSSRShoulder) {
        ++g.shake;
        fa.x += 2.6f * std::sin(g.shake * 1.9f);
        fa.y += 2.2f * std::cos(g.shake * 1.9f);
    } else {
        g.shake = 0;
    }

    // KPAD mide -(aceleración + gravedad hacia arriba); en reposo (0, -1, 0)
    const float cy = std::cos(g.yaw), sy = std::sin(g.yaw), cp = std::cos(g.pitch), sp = std::sin(g.pitch);
    const V3 X{cy, 0, -sy};
    const V3 Z{sy * cp, sp, cy * cp};
    const V3 Y{Z.y * X.z - Z.z * X.y, Z.z * X.x - Z.x * X.z, Z.x * X.y - Z.y * X.x};
    accOut = {-(a.x + X.y), -(a.y + Y.y), -(a.z + Z.y)};
    fsAcc = {-fa.x, -(fa.y + 1.0f), -fa.z};
    return hold;
}

// Una mano nunca está quieta del todo, y los sensores de un Wii Remote tampoco dan
// ceros exactos. Un mando perfectamente inmóvil deja vectores de longitud cero, que
// el juego divide entre sí. Temblor de 0,1 grados: no se ve ni llega a ser un gesto.
struct Temblor { float yaw = 0, pitch = 0, roll = 0; };
Temblor TemblorLocked(V3& rot, V3& acc, V3& fsAcc) {
    static uint32_t n = 0;
    static Temblor antes;
    const float t = static_cast<float>(n++ % 216000) * kDt;   // una hora
    const Temblor e{.0011f * std::sin(t * 21.7f + .4f) + .0006f * std::sin(t * 37.1f + 1.1f),
                    .0013f * std::sin(t * 18.9f + 2.f) + .0005f * std::sin(t * 41.3f + .7f),
                    .0012f * std::sin(t * 23.3f + .9f) + .0006f * std::sin(t * 33.7f + 2.3f)};
    const float k = 1 / (2 * kPi * kDt);
    rot.x -= (e.pitch - antes.pitch) * k; rot.y += (e.yaw - antes.yaw) * k; rot.z += (e.roll - antes.roll) * k;
    antes = e;
    acc.x += .004f * std::sin(t * 29.3f + .5f); acc.y += .003f * std::sin(t * 25.1f + 1.7f); acc.z += .004f * std::sin(t * 35.9f + 2.9f);
    fsAcc.x += .003f * std::sin(t * 27.7f + 1.3f); fsAcc.y += .003f * std::sin(t * 31.9f + .2f); fsAcc.z += .003f * std::sin(t * 22.1f + 2.1f);
    return e;
}

void WriteSampleLocked(uint32_t p, uint32_t hold, V3 rot, V3 acc, V3 fsAcc, float lx, float ly) {
    // Solo con la espada en la mano: al apuntar o en los menús movería la mira.
    Temblor te;
    if (g.modo != Espada::Natural || n.mode == Mode::Foot || n.mode == Mode::Gesture) te = TemblorLocked(rot, acc, fsAcc);
    const uint32_t trig = hold & ~g.prevHold, release = g.prevHold & ~hold;
    g.prevHold = hold;
    for (uint32_t o = 0; o < kKpadSize; o += 4) Memory::Write32(p + o, 0);
    Memory::Write32(p + kHold, hold);
    Memory::Write32(p + kTrig, trig);
    Memory::Write32(p + kRelease, release);
    WV(p + kAcc, acc);
    const float accValue = std::sqrt(acc.x * acc.x + acc.y * acc.y + acc.z * acc.z);
    WF(p + kAccValue, accValue);
    WF(p + kAccSpeed, 0.0f);
    const bool menu = n.mode == Mode::Menu;
    const float px = menu ? n.menu.x : Clamp(-g.yaw / 0.6f, -1.5f, 1.5f);
    const float py = menu ? n.menu.y : Clamp(-g.pitch / 0.45f, -1.5f, 1.5f);
    WF(p + kPos, px); WF(p + kPos + 4, py);
    WF(p + kVec, px - g.posX); WF(p + kVec + 4, py - g.posY);
    WF(p + kSpeed, std::sqrt((px - g.posX) * (px - g.posX) + (py - g.posY) * (py - g.posY)));
    g.posX = px; g.posY = py;
    WF(p + kHorizon, std::cos(g.roll)); WF(p + kHorizon + 4, std::sin(g.roll));
    WF(p + kHoriVec, 0.0f); WF(p + kHoriVec + 4, 0.0f);
    WF(p + kHoriSpeed, 0.0f);
    WF(p + kDist, 2.0f); WF(p + kDistVec, 0.0f); WF(p + kDistSpeed, 0.0f);
    WF(p + kAccVertical, 0.0f); WF(p + kAccVertical + 4, -1.0f);
    Memory::Write8(p + kDevType, static_cast<uint8_t>(kDevMplsPtFs));
    Memory::Write8(p + kWpadErr, 0);
    Memory::Write8(p + kDpdValid, (std::fabs(px) <= 1.0f && std::fabs(py) <= 1.0f) ? 2 : 0);
    Memory::Write8(p + kDataFormat, 5);
    WF(p + kFsStick, Clamp(Dz(lx), -1.0f, 1.0f)); WF(p + kFsStick + 4, Clamp(Dz(ly), -1.0f, 1.0f));
    WV(p + kFsAcc, fsAcc);
    WF(p + kFsAccValue, std::sqrt(fsAcc.x * fsAcc.x + fsAcc.y * fsAcc.y + fsAcc.z * fsAcc.z));
    WF(p + kFsAccSpeed, 0.0f);
    WV(p + kMplsRot, rot);
    g.angle = {g.angle.x + rot.x * kDt, g.angle.y + rot.y * kDt, g.angle.z + rot.z * kDt};
    WV(p + kMplsAngle, g.angle);
    const float cy = std::cos(g.yaw + te.yaw), sy = std::sin(g.yaw + te.yaw), cp = std::cos(g.pitch + te.pitch), sp = std::sin(g.pitch + te.pitch);
    const V3 Z{sy * cp, sp, cy * cp};
    V3 X{}, Y{};
    const float roll = g.roll;
    g.roll += te.roll;
    NaturalAxes(cy, sy, cp, sp, X, Y);
    g.roll = roll;
    WV(p + kMplsX, X); WV(p + kMplsY, Y); WV(p + kMplsZ, Z);
    Memory::Write32(p + kMplsTail, 0);
}

// Avisa al juego (KPADSetControlMplsCallback) como lo haría KPAD: 0 al empezar,
// 1 cuando MotionPlus + Nunchuk ya están configurados.
[[maybe_unused]] void DeliverMpls(CpuContext* ctx, uint32_t cb, uint32_t chan, int32_t code) {
    if (cb == 0 || !TranslatedFunctionRegistry::FindByAddressPtr(cb)) return;
    uint32_t saved[8];
    std::memcpy(saved, &ctx->gpr[3], sizeof(saved));
    ctx->gpr[3] = chan;
    ctx->gpr[4] = static_cast<uint32_t>(code);
    InvokeIndirectCpu(cb, ctx);
    std::memcpy(&ctx->gpr[3], saved, sizeof(saved));
}

""" + Path(__file__).with_name("ss_guion.inc").read_text(encoding="utf-8") + r"""
[[maybe_unused]] int32_t ReadImpl(CpuContext* ctx, uint32_t chan, uint32_t samples, uint32_t count, uint32_t errPtr) {
    if (chan != 0) {
        if (errPtr) Memory::Write32(errPtr, static_cast<uint32_t>(kErrNoController));
        return 0;
    }
    uint32_t cb = 0;
    int32_t code = 0;
    bool deliver = false;
    const bool sample = samples != 0 && count > 0 && count <= 0x7FFFFFFFu;
    {
        std::lock_guard<std::mutex> lock(g.mu);
        InitLocked();
        if (g.mpls && g.mplsStage == 1) {
            deliver = true; code = 0; g.mplsStage = 2; g.mplsTimer = 8;
        } else if (g.mpls && g.mplsStage == 2 && --g.mplsTimer <= 0) {
            deliver = true; code = 1; g.mplsStage = 3;
            std::fprintf(stderr, "[tuna-ss] MotionPlus + Nunchuk configurados\n");
        }
        cb = g.controlCb[0];
        if (sample) {
            TunaSSRaw r{};
            const bool files = TunaSS_FileSelect();
            static bool wasFiles = false;
            if (files != wasFiles) {
                std::fprintf(stderr, "[ss-pad] menu relativo Galaxy 2 selector=%d\n", int(files));
                wasFiles = files;
                if (files) {
                    n.mode = Mode::Auto;
                    g.charging = false;
                    g.chargeMag = 0;
                    g.shake = 0;
                    g.consumed = 0;
                }
            }
            const bool natural = g.modo == Espada::Natural;
            TunaSS_ReadRaw(&r, files || (natural && (n.mode == Mode::Menu || n.mode == Mode::Auto)));
            const TunaSSRaw crudo = r;
            if (guion().manda()) r = {}, r.ms = crudo.ms;
            V3 rot{}, acc{}, fsAcc{};
            uint32_t hold;
            if (files) {
                // Solo mientras el juego tiene enlazado el selector. Un actor
                // de la escena de fondo no debe activar la cámara ni la espada.
                hold = NaturalStep(r, {}, rot, acc, fsAcc, true);
            } else if (natural) {
                hold = NaturalStep(r, ReadPlayer(ctx->gpr[13]), rot, acc, fsAcc);
            } else {
                if (n.mode == Mode::Menu) {
                    n.mode = Mode::Auto;
                    g.yaw = g.pitch = g.posX = g.posY = 0;
                }
                hold = StepLocked(r, rot, acc, fsAcc);
            }
            WriteSampleLocked(samples, hold, rot, acc, fsAcc, r.lx, r.ly);
            if (guion().fase) guion().paso(samples, crudo, ReadPlayer(ctx->gpr[13]));
        }
    }
    if (deliver) DeliverMpls(ctx, cb, 0, code);
    if (errPtr) Memory::Write32(errPtr, static_cast<uint32_t>(kErrOk));
    return sample ? 1 : 0;
}
} // namespace

// La llama el vigilante de Biznaga desde otro hilo cuando el juego se queda parado.
// Sin candado: el juego podría tenerlo cogido.
extern "C" void TunaSS_VolcarCaja();
extern "C" void TunaSS_VolcarCaja() { SSVolcar(); }
"""

# nombre en symbols.txt: (función nativa, cuerpo)
FUNCS = {
    "WPADProbe": ("TunaSS_WPADProbe",
                  "const uint32_t chan = ctx->gpr[3], typePtr = ctx->gpr[4];\n"
                  "    if (typePtr) Memory::Write32(typePtr, chan == 0 ? kDevMplsPtFs : kDevNotFound);\n"
                  "    ctx->gpr[3] = static_cast<uint32_t>(chan == 0 ? kErrOk : kErrNoController);"),
    "KPADRead": ("TunaSS_KPADRead",
                 "ctx->gpr[3] = static_cast<uint32_t>(ReadImpl(ctx, ctx->gpr[3], ctx->gpr[4], ctx->gpr[5], 0));"),
    "KPADReadEx": ("TunaSS_KPADReadEx",
                   "ctx->gpr[3] = static_cast<uint32_t>(ReadImpl(ctx, ctx->gpr[3], ctx->gpr[4], ctx->gpr[5], "
                   "ctx->gpr[6]));"),
    "KPADEnableMpls": ("TunaSS_KPADEnableMpls",
                       "std::lock_guard<std::mutex> lock(g.mu);\n"
                       "    if (ctx->gpr[3] == 0 && !g.mpls) { g.mpls = true; g.mplsStage = 1; }"),
    "KPADDisableMpls": ("TunaSS_KPADDisableMpls",
                        "std::lock_guard<std::mutex> lock(g.mu);\n"
                        "    if (ctx->gpr[3] == 0) { g.mpls = false; g.mplsStage = 0; }"),
    "KPADGetMplsStatus": ("TunaSS_KPADGetMplsStatus",
                          "std::lock_guard<std::mutex> lock(g.mu);\n"
                          "    ctx->gpr[3] = (ctx->gpr[3] == 0 && g.mpls && g.mplsStage == 3) ? kMplsStatusPtFs : 0u;"),
    "KPADSetControlMplsCallback": ("TunaSS_KPADSetControlMplsCallback",
                                   "std::lock_guard<std::mutex> lock(g.mu);\n"
                                   "    if (ctx->gpr[3] < 4) g.controlCb[ctx->gpr[3]] = ctx->gpr[4];"),
    "KPADStartMplsCalibration": ("TunaSS_KPADStartMplsCalibration", "(void)ctx;   // ya calibrado"),
    "KPADWorkMplsCalibration": ("TunaSS_KPADWorkMplsCalibration",
                                "ctx->fpr[1].d = 0.0;   // 0: calibración terminada"),
    "KPADStopMplsCalibration": ("TunaSS_KPADStopMplsCalibration", "(void)ctx;"),
}

# Sustituciones heredadas de Mario Kart que estas reemplazan o que escriben con
# el formato de su SDK (KPADStatus de 0x84 bytes): se apagan.
REPLACES = list(FUNCS) + ["KPADGetUnifiedWpadStatus"]
