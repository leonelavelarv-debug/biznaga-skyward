#include "banco.h"

#include "lotes.h"

#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <string.h>
#include <sys/resource.h>

#include <algorithm>
#include <functional>
#include <string>
#include <unordered_set>

namespace bz {
Cronos cronos;
Banco banco;
DesdeVertice desdeVertice;
void DesdeVertice::buscar() {
    auto pide = [](const char* a, const char* b) {
        auto f = eglGetProcAddress(a);
        return f ? f : eglGetProcAddress(b);
    };
    dibujar = reinterpret_cast<decltype(dibujar)>(pide("glDrawElementsBaseVertex", "glDrawElementsBaseVertexEXT"));
    rango = reinterpret_cast<decltype(rango)>(pide("glDrawRangeElementsBaseVertex", "glDrawRangeElementsBaseVertexEXT"));
}

namespace {
void usoHilo(long& u, long& s) {  // microsegundos en el programa y en el núcleo
    rusage r = {};
    getrusage(RUSAGE_THREAD, &r);
    u = r.ru_utime.tv_sec * 1000000L + r.ru_utime.tv_usec, s = r.ru_stime.tv_sec * 1000000L + r.ru_stime.tv_usec;
}

// Un cuadro parecido a los del juego, pero con triángulos que no pintan casi nada: lo que se
// mide es la CPU. Tres bloques de constantes, una textura y vértices de 24 bytes, como allí.
struct Ensayo {
    static constexpr int kDib = 600, kVtx = 24, kIdx = 36, kMallas = 64, kPases = 60, kVueltas = 3, kGeo = 256;
    GLuint vbo[kVueltas], ibo[kVueltas], ubo[kVueltas], mv[kMallas], mi[kMallas], atlasV, atlasI, vao = 0, tex[8], prog[8] = {}, progJunto = 0, fbo = 0, color = 0, z = 0,
           peq[kPases / 2], peqTex[kPases / 2];
    GLsync valla[kVueltas] = {};
    std::vector<float> vtx;
    std::vector<u16> idx, idxJunto;
    std::vector<u8> geo;
    int v = 0;
    bool bien = false;
    struct Vtx { float p[4]; s16 uv[2]; u8 c[4]; };

