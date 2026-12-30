// Diagnóstico de fallos de un cuadro, sin OpenGL ni datos del juego: el historial, el
// detector, los incidentes y los paquetes de verdad con escenas inventadas.
//   prueba_glitch [carpeta]     con carpeta, deja ahí los paquetes (ejemplo sintético)
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <string>

#include "clics.h"
#include "glitch.h"
using namespace bz;

namespace {
constexpr int W = 320, H = 240;
int malos = 0;
#define OK(x, ...) do { if (!(x)) { malos++; printf("  FALLA línea %d: %s ", __LINE__, #x); printf(" " __VA_ARGS__); puts(""); } } while (0)
std::string raiz;
bool conservar = false;

u16 rgb(int r, int g, int b) {
    auto c = [](int v) { return std::clamp(v, 0, 255); };
    return u16((c(r) >> 3) << 11 | (c(g) >> 2) << 5 | c(b) >> 3);
}
u32 mezcla(u32 x) { x ^= x >> 16, x *= 0x7feb352du, x ^= x >> 15, x *= 0x846ca68bu; return x ^ x >> 16; }
// Ruido suave: una textura como la de un suelo o una pared.
float ruido(float x, float y, u32 s) {
    const int ix = int(floorf(x)), iy = int(floorf(y));
    const float fx = x - float(ix), fy = y - float(iy);
    auto v = [&](int a, int b) { return float(mezcla(u32(a) * 73856093u ^ u32(b) * 19349663u ^ s) & 255) / 255.f; };
    auto l = [](float a, float b, float t) { return a + (b - a) * (t * t * (3 - 2 * t)); };
    return l(l(v(ix, iy), v(ix + 1, iy), fx), l(v(ix, iy + 1), v(ix + 1, iy + 1), fx), fy);
}
struct Escena {
    float camX = 0, camY = 0;   // paneo
    float brillo = 1;
    int lugar = 0;              // otra escena
    int objX = -1000, objY = 120, objT = 18;  // un objeto con textura propia
    bool objeto = true;         // la malla del centro
    int grano = 0;
};
// Fila 0 abajo, como glReadPixels.
void pintar(const Escena& e, std::vector<u16>& p) {
    p.resize(size_t(W) * H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const float wx = float(x) + e.camX, wy = float(y) + e.camY;
            const float n = ruido(wx / 23, wy / 19, u32(e.lugar)) * .7f + ruido(wx / 5, wy / 5, 9u + u32(e.lugar)) * .3f;
            float r = 60 + 110 * n, g = 80 + 100 * n, b = e.lugar ? 170 - 90 * n : 50 + 60 * n;
            if (e.objeto && abs(x - 160) < 26 && abs(y - 110) < 40) r = 190 - float((x + y) % 9) * 6, g = 60, b = 50 + float(y % 13) * 5;
            if (abs(x - e.objX) < e.objT && abs(y - e.objY) < e.objT) {
                const bool q = ((x - e.objX + 64) / 5 + (y - e.objY + 64) / 5) & 1;
                r = q ? 240 : 20, g = q ? 220 : 30, b = q ? 60 : 120;
            }
            if (y > H - 22 && x < 90) r = 230, g = 40, b = 60;  // corazones
            if (e.grano) {
                const int q = int(mezcla(u32(x * 7919 + y * 104729 + e.grano * 31337)) % 7) - 3;
                r += float(q), g += float(q), b += float(q);
            }
            p[size_t(y) * W + size_t(x)] = rgb(int(r * e.brillo), int(g * e.brillo), int(b * e.brillo));
        }
}
void parche(std::vector<u16>& p, int x0, int y0, int w, int h, u16 c) {  // origen arriba
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++) p[size_t(H - 1 - y) * W + size_t(x)] = c;
}
std::vector<u16> leerBmp(const std::string& r) {
    std::vector<u16> v;
    FILE* f = fopen(r.c_str(), "rb");
    if (!f) return v;
    u8 c[66];
    if (fread(c, 1, 66, f) == 66 && c[28] == 16) v.resize(size_t(W) * H), v.resize(fread(v.data(), 2, v.size(), f));
    fclose(f);
    return v;
}
std::string leerTexto(const std::string& r) {
    std::string s;
    if (FILE* f = fopen(r.c_str(), "rb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
        fclose(f);
    }
    return s;
}
std::vector<std::string> lista(const std::string& r) {
    std::vector<std::string> v;
    if (DIR* d = opendir(r.c_str())) {
        while (dirent* e = readdir(d))
            if (e->d_name[0] != '.') v.push_back(e->d_name);
        closedir(d);
    }
    std::sort(v.begin(), v.end());
    return v;
}
bool existe(const std::string& r) { return !access(r.c_str(), F_OK); }

// Un juego de mentira: cada presentación tiene su imagen y se entrega cuando toca.
struct Juego {
    std::string dir;
    ConfigGlitch c;
    std::unique_ptr<Glitch> g;
    std::vector<std::vector<u16>> imagen{1};  // por presentación, desde 1
    std::deque<Muestra*> enCurso;             // lecturas pendientes
    size_t retraso = 0;                       // cuántas tarda una lectura
    double t = 100;
    double paso = 1 / 15.;
    explicit Juego(const char* nombre, int modo, int maximo = 5) {
        dir = raiz + "/" + nombre;
        c.modo = modo, c.maximo = maximo, c.carpeta = dir, c.version = "prueba (ESCENA SINTÉTICA, no es el juego)";
        c.region = "ninguno";
    }
    void empezar() { g = std::make_unique<Glitch>(c); }
    u64 n() { return g->presentadas(); }
    Traza traza(int malla) {
        // Tres dibujos de fondo, la malla del centro (o no) y el HUD, para ver las trazas.
        Traza x;
        auto op = [&](u32 shader, u32 geo, int x0, int y0, int x1, int y1, u8 bits, u8 suerte) {
            TrazaOp o;
            o.orden = u16(x.op.size()), o.shader = shader, o.geo = geo, o.tex = shader * 3, o.mtx = 5, o.tri = 40, o.bits = bits, o.suerte = suerte;
            o.r[0] = s16(x0), o.r[1] = s16(y0), o.r[2] = s16(x1), o.r[3] = s16(y1);
            x.op.push_back(o);
        };
        op(0xA1, 1, 0, 0, 640, 456, 4, SU_HECHO), op(0xA2, 2, 0, 200, 640, 456, 4, SU_HECHO);
        op(0xB7, 3, 268, 171, 372, 323, 4, malla ? SU_HECHO : SU_SIN_SHADER);
        op(0xC0, 4, 0, 0, 180, 42, 2, SU_HECHO);
        x.total = u32(x.op.size());
        return x;
    }
    void entregarUna() {
        Muestra* s = enCurso.front();
        enCurso.pop_front();
        s->px = imagen[s->pres];
        g->lista(s), g->soltar(s);
    }
    Muestra* mostrar(const std::vector<u16>& p, bool nueva = true, int malla = 1, bool perder = false) {
        MetaCuadro m;
        m.t = t += paso;
        m.nueva = nueva, m.gx = 5000 + n() + 1;
        m.cuenta.dibujos = malla ? 4 : 3, m.cuenta.sinPrograma = !malla, m.cuenta.triangulos = 160;
        imagen.push_back(p);
        Muestra* s = g->presentar(m);
        if (!s) return nullptr;
        s->traza = traza(malla);
        if (perder) g->perdida(s, "prueba");
        else g->usar(s), enCurso.push_back(s);
        while (enCurso.size() > retraso) entregarUna();
        return s;
    }
    void escribir() {
        for (int i = 0; i < 4000 && !g->ocioso(); i++) usleep(2000);
    }
    std::vector<std::string> paquetes() { return lista(dir); }
    std::string paquete(size_t i = 0) {
        auto v = paquetes();
        return i < v.size() ? dir + "/" + v[i] : "";
    }
};
bool tieneImagen(const std::string& paq, u64 pres, const std::vector<u16>& px) {
    char q[32];
    snprintf(q, sizeof q, "_p%06llu", static_cast<unsigned long long>(pres));
    for (auto& f : lista(paq + "/cuadros"))
        if (f.find(q) != std::string::npos) return leerBmp(paq + "/cuadros/" + f) == px;
    return false;
}
bool nombreCon(const std::string& paq, const char* a) {
    for (auto& f : lista(paq + "/cuadros"))
        if (f.find(a) != std::string::npos) return true;
    return false;
}
void titulo(const char* t) { printf("- %s\n", t); }

enum Defecto { PARCHE, HUECO, DESTELLO };
std::vector<u16> cuadro(int i, Defecto d, bool roto) {
    Escena e;
    e.grano = 1 + i, e.camX = 3 * sinf(float(i) * .05f);  // una cámara que respira
    if (roto && d == HUECO) e.objeto = false;
    if (roto && d == DESTELLO) e.brillo = 1.9f;
    std::vector<u16> p;
    pintar(e, p);
    if (roto && d == PARCHE) parche(p, 208, 64, 48, 40, rgb(255, 0, 255));
    return p;
}

void defectos() {
    const char* nombre[3] = {"parche", "malla_ausente", "destello"};
    for (int d = 0; d < 3; d++) {
        titulo(d == 0 ? "cuadro 100 con un parche de color" : d == 1 ? "cuadro 100 sin una malla" : "cuadro 100 con un destello global");
        for (size_t retraso : {size_t(0), size_t(3)}) {
            Juego j((std::string(nombre[d]) + (retraso ? "_lecturas_tarde" : "")).c_str(), 2);
            j.retraso = retraso;
            j.empezar();
            for (int i = 1; i <= 115; i++) j.mostrar(cuadro(i, Defecto(d), i == 100), true, !(d == HUECO && i == 100));
            j.escribir();
            OK(j.g->cuenta.detectados == 1, "(%llu)", static_cast<unsigned long long>(j.g->cuenta.detectados));
            OK(j.paquetes().size() == 1);
            const std::string p = j.paquete();
            for (u64 k : {99, 100, 101}) OK(tieneImagen(p, k, j.imagen[k]), "imagen %d", int(k));
            OK(nombreCon(p, "p000100_SOSPECHOSA"));
            OK(lista(p + "/cuadros").size() == 35);          // 71 a 105
            OK(tieneImagen(p, 71, j.imagen[71]) && tieneImagen(p, 105, j.imagen[105]));
            const std::string t = leerTexto(p + "/incidente.txt");
            OK(t.find("Presentación 100, cuadro GX 5100\n") != std::string::npos);
            OK((t.find("destello de pantalla completa") != std::string::npos) == (d == DESTELLO));
            OK(!existe(p + "/INCOMPLETO.txt") && existe(p + "/comparacion.bmp") && existe(p + "/diferencias.bmp") && existe(p + "/dibujos.csv") && existe(p + "/cuadros.csv"));
            if (d == PARCHE) OK(t.find("Región: (208,64)-(256,112)") != std::string::npos);
            if (d == HUECO) {
                OK(t.find("dibujos saltados porque su shader aún se compilaba: 1, en la región 1") != std::string::npos);
                OK(leerTexto(p + "/dibujos.csv").find("SOSPECHOSA,100,5100,2,dibujo 3D,si,OMITIDO: shader sin compilar,distinta suerte") != std::string::npos);
            }
        }
    }
}
void manual() {
    titulo("marca manual en el 112 por el defecto del 100");
    for (int modo : {1, 2}) {
        Juego j(modo == 1 ? "marca_manual" : "marca_y_detector", modo);
        j.retraso = 2;
        j.empezar();
        for (int i = 1; i <= 130; i++) {
            j.mostrar(cuadro(i, PARCHE, i == 100));
            if (i == 112) {
                const int a = j.g->marcar(j.t);
                OK(a > 0);
                j.g->confirmar(a);
            }
        }
        j.escribir();
        OK(j.paquetes().size() == size_t(modo));
        const std::string p = j.paquete(size_t(modo - 1)), t = leerTexto(p + "/incidente.txt");
        OK(lista(p + "/cuadros").size() == 35);
        OK(tieneImagen(p, 83, j.imagen[83]) && tieneImagen(p, 117, j.imagen[117]) && !nombreCon(p, "p000082") && !nombreCon(p, "p000118"));
        OK(nombreCon(p, "p000100_SOSPECHOSA") && nombreCon(p, "p000112_MARCA"));
        OK(t.find("marca manual en la presentación 112") != std::string::npos && t.find("Presentación 100,") != std::string::npos && t.find("PROVISIONAL") == std::string::npos);
        OK(t.find("AUSENTES") == std::string::npos);
    }
    titulo("marca y detector a la vez: un solo incidente con las dos razones");
    {
        Juego j("coinciden", 2);
        j.retraso = 1;
        j.empezar();
        for (int i = 1; i <= 120; i++) {
            j.mostrar(cuadro(i, PARCHE, i == 100));
            if (i == 103) j.g->confirmar(j.g->marcar(j.t));
        }
        j.escribir();
        OK(j.paquetes().size() == 1);
        const std::string t = leerTexto(j.paquete() + "/incidente.txt");
        OK(t.find("Motivo: detector automático + marca manual en la presentación 103") != std::string::npos);
        OK(nombreCon(j.paquete(), "p000108") && nombreCon(j.paquete(), "p000071"));
    }
    titulo("marca sin defecto: selección provisional y todo el historial");
    {
        Juego j("sin_defecto", 1);
        j.empezar();
        for (int i = 1; i <= 60; i++) {
            j.mostrar(cuadro(i, PARCHE, false));
            if (i == 50) j.g->confirmar(j.g->marcar(j.t));
        }
        j.escribir();
        const std::string t = leerTexto(j.paquete() + "/incidente.txt");
        OK(t.find("SELECCIÓN PROVISIONAL") != std::string::npos && lista(j.paquete() + "/cuadros").size() == 35 && existe(j.paquete() + "/dibujos_todos.csv"));
    }
}
void tranquilos() {
    titulo("sin alertas en escenas correctas");
    struct Caso { const char* n; void (*f)(int, Escena&); } casos[] = {
        {"imagen fija", [](int, Escena&) {}},
        {"imagen fija con grano", [](int i, Escena& e) { e.grano = i + 1; }},
        {"paneo uniforme lento", [](int i, Escena& e) { e.camX = float(i) * 2.5f; }},
        {"paneo uniforme rápido", [](int i, Escena& e) { e.camX = float(i) * 14, e.camY = float(i) * 3; }},
        {"cámara que vibra al andar", [](int i, Escena& e) { e.camX = float(i) * 3, e.camY = 3 * sinf(float(i) * .9f); }},
        {"fundido a negro y vuelta", [](int i, Escena& e) { e.brillo = fabsf(1 - float(i % 40) / 20); }},
        {"cambio de escena", [](int i, Escena& e) { e.lugar = i / 30, e.camX = float(i); }},
        {"cambio de escena por negro", [](int i, Escena& e) { e.lugar = i / 30, e.brillo = i % 30 < 5 ? 0.f : 1.f; }},
        {"objeto con textura que cruza rápido", [](int i, Escena& e) { e.objX = i * 37 % 420 - 40; }},
        {"objeto que aparece y se queda", [](int i, Escena& e) { e.objX = i > 40 ? 240 : -1000; }},
    };
    for (auto& c : casos) {
        Juego j((std::string("tranquilo_") + std::to_string(&c - casos)).c_str(), 2);
        j.empezar();
        for (int i = 0; i < 120; i++) {
            Escena e;
            c.f(i, e);
            std::vector<u16> p;
            pintar(e, p);
            j.mostrar(p);
        }
        printf("    %-38s candidatos %llu, en movimiento %llu\n", c.n, static_cast<unsigned long long>(j.g->cuenta.detectados), static_cast<unsigned long long>(j.g->cuenta.moviles));
        // Un objeto que solo asoma por el borde en un cuadro no se distingue de un fallo.
        OK(j.g->cuenta.detectados <= (strstr(c.n, "cruza") ? 2u : 0u), "%s", c.n);
    }
}
void barreras() {
    titulo("no se compara a través de huecos, repintados ni pantallas negras pedidas");
    auto p = [](int i, bool r) { return cuadro(i, PARCHE, r); };
    for (int caso = 0; caso < 6; caso++) {
        Juego j(("barrera_" + std::to_string(caso)).c_str(), 2);
        j.empezar();
        for (int i = 1; i <= 60; i++) {
            const bool aqui = i == 41;  // justo después del defecto del 40
            Muestra* s = j.mostrar(p(i, i == 40), true, 1, caso == 0 && aqui);
            (void)s;
            if (caso == 1 && i == 40)  // la misma imagen presentada dos veces no es un hueco
                j.mostrar(j.imagen.back(), false);
        }
        OK(j.g->cuenta.detectados == (caso == 0 ? 0u : 1u), "caso %d", caso);
        if (caso == 1) {
            j.escribir();
            OK(nombreCon(j.paquete(), "p000040_SOSPECHOSA"));
            const std::string t = leerTexto(j.paquete() + "/cuadros.csv");
            OK(t.find(",42,") != std::string::npos);
        }
        if (caso > 1) break;
    }
    for (int q = 0; q < 4; q++) {
        Juego j(("marcado_" + std::to_string(q)).c_str(), 2);
        j.empezar();
        for (int i = 1; i <= 60; i++) {
            MetaCuadro m;
            m.t = j.t += j.paso, m.nueva = true, m.gx = u64(i);
            if (i == 40) m.intervenida = q == 0, m.negra = q == 1, m.sonda = q == 2 ? 1 : -1, m.video = q == 3;
            j.imagen.push_back(p(i, i == 40));
            Muestra* s = j.g->presentar(m);
            s->px = j.imagen.back();
            j.g->lista(s);
        }
        OK(j.g->cuenta.detectados == 0, "marca %d", q);
    }
}
void apuros() {
    titulo("límite por sesión, pausa de 3 s y sitio para la marca manual");
    {
        Juego j("tope", 2, 2);
        j.empezar();
        int marcado = 0;
        for (int i = 1; i <= 460; i++) {
            j.mostrar(cuadro(i, PARCHE, i % 20 == 0));
            if (i % 60 == 0) j.escribir();
            if (i == 440) marcado = j.g->marcar(j.t), j.g->confirmar(marcado);
        }
        j.escribir();
        OK(j.paquetes().size() == 3, "(%zu)", j.paquetes().size());
        OK(marcado > 0 && j.g->cuenta.porTope > 5 && j.g->cuenta.enPausa > 0);
    }
    titulo("anillo de lectura lleno: se pierde la muestra y el resto sigue en orden");
    {
        Juego j("perdidas", 2);
        j.retraso = 3;
        j.empezar();
        for (int i = 1; i <= 115; i++) j.mostrar(cuadro(i, PARCHE, i == 100), true, 1, i >= 88 && i <= 90);
        j.escribir();
        const std::string p = j.paquete(), t = leerTexto(p + "/incidente.txt");
        OK(nombreCon(p, "p000100_SOSPECHOSA") && lista(p + "/cuadros").size() == 32 && !nombreCon(p, "p000089"));
        OK(t.find("Sin imagen: 3 muestras") != std::string::npos);
        for (u64 k : {87, 91, 99, 100, 101}) OK(tieneImagen(p, k, j.imagen[k]), "imagen %d", int(k));
    }
    titulo("tarjeta lenta: el juego no espera, nada se pisa y lo que no cabe se cuenta");
    {
        Juego j("lenta", 2, 50);
        j.c.pausa = 0;
        j.c.alEscribir = [] { usleep(20000); };
        j.empezar();
        double peor = 0;
        int asas = 0;
        const long long t0 = ahoraNs();
        for (int i = 1; i <= 400; i++) {
            const std::vector<u16> q = cuadro(i, PARCHE, i % 37 == 0);
            const long long a = ahoraNs();
            j.mostrar(q);
            if (i % 90 == 0) asas += j.g->marcar(j.t) > 0;
            peor = std::max(peor, double(ahoraNs() - a) * 1e-6);
            for (int k = 1; k <= 3; k++) j.g->confirmar(asas ? i / 90 * 0 + k : 0);
        }
        const double total = double(ahoraNs() - t0) * 1e-9;
        for (int k = 1; k < 20; k++) j.g->confirmar(k);
        j.escribir();
        printf("    400 cuadros en %.1f s, el peor %.1f ms; guardados %zu, por cola %llu, sin sitio %llu, RAM %.1f MiB\n", total, peor, j.paquetes().size(), static_cast<unsigned long long>(j.g->cuenta.porCola),
               static_cast<unsigned long long>(j.g->cuenta.sinSitio), double(j.g->bytes()) / 1048576);
        OK(j.g->cuenta.porCola > 0 && j.g->bytes() <= (15u << 20));
        // Ningún paquete mezcla números ni imágenes.
        for (size_t k = 0; k < j.paquetes().size(); k++)
            for (auto& f : lista(j.paquete(k) + "/cuadros")) {
                const u64 n = strtoull(f.c_str() + f.find("_p") + 2, nullptr, 10);
                OK(leerBmp(j.paquete(k) + "/cuadros/" + f) == j.imagen[n], "%s", f.c_str());
            }
    }
    titulo("dos marcas seguidas, y una marca que resulta ser L3 + R3");
    {
        Juego j("dos_marcas", 1);
        j.empezar();
        int a = 0;
        for (int i = 1; i <= 140; i++) {
            j.mostrar(cuadro(i, PARCHE, i == 58));
            if (i == 60 || i == 63) j.g->confirmar(j.g->marcar(j.t));
            if (i == 120) a = j.g->marcar(j.t);
            if (i == 121) j.g->retirar(a);
        }
        j.escribir();
        OK(j.paquetes().size() == 1, "(%zu)", j.paquetes().size());
        const std::string t = leerTexto(j.paquete() + "/incidente.txt");
        OK(t.find("presentación 60 ") != std::string::npos && t.find("presentación 63 ") != std::string::npos && nombreCon(j.paquete(), "p000068") && nombreCon(j.paquete(), "p000031"));
    }
    titulo("marca sostenida: el historial es el de cuando se pulsó");
    {
        Juego j("sostenida", 1);
        j.empezar();
        int a = 0;
        for (int i = 1; i <= 120; i++) {
            j.mostrar(cuadro(i, PARCHE, false));
            if (i == 50) a = j.g->marcar(j.t);
            if (i == 110) j.g->confirmar(a);
        }
        j.escribir();
        OK(tieneImagen(j.paquete(), 21, j.imagen[21]) && tieneImagen(j.paquete(), 55, j.imagen[55]) && lista(j.paquete() + "/cuadros").size() == 35);
    }
    titulo("poco espacio, principio de la partida y salida a mitad");
    {
        Juego j("sin_espacio", 1);
        j.c.libre = [](const char*) { return u64(1) << 20; };
        j.empezar();
        for (int i = 1; i <= 60; i++) {
            j.mostrar(cuadro(i, PARCHE, false));
            if (i == 40) j.g->confirmar(j.g->marcar(j.t));
        }
        j.escribir();
        OK(j.paquetes().empty());
        j.g->cerrar(2);
        OK(j.g->cuenta.fallidos == 1 && j.g->cuenta.escritos == 0);
    }
    {
        Juego j("al_empezar_y_salir", 1);
        j.retraso = 2;
        j.empezar();
        for (int i = 1; i <= 10; i++) j.mostrar(cuadro(i, PARCHE, i == 6));
        j.g->marcar(j.t);  // sin confirmar: se sale con R3 pulsado
        j.mostrar(cuadro(11, PARCHE, false));
        j.g->cerrar(4);
        const std::string t = leerTexto(j.paquete() + "/incidente.txt");
        OK(t.find("Guardadas: 11 (1 a 11)") != std::string::npos && t.find("AUSENTES: 12-15 (el juego se cerró") != std::string::npos && nombreCon(j.paquete(), "p000006_SOSPECHOSA"));
        OK(leerTexto(j.paquete() + "/cuadros.csv").find("sin terminar al salir") != std::string::npos);
        while (!j.enCurso.empty()) j.g->soltar(j.enCurso.front()), j.enCurso.pop_front();
    }
    {
        Juego j("salida_lenta", 1);
        j.c.alEscribir = [] { usleep(120000); };
        j.empezar();
        for (int i = 1; i <= 60; i++) {
            j.mostrar(cuadro(i, PARCHE, false));
            if (i == 40) j.g->confirmar(j.g->marcar(j.t));
        }
        const long long a = ahoraNs();
        j.g->cerrar(.4);
        const double s = double(ahoraNs() - a) * 1e-9;
        OK(s < 1.2, "(%.2f s)", s);
        OK(existe(j.paquete() + "/INCOMPLETO.txt"));
    }
}
void clics() {
    titulo("R3 marca, L3 + R3 no, en los dos órdenes y con los dos esquemas");
    auto usa = [](bool ventana, bool marcas, std::vector<std::array<int, 3>> v) {  // {ms, 0 L3 / 1 R3, baja}
        Clics c;
        c.ventana = ventana, c.marcas = marcas;
        int marca = 0, firme = 0, quita = 0, salto = 0;
        size_t k = 0;
        for (u32 t = 0; t < 2500; t++) {
            while (k < v.size() && u32(v[k][0]) == t) {
                const int q = c.boton(!v[k][1], v[k][2], 1000 + t);
                marca += !!(q & Clics::MARCA), quita += !!(q & Clics::CANCELA), salto += !!(q & Clics::SALTO), k++;
            }
            firme += !!(c.reloj(1000 + t) & Clics::CONFIRMA);
        }
        return std::array<int, 4>{marca, firme, quita, salto};
    };
    using R = std::array<int, 4>;
    for (bool v : {true, false}) {
        OK((usa(v, true, {{10, 1, 1}, {60, 1, 0}}) == R{1, 1, 0, 0}));                                  // R3 solo
        OK((usa(v, true, {{10, 1, 1}, {900, 1, 0}}) == R{1, 1, 0, 0}));                                 // R3 sostenido
        OK((usa(v, true, {{10, 1, 1}, {70, 0, 1}, {300, 1, 0}, {310, 0, 0}}) == R{1, 0, 1, 1}));        // R3 y luego L3
        OK((usa(v, true, {{10, 0, 1}, {70, 1, 1}, {300, 1, 0}, {310, 0, 0}}) == R{0, 0, 0, 1}));        // L3 y luego R3
        OK((usa(v, false, {{10, 1, 1}, {60, 1, 0}, {500, 0, 1}, {520, 1, 1}}) == R{0, 0, 0, 1}));       // apagado: solo el salto
        OK((usa(v, true, {{10, 1, 1}, {40, 1, 0}, {400, 1, 1}, {440, 1, 0}}) == R{2, 2, 0, 0}));        // dos marcas
    }
    OK((usa(true, true, {{10, 0, 1}, {600, 1, 1}, {650, 1, 0}, {900, 0, 0}}) == R{1, 1, 0, 0}));   // alforja abierta y R3: marca
    OK((usa(false, true, {{10, 1, 1}, {600, 0, 1}, {650, 1, 0}, {900, 0, 0}}) == R{1, 0, 1, 1}));  // clásico: sin ventana
}
void noFinitos() {
    titulo("trazas: huellas estables, valores no finitos y listas truncadas");
    auto crear = [](float raro, float x) {
        auto c = std::make_unique<Cuadro>();
        c->claves.resize(1);
        c->ubo.resize(4096), c->vtx.resize(16 * 4);
        float g[16] = {1, 0, 0, x, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, v[16] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0, 1, 1, raro, 0};
        memcpy(c->ubo.data(), g, sizeof g), memcpy(c->vtx.data(), v, sizeof v);
        Dibujo d;
        d.pix = 1024, d.vtxCuenta = 4, d.idxCuenta = 6, d.toca = {10, 20, 30, 40};
        for (int i = 0; i < 1300; i++) c->ops.push_back({Op::DIBUJO, u32(c->dibujos.size())}), c->dibujos.push_back(d);
        return c;
    };
    Ejecucion e;
    Traza a, b, m, q;
    auto c = crear(1, 0);
    e.empezar(c->dibujos.size(), 0);
    trazar(*c, e, a), trazar(*crear(1, 0), e, b), trazar(*crear(1, 5), e, m), trazar(*crear(NAN, INFINITY), e, q);
    OK(a.op.size() == Traza::kMax && a.total == 1300 && !a.malos);
    OK(!memcmp(&a.op[7], &b.op[7], sizeof(TrazaOp)) && a.op[7].mtx != m.op[7].mtx && a.op[7].geo == m.op[7].geo);
    OK(q.malos > 8 && (q.op[0].bits & 16) && q.malo[0].campo == 8 && q.malo[0].indice == 3 && q.malo[1].campo == 0 && q.malo[1].indice == 3);
}
}  // namespace

int main(int n, char** a) {
    conservar = n > 1;
    char t[] = "/tmp/biznaga-glitch-XXXXXX";
    raiz = conservar ? a[1] : mkdtemp(t);
    mkdir(raiz.c_str(), 0755);
    defectos(), manual(), tranquilos(), barreras(), apuros(), clics(), noFinitos();
    if (!conservar && system(("rm -rf '" + raiz + "'").c_str())) {}
    puts(malos ? "HAY FALLOS" : "TODO BIEN");
    return malos != 0;
}
