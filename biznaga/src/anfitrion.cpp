// Ventana, bucle de cuadro, eventos y medición (hilo principal).
#define BIZNAGA_VERSION "0.2.23"
#include <SDL.h>

#include <GLES3/gl32.h>
#include <dirent.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <map>
#include <string>
#include <vector>

#include "acciones.h"
#include "cuadro.h"
#include "efectos.h"
#include "glitch.h"
#include "perfil.h"
#include "pintor.h"
#include "salto.h"
#include "banco.h"
#include "entrega.h"
#include "thp.h"
#include "tuna_gx.h"
#include "tuna_host.h"
#include "tuna_sonido.h"
#include "tuna_stats.h"

using namespace bz;

namespace {
SDL_Window* ventana;
SDL_GLContext contexto;
int anchoP = 640, altoP = 480;
bool iniciada, voltear, estirar, vsync = true;
// BIZNAGA_VSYNC: 0 sin esperar al refresco de la pantalla, 1 esperando, 2 se turnan en cada
// bloque del registro, para comparar.
int modoVsync = 1;
// Ver entrega.h. BIZNAGA_ENTREGA: 0 presenta el hilo de dibujo, 1 otro hilo, 2 por turnos.
// Sin destruir: al salir su hilo puede seguir esperando.
Entrega& entrega = *new Entrega;
int modoEntrega = 0;
std::string error, carpeta = ".";
TunaHostEventCallback cbEvento;
void* usuEvento;
TunaHostInputCallback cbMando;
void* usuMando;
std::atomic<int> negro{0}, salir{0}, dibujando{0};
// Para saber cuándo queda libre el hilo de dibujo: desde cuándo está con una imagen (0: con
// ninguna) y lo que suele tardar.
std::atomic<long long> pintaDesde{0};
std::atomic<float> pintaTarda{0};
std::atomic<uint64_t> presentados{0};
std::atomic<uint32_t> esperas{0};
std::atomic<int> pideCaptura{0}, pideEscala{0}, pideMarca{0};
GLuint progPant, vaoPant;
int vpPant[4];  // dónde quedó la imagen en la última presentación

double seg() { return double(ahoraNs()) * 1e-9; }

bool programaPantalla(GLuint& prog, GLuint& vao) {
    const char* vs = "#version 300 es\nuniform vec4 r;\nuniform float vol;\nout highp vec2 v;\nvoid main() {\n"
                     "  vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1);\n  v = mix(r.xy, r.zw, vec2(p.x, vol > 0.5 ? p.y : 1.0 - p.y));\n"
                     "  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n}\n";
    const char* fs = "#version 300 es\nprecision mediump float;\nuniform sampler2D t;\nin highp vec2 v;\nout vec4 o;\nvoid main() { o = vec4(texture(t, v).rgb, 1.0); }\n";
    prog = glCreateProgram();
    for (auto [t, s] : {std::pair<GLenum, const char*>{GL_VERTEX_SHADER, vs}, {GL_FRAGMENT_SHADER, fs}}) {
        const GLuint x = glCreateShader(t);
        glShaderSource(x, 1, &s, nullptr), glCompileShader(x), glAttachShader(prog, x), glDeleteShader(x);
    }
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    glGenVertexArrays(1, &vao);
    return ok;
}

void presentar(const Pantalla* p) {
    SDL_GL_GetDrawableSize(ventana, &anchoP, &altoP);
    glBindFramebuffer(GL_FRAMEBUFFER, entrega.destino(anchoP, altoP));
    glViewport(0, 0, anchoP, altoP);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!p || !p->tex) return;
    int w = anchoP, h = anchoP * 3 / 4;
    if (h > altoP) h = altoP, w = altoP * 4 / 3;
    if (estirar) w = anchoP, h = altoP;
    vpPant[0] = (anchoP - w) / 2, vpPant[1] = (altoP - h) / 2, vpPant[2] = w, vpPant[3] = h;
    glViewport(vpPant[0], vpPant[1], w, h);
    glUseProgram(progPant);
    static const GLint lr = glGetUniformLocation(progPant, "r"), lv = glGetUniformLocation(progPant, "vol");
    glUniform4f(lr, p->u0, p->v0, p->u1, p->v1);
    glUniform1f(lv, voltear ? 1.f : 0.f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, p->tex);
    glBindVertexArray(vaoPant);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
}

// Captura en BMP (se abre en cualquier Windows sin nada más).
bool guardarBmp(const std::string& ruta, const std::vector<u8>& px, int w, int h) {
    std::vector<u8> f(54 + size_t(w) * h * 4);
    auto p32 = [&](int d, u32 v) { memcpy(&f[size_t(d)], &v, 4); };
    f[0] = 'B', f[1] = 'M';
    p32(2, u32(f.size())), p32(10, 54), p32(14, 40), p32(18, u32(w)), p32(22, u32(h));
    f[26] = 1, f[28] = 32;
    for (size_t i = 0; i < px.size(); i += 4) f[54 + i] = px[i + 2], f[55 + i] = px[i + 1], f[56 + i] = px[i], f[57 + i] = 255;
    FILE* o = fopen(ruta.c_str(), "wb");
    if (!o) return false;
    const bool bien = fwrite(f.data(), 1, f.size(), o) == f.size();
    fclose(o);
    return bien;
}
// Las texturas pequeñas que el juego pinta en cada cuadro (mapas de luz), en
// una fila y en el orden de la lista: así se ve si el fallo nace en ellas.
void capturarMapas(const Cuadro& c, const std::string& ruta) {
    std::vector<u32> dirs;
    for (const Copia& q : c.copias)
        if (!q.xfb && q.origen.x1 - q.origen.x0 <= 64 && q.origen.y1 - q.origen.y0 <= 64 && std::find(dirs.begin(), dirs.end(), q.destino) == dirs.end()) dirs.push_back(q.destino);
    if (dirs.empty()) return;
    const int w = 64 * int(dirs.size()), h = 64;
    std::vector<u8> px(size_t(w) * h * 4), t;
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    for (size_t i = 0; i < dirs.size(); i++) {
        int tw = 0, th = 0;
        const GLuint tex = pintor().texturaCopia(dirs[i] << 5, &tw, &th);
        if (!tex || tw > 64 || th > 64) continue;
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) continue;
        t.assign(size_t(tw) * th * 4, 0);
        glReadPixels(0, 0, tw, th, GL_RGBA, GL_UNSIGNED_BYTE, t.data());
        // El BMP va de abajo arriba; la fila 0 de la textura es la de arriba.
        for (int y = 0; y < th; y++) memcpy(&px[(size_t(h - 1 - y) * w + i * 64) * 4], &t[size_t(y) * tw * 4], size_t(tw) * 4);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, entrega.destino(anchoP, altoP));
    glDeleteFramebuffers(1, &f);
    guardarBmp(ruta, px, w, h);
}
void capturarOlas(const Cuadro& c, const std::string& base);
void capturar(const std::shared_ptr<Cuadro>& c) {
    const int w = anchoP, h = altoP;
    std::vector<u8> px(size_t(w) * h * 4);
    glBindFramebuffer(GL_FRAMEBUFFER, entrega.destino(anchoP, altoP));
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    const std::string dir = carpeta + "/Capturas";
    mkdir(dir.c_str(), 0755);
    char n[64];
    const time_t t = time(nullptr);
    tm l{};
    localtime_r(&t, &l);
    strftime(n, sizeof n, "/biznaga_%Y%m%d_%H%M%S", &l);
    const std::string base = dir + n;
    if (guardarBmp(base + ".bmp", px, w, h)) registro("captura: %s.bmp", base.c_str());
    if (!c) return;
    // Al lado, qué dibujó ese cuadro y en qué orden, y sus mapas de luz.
    if (FILE* o = fopen((base + ".txt").c_str(), "w")) volcar(*c, o), fclose(o);
    capturarMapas(*c, base + "_luz.bmp");
    capturarOlas(*c, base);
    pintor().pintar(c);  // las copias y la pantalla, como estaban
    presentar(&pintor().pantalla());
}

