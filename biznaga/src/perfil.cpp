#include "perfil.h"

#include "gx.h"

#include <dlfcn.h>
#include <errno.h>
#include <link.h>
#include <linux/perf_event.h>
#include <signal.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <cstring>
#include <string>
#include <vector>

#ifndef sigev_notify_thread_id
#define sigev_notify_thread_id _sigev_un._tid
#endif

namespace bz {
namespace {
constexpr u32 kMuestras = 1 << 15;
std::atomic<uintptr_t> pc[kMuestras], lr[kMuestras];  // dónde está y quién la llamó
std::atomic<u8> fase[kMuestras];
std::atomic<u32> total{0};
std::atomic<int> estado{0};  // 0 sin decidir, 1 midiendo, 2 apagado
uintptr_t base, finBase;
struct Simbolo {
    u32 dir;
    std::string nombre;
};
std::vector<Simbolo> tabla;

// Pila del hilo del juego, a petición del vigilante (perfilAtasco).
constexpr int kPila = 40;
uintptr_t pila[kPila];
std::atomic<int> nPila{-1};  // -1: pedida y sin contestar
// Una lectura que no puede fallar con una señal: si el marco está mal, se para.
bool leerMarco(uintptr_t p, uintptr_t (&v)[2]) {
    iovec a = {v, sizeof v}, b = {reinterpret_cast<void*>(p), sizeof v};
    const long n = syscall(SYS_process_vm_readv, getpid(), &a, 1ul, &b, 1ul, 0ul);
    return n == long(sizeof v);
}
void capturarPila(const mcontext_t& m) {
    int n = 0;
#if defined(__aarch64__)
    uintptr_t f = m.regs[29];
    pila[n++] = m.pc, pila[n++] = m.regs[30];
#elif defined(__x86_64__)
    uintptr_t f = uintptr_t(m.gregs[REG_RBP]);
    pila[n++] = uintptr_t(m.gregs[REG_RIP]), pila[n++] = 0;
#else
    uintptr_t f = 0;
    (void)m;
#endif
    for (uintptr_t v[2]; n < kPila && f && !(f & 7) && leerMarco(f, v); f = v[0]) {
        pila[n++] = v[1];
        if (v[0] <= f || v[0] - f > (1u << 20)) break;
    }
    nPila.store(n, std::memory_order_release);
}

void alMuestrear(int, siginfo_t* info, void* u) {
    const auto& m = static_cast<ucontext_t*>(u)->uc_mcontext;
    if (info->si_code == SI_TKILL) {
        const int e = errno;
        capturarPila(m);
        errno = e;
        return;
    }
#if defined(__aarch64__)
    const uintptr_t p = m.pc, q = m.regs[30];
#elif defined(__x86_64__)
    const uintptr_t p = uintptr_t(m.gregs[REG_RIP]), q = 0;
#else
    const uintptr_t p = 0, q = 0;
    (void)m;
#endif
    const u32 i = total.fetch_add(1, std::memory_order_relaxed);
    if (i < kMuestras) pc[i].store(p, std::memory_order_relaxed), lr[i].store(q, std::memory_order_relaxed), fase[i].store(u8(faseJuego), std::memory_order_relaxed);
}
int alObjeto(dl_phdr_info* i, size_t, void*) {  // el primero es el ejecutable
    base = i->dlpi_addr;
    for (int k = 0; k < i->dlpi_phnum; k++)
        if (i->dlpi_phdr[k].p_type == PT_LOAD) finBase = std::max(finBase, base + i->dlpi_phdr[k].p_vaddr + i->dlpi_phdr[k].p_memsz);
    return 1;
}
void cargarTabla() {
    const std::string r = std::string(opcionTexto("TUNA_GAMEDIR", ".")) + "/simbolos.txt";
    if (FILE* f = fopen(r.c_str(), "r")) {
        char l[512], n[400];
        unsigned long long d;
        while (fgets(l, sizeof l, f))
            if (sscanf(l, "%llx %399s", &d, n) == 2) tabla.push_back({u32(d), n});
        fclose(f);
    }
    std::sort(tabla.begin(), tabla.end(), [](const Simbolo& a, const Simbolo& b) { return a.dir < b.dir; });
    registro("[perfil] activo, %zu símbolos", tabla.size());
}

// Contadores del procesador, solo del hilo del juego: en qué se van los ciclos.
// Los 0xE. son propios del Cortex-A53 (ciclos parado y por qué).
struct Contador {
    const char* nombre;
    u32 tipo;
    u64 cual;
    int fd;
    u64 antes[3];
};
Contador contadores[] = {
    {"ciclos", PERF_TYPE_HARDWARE, PERF_COUNT_HW_CPU_CYCLES, -1, {}},
    {"instrucciones", PERF_TYPE_HARDWARE, PERF_COUNT_HW_INSTRUCTIONS, -1, {}},
#if defined(__aarch64__)
    {"espera código", PERF_TYPE_RAW, 0xE1, -1, {}},
    {"traducción de código", PERF_TYPE_RAW, 0xE2, -1, {}},
    {"cola vacía", PERF_TYPE_RAW, 0xE0, -1, {}},
    {"espera dato", PERF_TYPE_RAW, 0xE7, -1, {}},
    {"espera escritura", PERF_TYPE_RAW, 0xE8, -1, {}},
    {"dependencia", PERF_TYPE_RAW, 0xE4, -1, {}},
    {"dependencia dirección", PERF_TYPE_RAW, 0xE5, -1, {}},
    {"dependencia decimales", PERF_TYPE_RAW, 0xE6, -1, {}},
    {"fallos L1 código", PERF_TYPE_RAW, 0x01, -1, {}},
    {"fallos TLB código", PERF_TYPE_RAW, 0x02, -1, {}},
    {"fallos L1 datos", PERF_TYPE_RAW, 0x03, -1, {}},
    {"fallos TLB datos", PERF_TYPE_RAW, 0x05, -1, {}},
    {"fallos L2", PERF_TYPE_RAW, 0x17, -1, {}},
#endif
};
void abrirContadores() {
    for (auto& c : contadores) {
        perf_event_attr a = {};
        a.size = sizeof a, a.type = c.tipo, a.config = c.cual;
        a.read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING;
        c.fd = int(syscall(SYS_perf_event_open, &a, 0, -1, -1, PERF_FLAG_FD_CLOEXEC));
    }
    if (contadores[0].fd < 0) registro("[perfil] sin contadores del procesador (error %d)", errno);
}
void informeContadores() {
    double v[std::size(contadores)] = {};
    for (size_t i = 0; i < std::size(contadores); i++) {
        auto& c = contadores[i];
        u64 r[3];
        if (c.fd < 0 || read(c.fd, r, sizeof r) != ssize_t(sizeof r)) continue;
        // Se turnan: se estima por el rato que cada uno estuvo contando.
        const double corrio = double(r[2] - c.antes[2]);
        v[i] = corrio > 0 ? double(r[0] - c.antes[0]) * double(r[1] - c.antes[1]) / corrio : 0;
        memcpy(c.antes, r, sizeof r);
    }
    if (v[0] < 1 || v[1] < 1) return;
    std::string l;
    char b[96];
    for (size_t i = 2; i < std::size(contadores); i++) {
        if (contadores[i].fd < 0) continue;
        if (contadores[i].cual >= 0xE0) snprintf(b, sizeof b, " | %s %.1f %%", contadores[i].nombre, 100 * v[i] / v[0]);
        else snprintf(b, sizeof b, " | %s %.2f", contadores[i].nombre, 1000 * v[i] / v[1]);
        l += b;
    }
    registro("[cpu] %.2f instrucciones por ciclo%s (los fallos, por mil instrucciones)", v[1] / v[0], l.c_str());
}

u32 marca = 0;  // muestra en la que empezó el atasco
std::string nombrar(uintptr_t p, bool desfase = true) {
    char b[200];
    if (p < base || p >= finBase || tabla.empty()) {
        Dl_info i;
        if (dladdr(reinterpret_cast<void*>(p), &i) && i.dli_fname) {
            const char* t = strrchr(i.dli_fname, '/');
            snprintf(b, sizeof b, "%s:%.80s", t ? t + 1 : i.dli_fname, i.dli_sname ? i.dli_sname : "?");
        } else snprintf(b, sizeof b, "?%llx", (unsigned long long)p);
        return b;
    }
    const u32 d = u32(p - base);
    auto it = std::upper_bound(tabla.begin(), tabla.end(), d, [](u32 x, const Simbolo& s) { return x < s.dir; });
    if (it == tabla.begin()) return "?";
    --it;
    if (desfase) snprintf(b, sizeof b, "%.90s+%x", it->nombre.c_str(), d - it->dir);
    else snprintf(b, sizeof b, "%.90s", it->nombre.c_str());
    return b;
}
u32 leer32(u32 dir) {
    if (dir < 0x80000000u || dir >= 0xA0000000u || (dir & 3)) return 0;
    const u8* p = memoria.ver(dir, 4);
    return p ? u32(p[0]) << 24 | u32(p[1]) << 16 | u32(p[2]) << 8 | p[3] : 0;
}
// Las llamadas según la pila del propio juego: [r1] es el marco anterior y [r1+4], el retorno.
std::string llamadas(u32 r1) {
    std::string l;
    for (int i = 0; i < 40 && r1; i++) {
        const u32 sig = leer32(r1);
        if (sig <= r1) break;
        char b[16];
        snprintf(b, sizeof b, " %08x", leer32(sig + 4));
        l += b, r1 = sig;
    }
    return l;
}
}  // namespace

void perfilHiloJuego() {
    if (estado.load(std::memory_order_relaxed)) return;
    hiloJuego.store(int(syscall(SYS_gettid)));
    if (!opcion("BIZNAGA_PERFIL", 1)) return estado.store(2);
    dl_iterate_phdr(alObjeto, nullptr);
    cargarTabla();
    abrirContadores();
    struct sigaction s = {};
    s.sa_sigaction = alMuestrear, s.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGPROF, &s, nullptr);
    sigevent e = {};
    e.sigev_notify = SIGEV_THREAD_ID, e.sigev_signo = SIGPROF;
    e.sigev_notify_thread_id = pid_t(syscall(SYS_gettid));
    timer_t t;
    // Tiempo de CPU de este hilo: dormido no cuenta.
    if (timer_create(CLOCK_THREAD_CPUTIME_ID, &e, &t)) return estado.store(2);
    itimerspec i = {};
    i.it_interval.tv_nsec = i.it_value.tv_nsec = 2000000;
    timer_settime(t, 0, &i, nullptr);
    estado.store(1);
}

