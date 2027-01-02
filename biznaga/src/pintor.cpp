#include "pintor.h"

#include "glitch.h"
#include "banco.h"
#include "lotes.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl32.h>
#include <GLES2/gl2ext.h>
#include <stdio.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <string>
#include <thread>
#include <unordered_map>

namespace bz {
namespace {
// Sube si cambia el código que genera tev.cpp: invalida la caché en disco.
constexpr u32 kVersionShaders = 2;
constexpr u32 kMagia = 0x31415A42;  // "BZA1"

// Sin destructor: hay mallas y texturas que mueren después de main().
std::mutex& cBorrar = *new std::mutex;
std::vector<GLuint>&borrarTex = *new std::vector<GLuint>, &borrarBuf = *new std::vector<GLuint>;

bool hayExtension(const char* n) {
    GLint k = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &k);
    for (GLint i = 0; i < k; i++)
        if (!strcmp(reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, i)), n)) return true;
    return false;
}
GLuint compilar(GLenum tipo, const std::string& src) {
    const GLuint s = glCreateShader(tipo);
    const char* p = src.c_str();
    glShaderSource(s, 1, &p, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char b[2048];
        glGetShaderInfoLog(s, sizeof b, nullptr, b);
        registro("shader: %s\n%s", b, p);
        glDeleteShader(s);
        return 0;
    }
    return s;
}
GLuint enlazar(const std::string& vs, const std::string& fs) {
    const GLuint a = compilar(GL_VERTEX_SHADER, vs), b = a ? compilar(GL_FRAGMENT_SHADER, fs) : 0;
    if (!a || !b) {
        glDeleteShader(a);
        return 0;
    }
    const GLuint p = glCreateProgram();
    glAttachShader(p, a), glAttachShader(p, b);
    glProgramParameteri(p, GL_PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    glLinkProgram(p);
    glDeleteShader(a), glDeleteShader(b);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char l[2048];
        glGetProgramInfoLog(p, sizeof l, nullptr, l);
        registro("enlace: %s\n%s\n%s", l, vs.c_str(), fs.c_str());
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

// -------------------------------------------------------------- programas --
// Un hilo con contexto compartido compila; el de dibujo no se detiene. La
// caché en disco guarda la clave y el binario del driver.
struct Programas {
    enum : GLuint { FALLO = ~0u };
    std::mutex c;
    std::condition_variable cv;
    std::unordered_map<u64, GLuint> listo;   // 0: en cola
    std::deque<std::pair<u64, ClaveTev>> cola;
    std::vector<std::pair<ClaveTev, std::string>> precarga;  // binarios del disco
    std::thread hilo;
    bool salir = false, asincrono = false;
    FILE* disco = nullptr;
    // Lista de shaders vistos, sin el binario: sobrevive a un cambio de driver
    // o de versión de Biznaga, y permite prepararlos en segundo plano.
    std::deque<ClaveTev> atraso;
    std::unordered_map<u64, bool> anotada;
    FILE* lista = nullptr;
    u32 preparados = 0;
    u64 firma = 0;
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLContext ctx = EGL_NO_CONTEXT;
    EGLSurface sup = EGL_NO_SURFACE;
    u32 deDisco = 0, compilados = 0;

    void iniciar(const char* carpeta) {
        std::string f;
        for (GLenum e : {GL_VENDOR, GL_RENDERER, GL_VERSION}) f += reinterpret_cast<const char*>(glGetString(e));
        firma = huella(f.data(), f.size(), kVersionShaders * 8 + lecturaDst + sizeof(ClaveTev) * 64);
        GLint formatos = 0;
        glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formatos);
        if (carpeta && *carpeta && formatos > 0) abrirDisco(std::string(carpeta) + "/biznaga-shaders.bin");
        if (carpeta && *carpeta) abrirLista(std::string(carpeta) + "/biznaga-claves.bin");
        if (opcion("BIZNAGA_SHADERS_HILO", 1)) lanzarHilo();
        if (!asincrono) precargar();
    }
    void abrirLista(const std::string& ruta) {
        const u32 cab[2] = {0x31434A42, u32(sizeof(ClaveTev))};  // "BJC1"
        if (FILE* r = fopen(ruta.c_str(), "rb")) {
            u32 c[2] = {};
            long bueno = 0;
            if (fread(c, 4, 2, r) == 2 && !memcmp(c, cab, 8)) {
                bueno = ftell(r);
                ClaveTev k;
                while (atraso.size() < 20000 && fread(&k, sizeof k, 1, r) == 1) {
                    if (anotada.try_emplace(huella(&k, sizeof k), true).second) atraso.push_back(k);
                    bueno = ftell(r);
                }
            }
            fclose(r);
            if (bueno > 0 && (lista = fopen(ruta.c_str(), "r+b"))) {
                fseek(lista, bueno, SEEK_SET);
                return;
            }
        }
        if ((lista = fopen(ruta.c_str(), "wb"))) fwrite(cab, 4, 2, lista), fflush(lista);
    }
    void abrirDisco(const std::string& ruta) {
        if (FILE* r = fopen(ruta.c_str(), "rb")) {
            u32 m = 0;
            u64 fi = 0;
            long bueno = 0;
            if (fread(&m, 4, 1, r) == 1 && fread(&fi, 8, 1, r) == 1 && m == kMagia && fi == firma) {
                bueno = ftell(r);
                ClaveTev k;
                u32 cab[2];
                while (fread(&k, sizeof k, 1, r) == 1 && fread(cab, 4, 2, r) == 2 && cab[1] < (8u << 20)) {
                    std::string b(cab[1] + 4, 0);
                    memcpy(b.data(), &cab[0], 4);
                    if (fread(b.data() + 4, 1, cab[1], r) != cab[1]) break;
                    precarga.emplace_back(k, std::move(b));
                    bueno = ftell(r);
                }
            }
            fclose(r);
            if (bueno > 0 && (disco = fopen(ruta.c_str(), "r+b"))) {
                fseek(disco, bueno, SEEK_SET);  // pisa un final cortado
                return;
            }
        }
        if ((disco = fopen(ruta.c_str(), "wb"))) {
            fwrite(&kMagia, 4, 1, disco), fwrite(&firma, 8, 1, disco);
            fflush(disco);
        }
    }
    void precargar() {
        auto lista = std::move(precarga);
        for (auto& [k, b] : lista) {
            GLenum fmt;
            memcpy(&fmt, b.data(), 4);
            const GLuint p = glCreateProgram();
            glProgramBinary(p, fmt, b.data() + 4, GLsizei(b.size() - 4));
            GLint ok = 0;
            glGetProgramiv(p, GL_LINK_STATUS, &ok);
            if (!ok) {
                glDeleteProgram(p);
                continue;
            }
            if (asincrono) glFinish();
            std::lock_guard<std::mutex> l(c);
            GLuint& d = listo[huella(&k, sizeof k)];
            if (d == 0 || d == FALLO) d = p, deDisco++;
            else glDeleteProgram(p);
            cv.notify_all();
        }
    }
    GLuint construir(const ClaveTev& k) {
        const GLuint p = enlazar(fuenteVertices(k), fuentePixeles(k));
        if (!p) return FALLO;
        compilados++;
        if (lista && anotada.try_emplace(huella(&k, sizeof k), true).second) fwrite(&k, sizeof k, 1, lista), fflush(lista);
        if (disco) {
            GLint n = 0;
            glGetProgramiv(p, GL_PROGRAM_BINARY_LENGTH, &n);
            if (n > 0) {
                std::vector<char> b(n);
                GLenum fmt = 0;
                GLsizei real = 0;
                glGetProgramBinary(p, n, &real, &fmt, b.data());
                if (real > 0) {
                    const u32 cab[2] = {fmt, u32(real)};
                    fwrite(&k, sizeof k, 1, disco), fwrite(cab, 4, 2, disco), fwrite(b.data(), 1, real, disco);
                    fflush(disco);
                }
            }
        }
        return p;
    }
    void lanzarHilo() {
        dpy = eglGetCurrentDisplay();
        const EGLContext yo = eglGetCurrentContext();
        if (dpy == EGL_NO_DISPLAY || yo == EGL_NO_CONTEXT) return;
        EGLint id = 0;
        eglQueryContext(dpy, yo, EGL_CONFIG_ID, &id);
        const EGLint a[] = {EGL_CONFIG_ID, id, EGL_NONE};
        EGLConfig cfg = nullptr;
        EGLint n = 0;
        if (!eglChooseConfig(dpy, a, &cfg, 1, &n) || n < 1) return;
        const EGLint v[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        ctx = eglCreateContext(dpy, cfg, yo, v);
        if (ctx == EGL_NO_CONTEXT) return;
        const char* ext = eglQueryString(dpy, EGL_EXTENSIONS);
        if (!ext || !strstr(ext, "EGL_KHR_surfaceless_context")) {
            const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
            sup = eglCreatePbufferSurface(dpy, cfg, pb);
        }
        int estado = 0;
        hilo = std::thread([this, &estado] {
            const bool ok = eglMakeCurrent(dpy, sup, sup, ctx);
            {
                std::lock_guard<std::mutex> l(c);
                estado = ok ? 1 : -1;
            }
            cv.notify_all();
            if (!ok) return;
            precargar();
            std::unique_lock<std::mutex> l(c);
            while (true) {
                cv.wait(l, [this] { return salir || !cola.empty() || !atraso.empty(); });
                if (salir) break;
                u64 h;
                ClaveTev k;
                if (!cola.empty()) {
                    // Lo que el cuadro necesita va siempre antes.
                    h = cola.front().first, k = cola.front().second;
                    cola.pop_front();
                } else {
                    k = atraso.front();
                    h = huella(&k, sizeof k);
                    atraso.pop_front();
                    if (listo.count(h)) continue;
                    listo[h] = 0, preparados++;
                }
                if (listo[h] != 0) continue;
                l.unlock();
                const GLuint p = construir(k);
                glFinish();  // que el otro contexto lo vea terminado
                l.lock();
                listo[h] = p;
                cv.notify_all();
            }
            l.unlock();
            eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        });
        std::unique_lock<std::mutex> l(c);
        cv.wait(l, [&] { return estado != 0; });
        asincrono = estado > 0;
        l.unlock();
        if (!asincrono) hilo.join();
    }
    // 0 si aún no está (y `esperar` es falso).
    GLuint pedir(const ClaveTev& k, bool esperar) {
        const u64 h = huella(&k, sizeof k);
        std::unique_lock<std::mutex> l(c);
        auto it = listo.find(h);
        if (it == listo.end()) {
            if (!asincrono) {
                l.unlock();
                const GLuint p = construir(k);
                listo[h] = p;
                return p == FALLO ? 0 : p;
            }
            listo[h] = 0;
            if (esperar) cola.emplace_front(h, k);
            else cola.emplace_back(h, k);
            cv.notify_all();
        } else if (it->second) {
            return it->second == FALLO ? 0 : it->second;
        }
        if (!esperar) return 0;
        cv.wait_for(l, std::chrono::seconds(4), [&] { return listo[h] != 0; });
        const GLuint p = listo[h];
        return p == FALLO ? 0 : p;
    }
    void cerrar() {
        if (hilo.joinable()) {
            {
                std::lock_guard<std::mutex> l(c);
                salir = true;
            }
            cv.notify_all();
            hilo.join();
        }
        if (disco) fclose(disco), disco = nullptr;
        if (lista) fclose(lista), lista = nullptr;
    }
};

// ------------------------------------------------------------- superficies --
struct Superficie {
    GLuint fbo = 0, color = 0, z = 0;
    int w = 0, h = 0;      // píxeles reservados
    int y0 = 0;            // fila del EFB donde empieza
    float s = 1;           // escala en uso
    int pf = 0;            // formato GX del contenido
    bool nueva = true;
    // Borrado de toda la superficie pendiente: se hace al abrir el pase, que
    // en una GPU por tiles evita releerla.
    bool borraC = false, borraZ = false;
    float c[4] = {0, 0, 0, 1}, cz = 1;
    // Solo al pintar un trozo de la franja directamente en su textura: dónde empieza.
    int ox = 0, oy = 0;
};
struct TexCopia {
    GLuint tex = 0, fbo = 0;
    int w = 0, h = 0;
    GLenum fmt = 0;
    u64 usada = 0, version = 0;
};

const char* kVsPlano = R"(#version 320 es
precision highp float;
uniform vec4 u_uv, u_pos;
out vec2 v;
void main() {
    vec2 p = vec2(gl_VertexID & 1, gl_VertexID >> 1);
    v = mix(u_uv.xy, u_uv.zw, p);
    gl_Position = vec4(mix(u_pos.xy, u_pos.zw, p), 0.0, 1.0);
}
)";

struct Gl {
    bool listo = false;
    Programas prog;
    Superficie escena, taller, nativa;
    Superficie otraEscena, otraNativa;  // las del cuadro anterior (girar)
    std::unordered_map<u32, TexCopia> copias;
    std::vector<TexCopia> libres;
    std::unordered_map<u64, GLuint> vaos;
    std::unordered_map<u32, GLuint> muestreos;
    std::unordered_map<u32, GLuint> progCopia;
    GLuint vacia = 0, vaoNada = 0;
    GLuint progFmt[2] = {}, progEscala = 0, temporal = 0;
    static constexpr int kJuegos = 3;
    struct Juego { GLuint b[3] = {}; size_t cap[3] = {}; GLsync f = nullptr; } juego[kJuegos];
    int turno = 0;
    u64 versionCopia = 0;
    // Franja: si las entradas no cambiaron, sus texturas tampoco.
    u64 hTaller = 0;
    std::vector<std::pair<u32, u64>> tallerDst;
    // Tiempo de GPU
    bool hayReloj = false;
    GLuint reloj[4] = {};
    bool relojVivo[4] = {}, relojMalo[4] = {};
    u64 relojCuadro[4] = {};
    int relojModo[4] = {};
    int relojI = 0;
    PFNGLBEGINQUERYEXTPROC begQ = nullptr;
    PFNGLENDQUERYEXTPROC endQ = nullptr;
    PFNGLGETQUERYOBJECTUI64VEXTPROC getQ = nullptr;

    // Estado GL en curso: solo viaja al driver lo que cambia.
    struct {
        GLuint fbo = ~0u, prog = ~0u, vao = ~0u, ibo = ~0u, vbo = ~0u, tex[8], muestra[8];
        u32 vboDesp = ~0u, ubo[3];
        GLuint uboBuf = 0;
        int unidad = -1;
        EstadoGl gl;
        bool glValido = false;
        // -1: no se sabe. Darla por apagada dejaba encendida la de GL cuando el estado se
        // olvida a mitad del cuadro: la copia siguiente salía cortada por el último recorte
        // y el resto de su textura era memoria sin escribir.
        int tijera = -1;
        int vp[4] = {-1, -1, -1, -1}, sc[4] = {-1, -1, -1, -1};
    } e;
    void olvidarEstado() {
        e = {};
        memset(e.tex, 255, sizeof e.tex), memset(e.muestra, 255, sizeof e.muestra), memset(e.ubo, 255, sizeof e.ubo);
    }
    u32 ajustes = 0;
    bool abrioPase = false;
    BiznagaCuenta* n = nullptr;
    Ejecucion* ej = nullptr;  // solo con el diagnóstico
    void suerte(const Cuadro& c, const Dibujo& d, Suerte s) {
        if (ej) ej->dibujo[size_t(&d - c.dibujos.data())] |= s;
    }

    void fbo(GLuint f) {
        if (e.fbo == f) return;
        glBindFramebuffer(GL_FRAMEBUFFER, f);
        e.fbo = f;
        abrioPase = true;
        if (n) n->pases++;
    }
    void vista(int x, int y, int w, int h) {
        if (e.vp[0] == x && e.vp[1] == y && e.vp[2] == w && e.vp[3] == h) return;
        glViewport(x, y, w, h);
        e.vp[0] = x, e.vp[1] = y, e.vp[2] = w, e.vp[3] = h;
    }
    void tijera(bool si, int x = 0, int y = 0, int w = 0, int h = 0) {
        if (int(si) != e.tijera) si ? glEnable(GL_SCISSOR_TEST) : glDisable(GL_SCISSOR_TEST), e.tijera = si;
        if (!si || (e.sc[0] == x && e.sc[1] == y && e.sc[2] == w && e.sc[3] == h)) return;
        glScissor(x, y, w, h);
        e.sc[0] = x, e.sc[1] = y, e.sc[2] = w, e.sc[3] = h;
    }
    void textura(int u, GLuint t, GLuint m) {
        if (e.tex[u] != t) {
            if (e.unidad != u) glActiveTexture(GL_TEXTURE0 + u), e.unidad = u;
            glBindTexture(GL_TEXTURE_2D, t);
            e.tex[u] = t;
        }
        if (e.muestra[u] != m) glBindSampler(u, m), e.muestra[u] = m;
    }
    void usar(GLuint p) {
        if (e.prog != p) glUseProgram(p), e.prog = p;
    }
    // Estado para pases propios (copias, conversiones): nada activado.
    void estadoPlano() {
        glDisable(GL_BLEND), glDisable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE);
        glColorMask(1, 1, 1, 1), glDepthMask(GL_FALSE);
        e.glValido = false;
        if (e.vao != vaoNada) glBindVertexArray(vaoNada), e.vao = vaoNada, e.ibo = e.vbo = ~0u;
    }

    GLuint nuevaTex(GLenum fmt, int w, int h, int niveles, GLenum filtro) {
        GLuint t;
        glGenTextures(1, &t);
        if (e.unidad != 0) glActiveTexture(GL_TEXTURE0), e.unidad = 0;
        glBindTexture(GL_TEXTURE_2D, t);
        e.tex[0] = t;
        glTexStorage2D(GL_TEXTURE_2D, niveles, fmt, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filtro);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filtro);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        if (fmt == GL_R8 || fmt == GL_RG8) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_G, GL_RED);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_A, fmt == GL_R8 ? GL_RED : GL_GREEN);
        }
        return t;
    }
    void crear(Superficie& s, int w, int h, int y0, bool conZ) {
        s.w = w, s.h = h, s.y0 = y0;
        s.color = nuevaTex(GL_RGBA8, w, h, 1, GL_LINEAR);
        if (conZ) s.z = nuevaTex(GL_DEPTH_COMPONENT24, w, h, 1, GL_NEAREST);
        glGenFramebuffers(1, &s.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, s.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s.color, 0);
        if (conZ) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, s.z, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) registro("framebuffer incompleto %dx%d", w, h);
        e.fbo = ~0u;
        s.borraC = s.borraZ = true;
    }

    GLuint vao(u64 clave) {
        GLuint& v = vaos[clave];
        if (v) return v;
        glGenVertexArrays(1, &v);
        glBindVertexArray(v);
        e.vao = v, e.ibo = e.vbo = ~0u;
        GLuint d = 0;
        auto at = [&](GLuint i, GLint n, GLenum t, GLboolean norm, GLuint tam) {
            glEnableVertexAttribArray(i);
            glVertexAttribFormat(i, n, t, norm, d);
            glVertexAttribBinding(i, 0);
            d += tam;
        };
        const int pos = clave & 3, nrm = clave >> 2 & 3, clr = clave >> 4 & 3, tmi = clave >> 6 & 1;
        if (pos == P_FLOAT) at(0, 4, GL_FLOAT, GL_FALSE, 16);
        else at(0, 4, pos == P_S16 ? GL_SHORT : GL_UNSIGNED_SHORT, GL_FALSE, 8);
        for (int i = 0; i < nrm; i++) at(1 + i, 4, GL_BYTE, GL_TRUE, 4);
        for (int i = 0; i < 2; i++)
            if (clr >> i & 1) at(4 + i, 4, GL_UNSIGNED_BYTE, GL_TRUE, 4);
        for (int i = 0; i < 8; i++) {
            const int u = clave >> (8 + 2 * i) & 3;
            if (u == UV_FLOAT) at(6 + i, 2, GL_FLOAT, GL_FALSE, 8);
            else if (u) at(6 + i, 2, u == UV_S16 ? GL_SHORT : GL_UNSIGNED_SHORT, GL_FALSE, 4);
        }
        if (tmi)
            for (int i = 0; i < 2; i++) {
                glEnableVertexAttribArray(14 + i);
                glVertexAttribIFormat(14 + i, 4, GL_UNSIGNED_BYTE, d);
                glVertexAttribBinding(14 + i, 0);
                d += 4;
            }
        return v;
    }
    GLuint muestreo(u32 k) {
        GLuint& s = muestreos[k];
        if (s) return s;
        glGenSamplers(1, &s);
        auto env = [](u32 w) { return w == 1 ? GL_REPEAT : w == 2 ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE; };
        glSamplerParameteri(s, GL_TEXTURE_WRAP_S, env(k & 3));
        glSamplerParameteri(s, GL_TEXTURE_WRAP_T, env(k >> 2 & 3));
        glSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, k >> 4 & 1 ? GL_LINEAR : GL_NEAREST);
        const u32 f = k >> 5 & 7;
        GLenum m = f & 4 ? GL_LINEAR : GL_NEAREST;
        // Trilineal cuesta el doble de muestras en la G31: bilineal con el
        // nivel más cercano (BIZNAGA_TRILINEAL=1 lo devuelve).
        static const bool tri = opcion("BIZNAGA_TRILINEAL", 0);
        if (k & 256) {
            const bool lin = (f & 3) == 2 && tri;
            m = f & 4 ? (lin ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST) : (lin ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST);
        }
        glSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, GLint(m));
        return s;
    }
    void subirImagen(Imagen& i) {
        static const GLenum in[5] = {GL_R8, GL_RG8, GL_RGB565, GL_RGB5_A1, GL_RGBA8};
        static const GLenum f[5] = {GL_RED, GL_RG, GL_RGB, GL_RGBA, GL_RGBA};
        static const GLenum t[5] = {GL_UNSIGNED_BYTE, GL_UNSIGNED_BYTE, GL_UNSIGNED_SHORT_5_6_5, GL_UNSIGNED_SHORT_5_5_5_1, GL_UNSIGNED_BYTE};
        i.tex = nuevaTex(in[i.fmt], int(i.ancho), int(i.alto), int(i.niveles), GL_LINEAR);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        const u8* p = i.px.data();
        for (u32 k = 0; k < i.niveles; k++) {
            const u32 w = std::max<u32>(i.ancho >> k, 1), h = std::max<u32>(i.alto >> k, 1);
            glTexSubImage2D(GL_TEXTURE_2D, GLint(k), 0, 0, GLsizei(w), GLsizei(h), f[i.fmt], t[i.fmt], p);
            p += size_t(w) * h * bytesPorTexel(i.fmt);
        }
        if (n) n->bytesSubidos += u32(i.px.size());
        std::vector<u8>().swap(i.px);
    }
    void subirMalla(Malla& m) {
        GLuint b[2];
        glGenBuffers(2, b);
        glBindBuffer(GL_ARRAY_BUFFER, b[0]);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m.vtx.size()), m.vtx.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, b[1]);  // el enlace de índices es del VAO
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(m.idx.size() * 2), m.idx.data(), GL_STATIC_DRAW);
        if (n) n->bytesSubidos += u32(m.vtx.size() + m.idx.size() * 2);
        m.vbo = b[0], m.ibo = b[1];
        if (m.numVtx <= Malla::kChica) return;  // la lee el hilo que une dibujos
        std::vector<u8>().swap(m.vtx);
        std::vector<u16>().swap(m.idx);
    }

    // ---------------------------------------------------------------- pases --
    void abrir(Superficie& s) {
        const bool mismo = e.fbo == s.fbo;
        fbo(s.fbo);
        if (mismo && !s.borraC && !s.borraZ) return;
        if (s.borraC || s.borraZ) {
            tijera(false);
            glColorMask(1, 1, 1, 1), glDepthMask(GL_TRUE);
            e.glValido = false;
            glClearColor(s.c[0], s.c[1], s.c[2], s.c[3]);
            glClearDepthf(s.cz);
            glClear((s.borraC ? GL_COLOR_BUFFER_BIT : 0) | (s.borraZ && s.z ? GL_DEPTH_BUFFER_BIT : 0));
            s.borraC = s.borraZ = false;
        }
    }
    void plano(GLuint p, float u0, float v0, float u1, float v1, float x0, float y0, float x1, float y1) {
        usar(p);
        glUniform4f(0, u0, v0, u1, v1);
        glUniform4f(1, x0, y0, x1, y1);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    // Los 24 bits de un píxel RGB8 leídos como RGBA6 (y al revés), igual que
    // hace el EFB cuando el juego cambia de formato sin borrar.
    void convertir(Superficie& s, int pf) {
        const bool a6 = pf == 1;
        const int w = int(std::lround(kEfbAncho * s.s)), h = std::min(s.h, int(std::lround(s.h * s.s)));
        abrir(s);
        estadoPlano();
        tijera(false);
        const float u = float(w) / float(s.w), v = float(h) / float(s.h);
        if (lecturaDst == LD_NADA) {
            if (!temporal) temporal = nuevaTex(GL_RGBA8, kEfbAncho, kEscenaAlto, 1, GL_NEAREST);
            textura(0, temporal, 0);
            glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        }
        if (&s == &taller) limpias.clear();
        vista(0, 0, w, h);
        plano(progFmt[a6], 0, 0, u * float(s.w), v * float(s.h), -1, -1, 1, 1);
        s.pf = pf;
        if (n) n->formatosHechos++;
    }
    // Lo que había ya no se va a leer: se pinta en la otra, que la imagen anterior puede estar
    // aún copiándose hacia la pantalla y el driver pararía el hilo hasta que acabe.
    static void girar(Superficie& s, Superficie& otra) {
        if (!otra.fbo) return;
        std::swap(s.fbo, otra.fbo), std::swap(s.color, otra.color), std::swap(s.z, otra.z);
    }
    void pedirFormato(Superficie& s, int pf) {
        const bool era6 = s.pf == 1, es6 = pf == 1;
        // Borrado pendiente: lo que hubiera da igual.
        if (s.borraC) {
            s.pf = pf;
            if (!es6) s.c[3] = 1;
            return;
        }
        if (era6 != es6) convertir(s, pf);
        s.pf = pf;
    }

    void aplicarGl(const EstadoGl& g) {
        const bool todo = !e.glValido;
        const EstadoGl& v = e.gl;
        static const GLenum fs[8] = {GL_ZERO, GL_ONE, GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA};
        static const GLenum fd[8] = {GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA};
        const bool or_ = g.logica && lecturaDst == LD_NADA, mz = g.mezcla || g.dstAlfa || or_;
        const bool orV = v.logica && lecturaDst == LD_NADA, mzV = v.mezcla || v.dstAlfa || orV;
        if (todo || mz != mzV) mz ? glEnable(GL_BLEND) : glDisable(GL_BLEND);
        if (mz && (todo || !mzV || g.src != v.src || g.dst != v.dst || g.resta != v.resta || g.mezcla != v.mezcla || g.dstAlfa != v.dstAlfa ||
                   g.dstAlfaValor != v.dstAlfaValor || or_ != orV || g.pf != v.pf)) {
            auto sin = [&](GLenum f) {  // sin alfa en el EFB, el del destino vale 1
                if (g.pf == 1) return f;
                return f == GL_DST_ALPHA ? GLenum(GL_ONE) : f == GL_ONE_MINUS_DST_ALPHA ? GLenum(GL_ZERO) : f;
            };
            const GLenum s = g.mezcla ? sin(fs[g.src]) : GL_ONE, d = g.mezcla ? sin(fd[g.dst]) : or_ ? GL_ONE : GL_ZERO;
            const GLenum eq = or_ ? GL_MAX : g.resta ? GL_FUNC_REVERSE_SUBTRACT : GL_FUNC_ADD;
            glBlendFuncSeparate(s, d, g.dstAlfa ? GL_CONSTANT_ALPHA : s, g.dstAlfa ? GL_ZERO : d);
            glBlendEquationSeparate(eq, g.dstAlfa ? GL_FUNC_ADD : eq);
            if (g.dstAlfa) glBlendColor(0, 0, 0, float(g.dstAlfaValor) / 255.f);
        }
        if (todo || g.mascara != v.mascara) {
            const GLboolean c = g.mascara & 1, a = g.mascara >> 1 & 1;
            glColorMask(c, c, c, a);
        }
        if (todo || g.zPrueba != v.zPrueba) g.zPrueba ? glEnable(GL_DEPTH_TEST) : glDisable(GL_DEPTH_TEST);
        if (todo || g.zFunc != v.zFunc) glDepthFunc(GL_NEVER + g.zFunc);
        if (todo || g.zEscribe != v.zEscribe) glDepthMask(g.zEscribe);
        if (todo || g.cara != v.cara) {
            // Con el origen arriba, lo que GX ve horario GL lo ve antihorario:
            // la cara delantera es la de GL por omisión.
            if (g.cara == 0) glDisable(GL_CULL_FACE);
            else glEnable(GL_CULL_FACE), glCullFace(g.cara == 1 ? GL_BACK : GL_FRONT);
        }
        e.gl = g;
        e.glValido = true;
    }

    void dibujar(const Cuadro& c, const Dibujo& d, Superficie& s, int sonda) {
        const bool enTaller = s.y0 == taller.y0;
        if (&s == &taller) manchar(d.toca);
        // Un dibujo 2D o de la franja no se salta: puede ser una textura que
        // el juego hace una sola vez.
        static const bool espera = opcion("BIZNAGA_SHADERS_ESPERA", 0);
        // Una vez por clave y cuadro: buscarlo es calcular la huella de la clave.
        GLuint& p = progCache[d.clave];
        if (!p) p = prog.pedir(c.claves[d.clave], enTaller || d.orto || espera);
        if (!p) {
            if (n) n->sinPrograma++;
            suerte(c, d, SU_SIN_SHADER);
            return;
        }
        const float k = s.s;
        auto R = [k](float v) { return int(std::lround(v * k)); };
        const int x0 = R(float(d.recorte.x0)), x1 = R(float(d.recorte.x1));
        const int y0 = std::max(0, R(float(d.recorte.y0 - s.y0))), y1 = std::min(s.h + s.oy, R(float(d.recorte.y1 - s.y0)));
        if (x1 <= x0 || y1 <= y0) return suerte(c, d, SU_SIN_AREA);
        cronos.hasta(T_PREPARAR);
        aplicarGl(d.gl);
        const int vx = R(d.vp[0]), vy = R(d.vp[1] - float(s.y0));
        vista(vx - s.ox, vy - s.oy, std::max(1, R(d.vp[0] + d.vp[2]) - vx), std::max(1, R(d.vp[1] + d.vp[3] - float(s.y0)) - vy));
        if ((sonda == SO_SIN_PIXELES || sonda == SO_SIN_GEOMETRIA) && !enTaller) tijera(true, x0, y0, 1, 1);
        else tijera(true, x0 - s.ox, y0 - s.oy, x1 - x0, y1 - y0);
        cronos.hasta(T_ESTADO);
        usar(p);
        cronos.hasta(T_PROGRAMA);
        // Subir usa la unidad 0: primero todas las nuevas, después los enlaces.
        // Mezclarlo dejaba la unidad 0 con la última textura subida.
        for (int t = 0; t < 8; t++)
            if ((d.texUsadas >> t & 1) && d.tex[t] != ~0u) {
                const RefTex& r = c.refs[d.tex[t]];
                if (!r.copia && !r.img->tex) subirImagen(*r.img);
            }
        for (int t = 0; t < 8; t++) {
            if (!(d.texUsadas >> t & 1)) continue;
            GLuint tex = vacia, m = 0;
            if (d.tex[t] != ~0u) {
                const RefTex& r = c.refs[d.tex[t]];
                if (r.copia) {
                    auto it = copias.find(r.copia & 0xFFFFFF);
                    if (it != copias.end()) tex = it->second.tex, it->second.usada = c.numero;
                } else {
                    tex = r.img->tex;
                }
                m = muestreo(r.muestreo);
            }
            textura(t, tex, m);
        }
        cronos.hasta(T_TEXTURA);
        const GLuint ub = juego[turno].b[2];
        auto bloque = [&](int i, u32 pos, u32 tam) {
            if (pos == ~0u || (e.ubo[i] == pos && e.uboBuf == ub)) return;
            glBindBufferRange(GL_UNIFORM_BUFFER, i, ub, pos, tam);
            e.ubo[i] = pos;
        };
        if (e.uboBuf != ub) memset(e.ubo, 255, sizeof e.ubo), e.uboBuf = ub;
        bloque(0, d.geo, d.lote ? kBytesLote : u32(disposicion(c, d.clave)) * 16);
        bloque(1, d.pix, sizeof(BloquePix));
        bloque(2, d.luz, sizeof(BloqueLuz));
        cronos.hasta(T_CONSTANTES);
        const u64 vf = d.malla ? d.malla->fmt.clave() : d.vfmt;
        const GLuint va = vao(vf);
        if (e.vao != va) glBindVertexArray(va), e.vao = va, e.ibo = e.vbo = ~0u;
        GLuint vb = juego[turno].b[0], ib = juego[turno].b[1];
        u32 desp = d.vtxByte, idx = d.idxPrimero;
        GLint base = 0;
        if (d.malla) {
            if (!d.malla->vbo) subirMalla(*d.malla);
            vb = d.malla->vbo, ib = d.malla->ibo, desp = 0, idx = 0;
        } else if (ajustes & Pintor::AJ_BASE) {
            // Los sueltos van en un solo búfer, cada uno en un múltiplo de su tamaño: basta con
            // decir en qué vértice empieza.
            base = GLint(desp / tamFmt(vf)), desp = 0;
        }
        if (e.vbo != vb || e.vboDesp != desp) glBindVertexBuffer(0, vb, desp, GLsizei(tamFmt(vf))), e.vbo = vb, e.vboDesp = desp;
        if (e.ibo != ib) glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib), e.ibo = ib;
        const GLenum pr = d.primitiva == 0 ? GL_TRIANGLES : d.primitiva == 1 ? GL_LINES : GL_POINTS;
        const u32 cuenta = sonda == SO_SIN_GEOMETRIA && !enTaller ? std::min<u32>(3, d.idxCuenta) : d.idxCuenta;
        cronos.hasta(T_VERTICES);
        const void* donde = reinterpret_cast<const void*>(uintptr_t(idx) * 2);
        // Sin el rango, el driver recorre los índices para saber qué vértices usan.
        const GLuint ultimo = GLuint(std::max<u32>(d.vtxCuenta, 1) - 1);
        if (d.instancias > 1) glDrawElementsInstanced(pr, GLsizei(cuenta), GL_UNSIGNED_SHORT, donde, GLsizei(d.instancias));
        else if (ajustes & Pintor::AJ_RANGO) base ? desdeVertice.rango(pr, 0, ultimo, GLsizei(cuenta), GL_UNSIGNED_SHORT, donde, base) : glDrawRangeElements(pr, 0, ultimo, GLsizei(cuenta), GL_UNSIGNED_SHORT, donde);
        else base ? desdeVertice.dibujar(pr, GLsizei(cuenta), GL_UNSIGNED_SHORT, donde, base) : glDrawElements(pr, GLsizei(cuenta), GL_UNSIGNED_SHORT, donde);
        cronos.hasta(abrioPase ? T_PRIMERO : d.malla ? T_MALLA : T_SUELTO);
        abrioPase = false;
        if (n) n->dibujos++, n->triangulos += cuenta / 3 * d.instancias;
        suerte(c, d, SU_HECHO);
        if (sonda) suerte(c, d, SU_SONDA);
    }
    std::vector<int> dispCache;
    std::vector<GLuint> progCache;
    int disposicion(const Cuadro& c, u32 clave) {
        if (dispCache[clave] < 0) dispCache[clave] = disponer(c.claves[clave]).total;
        return dispCache[clave];
    }
    static u32 tamFmt(u64 k) {
        FormatoVtx f;
        f.pos = k & 3, f.nrm = k >> 2 & 3, f.clr = k >> 4 & 3, f.tmi = k >> 6 & 1;
        for (int i = 0; i < 8; i++) f.uv[i] = k >> (8 + 2 * i) & 3;
        return f.tam();
    }

    // --------------------------------------------------------------- copias --
    // modo: 0 RGBA, 1 RGB, 2 I, 3 IA, 4 R, 5 RA, 6 A, 7 G, 8 B, 9 RG, 10 GB; +16: profundidad
    static int modoCopia(const Copia& q) {
        const bool i = q.intensidad && !q.z;
        switch (q.formato) {
        case 0: case 1: case 8: return i ? 2 : 4;
        case 2: return i ? 3 : 5;
        case 3: return i ? 3 : q.z ? 11 : 5;  // Z16: alto en I, medio en A
        case 4: return 1;
        case 7: return 6;
        case 9: return 7;
        case 10: return 8;
        case 11: return 9;
        case 12: return 10;
        default: return 0;
        }
    }
    static GLenum formatoCopia(int m) {
        switch (m) {
        case 2: case 4: case 6: case 7: case 8: return GL_R8;
        case 3: case 5: case 9: case 10: case 11: return GL_RG8;
        default: return GL_RGBA8;
        }
    }
    GLuint programaCopia(int modo, bool z, bool filtro, bool sinAlfa) {
        GLuint& p = progCopia[u32(modo) | u32(z) << 8 | u32(filtro) << 9 | u32(sinAlfa) << 10];
        if (p) return p;
        std::string f = "#version 320 es\nprecision highp float;\nprecision highp int;\nin vec2 v;\nout vec4 o;\nlayout(binding = 0) uniform highp sampler2D t;\n"
                        "layout(location = 2) uniform vec4 u_f;\nvoid main() {\n";
        if (z) {
            f += "  uint d = uint(texture(t, v).r * 16777215.0 + 0.5);\n"
                 "  vec4 c = vec4(float(d >> 16), float((d >> 8) & 255u), float(d & 255u), 255.0) / 255.0;\n";
        } else if (filtro) {
            f += "  vec4 c = texture(t, v) * u_f.y + texture(t, v - vec2(0.0, u_f.w)) * u_f.x + texture(t, v + vec2(0.0, u_f.w)) * u_f.z;\n"
                 "  c = min(c, vec4(1.0));\n";
        } else {
            f += "  vec4 c = texture(t, v);\n";
        }
        if (sinAlfa) f += "  c.a = 1.0;\n";
        f += "  float y = dot(c.rgb, vec3(0.257, 0.504, 0.098)) + 0.0627451;\n  o = ";
        // Dos canales vistos como IA8: el primero en I y el segundo en A.
        static const char* s[12] = {"c", "vec4(c.rgb, 1.0)", "vec4(y)", "vec4(y, c.a, 0.0, 1.0)", "vec4(c.r)", "vec4(c.r, c.a, 0.0, 1.0)",
                                    "vec4(c.a)", "vec4(c.g)", "vec4(c.b)", "vec4(c.r, c.g, 0.0, 1.0)", "vec4(c.g, c.b, 0.0, 1.0)", "vec4(c.r, c.g, 0.0, 1.0)"};
        f += s[modo];
        f += ";\n}\n";
        std::string vs = kVsPlano;
        vs.replace(vs.find("uniform vec4 u_uv, u_pos;"), 25, "layout(location = 0) uniform vec4 u_uv; layout(location = 1) uniform vec4 u_pos;");
        return p = enlazar(vs, f);
    }
    TexCopia& destino(u32 dir, int w, int h, GLenum fmt) {
        TexCopia& t = copias[dir];
        if (t.tex && t.w == w && t.h == h && t.fmt == fmt) return t;
        if (t.tex) libres.push_back(t);
        t = {};
        for (size_t i = 0; i < libres.size(); i++)
            if (libres[i].w == w && libres[i].h == h && libres[i].fmt == fmt) {
                t = libres[i];
                libres.erase(libres.begin() + i);
                return t;
            }
        if (libres.size() > 8) soltarTex(libres.front()), libres.erase(libres.begin());
        t.w = w, t.h = h, t.fmt = fmt;
        t.tex = nuevaTex(fmt, w, h, 1, GL_LINEAR);
        glGenFramebuffers(1, &t.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
        e.fbo = ~0u;
        return t;
    }
    void soltarTex(TexCopia& t) {
        glDeleteFramebuffers(1, &t.fbo), glDeleteTextures(1, &t.tex);
        olvidarEstado();
    }
    void copiar(const Copia& q, u64 cuadro) {
        const bool franja = q.origen.y0 >= kEscenaAlto;
        const float k = franja ? taller.s : escena.s;
        const int div = q.mitad ? 2 : 1;
        const int w = std::max(1, int(std::lround(float(q.origen.x1 - q.origen.x0) * k / float(div))));
        const int h = std::max(1, int(std::lround(float(q.origen.y1 - q.origen.y0) * k / float(div))));
        const int modo = modoCopia(q);
        for (Superficie* s : {&escena, &taller}) {
            // Un borrado o un cambio de formato pendiente va antes de leer.
            const Rect zona{0, s->y0, kEfbAncho, s->y0 + s->h};
            if (zona.toca(q.origen)) {
                if (!q.z) pedirFormato(*s, q.pf);
                if (s->borraC || s->borraZ) abrir(*s);
            }
        }
        TexCopia& t = destino(q.destino, w, h, formatoCopia(modo));
        t.version = ++versionCopia;
        t.usada = cuadro;
        fbo(t.fbo);
        const GLenum col = GL_COLOR_ATTACHMENT0;
        glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &col);  // se escribe entera
        estadoPlano();
        tijera(false);
        vista(0, 0, w, h);
        for (Superficie* s : {&escena, &taller}) {
            const Rect r = q.origen.corte({0, s->y0, kEfbAncho, s->y0 + (s == &escena ? kEscenaAlto : kTallerAlto)});
            if (r.vacio()) continue;
            const float sx = s->s / float(s->w), sy = s->s / float(s->h);
            const bool filtro = !q.z && (q.filtro[0] || q.filtro[2] || q.filtro[1] != 64);
            const GLuint p = programaCopia(modo, q.z, filtro, q.pf != 1 && !q.z);
            textura(0, q.z ? s->z : s->color, 0);
            usar(p);
            if (filtro) glUniform4f(2, float(q.filtro[0]) / 64.f, float(q.filtro[1]) / 64.f, float(q.filtro[2]) / 64.f, sy);
            const float a = float(q.origen.y1 - q.origen.y0);
            plano(p, float(r.x0) * sx, float(r.y0 - s->y0) * sy, float(r.x1) * sx, float(r.y1 - s->y0) * sy, -1,
                  float(r.y0 - q.origen.y0) / a * 2 - 1, 1, float(r.y1 - q.origen.y0) / a * 2 - 1);
        }
        if (n) n->copias++;
    }
    int anchoVivo = kEfbAncho;  // ancho de la última copia a pantalla
    Copia trasPantalla;         // borrado que espera a que la imagen se muestre
    bool hayTras = false;
    void borrar(const Copia& q) {
        if (!q.borra) return;
        for (Superficie* s : {&escena, &taller}) {
            const Rect zona{0, s->y0, kEfbAncho, s == &escena ? kEscenaAlto : kEfbAlto};
            const Rect r = q.origen.corte(zona);
            if (r.vacio()) continue;
            const bool c = q.borraColor, a = q.borraAlfa && q.pf == 1, z = q.borraZ && s->z;
            if (!c && !a && !z) continue;
            const float alfa = q.pf == 1 ? q.color[3] : 1.f;
            // Después de pedirFormato, que puede convertir la franja y olvidar lo sabido.
            auto anotar = [&] {
                if (s != &taller) return;
                if (c && (a || q.pf != 1)) limpia({r, {q.color[0], q.color[1], q.color[2], alfa}, q.pf == 1, z, q.zBorrado});
                else manchar(r);
            };
            // El juego no siempre usa los 640 de ancho (Skyward Sword: 608). Lo
            // que queda fuera de la copia a pantalla no se ve.
            const bool cubre = r.x0 == 0 && r.x1 >= anchoVivo && r.y0 == zona.y0 && (r.y1 == zona.y1 || (q.xfb && r.y1 >= 440));
            if (cubre && (c || !a)) {
                if (c) {
                    s->borraC = true, s->pf = q.pf;
                    for (int i = 0; i < 3; i++) s->c[i] = q.color[i];
                    s->c[3] = alfa;
                }
                if (z) s->borraZ = true, s->cz = q.zBorrado;
                anotar();
                continue;
            }
            pedirFormato(*s, q.pf);
            abrir(*s);
            const float k = s->s;
            const int x0 = int(std::lround(float(r.x0) * k)), x1 = int(std::lround(float(r.x1) * k));
            const int y0 = int(std::lround(float(r.y0 - s->y0) * k)), y1 = int(std::lround(float(r.y1 - s->y0) * k));
            tijera(true, x0, y0, x1 - x0, y1 - y0);
            glColorMask(c, c, c, a), glDepthMask(z);
            e.glValido = false;
            glClearColor(q.color[0], q.color[1], q.color[2], alfa);
            glClearDepthf(q.zBorrado);
            glClear((c || a ? GL_COLOR_BUFFER_BIT : 0) | (z ? GL_DEPTH_BUFFER_BIT : 0));
            anotar();
        }
    }

    // -------------------------------------------------------- menos pases --
    // El juego pinta cada mapa de luz en la franja, lo copia a su textura y borra el trozo:
    // dos pases de GPU por mapa. Si se sabe que el trozo estaba borrado y nadie más lo mira,
    // pintar en la textura misma da los mismos píxeles con uno (AJ_PASES, docs/DIBUJO.md).
    struct Limpia {  // trozo de la franja que está de un solo color
        Rect r;
        float c[4];
        bool a6, conZ;
        float z;
        bool igual(const Limpia& o) const { return !memcmp(c, o.c, sizeof c) && a6 == o.a6 && conZ == o.conZ && (!conZ || z == o.z); }
    };
    std::vector<Limpia> limpias, partida;
    Superficie directa;
    void manchar(const Rect& r) {
        for (size_t i = 0; i < limpias.size();)
            if (limpias[i].r.toca(r)) limpias[i] = limpias.back(), limpias.pop_back();
            else i++;
    }
    void limpia(const Limpia& l) {
        for (const Limpia& o : limpias)
            if (o.r.contiene(l.r) && o.igual(l)) return;
        for (size_t i = 0; i < limpias.size();)
            if (limpias[i].r.toca(l.r) && (!limpias[i].igual(l) || l.r.contiene(limpias[i].r))) limpias[i] = limpias.back(), limpias.pop_back();
            else i++;
        if (limpias.size() < 128) limpias.push_back(l);
    }
    const Limpia* estaLimpia(const Copia& q) const {
        for (const Limpia& l : limpias)
            if (l.r.contiene(q.origen) && l.a6 == (q.pf == 1)) return &l;
        return nullptr;
    }
    // Borrados de la franja que esperan: juntos caben en un pase.
    std::vector<Copia> esperan;
    void soltarBorrados() {
        for (const Copia& q : esperan) borrar(q);
        esperan.clear();
    }
    void borrarFranja(const Copia& q) {
        if (q.borra) esperan.push_back(q);
    }
    bool chocaConBorrados(const Copia& q) const {
        for (const Copia& o : esperan)
            if (o.origen.toca(q.origen) || (o.pf == 1) != (q.pf == 1)) return true;
        return false;
    }
    // ¿Puede pintarse esta copia en su textura? (lo que depende de ella sola)
    bool copiaDirecta(const Copia& q) const {
        const int m = modoCopia(q);
        return !q.z && !q.mitad && q.borra && q.borraColor && (q.pf != 1 || q.borraAlfa) && (m == 0 || (m == 1 && q.pf != 1)) && !q.filtro[0] && !q.filtro[2] && q.filtro[1] == 64 &&
               q.origen.y0 >= kEscenaAlto && q.origen.y1 <= kEfbAlto && q.origen.x0 >= 0 && q.origen.x1 <= kEfbAncho && !q.origen.vacio() && taller.s == 1 && (taller.pf == 1) == (q.pf == 1) && estaLimpia(q);
    }
    // ¿Y este dibujo?
    bool dibujoDirecto(const Dibujo& d, const Copia& q) const {
        if (!q.origen.contiene(d.toca) || (d.gl.pf == 1) != (q.pf == 1)) return false;
        if (d.gl.dstAlfa) return false;     // con otro Mesa dio otro alfa; los mapas de luz del juego no lo usan
        if (!d.gl.zPrueba) return true;
        if (d.gl.zFunc != 7) return false;  // mira la profundidad de la franja
        if (!d.gl.zEscribe) return true;
        const Limpia* l = estaLimpia(q);    // la escribe: tiene que quedar como estaba
        return l && l->conZ && q.borraZ && l->z == q.zBorrado;
    }
    // Reparte los dibujos de un paso de la franja entre las copias que lo siguen:
    // `de[i]` es la copia en la que se pinta el dibujo i, o -1 si va a la franja.
    void repartir(const Cuadro& c, const std::vector<u32>& dib, const std::vector<u32>& cop, std::vector<int>& de, std::vector<char>& vale) {
        vale.assign(cop.size(), 0), de.assign(dib.size(), -1);
        // Un cambio de formato a mitad reescribe toda la franja, también lo que está borrado.
        for (u32 k : cop)
            if ((c.copias[k].pf == 1) != (taller.pf == 1)) return;
        for (u32 i : dib)
            if ((c.dibujos[i].gl.pf == 1) != (taller.pf == 1)) return;
        for (size_t k = 0; k < cop.size(); k++) vale[k] = copiaDirecta(c.copias[cop[k]]);
        for (size_t i = 0; i < dib.size(); i++) {
            const Dibujo& d = c.dibujos[dib[i]];
            for (int t = 0; t < 8; t++)
                if ((d.texUsadas >> t & 1) && d.tex[t] != ~0u && c.refs[d.tex[t]].copia)
                    for (u32 k : cop)
                        if (c.copias[k].destino == (c.refs[d.tex[t]].copia & 0xFFFFFF)) return vale.assign(cop.size(), 0), de.assign(dib.size(), -1);
            int toca = -1, cuantas = 0;
            for (size_t k = 0; k < cop.size(); k++)
                if (c.copias[cop[k]].origen.toca(d.toca)) toca = int(k), cuantas++;
            if (cuantas == 1 && vale[size_t(toca)] && dibujoDirecto(d, c.copias[cop[size_t(toca)]])) {
                de[i] = toca;
                continue;
            }
            for (size_t k = 0; k < cop.size(); k++)
                if (c.copias[cop[k]].origen.toca(d.toca)) vale[k] = 0;
        }
        std::vector<char> alguno(cop.size(), 0);
        for (int& k : de) {
            if (k >= 0 && !vale[size_t(k)]) k = -1;
            if (k >= 0) alguno[size_t(k)] = 1;
        }
        for (size_t k = 0; k < cop.size(); k++) vale[k] &= alguno[k];
        // El color de partida se apunta ya, antes de tocar nada.
        partida.assign(cop.size(), {});
        for (size_t k = 0; k < cop.size(); k++)
            if (vale[k]) partida[k] = *estaLimpia(c.copias[cop[k]]);
    }
    void pintarDirecta(const Cuadro& c, const Copia& q, const std::vector<u32>& dib, const std::vector<int>& de, int k, int sonda) {
        const Limpia l = partida[size_t(k)];
        const int w = q.origen.x1 - q.origen.x0, h = q.origen.y1 - q.origen.y0;
        TexCopia& t = destino(q.destino, w, h, formatoCopia(modoCopia(q)));
        t.version = ++versionCopia, t.usada = c.numero;
        directa.fbo = t.fbo, directa.color = t.tex, directa.z = 0, directa.w = w, directa.h = h, directa.y0 = taller.y0, directa.s = 1;
        directa.ox = q.origen.x0, directa.oy = q.origen.y0 - taller.y0, directa.pf = q.pf;
        memcpy(directa.c, l.c, sizeof l.c), directa.borraC = true, directa.borraZ = false;
        abrir(directa);
        cronos.hasta(T_PASE, abrioPase);
        for (size_t i = 0; i < dib.size(); i++)
            if (de[i] == k) dibujar(c, c.dibujos[dib[i]], directa, sonda);
        if (n) n->directas++;
        // La franja sigue como estaba; el borrado solo hace falta si pide otra cosa.
        const Limpia pide{q.origen, {q.color[0], q.color[1], q.color[2], q.pf == 1 ? q.color[3] : 1.f}, q.pf == 1, q.borraZ, q.zBorrado};
        if (!estaLimpia(q) || memcmp(pide.c, l.c, sizeof l.c) || (q.borraZ && (!l.conZ || l.z != q.zBorrado))) borrarFranja(q);
    }

    // ------------------------------------------------------- franja repetida --
    // Huella de todo lo que entra en los pasos de la franja; 0 si depende de
    // algo que se dibuja en este mismo cuadro.
    u64 huellaTaller(const Cuadro& c, const PlanCuadro& p) {
        u64 h = 77;
        std::vector<u32> propias;
        for (const Paso& s : p.pasos) {
            if (s.tipo == Paso::COPIA) {
                const Copia& q = c.copias[s.copia];
                if (q.origen.y0 < kEscenaAlto) continue;
                h = huella(&q.origen, sizeof q.origen, h ^ q.destino ^ u64(q.formato) << 32 ^ u64(q.borra) << 40);
                h = huella(q.color, sizeof q.color, h);
                propias.push_back(q.destino);
            }
            if (s.tipo != Paso::TALLER) continue;
            for (u32 i : s.dibujos) {
                const Dibujo& d = c.dibujos[i];
                if (d.malla) h ^= reinterpret_cast<uintptr_t>(d.malla.get()) * 31;
                else {
                    h = huella(c.vtx.data() + d.vtxByte, size_t(d.vtxCuenta) * tamFmt(d.vfmt), h);
                }
                h = huella(&c.claves[d.clave], sizeof(ClaveTev), h);
                h = huella(c.ubo.data() + d.geo, size_t(disposicion(c, d.clave)) * 16, h);
                h = huella(c.ubo.data() + d.pix, sizeof(BloquePix), h);
                h = huella(&d.gl, sizeof d.gl, h);
                h = huella(d.vp, sizeof d.vp, h);
                h = huella(&d.recorte, sizeof(Rect), h);
                for (int t = 0; t < 8; t++) {
                    if (!(d.texUsadas >> t & 1) || d.tex[t] == ~0u) continue;
                    const RefTex& r = c.refs[d.tex[t]];
                    if (r.copia) return 0;
                    h = huella(&r.muestreo, 4, h ^ reinterpret_cast<uintptr_t>(r.img.get()));
                }
            }
        }
        return h | 1;
    }
    bool tallerIntacto(const Cuadro& c, const PlanCuadro& p) {
        static const bool activa = opcion("BIZNAGA_LUZ_CACHE", 1);
        if (!activa || !p.dibujosTaller) return false;
        const u64 h = huellaTaller(c, p);
        bool igual = h && h == hTaller;
        for (auto& [d, v] : tallerDst) {
            auto it = copias.find(d);
            igual &= it != copias.end() && it->second.version == v;
        }
        hTaller = h;
        return igual;
    }
};
Gl g;