// Agua y demás superficies que deforman la pantalla ya pintada: la textura de olas
// y la misma imagen sin deformar, para saber en cuál de las dos está el fallo.
void capturarOlas(const Cuadro& c, const std::string& base) {
    std::shared_ptr<Cuadro> s;
    std::shared_ptr<Imagen> olas;
    for (const Dibujo& d : c.dibujos) {
        const ClaveTev& k = c.claves[d.clave];
        bool pantalla = false;
        for (int t = 0; t < 8; t++) pantalla |= (d.texUsadas >> t & 1) && d.tex[t] != ~0u && c.refs[d.tex[t]].copia;
        if (d.orto || !k.indirectas || !k.proyectada || !pantalla) continue;
        if (!s) s = std::make_shared<Cuadro>(c);
        BloquePix b;
        memcpy(&b, s->ubo.data() + d.pix, sizeof b);
        memset(b.indMtx, 0, sizeof b.indMtx);
        memcpy(s->ubo.data() + d.pix, &b, sizeof b);
        const int t = k.indRef & 7;
        if (!olas && (d.texUsadas >> t & 1) && d.tex[t] != ~0u) olas = c.refs[d.tex[t]].img;
    }
    if (!s) return;
    std::vector<u8> px;
    if (olas && olas->tex) {
        GLuint f;
        glGenFramebuffers(1, &f);
        glBindFramebuffer(GL_FRAMEBUFFER, f);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, olas->tex, 0);
        const int w = int(olas->ancho), h = int(olas->alto);
        px.assign(size_t(w) * h * 4, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) {
            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
            guardarBmp(base + "_olas.bmp", px, w, h);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, entrega.destino(anchoP, altoP));
        glDeleteFramebuffers(1, &f);
    }
    pintor().pintar(s);
    presentar(&pintor().pantalla());
    px.assign(size_t(anchoP) * altoP * 4, 0);
    glReadPixels(0, 0, anchoP, altoP, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    guardarBmp(base + "_sinolas.bmp", px, anchoP, altoP);
}

