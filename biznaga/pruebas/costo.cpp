// Costo por píxel y forma del cuadro, sobre Mesa. Las cifras absolutas no son
// las de la Mali; sirven para comparar dos versiones en la misma máquina.
#include <algorithm>
#include <stdlib.h>

#include "contexto.h"
#include "gxe.h"
#ifdef CON_ANTERIOR
#include "gl_shadergen.h"
#endif
using namespace prueba;

static double ms(long long a) { return double(ahoraNs() - a) * 1e-6; }
static GLuint prog(const std::string& v, const std::string& f) {
    GLuint p = glCreateProgram();
    for (auto [t, s] : {std::pair<GLenum, const std::string*>{GL_VERTEX_SHADER, &v}, {GL_FRAGMENT_SHADER, &f}}) {
        GLuint x = glCreateShader(t);
        const char* c = s->c_str();
        glShaderSource(x, 1, &c, nullptr), glCompileShader(x);
        GLint ok;
        glGetShaderiv(x, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char b[4096];
            glGetShaderInfoLog(x, 4096, nullptr, b);
            puts(b);
            exit(1);
        }
        glAttachShader(p, x);
    }
    glLinkProgram(p);
    return p;
}

// Materiales con la forma de los de nw4r: n etapas, luz y textura.
static void material(int n) {
    base();
    uvSi();
    bp(0x00, 1 | 1 << 4 | u32(n - 1) << 10);
    static const TevC c[4] = {{15, 8, 10, 15}, {0, 14, 8, 15}, {2, 4, 0, 15}, {15, 0, 6, 0}};
    static const TevC a[4] = {{7, 4, 5, 7}, {7, 0, 6, 7}, {0, 1, 4, 7}, {7, 7, 7, 0}};
    for (int s = 0; s < n; s++) {
        bp(0xC0 + 2 * u32(s), tevC(c[s & 3])), bp(0xC1 + 2 * u32(s), tevA(a[s & 3]));
        bp(0x28 + u32(s) / 2, 0x40 | 0x40 << 12);
    }
    for (int i = 0; i < 4; i++) regTev(i, 40 * i, 200, 90, 255), regTev(i, 200, 30 * i, 120, 128, true);
    bp(0xF6, 4 | 12 << 4 | 28 << 9 | 13 << 14 | 29 << 19), bp(0xF7, 14 | 14 << 4 | 30 << 9 | 15 << 14 | 31 << 19);
    tuna_gx_flush();
}

static void shaders() {
#ifdef CON_ANTERIOR
    GLuint col, fb, tx, vao;
    glGenTextures(1, &col), glBindTexture(GL_TEXTURE_2D, col), glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 640, 456);
    glGenFramebuffers(1, &fb), glBindFramebuffer(GL_FRAMEBUFFER, fb), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, col, 0);
    glGenTextures(1, &tx), glBindTexture(GL_TEXTURE_2D, tx), glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 64, 64);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenVertexArrays(1, &vao), glBindVertexArray(vao);
    glViewport(0, 0, 640, 456);
    GLuint buf;
    glGenBuffers(1, &buf), glBindBuffer(GL_SHADER_STORAGE_BUFFER, buf);
    std::vector<float> datos(4 * 64, .5f);
    glBufferData(GL_SHADER_STORAGE_BUFFER, 1024, datos.data(), GL_STATIC_DRAW);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, buf), glBindBufferBase(GL_UNIFORM_BUFFER, 1, buf);
    puts("etapas  anterior  Biznaga   (ms por pantalla de 640x456, mediana)");
    for (int n : {1, 2, 4, 6, 8}) {
        limpiar(), material(n);
        u32 xf[256];
        memcpy(xf, gx.xf, sizeof xf);
        const auto uid = gpu::makeShaderUid(gx.bp, xf, 0, false);
        quadUv(0, 0, 10, 10), copiaXfb(), tuna_gx_flush();
        auto c = cola.tomar();
        const std::string cab = "#version 320 es\nprecision highp float;\n";
        const std::string pos = "vec2 q = vec2(gl_VertexID & 1, gl_VertexID >> 1); gl_Position = vec4(q * 2.0 - 1.0, 0.0, 1.0);";
        const GLuint A = prog(cab + "flat out uint v_pix; out vec4 v_clr0; out vec4 v_clr1; out vec3 v_tex0; out float v_viewz; out float v_gxz;\nvoid main() {" + pos +
                                  "v_pix = 0u; v_clr0 = v_clr1 = vec4(q, 0.5, 1.0); v_tex0 = vec3(q, 1.0); v_viewz = v_gxz = 0.5; }",
                              gpu::genFragmentShader(uid));
        const ClaveTev& k = c->claves[c->dibujos[0].clave];
        const GLuint B = prog(cab + "out mediump vec4 v_clr0; out highp vec2 v_uv0;\nvoid main() {" + pos + "v_clr0 = vec4(q, 0.5, 1.0); v_uv0 = q; }", fuentePixeles(k));
        double r[2];
        for (int v = 0; v < 2; v++) {
            glUseProgram(v ? B : A);
            std::vector<double> t;
            for (int i = 0; i < 12; i++) {
                glFinish();
                const long long t0 = ahoraNs();
                for (int d = 0; d < 8; d++) glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                glFinish();
                if (i > 1) t.push_back(ms(t0) / 8);
            }
            std::sort(t.begin(), t.end());
            r[v] = t[t.size() / 2];
        }
        printf("  %d     %6.2f    %6.2f    x%.1f   (GLSL %zu -> %zu bytes)\n", n, r[0], r[1], r[0] / r[1], gpu::genFragmentShader(uid).size(), fuentePixeles(k).size());
    }