void perfilInforme(double seg) {
    if (estado.load() != 1) return;
    informeContadores();
    const u32 n = std::min(total.load(), kMuestras);
    if (n < 50) return total.store(0);
    std::vector<std::pair<u32, u32>> cuenta;  // muestras, índice
    // Segunda mitad: tiempo en bibliotecas (memcpy...), a nombre de quien llamó.
    const size_t N = tabla.size();
    std::vector<u32> por(2 * N);
    static std::vector<u64> todo;
    static std::vector<u32> parte;  // lo mismo, por fase
    static u64 porFase[kFases];
    static u64 todas = 0;
    todo.resize(2 * N), parte.resize(2 * N * kFases);
    u32 fuera = 0;
    auto buscar = [&](uintptr_t p) -> long {
        if (p < base || p >= finBase || tabla.empty()) return -1;
        const u32 d = u32(p - base);
        auto it = std::upper_bound(tabla.begin(), tabla.end(), d, [](u32 x, const Simbolo& s) { return x < s.dir; });
        return long(it - tabla.begin()) - 1;
    };
    for (u32 i = 0; i < n; i++) {
        const u32 f = std::min<u32>(fase[i].load(std::memory_order_relaxed), kFases - 1);
        porFase[f]++;
        long k = buscar(pc[i].load(std::memory_order_relaxed));
        if (k < 0) {
            fuera++;
            if ((k = buscar(lr[i].load(std::memory_order_relaxed))) < 0) continue;
            k += long(N);
        }
        por[size_t(k)]++, todo[size_t(k)]++, parte[size_t(k) * kFases + f]++;
    }
    total.store(0);
    todas += n;
    auto nombre = [&](u32 i) { return i < N ? tabla[i].nombre : "sistema<-" + tabla[i - N].nombre; };
    for (u32 i = 0; i < 2 * N; i++)
        if (por[i]) cuenta.push_back({por[i], i});
    std::sort(cuenta.rbegin(), cuenta.rend());
    registro("[perfil] %u muestras en %.0f s; %zu funciones, %.0f %% en bibliotecas", n, seg, cuenta.size(), 100.0 * fuera / n);
    // Acumulado de la partida, para mirarlo con calma.
    static const std::string ruta = std::string(opcionTexto("TUNA_GAMEDIR", ".")) + "/perfil.txt";
    if (FILE* f = fopen(ruta.c_str(), "w")) {
        std::vector<std::pair<u64, u32>> t;
        for (u32 i = 0; i < 2 * N; i++)
            if (todo[i]) t.push_back({todo[i], i});
        std::sort(t.rbegin(), t.rend());
        fprintf(f, "# %llu muestras: resto %llu, mover %llu, mover y apuntar %llu, escena %llu, HUD %llu, huesos %llu\n", (unsigned long long)todas,
                (unsigned long long)porFase[0], (unsigned long long)porFase[1], (unsigned long long)porFase[2], (unsigned long long)porFase[3],
                (unsigned long long)porFase[4], (unsigned long long)porFase[5]);
        fprintf(f, "# muestras, función, y cuántas en cada parte (en ese orden)\n");
        for (size_t i = 0; i < t.size() && i < 1500 && t[i].first > 1; i++) {
            fprintf(f, "%llu %s", (unsigned long long)t[i].first, nombre(t[i].second).c_str());
            for (int k = 0; k < kFases; k++) fprintf(f, " %u", parte[size_t(t[i].second) * kFases + size_t(k)]);
            fputc('\n', f);
        }
        fclose(f);
    }
    std::string l;
    for (size_t i = 0; i < cuenta.size() && i < 24; i++) {
        char b[160];
        snprintf(b, sizeof b, "%s%4.1f %% %.90s", i % 3 ? " | " : "", 100.0 * cuenta[i].first / n, nombre(cuenta[i].second).c_str());
        l += b;
        if (i % 3 == 2 || i + 1 == cuenta.size() || i == 23) registro("[perfil]   %s", l.c_str()), l.clear();
    }
}