void podarCopias(u64 cuadro) {
    for (auto it = g.copias.begin(); it != g.copias.end();) {
        if (it->second.usada + 600 < cuadro) {
            g.soltarTex(it->second);
            it = g.copias.erase(it);
        } else {
            ++it;
        }
    }
}
}  // namespace

void borrarLuego(u32 t, u32 a, u32 b) {
    std::lock_guard<std::mutex> l(cBorrar);
    if (t) borrarTex.push_back(t);
    if (a) borrarBuf.push_back(a);
    if (b) borrarBuf.push_back(b);
}
Malla::~Malla() { borrarLuego(0, vbo, ibo); }
Imagen::~Imagen() { borrarLuego(tex, 0, 0); }

Pintor& pintor() {
    static Pintor p;
    return p;
}

bool Pintor::iniciar(const char* carpeta) {
    if (g.listo) return true;
    g.olvidarEstado();
    GLint al = 64, mb = 0;
    glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &al);
    glGetIntegerv(GL_MAX_UNIFORM_BLOCK_SIZE, &mb);
    alineaUbo = u32(std::max(al, 16));
    // Leer el píxel de destino dentro del pase (la Mali lo tiene en el tile).
    lecturaDst = LD_NADA;
    if (opcion("BIZNAGA_LEER_DST", 1)) {
        if (hayExtension("GL_EXT_shader_framebuffer_fetch")) lecturaDst = LD_EXT;
        else if (hayExtension("GL_ARM_shader_framebuffer_fetch")) lecturaDst = LD_ARM;
    }
    glGenVertexArrays(1, &g.vaoNada);
    glDisable(GL_DITHER);
    glDisable(GL_STENCIL_TEST);
    g.crear(g.escena, kEfbAncho, kEscenaAlto, 0, true);
    g.crear(g.taller, kEfbAncho, kTallerAlto, kEscenaAlto, true);
    g.crear(g.nativa, kEfbAncho, kEscenaAlto, 0, false);
    if (opcion("BIZNAGA_ALTERNA", 1)) {
        g.crear(g.otraEscena, kEfbAncho, kEscenaAlto, 0, true);
        g.crear(g.otraNativa, kEfbAncho, kEscenaAlto, 0, false);
    }
    g.vacia = g.nuevaTex(GL_RGBA8, 1, 1, 1, GL_NEAREST);
    const u32 nada = 0;
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &nada);
    for (auto& j : g.juego) glGenBuffers(3, j.b);
    // Conversión RGB8 <-> RGBA6
    std::string vs = kVsPlano;
    vs.replace(vs.find("uniform vec4 u_uv, u_pos;"), 25, "layout(location = 0) uniform vec4 u_uv; layout(location = 1) uniform vec4 u_pos;");
    for (int a6 = 0; a6 < 2; a6++) {
        std::string f = "#version 320 es\n";
        std::string lee = "texelFetch(t, ivec2(gl_FragCoord.xy), 0)", decl = "layout(binding = 0) uniform highp sampler2D t;\nout highp vec4 o;\n";
        if (lecturaDst == LD_EXT) f += "#extension GL_EXT_shader_framebuffer_fetch : require\n", decl = "inout highp vec4 o;\n", lee = "o";
        if (lecturaDst == LD_ARM) f += "#extension GL_ARM_shader_framebuffer_fetch : require\n", decl = "out highp vec4 o;\n", lee = "gl_LastFragColorARM";
        f += "precision highp float;\nprecision highp int;\nin vec2 v;\n" + decl + "void main() {\n  uvec4 c = uvec4(" + lee + " * 255.0 + 0.5);\n";
        if (a6) {
            f += "  uint n = c.r << 16 | c.g << 8 | c.b;\n  uvec4 s = (uvec4(n) >> uvec4(18u, 12u, 6u, 0u)) & 63u;\n"
                 "  o = vec4(s << 2 | s >> 4) / 255.0;\n";
        } else {
            f += "  uvec4 s = c >> 2;\n  uint n = s.r << 18 | s.g << 12 | s.b << 6 | s.a;\n"
                 "  o = vec4(vec3((uvec3(n) >> uvec3(16u, 8u, 0u)) & 255u) / 255.0, 1.0);\n";
        }
        f += "}\n";
        g.progFmt[a6] = enlazar(vs, f);
    }
    g.progEscala = enlazar(vs, "#version 320 es\nprecision mediump float;\nin highp vec2 v;\nout vec4 o;\nlayout(binding = 0) uniform sampler2D t;\n"
                               "void main() { o = vec4(texture(t, v).rgb, 1.0); }\n");
    if (!g.progFmt[0] || !g.progFmt[1] || !g.progEscala) return false;
    if (hayExtension("GL_EXT_disjoint_timer_query") && opcion("BIZNAGA_RELOJ", 1)) {
        g.begQ = reinterpret_cast<PFNGLBEGINQUERYEXTPROC>(eglGetProcAddress("glBeginQueryEXT"));
        g.endQ = reinterpret_cast<PFNGLENDQUERYEXTPROC>(eglGetProcAddress("glEndQueryEXT"));
        g.getQ = reinterpret_cast<PFNGLGETQUERYOBJECTUI64VEXTPROC>(eglGetProcAddress("glGetQueryObjectui64vEXT"));
        g.hayReloj = g.begQ && g.endQ && g.getQ;
        if (g.hayReloj) glGenQueries(4, g.reloj);
    }
    g.prog.iniciar(carpeta);
    ajustes = ajustesPedidos();
    desdeVertice.buscar();
    if (!desdeVertice.hay()) ajustes &= ~u32(AJ_BASE);
    unirActivo = ajustes & AJ_UNIR;
    static const char* ld[3] = {"no (se copia)", "EXT", "ARM"};
    registro("GPU %s | %s", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    registro("lectura del destino: %s, reloj de GPU: %s, shaders en hilo: %s, alineación UBO %u, bloque máx. %d", ld[lecturaDst],
             g.hayReloj ? "sí" : "no", g.prog.asincrono ? "sí" : "no", alineaUbo, mb);
    registro("envío de dibujos: rango de vértices %s, sin reenlazar %s, menos pases %s, unir %s (BIZNAGA_DIBUJO=%u)", ajustes & AJ_RANGO ? "sí" : "no", ajustes & AJ_BASE ? "sí" : "no",
             ajustes & AJ_PASES ? "sí" : "no", ajustes & AJ_UNIR ? "sí" : "no", ajustes);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g.olvidarEstado();
    g.listo = glGetError() == GL_NO_ERROR;
    return g.listo;
}
void Pintor::cerrar() { g.prog.cerrar(); }
void Pintor::shaders(u32& listos, u32& esperan, u32& preparados) {
    std::lock_guard<std::mutex> l(g.prog.c);
    listos = u32(g.prog.listo.size());
    esperan = u32(g.prog.cola.size() + g.prog.atraso.size());
    preparados = g.prog.preparados;
}

