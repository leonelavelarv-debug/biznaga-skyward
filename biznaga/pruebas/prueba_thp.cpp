// Compara el decodificador THP con el resultado de otro decodificador JPEG.
//   prueba_thp cuadro.jpg esperado.yuv   (yuv420p plano; el .jpg se convierte
// a THP quitando los bytes de relleno, que es la única diferencia del flujo)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include <vector>

#include "../src/thp.h"
using namespace bz;
static std::vector<u8> leer(const char* r) {
    std::vector<u8> v;
    if (FILE* f = fopen(r, "rb")) {
        u8 b[65536];
        for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) v.insert(v.end(), b, b + n);
        fclose(f);
    }
    return v;
}
int main(int argc, char** argv) {
    if (argc < 3) return puts("uso: prueba_thp cuadro.jpg esperado.yuv"), 2;
    auto j = leer(argv[1]), y = leer(argv[2]);
    std::vector<u8> t;
    size_t i = 2, sos = 0;
    t.push_back(0xFF), t.push_back(0xD8);
    while (i + 4 < j.size() && !sos) {
        const size_t n = size_t(j[i + 2]) << 8 | j[i + 3];
        if (j[i + 1] == 0xDA) sos = i + 2 + n;
        t.insert(t.end(), j.begin() + long(i), j.begin() + long(i + 2 + n));
        i += 2 + n;
    }
    for (i = sos; i + 1 < j.size(); i++) {
        if (j[i] == 0xFF && j[i + 1] == 0xD9) break;
        t.push_back(j[i]);
        if (j[i] == 0xFF) i++;  // relleno 00 (o marca RST: se quita entera)
        if (j[i] >= 0xD0 && j[i] <= 0xD7 && j[i - 1] == 0xFF) t.pop_back();
    }
    Thp m;
    int r = thpMedir(t.data(), t.size(), m);
    if (r) return printf("cabecera: %d\n", r), 1;
    const u32 w = m.ancho, h = m.alto;
    const size_t ty = size_t(w) * ((h + 3) & ~3u), tc = size_t(w) / 2 * ((h / 2 + 3) & ~3u);
    std::vector<u8> p[3] = {std::vector<u8>(ty + 64, 0xEE), std::vector<u8>(tc + 64, 0xEE), std::vector<u8>(tc + 64, 0xEE)};
    timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    const int N = 50;
    for (int k = 0; k < N; k++) r = thpDecodificar(t.data(), t.size(), p[0].data(), p[1].data(), p[2].data());
    clock_gettime(CLOCK_MONOTONIC, &b);
    const double ms = double(b.tv_sec - a.tv_sec) * 1e3 + double(b.tv_nsec - a.tv_nsec) * 1e-6;
    if (r) return printf("decodificar: %d\n", r), 1;
    size_t malos = 0, o = 0;
    int peor = 0;
    double suma = 0;
    for (int c = 0; c < 3; c++) {
        const u32 cw = c ? w / 2 : w, ch = c ? h / 2 : h;
        for (u32 yy = 0; yy < ch; yy++)
            for (u32 x = 0; x < cw; x++) {
                const u8 v = p[c][size_t(yy / 4) * cw * 4 + (x / 8) * 32 + (yy & 3) * 8 + (x & 7)];
                const int d = abs(int(v) - int(y[o++]));
                peor = d > peor ? d : peor, suma += d, malos += d > 2;
            }
        for (int k = 0; k < 64; k++)
            if (p[c][(c ? tc : ty) + size_t(k)] != 0xEE) return puts("escribió fuera del plano"), 1;
    }
    printf("%ux%u, %zu KiB: diferencia media %.4f, peor %d, más de 2: %zu; %.2f ms por cuadro\n", w, h, t.size() / 1024, suma / double(o), peor, malos, ms / N);
    // Datos rotos: no debe leer ni escribir fuera (correr con ASan).
    srand(1);
    for (int k = 0; k < 400; k++) {
        auto q = t;
        for (int e = 0; e < 8; e++) q[size_t(rand()) % q.size()] = u8(rand());
        if (k & 1) q.resize(size_t(rand()) % q.size() + 1);
        Thp z;
        if (thpMedir(q.data(), q.size(), z) || z.ancho != w || z.alto != h) continue;
        thpDecodificar(q.data(), q.size(), p[0].data(), p[1].data(), p[2].data());
    }
    return malos > o / 1000 || peor > 6;
}