    static GLuint programa(const std::string& vs, const std::string& fs) {
        GLuint p = glCreateProgram();
        for (int i = 0; i < 2; i++) {
            const GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
            const char* t = (i ? fs : vs).c_str();
            glShaderSource(s, 1, &t, nullptr), glCompileShader(s), glAttachShader(p, s), glDeleteShader(s);
        }
        glLinkProgram(p);
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) glDeleteProgram(p), p = 0;
        return p;
    }
    GLuint textura(int w, int h, GLenum f) {
        GLuint t;
        glGenTextures(1, &t), glBindTexture(GL_TEXTURE_2D, t), glTexStorage2D(GL_TEXTURE_2D, 1, f, w, h);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST), glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        return t;
    }
    Ensayo() {
        glGenVertexArrays(1, &vao), glBindVertexArray(vao);
        glEnableVertexAttribArray(0), glVertexAttribFormat(0, 4, GL_FLOAT, GL_FALSE, 0), glVertexAttribBinding(0, 0);
        glEnableVertexAttribArray(1), glVertexAttribFormat(1, 2, GL_SHORT, GL_FALSE, 16), glVertexAttribBinding(1, 0);
        glEnableVertexAttribArray(2), glVertexAttribFormat(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 20), glVertexAttribBinding(2, 0);
        // Geometría: cada dibujo, 24 vértices y 12 triángulos diminutos.
        vtx.resize(size_t(kDib) * kVtx * 6);
        for (int i = 0; i < kDib * kVtx; i++) {
            Vtx x = {{float(i % 7) * 1e-4f, float(i % 5) * 1e-4f, 0, float(i / kVtx % 50)}, {s16(i), s16(i * 3)}, {255, u8(i), 0, 255}};
            memcpy(vtx.data() + size_t(i) * 6, &x, 24);
        }
        for (int d = 0; d < kDib; d++)
            for (int i = 0; i < kIdx; i++) idx.push_back(u16((i * 5 + i / 3) % kVtx)), idxJunto.push_back(u16(idx.back() + d % 50 * kVtx));
        geo.resize(size_t(kDib) * kGeo);
        for (size_t i = 0; i + 4 <= geo.size(); i += 4) {
            const float f = i % 80 == 0 ? 1.f : 0.f;
            memcpy(geo.data() + i, &f, 4);
        }
        glGenBuffers(kVueltas, vbo), glGenBuffers(kVueltas, ibo), glGenBuffers(kVueltas, ubo);
        for (int i = 0; i < kVueltas; i++) {
            glBindBuffer(GL_ARRAY_BUFFER, vbo[i]), glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(vtx.size() * 4), nullptr, GL_DYNAMIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, ibo[i]), glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(idx.size() * 2), nullptr, GL_DYNAMIC_DRAW);
            glBindBuffer(GL_UNIFORM_BUFFER, ubo[i]), glBufferData(GL_UNIFORM_BUFFER, GLsizeiptr(geo.size() + 16384), nullptr, GL_DYNAMIC_DRAW);
        }
        glGenBuffers(kMallas, mv), glGenBuffers(kMallas, mi);
        for (int i = 0; i < kMallas; i++) {
            glBindBuffer(GL_ARRAY_BUFFER, mv[i]), glBufferData(GL_ARRAY_BUFFER, kVtx * 24, vtx.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ARRAY_BUFFER, mi[i]), glBufferData(GL_ARRAY_BUFFER, kIdx * 2, idx.data(), GL_STATIC_DRAW);
        }
        glGenBuffers(1, &atlasV), glGenBuffers(1, &atlasI);
        glBindBuffer(GL_ARRAY_BUFFER, atlasV), glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(vtx.size() * 4), vtx.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, atlasI), glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(idx.size() * 2), idx.data(), GL_STATIC_DRAW);
        const std::string cab = "#version 320 es\nprecision highp float;\n";
        for (int i = 0; i < 9; i++) {
            const bool junto = i == 8;  // la ranura del vértice elige sus matrices
            const std::string g = junto ? "g[int(p.w) * 16 + " : "g[";
            const std::string vs = cab + "layout(location = 0) in vec4 p; layout(location = 1) in vec2 uv; layout(location = 2) in vec4 c;\nout vec2 v; out vec4 k;\n" +
                                   "layout(std140, binding = 0) uniform Geo { vec4 g[" + (junto ? "800" : "16") + "]; };\nlayout(std140, binding = 2) uniform Luz { vec4 l[16]; };\nvoid main() { vec4 q = vec4(p.xyz, 1.0);\n" +
                                   "gl_Position = vec4(dot(" + g + "0], q), dot(" + g + "1], q), dot(" + g + "2], q), 1.0); v = uv * 0.01 + " + g + "4].xy; k = c + l[3]; }\n";
            const std::string fs = cab + "in vec2 v; in vec4 k; out vec4 o; layout(binding = 0) uniform sampler2D t;\nlayout(std140, binding = 1) uniform Pix { vec4 x[16]; };\n" +
                                   "void main() { o = texture(t, v) * k + x[" + std::to_string(i) + "]; }\n";
            (junto ? progJunto : prog[i]) = programa(vs, fs);
        }
        for (auto& t : tex) t = textura(8, 8, GL_RGBA8);
        color = textura(640, 456, GL_RGBA8), z = textura(640, 456, GL_DEPTH_COMPONENT24);
        glGenFramebuffers(1, &fbo), glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, z, 0);
        glGenFramebuffers(kPases / 2, peq);
        for (int i = 0; i < kPases / 2; i++) {
            peqTex[i] = textura(32, 32, GL_RGBA8);
            glBindFramebuffer(GL_FRAMEBUFFER, peq[i]), glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, peqTex[i], 0);
        }
        bien = progJunto && glGetError() == GL_NO_ERROR;
        for (GLuint p : prog) bien &= p != 0;
    }
    ~Ensayo() {
        for (auto& s : valla) if (s) glClientWaitSync(s, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000), glDeleteSync(s);
        glBindFramebuffer(GL_FRAMEBUFFER, 0), glUseProgram(0), glBindVertexArray(0);
        glDeleteBuffers(kVueltas, vbo), glDeleteBuffers(kVueltas, ibo), glDeleteBuffers(kVueltas, ubo), glDeleteBuffers(kMallas, mv), glDeleteBuffers(kMallas, mi);
        glDeleteBuffers(1, &atlasV), glDeleteBuffers(1, &atlasI), glDeleteVertexArrays(1, &vao);
        glDeleteFramebuffers(1, &fbo), glDeleteFramebuffers(kPases / 2, peq), glDeleteTextures(1, &color), glDeleteTextures(1, &z), glDeleteTextures(8, tex), glDeleteTextures(kPases / 2, peqTex);
        for (GLuint p : prog) glDeleteProgram(p);
        glDeleteProgram(progJunto);
        glBindTexture(GL_TEXTURE_2D, 0), glDisable(GL_SCISSOR_TEST), glDisable(GL_DEPTH_TEST), glDepthMask(GL_TRUE);
        glGetError();
    }
    static void subir(GLenum b, GLuint n, const void* p, size_t t) {
        glBindBuffer(b, n);
        if (void* d = glMapBufferRange(b, 0, GLsizeiptr(t), GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT)) memcpy(d, p, t), glUnmapBuffer(b);
    }
    void ligarVtx(GLuint b, u32 desp) { glBindVertexBuffer(0, b, GLintptr(desp), 24); }
    void ligarIdx(GLuint b) { glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b); }
    void bloque(int i, u32 pos, u32 t) { glBindBufferRange(GL_UNIFORM_BUFFER, GLuint(i), ubo[v], GLintptr(pos), GLsizeiptr(t)); }

    // Devuelve los microsegundos de CPU de un cuadro con esas órdenes.
    double cuadro(const std::function<void()>& ordenes, bool junto) {
        v = (v + 1) % kVueltas;
        if (valla[v]) glClientWaitSync(valla[v], GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000), glDeleteSync(valla[v]), valla[v] = nullptr;
        glBindVertexArray(0);
        subir(GL_ARRAY_BUFFER, vbo[v], vtx.data(), vtx.size() * 4);
        subir(GL_ARRAY_BUFFER, ibo[v], (junto ? idxJunto : idx).data(), idx.size() * 2);
        subir(GL_UNIFORM_BUFFER, ubo[v], geo.data(), geo.size());
        const double t0 = msCpuHilo();
        glBindVertexArray(vao);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glDisable(GL_SCISSOR_TEST), glDepthMask(GL_TRUE), glEnable(GL_DEPTH_TEST);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glViewport(0, 0, 640, 456), glEnable(GL_SCISSOR_TEST), glScissor(0, 0, 8, 8);
        glUseProgram(junto ? progJunto : prog[0]);
        glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, tex[0]);
        bloque(0, 0, junto ? 12800 : kGeo), bloque(1, 0, 256), bloque(2, 256, 256);
        ligarVtx(vbo[v], 0), ligarIdx(ibo[v]);
        ordenes();
        valla[v] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        glFlush();
        return (msCpuHilo() - t0) * 1e3;
    }
    double medir(const std::function<void()>& f, bool junto = false) {
        double m[9];
        for (int i = 0; i < 4; i++) cuadro(f, junto);
        for (double& x : m) x = cuadro(f, junto);
        std::sort(m, m + 9);
        return m[4];
    }
};
}  // namespace

