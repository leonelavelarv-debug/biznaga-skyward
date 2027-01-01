// Esquema switch. Bajo g.mu, en el hilo que solicita la muestra KPAD.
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

// Lo que el juego escribe junto a cada botón en pantalla (LytDoButtonRelated, 001-Action):
// «hablar», «lanzar», «tajo final»... Es su propia idea del contexto, así que aquí manda
// sobre cualquier suposición. Sin dirección confirmada para el disco, no se usa.
enum : uint8_t { rA, rB, rC, rZ, rIzq, rMando, rNunchuk, rArriba, rAbajo, rIzquierda, rDerecha, rMas, kRotulos };
constexpr uint8_t kNada = 152;
struct Rotulos {
    bool hay = false;
    uint32_t pantalla = 0, banderas = 0, dialogo = 0, parada = 0;   // BiznagaJuego
    uint8_t a[kRotulos]{};
    bool es(int boton, std::initializer_list<uint8_t> v) const {
        if (hay) for (auto x : v) if (a[boton] == x) return true;
        return false;
    }
    int donde(std::initializer_list<uint8_t> v) const {   // por orden de preferencia
        if (hay) for (auto x : v) for (int i = 0; i < kRotulos; i++) if (a[i] == x) return i;
        return -1;
    }
    // La tecla de Wii que lleva alguno de esos rótulos; 0 si ninguna o si es un gesto.
    uint32_t tecla(std::initializer_list<uint8_t> v) const {
        static constexpr uint32_t bit[kRotulos] = {kWA,kWB,kWC,kWZ,0,0,0,kWUp,kWDown,kWLeft,kWRight,kWPlus};
        if (hay) for (auto x : v) for (int i = 0; i < kRotulos; i++) if (a[i] == x && bit[i]) return bit[i];
        return 0;
    }
};
Rotulos SSRotulos() {
    Rotulos t;
    static uint32_t serie = 0, igual = 0;
    const BiznagaJuego* j = BiznagaMirar ? BiznagaMirar() : nullptr;
    if (!j) return t;
    // Si el marcador lleva un rato sin moverse (una carga), lo copiado ya no vale.
    igual = j->serie == serie ? igual + 1 : 0;
    serie = j->serie;
    if (igual > 12) return t;
    for (int i=0; i<kRotulos; i++) t.a[i] = j->rotulo[i];
    t.pantalla = j->pantalla;
    t.banderas = j->banderas;
    t.dialogo = j->dialogo;
    t.parada = j->parada;
    t.hay = true;
    return t;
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
Mode DetectMode(const PlayerView& p, const Rotulos& t) {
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
    // Cerraduras, bombas y lira no tienen número de acción confirmado: las dice el rótulo.
    if (t.es(rA,{18})) return Mode::Aim;                                  // dibujar en un muro
    // «Meter» solo no basta: puede salir de pie, junto a la puerta.
    if (t.donde({129}) >= 0 || (t.donde({130}) >= 0 && t.donde({43,45,46}) >= 0)) return Mode::Lock;
    if (t.donde({69}) >= 0) return Mode::Harp;                            // rasguear
    if (t.es(rA,{6}) || t.es(rMando,{6,8})) return Mode::Bomb;            // lanzar, rodar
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

constexpr float kDowseTurn = .08f;   // giro por lectura; 0,10 ya se probó en la consola sin que cortara
constexpr int kTugUp = 140;   // paso del tirón en que la espada queda en alto
struct NaturalState {
    MenuInput menu;
    Mode mode = Mode::Auto;
    uint32_t player = 0, prev = 0;
    uint32_t panel = 0;
    // Qué se decidió al pulsar cada tecla. Se mantiene mientras siga abajo, aunque cambie la
    // pantalla: la misma pulsación nunca hace dos cosas.
    uint32_t latch[17]{};
    bool runs = false;       // B está corriendo
    bool waitRun = false;    // B abajo sin nada que cancelar: correrá en cuanto Link se mueva
    // Start y Select salen al soltarse, y solo si no se pulsaron juntos.
    bool spoil[2]{}, sent[2]{};
    uint32_t press[2]{}, until[2]{};
    int tap[2]{};
    uint32_t panelMs = 0;    // cuándo se pidió la pantalla
    bool panelSeen = false;  // el juego llegó a abrirla
    int aReads = 0;          // lecturas de A sin nada con que interactuar
    uint32_t wheelMs = 0, dowseMs = 0;   // última vez con la tecla de la rueda y del rastreo puesta
    // Cuerda y enredadera: hacia dónde fue el último golpe del mando y cuánto le queda.
    float ropeX = 0, ropeY = 0;
    bool ropeDown = false, ropeOut = false;
    int ropeLeft = 0;
    // Cuerda floja: cuánto se ladea el mando, cuánto está ya en alto y el zarandeo en curso.
    float lean = 0, upright = 0;
    int jostle = 0, balanceReads = 0;
    bool jostleOut = false;
    uint32_t resumeMs = 0;   // desde cuándo se mantiene → con la escena parada
    bool talk = false;       // hay un diálogo o una escena: A y B son del texto
    bool dowse = false;      // ↑ se pulsó con «rastrear»: es la rueda de objetivos desde el principio
    bool inside = false;     // la primera persona del rastreo está puesta
    bool ease = false;       // el mando vuelve al frente despacio después del rastreo
    bool sawDive = false;    // el juego ya enseñó «bucear» alguna vez
    bool gate = false;       // el stick derecho no cuenta hasta volver al centro
    bool high = false, cannon = false, harp = false;
    int shake = 0, pulse = 0;
    bool shakeNext = false;  // escudo pedido en plena estocada o giro
    float impulse = 0;
    struct Move { float x, y; bool thrust, both; uint32_t ms; };
    Move pending[2]{};
    int queued = 0;
    uint32_t outMs = 0;      // desde cuándo está fuera del centro el derecho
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
    bool own = false;    // la alzó este gesto, no la escena de la piedra
    bool lit = false;    // el juego avisó que está cargada
    bool strike = false; // tajo en curso
    bool spent = false;  // disparó y el stick aún no vuelve al centro
    uint32_t upMs = 0;   // desde cuándo está arriba el derecho
    uint32_t raiseMs = 0;
    int hold0 = 0;       // muestras con el sector de la rueda fijo tras soltar
} n;
struct { uint32_t bits = 0, epoca = 0, lecturas = 0; float x = 0, y = 0; } camara;

// Un corte sale de donde esté la espada y va hacia el lado del stick. Antes empezaba con un
// salto al lado contrario y el juego leía ese salto: arriba cortaba hacia abajo. Un giro así,
// sin aceleración, es el que en la consola dio el lado correcto 56 veces de 57.
void SSCut(float mx, float my) {
    StartSwing(mx,my,false,false);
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
    // El cursor recorre lo mismo aunque el juego lea despacio, hasta 100 ms.
    const uint32_t dt = m.clock ? std::min<uint32_t>(r.ms - m.last, 100u) : 0;
    m.last = r.ms;
    m.clock = true;

    // El Nunchuk puede ocultar la mano y mover la selección por su cuenta.
    r.lx = r.ly = 0;
    const float x = SSMenuAxis(r.rx)*g.invX, y = SSMenuAxis(r.ry)*g.invY;
    const bool rest = x == 0 && y == 0;
    const bool confirm = (hold & (kWA|kWB)) != 0;
    const bool reset = (b & kTunaSSNorth) != 0;   // Y centra; R1 afina
    if (rest) m.blocked = false;
    else if (confirm || reset) m.blocked = true;
    if (rest && !confirm && (down & kTunaSSNorth)) {
        m.x = m.y = 0;
        SSRestoreMenuPoint();
    }
    if (rest || confirm || reset || m.blocked || !dt) return;

    // Galaxy 2 suma 0,035 por eje al máximo. Adaptar a 30 Hz con el reloj
    // SDL, sin repetir el avance si KPAD lee dos veces la misma muestra.
    const float speed = (b & kTunaSSRShoulder) ? .16f : .035f*30.f;
    const float step = scale*std::min(.105f, speed*(.001f*dt));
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
    if (++n.lines <= 2000)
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
    std::fprintf(stderr,"[ss-pad] modo=%s panel=%x actor=%08x accion=%x montura=%u estado=%08x flags=%08x cam=%08x\n",
                 names[int(mode)], n.panel, p.ptr,p.action,p.ride,p.state,p.flags,p.camera);
}

// La primera vez que el juego pone un rótulo a un botón en cada modo. Con esto un registro de
// la consola dice qué tecla de Wii hace cada cosa, sin suponerlo.
void SSTraceLabels(const Rotulos& t, Mode mode) {
    static uint32_t seen[20][kRotulos][5];
    static int lines = 0;
    if (!t.hay || lines >= 300) return;
    static const char* names[] = {"A","B","C","Z","izquierdo","mando","nunchuk","arriba","abajo","izquierda","derecha","mas"};
    for (int i=0; i<kRotulos; i++) {
        const uint8_t v = t.a[i];
        if (v == kNada) continue;
        uint32_t& w = seen[int(mode)][i][v>>5];
        if (w >> (v&31) & 1) continue;
        w |= 1u << (v&31);
        lines++;
        std::fprintf(stderr,"[ss-pad] rótulo: modo=%d boton=%s accion=%u\n",int(mode),names[i],v);
    }
}

// Caja negra: lo último que pidió el mando y cómo estaba Link. Sale en launcher.log
// al pulsar Select + Start. Un renglón por cambio, o cada segundo si no cambia nada.
struct Renglon {
    uint32_t ms, in, out, panel, action, state, flags, camera, attack, cut;
    int8_t lx, ly, rx, ry, slx, sly;
    uint8_t mode, ra, rb;   // ra, rb: rótulos de A y B
    float x, z;
};
struct {
    Renglon r[400];
    uint32_t total = 0;
    bool quit = false;
} caja;
void SSVolcar() {
    const uint32_t fin = caja.total ? caja.r[(caja.total-1)%400].ms : 0;
    std::fprintf(stderr,"[caja] ms | modo rotulos panel | botones->juego | izq->juego der | accion estado flags cam | golpe dir | x z\n");
    for (uint32_t i = caja.total > 400 ? caja.total-400 : 0; i < caja.total; i++) {
        const Renglon& c = caja.r[i%400];
        std::fprintf(stderr,"[caja] -%u | %u %u,%u %x | %x->%x | %d,%d->%d,%d %d,%d | %x %08x %08x %08x | %u %04x | %.0f %.0f\n",
                     fin-c.ms,c.mode,c.ra,c.rb,c.panel,c.in,c.out,c.lx,c.ly,c.slx,c.sly,c.rx,c.ry,
                     c.action,c.state,c.flags,c.camera,c.attack,c.cut,double(c.x),double(c.z));
    }
    std::fflush(stderr);
}
void SSCaja(const TunaSSRaw& r, const PlayerView& p, const Rotulos& t, uint32_t in, uint32_t out, float lx, float ly, bool quit) {
    auto q = [](float v) { return int8_t(std::lround(Clamp(v,-1,1)*9)); };
    const Renglon e{r.ms,in,out,n.panel,p.action,p.state,p.flags,p.camera,p.attack,p.cut,
                    q(lx),q(ly),q(r.rx),q(r.ry),q(r.lx),q(r.ly),uint8_t(n.mode),t.a[rA],t.a[rB],p.x,p.z};
    const Renglon* u = caja.total ? &caja.r[(caja.total-1)%400] : nullptr;
    auto lejos = [](int a, int b) { return std::abs(a-b) >= 5; };
    if (!u || e.ms-u->ms >= 1000 || e.in != u->in || e.out != u->out || e.panel != u->panel || e.action != u->action
        || e.state != u->state || e.flags != u->flags || e.camera != u->camera || e.attack != u->attack
        || e.mode != u->mode || e.ra != u->ra || e.rb != u->rb || lejos(e.lx,u->lx) || lejos(e.ly,u->ly)
        || lejos(e.rx,u->rx) || lejos(e.ry,u->ry) || lejos(e.slx,u->slx) || lejos(e.sly,u->sly))
        caja.r[caja.total++%400] = e;
    if (quit && !caja.quit) SSVolcar();
    caja.quit = quit;
}

constexpr uint32_t ssLT = 1u<<29, ssRT = 1u<<30, ssReset = 1u<<31;
// Las teclas que se deciden al pulsarlas, por orden de latch[].
constexpr uint32_t kKeys[17] = {kTunaSSSouth,kTunaSSEast,kTunaSSWest,kTunaSSNorth,kTunaSSStart,kTunaSSBack,kTunaSSGuide,
    kTunaSSLStick,kTunaSSRStick,kTunaSSLShoulder,kTunaSSRShoulder,kTunaSSUp,kTunaSSDown,kTunaSSLeft,kTunaSSRight,ssLT,ssRT};
constexpr int kKeyB = 1;
// Lo que no es una tecla de Wii sino un movimiento. Sale una vez, al pulsar.
enum : uint32_t { eShake = 1, eThrust = 2, eCenter = 4, eFlap = 8, eSwing = 16, eThrow = 32, eDive = 64 };

// Volver atrás en lo que haya: el botón que el juego rotula así.
uint32_t SSCancel(const Rotulos& t) { return t.tecla({131,108,116,137,132,127,146,41,104,135,126,3,71,5,57}); }
// ¿Puede B correr? No si A haría otra cosa (hablar, abrir, agarrar) o si hay un objetivo fijado.
bool SSCanRun(const PlayerView& p, const Rotulos& t, uint32_t keys) {
    if ((keys & ssLT) || (p.state & (1u<<28))) return false;
    return !t.hay || t.es(rA,{kNada,95,25,8,100,41,104,75});
}

// Qué hace una tecla recién pulsada: bits de Wii y, en `ev`, movimientos.
uint32_t SSKey(uint32_t key, uint32_t keys, Mode mode, const PlayerView& p, const Rotulos& t, uint32_t& ev) {
    const bool foot = mode == Mode::Foot, hand = mode == Mode::Gesture, menu = mode == Mode::Menu;
    switch (key) {
    case kTunaSSSouth:   // A: interactuar, confirmar, recoger, usar
        // En un diálogo el rótulo de A sigue diciendo «correr», pero A pasa el texto.
        if (n.talk) return kWA;
        if (mode == Mode::Bird) { ev |= eFlap; return 0; }
        // Con «correr» en el rótulo, A no hace nada: correr es de B. Fijado, A salta o esquiva.
        if (foot && t.es(rA,{95,25}) && !(keys & ssLT)) return 0;
        // En el agua, A nada y bucea. El juego lo pide con un golpe del mando hacia abajo o con el
        // botón que lleve ese rótulo. Hasta ver el rótulo una vez no se confía en su falta.
        if (mode == Mode::Swim) {
            if (t.tecla({85})) return kWA | t.tecla({85});
            if (!n.sawDive || t.es(rMando,{85})) ev |= eDive;
        }
        return kWA;
    case kTunaSSEast: {  // B: cancelar, guardar (correr va aparte)
        const uint32_t back = SSCancel(t);
        if (n.talk) return kWB;
        switch (mode) {
        case Mode::Foot:
            if (back) return back;
            return (p.state & 4) ? 0 : t.hay && !t.es(rA,{kNada,95,25}) ? 0 : kWA;   // espada fuera: guardarla
        case Mode::Aim: return back ? back : (p.state & 0x80000000u) ? kWB : kWC;
        case Mode::Bird: { const uint32_t brake = t.tecla({138}); return brake ? brake : kWB; }
        case Mode::Boat: return back ? back : n.cannon ? kWB : 0;
        case Mode::Harp: return back ? back : kWUp;
        case Mode::Wheel: return 0;
        default: return back ? back : kWB;
        }
    }
    case kTunaSSWest:    // X: lira a pie, impulso o ataque en vuelo
        switch (mode) {
        case Mode::Foot: case Mode::Harp: return kWUp;
        case Mode::Bird: { const uint32_t b = t.tecla({66,90,39,89,95,25}); return b ? b : kWA; }
        case Mode::Boat: return t.tecla({89,39,95,25});
        case Mode::Menu: return kWC;
        default: return 0;
        }
    case kTunaSSNorth:   // Y: centrar, solo donde hay algo que centrar
        if (menu || mode == Mode::Aim || (mode == Mode::Boat && n.cannon)) ev |= eCenter;
        if (mode == Mode::Lock) { ev |= eCenter; const uint32_t b = t.tecla({130}); return b ? b : kWC; }
        return 0;
    case kTunaSSGuide: return kWHome;
    case kTunaSSLStick:  // L3: escudo, voltereta al correr, impulso en el agua
        if (foot || hand || mode == Mode::Swim || mode == Mode::Bomb) ev |= eShake;
        return 0;
    case kTunaSSRStick:  // R3: estocada
        if (foot || hand || mode == Mode::Pull) ev |= eThrust;
        return 0;
    case kTunaSSRShoulder:   // R1: alforja. En menús solo afina el puntero.
        return foot || hand || mode == Mode::Aim || mode == Mode::Bomb || mode == Mode::Wheel ? kWMinus : 0;
    case kTunaSSUp:      // ↑: primera persona y rastreo
        return foot || hand || mode == Mode::Aim || mode == Mode::Swim ? kWC : kWUp;
    case kTunaSSDown:
        if (mode == Mode::Swim && t.es(rMando,{85})) { ev |= eDive; return 0; }
        return kWDown;
    case kTunaSSLeft: return menu || mode == Mode::Wheel ? kWLeft : 0;
    case kTunaSSRight:   // →: ayuda. En los menús, dirección; la ayuda abierta se cierra igual.
        return (menu || mode == Mode::Wheel) && n.panel != kW2 ? kWRight : kW2;
    case ssLT: {
        uint32_t b = 0;
        if (mode == Mode::Bird) b = t.tecla({84});
        else if (mode == Mode::Swim) b = t.tecla({103});
        else if (mode == Mode::Lock) b = t.tecla({129});
        return b ? b : kWZ;
    }
    case ssRT:           // R2: la herramienta, cada una con su orden
        switch (mode) {
        case Mode::Foot: case Mode::Wheel: return kWB;
        case Mode::Aim: { const uint32_t b = t.tecla({48,12,58,65,20,11,60}); return b ? b : kWA; }
        case Mode::Gesture: {
            const uint32_t b = t.tecla({20,12,38,60,65,78,52,31,7,77,58,48,71,11});
            if (b) return b;
            if (t.es(rMando,{38,60,78,52,31,7,77,70,79,80})) { ev |= eSwing; return 0; }
            return kWB;
        }
        case Mode::Bomb:
            if (t.es(rA,{6}) && !t.es(rMando,{6,8})) return kWA;
            ev |= eThrow;
            return 0;
        case Mode::Boat: return n.cannon ? kWA : kWB;
        case Mode::Bird: { const uint32_t b = t.tecla({68,125,2}); return b ? b : kWDown; }   // desmontar
        case Mode::Fall: { const uint32_t b = t.tecla({40,145}); return b ? b : kWB; }        // paravela
        case Mode::Beetle: { const uint32_t b = t.tecla({11,72,87,5,57,71}); return b ? b : kWA; }
        case Mode::Cart: ev |= eFlap; return 0;
        case Mode::Rope: case Mode::Balance: ev |= eSwing; return 0;   // balancearse, saltar, zarandear
        case Mode::Harp: case Mode::Dial: case Mode::Lock: return kWA;
        default: return 0;
        }
    default: return 0;   // L1 solo llega a la cámara
    }
}
// Start (1) y Select (+) abren pantallas; juntos, salen del juego. Un toque sale al soltar y dura
// lo que una pulsación de verdad (0,2 s); sostenido, sale a los 0,6 s. Así, buscar la salida no
// abre el mapa ni el inventario. La salida en sí la hace el hilo de la ventana.
uint32_t SSPauseKeys(uint32_t keys, uint32_t before, uint32_t now, uint32_t& fresh) {
    const uint32_t key[2] = {kTunaSSStart,kTunaSSBack}, wii[2] = {kW1,kWPlus};
    const bool both = (keys & key[0]) && (keys & key[1]);
    uint32_t out = 0;
    for (int i=0; i<2; i++) {
        const bool on = keys & key[i], was = before & key[i];
        if (on && !was) n.spoil[i] = n.sent[i] = false, n.press[i] = now;
        if (both) n.spoil[i] = true, n.tap[i] = 0, n.until[i] = 0;
        if (!n.spoil[i]) {
            if (on && !n.sent[i] && now-n.press[i] >= 600) n.sent[i] = true, fresh |= wii[i];
            if (!on && was && !n.sent[i]) n.tap[i] = 4, n.until[i] = now+200, fresh |= wii[i];
            if (on && n.sent[i]) out |= wii[i];
        }
        if (n.tap[i] > 0 || (n.until[i] && int32_t(n.until[i]-now) > 0)) out |= wii[i], n.tap[i] -= n.tap[i] > 0;
        else n.until[i] = 0;
    }
    return out;
}
// Al perder el foco o el mando: nada a medias, y lo que siga apretado no cuenta como nuevo.
void SSSoltar(uint32_t keys) {
    g.sw = {};
    n.queued = 0;
    n.high = n.own = n.lit = n.strike = n.spent = n.runs = n.waitRun = false;
    n.shake = n.pulse = n.hold0 = 0;
    n.shakeNext = false;
    n.upMs = n.outMs = 0;
    for (auto& l : n.latch) l = 0;
    n.spoil[0] = n.spoil[1] = true;
    n.tap[0] = n.tap[1] = 0;
    n.until[0] = n.until[1] = 0;
    n.gate = true;
    n.menu.blocked = true;
    n.menu.clock = false;
    n.prev = keys;
    ++camara.epoca;
}
bool SSDue(uint32_t since, uint32_t now, uint32_t ms) { return since && now-since >= ms; }

uint32_t NaturalStep(TunaSSRaw& r, const PlayerView& p, V3& rot, V3& acc, V3& fsAcc, bool files = false) {
    SSWatch(p);
    const uint32_t now = r.ms ? r.ms : 1;
    const float walkX = r.lx, walkY = r.ly;
    const uint32_t keys = (r.buttons & kSSTeclas) | (r.lt>.5f ? ssLT:0) | (r.rt>.5f ? ssRT:0);
    if (r.buttons & ssReset) SSSoltar(keys);
    if (p.ptr != n.player) { n.harp = false; n.panel = 0; }
    if (files) n.harp = false, n.panel = 0;
    const uint32_t down = keys & ~n.prev;
    uint32_t fresh = 0;   // 1 o + que empieza ahora
    const uint32_t pause = SSPauseKeys(keys,n.prev,now,fresh);
    n.prev = keys;
    const bool quit = (keys & (kTunaSSStart|kTunaSSBack)) == (kTunaSSStart|kTunaSSBack);
    const Rotulos t = files || !p.ptr ? Rotulos{} : SSRotulos();
    // Rueda, alforja y rastreo se eligen con su tecla puesta. El bit del rastreo (23) sigue
    // encendido después de soltarla, con Link ya a pie: tomarlo por una rueda lo dejaba sin andar.
    PlayerView q = p;
    if (n.latch[10] == kWMinus || n.latch[16] == kWB) n.wheelMs = now;   // R1, R2
    if (n.latch[11] == kWC) n.dowseMs = now;                             // cruceta arriba
    if (!n.wheelMs || now-n.wheelMs > 700) q.state &= ~0x180u;
    if (!n.dowseMs || now-n.dowseMs > 150) q.state &= ~0x800000u;
    Mode mode = DetectMode(q,t);
    const bool held = n.dowseMs && now-n.dowseMs <= 150;
    if (held && (p.state & (1u<<23))) n.dowse = true;
    if (!held) n.ease |= n.dowse, n.dowse = false;
    if (n.ease && std::fabs(g.yaw)+std::fabs(g.pitch) < .02f) n.ease = false;
    if (n.dowse && (mode == Mode::Foot || mode == Mode::Aim)) mode = Mode::Wheel;
    const bool inside = n.dowse && n.latch[11] == kWC && (p.camera & 0x1c6);
    if (n.inside && !inside && n.dowse && n.latch[11] == kWC && (keys & kTunaSSUp) && ++n.lines <= 2000)
        std::fprintf(stderr,"[ss-pad] el juego cerró el rastreo con la cruceta puesta: mando=%.2f,%.2f accion=%x estado=%08x flags=%08x cam=%08x golpe=%u\n",
                     double(g.yaw),double(g.pitch),p.action,p.state,p.flags,p.camera,p.attack);
    n.inside = inside;
    const bool sureHarp = mode == Mode::Harp;
    // Escena: el juego apaga a la vez el inventario y el mapa, o Link está en la acción 58.
    const bool scene = p.ptr && (p.action == 0x58 || (t.hay && t.pantalla == 1 && !(t.banderas & 0xA0)));
    const bool talk = scene || t.dialogo;
    if (talk != n.talk && ++n.lines <= 2000) std::fprintf(stderr,"[ss-pad] %s: ventana=%u botones que permite=%x accion=%x\n",talk ? "A y B son del texto":"fin del texto",t.dialogo,t.banderas,p.action);
    n.talk = talk;
    // La escena lleva 10 s sin avanzar: → durante 2 s la hace seguir.
    if (!t.parada || !(keys & kTunaSSRight)) n.resumeMs = 0;
    else if (!n.resumeMs) n.resumeMs = now ? now : 1;
    else if (now-n.resumeMs >= 2000 && BiznagaSeguir) n.resumeMs = 0, BiznagaSeguir();
    if (t.donde({85}) >= 0) n.sawDive = true;
    // El actor puede seguir a pie durante una pausa. Recordar el botón que la abrió.
    const uint32_t panelKey = (fresh & kWPlus) ? kWPlus : (fresh & kW1) ? kW1 : (down & kTunaSSRight) && !n.talk ? kW2 : 0;   // en una escena no hay ayuda que abrir
    const bool cancel = down & kTunaSSEast;
    if (cancel || (mode != Mode::Foot && mode != Mode::Menu)) n.panel = 0;
    else if (panelKey && (n.panel ? panelKey == n.panel : mode == Mode::Foot)) n.panel = n.panel ? 0 : panelKey;
    if (panelKey) n.panelMs = now, n.panelSeen = false;
    // Si se puede, no se supone: el juego dice si el inventario o el mapa están abiertos.
    if (t.pantalla > 1) n.panel = t.pantalla == 2 ? kW1 : kWPlus, n.panelSeen = true;
    else if (t.pantalla == 1 && (n.panel == kW1 || n.panel == kWPlus) && (n.panelSeen || now-n.panelMs > 1500)) {
        if (!n.panelSeen && ++n.lines <= 2000) std::fprintf(stderr,"[ss-pad] el juego no abrió %s; botones que permite=%x\n",n.panel == kW1 ? "el inventario (1)":"el mapa (+)",t.banderas);
        n.panel = 0;
    }
    if (fresh && ++n.lines <= 2000) std::fprintf(stderr,"[ss-pad] %s al juego: pantalla=%u botones que permite=%x accion=%x flags=%08x estado=%08x\n",fresh & kW1 ? "Start -> 1":"Select -> +",t.pantalla,t.banderas,p.action,p.flags,p.state);
    const bool wasPanel = n.mode == Mode::Menu && !n.panel;
    if (n.panel) mode = Mode::Menu;
    // Sin rótulo de «rasguear», la lira se deduce de la tecla que la saca.
    if ((mode == Mode::Foot || n.harp) && (down & kTunaSSWest)) n.harp = !n.harp;
    if (cancel || n.panel || (mode != Mode::Foot && mode != Mode::Gesture && mode != Mode::Menu)) n.harp = false;
    if (talk && !sureHarp) n.harp = false;
    if (n.harp) mode = Mode::Harp;
    // Con la ventana puesta manda el texto: el derecho señala la respuesta y no saca la espada.
    if (scene && t.dialogo && mode == Mode::Foot) mode = Mode::Menu;

    float lift = 0;   // aceleración hacia el techo, en g
    float x = r.rx*g.invX, y = r.ry*g.invY, lx = r.lx, ly = r.ly;
    camara.x = r.rx; camara.y = r.ry;
    const float mag2 = x*x+y*y;
    SSRadial(x,y);
    SSRadial(lx,ly);
    const bool center = mag2 <= .30f*.30f;
    const bool changed = mode != n.mode || p.ptr != n.player;
    SSTrace(p,mode);
    SSTraceLabels(t,mode);
    if (changed) {
        // Si la escena cambia de acción con la espada en alto, que no se caiga.
        const bool aloft = n.mode == Mode::Pull && n.tug > kTugUp + 8 &&
                           (mode == Mode::Foot || mode == Mode::Gesture);
        // La espada vuelve al frente poco a poco: el salto desde el sector de una rueda o
        // desde el puntero le parecía un corte al juego.
        if (((mode != Mode::Foot && mode != Mode::Gesture) || aloft) && !n.dowse && !(n.ease && mode == Mode::Aim)) {
            g.pitch = aloft ? 1.5f : 0;
            g.yaw = 0;
        }
        g.roll = 0;
        n.queued = 0;
        n.cannon = false;
        n.high = aloft;
        // Lo que venía inclinado de lo anterior no hace nada en lo nuevo.
        n.gate = !center && !aloft && mode != Mode::Menu && mode != Mode::Wheel && mode != Mode::Pull && mode != Mode::Balance;
        if (n.runs) n.latch[kKeyB] = 0;
        n.runs = n.waitRun = false;
        n.hold0 = n.ropeLeft = 0;
        n.ropeDown = false;
        n.lean = n.upright = 0;
        n.jostle = n.balanceReads = 0;
        n.jostleOut = true;
        n.ropeOut = true;            // el derecho pasa antes por el centro
        n.own = n.lit = n.strike = n.spent = false;
        n.upMs = n.outMs = 0;
        if (n.tug) std::fprintf(stderr,"[ss-pad] fin de la escena de la espada, paso %d (accion=%x)\n",n.tug,p.action);
        n.tug = 0;
        n.out = n.loose = n.grab = false;
        n.shake = n.pulse = 0;
        n.shakeNext = false;
        if (n.player != p.ptr) ++camara.epoca;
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
    if (t.hay && mode == Mode::Boat) {   // el juego dice si el cañón está fuera
        const bool out = t.es(rB,{144});
        if (out != n.cannon) n.cannon = out, g.yaw = g.pitch = g.roll = 0;
    }

    // Teclas. Se decide al pulsar y dura hasta soltar.
    uint32_t ev = 0, hold = pause;
    const bool lockHeld = (keys & ssLT) || (p.state & (1u<<28));
    const bool moves = walkX*walkX+walkY*walkY > .35f*.35f;
    for (int i=0; i<17; i++) {
        const uint32_t k = kKeys[i];
        if (!(keys & k)) {
            n.latch[i] = 0;
            if (i == kKeyB) n.runs = n.waitRun = false;
            continue;
        }
        if ((down & k) && !quit) {
            if (i == kKeyB && mode == Mode::Foot && !wasPanel && !talk) {
                // B a pie: en marcha corre; quieto cancela o guarda, y si no hay nada que
                // cancelar espera a que Link eche a andar.
                n.runs = moves && SSCanRun(p,t,keys);
                n.latch[i] = n.runs ? kWA : moves ? SSCancel(t) : SSKey(k,keys,mode,p,t,ev);
                n.waitRun = !n.latch[i];
            } else if (k == kTunaSSUp && mode == Mode::Wheel && n.dowse) n.latch[i] = kWC;   // otra vez, antes de cerrarse
            else n.latch[i] = SSKey(k,keys,wasPanel && i == kKeyB ? Mode::Menu : mode,p,t,ev);
            if (k == kTunaSSUp && n.latch[i] == kWC && t.es(rC,{82})) n.dowse = true, n.dowseMs = now;
            if (k == ssRT && mode == Mode::Boat && !t.hay && n.latch[i] == kWB) n.cannon = true, g.yaw = g.pitch = g.roll = 0;
            if (k == kTunaSSEast && mode == Mode::Boat && !t.hay) n.cannon = false;
        }
        if (i == kKeyB && n.waitRun && !talk && mode == Mode::Foot && moves && SSCanRun(p,t,keys)) n.latch[i] = kWA, n.runs = true, n.waitRun = false;
        if (i == 0 && mode == Mode::Foot && n.latch[0] == kWA) {
            // En Wii, A sostenida es correr. Si el juego no anuncia nada que hacer con A, se
            // queda en un toque: sirve para lo que sea y Link no echa a correr.
            if (down & k) n.aReads = 0;
            const bool useful = lockHeld || t.dialogo || (t.hay && !t.es(rA,{kNada,95,25,100}));
            if (useful) n.aReads = 0;
            else if (++n.aReads > 2) n.latch[0] = 0;
        }
        hold |= n.latch[i];
    }
    if (quit) {   // saliendo: no llega nada al juego
        hold = 0;
        for (auto& l : n.latch) l = 0;
        n.runs = n.waitRun = false;
    }

    // L1 y el stick derecho son la cámara mientras Link esté a pie. L2 manda sobre L1.
    const bool lock = keys & ssLT, look = (keys & kTunaSSLShoulder) && !lock && mode == Mode::Foot;
    const bool paused = mode == Mode::Menu || mode == Mode::Wheel;
    camara.bits = (mode == Mode::Foot ? 1u:0u) | (look ? 2u:0u) | (lock || (p.state & (1u<<28)) ? 4u:0u) | (paused && p.ptr ? 8u:0u);
    ++camara.lecturas;
    if (look) n.gate = true, n.queued = 0;
    else if (center || (r.buttons & kSSCentro)) n.gate = false;
    // Lo que valga del stick derecho en esta muestra.
    const uint32_t gesture = n.gate ? 0 : r.buttons & kSSGesto;
    const int dir = r.buttons >> kSSDir & 7;
    if (n.gate) x = y = 0;
    const float yaw = g.yaw, pitch = g.pitch, roll = g.roll;
    auto pulse = [](float d) { n.pulse = 4; n.impulse = d; };
    auto steer = [&] {
        g.roll = Approach(g.roll,-lx*1.12f,.4f);
        g.pitch = Approach(g.pitch,ly*1.05f,.4f);
    };
    // Las dos manos a la vez son un giro para el juego. Si L3 y R3 coinciden, van seguidos.
    if (ev & eShake) n.shakeNext = true;
    if (n.shakeNext && !n.shake && !(g.sw.len && (g.sw.stab || g.sw.spin))) n.shake = 4, n.shakeNext = false;
    switch (mode) {
    case Mode::Menu:
        SSMenuPoint(r,keys,down,hold);
        if (!files) SSPanelWalk(r,p,walkX,walkY);
        break;
    case Mode::Aim:
        if (n.ease) {
            g.yaw += Clamp(-g.yaw,-kDowseTurn,kDowseTurn);
            g.pitch += Clamp(-g.pitch,-kDowseTurn,kDowseTurn);
            n.ease = g.yaw != 0 || g.pitch != 0;
            break;
        }
        SSPoint(x,y,ev & eCenter);
        break;
    case Mode::Wheel:
        if (n.dowse || (p.state & (1u<<23))) {
            // Rastreo: el derecho, y también el izquierdo si el derecho está quieto.
            if (x*x+y*y <= .04f) { x = lx; y = ly; }
            r.lx = r.ly = 0;
        }
        // Al soltar, el pulgar vuelve al centro a la vez: que no cambie el sector.
        if (hold & (kWB|kWC|kWMinus)) n.hold0 = 8;
        else if (n.hold0 > 0) { --n.hold0; x = y = 0; }
        if (n.dowse) {
            // De golpe, el juego lo toma por un espadazo: sale de la primera persona y cierra la
            // rueda con el objetivo ya señalado (video del 31 de diciembre). Con el mando quieto
            // la mano está abajo, en el ojo; hacia los lados hay que subirla a media altura.
            if (x*x+y*y > .04f) {
                const float up = std::max(y,0.f)+.5f*std::fabs(x)*(1-std::min(1.f,std::fabs(y)));
                g.yaw += Clamp(-.59f*x-g.yaw,-kDowseTurn,kDowseTurn);
                g.pitch += Clamp(.445f*(y < 0 ? y : up)-g.pitch,-kDowseTurn,kDowseTurn);
            }
            break;
        }
        if (x*x+y*y > .04f) { g.yaw = -.59f*x; g.pitch = .445f*y; }
        break;
    case Mode::Bird:
        if (ev & eFlap) pulse(1);
        // En el pelícaro el juego gira al lado contrario de la inclinación que le
        // llega. TUNA_SS_PELICARO=normal quita la inversión. Arriba y abajo no cambian.
        {
            static const bool same = [] {
                const auto* s = std::getenv("TUNA_SS_PELICARO");
                return s && std::strcmp(s,"normal") == 0;
            }();
            if (!same) lx = -lx;
        }
        steer();
        break;
    case Mode::Fall:
    case Mode::Beetle:
    case Mode::Swim:
        if ((ev & eDive) && !g.sw.len) SSCut(0,-1);
        if (!g.sw.len) steer();
        break;
    case Mode::Cart:
        g.roll = Approach(g.roll,-lx*1.18f,.5f);
        if (ev & eFlap) pulse(1);
        break;
    case Mode::Boat:
        if (n.cannon) SSPoint(x,y,ev & eCenter); else steer();
        break;
    case Mode::Balance:
    {
        // «Mantener equilibrio»: el mando de pie y ladearlo como una vara. Hasta la sexta entrega
        // giraba sobre su propio eje, que de pie no ladea nada. La postura sale de inclinarlo de
        // verdad, así que dicen lo mismo la gravedad, los ejes y hacia dónde apunta.
        constexpr float e = 1.1f;   // elevación con el mando derecho
        static const float side = [] {
            const auto* s = std::getenv("BIZNAGA_EQUILIBRIO");
            return s && std::strcmp(s,"inverso") == 0 ? -1.f:1.f;
        }();
        // «Zarandear»: una sacudida hacia abajo con R2 o con el derecho arriba o abajo.
        const bool edge = std::fabs(y) > .6f && std::fabs(y) > std::fabs(x);
        if (std::fabs(y) < .3f) n.jostleOut = false;
        if (((ev & eSwing) || (edge && !n.jostleOut)) && !n.jostle) {
            n.jostle = 10;
            if (++n.lines <= 2000) std::fprintf(stderr,"[ss-pad] zarandear: accion=%x flags=%08x rotulo=%u\n",p.action,p.flags,t.hay ? t.a[rMando]:0u);
        }
        if (edge) n.jostleOut = true;
        n.lean += Clamp(side*(edge ? 0:x)*1.0f-n.lean,-.15f,.15f);   // positivo, a la derecha
        n.upright += Clamp(e-n.upright,0,.15f);
        float up = n.upright;
        if (n.jostle > 0) {
            static constexpr float dip[10] = {.55f,.95f,1.2f,1.25f,1.1f,.85f,.6f,.4f,.2f,0};
            const int i = 10-n.jostle--;
            up -= dip[i];
            if (i < 4) lift = i < 2 ? -4.f:4.5f;
        }
        const float sl = std::sin(n.lean), cl = std::cos(n.lean), se = std::sin(up), ce = std::cos(up);
        g.pitch = std::asin(Clamp(se*cl,-1,1));
        g.roll = std::atan2(sl,cl*ce);
        g.yaw = -std::atan2(se*sl,ce);
        if (n.balanceReads++ % 20 == 0 && ++n.lines <= 2000) {
            const auto* q = Memory::GetPointer(p.ptr,0x370);
            auto deg = [&](int o) { return q ? int(int16_t(q[o]<<8|q[o+1]))*180/32768 : 0; };
            std::fprintf(stderr,"[ss-pad] equilibrio: derecho=%.2f mando=%.2f rotulo=%u link=%d,%d,%d accion=%x\n",double(x),double(n.lean),t.hay ? t.a[rMando]:0u,deg(0xb8),deg(0xba),deg(0xbc),p.action);
        }
        break;
    }
    case Mode::Rope: {
        // Cuerda: «balancearse» es mover el mando de un lado a otro. Enredadera: «saltar» es un
        // golpe hacia donde se quiere ir. El derecho lo da al llegar al borde, sin que importe lo
        // rápido, y otra vez al pasar al lado contrario. R2 alterna en la cuerda y, en la
        // enredadera, salta hacia donde apunte el izquierdo, o hacia arriba.
        const bool vine = p.flags & 0x10000, rope = p.flags & 0x400000;
        const float m = std::sqrt(x*x+y*y);
        bool go = false;
        float dx = 0, dy = 0;
        if (center) n.ropeOut = false;
        else if ((vine || rope) && m > .55f && !(keys & kTunaSSLShoulder) && !g.sw.len && (!n.ropeOut || (n.ropeX*x+n.ropeY*y) < -.35f*m)) {
            go = true; dx = x/m; dy = y/m;
        }
        if ((ev & eSwing) && (vine || rope) && !g.sw.len && !go) {
            const float l = std::sqrt(lx*lx+ly*ly);
            go = true;
            if (vine && l > .2f) dx = lx/l, dy = ly/l;
            else dy = vine || !n.ropeDown ? 1.f:-1.f;
        }
        if (go) {
            n.ropeX = dx; n.ropeY = dy; n.ropeOut = !center;
            n.ropeDown = dy > 0;
            n.ropeLeft = 8;
            SSCut(-dx,dy);
            if (++n.lines <= 2000) std::fprintf(stderr,"[ss-pad] %s: hacia %.1f,%.1f accion=%x flags=%08x rotulo=%u\n",vine ? "salto en la enredadera":"balanceo",double(dx),double(dy),p.action,p.flags,t.hay ? t.a[rMando]:0u);
        } else if (!g.sw.len && center) {
            g.yaw += Clamp(-g.yaw*.25f,-.15f,.15f);      // de vuelta al frente, sin que cuente como golpe
            g.pitch += Clamp(-g.pitch*.25f,-.15f,.15f);
        }
        if (n.ropeLeft > 0) {
            // El juego puede tomar la dirección del salto del stick izquierdo: que digan lo mismo.
            if (vine) r.lx = n.ropeX, r.ly = n.ropeY;
            --n.ropeLeft;
        }
        break;
    }
    case Mode::Harp:
        // Con el rótulo de «rasguear», basta mover el derecho. Sin él hace falta R2 o A: un
        // golpe de stick suelto es para la espada, y la lira no llegó a salir.
        if (sureHarp && std::fabs(x) > .15f) hold |= kWA;
        if (gesture && !(hold & kWA)) n.harp = false;
        g.yaw = -x*1.1f;
        break;
    case Mode::Dial:
        g.pitch = y*1.55f;
        if (gesture && dir == 6) pulse(-1);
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
        const bool stop = keys & kTunaSSEast, up = (keys & ssRT) || y > .5f;
        if (!n.tug && !stop && up) n.tug = n.out ? kTugUp : 1, n.loose = n.grab = false;
        if (stop) n.tug = 0, n.out = false;              // B: volver a empezar por el tirón
        if (n.tug > kTugUp + 8 && !up) {
            n.loose = true;
            // En alto y con el stick suelto: abajo o R3 es el tajo que la descarga.
            if (y < -.5f || (ev & eThrust)) {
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
        const int k = n.tug++;
        if (k == 1) n.grab = false;
        static uint32_t seen = 0;
        if (k == 1 || seen != p.flags) {
            if (++n.lines <= 2000) std::fprintf(stderr,"[ss-pad] tirón de la espada, paso %d: flags=%08x estado=%08x\n",k,p.flags,p.state);
            seen = p.flags;
        }
        // A la agarra y el bit 100 se apaga; vuelve cuando sale. Si A no lo apaga, ya
        // estaba fuera (la escena sigue en 9b).
        if (k > 14 && k < kTugUp && !n.out) {
            const bool idle = p.flags & 0x100;
            if (!idle) n.grab = true;
            if (idle && (n.grab || k == 33)) {
                std::fprintf(stderr,"[ss-pad] espada fuera de la piedra (%s), paso %d: a lo alto\n",n.grab ? "salió":"ya lo estaba",k);
                n.out = true;
                n.tug = kTugUp;
                hold |= kWA;
                break;
            }
        }
        auto jerk = [&](int from, float d) {
            const int j = k-from;
            if (j >= 0 && j < 6) lift = d*(j < 3 ? 4.f:-3.f);
        };
        if (k > 14) hold |= kWA;                         // antes, solo apuntar al suelo
        float to = low;
        if (k >= 70 && k < 88) to = std::min(high,low+(k-69)*.375f);  // arco de abajo arriba
        if (k >= kTugUp) g.pitch += Clamp(high-g.pitch,-.375f,.375f);  // y arriba, quieto
        else if (to > low) g.pitch = to; else lower();
        g.yaw = Approach(g.yaw,0,.3f);
        jerk(34,-1);                                     // 1: empujar y sacar
        jerk(52,1);                                      // 2: tirón recto
        jerk(70,1);                                      // 3: tirón con arco
        if (k >= 106 && k < 118) lift = k & 1 ? 3.f:-3.f; // 4: sacudida
        jerk(124,-1);                                    // y otra vez el primero
        if (!n.out) jerk(kTugUp,1);                      // 5: arco y espada en alto
        if (k == kTugUp + 10 && (p.flags & 0x100)) n.out = true;
        if (k == kTugUp + 40 && !n.out) n.tug = up ? 1 : 0;   // sigue en la piedra: otra vuelta
        else if (k >= kTugUp + 240) n.tug = up && !n.loose ? kTugUp + 200 : 0;
        break;
    }
    case Mode::Lock:
        // Derecho: dos ejes. Izquierdo, a los lados: el tercero. Y: posición inicial.
        r.lx = r.ly = 0;
        if (keys & kTunaSSNorth) g.pitch = g.yaw = g.roll = 0;
        else {
            g.yaw -= x*2.7f*kDt;
            g.pitch += y*2.7f*kDt;
            g.roll -= lx*2.7f*kDt;
        }
        break;
    case Mode::Bomb:
        // Arriba y R2 lanza, abajo y R2 la hace rodar.
        if (std::fabs(y) > .25f) g.pitch = y*1.4f;
        if (ev & eThrow) pulse(g.pitch < 0 ? 1:-1);
        break;
    case Mode::Gesture:
    case Mode::Foot: {
        const bool foot = mode == Mode::Foot;
        // Con una rueda, un objeto o una pantalla de por medio, el stick no es la espada.
        const bool blocked = (hold & (kWMinus|kWC|kW1|kWPlus|kW2)) || (foot && (hold & kWB));
        if (!g.sw.len) n.strike = false;
        if (center) n.spent = false, n.outMs = 0;
        else if (!n.outMs) n.outMs = now;
        if (n.strike && !blocked) break;
        // Rayo celestial: el derecho sostenido arriba alza la espada y la deja quieta. El juego
        // enciende un bit de estado al cargarla (20; 22 con rayo eléctrico) y sigue cargada
        // aunque se suelte. Entonces cualquier golpe del stick la dispara.
        const bool lit = (p.state & ((1u<<20)|(1u<<22))) != 0;
        const bool up = y > .7f && std::fabs(x) < .35f && !blocked && !n.spent && !g.sw.len;
        if (!up) n.upMs = 0;
        else if (!n.upMs) n.upMs = now;
        auto cutTo = [&](int d, float& mx, float& my) { mx = -std::cos(d*kPi/4); my = std::sin(d*kPi/4); };
        if (n.high && lit && !blocked) {
            if (!n.lit) std::fprintf(stderr,"[ss-pad] rayo celestial cargado a los %u ms\n",n.own ? now-n.raiseMs : 0);
            n.lit = true;
            const bool thrust = ev & eThrust;
            if (gesture || thrust || y < -.5f || (ev & eSwing)) {
                float mx = 0, my = -1;
                if (gesture) cutTo(dir,mx,my);
                if (my > .3f) { mx = 0; my = -1; }   // ya está arriba: el tajo baja
                std::fprintf(stderr,"[ss-pad] rayo celestial: tajo\n");
                if (thrust) StartSwing(mx,my,true,false); else SSCut(mx,my);
                n.strike = n.spent = true;
                n.high = n.lit = false;
                n.queued = 0;
                n.watch = 20;
                n.attack = p.attack;
                break;
            }
        }
        if (SSDue(n.upMs,now,220) && !gesture && !(ev & eThrust)) {
            n.queued = 0;
            if (p.action == 0x6d) break;                 // que acabe el golpe anterior
            if (!n.high) {
                n.high = n.own = true;
                n.lit = false;
                n.raiseMs = now;
                if (++n.lines <= 2000) std::fprintf(stderr,"[ss-pad] espada al cielo: accion=%x estado=%08x flags=%08x\n",p.action,p.state,p.flags);
                if (foot && (p.state & 4)) {             // envainada: un golpe la saca
                    SSCut(0,1);
                    n.strike = true;
                    break;
                }
            }
            // Despacio, para que no cuente como un golpe hacia arriba.
            g.pitch += Clamp(1.5f-g.pitch,-.12f,.12f);
            g.yaw = Approach(g.yaw,0,.2f);
            break;
        }
        if (n.high && !lit && (n.own || n.lit)) {
            if (n.own && !n.lit && ++n.lines <= 2000)
                std::fprintf(stderr,"[ss-pad] espada abajo sin cargar, %u ms: accion=%x estado=%08x flags=%08x\n",now-n.raiseMs,p.action,p.state,p.flags);
            n.high = n.own = n.lit = false;
        }
        if (blocked) {
            n.queued = 0;
            n.high = false;
            g.sw = {};
            x = y = 0;
        } else {
            auto add = [&](NaturalState::Move m) { n.pending[n.queued < 2 ? n.queued++ : 1] = m; };
            if (ev & eThrust) add({0,0,true,false,now});
            if (ev & eSwing) add({0,-1,false,false,now});
            if (gesture == kSSCorte) {
                float mx, my;
                cutTo(dir,mx,my);
                add({mx,my,false,false,now});
            } else if (gesture) {
                // Giro: el tercer golpe de un ida y vuelta. Con L2 y el enemigo en el suelo,
                // el vertical es el remate. Lo que aún no salió de los dos primeros, sobra.
                n.queued = 0;
                const bool side = gesture == kSSGiroH, falls = !t.hay || t.donde({67}) >= 0;
                const bool finish = !side && lock && falls;
                add({side ? (dir == 0 ? -1.f:1.f) : 0.f, side ? 0.f:-1.f, finish, true, now});
                if (finish) std::fprintf(stderr,"[ss-pad] remate\n");
            }
            if (n.queued && !g.sw.len && !(n.shake && (n.pending[0].thrust || n.pending[0].both))) {
                const auto q = n.pending[0];
                n.pending[0] = n.pending[1];
                --n.queued;
                if (now-q.ms <= 450) {
                    if (q.thrust || q.both) StartSwing(q.x,q.y,q.thrust,q.both); else SSCut(q.x,q.y);
                    n.watch = 20;
                    n.attack = p.attack;
                    n.high = false;
                }
            }
        }
        if (!g.sw.len && !n.high) {
            // La espada sigue al stick. Despacio al salir y al volver: de golpe, el juego lo
            // toma por un corte. Pasado un momento, lo bastante suelta para trazar círculos.
            const bool settled = SSDue(n.outMs,now,250);
            const float lim = center ? .15f : settled ? .20f : .10f, k = center ? .25f : settled ? .6f : .35f;
            g.yaw += Clamp((-x*1.45f-g.yaw)*k,-lim,lim);
            g.pitch += Clamp((y*1.56f-g.pitch)*k,-lim,lim);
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
    if (ev & eCenter) rot = {};
    if (g.sw.len) {
        auto& s = g.sw;
        const float amp = s.frame < 2 ? 4.f : s.frame < 4 ? -4.5f:0.f;
        if (s.stab) a.z = amp;
        else if (!s.spin) {
            const float k = s.yaw0;
            g.yaw = Approach(g.yaw,s.yaw1,k);
            g.pitch = Approach(g.pitch,s.pitch1,k);
            rot = {-(g.pitch-pitch)/(2*kPi*kDt),(g.yaw-yaw)/(2*kPi*kDt),0};
            if (mode == Mode::Rope) a.x = s.mx*amp, a.y = s.my*amp;   // aquí sirve el giro o la sacudida
        }
        else {
            const float k = (s.frame+1.f)/s.len;
            g.yaw = Approach(s.yaw0,s.yaw1,k);
            g.pitch = Approach(s.pitch0,s.pitch1,k);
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
    SSCaja(r,p,t,keys,hold,walkX,walkY,quit);
    return hold;
}