// Compila los shaders de lote que pidió el otro hilo y avisa de los que ya están.
static void atenderLotes() {
    static std::vector<ClaveTev> espera;
    {
        std::lock_guard<std::mutex> l(lotes.c);
        espera.insert(espera.end(), lotes.pedidos.begin(), lotes.pedidos.end());
        lotes.pedidos.clear();
    }
    static const bool ya = opcion("BIZNAGA_SHADERS_ESPERA", 0);
    for (size_t i = 0; i < espera.size();) {
        const ClaveTev& k = espera[i];
        const u64 h = huella(&k, sizeof k);
        GLuint p = g.prog.pedir(k, ya);
        if (!p) {
            std::lock_guard<std::mutex> l(g.prog.c);
            p = g.prog.listo[h];  // FALLO o aún en cola
        }
        if (!p) {
            i++;
            continue;
        }
        {
            std::lock_guard<std::mutex> l(lotes.c);
            lotes.estado[h] = p == Programas::FALLO ? Lotes::FALLO : Lotes::LISTO;
        }
        espera[i] = espera.back(), espera.pop_back();
    }
}

void Pintor::pintar(const std::shared_ptr<Cuadro>& pc) {
    const Cuadro& c = *pc;
    long long paredAntes = ahoraNs();
    double cpuAntes = msCpuHilo();
    for (float& z : msParado) z = 0;
    msParones = msDriver = 0, parones = paronesGpu = 0;
    auto cpuDriver = [&] {  // el reloj de CPU de otro hilo del proceso
        timespec t;
        if (!hiloDriver || clock_gettime(clockid_t(~unsigned(hiloDriver) << 3 | 6), &t)) return 0.;
        return double(t.tv_sec) * 1e3 + double(t.tv_nsec) * 1e-6;
    };
    double driverAntes = cpuDriver();
    const int previo = g.turno;
    bool gpuAcabo = false;
    auto zona = [&](int z) {
        const long long p = ahoraNs();
        const double q = msCpuHilo();
        const double para = std::max(0., double(p - paredAntes) * 1e-6 - (q - cpuAntes)), dr = cpuDriver();
        msParado[z] += float(para);
        bool acaba = false;
        if (!gpuAcabo) {
            GLint v = GL_SIGNALED;
            if (g.juego[previo].f) glGetSynciv(g.juego[previo].f, GL_SYNC_STATUS, 1, nullptr, &v);
            acaba = gpuAcabo = v == GL_SIGNALED;
        }
        if (para > 1) parones++, paronesGpu += acaba, msParones += float(para), msDriver += float(std::min(para, std::max(0., dr - driverAntes)));
        paredAntes = ahoraNs(), cpuAntes = msCpuHilo(), driverAntes = dr;
    };
    {
        std::lock_guard<std::mutex> l(cBorrar);
        if (!borrarTex.empty()) glDeleteTextures(GLsizei(borrarTex.size()), borrarTex.data());
        if (!borrarBuf.empty()) glDeleteBuffers(GLsizei(borrarBuf.size()), borrarBuf.data());
        borrarTex.clear(), borrarBuf.clear();
    }
    glBindVertexArray(0);
    g.olvidarEstado();
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);
    cuenta = {};
    g.n = &cuenta;
    g.ej = ejecucion;
    g.ajustes = ajustes;
    if (g.ej) g.ej->empezar(c.dibujos.size(), c.copias.size());
    auto suerteCopia = [&](u32 i, Suerte q) {
        if (g.ej) g.ej->copia[i] |= q;
    };
    cuenta.mallasFijas = c.mallasFijas, cuenta.mallasNuevas = c.mallasNuevas;
    g.dispCache.assign(c.claves.size(), -1);
    g.progCache.assign(c.claves.size(), 0);
    // Los shaders que faltan se piden de una vez, antes de dibujar.
    for (size_t i = 0; i < c.claves.size(); i++) g.progCache[i] = g.prog.pedir(c.claves[i], false);
    atenderLotes();
    cuenta.unidos = c.unidos;

    cronos.hasta(T_PREPARAR);
    // Datos del cuadro: el juego de búferes que la GPU soltó hace más tiempo.
    g.turno = (g.turno + 1) % Gl::kJuegos;
    Gl::Juego& j = g.juego[g.turno];
    bool libre = true;
    if (j.f) {
        const GLenum r = esperarGpu ? esperarGpu(j.f, 500000000) : glClientWaitSync(j.f, GL_SYNC_FLUSH_COMMANDS_BIT, 500000000);
        libre = r == GL_ALREADY_SIGNALED || r == GL_CONDITION_SATISFIED;
        glDeleteSync(j.f);
        j.f = nullptr;
        if (!libre) {
            if (r == GL_WAIT_FAILED) glGetError();
            if (sinSoltar++ < 5) registro("la GPU no soltó los datos del cuadro (%s): uso memoria nueva", r == GL_TIMEOUT_EXPIRED ? "pasó medio segundo" : "falló la espera");
        }
    }
    // El bloque Geo se enlaza con el tamaño declarado; margen al final.
    const void* src[3] = {c.vtx.data(), c.idx.data(), c.ubo.data()};
    const size_t tam[3] = {c.vtx.size(), c.idx.size() * 2, c.ubo.size()};
    for (int i = 0; i < 3; i++) {
        const GLenum b = i == 2 ? GL_UNIFORM_BUFFER : GL_ARRAY_BUFFER;
        glBindBuffer(b, j.b[i]);
        const size_t pide = tam[i] + kBytesLote + 256;
        // Sin saber si la GPU terminó, un almacén nuevo: el viejo lo conserva el driver
        // hasta que ella acabe con él.
        if (j.cap[i] < pide) j.cap[i] = pide + pide / 2, glBufferData(b, GLsizeiptr(j.cap[i]), nullptr, GL_DYNAMIC_DRAW);
        else if (!libre) glBufferData(b, GLsizeiptr(j.cap[i]), nullptr, GL_DYNAMIC_DRAW);
        if (!tam[i]) continue;
        // Nadie lee ya este búfer: escribir directo, sin copia del driver.
        if (void* d = glMapBufferRange(b, 0, GLsizeiptr(tam[i]), GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT)) {
            memcpy(d, src[i], tam[i]);
            glUnmapBuffer(b);
        } else {
            glBufferSubData(b, 0, GLsizeiptr(tam[i]), src[i]);
        }
        cuenta.bytesSubidos += u32(tam[i]);
    }

    cronos.hasta(T_SUBIR);
    zona(Z_ANTES);
    bool midiendo = false;
    if (g.hayReloj) {
        GLint corte = 0;
        glGetIntegerv(GL_GPU_DISJOINT_EXT, &corte);  // leerlo lo borra
        for (int i = 0; i < 4; i++) {
            if (corte) g.relojMalo[i] = g.relojVivo[i];
            if (!g.relojVivo[i]) continue;
            GLuint ok = 0;
            glGetQueryObjectuiv(g.reloj[i], GL_QUERY_RESULT_AVAILABLE, &ok);
            if (!ok) continue;
            GLuint64 ns = 0;
            g.getQ(g.reloj[i], GL_QUERY_RESULT, &ns);
            g.relojVivo[i] = false;
            // El reloj de la Mali devuelve a veces un número absurdo, y tras un salto de
            // frecuencia o un ahorro de energía avisa de que no vale.
            if (ns && ns < 1000000000ull && !g.relojMalo[i]) msGpu = double(ns) * 1e-6, msGpuCuadro = g.relojCuadro[i], msGpuModo = g.relojModo[i], msGpuMedidas++;
            g.relojMalo[i] = false;
        }
        if (!g.relojVivo[g.relojI]) g.begQ(GL_TIME_ELAPSED_EXT, g.reloj[g.relojI]), midiendo = true, g.relojCuadro[g.relojI] = c.numero, g.relojModo[g.relojI] = modoSonda;
    }

    zona(Z_RELOJ);
    if (g.hayTras) g.borrar(g.trasPantalla), g.hayTras = false;
    // La resolución solo cambia cuando el cuadro empieza borrado: así nunca
    // queda contenido de otra escala.
    const float pedida = modoSonda == SO_MEDIA ? .5f : std::clamp(escalaPedida, .25f, 1.f);
    if (g.escena.borraC && g.escena.borraZ) g.escena.s = pedida, g.girar(g.escena, g.otraEscena);

    cronos.hasta(T_FIN);
    const PlanCuadro p = planificar(c);
    const bool saltaTaller = g.tallerIntacto(c, p);
    cronos.hasta(T_PLAN);
    cuenta.taller = p.dibujosTaller;
    cuenta.copiasOmitidas = p.omitidas;
    if (!saltaTaller) g.tallerDst.clear();
    int pfVisto = g.escena.pf;
    bool conHud = false;
    static const bool hudNitido = opcion("BIZNAGA_HUD_NITIDO", 1);
    const bool menosPases = ajustes & Pintor::AJ_PASES;
    std::vector<u32> cop;    // copias que siguen al último paso de la franja
    std::vector<int> de;     // en cuál se pinta cada dibujo suyo
    std::vector<char> vale;  // cuáles se pintan directamente
    size_t pasoFranja = 0;
    int enZona = Z_ESCENA;
    for (size_t i = 0; i < p.pasos.size(); i++) {
        const Paso& s = p.pasos[i];
        const int esta = s.tipo == Paso::COPIA ? Z_COPIAS : s.tipo == Paso::TALLER ? Z_FRANJA : conHud ? Z_HUD : Z_ESCENA;
        if (esta != enZona) zona(enZona), enZona = esta;
        // Aplazado: los borrados de varias copias seguidas van en un solo pase.
        if (!g.esperan.empty() && (s.tipo != Paso::COPIA || c.copias[s.copia].origen.y0 < kEscenaAlto || g.chocaConBorrados(c.copias[s.copia]))) g.soltarBorrados(), cronos.hasta(T_COPIA);
        if (s.tipo == Paso::COPIA) {
            const Copia& q = c.copias[s.copia];
            const bool franja = q.origen.y0 >= kEscenaAlto;
            if (franja && !saltaTaller && i > pasoFranja && i - pasoFranja <= vale.size() && vale[i - pasoFranja - 1]) {
                g.pintarDirecta(c, q, p.pasos[pasoFranja].dibujos, de, int(i - pasoFranja - 1), modoSonda);
                suerteCopia(s.copia, SU_HECHO);
                g.tallerDst.emplace_back(q.destino, g.copias[q.destino].version);
                continue;
            }
            if (franja && saltaTaller) {
                cuenta.copiasOmitidas++;
                suerteCopia(s.copia, SU_FRANJA_IGUAL);
                continue;
            }
            if (q.xfb) {
                const float kx = g.escena.s / float(g.escena.w), ky = g.escena.s / float(g.escena.h);
                const Rect r = q.origen.corte({0, 0, kEfbAncho, kEscenaAlto});
                g.pedirFormato(conHud ? g.nativa : g.escena, q.pf);
                if (conHud) salida = {g.nativa.color, float(r.x0) / 640.f, float(r.y0) / 456.f, float(r.x1) / 640.f, float(r.y1) / 456.f};
                else {
                    if (g.escena.borraC || g.escena.borraZ) g.abrir(g.escena);
                    salida = {g.escena.color, float(r.x0) * kx, float(r.y0) * ky, float(r.x1) * kx, float(r.y1) * ky};
                }
                if (r.x0 == 0 && r.x1 >= 512) g.anchoVivo = r.x1;
                // La profundidad ya no se lee: que la GPU no la escriba.
                if (q.borra && q.borraZ && g.e.fbo == g.escena.fbo) {
                    const GLenum z = GL_DEPTH_ATTACHMENT;
                    glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &z);
                }
                // `salida` es la propia escena y aún no se ha presentado: el
                // borrado espera al cuadro siguiente.
                g.trasPantalla = q, g.hayTras = q.borra;
                suerteCopia(s.copia, SU_HECHO);
                continue;
            }
            if (!s.omitida && !(modoSonda == SO_SIN_COPIAS && !franja)) {
                g.copiar(q, c.numero);
                suerteCopia(s.copia, SU_HECHO);
                if (franja) g.tallerDst.emplace_back(q.destino, g.copias[q.destino].version);
            } else suerteCopia(s.copia, s.omitida ? SU_SOBRA : SU_SONDA);
            if (franja && menosPases) g.borrarFranja(q);
            else g.borrar(q);
            cronos.hasta(T_COPIA);
            continue;
        }
        Superficie* sup = s.tipo == Paso::TALLER ? &g.taller : &g.escena;
        if (s.tipo == Paso::TALLER && saltaTaller) {
            if (g.ej)
                for (u32 i : s.dibujos) g.ej->dibujo[i] |= SU_FRANJA_IGUAL;
            continue;
        }
        const bool enFranja = s.tipo == Paso::TALLER;
        if (enFranja) {
            vale.clear(), de.clear();
            if (menosPases) {
                cop.clear(), pasoFranja = i;
                for (size_t j2 = i + 1; j2 < p.pasos.size() && p.pasos[j2].tipo == Paso::COPIA && c.copias[p.pasos[j2].copia].origen.y0 >= kEscenaAlto; j2++) cop.push_back(p.pasos[j2].copia);
                g.repartir(c, s.dibujos, cop, de, vale);
                for (size_t k = 0; k < cop.size(); k++)
                    if (p.pasos[i + 1 + k].omitida && vale[k]) {  // nadie la lee: por el camino de siempre
                        vale[k] = 0;
                        for (int& x : de) x = x == int(k) ? -1 : x;
                    }
            }
        }
        const bool corta = int(i) == p.pasoHud && hudNitido && g.escena.s < .999f;
        for (u32 k = 0; k < s.dibujos.size(); k++) {
            if (corta && k == p.desdeHud) {
                // La escena, ampliada; el HUD encima, a resolución completa.
                // Ampliar interpola: antes, cada canal en su sitio. En el formato
                // contrario los bits de un canal ocupan otro y saldría ruido.
                g.pedirFormato(g.escena, c.dibujos[s.dibujos[k]].gl.pf);
                if (g.escena.borraC || g.escena.borraZ) g.abrir(g.escena);
                zona(enZona), enZona = Z_HUD;
                g.girar(g.nativa, g.otraNativa);
                g.nativa.borraC = g.nativa.borraZ = false;
                g.fbo(g.nativa.fbo);
                const GLenum col = GL_COLOR_ATTACHMENT0;
                glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &col);
                g.estadoPlano();
                g.tijera(false);
                g.vista(0, 0, kEfbAncho, kEscenaAlto);
                g.textura(0, g.escena.color, 0);
                g.plano(g.progEscala, 0, 0, g.escena.s, g.escena.s, -1, -1, 1, 1);
                g.nativa.pf = g.escena.pf;
                sup = &g.nativa;
                conHud = true;
            }
            if (enFranja && !de.empty() && de[k] >= 0) continue;  // va en su textura
            const Dibujo& d = c.dibujos[s.dibujos[k]];
            if (sup == &g.escena && (d.gl.pf == 1) != (pfVisto == 1)) pfVisto = d.gl.pf;
            g.pedirFormato(*sup, d.gl.pf);
            g.abrir(*sup);
            cronos.hasta(T_PASE, g.abrioPase);
            g.dibujar(c, d, *sup, modoSonda);
        }
    }
    g.soltarBorrados();
    zona(enZona);
    // Cambios de formato que el juego pidió y no hicieron falta.
    int cambios = 0, ant = -1;
    for (const Dibujo& d : c.dibujos) {
        if (ant >= 0 && (d.gl.pf == 1) != (ant == 1)) cambios++;
        ant = d.gl.pf;
    }
    cuenta.formatosEvitados = u32(std::max(0, cambios - int(cuenta.formatosHechos)));

    if (midiendo) {
        g.endQ(GL_TIME_ELAPSED_EXT);
        g.relojVivo[g.relojI] = true;
        g.relojI = (g.relojI + 1) % 4;
    }
    j.f = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (c.numero % 64 == 0) podarCopias(c.numero);
    // Dejar GL neutro para la presentación.
    glBindVertexArray(0);
    for (int i = 0; i < 8; i++) glBindSampler(i, 0);
    glDisable(GL_SCISSOR_TEST), glDisable(GL_BLEND), glDisable(GL_DEPTH_TEST), glDisable(GL_CULL_FACE);
    glColorMask(1, 1, 1, 1), glDepthMask(GL_TRUE);
    glActiveTexture(GL_TEXTURE0);
    g.olvidarEstado();
    cronos.hasta(T_FIN);
    zona(Z_FINAL);
    g.n = nullptr, g.ej = nullptr;
}