// Ocupación de cada hilo desde la última vez: dice si el juego está calculando
// o esperando, y si sobra algún núcleo.
std::string usoCpu(double dt) {
    static std::map<int, long> antes;
    static const double tick = double(sysconf(_SC_CLK_TCK));
    std::vector<std::pair<double, std::string>> v;
    if (DIR* d = opendir("/proc/self/task")) {
        while (dirent* e = readdir(d)) {
            const int id = atoi(e->d_name);
            if (!id) continue;
            char r[64], b[512] = {};
            snprintf(r, sizeof r, "/proc/self/task/%d/stat", id);
            FILE* f = fopen(r, "r");
            if (!f) continue;
            const size_t k = fread(b, 1, sizeof b - 1, f);
            fclose(f);
            char *a = strchr(b, '('), *z = strrchr(b, ')');
            long u = 0, s = 0;
            if (!k || !a || !z || sscanf(z + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %ld %ld", &u, &s) != 2) continue;
            const long total = u + s, previo = antes.count(id) ? antes[id] : 0;
            antes[id] = total;
            const double p = double(total - previo) / tick / dt * 100;
            if (p >= 2) v.push_back({p, (id == hiloJuego.load() ? "JUEGO " : "") + std::string(a + 1, z)});
        }
        closedir(d);
    }
    std::sort(v.rbegin(), v.rend());
    std::string o = "CPU por hilo:";
    char b[96];
    for (size_t i = 0; i < v.size() && i < 9; i++) snprintf(b, sizeof b, "%s %s %.0f %%", i ? "," : "", v[i].second.c_str(), v[i].first), o += b;
    auto leer = [](const char* r) {
        long x = 0;
        if (FILE* f = fopen(r, "r")) {
            if (fscanf(f, "%ld", &x) != 1) x = 0;
            fclose(f);
        }
        return x;
    };
    snprintf(b, sizeof b, " | %ld MHz, %ld C", leer("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq") / 1000, leer("/sys/class/thermal/thermal_zone0/temp") / 1000);
    return o + b;
}

// Quién corre dónde. El hilo de dibujo se para hasta que el del driver (mali-cmar) acaba lo suyo, y ese
// pasa unos 5 ms por imagen listo para correr sin que le den núcleo: el sistema reparte por igual.
// BIZNAGA_TURNO: 0 como el sistema quiera, 1 el driver primero, 2 además un núcleo solo para el hilo
// del juego, 3 se turnan las tres en cada bloque del registro y se van comparando.
struct Turnos {
    int modo = std::clamp(opcion("BIZNAGA_TURNO", 0), 0, 3), va = modo == 3 ? 0 : modo;
    int nucleos = int(sysconf(_SC_NPROCESSORS_ONLN));
    std::string fallo;
    struct { double fps = 0, parado = 0, sobra = 0; int n = 0; } suma[3];
    int bloques = 0;
    // Uno por uno: los hilos nuevos heredan lo del que los crea, así que se repasa en cada bloque.
    void poner() {
        DIR* d = opendir("/proc/self/task");
        if (!d) return;
        const int propio = nucleos >= 4 && hiloJuego.load() ? nucleos - 1 : -1;
        while (dirent* e = readdir(d)) {
            const int id = atoi(e->d_name);
            char r[64], n[32] = {};
            snprintf(r, sizeof r, "/proc/self/task/%d/comm", id);
            FILE* f = id ? fopen(r, "r") : nullptr;
            if (!f) continue;
            if (fgets(n, sizeof n, f)) n[strcspn(n, "\n")] = 0;
            fclose(f);
            if (!strncmp(n, "mali-cmar", 9)) {
                // Turno fijo: pasa delante de cualquier hilo normal, y dura poco cada vez.
                sched_param p{};
                p.sched_priority = va ? 1 : 0;
                if (sched_setscheduler(id, va ? SCHED_RR : SCHED_OTHER, &p)) {
                    if (setpriority(PRIO_PROCESS, id_t(id), va ? -15 : 0)) fallo = "el sistema no deja cambiar el turno";
                    else if (va) fallo = "turno fijo no, prioridad sí";
                }
            }
            if (propio < 0) continue;
            cpu_set_t c;
            CPU_ZERO(&c);
            const bool juego = id == hiloJuego.load();
            for (int k = 0; k < nucleos; k++)
                if (va < 2 || (k == propio) == juego) CPU_SET(k, &c);
            if (sched_setaffinity(id, sizeof c, &c) && va == 2) fallo = "el sistema no deja elegir núcleo";
        }
        closedir(d);
    }
    // Al acabar un bloque. `cuenta`: el juego iba a tope, así que sirve para comparar.
    std::string informe(double fps, double parado, double sobra, bool cuenta) {
        static const char* nombre[3] = {"sistema", "driver primero", "driver primero y núcleo para el juego"};
        if (!modo && !bloques++) return "turno: sistema";
        if (!modo) return "";
        auto& x = suma[va];
        if (cuenta && bloques) x.fps += fps, x.parado += parado, x.sobra += sobra, x.n++;
        std::string o = std::string("turno: este bloque, ") + (bloques++ ? nombre[va] : nombre[0]);
        char b[160];
        for (int k = 0; k < 3 && modo == 3; k++)
            if (suma[k].n) snprintf(b, sizeof b, " | %s: %.1f fps, parado %.1f ms, al juego le sobran %.1f (%d bloques)", nombre[k], suma[k].fps / suma[k].n, suma[k].parado / suma[k].n, suma[k].sobra / suma[k].n, suma[k].n), o += b;
        if (!fallo.empty()) o += " | " + fallo;
        if (modo == 3) va = (va + 1) % 3;
        poner();
        return o;
    }
};
// Cuánto estuvo cada hilo listo para correr sin núcleo, por cada segundo.
std::string esperaNucleo(double dt) {
    static std::map<int, long long> antes;
    std::vector<std::pair<double, std::string>> v;
    long long masDriver = 0;
    DIR* d = opendir("/proc/self/task");
    if (!d) return "";
    while (dirent* e = readdir(d)) {
        const int id = atoi(e->d_name);
        char r[64], n[32] = {};
        long long corre = 0, espera = 0;
        snprintf(r, sizeof r, "/proc/self/task/%d/schedstat", id);
        FILE* f = id ? fopen(r, "r") : nullptr;
        if (!f) continue;
        const bool ok = fscanf(f, "%lld %lld", &corre, &espera) == 2;
        fclose(f);
        snprintf(r, sizeof r, "/proc/self/task/%d/comm", id);
        if (!ok || !(f = fopen(r, "r"))) continue;
        if (fgets(n, sizeof n, f)) n[strcspn(n, "\n")] = 0;
        fclose(f);
        const double ms = antes.count(id) ? double(espera - antes[id]) * 1e-6 / dt : 0;
        antes[id] = espera;
        // Puede haber uno por contexto: el que más ha trabajado es el del hilo de dibujo.
        if (!strncmp(n, "mali-cmar", 9) && corre > masDriver) masDriver = corre, pintor().hiloDriver = id;
        if (ms >= 3) v.push_back({ms, (id == hiloJuego.load() ? "JUEGO " : "") + std::string(n)});
    }
    closedir(d);
    std::sort(v.rbegin(), v.rend());
    std::string o = "sin núcleo, ms por segundo:";
    char b[96];
    for (size_t i = 0; i < v.size() && i < 7; i++) snprintf(b, sizeof b, "%s %s %.0f", i ? "," : "", v[i].second.c_str(), v[i].first), o += b;
    return v.empty() ? o + " ninguno" : o;
}

// Memoria del sistema y del juego, con el peor momento de la partida.
std::string usoMemoria() {
    auto campo = [](const char* ruta, const char* nombre) {
        long kb = -1;
        if (FILE* f = fopen(ruta, "r")) {
            char l[160];
            const size_t n = strlen(nombre);
            while (kb < 0 && fgets(l, sizeof l, f))
                if (!strncmp(l, nombre, n)) kb = atol(l + n);
            fclose(f);
        }
        return kb < 0 ? -1 : kb / 1024;
    };
    static long minimo = 1 << 30;
    const long libre = campo("/proc/meminfo", "MemAvailable:");
    if (libre >= 0) minimo = std::min(minimo, libre);
    char b[160];
    snprintf(b, sizeof b, "memoria: %ld MB libres (mínimo %ld), el juego usa %ld (máximo %ld)", libre, libre < 0 ? -1 : minimo,
             campo("/proc/self/status", "VmRSS:"), campo("/proc/self/status", "VmHWM:"));
    return b;
}

// Brillo medio (0-255) de lo que se va a mostrar: una pantalla negra se nota
// en el registro sin tener que verla. Unos pocos píxeles, cada diez segundos.
int brillo() {
    int s = 0;
    constexpr int n = 24;
    for (int i = 0; i < n; i++) {
        u8 p[4] = {};
        glReadPixels(anchoP * (2 * (i % 6) + 1) / 12, altoP * (2 * (i / 6) + 1) / 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
        s += (p[0] * 2 + p[1] * 5 + p[2]) / 8;
    }
    return s / n;
}

// --------------------------------------------------------- escala y sonda --
struct Escala {
    bool automatica = false;
    static constexpr float nivel[6] = {1.f, .9f, .8f, .7f, .6f, .5f};
    int i = 0, cuadros = 0, bueno = 0;
    double v[20] = {};
    void iniciar() {
        const std::string e = opcionTexto("BIZNAGA_ESCALA", "auto");
        automatica = e == "auto";
        float f = float(atof(e.c_str()));
        if (f > 1) f /= 100;  // también vale "75"
        pintor().escala(automatica || f <= 0 ? 1.f : f);
    }
    // `ms`: lo que tardó el cuadro en la GPU, o entero si el driver no lo dice. `cpu`: lo que trabajó el
    // hilo de dibujo. Van a la vez: si la GPU acaba antes que él, menos puntos no dan más imágenes, y
    // ampliar la escena cuesta un pase más (0.1.10: 47 ms al 90 %, 43 al 100 %).
    void medir(double ms, double cpu = 0) {
        if (!automatica) return;
        v[cuadros] = ms;
        if (++cuadros < 20) return;
        cuadros = 0;
        // La mediana: una carga o un shader nuevo son tirones, no una escena
        // pesada, y no deben bajar la resolución.
        std::nth_element(v, v + 10, v + 20);
        const double m = v[10];
        static const double meta = 1000.0 / std::max(10, opcion("BIZNAGA_META_FPS", 30));
        // Lo que costaría un escalón más arriba: la GPU, como mucho, en proporción a los puntos.
        const double tope = std::max(meta, cpu), arriba = i ? m * (nivel[i - 1] * nivel[i - 1]) / (nivel[i] * nivel[i]) : 0;
        if (m > tope * 1.05 && i < 5) i++, bueno = 0;
        else if (arriba < tope * .98 && i > 0) {
            if (++bueno >= 4) i--, bueno = 0;  // subir cuesta más que bajar: no oscila
        } else bueno = 0;
        pintor().escala(nivel[i]);
    }
};
Escala escala;

// Cambia de modo cada pocos segundos con la escena quieta y dice qué parte
// del trabajo manda. Una sola corrida sustituye a muchas comparaciones A/B.
struct Prueba {
    bool activa = false;
    int modo = 0, vuelta = 0, n = 0;
    double t0 = 0, suma = 0;
    double ms[SO_N] = {};
    int cuenta[SO_N] = {};
    u32 efectosAntes = 0;
    // La escala se queda fija mientras compara: si no, cambiaría a mitad de una medida.
    void iniciar() {
        activa = opcion("BIZNAGA_SONDA", 0), efectosAntes = sinEfectosPedidos();
        if (activa) escala.automatica = false;
    }
    // `m` es de un cuadro pintado con el modo `de`.
    void medir(double m, int de) {
        if (!activa) return;
        const double t = seg();
        if (t0 == 0) t0 = t;
        if (t - t0 > 1 && de == modo) suma += m, n++;  // primer segundo: asentarse
        if (t - t0 < 4 || n < 3) return;
        ms[modo] += suma / n, cuenta[modo]++;
        registro("[sonda] %-18s %6.1f ms por cuadro (%d cuadros)", nombreSonda(modo), suma / n, n);
        suma = 0, n = 0, t0 = t;
        if (modo == SO_SIN_EFECTOS) pedirSinEfectos(efectosAntes);
        if (++modo == SO_SIN_EFECTOS && !(efectosDisponibles() & ~efectosAntes)) modo++;
        if (modo >= SO_N) modo = 0, veredicto();
        if (modo == SO_SIN_EFECTOS) pedirSinEfectos(EF_DOF | EF_BLOOM);
        pintor().sonda(modo);
    }
    void veredicto() {
        double v[SO_N];
        for (int i = 0; i < SO_N; i++) v[i] = ms[i] / std::max(1, cuenta[i]);
        const double px = v[0] - v[SO_SIN_PIXELES], geo = v[SO_SIN_PIXELES] - v[SO_SIN_GEOMETRIA], cop = v[0] - v[SO_SIN_COPIAS], resto = v[SO_SIN_GEOMETRIA];
        registro("[sonda] vuelta %d: normal %.1f ms = píxeles %.1f + geometría %.1f + resto (CPU, driver, pases) %.1f; copias de escena %.1f; a media resolución %.1f",
                 ++vuelta, v[0], px, geo, resto, cop, v[SO_MEDIA]);
        if (cuenta[SO_SIN_EFECTOS])
            registro("[sonda] desenfoque y resplandor cuestan %.1f ms: BIZNAGA_SIN=dof,bloom los apaga", v[0] - v[SO_SIN_EFECTOS]);
        const char* q = px >= geo && px >= resto ? "los PÍXELES: baja BIZNAGA_ESCALA" : geo >= resto ? "la GEOMETRÍA" : "la CPU y el driver: bajar la resolución no ayudará";
        registro("[sonda] manda %s", q);
    }
};
Prueba prueba;

// Frecuencia real de la Mali en MHz (-1 si el sistema no la muestra).
int mhzGpu() {
    static const std::string ruta = [] {
        std::string r;
        if (DIR* d = opendir("/sys/class/devfreq")) {
            while (dirent* e = readdir(d))
                if (strstr(e->d_name, "gpu") || strstr(e->d_name, "mali")) r = std::string("/sys/class/devfreq/") + e->d_name + "/cur_freq";
            closedir(d);
        }
        return r;
    }();
    long long hz = 0;
    FILE* f = ruta.empty() ? nullptr : fopen(ruta.c_str(), "r");
    if (!f) return -1;
    const bool ok = fscanf(f, "%lld", &hz) == 1;
    fclose(f);
    return ok ? int(hz / 1000000) : -1;
}

void alSenal(int) { salir.store(1); }

// ------------------------------------------- fallos de un solo cuadro --
// BIZNAGA_GLITCH (glitch.h). Apagado, `fallos` es nulo y no se hace nada de esto.
struct Diagnostico {
    Glitch* g = nullptr;
    LectorPantalla lector;
    Ejecucion hecho;
    double msTraza = 0;
    u64 muestras = 0;

    void iniciar() {
        ConfigGlitch c;
        c.modo = std::min(2, opcion("BIZNAGA_GLITCH", 0));
        if (c.modo <= 0) return;
        c.maximo = std::clamp(opcion("BIZNAGA_GLITCH_MAX", 5), 0, 50);
        if (opcion("BIZNAGA_GLITCH_ANCHO", 320) <= 160) c.ancho = 160, c.alto = 120;
        c.carpeta = carpeta + "/Capturas/Glitches";
        c.version = BIZNAGA_VERSION;
        if (FILE* f = fopen((carpeta + "/juego.txt").c_str(), "r")) {
            char b[16] = {};
            if (fscanf(f, "%15s", b) == 1) c.region = b;
            fclose(f);
        }
        if (!lector.iniciar(c.ancho, c.alto)) {
            registro("[glitch] la GPU no acepta la lectura reducida: diagnóstico apagado");
            return;
        }
        g = new Glitch(c);
        pintor().ejecucion = &hecho;
        registro("[glitch] modo %d (%s), %dx%d, %s, historial de %d imágenes: %.1f MiB de RAM y %.1f de GPU | carpeta %s", c.modo, c.modo > 1 ? "manual y automático" : "manual", c.ancho, c.alto,
                 lector.directo565() ? "lectura RGB565" : "lectura RGBA8", kAntes + 1, double(g->bytes()) / 1048576, double(lector.bytesGpu()) / 1048576, c.carpeta.c_str());
        if (opcion("BIZNAGA_FOTOS", 0)) registro("[glitch] BIZNAGA_FOTOS repinta la escena: esas imágenes quedan como intervenidas y no se analizan");
    }
    // Entre presentar() y todo lo que pueda repintar o intercambiar los búferes.
    Muestra* tomar(const Cuadro* c, bool nuevo, bool esNegro, double msPintar, int sonda) {
        MetaCuadro m;
        m.t = seg();
        m.nueva = nuevo, m.negra = esNegro, m.sonda = sonda;
        m.salto = saltoEncendido(), m.escala = pintor().escala(), m.sinSoltar = pintor().sinSoltar;
        static u32 saltosAntes = 0, videoAntes = 0;
        static int trasVideo = 0;
        const u32 s = cuentaPasos.saltos.load(), v = thpCuadros.load();
        m.saltados = s >= saltosAntes ? s - saltosAntes : s, saltosAntes = s;
        if (v != videoAntes && v) trasVideo = 4;
        videoAntes = v;
        m.video = trasVideo > 0;
        if (nuevo && trasVideo > 0) trasVideo--;
        m.pant[0] = anchoP, m.pant[1] = altoP, m.volteada = voltear;
        memcpy(m.vp, vpPant, sizeof m.vp);
        if (nuevo) m.cuenta = pintor().cuenta, m.msPintar = msPintar;
        if (c) {
            m.gx = c->numero;
            for (const Copia& q : c->copias)
                if (q.xfb) m.efb = q.origen.corte({0, 0, kEfbAncho, kEscenaAlto});
        }
        for (GLenum e; (e = glGetError()) != GL_NO_ERROR && m.glError != e;) m.glError = e;
        static int dichos = 0;
        if (m.glError && dichos++ < 5) registro("[glitch] error 0x%04x de OpenGL en la presentación %llu", m.glError, static_cast<unsigned long long>(g->presentadas() + 1));
        Muestra* x = g->presentar(m);
        muestras++;
        if (!x) return nullptr;
        if (c && nuevo) {
            const double t0 = seg();
            trazar(*c, hecho, x->traza);
            msTraza += (seg() - t0) * 1e3;
        }
        if (!lector.pedir(x, anchoP, altoP)) g->perdida(x, "las tres lecturas de la GPU seguían ocupadas");
        return x;
    }
    void informe() {
        const double n = double(std::max<u64>(1, muestras));
        registro("[glitch] %llu muestras, %llu sin imagen y %llu sin sitio en total | por muestra: pedir %.2f ms, recoger %.2f, trazas %.2f, detector %.2f | RAM %.1f MiB | candidatos %llu, en pausa %llu, en movimiento %llu, "
                 "por tope %llu, por cola %llu | guardados %llu",
                 static_cast<unsigned long long>(muestras), static_cast<unsigned long long>(g->cuenta.perdidas), static_cast<unsigned long long>(g->cuenta.sinSitio), lector.msPedir / n, lector.msRecoger / n, msTraza / n,
                 g->msDetector / n, double(g->bytes()) / 1048576, static_cast<unsigned long long>(g->cuenta.detectados), static_cast<unsigned long long>(g->cuenta.enPausa), static_cast<unsigned long long>(g->cuenta.moviles),
                 static_cast<unsigned long long>(g->cuenta.porTope), static_cast<unsigned long long>(g->cuenta.porCola), static_cast<unsigned long long>(g->escritos()));
        muestras = 0, lector.msPedir = lector.msRecoger = msTraza = g->msDetector = 0;
    }
    // Al salir el proceso termina sin destructores: lo pendiente se escribe aquí, con límite.
    void cerrar() {
        if (!g) return;
        lector.recoger(*g, 20000000);
        g->cerrar(4);
        informe();
        pintor().ejecucion = nullptr;
        lector.cerrar();
        delete g;
        g = nullptr;
    }
};
Diagnostico fallos;
}  // namespace

// Acciones manuales sin botón (acciones.h). Las cumple el hilo de dibujo.
void bz::accionCaptura() { pideCaptura.store(1); }
void bz::accionEscala() { pideEscala.fetch_add(1); }
void bz::accionMarcarFallo() { pideMarca.store(1); }
static void cumplirAcciones() {
    for (int n = pideEscala.exchange(0); n > 0 && iniciada; n--) {
        static int i = 0;
        i = (i + 1) % 6;
        escala.automatica = false;
        pintor().escala(Escala::nivel[i]);
        registro("escala %.0f %%", double(Escala::nivel[i]) * 100);
    }
    if (pideMarca.exchange(0) && fallos.g) fallos.g->confirmar(fallos.g->marcar(seg()));
}

extern "C" {
int tuna_host_init(const TunaHostConfig* c) {
    if (iniciada) return 1;
    vsync = c ? c->vsync != 0 : true;
    SDL_SetHint(SDL_HINT_VIDEO_X11_FORCE_EGL, "1");
    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    auto falla = [](const char* q) {
        error = std::string(q) + ": " + SDL_GetError();
        registro("%s", error.c_str());
        return 0;
    };
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER)) return falla("SDL");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 0);
    if (c && c->width > 0) anchoP = c->width;
    if (c && c->height > 0) altoP = c->height;
    Uint32 f = SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN;
    if (c && c->fullscreen) {
        SDL_DisplayMode m;
        if (!SDL_GetDesktopDisplayMode(0, &m)) anchoP = m.w, altoP = m.h;
        f |= SDL_WINDOW_FULLSCREEN;
    } else {
        f |= SDL_WINDOW_RESIZABLE;
    }
    ventana = SDL_CreateWindow("Biznaga Skyward", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, anchoP, altoP, f);
    if (!ventana) return falla("ventana");
    contexto = SDL_GL_CreateContext(ventana);
    if (!contexto) return falla("contexto OpenGL ES 3.2");
    SDL_GL_MakeCurrent(ventana, contexto);
    modoVsync = std::clamp(opcion("BIZNAGA_VSYNC", vsync), 0, 2);
    vsync = modoVsync != 0;
    SDL_GL_SetSwapInterval(vsync);
    {
        char v[32] = "?";
        if (FILE* fb = fopen("/sys/class/graphics/fb0/virtual_size", "r")) {
            if (fgets(v, sizeof v, fb)) v[strcspn(v, "\n")] = 0;
            fclose(fb);
        }
        const char* d = SDL_GetCurrentVideoDriver();
        registro("video por «%s», memoria de pantalla %s", d ? d : "?", v);
    }
    SDL_ShowCursor(SDL_DISABLE);
    voltear = opcion("BIZNAGA_VOLTEAR", opcion("TUNA_FLIP", 0));
    estirar = opcion("BIZNAGA_ESTIRAR", opcion("TUNA_STRETCH", 0));
    std::string cache = c && c->cacheDir && *c->cacheDir ? c->cacheDir : "cache";
    mkdir(cache.c_str(), 0755);
    while (cache.size() > 1 && cache.back() == '/') cache.pop_back();
    const size_t b = cache.rfind('/');
    carpeta = b == std::string::npos ? "." : cache.substr(0, b);
    if (!programaPantalla(progPant, vaoPant) || !pintor().iniciar(cache.c_str())) {
        error = "el driver no aceptó los shaders de Biznaga (ver el registro)";
        for (int i = 0; i < 3; i++) glClearColor(.5f, 0, .4f, 1), glClear(GL_COLOR_BUFFER_BIT), SDL_GL_SwapWindow(ventana);
        SDL_Delay(3000);
        return 0;
    }
    {
        const std::string sin = opcionTexto("BIZNAGA_SIN", "");
        cargarEfectos((std::string(opcionTexto("TUNA_GAMEDIR", carpeta.c_str())) + "/efectos.txt").c_str());
        pedirSinEfectos((sin.find("dof") != std::string::npos ? EF_DOF : 0u) | (sin.find("bloom") != std::string::npos ? EF_BLOOM : 0u));
    }
    escala.iniciar(), prueba.iniciar();
    fallos.iniciar();
    signal(SIGTERM, alSenal), signal(SIGINT, alSenal);
    presentar(nullptr);
    SDL_GL_SwapWindow(ventana);
    registro("versión " BIZNAGA_VERSION);
#ifdef BIZNAGA_VARIANTE
    registro("variante de prueba: " BIZNAGA_VARIANTE);
#endif
    registro("páginas de memoria de %ld bytes", sysconf(_SC_PAGESIZE));
    registro("pantalla %dx%d, escala %s, vsync %s", anchoP, altoP, opcionTexto("BIZNAGA_ESCALA", "auto"), vsync ? "sí" : "no");
    iniciada = true;
    return 1;
}
const char* tuna_host_error(void) { return error.c_str(); }
void tuna_host_shutdown(void) {
    if (!iniciada) return;
    iniciada = false;
    entrega.cerrar();
    pintor().cerrar();
    SDL_GL_DeleteContext(contexto);
    SDL_DestroyWindow(ventana);
}
void tuna_host_set_event_callback(TunaHostEventCallback f, void* u) { cbEvento = f, usuEvento = u; }
void tuna_host_set_input_callback(TunaHostInputCallback f, void* u) { cbMando = f, usuMando = u; }
void tuna_host_request_quit(void) { salir.store(1); }
int tuna_host_quit_requested(void) { return salir.load(); }
void tuna_host_set_black(int b) { negro.store(b != 0); }
// El runtime la llama en cada vuelta con L3 y R3. Ya no son atajos: solo llegan al juego.
void tuna_host_debug_buttons(int, int) {}
void tuna_host_surface_size(uint32_t* w, uint32_t* h) {
    if (w) *w = uint32_t(anchoP);
    if (h) *h = uint32_t(altoP);
}
uint64_t tuna_host_presented_frames(void) { return presentados.load(); }

