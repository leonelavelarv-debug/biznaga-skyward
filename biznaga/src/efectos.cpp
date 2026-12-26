#include "efectos.h"

#include <stdio.h>

#include <atomic>

#include "gx.h"

namespace bz {
namespace {
// nada, DOF preparar/dibujar, Bloom preparar/dibujar
constexpr const char* kNombre[5] = {"nada", "dof_preparar", "dof_dibujar", "bloom_preparar", "bloom_dibujar"};
u32 dir[5];
u32 tabla[2];       // dirección física de la entrada "preparar" de cada tabla
bool hay = false;
int intentos = 0;
u32 puestos = 0;
std::atomic<u32> pedidos{0}, disponibles{0};

void escribir(u32 fis, u32 v) {
    v = __builtin_bswap32(v);
    __atomic_store_n(reinterpret_cast<u32*>(memoria.mem1 + fis), v, __ATOMIC_RELAXED);
}
// Las dos funciones van seguidas en la tabla: ese par solo aparece ahí.
void buscar() {
    int n[2] = {}, nada = 0;
    const u32* p = reinterpret_cast<const u32*>(memoria.mem1);
    const u32 cero = __builtin_bswap32(dir[0]);
    const u32 a[2] = {__builtin_bswap32(dir[1]), __builtin_bswap32(dir[3])}, b[2] = {__builtin_bswap32(dir[2]), __builtin_bswap32(dir[4])};
    for (u32 i = 0x1000; i + 1 < memoria.tam1 / 4; i++) {
        nada += p[i] == cero;
        for (int k = 0; k < 2; k++)
            if (p[i] == a[k] && p[i + 1] == b[k] && a[k]) n[k]++, tabla[k] = i * 4;
    }
    u32 d = 0;
    // "nada" tiene que ser una función que el juego ya llama por puntero.
    for (int k = 0; k < 2; k++)
        if (n[k] == 1 && nada > 0) d |= 1u << k;
    disponibles.store(d);
    if (d) registro("efectos localizados:%s%s", d & EF_DOF ? " desenfoque" : "", d & EF_BLOOM ? " resplandor" : "");
}
}  // namespace

void ponerDireccionesEfectos(const u32 d[5]) {
    memcpy(dir, d, sizeof dir);
    hay = dir[0] != 0;
    intentos = 0, puestos = 0;
    disponibles.store(0);
}
void cargarEfectos(const char* ruta) {
    FILE* f = fopen(ruta, "r");
    if (!f) {
        registro("sin efectos.txt: BIZNAGA_SIN no tendrá efecto");
        return;
    }
    u32 d[5] = {};
    char n[64];
    unsigned v;
    while (fscanf(f, "%63s %x", n, &v) == 2)
        for (int i = 0; i < 5; i++)
            if (!strcmp(n, kNombre[i]) && v >= 0x80004000u && v < 0x81800000u && !(v & 3)) d[i] = v;
    fclose(f);
    ponerDireccionesEfectos(d);
}
void pedirSinEfectos(u32 c) { pedidos.store(c); }
u32 sinEfectosPedidos() { return pedidos.load(); }
u32 efectosDisponibles() { return disponibles.load(); }

void aplicarEfectos(u64 cuadro) {
    if (!hay || !memoria.mem1) return;
    const u32 d = disponibles.load();
    if (!d) {
        // Los datos del juego ya están cargados al primer cuadro; se insiste
        // unas veces por si acaso y luego se deja.
        if (intentos < 5 && cuadro % 60 == 1) intentos++, buscar();
        return;
    }
    const u32 q = pedidos.load() & d;
    if (q == puestos) return;
    for (int k = 0; k < 2; k++) {
        if (!((q ^ puestos) >> k & 1)) continue;
        const bool fuera = q >> k & 1;
        escribir(tabla[k], fuera ? dir[0] : dir[1 + 2 * k]);
        escribir(tabla[k] + 4, fuera ? dir[0] : dir[2 + 2 * k]);
    }
    puestos = q;
}
}  // namespace bz
