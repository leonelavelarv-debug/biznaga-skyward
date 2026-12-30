// Perfil natural. Bajo g.mu, en el hilo que solicita la muestra KPAD.
// El invitado conserva el control de inventario, acciones y animaciones.
struct PlayerView {
    uint32_t ptr = 0, ride = 0, state = 0, flags = 0, camera = 0, action = 0;
    uint32_t attack = 0, cut = 0;   // golpe en curso y su dirección, según el juego
    float x = 0, z = 0;
};
uint32_t SSBe32(const uint8_t* p) {
    return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}
float SSFloat(const uint8_t* p) { const uint32_t u = SSBe32(p); float f; std::memcpy(&f,&u,4); return f; }
bool SSAddress(uint32_t addr) {
    return !(addr & 3) && ((addr >= 0x80004000 && addr <= 0x817ffc90) ||
                           (addr >= 0x90000000 && addr <= 0x93fffc90));
}
PlayerView SSActor(uint32_t addr) {
    if (!SSAddress(addr)) return {};
    const auto* p = Memory::GetPointer(addr, 0x370);
    // fBase_c: PLAYER (200), ACTIVE (1), sin petición de borrado, tabla virtual.
    if (!p || SSBe32(p+8) != 0x00c80100 || !SSAddress(SSBe32(p+0x60)) || p[0x339] > 3) return {};
    return {addr, p[0x339], SSBe32(p+0x348), SSBe32(p+0x364), SSBe32(p+0x368), SSBe32(p+0x36c),
            p[0x338], SSBe32(p+0x338) & 0xffff, SSFloat(p+0xc0), SSFloat(p+0xc8)};
}
PlayerView ReadPlayer(uint32_t sda) {
    // No usar la dirección de SOUE01 en SOUP01. Solo desplazamientos de 16 bits de r13.
    static uint32_t base = 0, slot = 0, retry = 0;
    if (sda != base) { base = sda; slot = retry = 0; }
    if ((sda & 3) || sda < 0x80008000 || sda > 0x817f8000) return {};
    if (slot) {
        const auto* p = Memory::GetPointer(slot, 4);
        const auto a = p ? SSActor(SSBe32(p)) : PlayerView{};
        if (a.ptr) return a;
        slot = 0;
    }
    if (retry) { --retry; return {}; }
    retry = 29;
    const auto* p = Memory::GetPointer(sda-0x8000, 0x10000);
    if (!p) return {};
    PlayerView found{};
    uint32_t candidate = 0;
    for (unsigned i=0; i<0x10000; i+=4) {
        const uint32_t addr = SSBe32(p+i);
        if (!addr || addr == found.ptr) continue;
        const auto a = SSActor(addr);
        if (!a.ptr) continue;
        if (found.ptr) return {}; // dos jugadores distintos durante la transición
        found = a;
        candidate = sda-0x8000+i;
    }
    if (found.ptr) { slot = candidate; retry = 0; }
    return found;
}

enum class Mode { Auto, Menu, Foot, Wheel, Aim, Bird, Fall, Beetle, Swim, Balance, Rope,
                  Cart, Boat, Harp, Dial, Lock, Bomb, Gesture, Pull };
// IDs opcionales de la copia local, en hexadecimal igual que en launcher.log.
uint32_t SSActionId(const char* name) {
    const char* value = std::getenv(name);
    if (!value || !*value) return ~0u;
    char* end = nullptr;
    const auto id = std::strtoul(value,&end,16);
    return end != value && !*end && id <= 0xffff ? uint32_t(id) : ~0u;
}
Mode SSConfigured(uint32_t action) {
    struct Entry { uint32_t id; Mode mode; };
    static const Entry entries[] = {
        {SSActionId("TUNA_SS_ACCION_BOMBA"),Mode::Bomb},
        {SSActionId("TUNA_SS_ACCION_GLIFO"),Mode::Lock},
        {SSActionId("TUNA_SS_ACCION_LIRA"),Mode::Harp},
        {SSActionId("TUNA_SS_ACCION_MIRA"),Mode::Aim},
        {SSActionId("TUNA_SS_ACCION_GESTO"),Mode::Gesture}
    };
    for (auto entry : entries) if (entry.id != ~0u && entry.id == action) return entry.mode;
    return Mode::Auto;
}
Mode DetectMode(const PlayerView& p) {
    if (!p.ptr) return Mode::Menu;
    if (p.state & 0x800180u) return Mode::Wheel; // C, alforja, B
    if (p.ride == 1) return Mode::Cart;
    if (p.ride == 2 || p.action == 0x8a) return Mode::Bird;
    if (p.ride == 3) return Mode::Boat;
    const auto overrideMode = SSConfigured(p.action);
    if (overrideMode != Mode::Auto) return overrideMode;
    if (p.action == 0x13) return Mode::Fall;
    if (p.action == 0x86) return Mode::Dial;
    if (p.action == 0x9b) return Mode::Pull;
    if (p.flags & 0x800000 || p.action == 0x81) return Mode::Balance;
    if (p.flags & 0x430000) return Mode::Rope;
    if (p.flags & 0x40000) return Mode::Swim;
    if (p.camera & 0x10) return Mode::Beetle;
    if (p.action == 0x8d || p.action == 0x8e) return Mode::Gesture;
    if ((p.state & 0x40000) || (p.camera & 0x1c6) || p.action == 0x68) return Mode::Aim;
    if (p.flags & 0x400) return Mode::Menu;
    if (p.state & 0x80000000) return Mode::Gesture;
    return Mode::Foot;
}

struct MenuInput {
    uint32_t last = 0;
    float x = 0, y = 0; // coordenadas KPAD, derecha y abajo positivas
    bool clock = false, blocked = false;
};

