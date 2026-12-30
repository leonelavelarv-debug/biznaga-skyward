// Cola corta del puerto 1. Todos los accesos están bajo g_padMutex.
// Los eventos llegan en ráfagas si la GPU retrasa el sondeo de SDL.
// El esquema lo decide tuna_ss_*.cpp: 2 dolphin, 1 clasico, 0 stick o botones.
extern "C" int BiznagaControles();
static bool SSNaturalPad() { return BiznagaControles() != 0; }

static bool SSDebugButtons() {
    static const bool enabled = [] {
        const char* value = std::getenv("TUNA_DEBUG");
        return value && *value && std::strcmp(value, "0") != 0;
    }();
    return enabled;
}

// SDL2 usa posiciones Xbox. Una elección explícita manda sobre el ajuste
// antiguo para evitar que el lanzador y el runtime inviertan dos veces.
static bool SSNintendoLayout() {
    static const int layout = [] {
        const char* p = std::getenv("TUNA_PAD_LAYOUT");
        if (p && std::strcmp(p,"nintendo")==0) return 1;
        if (p && std::strcmp(p,"xbox")==0) return 0;
        return -1;
    }();
    return layout >= 0 ? layout == 1 : (g_swapAB != SSNaturalPad());
}

extern "C" int TunaSS_LayoutNintendo() { return SSNintendoLayout(); }

static uint32_t SSPadBit(int button) {
    const bool swap = SSNintendoLayout();
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return swap ? kTunaSSEast : kTunaSSSouth;
    case SDL_CONTROLLER_BUTTON_B: return swap ? kTunaSSSouth : kTunaSSEast;
    case SDL_CONTROLLER_BUTTON_X: return swap ? kTunaSSNorth : kTunaSSWest;
    case SDL_CONTROLLER_BUTTON_Y: return swap ? kTunaSSWest : kTunaSSNorth;
    case SDL_CONTROLLER_BUTTON_START: return kTunaSSStart;
    case SDL_CONTROLLER_BUTTON_BACK: return kTunaSSBack;
    case SDL_CONTROLLER_BUTTON_GUIDE: return kTunaSSGuide;
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return SSDebugButtons() ? 0u : kTunaSSLStick;
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return SSDebugButtons() ? 0u : kTunaSSRStick;
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return kTunaSSLShoulder;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return kTunaSSRShoulder;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return kTunaSSUp;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return kTunaSSDown;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return kTunaSSLeft;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return kTunaSSRight;
    default: return 0;
    }
}

// Marca de la primera muestra tras perder el foco o desconectar el mando.
constexpr uint32_t kSSReset = 1u << 31;
struct SSInputQueue {
    static constexpr unsigned kMax = 32;
    TunaSSRaw q[kMax]{}, latest{};
    bool digitalEdge[kMax]{};
    unsigned first = 0, size = 0;
    bool reset = false;
    void clear() { *this = {}; reset = true; }
    // Lo que se pulsa casi a la vez es una sola orden: L2, R1 y el stick de un remate.
    // Solo se junta lo que suma botones o lleva el stick al borde; nunca se pierde un toque.
    static bool joins(const TunaSSRaw& a, const TunaSSRaw& b) {
        if (b.ms - a.ms > 30 || (a.buttons & ~b.buttons)) return false;
        if ((a.lt > .5f && b.lt <= .5f) || (a.rt > .5f && b.rt <= .5f)) return false;
        return !(zone(a) == 2 && zone(b) != 2);
    }
    static float radius2(const TunaSSRaw& v) { return v.rx*v.rx + v.ry*v.ry; }
    static int zone(const TunaSSRaw& v) {
        return radius2(v) <= .25f*.25f ? 0 : radius2(v) >= .78f*.78f ? 2 : 1;
    }
    void push(TunaSSRaw v, uint32_t now) {
        v.ms = now;
        const bool digital = latest.buttons != v.buttons || (latest.rt>.5f) != (v.rt>.5f) ||
                             (latest.lt>.5f) != (v.lt>.5f);
        const int a = zone(latest), b = zone(v);
        latest = v;
        if (!digital && !(a != b && (b == 0 || b == 2))) {
            // SDL entrega X e Y por separado. Conservar el pico de la diagonal.
            if (size && b == 2) {
                auto& last = q[(first + size - 1) % kMax];
                if (zone(last) == 2 && radius2(v) >= radius2(last) && now - last.ms <= 35) last = v;
            }
            return;
        }
        if (size == kMax) first = size = 0;
        const auto tail = (first + size++) % kMax;
        digitalEdge[tail] = digital;
        q[tail] = v;
    }
    TunaSSRaw read(uint32_t now, bool menu = false) {
        while (size) {
            const auto index = first;
            first = (first+1) % kMax;
            --size;
            TunaSSRaw v = q[index];
            // Un botón pulsado durante un tirón de la imagen no se tira; un golpe viejo del stick sí.
            const bool nuevo = BiznagaControles() == 2;
            if (now - v.ms > (nuevo && digitalEdge[index] ? 1000u : 250u)) continue;
            bool digital = digitalEdge[index];
            while (nuevo && size && joins(v, q[first])) {
                v = q[first];
                digital |= digitalEdge[first];
                first = (first+1) % kMax;
                --size;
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
    if (!SSNaturalPad()) return;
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
