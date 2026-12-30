// Lectura de la pantalla para el diagnóstico: el framebuffer 0 reducido en la GPU y traído
// con tres PBO y sus vallas. Nunca espera: si los tres están ocupados, la muestra se pierde.
#include <GLES3/gl32.h>

#include "glitch.h"

namespace bz {
namespace {
// Lo que se toca se deja como estaba; el pintor olvida el suyo al empezar cada cuadro.
struct Guarda {
    GLint leer = 0, pintar = 0, pbo = 0, rb = 0, alinea = 0, fila = 0, saltaF = 0, saltaP = 0;
    GLboolean tijera;
    Guarda() {
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &leer), glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &pintar);
        glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pbo), glGetIntegerv(GL_RENDERBUFFER_BINDING, &rb);
        glGetIntegerv(GL_PACK_ALIGNMENT, &alinea), glGetIntegerv(GL_PACK_ROW_LENGTH, &fila);
        glGetIntegerv(GL_PACK_SKIP_ROWS, &saltaF), glGetIntegerv(GL_PACK_SKIP_PIXELS, &saltaP);
        tijera = glIsEnabled(GL_SCISSOR_TEST);
        if (tijera) glDisable(GL_SCISSOR_TEST);
        glPixelStorei(GL_PACK_ALIGNMENT, 4), glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        glPixelStorei(GL_PACK_SKIP_ROWS, 0), glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    }
    ~Guarda() {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(leer)), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(pintar));
        glBindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(pbo)), glBindRenderbuffer(GL_RENDERBUFFER, GLuint(rb));
        glPixelStorei(GL_PACK_ALIGNMENT, alinea), glPixelStorei(GL_PACK_ROW_LENGTH, fila);
        glPixelStorei(GL_PACK_SKIP_ROWS, saltaF), glPixelStorei(GL_PACK_SKIP_PIXELS, saltaP);
        if (tijera) glEnable(GL_SCISSOR_TEST);
    }
};
}  // namespace

bool LectorPantalla::iniciar(int w, int hh, bool forzarRgba) {
    ancho = w, alto = hh;
    Guarda g;
    for (int intento = forzarRgba ? 1 : 0; intento < 2 && !fbo; intento++) {
        es565 = intento == 0;
        glGenFramebuffers(1, &fbo), glGenRenderbuffers(1, &rb);
        glBindRenderbuffer(GL_RENDERBUFFER, rb);
        glRenderbufferStorage(GL_RENDERBUFFER, es565 ? GL_RGB565 : GL_RGBA8, w, hh);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
        bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        if (ok && es565) {
            // GLES solo garantiza RGBA/UNSIGNED_BYTE y la pareja que diga el driver.
            GLint f = 0, t = 0;
            glGetIntegerv(GL_IMPLEMENTATION_COLOR_READ_FORMAT, &f), glGetIntegerv(GL_IMPLEMENTATION_COLOR_READ_TYPE, &t);
            ok = f == GL_RGB && t == GL_UNSIGNED_SHORT_5_6_5;
        }
        if (!ok) glDeleteFramebuffers(1, &fbo), glDeleteRenderbuffers(1, &rb), fbo = rb = 0;
    }
    if (!fbo) return false;
    for (Hueco& x : h) {
        glGenBuffers(1, &x.pbo);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, x.pbo);
        glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr(ancho) * alto * (es565 ? 2 : 4), nullptr, GL_STREAM_READ);
    }
    if (glGetError() != GL_NO_ERROR) return cerrar(), false;
    return true;
}
void LectorPantalla::cerrar() {
    for (Hueco& x : h) {
        if (x.valla) glDeleteSync(static_cast<GLsync>(x.valla));
        if (x.pbo) glDeleteBuffers(1, &x.pbo);
        x = {};
    }
    if (fbo) glDeleteFramebuffers(1, &fbo);
    if (rb) glDeleteRenderbuffers(1, &rb);
    fbo = rb = 0, ini = n = 0;
}
size_t LectorPantalla::bytesGpu() const { return fbo ? size_t(ancho) * size_t(alto) * (es565 ? 2 : 4) * (kPbo + 1) : 0; }

bool LectorPantalla::pedir(Muestra* s, int w, int hh) {
    if (!fbo || n == kPbo) return false;
    const long long t0 = ahoraNs();
    Hueco& x = h[(ini + n) % kPbo];
    {
        Guarda g;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
        const GLenum c = GL_COLOR_ATTACHMENT0;
        glInvalidateFramebuffer(GL_DRAW_FRAMEBUFFER, 1, &c);
        glBlitFramebuffer(0, 0, w, hh, 0, 0, ancho, alto, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, x.pbo);
        if (es565) glReadPixels(0, 0, ancho, alto, GL_RGB, GL_UNSIGNED_SHORT_5_6_5, nullptr);
        else glReadPixels(0, 0, ancho, alto, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        x.valla = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }
    // Un driver que rechace la reducción o la lectura lo dice en las primeras.
    if (revisar > 0) {
        revisar--;
        if (const GLenum q = glGetError()) registro("[glitch] la GPU rechazó la lectura de la pantalla (0x%04x): las imágenes pueden salir mal", q);
    }
    if (!x.valla) return false;
    x.s = s;
    s->usos++;
    n++;
    msPedir += double(ahoraNs() - t0) * 1e-6;
    return true;
}

void LectorPantalla::recoger(Glitch& g, u64 ns) {
    while (n) {
        Hueco& x = h[ini];
        const GLenum r = esperar ? esperar(x.valla, ns) : glClientWaitSync(static_cast<GLsync>(x.valla), ns ? GL_SYNC_FLUSH_COMMANDS_BIT : 0, ns);
        if (r == GL_TIMEOUT_EXPIRED) return;
        const long long t0 = ahoraNs();
        const char* mal = nullptr;
        if (r == GL_WAIT_FAILED) glGetError(), mal = "falló la espera de la GPU";
        else {
            GLint antes = 0;
            glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &antes);
            glBindBuffer(GL_PIXEL_PACK_BUFFER, x.pbo);
            const size_t k = size_t(ancho) * size_t(alto);
            if (const void* p = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, GLsizeiptr(k * (es565 ? 2 : 4)), GL_MAP_READ_BIT)) {
                x.s->px.resize(k);
                if (es565) memcpy(x.s->px.data(), p, k * 2);
                else {
                    const u8* q = static_cast<const u8*>(p);
                    u16* o = x.s->px.data();
                    for (size_t i = 0; i < k; i++, q += 4) o[i] = u16((q[0] >> 3) << 11 | (q[1] >> 2) << 5 | q[2] >> 3);
                }
                if (!glUnmapBuffer(GL_PIXEL_PACK_BUFFER)) mal = "el driver perdió la lectura";
            } else glGetError(), mal = "no se pudo leer el búfer";
            glBindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(antes));
        }
        glDeleteSync(static_cast<GLsync>(x.valla));
        x.valla = nullptr;
        Muestra* s = x.s;
        x.s = nullptr;
        ini = (ini + 1) % kPbo, n--;
        msRecoger += double(ahoraNs() - t0) * 1e-6;
        mal ? g.perdida(s, mal) : g.lista(s);
        s->usos--;
    }
}
}  // namespace bz