constexpr int kTugUp = 140;   // paso del tirón en que la espada queda en alto
struct NaturalState {
    MenuInput menu;
    Mode mode = Mode::Auto, forced = Mode::Auto;
    uint32_t player = 0, consumed = 0, prev = 0;
    uint32_t panel = 0;
    bool neutral = false, armed = true, posture = false, high = false, cannon = false, harp = false;
    int shake = 0, pulse = 0;
    float impulse = 0;
    struct Move { float x, y; bool thrust, both; uint32_t ms; };
    Move pending{};
    bool queued = false;
    // Paseo: el stick izquierdo sostenido con un panel que quizá no está abierto.
    uint32_t walkMs = 0;
    bool walking = false;
    float walkX = 0, walkZ = 0;
    // Tras un gesto, lo que el juego entendió. Solo para launcher.log.
    int watch = 0, lines = 0;
    uint32_t attack = 0;
    int tug = 0;   // paso del tirón que saca la espada de la piedra (0: quieto)
    bool out = false;    // ya salió de la piedra: lo siguiente es alzarla
    bool grab = false;   // A la tiene agarrada (el juego apaga el bit 100 de flags)
    bool loose = false;  // se soltó el stick con la espada en alto
    // Rayo celestial a pie.
    bool sky = false;    // R2 sin mover el stick: espada al cielo
    bool own = false;    // la alzó este gesto, no la escena de la piedra
    bool lit = false;    // el juego avisó que está cargada
    bool strike = false; // tajo en curso que R2 no debe cortar
    bool spent = false;  // disparó y el stick aún no vuelve al centro
    uint32_t rightMs = 0;
    int wrongT = 0;      // muestras con un modo forzado que no cuadra con Link
    int upT = 0;         // muestras con el stick derecho sostenido arriba
    uint32_t raiseMs = 0;
    // Distribución dolphin.
    bool gate = false;     // el stick derecho no cuenta hasta volver al centro
    bool leftMinus = false;  // cruceta izquierda hace de − (alforja), como L3
    bool pouch = false;    // → + ↓: alforja sin L3
    bool recenter = false; // → + ↑: recentrar sin R3
    uint32_t spinMs = 0;   // R1 pulsado, a la espera de saber qué giro es
    uint32_t vertMs = 0;   // stick arriba o abajo, a la espera de R1
    float vertY = 0;
    int hold0 = 0;         // muestras con el sector de la rueda fijo tras soltar
    struct Click { uint32_t ms = 0; bool down = false, wait = false, on = false; int tap = 0; } l3, r3;
    bool chord = false;
} n;

// Un corte sale de donde esté la espada y va hacia el lado del stick. Antes empezaba con un
// salto al lado contrario y el juego leía ese salto: arriba cortaba hacia abajo. Un giro así,
// sin aceleración, es el que en la consola dio el lado correcto 56 veces de 57.
// TUNA_SS_CORTE=antes vuelve al de la 0.2.15.
bool SSOldCut() {
    static const bool old = [] { const auto* s = std::getenv("TUNA_SS_CORTE"); return s && std::strcmp(s,"antes") == 0; }();
    return old;
}
void SSCut(float mx, float my) {
    StartSwing(mx,my,false,false);
    if (SSOldCut()) return;
    auto& s = g.sw;
    s.len = 5;
    const float along = g.yaw*s.mx+g.pitch*s.my;
    float offX = g.yaw-along*s.mx, offY = g.pitch-along*s.my;
    if (offX*offX+offY*offY > 1) offX = offY = 0;     // desde lo alto, al centro
    const float end = std::min(1.5f,std::max(1.05f,along+.85f));
    s.yaw1 = offX+end*s.mx;
    s.pitch1 = offY+end*s.my;
    s.yaw0 = Clamp(.42f/std::max(.1f,end-along),.4f,.85f);   // parte del camino por muestra
}
void NaturalAxes(float cy, float sy, float cp, float sp, V3& x, V3& y) {
    const float c = std::cos(g.roll), s = std::sin(g.roll);
    x = {cy*c - sy*sp*s, cp*s, -sy*c - cy*sp*s};
    y = {-cy*s - sy*sp*c, cp*c, sy*s - cy*sp*c};
}
void SSRadial(float& x, float& y) {
    const float mag = std::sqrt(x*x + y*y);
    const float gain = mag > .18f ? (std::min(1.f,mag)-.18f) / (.82f*mag) : 0;
    x *= gain;
    y *= gain;
}
void SSPoint(float x, float y, bool center) {
    const float gain = .24f + .76f*(x*x+y*y);
    g.yaw = center ? 0 : Clamp(g.yaw-x*gain*2.2f*kDt,-.59f,.59f);
    g.pitch = center ? 0 : Clamp(g.pitch+y*gain*1.8f*kDt,-.445f,.445f);
}
int SSMenuPercent(const char* name, int lo, int hi, int fallback) {
    const char* s = std::getenv(name);
    if (!s || !*s) return fallback;
    char* end = nullptr;
    const long v = std::strtol(s, &end, 10);
    return end != s && !*end && v >= lo && v <= hi ? int(v) : fallback;
}
float SSMenuScale() {
    const int galaxy = SSMenuPercent("TUNA_PUNTERO_VEL",30,150,100);
    return .01f*SSMenuPercent("TUNA_SS_MENU_VEL",30,150,galaxy);
}

// Zona muerta independiente por eje como en Tuna Galaxy 2. Un desvío
// vertical pequeño no cambia de fila aunque X esté al máximo.
float SSMenuAxis(float v) {
    static const float dz = .01f*SSMenuPercent("TUNA_ZONA_DER",0,40,26);
    const float mag = std::fabs(v);
    if (mag <= dz) return 0;
    return std::copysign(std::min(1.f,(mag-dz)/(1.f-dz)),v);
}

// La pantalla de nombre puede leer el puntero IR o la dirección MotionPlus.
// Invertir la proyección de dPad::ex_c::fn_80056790 (ángulo inicial 0x1200).
// Para un eje: atan2(-Z.x, max(Z.z, cos(a))) / a = x. El denominador
// es común a ambos ejes, incluso cuando se limita cerca de las esquinas.
void SSMenuOrientation(float x, float y) {
    constexpr float a = (2.f*kPi/65536.f)*0x1200;
    const float tx = std::tan(a*x), ty = std::tan(a*y);
    const float d = std::max(std::cos(a), 1.f/std::sqrt(1.f+tx*tx+ty*ty));
    const float zx = -tx*d, zy = -ty*d;
    const float zz = std::sqrt(std::max(0.f,1.f-zx*zx-zy*zy));
    g.yaw = std::atan2(zx,zz);
    g.pitch = std::asin(zy);
}

// La posición pertenece al puntero, no al actor ni a su postura.
void SSRestoreMenuPoint() {
    g.posX = n.menu.x;
    g.posY = n.menu.y;
    SSMenuOrientation(n.menu.x,n.menu.y);
}