// Lo último que pidió el mando (ss_natural.inc); no está en las pruebas de PC.
__attribute__((weak)) void TunaSS_VolcarCaja();

int tuna_host_run(volatile int* done) {
    port_tuna_prof_thread("dibujo");
    double tLog = seg();
    unsigned nuevos = 0, vueltas = 0;
    double sPinta = 0, sSwap = 0, sPeor = 0, sGpu = 0, sGx = 0, sGxJuego = 0;
    double sParado = 0, sZona[Pintor::Z_TOTAL] = {}, sParones = 0, sDriver = 0, nParones = 0, nParonesGpu = 0;
    double cpuPinta = 0;
    unsigned nGpu = 0;
    u64 gpuVista = 0;
    BiznagaCuenta acum{};
    std::vector<float> lapsos;
    double tNuevo = 0;
    double saliendo = 0;
    int avisos = 0;
    bool marcado = false;
    bool hay = false, eraNegro = false, negroAhora = false;
    int luz = -1;
    uint64_t grab0 = tuna_gx_recording_frame();
    modoEntrega = std::clamp(opcion("BIZNAGA_ENTREGA", 0), 0, 2);
    if (modoEntrega == 1) entrega.activar(ventana, contexto, programaPantalla);
    while (true) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                // Con BIZNAGA_FOTOS, la última imagen también: si la partida se
                // quedó trabada, es la que interesa.
                if (!iniciada || saliendo > 0 || !opcion("BIZNAGA_FOTOS", 0)) salir.store(1);
                else saliendo = seg();
            }
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F12) accionCaptura();
            if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F11 && !ev.key.repeat) accionMarcarFallo();
            if (cbEvento) cbEvento(&ev, usuEvento);
        }
        if (cbMando) cbMando(usuMando);
        cumplirAcciones();
        if (fallos.g) fallos.lector.recoger(*fallos.g);
        if (salir.load()) return fallos.cerrar(), entrega.desactivar(), 1;
        if (*done) return fallos.cerrar(), entrega.desactivar(), 0;
        if (!iniciada) {
            usleep(20000);
            continue;
        }
        const bool esNegro = negro.load();
        const double t0 = seg();
        bool nuevo = false;
        std::shared_ptr<Cuadro> ultimo;
        // Uno por vuelta, y se enseña. Pintar varios para ver solo el último
        // hacía que el atraso no bajara nunca: cuatro por imagen, a 3 fps.
        if (auto c = cola.tomar()) {
            dibujando.store(1), pintaDesde.store(ahoraNs());
            if (fallos.g) revisarMallas(*c);
            static bool primero = true;
            if (primero) primero = false, banco.iniciar();
            banco.antesDePintar(*c);
            const double cpu0 = msCpuHilo();
            pintor().pintar(c);
            cpuPinta = msCpuHilo() - cpu0;
            banco.despuesDePintar(*c, pintor().cuenta);
            sGx += double(c->nsGx) * 1e-6, sGxJuego += double(c->nsGxJuego) * 1e-6;
            nuevo = hay = true;
            ultimo = std::move(c);
        }
        const double t1 = seg();
        // Vigilante: si dejan de llegar imágenes, al registro va dónde está el juego.
        // Las cargas también paran la imagen: esas se quedan en el primer aviso.
        if (nuevo) {
            if (avisos) registro("[atasco] el juego siguió tras %.1f s", t1 - tNuevo);
            avisos = 0, marcado = false;
        } else if (tNuevo > 0) {
            const double sin = t1 - tNuevo;
            if (!marcado && sin > .5) marcado = true, perfilMarca();
            static int primeros = 0;
            const bool uno = !avisos && ((sin > 4 && primeros < 8) || (saliendo > 0 && sin > 1.5)), dos = avisos < 2 && sin > 10;
            if (uno || dos) {
                const bool primero = !avisos;
                primeros += uno, avisos = dos ? 2 : 1;
                perfilAtasco(sin);
                if (primero && TunaSS_VolcarCaja) TunaSS_VolcarCaja();
            }
        }
        // Con un cuadro nuevo la captura lleva su .txt; si el juego ya no dibuja, sin él.
        if (saliendo > 0 && (nuevo || t1 - saliendo > 1)) pideCaptura.store(1);
        if (!nuevo && esNegro == eraNegro && !pideCaptura.load()) {
            // Nada que enseñar: la pantalla conserva la imagen. Repetirla
            // gastaría la GPU y el ancho de banda que el juego necesita.
            SDL_Delay(1);
            continue;
        }
        presentar(!esNegro && hay ? &pintor().pantalla() : nullptr);
        Muestra* muestra = fallos.g ? fallos.tomar(ultimo.get(), nuevo, esNegro, (t1 - t0) * 1e3, prueba.activa ? prueba.modo : -1) : nullptr;
        // BIZNAGA_FOTOS=1: una captura cada medio minuto, hasta 30.
        static int fotos = opcion("BIZNAGA_FOTOS", 0) ? 30 : 0;
        if (nuevo && t1 - tLog >= 10) {
            luz = brillo(), negroAhora = esNegro;
            static unsigned turno = 0;
            if (fotos > 0 && turno++ % 3 == 0) fotos--, pideCaptura.store(1);
        }
        if (pideCaptura.exchange(0)) {
            if (muestra) muestra->m.intervenida = true;  // lo que se verá es el repintado
            capturar(ultimo);
            if (saliendo > 0) salir.store(1);
        }
        ultimo.reset();
        if (entrega.activa) entrega.entregar();
        else SDL_GL_SwapWindow(ventana);
        dibujando.store(0), pintaDesde.store(0);
        const double t2 = seg();
        eraNegro = esNegro;
        presentados++, vueltas++;
        if (nuevo) {
            nuevos++;
            const double ms = (t2 - t0) * 1e3;
            if (ms < 150) pintaTarda.store(pintaTarda.load() > 0 ? pintaTarda.load() * .9f + float(ms) * .1f : float(ms));
            // La espera del vsync no es trabajo: con reloj de GPU se usa ese.
            // Bajar la resolución solo alivia a la GPU: si manda la CPU no
            // sirve de nada y se ve peor.
            // El reloj de la GPU llega unos cuadros tarde y no siempre: cada medida cuenta una vez.
            const double gpu = pintor().msGpu;
            const bool medida = pintor().msGpuMedidas != gpuVista;
            gpuVista = pintor().msGpuMedidas;
            if (gpu <= 0) escala.medir(ms), prueba.medir(ms, prueba.modo);
            else if (medida) escala.medir(gpu, cpuPinta), prueba.medir(gpu, pintor().msGpuModo);
            sParado += std::max(0., (t1 - t0) * 1e3 - cpuPinta);
            for (int z = 0; z < Pintor::Z_TOTAL; z++) sZona[z] += pintor().msParado[z];
            sParones += pintor().msParones, sDriver += pintor().msDriver, nParones += pintor().parones, nParonesGpu += pintor().paronesGpu;
            sPinta += (t1 - t0) * 1e3, sSwap += (t2 - t1) * 1e3, sPeor = std::max(sPeor, ms);
            if (medida && gpu > 0) sGpu += gpu, nGpu++;
            if (medida && fallos.g) fallos.g->gpu(pintor().msGpuCuadro, gpu);
            if (tNuevo > 0) lapsos.push_back(float((t2 - tNuevo) * 1e3));
            tNuevo = t2;
            const BiznagaCuenta& q = pintor().cuenta;
            for (size_t i = 0; i < sizeof q / 4; i++) reinterpret_cast<uint32_t*>(&acum)[i] += reinterpret_cast<const uint32_t*>(&q)[i];
        }
        if (t2 - tLog >= 10 && luz >= 0) {
            const double dt = t2 - tLog, n = nuevos ? nuevos : 1;
            const uint64_t g = tuna_gx_recording_frame();
            std::sort(lapsos.begin(), lapsos.end());
            const float p95 = lapsos.empty() ? 0 : lapsos[lapsos.size() * 95 / 100];
            registro("%.1f fps (juego %.1f/s) | escala %.0f %% | dibujo %.1f ms, swap %.1f, peor %.0f, p95 entre cuadros %.0f | GPU %.1f ms a %d MHz | GX %.1f ms (el juego espera %.1f)",
                     nuevos / dt, double(g - grab0) / dt, double(pintor().escala()) * 100, sPinta / n, sSwap / n, sPeor, double(p95), nGpu ? sGpu / nGpu : -1.0, mhzGpu(), sGx / n, double(esperaGx.exchange(0)) * 1e-6 / n);
            registro("por cuadro: %.0f dibujos, %.0f triángulos, %.1f pases, %.1f copias (%.1f evitadas), formatos %.1f (%.1f evitados), mallas %.0f fijas y %.1f nuevas, %.0f KiB, sin shader %.1f, directas %.1f, unidos %.0f",
                     acum.dibujos / n, acum.triangulos / n, acum.pases / n, acum.copias / n, acum.copiasOmitidas / n, acum.formatosHechos / n, acum.formatosEvitados / n,
                     acum.mallasFijas / n, acum.mallasNuevas / n, acum.bytesSubidos / n / 1024, acum.sinPrograma / n, acum.directas / n, acum.unidos / n);
            const auto msEspera = [&](std::atomic<long long>& ns) { return double(ns.exchange(0)) * 1e-6 / n; };
            const double eTurno = msEspera(esperaTurno), eLeer = msEspera(esperaLeer), eComp = msEspera(esperaCompactar);
            registro("GX por cuadro: %.1f ms en su hilo y %.1f en el del juego | el juego espera al hilo %.1f, lee %.1f, recoloca %.1f | sin imagen %.1f | %u medidas de GPU, %u esperas fallidas",
                     (sGx - sGxJuego) / n, sGxJuego / n, eTurno, eLeer, eComp, msEspera(gxDescartado), nGpu, pintor().sinSoltar);
            u32 sl = 0, se = 0, sp = 0;
            pintor().shaders(sl, se, sp);
            registro("shaders: %u listos, %u en espera, %u preparados por adelantado | brillo de la pantalla %d de 255%s", sl, se, sp, luz,
                     negroAhora ? " (el juego pide pantalla negra)" : "");
            double sobra = 0;    // lo que durmió el hilo del juego por paso
            bool aTope = false;  // el bloque sirve para comparar turnos
            if (const u32 pasos = cuentaPasos.pasos.exchange(0)) {
                const u32 sal = cuentaPasos.saltos.exchange(0), dib = cuentaPasos.dibujados.exchange(0);
                const auto ms = [](std::atomic<long long>& ns) { return double(ns.exchange(0)) * 1e-6; };
                const double con = double(cuentaPasos.nsConLista.exchange(0)) * 1e-6, sin = double(cuentaPasos.nsSinLista.exchange(0)) * 1e-6;
                const double hud = ms(cuentaPasos.nsDibujo), esc = ms(cuentaPasos.nsEscena), vacia = ms(cuentaPasos.nsEscenaVacia), huesos = ms(cuentaPasos.nsHuesos);
                registro("pasos: %.1f/s de 30 (%.0f %% de velocidad) | salto %s, %u de %u imágenes | un paso: mover y apuntar %.1f ms, solo mover %.1f | p95 entre pasos %.0f",
                         pasos / dt, pasos / dt / .2997, saltoEncendido() ? "encendido" : "apagado", sal, pasos,
                         pasos > sal ? con / (pasos - sal) : 0., sal ? sin / sal : 0., cuentaPasos.p95Pasos());
                registro("lo demás del paso: escena %.1f ms (sin imagen %.1f), HUD %.1f, huesos %.1f, resto %.1f",
                         dib ? esc / dib : 0., sal ? vacia / sal : 0., dib ? hud / dib : 0., huesos / pasos,
                         (dt * 1000 - con - sin - hud - esc - vacia - huesos) / pasos);  // incluye el sonido
                const double son = ms(cuentaPasos.nsSonido), esp = ms(tuna_sonido::nsEspera);
                const u32 veces = cuentaPasos.sonidos.exchange(0), esperas = tuna_sonido::esperas.exchange(0);
                registro("sonido: %.1f ms por paso a mitad de paso, en %.1f veces | el juego esperó a la mezcla %.1f ms por paso (%.1f veces)", son / pasos, double(veces) / pasos, esp / pasos, double(esperas) / pasos);
                static u32 atrasoAntes = 0, colaAntes = 0;
                sobra = ms(cuentaPasos.nsParado) / pasos;
                const u32 at = cuentaPasos.porAtraso.load(), co = cuentaPasos.porCola.load();
                registro("salto: %u por atraso y %u por cola llena | al hilo del juego le sobran %.1f ms por paso (esperó en el %.0f %% de los pasos)",
                         at - atrasoAntes, co - colaAntes, sobra, cuentaPasos.conEspera.exchange(0) * 100. / pasos);
                atrasoAntes = at, colaAntes = co;
                aTope = pasos / dt > 27 && sobra < 6 && nuevos / dt < 29;
            }
            {
                static u32 antes[4] = {};
                const u32 va[4] = {cuentaPasos.sombras.load(), cuentaPasos.sombrasIguales.load(), cuentaPasos.luces.load(), cuentaPasos.lucesIguales.load()};
                if (va[0] + va[2] != antes[0] + antes[2])
                    registro("sombras: %u hechas y %u aprovechadas | mapas de luz: %u y %u", va[0] - antes[0], va[1] - antes[1], va[2] - antes[2], va[3] - antes[3]);
                memcpy(antes, va, sizeof va);
            }
            if (const u32 v = thpCuadros.exchange(0)) registro("video: %.1f cuadros/s, %.1f ms cada uno", v / dt, double(thpNs.exchange(0)) * 1e-6 / v);
            registro("%s", usoCpu(dt).c_str());
            // Cada cuántos refrescos de 60 Hz sale una imagen: con el freno de la pantalla se
            // amontonan en números enteros.
            {
                int r[6] = {};
                for (float l : lapsos) r[std::clamp(int(l / 16.667f + .5f), 1, 6) - 1]++;
                const double k = lapsos.empty() ? 1 : 100. / double(lapsos.size());
                const u32 veces = entrega.veces.exchange(0);
                const double msEntrega = double(entrega.ns.exchange(0)) * 1e-6 / (veces ? veces : 1);
                registro("dibujar: parado %.1f ms por imagen (antes de dibujar %.1f, reloj de la GPU %.1f, franja %.1f, copias %.1f, escena %.1f, HUD %.1f, final %.1f) | presenta %s (%.1f ms) | vsync %s | refrescos por imagen: 1 %.0f %%, 2 %.0f, 3 %.0f, 4 %.0f, 5 o más %.0f | %u imágenes tiradas",
                         sParado / n, sZona[0] / n, sZona[1] / n, sZona[2] / n, sZona[3] / n, sZona[4] / n, sZona[5] / n, sZona[6] / n, entrega.activa ? "otro hilo" : "el mismo hilo", entrega.activa ? msEntrega : sSwap / n, vsync ? "sí" : "no", r[0] * k, r[1] * k, r[2] * k, r[3] * k, (r[4] + r[5]) * k, cola.tiradas.exchange(0));
                registro("dibujar: parones de más de 1 ms: %.1f por imagen, %.1f ms | mientras, el hilo del driver trabajó %.1f ms | la GPU acabó la imagen anterior en el %.0f %% de ellos | alterna %s",
                         nParones / n, sParones / n, sDriver / n, nParonesGpu * 100 / std::max(1., nParones), opcion("BIZNAGA_ALTERNA", 1) ? "sí" : "no");
                for (double& z : sZona) z = 0;
                sParones = sDriver = nParones = nParonesGpu = 0;
                if (modoVsync == 2 && !entrega.activa) vsync = !vsync, SDL_GL_SetSwapInterval(vsync);
                if (modoEntrega == 2) {
                    if (entrega.activa) entrega.desactivar();
                    else entrega.activar(ventana, contexto, programaPantalla);
                }
            }
            registro("%s", esperaNucleo(dt).c_str());
            static Turnos turnos;
            if (const std::string t = turnos.informe(nuevos / dt, sParado / n, sobra, aTope); !t.empty()) registro("%s", t.c_str());
            registro("%s", usoMemoria().c_str());
            if (fallos.g) fallos.informe();
            perfilInforme(dt);
            banco.informe();
            luz = -1;
            tLog = t2, nuevos = vueltas = 0, sParado = sPinta = sSwap = sPeor = sGpu = sGx = sGxJuego = 0, nGpu = 0, acum = {}, grab0 = g;
            lapsos.clear();
        }
    }
}

// ------------------------------------------------------ freno del juego --
void port_tuna_prof_thread(const char* n) { pthread_setname_np(pthread_self(), n); }
void port_tuna_prof_report(double) {}
int port_tuna_renderer_lag(void) { return iniciada ? cola.pendientes() + dibujando.load() : 0; }
double port_tuna_renderer_free(void) {
    const double tarda = pintaTarda.load();
    if (!iniciada || tarda <= 0) return 0;
    const long long desde = pintaDesde.load();
    return (desde ? std::max(0., tarda - double(ahoraNs() - desde) * 1e-6) : 0) + tarda * cola.pendientes();
}
int port_tuna_sync_lag(void) {
    static const int n = std::max(1, opcion("TUNA_SYNC_LAG", 3));
    return n;
}
void port_tuna_note_wait(void) { esperas++; }
uint32_t port_tuna_renderer_waits(void) { return esperas.load(); }
}
