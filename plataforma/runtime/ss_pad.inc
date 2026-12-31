// Cola corta del puerto 1. Todos los accesos están bajo g_padMutex.
// Los eventos llegan en ráfagas si la GPU retrasa el sondeo de SDL.
//
// Esquema único, Switch HD. SDL2 da los botones por posición: su B es el de la derecha,
// que en un mando Nintendo es la letra A. Aquí se nombran por letra (South es la A del
// mando) y nada más vuelve a girarlos: ni layout.txt ni TUNA_PAD_* cuentan.
static uint32_t SSPadBit(int button) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_B: return kTunaSSSouth;   // derecha: A
    case SDL_CONTROLLER_BUTTON_A: return kTunaSSEast;    // abajo: B
    case SDL_CONTROLLER_BUTTON_Y: return kTunaSSWest;    // arriba: X
    case SDL_CONTROLLER_BUTTON_X: return kTunaSSNorth;   // izquierda: Y
    case SDL_CONTROLLER_BUTTON_START: return kTunaSSStart;
    case SDL_CONTROLLER_BUTTON_BACK: return kTunaSSBack;
    case SDL_CONTROLLER_BUTTON_GUIDE: return kTunaSSGuide;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return kTunaSSLStick;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return kTunaSSRStick;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return kTunaSSLShoulder;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return kTunaSSRShoulder;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return kTunaSSUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return kTunaSSDown;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return kTunaSSLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return kTunaSSRight;
    default: return 0;
    }
}

@GESTOS@
// Golpes del stick derecho. Se reconocen con cada evento, no con cada lectura del juego:
// a 20 lecturas por segundo, un ida y vuelta rápido cabe entero entre dos.
struct SSGestos {
    enum { Bloqueado, Centro, Viaje, Borde } e = Centro;
    static constexpr uint32_t kRapido = 130;   // del centro (o del otro lado) al borde
    static constexpr uint32_t kGiro = 560;     // del primer golpe al tercero
    uint32_t sale = 0, bomba = 0, antes = 0;
    bool fuera = false;
    float bx = 0, by = 0;
    struct Golpe { uint32_t ms = 0; float x = 0, y = 0; } h1, h2;
    // SDL sella los eventos al recogerlos. Lo único seguro de un trayecto es lo que pasó
    // antes del sondeo anterior: con la imagen a 100 ms, un golpe partido en dos sondeos
    // sigue siendo un golpe.
    bool rapido(uint32_t desde) const { return int32_t(antes - desde) <= int32_t(kRapido); }
    static uint32_t codigo(uint32_t tipo, float x, float y) {
        const int d = (int(std::lround(std::atan2(y, x) * 4 / 3.14159265f)) + 8) & 7;
        return tipo | uint32_t(d) << kSSDir;
    }
    uint32_t paso(float x, float y, uint32_t ms, bool camara) {
        if (ms != bomba) antes = bomba, bomba = ms;
        const float r = std::sqrt(x * x + y * y);
        if (camara) {                            // L1: el stick es de la cámara
            e = Bloqueado;
            h1 = h2 = {};
            return 0;
        }
        if (r <= .30f) {
            const bool llega = e != Centro;
            e = Centro;
            fuera = false;
            return llega ? kSSCentro : 0;
        }
        if (e == Bloqueado) return 0;
        if (e == Centro) e = Viaje, sale = ms;
        if (r < .78f) {
            if (e == Borde && !fuera) fuera = true, sale = ms;
            return 0;
        }
        const float ux = x / r, uy = y / r;
        bool golpe = false;
        if (e == Viaje) golpe = rapido(sale);
        else if (ux * bx + uy * by < -.7f) golpe = !fuera || rapido(sale);   // de un borde al otro
        e = Borde;
        fuera = false;
        bx = ux, by = uy;
        if (!golpe) return 0;
        const uint32_t holgura = std::min<uint32_t>(bomba - antes, 150);
        const bool ida = h1.ms && h2.ms && ms - h2.ms <= kGiro + holgura && ux * h1.x + uy * h1.y < -.7f && ux * h2.x + uy * h2.y > .7f;
        const bool lados = std::fabs(ux) > .8f && std::fabs(h1.x) > .7f && std::fabs(h2.x) > .7f;
        const bool alto = uy > .8f && h1.y < -.7f && h2.y > .7f;
        if (ida && (lados || alto)) {
            h1 = h2 = {};
            return codigo(lados ? kSSGiroH : kSSGiroV, ux, uy);
        }
        h2 = h1;
        h1 = {ms ? ms : 1, ux, uy};
        return codigo(kSSCorte, ux, uy);
    }
    // X e Y llegan por separado: la diagonal se completa en el evento siguiente.
    void corregir(float x, float y) {
        const float r = std::sqrt(x * x + y * y);
        if (r > 0) bx = h1.x = x / r, by = h1.y = y / r;
    }
};

