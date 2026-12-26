#include "perfil.h"

#include <link.h>
#include <signal.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

#ifndef sigev_notify_thread_id
#define sigev_notify_thread_id _sigev_un._tid
#endif

namespace bz {
namespace {
constexpr u32 kMuestras = 1 << 15;
std::atomic<uintptr_t> pc[kMuestras], lr[kMuestras];  // dónde está y quién la llamó
std::atomic<u32> total{0};
std::atomic<int> estado{0};  // 0 sin decidir, 1 midiendo, 2 apagado
uintptr_t base, finBase;
struct Simbolo {
    u32 dir;
    std::string nombre;
};
std::vector<Simbolo> tabla;

void alMuestrear(int, siginfo_t*, void* u) {
    const auto& m = static_cast<ucontext_t*>(u)->uc_mcontext;
#if defined(__aarch64__)
    const uintptr_t p = m.pc, q = m.regs[30];
#elif defined(__x86_64__)
    const uintptr_t p = uintptr_t(m.gregs[REG_RIP]), q = 0;
#else
    const uintptr_t p = 0, q = 0;
    (void)m;
#endif
    const u32 i = total.fetch_add(1, std::memory_order_relaxed);
    if (i < kMuestras) pc[i].store(p, std::memory_order_relaxed), lr[i].store(q, std::memory_order_relaxed);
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
}  // namespace

void perfilHiloJuego() {
    if (estado.load(std::memory_order_relaxed)) return;
    hiloJuego.store(int(syscall(SYS_gettid)));
    if (!opcion("BIZNAGA_PERFIL", 1)) return estado.store(2);
    dl_iterate_phdr(alObjeto, nullptr);
    cargarTabla();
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
    const u32 n = std::min(total.load(), kMuestras);
    if (n < 50) return total.store(0);
    std::vector<std::pair<u32, u32>> cuenta;  // muestras, índice
    // Segunda mitad: tiempo en bibliotecas (memcpy...), a nombre de quien llamó.
    const size_t N = tabla.size();
    std::vector<u32> por(2 * N);
    static std::vector<u64> todo;
    static u64 todas = 0;
    todo.resize(2 * N);
    u32 fuera = 0;
    auto buscar = [&](uintptr_t p) -> long {
        if (p < base || p >= finBase || tabla.empty()) return -1;
        const u32 d = u32(p - base);
        auto it = std::upper_bound(tabla.begin(), tabla.end(), d, [](u32 x, const Simbolo& s) { return x < s.dir; });
        return long(it - tabla.begin()) - 1;
    };
    for (u32 i = 0; i < n; i++) {
        long k = buscar(pc[i].load(std::memory_order_relaxed));
        if (k < 0) {
            fuera++;
            if ((k = buscar(lr[i].load(std::memory_order_relaxed))) < 0) continue;
            k += long(N);
        }
        por[size_t(k)]++, todo[size_t(k)]++;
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
        fprintf(f, "# %llu muestras\n", (unsigned long long)todas);
        for (size_t i = 0; i < t.size() && i < 500; i++) fprintf(f, "%6.2f %% %s\n", 100.0 * double(t[i].first) / double(todas), nombre(t[i].second).c_str());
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
}  // namespace bz
