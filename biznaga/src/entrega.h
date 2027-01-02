// El hilo que lleva las imágenes a la pantalla.
//
// En la consola la pantalla solo tiene dos búferes y el driver no deja seguir hasta que el
// refresco suelta uno: si el hilo de dibujo presenta, espera él, y cada imagen acaba ocupando
// un número entero de refrescos (38 ms de trabajo pasan a 50). Con esto deja cada imagen en
// una textura y empieza la siguiente; otro hilo, con su contexto, la enseña y hace la espera.
// Ninguna imagen se pierde ni se adelanta, y no se ve ningún corte.
#pragma once
#ifndef EGL_NO_X11
#define EGL_NO_X11  // las cabeceras de X11 definen None, Status...
#endif
#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <SDL.h>
#include <pthread.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "base.h"

namespace bz {
class Entrega {
    enum { kFotos = 3 };  // una en la pantalla, otra esperando y otra pintándose
    struct Foto {
        GLuint tex = 0, fbo = 0;
        GLsync pintada = nullptr, mostrada = nullptr;
    } f[kFotos];
    SDL_Window* v = nullptr;
    SDL_GLContext principal = nullptr, suyo = nullptr;
    EGLDisplay dpy = EGL_NO_DISPLAY;
    EGLSurface sup = EGL_NO_SURFACE;
    bool (*programa)(GLuint&, GLuint&) = nullptr;
    int w = 0, h = 0, pintando = -1, ultima = -1;
    std::thread hilo;
    std::mutex c;
    std::condition_variable cv;
    int espera = -1, muestra = -1;  // la foto que aguarda y la que se está enseñando
    enum { PARADO, PIDE, CORRE, SUELTA, FALLA } estado = PARADO;
    bool fin = false;

    void correr() {
        pthread_setname_np(pthread_self(), "entrega");
        GLuint prog = 0, vao = 0;
        std::unique_lock<std::mutex> l(c);
        while (true) {
            cv.wait(l, [&] { return fin || estado == PIDE || (estado == CORRE && espera >= 0) || (estado == SUELTA); });
            if (fin) return;
            if (estado == PIDE) {
                l.unlock();
                bool ok = !SDL_GL_MakeCurrent(v, suyo);
                if (ok) SDL_GL_SetSwapInterval(1);
                if (ok && !prog) ok = programa(prog, vao);
                if (!ok) SDL_GL_MakeCurrent(v, nullptr);
                l.lock();
                estado = ok ? CORRE : FALLA;
            } else if (espera >= 0) {
                const int i = muestra = espera;
                espera = -1;
                const int an = w, al = h;
                l.unlock();
                cv.notify_all();
                const long long t0 = ahoraNs();
                Foto& x = f[i];
                glWaitSync(x.pintada, 0, GL_TIMEOUT_IGNORED);
                glDeleteSync(x.pintada), x.pintada = nullptr;
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glViewport(0, 0, an, al);
                glClear(GL_COLOR_BUFFER_BIT);
                glUseProgram(prog), glBindVertexArray(vao);
                glUniform4f(glGetUniformLocation(prog, "r"), 0, 0, 1, 1);
                glUniform1f(glGetUniformLocation(prog, "vol"), 1);
                glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, x.tex);
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                x.mostrada = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
                SDL_GL_SwapWindow(v);
                ns += ahoraNs() - t0, veces++;
                l.lock();
                muestra = -1;
            } else {  // SUELTA, y ya no queda nada por enseñar
                l.unlock();
                glFinish();
                SDL_GL_MakeCurrent(v, nullptr);
                l.lock();
                estado = PARADO;
            }
            cv.notify_all();
        }
    }
    bool volver() {  // la ventana, otra vez para el hilo de dibujo
        eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        const bool ok = !SDL_GL_MakeCurrent(v, principal);
        if (!ok) registro("entrega aparte: no pude recuperar la ventana (%s)", SDL_GetError());
        return ok;
    }
    void borrarFotos() {
        for (Foto& x : f) {
            if (x.pintada) glDeleteSync(x.pintada);
            if (x.mostrada) glDeleteSync(x.mostrada);
            if (x.fbo) glDeleteFramebuffers(1, &x.fbo), glDeleteTextures(1, &x.tex);
            x = {};
        }
    }

public:
    bool activa = false, fallo = false;
    std::atomic<long long> ns{0};  // lo que tarda en enseñarlas, con la espera
    std::atomic<u32> veces{0};

