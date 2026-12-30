// La lectura de la pantalla del diagnóstico en un OpenGL ES de verdad (Mesa/EGL): colores,
// orientación, alineación, estado GL, vallas tardías, y el recorrido entero con el pintor.
//   EGL_PLATFORM=surfaceless prueba_glitch_gles [carpeta]
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <string>

#include "contexto.h"
#include "glitch.h"
#include "gxe.h"
using namespace prueba;

static int malos = 0;
#define OK(x, ...) do { if (!(x)) { malos++; printf("  FALLA línea %d: %s ", __LINE__, #x); printf(" " __VA_ARGS__); puts(""); } } while (0)

static bool contextoConPantalla(int w, int h) {
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(d, nullptr, nullptr)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint a[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
    EGLConfig c;
    EGLint n = 0;
    if (!eglChooseConfig(d, a, &c, 1, &n) || !n) return false;
    const EGLint v[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE}, p[] = {EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE};
    EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, v);
    EGLSurface s = eglCreatePbufferSurface(d, c, p);
    return x != EGL_NO_CONTEXT && s != EGL_NO_SURFACE && eglMakeCurrent(d, s, s, x);
}
static void borrar(int x, int y, int w, int h, float r, float g, float b) {  // origen abajo
    glEnable(GL_SCISSOR_TEST), glScissor(x, y, w, h), glClearColor(r, g, b, 1), glClear(GL_COLOR_BUFFER_BIT), glDisable(GL_SCISSOR_TEST);
}
static u16 en(const std::vector<u16>& p, int w, int x, int yArriba, int h) { return p[size_t(h - 1 - yArriba) * size_t(w) + size_t(x)]; }

static ConfigGlitch conf(const std::string& dir, int modo, int w = 320, int h = 240) {
    ConfigGlitch c;
    c.modo = modo, c.carpeta = dir, c.version = "prueba (ESCENA SINTÉTICA, no es el juego)", c.ancho = w, c.alto = h;
    return c;
}
static MetaCuadro meta(u64 i) {
    MetaCuadro m;
    m.t = double(i) / 15, m.nueva = true, m.gx = i;
    return m;
}

