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
std::atomic<uintptr_t> pc[kMuestras];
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
    const uintptr_t p = m.pc;
#elif defined(__x86_64__)
    const uintptr_t p = uintptr_t(m.gregs[REG_RIP]);
#else
    const uintptr_t p = 0;
    (void)m;
#endif
    const u32 i = total.fetch_add(1, std::memory_order_relaxed);
    if (i < kMuestras) pc[i].store(p, std::memory_order_relaxed);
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
    if (!opcion("BIZNAGA_PERFIL", 0)) return estado.store(2);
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
    std::vector<uintptr_t> v(n);
    for (u32 i = 0; i < n; i++) v[i] = pc[i].load(std::memory_order_relaxed);
    total.store(0);
    if (n < 50) return;
    std::vector<std::pair<u32, u32>> cuenta;  // índice de símbolo -> muestras
    std::vector<u32> por(tabla.size() + 1);
    u32 fuera = 0;
    for (uintptr_t p : v) {
        if (p < base || p >= finBase || tabla.empty()) {
            fuera++;
            continue;
        }
        const u32 d = u32(p - base);
        auto it = std::upper_bound(tabla.begin(), tabla.end(), d, [](u32 x, const Simbolo& s) { return x < s.dir; });
        if (it == tabla.begin()) fuera++;
        else por[size_t(it - tabla.begin()) - 1]++;
    }
    for (u32 i = 0; i < tabla.size(); i++)
        if (por[i]) cuenta.push_back({por[i], i});
    std::sort(cuenta.rbegin(), cuenta.rend());
    registro("[perfil] CPU del juego: %.0f %% de un núcleo; %zu funciones distintas, %.0f %% en bibliotecas del sistema", double(n) * .2 / std::max(seg, .1), cuenta.size(),
             100.0 * fuera / n);
    std::string l;
    for (size_t i = 0; i < cuenta.size() && i < 24; i++) {
        char b[160];
        snprintf(b, sizeof b, "%s%4.1f %% %.90s", i % 3 ? " | " : "", 100.0 * cuenta[i].first / n, tabla[cuenta[i].second].nombre.c_str());
        l += b;
        if (i % 3 == 2 || i + 1 == cuenta.size() || i == 23) registro("[perfil]   %s", l.c_str()), l.clear();
    }
}
}  // namespace bz