void perfilMarca() { marca = total.load(); }

void perfilAtasco(double seg) {
    const int id = hiloJuego.load();
    if (!id) return;
    char ruta[64], b[256], est = '?';
    snprintf(ruta, sizeof ruta, "/proc/self/task/%d/stat", id);
    if (FILE* f = fopen(ruta, "r")) {
        if (fgets(b, sizeof b, f))
            if (const char* z = strrchr(b, ')'); z && z[1]) est = z[2];
        fclose(f);
    }
    std::string donde;
    snprintf(ruta, sizeof ruta, "/proc/self/task/%d/wchan", id);
    if (FILE* f = fopen(ruta, "r")) {
        if (fgets(b, sizeof b, f)) donde = b;
        fclose(f);
    }
    const u32 fin = std::min(total.load(), kMuestras), ini = std::min(marca, fin);
    const double porSeg = (fin - ini) / std::max(.2, seg - .5);
    registro("[atasco] sin imagen nueva desde hace %.1f s | hilo del juego %c %s | %u muestras: %s", seg, est, donde.c_str(), fin - ini,
             porSeg > 60 ? "da vueltas sin parar" : porSeg > 5 ? "despierta a ratos" : "está esperando algo");
    if (estado.load() == 1) {
        std::vector<std::pair<u32, std::string>> c;
        for (u32 i = ini; i < fin; i++) {
            const std::string s = nombrar(pc[i].load(std::memory_order_relaxed), false);
            auto it = std::find_if(c.begin(), c.end(), [&](const auto& x) { return x.second == s; });
            if (it == c.end()) c.push_back({1, s});
            else it->first++;
        }
        std::sort(c.rbegin(), c.rend());
        std::string l;
        for (size_t i = 0; i < c.size() && i < 16; i++) l += (i ? " | " : "") + std::to_string(c[i].first) + " " + c[i].second;
        if (!l.empty()) registro("[atasco] dónde: %s", l.c_str());
        // Varias pilas: lo que se repite en todas es quien no termina.
        for (int k = 0; k < 4; k++) {
            nPila.store(-1);
            if (syscall(SYS_tgkill, getpid(), id, SIGPROF)) break;
            for (int e = 0; e < 100 && nPila.load(std::memory_order_acquire) < 0; e++) usleep(1000);
            const int n = nPila.load(std::memory_order_acquire);
            if (n < 0) {
                registro("[atasco] pila %d: el hilo no contesta", k);
                break;
            }
            l.clear();
            for (int i = 0; i < n; i++)
                if (pila[i]) l += (l.empty() ? "" : " < ") + nombrar(pila[i]);
            registro("[atasco] pila %d: %s", k, l.c_str());
            usleep(37000);
        }
    } else registro("[atasco] sin pila: el perfilador está apagado (BIZNAGA_PERFIL=0)");
    // Los registros del juego. El código traducido guarda algunos aparte mientras
    // corre: los de aquí pueden ir algo atrasados.
    if (const u32* r = registrosJuego.load()) {
        for (int i = 0; i < 32; i += 8)
            registro("[atasco] r%-2d %08x %08x %08x %08x %08x %08x %08x %08x", i, r[i], r[i + 1], r[i + 2], r[i + 3], r[i + 4], r[i + 5], r[i + 6], r[i + 7]);
        registro("[atasco] cr %08x lr %08x ctr %08x fpscr %08x", r[32], r[33], r[34], r[36]);
        for (int i = 0; i < 32; i += 8) {
            std::string l;
            for (int k = i; k < i + 8; k++) {
                u64 v;
                memcpy(&v, r + 38 + 2 * k, 8);
                snprintf(b, sizeof b, " %016llx", (unsigned long long)v);
                l += b;
            }
            registro("[atasco] f%-2d%s", i, l.c_str());
        }
        registro("[atasco] llamadas del juego:%s", llamadas(r[1]).c_str());
        // A qué apuntan: una lista enlazada consigo misma se ve aquí.
        std::vector<u32> vistos;
        for (int i = 3; i < 32; i++) {
            const u32 d = r[i] & ~3u;
            if (i == 13 || !leer32(d) || std::find(vistos.begin(), vistos.end(), d) != vistos.end()) continue;
            vistos.push_back(d);
            std::string l;
            for (u32 k = 0; k < 12; k++) snprintf(b, sizeof b, " %08x", leer32(d + 4 * k)), l += b;
            registro("[atasco] r%d->%08x:%s", i, d, l.c_str());
        }
    }
    // Los hilos del juego (lista de OSThread): estado 1 listo, 2 en marcha, 4 dormido.
    const u32 actual = leer32(0x800000E4);
    u32 t = leer32(0x800000DC);
    for (int i = 0; i < 24 && t; i++, t = leer32(t + 0x2FC))
        registro("[atasco] hilo %08x%s estado %u, suspendido %d, prioridad %u, espera en %08x, candado %08x | pc %08x lr %08x |%s", t, t == actual ? " (actual)" : "",
                 leer32(t + 0x2C8) >> 16, int(leer32(t + 0x2CC)), leer32(t + 0x2D0), leer32(t + 0x2DC), leer32(t + 0x2F0), leer32(t + 0x198), leer32(t + 0x84),
                 t == actual ? "" : llamadas(leer32(t + 4)).c_str());
}
}  // namespace bz