void Pintor::leer(std::vector<u8>& px, int& w, int& h) {
    w = kEfbAncho, h = kEscenaAlto;
    px.resize(size_t(w) * h * 4);
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, salida.tex ? salida.tex : g.escena.color, 0);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glDeleteFramebuffers(1, &f);
    g.olvidarEstado();
}
u32 Pintor::texturaCopia(u32 dir, int* w, int* h) {
    auto it = g.copias.find((dir & 0x1FFFFFFF) >> 5);
    if (it == g.copias.end()) return 0;
    if (w) *w = it->second.w;
    if (h) *h = it->second.h;
    return it->second.tex;
}
void Pintor::olvidarProgramas() {
    std::lock_guard<std::mutex> l(g.prog.c);
    for (auto& [h, p] : g.prog.listo)
        if (p && p != Programas::FALLO) glDeleteProgram(p);
    g.prog.listo.clear();
    lotes.olvidar();
}
void Pintor::olvidar() {
    for (auto& [k, t] : g.copias) g.soltarTex(t);
    g.copias.clear();
    for (Superficie* s : {&g.escena, &g.taller}) {
        s->borraC = s->borraZ = true, s->pf = 0, s->cz = 1;
        s->c[0] = s->c[1] = s->c[2] = 0, s->c[3] = 1;
    }
    g.hTaller = 0;
    g.limpias.clear(), g.esperan.clear();
    g.tallerDst.clear();
    g.hayTras = false, g.anchoVivo = kEfbAncho;
}
}  // namespace bz

extern "C" void biznaga_cuenta(BiznagaCuenta* o) { *o = bz::pintor().cuenta; }