#endif
}

// Un cuadro con la forma medida en la consola: mapas de luz, escena en varias
// capas, copias del área de trabajo y del posproceso, y HUD.
static void cuadroTipo(int nd) {
    base();
    bp(0x43, 0);
    vista(0, 456, 640, 72), recorte(0, 456, 640, 72), orto(640, 72);
    for (int i = 0; i < 13; i++) {
        quad(float(i * 32), 0, 32, 32, u32(i * 16) << 24 | 0xFF);
        copiaTex(i * 32, 456, 32, 32, 0x40000 + u32(i) * 0x1000, 6, false);
    }
    bp(0x43, 1);
    vista(0, 0, 640, 456), recorte(0, 0, 640, 456), persp(1, 1.4f, 1, 1000);
    bp(0x40, 1 | 3 << 1 | 1 << 4);
    uvSi();
    for (int i = 0; i < nd; i++) {
        matriz(0, {1, 0, 0, float(i % 20) - 10, 0, 1, 0, float(i / 20) * .5f - 6, 0, 0, 1, -20});
        tex(0, 0x40000 + u32(i % 13) * 0x1000, 32, 32, 6);
        quadUv(0, 0, 3, -3);
    }
    bp(0x40, 0), identidad(0), orto(640, 456);
    copiaTex(336, 224, 304, 232, 0x90000, 6, false);
    copiaTex(0, 58, 640, 340, 0xA0000, 4, false, true);
    bp(0x43, 0), tex(0, 0xA0000, 320, 170, 4), quadUv(336, 224, 152, 85);
    copiaTex(336, 224, 152, 85, 0xB0000, 6, false);
    tex(0, 0xB0000, 152, 85, 6), quadUv(336, 224, 152, 85);
    copiaTex(336, 224, 152, 85, 0xC0000, 6, false);
    bp(0x43, 1), tex(0, 0x90000, 304, 232, 6), quadUv(336, 224, 304, 232);
    tex(0, 0xC0000, 152, 85, 6), bp(0x41, 0x18 | 1 | 5 << 5 | 4 << 8), quadUv(0, 0, 640, 456, 0xFFFFFF40);
    for (int i = 0; i < 40; i++) quadUv(float(i * 15), 400, 12, 12);
    copiaXfb();
}

static void forma() {
    limpiar();
    for (int i = 0; i < 4; i++) cuadroTipo(500), cuadroListo();
    const auto& c = pintor().cuenta;
    printf("cuadro tipo: %u dibujos, %u pases, %u copias hechas y %u evitadas, formatos %u hechos y %u evitados, %u KiB subidos\n", c.dibujos, c.pases, c.copias,
           c.copiasOmitidas, c.formatosHechos, c.formatosEvitados, c.bytesSubidos / 1024);
    std::vector<double> t, d;
    for (int i = 0; i < 60; i++) {
        long long t0 = ahoraNs();
        cuadroTipo(500);
        tuna_gx_flush();
        t.push_back(ms(t0));
        auto q = cola.tomar();
        t0 = ahoraNs();
        pintor().pintar(q);
        d.push_back(ms(t0));
        glFinish();
    }
    std::sort(t.begin(), t.end()), std::sort(d.begin(), d.end());
    printf("CPU: grabar %.2f ms, enviar a GL %.2f ms (medianas en esta PC)\n", t[30], d[30]);
}

int main() {
    setenv("BIZNAGA_SHADERS_ESPERA", "1", 1);
    if (!contextoSinVentana()) return 77;
    tuna_gx_set_memory(ram.data(), u32(ram.size()), nullptr, 0), tuna_gx_init();
    if (!pintor().iniciar(nullptr)) return 1;
    shaders();
    limpiar();
    forma();
    pintor().cerrar();
}