void SSMenuPoint(TunaSSRaw& r, uint32_t b, uint32_t down, uint32_t hold) {
    static const float scale = SSMenuScale();
    auto& m = n.menu;
    // En dolphin el cursor recorre lo mismo aunque el juego lea despacio, hasta 100 ms.
    const bool dol = BiznagaControles() == 2;
    const uint32_t dt = m.clock ? std::min<uint32_t>(r.ms - m.last, dol ? 100u : 50u) : 0;
    m.last = r.ms;
    m.clock = true;

    // El Nunchuk puede ocultar la mano y mover la selección por su cuenta.
    r.lx = r.ly = 0;
    const float x = SSMenuAxis(r.rx)*g.invX, y = SSMenuAxis(r.ry)*g.invY;
    const bool rest = x == 0 && y == 0;
    const bool confirm = (hold & (kWA|kWB)) != 0;
    const bool reset = (b & kTunaSSRStick) != 0;
    if (rest) m.blocked = false;
    else if (confirm || reset) m.blocked = true;
    if (rest && !confirm && (down & kTunaSSRStick)) {
        m.x = m.y = 0;
        SSRestoreMenuPoint();
    }
    if (rest || confirm || reset || m.blocked || !dt) return;

    // Galaxy 2 suma 0,035 por eje al máximo. Adaptar a 30 Hz con el reloj
    // SDL, sin repetir el avance si KPAD lee dos veces la misma muestra.
    const float speed = (b & kTunaSSRShoulder) ? .16f : .035f*30.f;
    const float step = scale*std::min(dol ? .105f : .035f, speed*(.001f*dt));
    m.x = Clamp(m.x + x*step, -1.f, 1.f);
    m.y = Clamp(m.y - y*step, -1.f, 1.f);
    SSMenuOrientation(m.x,m.y);
}
// Mapa, equipo y ayuda se deducen de la tecla que los abre. Si el juego la ignora o los
// cierra por su cuenta, el stick quedaría anulado con Link de pie. Al sostenerlo
// medio segundo se le entrega al juego, sea cual sea el motivo del modo menú: si
// Link se mueve, no había panel.
void SSPanelWalk(TunaSSRaw& r, const PlayerView& p, float lx, float ly) {
    if (!p.ptr || lx*lx+ly*ly < .36f) { n.walking = false; n.walkMs = 0; return; }
    if (!n.walkMs) { n.walkMs = r.ms ? r.ms : 1; return; }
    if (r.ms-n.walkMs < 500) return;
    r.lx = lx; r.ly = ly;
    if (!n.walking) { n.walking = true; n.walkX = p.x; n.walkZ = p.z; return; }
    const float dx = p.x-n.walkX, dz = p.z-n.walkZ;
    if (n.panel && dx*dx+dz*dz > 15.f*15.f) {
        std::fprintf(stderr,"[ss-pad] Link camina: el panel %x no estaba abierto, vuelve a pie\n",n.panel);
        n.panel = 0;
        n.walking = false;
    }
}
// Qué golpe dio Link tras cada gesto.
void SSWatch(const PlayerView& p) {
    if (!n.watch) return;
    static const char* names[] = {"ninguno","izquierda","derecha","abajo","arriba","estocada","giro derecha",
        "giro izquierda","giro abajo","giro arriba","salto","remate"};
    const bool hit = p.attack && p.attack != n.attack;
    if (!hit) { n.attack = p.attack; if (--n.watch) return; }
    n.watch = 0;
    if (++n.lines <= 400)
        std::fprintf(stderr,"[ss-pad] el juego: golpe %s dir=%04x accion=%x estado=%08x flags=%08x cam=%08x\n",
                     hit ? p.attack < 12 ? names[p.attack] : "?" : "ninguno",p.cut,p.action,p.state,p.flags,p.camera);
}
void SSTrace(const PlayerView& p, Mode mode) {
    static const bool enabled = [] {
        const auto* s = std::getenv("TUNA_SS_TRAZA");
        return s && std::strcmp(s,"1") == 0;
    }();
    static uint32_t last = ~0u;
    const bool changed = mode != n.mode || n.player != p.ptr;
    if (!changed && (!enabled || last == p.action)) return;
    if (!enabled && ++n.lines > 400) return;   // sin la traza, solo los cambios de modo
    last = p.action;
    static const char* names[] = {"auto","menu","pie","rueda","apuntar","vuelo","caida","escarabajo",
        "agua","equilibrio","cuerda","vagon","barco","arpa","pedestal","cerradura","bomba","gesto","pedestal de espada"};
    std::fprintf(stderr,"[ss-pad] modo=%s manual=%d panel=%x actor=%08x accion=%x montura=%u estado=%08x flags=%08x cam=%08x\n",
                 names[int(mode)], n.forced != Mode::Auto, n.panel, p.ptr,p.action,p.ride,p.state,p.flags,p.camera);
}

// Caja negra: lo último que pidió el mando y cómo estaba Link. Sale en launcher.log
// al pulsar Select + Start. Un renglón por cambio, o cada segundo si no cambia nada.
struct Renglon {
    uint32_t ms, in, out, panel, action, state, flags, camera, attack, cut;
    int8_t lx, ly, rx, ry, slx, sly;
    uint8_t mode, forced;
    float x, z;
};
struct {
    Renglon r[400];
    uint32_t total = 0;
    bool quit = false;
} caja;
void SSVolcar() {
    const uint32_t fin = caja.total ? caja.r[(caja.total-1)%400].ms : 0;
    std::fprintf(stderr,"[caja] ms | modo forzado panel | botones->juego | izq->juego der | accion estado flags cam | golpe dir | x z\n");
    for (uint32_t i = caja.total > 400 ? caja.total-400 : 0; i < caja.total; i++) {
        const Renglon& c = caja.r[i%400];
        std::fprintf(stderr,"[caja] -%u | %u %u %x | %x->%x | %d,%d->%d,%d %d,%d | %x %08x %08x %08x | %u %04x | %.0f %.0f\n",
                     fin-c.ms,c.mode,c.forced,c.panel,c.in,c.out,c.lx,c.ly,c.slx,c.sly,c.rx,c.ry,
                     c.action,c.state,c.flags,c.camera,c.attack,c.cut,double(c.x),double(c.z));
    }
    std::fflush(stderr);
}
void SSCaja(const TunaSSRaw& r, const PlayerView& p, uint32_t in, uint32_t out, float lx, float ly, bool quit) {
    auto q = [](float v) { return int8_t(std::lround(Clamp(v,-1,1)*9)); };
    const Renglon e{r.ms,in,out,n.panel,p.action,p.state,p.flags,p.camera,p.attack,p.cut,
                    q(lx),q(ly),q(r.rx),q(r.ry),q(r.lx),q(r.ly),uint8_t(n.mode),uint8_t(n.forced),p.x,p.z};
    const Renglon* u = caja.total ? &caja.r[(caja.total-1)%400] : nullptr;
    auto lejos = [](int a, int b) { return std::abs(a-b) >= 5; };
    if (!u || e.ms-u->ms >= 1000 || e.in != u->in || e.out != u->out || e.panel != u->panel || e.action != u->action
        || e.state != u->state || e.flags != u->flags || e.camera != u->camera || e.attack != u->attack
        || e.mode != u->mode || e.forced != u->forced || lejos(e.lx,u->lx) || lejos(e.ly,u->ly)
        || lejos(e.rx,u->rx) || lejos(e.ry,u->ry) || lejos(e.slx,u->slx) || lejos(e.sly,u->sly))
        caja.r[caja.total++%400] = e;
    if (quit && !caja.quit) SSVolcar();
    caja.quit = quit;
}

