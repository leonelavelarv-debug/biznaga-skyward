// Lo que el hilo del juego espera a que acabe la mezcla del sonido. Lo apunta ax_mix.cpp
// (plataforma/runtime/sonido.py) y lo lee el registro.
#pragma once
#include <atomic>
#include <chrono>

namespace tuna_sonido {
inline std::atomic<long long> nsEspera{0};
inline std::atomic<unsigned> esperas{0};
struct Espera {
    const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    ~Espera() {
        nsEspera.fetch_add(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count(), std::memory_order_relaxed);
        esperas.fetch_add(1, std::memory_order_relaxed);
    }
};
}  // namespace tuna_sonido