void bancoDriver() {
    Ensayo e;
    if (!e.bien) return registro("[banco] no pude preparar el ensayo del driver");
    constexpr int N = Ensayo::kDib;
    constexpr GLenum U16 = GL_UNSIGNED_SHORT;
    auto en = [](int i) { return reinterpret_cast<const void*>(uintptr_t(i) * Ensayo::kIdx * 2); };
    const double vacio = e.medir([] {});
    double antes = 0;
    auto di = [&](const char* q, double us, int n) {
        const double x = (us - vacio) / n;
        registro("[banco] %-58s %6.1f us cada uno%s", q, x, n == N && antes > 0 ? (" (" + std::to_string(int((x / antes - 1) * 100)) + " %)").c_str() : "");
        return x;
    };
    registro("[banco] lo que cuesta en la CPU cada orden de dibujo (%d por cuadro; un cuadro vacío, %.0f us)", N, vacio);
    di("dibujar siempre lo mismo", e.medir([&] { for (int i = 0; i < N; i++) glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, nullptr); }), N);
    auto suelto = [&](int i) { e.ligarVtx(e.vbo[e.v], u32(i) * Ensayo::kVtx * 24); };
    auto geo = [&](int i) { e.bloque(0, u32(i) * Ensayo::kGeo, Ensayo::kGeo); };
    di("otros vértices cada vez", e.medir([&] { for (int i = 0; i < N; i++) suelto(i), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, en(i)); }), N);
    antes = di("otros vértices y otra matriz: como ahora", e.medir([&] { for (int i = 0; i < N; i++) geo(i), suelto(i), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, en(i)); }), N);
    di("  diciendo qué vértices usa", e.medir([&] { for (int i = 0; i < N; i++) geo(i), suelto(i), glDrawRangeElements(GL_TRIANGLES, 0, Ensayo::kVtx - 1, Ensayo::kIdx, U16, en(i)); }), N);
    if (desdeVertice.hay()) di("  sin volver a enlazar los vértices", e.medir([&] { for (int i = 0; i < N; i++) geo(i), desdeVertice.dibujar(GL_TRIANGLES, Ensayo::kIdx, U16, en(i), i * Ensayo::kVtx); }), N);
    if (desdeVertice.hay()) di("  las dos cosas", e.medir([&] { for (int i = 0; i < N; i++) geo(i), desdeVertice.rango(GL_TRIANGLES, 0, Ensayo::kVtx - 1, Ensayo::kIdx, U16, en(i), i * Ensayo::kVtx); }), N);
    di("  y otra textura", e.medir([&] { for (int i = 0; i < N; i++) geo(i), suelto(i), glBindTexture(GL_TEXTURE_2D, e.tex[i & 7]), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, en(i)); }), N);
    di("  y otros colores (bloque de píxeles)", e.medir([&] { for (int i = 0; i < N; i++) geo(i), e.bloque(1, u32(i) * 256, 256), suelto(i), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, en(i)); }), N);
    di("  y otro shader", e.medir([&] { for (int i = 0; i < N; i++) geo(i), suelto(i), glUseProgram(e.prog[i & 7]), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, en(i)); }), N);
    di("malla fija, cada una en su búfer: como ahora", e.medir([&] { for (int i = 0; i < N; i++) geo(i), e.ligarVtx(e.mv[i & 63], 0), e.ligarIdx(e.mi[i & 63]), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, nullptr); }), N);
    if (desdeVertice.hay()) di("malla fija, todas en un búfer", e.medir([&] { e.ligarVtx(e.atlasV, 0), e.ligarIdx(e.atlasI); for (int i = 0; i < N; i++) geo(i), desdeVertice.rango(GL_TRIANGLES, 0, Ensayo::kVtx - 1, Ensayo::kIdx, U16, en(i), i * Ensayo::kVtx); }), N);
    if (desdeVertice.hay()) di("de 50 en 50, cada vértice con su matriz", e.medir([&] { for (int i = 0; i < N; i += 50) e.bloque(0, u32(i) * Ensayo::kGeo, 12800), desdeVertice.rango(GL_TRIANGLES, 0, 50 * Ensayo::kVtx - 1, 50 * Ensayo::kIdx, U16, en(i), i * Ensayo::kVtx); }, true), N);
    antes = 0;
    constexpr int P = Ensayo::kPases;
    di("cambiar de pase (ida y vuelta entre escena y textura)", e.medir([&] {
        for (int i = 0; i < P; i++) {
            glBindFramebuffer(GL_FRAMEBUFFER, i & 1 ? e.fbo : e.peq[i / 2]);
            glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, nullptr);
        }
    }), P);
    di("copiar la escena a una textura, con glBlitFramebuffer", e.medir([&] {
        for (int i = 0; i < P / 2; i++) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, e.peq[i]), glBlitFramebuffer(0, 0, 32, 32, 0, 0, 32, 32, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, e.fbo), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, nullptr);
        }
    }), P / 2);
    di("copiar la escena a una textura, sin cambiar de pase", e.medir([&] {
        for (int i = 0; i < P / 2; i++) glBindTexture(GL_TEXTURE_2D, e.peqTex[i]), glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, 32, 32), glDrawElements(GL_TRIANGLES, Ensayo::kIdx, U16, nullptr);
    }), P / 2);
    if (const GLenum x = glGetError()) registro("[banco] GL dio el error %x: las cifras pueden no valer", x);
}