// Mantener derecha y pulsar una tecla. Ninguna de las dos se filtra al juego.
constexpr uint32_t ssLT = 1u<<29, ssRT = 1u<<30;
// Órdenes de la distribución dolphin que no son una tecla de la clásica.
constexpr uint32_t ssOne = 1u<<27, ssSpin = 1u<<28, ssReset = 1u<<31;
uint32_t SSOverride(uint32_t keys, uint32_t down, uint32_t ms) {
    n.consumed &= keys;
    if (down & kTunaSSRight) n.rightMs = ms;
    // Un cuarto de segundo antes de la segunda tecla: un roce no debe cambiar el modo.
    if ((keys & kTunaSSRight) && !(n.consumed & kTunaSSRight) && ms-n.rightMs >= 250) {
        struct Pair { uint32_t key; Mode mode; };
        static constexpr Pair modes[] = {
            {kTunaSSSouth,Mode::Auto}, {kTunaSSEast,Mode::Bomb}, {kTunaSSWest,Mode::Bird},
            {kTunaSSNorth,Mode::Lock}, {kTunaSSLShoulder,Mode::Foot}, {kTunaSSRShoulder,Mode::Aim},
            {ssLT,Mode::Harp}, {ssRT,Mode::Swim}, {kTunaSSLStick,Mode::Gesture}, {kTunaSSRStick,Mode::Menu}
        };
        for (auto pair : modes) if (down & pair.key) {
            n.forced = pair.mode;
            n.panel = 0;
            n.harp = false;
            n.consumed |= kTunaSSRight | pair.key;
            break;
        }
    }
    // Con el depurador, L3 y R3 son suyos: → + ↓ abre la alforja y → + ↑ recentra.
    if (BiznagaControles() == 2 && (keys & kTunaSSRight) && !(n.consumed & (kTunaSSUp|kTunaSSDown)) && ms-n.rightMs >= 250) {
        if (down & kTunaSSDown) n.pouch = true, n.consumed |= kTunaSSRight | kTunaSSDown;
        else if (down & kTunaSSUp) n.recenter = true, n.consumed |= kTunaSSRight | kTunaSSUp;
    }
    if (!(keys & kTunaSSDown)) n.pouch = false;
    return keys & ~n.consumed;
}

// ---- Distribución dolphin ----
// L3 + R3 es el salto de dibujo. Cada clic espera 120 ms por si llega el otro: juntos no
// hacen nada más en el juego. Un toque más corto sale igual, al soltarlo.
constexpr uint32_t kClickMs = 120;
uint32_t SSClicks(uint32_t keys, uint32_t ms) {
    auto edge = [&](NaturalState::Click& c, uint32_t bit) {
        const bool now = keys & bit;
        if (now && !c.down) c.ms = ms, c.wait = true, c.on = false;
        c.down = now;
    };
    edge(n.l3,kTunaSSLStick);
    edge(n.r3,kTunaSSRStick);
    const uint32_t gap = n.l3.ms > n.r3.ms ? n.l3.ms-n.r3.ms : n.r3.ms-n.l3.ms;
    if (n.l3.wait && n.r3.wait && n.l3.down && n.r3.down && gap < kClickMs) n.chord = true;
    keys &= ~(kTunaSSLStick|kTunaSSRStick);
    if (n.chord) {
        n.l3.wait = n.r3.wait = n.l3.on = n.r3.on = false;
        if (!n.l3.down && !n.r3.down) n.chord = false;
        return keys;
    }
    auto out = [&](NaturalState::Click& c, uint32_t bit) {
        if (c.wait && c.down && ms-c.ms >= kClickMs) c.wait = false, c.on = true;
        if (!c.down) { if (c.wait) c.tap = 2; c.wait = c.on = false; }
        if (c.on || c.tap > 0) keys |= bit;
        if (c.tap > 0) --c.tap;
    };
    out(n.l3,kTunaSSLStick);
    out(n.r3,kTunaSSRStick);
    return keys;
}
// De la tecla física a la función, con los nombres de la clásica: L1 = Z, X = C, R1 = agitar
// el Nunchuk, Start = +, Select = −, R3 = estocada (o centrar en menús y miras). Así el
// resto del archivo es el mismo para las dos.
uint32_t SSDolphin(uint32_t k, Mode mode) {
    uint32_t o = k & (kTunaSSSouth|kTunaSSEast|kTunaSSGuide|kTunaSSUp|kTunaSSDown|kTunaSSRight|ssRT);
    if (k & kTunaSSStart) o |= ssOne;
    if (k & kTunaSSBack) o |= kTunaSSStart;
    if (k & kTunaSSLStick) o |= kTunaSSBack;
    if ((k & kTunaSSLeft) && !n.leftMinus) o |= kTunaSSLeft;
    if (mode == Mode::Lock)   // cerraduras: las teclas de siempre, y L2 también es Z
        return o | (k & (kTunaSSLShoulder|kTunaSSRShoulder|kTunaSSWest|kTunaSSNorth)) | (k & ssLT ? kTunaSSNorth : 0u);
    if (k & ssLT) o |= kTunaSSLShoulder;
    if (k & kTunaSSLShoulder) o |= kTunaSSWest;
    if (k & kTunaSSNorth) o |= kTunaSSRShoulder;
    switch (mode) {
    case Mode::Menu:
        o = (o & ~kTunaSSRShoulder) | (k & (kTunaSSRShoulder|kTunaSSRStick));
        break;
    case Mode::Aim:
    case Mode::Boat:
        o |= k & kTunaSSRStick;
        break;
    case Mode::Foot:
    case Mode::Gesture:
    case Mode::Pull:
        if (k & kTunaSSWest) o |= kTunaSSRStick;
        if (k & kTunaSSRShoulder) o |= ssSpin;
        break;
    default: break;
    }
    return o;
}
// Al perder el foco o el mando: nada a medias, y lo que siga apretado no cuenta como nuevo.
void SSSoltar(uint32_t keys) {
    g.sw = {};
    n.queued = n.sky = n.high = n.own = n.lit = n.strike = n.spent = n.armed = false;
    n.leftMinus = n.pouch = n.recenter = n.chord = false;
    n.shake = n.pulse = n.upT = n.hold0 = 0;
    n.spinMs = n.vertMs = 0;
    n.l3 = n.r3 = {};
    n.gate = true;
    n.menu.blocked = true;
    n.menu.clock = false;
    n.consumed = keys;
}