static void lectura(const std::string& dir) {
    for (int modo = 0; modo < 3; modo++) {
        const bool rgba = modo == 1;
        const int w = modo == 2 ? 160 : 320, h = modo == 2 ? 120 : 240;
        LectorPantalla l;
        OK(l.iniciar(w, h, rgba));
        printf("- lectura %dx%d %s%s\n", w, h, l.directo565() ? "RGB565 directa" : "RGBA8 convertida", rgba ? " (forzada)" : "");
        Glitch g(conf(dir + "/lectura", 1, w, h));
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        // Bandas negras arriba y abajo, rojo arriba a la izquierda, verde a la derecha, azul abajo.
        borrar(0, 0, 640, 480, 0, 0, 0);
        borrar(0, 240, 320, 228, 1, 0, 0), borrar(320, 240, 320, 228, 0, 1, 0), borrar(0, 12, 640, 228, 0, 0, 1);
        borrar(2, 464, 2, 2, 1, 1, 1);
        // Estado raro a propósito: hay que encontrarlo igual después.
        GLuint pbo, fb, rb;
        glGenBuffers(1, &pbo), glGenFramebuffers(1, &fb), glGenRenderbuffers(1, &rb);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo), glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fb), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
        glPixelStorei(GL_PACK_ALIGNMENT, 8), glPixelStorei(GL_PACK_ROW_LENGTH, 700), glPixelStorei(GL_PACK_SKIP_ROWS, 3), glPixelStorei(GL_PACK_SKIP_PIXELS, 5);
        glEnable(GL_SCISSOR_TEST), glScissor(7, 8, 9, 10);
        Muestra* s = g.presentar(meta(1));
        OK(l.pedir(s, 640, 480));
        glFinish();
        l.recoger(g);
        GLint v[9] = {};
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, v), glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, v + 1), glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, v + 2), glGetIntegerv(GL_RENDERBUFFER_BINDING, v + 3);
        glGetIntegerv(GL_PACK_ALIGNMENT, v + 4), glGetIntegerv(GL_PACK_ROW_LENGTH, v + 5), glGetIntegerv(GL_PACK_SKIP_ROWS, v + 6), glGetIntegerv(GL_PACK_SKIP_PIXELS, v + 7);
        OK(v[0] == GLint(fb) && v[1] == 0 && v[2] == GLint(pbo) && v[3] == GLint(rb) && v[4] == 8 && v[5] == 700 && v[6] == 3 && v[7] == 5 && glIsEnabled(GL_SCISSOR_TEST));
        glDisable(GL_SCISSOR_TEST), glPixelStorei(GL_PACK_ALIGNMENT, 4), glPixelStorei(GL_PACK_ROW_LENGTH, 0), glPixelStorei(GL_PACK_SKIP_ROWS, 0), glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0), glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteBuffers(1, &pbo), glDeleteFramebuffers(1, &fb), glDeleteRenderbuffers(1, &rb);
        OK(s->estado == Muestra::LISTA && s->px.size() == size_t(w * h));
        const int q = 320 / w;
        OK(en(s->px, w, 100 / q, 60 / q, h) == 0xF800 && en(s->px, w, 220 / q, 60 / q, h) == 0x07E0 && en(s->px, w, 100 / q, 180 / q, h) == 0x001F && en(s->px, w, 300 / q, 180 / q, h) == 0x001F);
        OK(en(s->px, w, 100 / q, 2 / q, h) == 0 && en(s->px, w, 100 / q, 238 / q, h) == 0);
        if (w == 320) OK(en(s->px, w, 1, 7, h) == 0xFFFF, "%04x", en(s->px, w, 1, 7, h));   // 2x2 -> 1 píxel, en su sitio
        int malas = 0;  // cada fila empieza donde debe: sin relleno ni desfase
        for (int y = 16; y < 110; y++) malas += en(s->px, w, 159 / q, y / q, h) != 0xF800 || en(s->px, w, 160 / q, y / q, h) != 0x07E0;
        OK(!malas, "%d filas", malas);
        OK(glGetError() == GL_NO_ERROR);
        g.cerrar(1);
        l.cerrar();
    }
}
static void vallas(const std::string& dir) {
    puts("- vallas tardías: no se espera, no se reutiliza un PBO y el orden se respeta");
    LectorPantalla l;
    Glitch g(conf(dir + "/vallas", 2));
    OK(l.iniciar(320, 240));
    int permiso = 0, llamadas = 0;
    bool falla = false;
    l.esperar = [&](void*, u64 ns) -> u32 {
        llamadas++;
        OK(ns == 0);
        if (falla) return GL_WAIT_FAILED;
        if (!permiso) return GL_TIMEOUT_EXPIRED;
        permiso--;
        glFinish();
        return GL_CONDITION_SATISFIED;
    };
    std::vector<Muestra*> s;
    int sin = 0;
    for (u64 i = 1; i <= 6; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        borrar(0, 0, 640, 480, float(i) / 8, 0, 0);
        s.push_back(g.presentar(meta(i)));
        l.recoger(g);
        if (!l.pedir(s.back(), 640, 480)) sin++, g.perdida(s.back(), "ocupadas");
    }
    OK(sin == 3 && l.enCurso() == 3 && s[0]->estado == Muestra::PENDIENTE);
    permiso = 1, l.recoger(g);
    OK(s[0]->estado == Muestra::LISTA && s[1]->estado == Muestra::PENDIENTE && l.enCurso() == 2);
    permiso = 2, l.recoger(g);
    for (int i = 0; i < 3; i++) OK(s[size_t(i)]->px[1000] >> 11 == u32((float(i + 1) / 8 * 255 + .5f)) >> 3, "%d", i);
    OK(s[3]->estado == Muestra::PERDIDA && s[5]->estado == Muestra::PERDIDA && g.cuenta.perdidas == 3);
    Muestra* f = g.presentar(meta(7));
    OK(l.pedir(f, 640, 480));
    falla = true, l.recoger(g), falla = false;
    OK(f->estado == Muestra::PERDIDA && l.enCurso() == 0);
    g.cerrar(1);
    l.cerrar();
}
// El camino de la consola: comandos GX, pintor, pantalla, lectura, detector y paquete. En
// el cuadro 100 un objeto cambia de material y su shader aún no está: falta un cuadro.
static void completo(const std::string& dir) {
    puts("- de los comandos GX al paquete, con un shader que llega un cuadro tarde");
    limpiar();
    Glitch g(conf(dir + "/shader_tarde", 2));
    LectorPantalla l;
    OK(l.iniciar(320, 240));
    Ejecucion e;
    pintor().ejecucion = &e;
    GLuint f;
    glGenFramebuffers(1, &f);
    u32 omitidos = 0;
    u64 pres = 0, malo = 0;
    for (int i = 1; i <= 112; i++) {
        base();
        persp(1, 1.4f, 1, 1000);
        bp(0x40, 1 | 3 << 1 | 1 << 4);
        for (int k = 0; k < 24; k++) {
            const float a = float(i) * .01f + float(k) * .26f;
            matriz(0, {1, 0, 0, 7 * cosf(a), 0, 1, 0, 4 * sinf(a), 0, 0, 1, -16});
            quad(-1, 1, 2, -2, u32(60 + k * 6) << 24 | 0x8060FF, 0);
        }
        matriz(0, {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -14});
        if (i >= 100) bp(0xC0, tevC({15, 15, 15, 10, 0, 0, 1, 1})), bp(0xC1, tevA({7, 7, 7, 5}));  // el doble de claro
        quad(-2, 2, 4, -4, i >= 100 ? 0x405020FF : 0x80A040FF, 0);
        bp(0xC0, tevC({15, 15, 15, 10}));
        bp(0x40, 0), identidad(0), orto(640, 456);
        quad(20, 20, 200, 12, 0xFFC040FF);
        copiaXfb();
        tuna_gx_flush();
        while (auto c = cola.tomar()) {
            revisarMallas(*c);
            pintor().pintar(c);
            const Pantalla& p = pintor().pantalla();
            glBindFramebuffer(GL_READ_FRAMEBUFFER, f), glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, p.tex, 0);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glBlitFramebuffer(0, 0, 640, 456, 0, 480, 640, 0, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            MetaCuadro m = meta(c->numero);
            m.t = double(++pres) / 15;
            m.cuenta = pintor().cuenta;
            if (i == 100) malo = pres;
            omitidos += m.cuenta.sinPrograma;
            Muestra* s = g.presentar(m);
            trazar(*c, e, s->traza);
            OK(s->traza.total == c->ops.size() && s->traza.op.size() == c->ops.size());
            l.recoger(g);
            if (!l.pedir(s, 640, 480)) {
                glFinish(), l.recoger(g);
                OK(l.pedir(s, 640, 480));
            }
        }
        if (i < 3 || i == 100) usleep(400000);  // que el otro hilo termine de compilar
    }
    glFinish(), l.recoger(g);
    g.cerrar(5);
    pintor().ejecucion = nullptr;
    printf("    %u dibujos sin shader en el cuadro %llu; detectados %llu, guardados %llu\n", omitidos, static_cast<unsigned long long>(malo), static_cast<unsigned long long>(g.cuenta.detectados), static_cast<unsigned long long>(g.cuenta.escritos));
    OK(g.cuenta.detectados == 1 && g.cuenta.escritos == 1);
    std::string t, d;
    for (auto [r, s] : {std::pair{"/incidente.txt", &t}, {"/dibujos.csv", &d}})
        if (FILE* q = fopen((g.ultimaRuta() + r).c_str(), "rb")) {
            char b[4096];
            for (size_t n; (n = fread(b, 1, sizeof b, q)) > 0;) s->append(b, n);
            fclose(q);
        }
    char b[64];
    snprintf(b, sizeof b, "Presentación %llu, ", static_cast<unsigned long long>(malo));
    OK(t.find(b) != std::string::npos && t.find("dibujos saltados porque su shader aún se compilaba: 1, en la región 1") != std::string::npos);
    OK(d.find("OMITIDO: shader sin compilar,NUEVA") != std::string::npos);
    OK(glGetError() == GL_NO_ERROR);
    glDeleteFramebuffers(1, &f);
    l.cerrar();
}
int main(int n, char** a) {
    if (!contextoConPantalla(640, 480)) return puts("sin EGL con pantalla: no se puede probar aquí"), 77;
    char t[] = "/tmp/biznaga-glitch-gles-XXXXXX";
    const std::string dir = n > 1 ? a[1] : mkdtemp(t);
    mkdir(dir.c_str(), 0755);
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0), tuna_gx_init();
    if (!pintor().iniciar("")) return puts("el pintor no arrancó"), 1;
    lectura(dir), vallas(dir), completo(dir);
    pintor().cerrar();
    if (n < 2 && system(("rm -rf '" + dir + "'").c_str())) {}
    puts(malos ? "HAY FALLOS" : "TODO BIEN");
    return malos != 0;
}