Parecidos parecidos(const Cuadro& c, const PlanCuadro& p) {
    Parecidos r;
    auto h = [](const Dibujo& d, bool conLuz) {
        u64 x = huella(&d.gl, sizeof d.gl, d.clave * 31ull + d.vfmt);
        x = huella(d.vp, sizeof d.vp, x), x = huella(&d.recorte, sizeof d.recorte, x), x = huella(d.tex, sizeof d.tex, x);
        return x ^ (u64(d.pix) << 20) ^ (conLuz ? u64(d.luz) << 40 : 0) ^ d.primitiva;
    };
    for (const Paso& s : p.pasos) {
        if (s.tipo == Paso::COPIA) {
            if (!c.copias[s.copia].xfb) (c.copias[s.copia].origen.y0 >= kEscenaAlto ? r.copiasFranja : r.copiasEscena)++;
            continue;
        }
        std::unordered_set<u64> g, go;
        u64 a = 0;
        bool am = false;
        for (u32 i : s.dibujos) {
            const Dibujo& d = c.dibujos[i];
            const u64 x = h(d, true);
            const bool m = bool(d.malla);
            (m ? r.mallas : r.sueltos)++;
            if (x == a && m == am) (m ? r.unirMallas : r.unirSueltos)++;
            a = x, am = m;
            g.insert(x);
            // Opaco y con profundidad: el orden entre ellos no cambia la imagen, salvo empates.
            if (!d.gl.mezcla && !d.gl.logica && d.gl.zPrueba && d.gl.zEscribe) r.opacos++, go.insert(x);
        }
        r.grupos += u32(g.size()), r.gruposOpacos += u32(go.size());
    }
    return r;
}