uint32_t NaturalStep(TunaSSRaw& r, const PlayerView& p, V3& rot, V3& acc, V3& fsAcc, bool files = false) {
    SSWatch(p);
    const float walkX = r.lx, walkY = r.ly;
    const bool dol = BiznagaControles() == 2;
    uint32_t raw = (r.buttons & 0x7fffu) | (r.lt>.5f ? ssLT:0) | (r.rt>.5f ? ssRT:0);
    if (dol) {
        if (r.buttons & ssReset) SSSoltar(raw);
        raw = SSClicks(raw,r.ms);
    }
    if (p.ptr != n.player) { n.forced = Mode::Auto; n.harp = false; n.panel = 0; }
    const bool rightTap = !files && (n.prev & kTunaSSRight) && !(raw & kTunaSSRight);
    if (files) {
        n.forced = Mode::Auto;
        n.harp = false;
        n.panel = 0;
        n.consumed &= raw & ssRT;
    }
    uint32_t b = files ? raw : SSOverride(raw, raw & ~g.prevRaw, r.ms);
    g.prevRaw = raw;
    uint32_t down = b & ~n.prev;
    n.prev = b;
    bool rt = b & ssRT;
    const bool quit = (b & (kTunaSSStart|kTunaSSBack)) == (kTunaSSStart|kTunaSSBack);
    Mode mode = DetectMode(p);
    if (dol) {
        // A pie, ← es otro −: abre la alforja sin apretar el stick. Con la rueda de B abierta, no.
        if (down & kTunaSSLeft)
            n.leftMinus = !files && !n.panel && !(b & kTunaSSEast) && (n.forced == Mode::Auto || n.forced == Mode::Foot) &&
                      (mode == Mode::Foot || mode == Mode::Wheel);
        if (!(b & kTunaSSLeft)) n.leftMinus = false;
    }
    const bool cancel = b & (dol ? kTunaSSEast : kTunaSSEast|ssLT);
    // Vuelo y agua se reconocen solos: forzados con Link a pie, el stick izquierdo movería
    // la espada y el derecho nada. Y «a pie» forzado estorba en lo que sí se reconoce.
    const bool wrong = p.ptr && (((n.forced == Mode::Bird || n.forced == Mode::Swim) && mode == Mode::Foot) ||
        (n.forced == Mode::Foot && (mode == Mode::Bird || mode == Mode::Fall || mode == Mode::Swim || mode == Mode::Cart ||
                                    mode == Mode::Boat || mode == Mode::Rope || mode == Mode::Beetle)));
    n.wrongT = wrong ? n.wrongT+1 : 0;
    if (n.wrongT > 30) {
        std::fprintf(stderr,"[ss-pad] el modo elegido a mano no cuadra con Link (accion=%x): vuelve a automático\n",p.action);
        n.forced = Mode::Auto;
        n.wrongT = 0;
    }
    // El actor puede seguir a pie durante una pausa. Recordar el botón que la abrió.
    const bool shortcuts = (mode == Mode::Foot && !n.panel && n.forced == Mode::Auto)
        || n.forced == Mode::Foot;
    const bool leftKey = shortcuts || n.panel == kW1;
    const bool rightKey = shortcuts || n.panel == kW2;
    const uint32_t panelKey = dol ? (down & kTunaSSBack) ? kWPlus : (down & kTunaSSStart) ? kW1 : rightTap ? kW2 : 0 :
                              (down & kTunaSSStart) ? kWPlus :
                              (down & kTunaSSLeft) ? kW1 : rightTap ? kW2 : 0;
    if (cancel || quit || (mode != Mode::Foot && mode != Mode::Menu)) n.panel = 0;
    else if ((shortcuts || n.panel) && panelKey && n.forced == Mode::Auto && (!n.panel || panelKey == n.panel))
        n.panel = n.panel ? 0 : panelKey;
    if (n.panel) mode = Mode::Menu;
    if ((mode == Mode::Foot || n.harp) && (down & kTunaSSUp)) n.harp = !n.harp;
    if (cancel || n.panel || (mode != Mode::Foot && mode != Mode::Gesture && mode != Mode::Menu)) n.harp = false;
    if (n.harp) mode = Mode::Harp;
    if (n.forced != Mode::Auto && mode != Mode::Wheel) mode = n.forced;
    if (quit) mode = Mode::Menu;
    if (dol && !files) {
        // Las pulsaciones se cuentan con la tecla física: al cambiar de modo, una tecla
        // sostenida cambia de función pero no vale como recién pulsada.
        b = SSDolphin(b,mode);
        down = SSDolphin(down,mode);
        if (n.pouch || n.leftMinus) b |= kTunaSSBack;
        if (n.recenter && (mode == Mode::Menu || mode == Mode::Aim || mode == Mode::Boat)) down |= kTunaSSRStick;
        n.recenter = false;
    }

    float lift = 0;   // aceleración hacia el techo, en g
    float x = r.rx*g.invX, y = r.ry*g.invY, lx = r.lx, ly = r.ly;
    const float mag2 = x*x+y*y;
    SSRadial(x,y);
    SSRadial(lx,ly);
    const bool center = mag2 <= .25f*.25f;
    const bool changed = mode != n.mode || p.ptr != n.player;
    // Un R2 mantenido al entrar en la mira no debe confirmar el diálogo ni usar un objeto.
    if (changed && rt && !(down & ssRT) && (mode == Mode::Aim || mode == Mode::Menu))
        n.consumed |= ssRT;
    SSTrace(p,mode);
    if (changed) {
        // Si la escena cambia de acción con la espada en alto, que no se caiga.
        const bool aloft = n.mode == Mode::Pull && n.tug > kTugUp + 8 &&
                           (mode == Mode::Foot || mode == Mode::Gesture);
        // No generar velocidad angular artificial al pasar de un modo a otro.
        n.neutral = !center && (n.mode == Mode::Wheel || n.mode == Mode::Foot || n.mode == Mode::Gesture);
        // En dolphin la espada vuelve al frente poco a poco: el salto desde el sector de una
        // rueda o desde el puntero le parecía un corte al juego.
        if (!dol || (mode != Mode::Foot && mode != Mode::Gesture) || aloft) {
            g.pitch = aloft ? 1.5f : 0;
            g.yaw = 0;
        }
        g.roll = 0;
        n.armed = center;
        n.posture = n.queued = n.cannon = false;
        n.high = aloft;
        if (dol) {
            // Ni el stick desviado ni R2 sostenido de lo anterior hacen nada en lo nuevo.
            n.gate = !center && !aloft && mode != Mode::Menu && mode != Mode::Wheel && mode != Mode::Pull;
            if (rt && !(down & ssRT) && !aloft && mode != Mode::Pull) n.consumed |= ssRT, rt = false;
            n.spinMs = n.vertMs = 0;
            n.hold0 = 0;
        }
        n.sky = n.own = n.lit = n.strike = n.spent = false;
        n.upT = 0;
        if (n.tug) std::fprintf(stderr,"[ss-pad] fin de la escena de la espada, paso %d (accion=%x)\n",n.tug,p.action);
        n.tug = 0;
        n.out = n.loose = n.grab = false;
        n.shake = n.pulse = 0;
        n.player = p.ptr;
        n.mode = mode;
        if (mode == Mode::Menu) {
            // Volver a la última posición sin arrastrar el reloj ni los
            // movimientos de la cámara, la rueda o una muestra anterior.
            n.menu.clock = false;
            n.menu.blocked = true;
            SSRestoreMenuPoint();
        }
        g.sw = {};
    }
    if (center) n.gate = false;
    if (n.gate) x = y = 0;
    const float yaw = g.yaw, pitch = g.pitch, roll = g.roll;
    uint32_t hold = 0;
    if (b & kTunaSSSouth) hold |= kWA;
    if (cancel) hold |= kWB;
    if (b & kTunaSSWest) hold |= kWC;
    if (b & kTunaSSLShoulder) hold |= kWZ;
    if (b & kTunaSSStart) hold |= kWPlus;
    if (b & kTunaSSBack) hold |= kWMinus;
    if (b & kTunaSSGuide) hold |= kWHome;
    if (b & kTunaSSUp) hold |= kWUp;
    if (b & kTunaSSDown) hold |= kWDown;
    if (b & kTunaSSLeft) hold |= leftKey && !dol ? kW1:kWLeft;
    if (b & ssOne) hold |= kW1;
    if (files && (b & kTunaSSRight)) hold |= kWRight;
    if (rightTap) hold |= rightKey ? kW2:kWRight;
    if (quit) hold = 0;
    if (center) { n.armed = true; n.neutral = false; }
    const bool flick = n.armed && mag2 >= .78f*.78f;
    if (flick) n.armed = false;
    auto pulse = [](float dir) { n.pulse = 4; n.impulse = dir; };
    auto steer = [&] {
        g.roll = Approach(g.roll,-lx*1.12f,.4f);
        g.pitch = Approach(g.pitch,ly*1.05f,.4f);
    };
    auto aim = [&] {
        if (rt && !(n.consumed & ssRT)) hold |= kWA;
        SSPoint(n.neutral ? 0:x,n.neutral ? 0:y,down & kTunaSSRStick);
    };
    switch (mode) {
    case Mode::Menu:
        if (rt && !(n.consumed & ssRT) && !quit) hold |= kWA;
        SSMenuPoint(r,b,down,hold);
        if (!files) SSPanelWalk(r,p,walkX,walkY);
        break;
    case Mode::Aim:
        aim();
        break;
    case Mode::Wheel:
        if (p.state & (1u<<23)) {
            // Rastreo: el izquierdo, y en dolphin también el derecho si se mueve.
            if (!dol || x*x+y*y <= .04f) { x = lx; y = ly; }
            r.lx = r.ly = 0;
        }
        if (dol) {
            // Al soltar, el pulgar vuelve al centro a la vez: que no cambie el sector.
            const bool held = hold & (kWB|kWC|kWMinus);
            if (held) n.hold0 = 8;
            else if (n.hold0 > 0) { --n.hold0; x = y = 0; }
        }
        if (x*x+y*y > .04f) { g.yaw = -.59f*x; g.pitch = .445f*y; }
        break;
    case Mode::Bird:
        hold &= ~kWA;
        if (down & kTunaSSSouth) pulse(1);
        if (rt) hold |= kWA;
        // En el pelícaro el juego gira al lado contrario de la inclinación que le
        // llega. TUNA_SS_PELICARO=normal quita la inversión. Arriba y abajo no cambian.
        {
            static const bool same = [] {
                const auto* s = std::getenv("TUNA_SS_PELICARO");
                return s && std::strcmp(s,"normal") == 0;
            }();
            if (dol) lx = x, ly = y;
            if (!same) lx = -lx;
        }
        steer();
        break;
    case Mode::Fall:
    case Mode::Beetle:
    case Mode::Swim:
        if (dol && mode == Mode::Swim) lx = x, ly = y;
        steer();
        if (mode == Mode::Swim && (down & kTunaSSRShoulder)) n.shake = 4;
        if (rt && mode == Mode::Beetle) hold |= kWA;
        break;
    case Mode::Cart:
        g.roll = Approach(g.roll,-lx*1.18f,.5f);
        if (down & ssRT) pulse(1);
        break;
    case Mode::Boat:
        if (down & kTunaSSEast) { n.cannon = !n.cannon; g.yaw = g.pitch = g.roll = 0; }
        if (n.cannon) aim(); else steer();
        break;
    case Mode::Balance:
        g.pitch = 1.48f;
        g.roll = Approach(g.roll,-x*1.18f,.45f);
        break;
    case Mode::Rope:
        if (down & ssRT) pulse(1);
        break;
    case Mode::Harp:
        if (rt) hold |= kWA;
        // Sin A no se rasguea: un golpe de stick es para la espada, y ↑ no sacó la lira.
        if (flick && !(hold & kWA)) n.harp = false;
        g.yaw = -x*1.1f;
        break;
    case Mode::Dial:
        if (rt) hold |= kWA;
        g.pitch = y*1.55f;
        if (flick && y<-.5f) pulse(-1);
        break;
    case Mode::Pull: {
        // Sacar la espada de la piedra: mando hacia el suelo, A y un tirón hacia arriba.
        // Con un solo pulgar no se puede sostener A y mover el stick derecho, y girar el
        // mando sin aceleración no basta (0.2.9). Stick arriba o R2 lo hacen completo.
        // En la consola salió con empujar y sacar: va primero; los demás, por si acaso.
        // La escena sigue en esta misma acción cuando pide alzarla al cielo: al final
        // se queda arriba mientras se sostenga (con un toque, unos 8 s). La 0.2.11 la
        // bajaba a los 2 s, justo antes de terminar de cargar.
        constexpr float low = -1.5f, high = 1.5f;
        const bool up = rt || y > .5f;
        if (!n.tug && !cancel && up) n.tug = n.out ? kTugUp : 1, n.loose = n.grab = false;
        if (cancel) n.tug = 0, n.out = false;            // B: volver a empezar por el tirón
        if (n.tug > kTugUp + 8 && !up) {
            n.loose = true;
            // En alto y con el stick suelto: abajo o Y es el tajo que la descarga.
            if (y < -.5f || (down & kTunaSSNorth) || (dol && (down & kTunaSSRStick))) {
                n.tug = 0;
                SSCut(0,-1);
                break;
            }
        }
        auto lower = [&] { g.pitch += Clamp(low-g.pitch,-.2f,.2f); };
        if (!n.tug) {
            if (g.sw.len) break;
            if (n.out) g.pitch += Clamp(-g.pitch,-.2f,.2f); else lower();
            g.yaw = Approach(g.yaw,0,.3f);
            break;
        }
        const int t = n.tug++;
        if (t == 1) n.grab = false;
        static uint32_t seen = 0;
        if (t == 1 || seen != p.flags) {
            if (++n.lines <= 400) std::fprintf(stderr,"[ss-pad] tirón de la espada, paso %d: flags=%08x estado=%08x\n",t,p.flags,p.state);
            seen = p.flags;
        }
        // A la agarra y el bit 100 se apaga; vuelve cuando sale. Si A no lo apaga, ya
        // estaba fuera (la escena sigue en 9b).
        if (t > 14 && t < kTugUp && !n.out) {
            const bool idle = p.flags & 0x100;
            if (!idle) n.grab = true;
            if (idle && (n.grab || t == 33)) {
                std::fprintf(stderr,"[ss-pad] espada fuera de la piedra (%s), paso %d: a lo alto\n",n.grab ? "salió":"ya lo estaba",t);
                n.out = true;
                n.tug = kTugUp;
                hold |= kWA;
                break;
            }
        }
        auto jerk = [&](int from, float dir) {
            const int k = t-from;
            if (k >= 0 && k < 6) lift = dir*(k < 3 ? 4.f:-3.f);
        };
        if (t > 14) hold |= kWA;                         // antes, solo apuntar al suelo
        float to = low;
        if (t >= 70 && t < 88) to = std::min(high,low+(t-69)*.375f);  // arco de abajo arriba
        if (t >= kTugUp) g.pitch += Clamp(high-g.pitch,-.375f,.375f);  // y arriba, quieto
        else if (to > low) g.pitch = to; else lower();
        g.yaw = Approach(g.yaw,0,.3f);
        jerk(34,-1);                                     // 1: empujar y sacar
        jerk(52,1);                                      // 2: tirón recto
        jerk(70,1);                                      // 3: tirón con arco
        if (t >= 106 && t < 118) lift = t & 1 ? 3.f:-3.f; // 4: sacudida
        jerk(124,-1);                                    // y otra vez el primero
        if (!n.out) jerk(kTugUp,1);                      // 5: arco y espada en alto
        if (t == kTugUp + 10 && (p.flags & 0x100)) n.out = true;
        if (t == kTugUp + 40 && !n.out) n.tug = up ? 1 : 0;   // sigue en la piedra: otra vuelta
        else if (t >= kTugUp + 240) n.tug = up && !n.loose ? kTugUp + 200 : 0;
        break;
    }
    case Mode::Lock:
        hold &= ~(kWZ|kWC);
        if (b & kTunaSSNorth) hold |= kWZ;
        if (b & kTunaSSWest) { hold |= kWC; g.pitch = g.yaw = g.roll = 0; }
        else {
            g.yaw -= x*2.7f*kDt;
            g.pitch += y*2.7f*kDt;
            g.roll += ((b & kTunaSSLShoulder ? 1:0)-(b & kTunaSSRShoulder ? 1:0))*2.7f*kDt;
        }
        break;
    case Mode::Bomb:
        if (std::fabs(y) > .25f) g.pitch = y*1.4f;
        if (down & ssRT) pulse(g.pitch < 0 ? 1:-1);
        break;
    case Mode::Gesture:
    case Mode::Foot: {
        const bool foot = mode == Mode::Foot;
        if (foot && (down & kTunaSSRShoulder)) n.shake = 4;
        const bool blocked = (b & (kTunaSSStart|kTunaSSBack|kTunaSSWest)) || cancel;
        if (!g.sw.len) n.strike = false;
        if (center) n.spent = false;
        if (n.strike && !blocked) break;
        // Rayo celestial: R2 solo, o el stick sostenido arriba, alzan la espada y la dejan
        // quieta. El juego enciende un bit de estado al cargarla (20; 22 con rayo eléctrico)
        // y sigue cargada aunque se suelte todo. Entonces cualquier golpe del stick la dispara.
        const bool lit = (p.state & ((1u<<20)|(1u<<22))) != 0;
        const bool up = y > .7f && std::fabs(x) < .35f;
        n.upT = up && !g.sw.len && !blocked && !(dol && n.spent) ? n.upT+1 : 0;
        if (!rt || blocked) n.sky = false;
        else if (!n.posture) n.sky = center || up;
        else if (!center && !up && !lit && !n.spent) n.sky = false;
        if (n.high && lit && !blocked) {
            if (!n.lit) std::fprintf(stderr,"[ss-pad] rayo celestial cargado a los %u ms\n",n.own ? r.ms-n.raiseMs : 0);
            n.lit = true;
            const bool thrust = down & kTunaSSRStick;
            const bool drop = y < -.5f || (down & (kTunaSSNorth|kTunaSSLStick|ssSpin));
            if (flick || thrust || drop) {
                const float a = std::round(std::atan2(y,x)*4/kPi)*kPi/4;
                float mx = -std::cos(a), my = std::sin(a);
                if (my > .3f || !flick) { mx = 0; my = -1; }   // ya está arriba: el tajo baja
                std::fprintf(stderr,"[ss-pad] rayo celestial: tajo\n");
                if (thrust) StartSwing(mx,my,true,false); else SSCut(mx,my);
                n.strike = n.spent = true;
                n.high = n.lit = n.queued = n.armed = false;
                n.posture = rt;
                n.watch = 20;
                n.attack = p.attack;
                break;
            }
        }
        if (!blocked && ((n.sky && !n.spent) || n.upT >= 6)) {
            n.posture = rt;
            n.queued = false;
            if (!lit) n.armed = center;
            if (p.action == 0x6d) break;                 // que acabe el golpe anterior
            if (!n.high) {
                n.high = n.own = true;
                n.lit = false;
                n.raiseMs = r.ms;
                if (++n.lines <= 400) std::fprintf(stderr,"[ss-pad] espada al cielo: accion=%x estado=%08x flags=%08x\n",p.action,p.state,p.flags);
                if (foot && (p.state & 4)) {             // envainada: un golpe la saca
                    SSCut(0,1);
                    n.strike = true;
                    break;
                }
            }
            // Despacio, para que no cuente como un golpe hacia arriba.
            g.sw = {};
            g.pitch += Clamp(1.5f-g.pitch,-.12f,.12f);
            g.yaw = Approach(g.yaw,0,.2f);
            break;
        }
        if (n.high && !lit && (n.own || n.lit)) {
            if (n.own && !n.lit && ++n.lines <= 400)
                std::fprintf(stderr,"[ss-pad] espada abajo sin cargar, %u ms: accion=%x estado=%08x flags=%08x\n",r.ms-n.raiseMs,p.action,p.state,p.flags);
            n.high = n.own = n.lit = false;
        }
        if (n.posture && !rt) {
            n.posture = false;
            n.armed = center;
        }
        if (rt || blocked) {
            n.armed = center;
            n.queued = false;
            n.spinMs = n.vertMs = 0;
            g.sw = {};
            if (rt && !blocked) {
                n.posture = true;
                if (!center) {
                    g.yaw = -x*1.45f;
                    g.pitch = y*1.56f;
                    n.high = false;
                }
            } else if (blocked) { n.high = false; n.posture = false; }
            break;
        }
        n.posture = false;
        const bool stick = foot && (down & kTunaSSRStick);
        if (foot && (b & kTunaSSRStick) && !dol) n.armed = false;
        bool left = foot && (down & kTunaSSLStick), spin = foot && ((down & kTunaSSNorth) || left);
        bool cut = flick && !(foot && !dol && (b & kTunaSSRStick));
        float cutX = x, cutY = y;
        if (dol && foot) {
            // R1 y el stick llegan casi a la vez y en cualquier orden. Un golpe arriba o
            // abajo espera una muestra a R1, y R1 espera 40 ms al stick. Sale una sola cosa:
            // remate, giro o corte, por ese orden.
            const uint32_t now = r.ms ? r.ms : 1;
            const bool vert = std::fabs(y) > .5f && std::fabs(y) > 1.5f*std::fabs(x);
            if (down & ssSpin) n.spinMs = now;
            if (cut && vert && !n.spinMs) { n.vertMs = now; n.vertY = y; cut = false; }
            if (n.spinMs) {
                if (vert) n.vertMs = now, n.vertY = y;
                cut = false;
                if (now-n.spinMs >= 40 || (n.vertMs && (hold & kWZ))) {
                    spin = true;
                    left = n.vertMs != 0;
                    n.spinMs = n.vertMs = 0;
                    n.armed = false;
                    n.spent = !center;
                }
            } else if (n.vertMs && now-n.vertMs >= 25) {
                cut = true;
                cutX = 0; cutY = n.vertY;
                n.vertMs = 0;
            }
            if (stick) { cut = false; n.vertMs = 0; if (!center) n.armed = false; }
        }
        const bool finish = left && (hold & kWZ) && !(dol && n.vertY > 0);
        if (cut || stick || spin) {
            const float a = std::round(std::atan2(cutY,cutX)*4/kPi)*kPi/4;
            n.pending = {spin ? (left ? 0.f:1.f) : -std::cos(a), spin ? (left ? -1.f:0.f):std::sin(a),
                         (stick && !(dol && spin)) || finish, spin, r.ms};
            n.high = false;
            n.queued = true;
        }
        if (n.queued && !g.sw.len) {
            const auto& q = n.pending;
            if (r.ms-q.ms <= 180) {
                if (q.thrust || q.both) StartSwing(q.x,q.y,q.thrust,q.both); else SSCut(q.x,q.y);
                n.watch = 20;
                n.attack = p.attack;
            }
            n.queued = false;
        }
        if (!g.sw.len && !n.high) {
            // Volver despacio: de golpe, el juego lo toma por otro corte al revés.
            g.yaw -= Clamp(g.yaw*.25f,-.15f,.15f);
            g.pitch -= Clamp(g.pitch*.25f,-.15f,.15f);
        }
        break;
    }
    case Mode::Auto: break;
    }
    V3 a{}, fa{};
    if (n.shake) { fa.x = n.shake>2 ? 3.2f:-3.2f; --n.shake; }
    if (n.pulse) { a.y = (n.pulse>2 ? 4.f:-4.f)*n.impulse; --n.pulse; }
    rot = {-(g.pitch-pitch)/(2*kPi*kDt),(g.yaw-yaw)/(2*kPi*kDt),(g.roll-roll)/(2*kPi*kDt)};
    // Recentrar el cursor no debe disparar un gesto lateral de dPadNav.
    if (mode == Mode::Menu && (down & kTunaSSRStick)) rot = {};
    if (g.sw.len) {
        auto& s = g.sw;
        const float amp = s.frame < 2 ? 4.f : s.frame < 4 ? -4.5f:0.f;
        if (s.stab) a.z = amp;
        else if (!s.spin && !SSOldCut()) {
            const float k = s.yaw0;
            g.yaw = Approach(g.yaw,s.yaw1,k);
            g.pitch = Approach(g.pitch,s.pitch1,k);
            rot = {-(g.pitch-pitch)/(2*kPi*kDt),(g.yaw-yaw)/(2*kPi*kDt),0};
        }
        else {
            const float t = (s.frame+1.f)/s.len;
            g.yaw = Approach(s.yaw0,s.yaw1,t);
            g.pitch = Approach(s.pitch0,s.pitch1,t);
            // Evitar medir el salto hasta la posición de arranque como un gesto inverso.
            rot = {-4.f*s.my,4.f*s.mx,0};
            a.x = s.mx*amp;
            a.y = s.my*amp;
        }
        if (s.spin) fa = a;
        if (++s.frame == s.len) s = {};
    }
    const float cp = std::cos(g.pitch);
    a.y += cp*lift; a.z += std::sin(g.pitch)*lift;
    acc = {-a.x-cp*std::sin(g.roll),-a.y-cp*std::cos(g.roll),-a.z-std::sin(g.pitch)};
    fsAcc = {-fa.x,-1-fa.y,-fa.z};
    SSCaja(r,p,raw,hold,walkX,walkY,quit);
    return hold;
}