struct SSInputQueue {
    static constexpr unsigned kMax = 32;
    struct Entrada { TunaSSRaw v{}; bool digital = false; } q[kMax]{};
    TunaSSRaw latest{};
    SSGestos gestos;
    unsigned first = 0, size = 0;
    bool reset = false, camara = false;
    void clear() { *this = {}; reset = true; gestos.e = SSGestos::Bloqueado; }
    static uint32_t gesto(const TunaSSRaw& v) { return v.buttons & kSSGesto; }
    static float radius2(const TunaSSRaw& v) { return v.rx*v.rx + v.ry*v.ry; }
    // Lo que se pulsa casi a la vez es una sola orden: L2 y el stick, dos botones. Solo se
    // junta lo que suma: nunca se pierde un toque ni un golpe.
    static bool joins(const TunaSSRaw& a, const TunaSSRaw& b, bool digital) {
        if (gesto(a) && (gesto(b) == kSSCorte || (b.buttons & kSSCentro))) return false;   // dos cortes son dos
        if (!digital) return true;
        if (b.ms - a.ms > 30 || (a.buttons & ~b.buttons & kSSTeclas)) return false;
        return !((a.lt > .5f && b.lt <= .5f) || (a.rt > .5f && b.rt <= .5f));
    }
    void push(TunaSSRaw v, uint32_t now) {
        v.ms = now;
        v.buttons &= kSSTeclas;
        const bool digital = latest.buttons != v.buttons || (latest.rt>.5f) != (v.rt>.5f) ||
                             (latest.lt>.5f) != (v.lt>.5f);
        latest = v;
        camara = (v.buttons & kTunaSSLShoulder) && v.lt <= .5f;
        const uint32_t g = gestos.paso(v.rx, v.ry, now, camara);
        if (!digital && !g) {
            if (size) {
                auto& last = q[(first + size - 1) % kMax].v;
                if (gesto(last) == kSSCorte && now - last.ms <= 35 && radius2(v) > radius2(last) &&
                    v.rx*last.rx + v.ry*last.ry > 0) {
                    last.rx = v.rx, last.ry = v.ry;
                    last.buttons = (last.buttons & ~(kSSGesto | 7u << kSSDir)) | SSGestos::codigo(kSSCorte, v.rx, v.ry);
                    gestos.corregir(v.rx, v.ry);
                }
            }
            return;
        }
        if (size == kMax) first = size = 0;
        q[(first + size++) % kMax] = {v, digital};
        q[(first + size - 1) % kMax].v.buttons |= g;
    }
    Entrada pop() {
        const Entrada e = q[first];
        first = (first+1) % kMax;
        --size;
        return e;
    }
    TunaSSRaw read(uint32_t now, bool menu = false) {
        while (size) {
            auto [v, digital] = pop();
            // Un botón pulsado durante un tirón de la imagen no se tira; un golpe viejo del stick sí.
            if (now - v.ms > (digital ? 1000u : 400u)) continue;
            while (size && joins(v, q[first].v, q[first].digital)) {
                const uint32_t antes = v.buttons;
                const Entrada e = pop();
                v = e.v;
                digital |= e.digital;
                v.buttons |= antes & kSSCentro;
                if (!gesto(v)) v.buttons |= antes & (kSSGesto | 7u << kSSDir);
            }
            if (reset) reset = false, v.buttons |= kSSReset;
            if (menu) {
                // Conservar pulsaciones breves, pero no reproducir los picos de
                // combate cuando el usuario ya soltó el puntero.
                if (!digital && !(v.buttons & kSSReset)) continue;
                v.rx = latest.rx;
                v.ry = latest.ry;
                v.lx = latest.lx;
                v.ly = latest.ly;
                v.ms = now;
            }
            return v;
        }
        TunaSSRaw v = latest;
        v.ms = now;
        if (reset) reset = false, v.buttons |= kSSReset;
        return v;
    }
};
static SSInputQueue ssInputs;

[[maybe_unused]] static void SSEventLocked(const SDL_Event& ev) {
    if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
        ssInputs.clear();
        return;
    }
    if (!g_ports[0]) return;
    const auto port = InstanceId(g_ports[0]);
    TunaSSRaw v = ssInputs.latest;
    if (ev.type == SDL_CONTROLLERDEVICEREMOVED && ev.cdevice.which == port) {
        ssInputs.clear();
        return;
    }
    if (ev.type == SDL_CONTROLLERBUTTONDOWN || ev.type == SDL_CONTROLLERBUTTONUP) {
        if (ev.cbutton.which != port) return;
        const auto bit = SSPadBit(ev.cbutton.button);
        if (ev.type == SDL_CONTROLLERBUTTONDOWN) v.buttons |= bit;
        else v.buttons &= ~bit;
    } else if (ev.type == SDL_CONTROLLERAXISMOTION && ev.caxis.which == port) {
        const float value = std::max(-1.f, ev.caxis.value / 32767.f);
        switch (ev.caxis.axis) {
        case SDL_CONTROLLER_AXIS_RIGHTX: v.rx = value; break;
        case SDL_CONTROLLER_AXIS_RIGHTY: v.ry = -value; break;
        case SDL_CONTROLLER_AXIS_LEFTX: v.lx = value; break;
        case SDL_CONTROLLER_AXIS_LEFTY: v.ly = -value; break;
        case SDL_CONTROLLER_AXIS_TRIGGERLEFT: v.lt = value; break;
        case SDL_CONTROLLER_AXIS_TRIGGERRIGHT: v.rt = value; break;
        default: return;
        }
    } else return;
    ssInputs.push(v, ev.common.timestamp);
}