static constexpr u32 kAjuste[] = {0, Pintor::AJ_TODO & ~u32(Pintor::AJ_UNIR), Pintor::AJ_TODO};

void Banco::iniciar() {
    activo = opcion("BIZNAGA_BANCO", 0) != 0;
    if (!activo) return;
    if (opcion("BIZNAGA_BANCO", 0) > 1) {
        registro("[banco] midiendo el driver: la pantalla tarda unos segundos en seguir");
        bancoDriver();
    }
    usoHilo(usr0, sis0);
}
void Banco::antesDePintar(const Cuadro& c) {
    if (!activo) return;
    if (++enTurno > 20) enTurno = 1, ajuste = (ajuste + 1) % kTurnos;
    pintor().ajustes = desdeVertice.hay() ? kAjuste[ajuste] : kAjuste[ajuste] & ~u32(Pintor::AJ_BASE);
    unirActivo = kAjuste[ajuste] & Pintor::AJ_UNIR;  // se nota unos cuadros después
    cronos.mide = false;
    // Por vistos y no por número: con el salto de dibujo solo llegan los pares o los impares.
    if (++vistos % 8 == 0) {
        cronos.empezar();
        if (vistos % 64 == 0) {
            const Parecidos q = parecidos(c, planificar(c));
            for (size_t i = 0; i < sizeof q / 4; i++) reinterpret_cast<u32*>(&p)[i] += reinterpret_cast<const u32*>(&q)[i];
            nParecidos++;
            cronos.antes = tic();
        }
    }
    // El cuadro más cargado de la partida, en texto: qué se dibuja y qué se copia.
    if (c.dibujos.size() > maxDibujos + maxDibujos / 20 && c.dibujos.size() > 300 && c.numero > 600) {
        maxDibujos = u32(c.dibujos.size());
        const std::string r = std::string(opcionTexto("TUNA_GAMEDIR", ".")) + "/cuadro.txt";
        if (FILE* f = fopen(r.c_str(), "w")) volcar(c, f), fclose(f);
        enTurno = 0, cronos.mide = false;
    }
    cpu0 = msCpuHilo();
}
void Banco::despuesDePintar(const Cuadro& c, const BiznagaCuenta& q) {
    if (!activo) return;
    const double ms = msCpuHilo() - cpu0;
    // Los primeros de cada turno aún cargan con el anterior, y los cronometrados gastan de más.
    const bool suyo = c.conLotes == bool(kAjuste[ajuste] & Pintor::AJ_UNIR);
    if (enTurno > 3 && suyo && !cronos.mide && q.dibujos + q.unidos > 300) suma[ajuste].ms += ms, suma[ajuste].dibujos += q.dibujos + q.unidos, suma[ajuste].n++;
    cronos.mide = false;
}
void Banco::informe() {
    if (!activo) return;
    static const char* n[kTurnos] = {"como antes", "sin unir", "todo"};
    std::string l;
    char b[200];
    for (int i = 0; i < kTurnos; i++) {
        total[i].ms += suma[i].ms, total[i].dibujos += suma[i].dibujos, total[i].n += suma[i].n;
        if (suma[i].n) snprintf(b, sizeof b, "%s%s %.1f ms con %.0f", l.empty() ? "" : " | ", n[i], suma[i].ms / suma[i].n, suma[i].dibujos / suma[i].n), l += b;
        suma[i] = {};
    }
    if (!l.empty()) registro("[banco] CPU de dibujar: %s dibujos", l.c_str());
    l.clear();
    for (int i = 0; i < kTurnos; i++)
        if (total[i].n) snprintf(b, sizeof b, "%s%s %.2f us por dibujo (%u cuadros)", l.empty() ? "" : " | ", n[i], total[i].ms * 1e3 / total[i].dibujos, total[i].n), l += b;
    if (!l.empty()) registro("[banco] en total: %s", l.c_str());
    if (cronos.cuadros) {
        static const char* t[T_TOTAL] = {"preparar", "subir datos", "ordenar", "abrir pases", "copias", "estado", "shader", "texturas", "constantes", "vértices", "dibujo que abre pase", "dibujo suelto", "dibujo de malla", "cerrar"};
        const double ms = nsPorTic() * 1e-6 / cronos.cuadros;
        double s = 0;
        l.clear();
        for (int i = 0; i < T_TOTAL; i++) {
            s += cronos.t[i] * ms;
            snprintf(b, sizeof b, "%s%s %.1f (%u)", i ? " | " : "", t[i], cronos.t[i] * ms, cronos.veces[i] / cronos.cuadros), l += b;
        }
        registro("[banco] un cuadro, %.1f ms: %s", s, l.c_str());
        cronos = {};
    }
    if (nParecidos) {
        const double k = 1.0 / nParecidos;
        registro("[banco] sueltos %.0f (%.0f seguidos que solo cambian de matriz), mallas %.0f (%.0f), %.0f estados distintos; opacos %.0f en %.0f estados; copias de franja %.0f, de escena %.0f", p.sueltos * k,
                 p.unirSueltos * k, p.mallas * k, p.unirMallas * k, p.grupos * k, p.opacos * k, p.gruposOpacos * k, p.copiasFranja * k, p.copiasEscena * k);
        p = {}, nParecidos = 0;
    }
    long u, s;
    usoHilo(u, s);
    registro("[banco] CPU del hilo de dibujo: %.0f %% en el programa y el driver, %.0f %% en el núcleo", 100. * double(u - usr0) / double(std::max(1L, u + s - usr0 - sis0)), 100. * double(s - sis0) / double(std::max(1L, u + s - usr0 - sis0)));
    usr0 = u, sis0 = s;
}
}  // namespace bz