    // Todo lo de aquí abajo, desde el hilo de dibujo.
    bool activar(SDL_Window* ventana, SDL_GLContext contexto, bool (*prog)(GLuint&, GLuint&)) {
        if (activa || fallo) return activa;
        v = ventana, principal = contexto, programa = prog;
        if (!suyo) {
            dpy = eglGetCurrentDisplay();
            fallo = true;
            if (dpy == EGL_NO_DISPLAY) return registro("entrega aparte: la ventana no usa EGL"), false;
            const char* e = eglQueryString(dpy, EGL_EXTENSIONS);
            if (!e || !strstr(e, "EGL_KHR_surfaceless_context")) {
                EGLint id = 0, n = 0;
                eglQueryContext(dpy, eglGetCurrentContext(), EGL_CONFIG_ID, &id);
                const EGLint a[] = {EGL_CONFIG_ID, id, EGL_NONE}, pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
                EGLConfig cfg = nullptr;
                if (eglChooseConfig(dpy, a, &cfg, 1, &n) && n) sup = eglCreatePbufferSurface(dpy, cfg, pb);
                if (sup == EGL_NO_SURFACE) return registro("entrega aparte: no hay superficie para el hilo de dibujo"), false;
            }
            SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
            suyo = SDL_GL_CreateContext(v);  // lo deja puesto en este hilo
            SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
            if (!suyo) return registro("entrega aparte: sin segundo contexto (%s)", SDL_GetError()), volver(), false;
            fallo = false;
            hilo = std::thread([this] { correr(); });
        }
        glFlush();
        SDL_GL_MakeCurrent(v, nullptr);
        if (!eglMakeCurrent(dpy, sup, sup, static_cast<EGLContext>(principal))) return registro("entrega aparte: el driver no deja dibujar sin ventana (%x)", eglGetError()), fallo = true, volver(), false;
        std::unique_lock<std::mutex> l(c);
        estado = PIDE;
        cv.notify_all();
        cv.wait(l, [&] { return estado != PIDE; });
        if (estado == CORRE) return activa = true;
        estado = PARADO;
        l.unlock();
        registro("entrega aparte: el otro hilo no pudo usar la ventana");
        return fallo = true, volver(), false;
    }
    void desactivar() {
        if (!activa) return;
        {
            std::unique_lock<std::mutex> l(c);
            estado = SUELTA;
            cv.notify_all();
            cv.wait(l, [&] { return estado == PARADO; });
        }
        activa = false, pintando = -1;
        volver();
    }
    // El framebuffer donde va la imagen siguiente. 0: la ventana.
    GLuint destino(int an, int al) {
        if (!activa) return 0;
        std::unique_lock<std::mutex> l(c);
        if (an != w || al != h) {
            cv.wait(l, [&] { return espera < 0 && muestra < 0; });
            glFinish();
            borrarFotos();
            w = an, h = al, pintando = -1;
            for (Foto& x : f) {
                glGenTextures(1, &x.tex), glBindTexture(GL_TEXTURE_2D, x.tex);
                glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
                for (GLenum q : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, q, GL_NEAREST);
                for (GLenum q : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, q, GL_CLAMP_TO_EDGE);
                glGenFramebuffers(1, &x.fbo), glBindFramebuffer(GL_FRAMEBUFFER, x.fbo);
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, x.tex, 0);
            }
        }
        if (pintando < 0) {
            // Por turno, la que se enseñó hace más tiempo. El driver encola la presentación y
            // vuelve enseguida: que nadie la tenga aquí no dice que la pantalla la haya soltado,
            // y pintar en la última es volver a esperar al refresco.
            do ultima = (ultima + 1) % kFotos;
            while (ultima == espera || ultima == muestra);  // de tres, dos ocupadas como mucho
            pintando = ultima;
            Foto& x = f[pintando];
            if (x.mostrada) glWaitSync(x.mostrada, 0, GL_TIMEOUT_IGNORED), glDeleteSync(x.mostrada), x.mostrada = nullptr;
        }
        return f[pintando].fbo;
    }
    // La imagen está completa: que salga detrás de la anterior.
    void entregar() {
        if (pintando < 0) return;
        f[pintando].pintada = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        glFlush();
        {
            std::unique_lock<std::mutex> l(c);
            cv.wait(l, [&] { return espera < 0; });
            espera = pintando, pintando = -1;
        }
        cv.notify_all();
    }
    void cerrar() {
        desactivar();
        if (hilo.joinable()) {
            {
                std::lock_guard<std::mutex> l(c);
                fin = true;
            }
            cv.notify_all();
            hilo.join();
        }
        borrarFotos();
        if (suyo) SDL_GL_DeleteContext(suyo), suyo = nullptr;
        if (sup != EGL_NO_SURFACE) eglDestroySurface(dpy, sup), sup = EGL_NO_SURFACE;
        w = h = 0, fin = false;
    }
};
}  // namespace bz
