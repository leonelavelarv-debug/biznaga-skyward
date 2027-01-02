// rapidas <carpeta>: plataforma/pitaya_rapidas.S frente a la función original de la Wii traducida por Pitaya, con
// los mismos datos. Se compila con las fuentes de Pitaya (scripts/probar_rapidas.sh).
#include "pruebas/maquina.hpp"
#include <random>
using namespace pit;
using u32 = uint32_t;
static u32 psl(int f, int d, int a, int w = 0) { return 56u << 26 | u32(f) << 21 | u32(a) << 16 | u32(w) << 15 | u32(d); }
static u32 pss(int f, int d, int a, int w = 0) { return 60u << 26 | u32(f) << 21 | u32(a) << 16 | u32(w) << 15 | u32(d); }
static u32 ps(int xo, int d, int a, int c, int b = 0) { return 4u << 26 | u32(d) << 21 | u32(a) << 16 | u32(b) << 11 | u32(c) << 6 | u32(xo) << 1; }
enum { MULS0 = 12, MADDS0 = 14, MADDS1 = 15, MADD = 29, MUL = 25, SUM0 = 10 };
static u32 bl(u32 de, u32 a) { return 0x48000001u | ((a - de) & 0x3FFFFFC); }
static constexpr u32 T = 0x80004000, UNIDAD = 0x80003000, FUN = 0x80005000, LLAMA = 0x80006000;
int main(int, char** v) {
    const std::string d = v[1];
    std::map<u32, std::vector<u32>> cod;
    std::map<u32, std::string> sim, dir;
    auto pon = [&](u32 en, const char* n, const char* r, std::vector<u32> c) { cod[en] = c; sim[en] = n; if (r) dir[en] = r; };
    std::vector<u32> m = {0x3CC08000, 0x60C63000, psl(0, 0, 3), psl(1, 8, 3), psl(6, 0, 4), psl(7, 8, 4), psl(8, 16, 4), psl(9, 24, 4), psl(10, 32, 4), psl(11, 40, 4), psl(13, 0, 6)};
    std::vector<u32> fin;
    for (int f = 0; f < 3; ++f) { // en la original van mezcladas; cada fila es esta cuenta
        if (f) m.insert(m.end(), {psl(0, 16 * f, 3), psl(1, 16 * f + 8, 3)});
        static const int lo[] = {2, 4, 12}, hi[] = {3, 5, 31};
        m.insert(m.end(), {ps(MULS0, lo[f], 6, 0), ps(MULS0, hi[f], 7, 0), ps(MADDS1, lo[f], 8, 0, lo[f]), ps(MADDS1, hi[f], 9, 0, hi[f]),
                           ps(MADDS0, lo[f], 10, 1, lo[f]), ps(MADDS0, hi[f], 11, 1, hi[f]), ps(MADDS1, hi[f], 13, 1, hi[f])});
        fin.insert(fin.end(), {pss(lo[f], 16 * f, 5), pss(hi[f], 16 * f + 8, 5)});
    }
    m.insert(m.end(), fin.begin(), fin.end()); m.push_back(0x4E800020);
    pon(FUN, "matriz", "biz_matriz", m);
    std::vector<u32> t = {psl(0, 0, 4), psl(1, 8, 4, 1)};
    for (int f = 0; f < 3; ++f) t.insert(t.end(), {psl(2, 16 * f, 3), psl(3, 16 * f + 8, 3), ps(MUL, 4, 2, 0), ps(MADD, 5, 3, 1, 4), ps(SUM0, 6 + f, 5, 6, 5)});
    t.insert(t.end(), {0x10C63C20u | 0, pss(6, 0, 5), pss(8, 8, 5, 1), 0x4E800020}); // ps_merge00 f6, f6, f7
    pon(FUN + 0x200, "vector", "biz_vector", t);
    std::vector<u32> c;
    for (int k = 0; k < 6; ++k) c.insert(c.end(), {psl(k & 3, 8 * k, 3), pss(k & 3, 8 * k, 4)});
    c.push_back(0x4E800020);
    pon(FUN + 0x300, "copia", "biz_copia", c);
    pon(FUN + 0x400, "largo", "biz_largo", {0x3883FFFF, 0x3860FFFF, 0x8C040001, 0x38630001, 0x28000000, 0x4082FFF4, 0x4E800020});
    // subi r6,r3,1; subi r7,r4,1; addi r5,r5,1; b +28; lbzu r3,1(r6); lbzu r0,1(r7); cmplw r3,r0; beq +12; subf r3,r0,r3; blr; cmpwi r3,0; beq +12; subic. r5,r5,1; bne -36; li r3,0; blr
    pon(FUN + 0x500, "iguales_n", "biz_iguales_n", {0x38C3FFFF, 0x38E4FFFF, 0x38A50001, 0x48000024, 0x8C660001, 0x8C070001, 0x7C030040, 0x4182000C, 0x7C601850, 0x4E800020, 0x2C030000, 0x4182000C, 0x34A5FFFF, 0x4082FFDC, 0x38600000, 0x4E800020});
    { // strequals, con las dos de arriba
        const u32 a = FUN + 0x600;
        std::vector<u32> q = {0x28040000, 0x40820010, 0x38600000, 0x4E800020, 0x60000000, 0x7F8802A6, 0x7C7D1B78, 0x7C9E2378}; // cmplwi r4,0; bne +16; li; blr; nop; mflr r28; mr r29,r3; mr r30,r4
        q.push_back(bl(a + 4 * u32(q.size()), FUN + 0x400)); q.push_back(0x7C7F1B78); q.push_back(0x7FC3F378); // mr r31,r3; mr r3,r30
        q.push_back(bl(a + 4 * u32(q.size()), FUN + 0x400)); q.insert(q.end(), {0x7C1F1840, 0x40820028, 0x7FA3EB78, 0x7FC4F378, 0x7FE5FB78}); // cmplw r31,r3; bne fin; argumentos
        q.push_back(bl(a + 4 * u32(q.size()), FUN + 0x500)); q.insert(q.end(), {0x7C630034, 0x5463D97E, 0x7F8803A6, 0x4E800020, 0x60000000, 0x38600000, 0x7F8803A6, 0x4E800020}); // cntlzw; srwi 5
        pon(a, "iguales", "biz_iguales", q);
    }
    for (int k = 0; k < 2; ++k) { // stw/lwz rN, -4*(32-N)(r11)
        std::vector<u32> g;
        for (int n = 14; n < 32; ++n) g.push_back((k ? 0x800B0000u : 0x900B0000u) | u32(n) << 21 | ((4 * (n - 32)) & 0xFFFF));
        g.push_back(0x4E800020);
        const u32 en = FUN + 0x800 + 0x80 * u32(k);
        cod[en] = g;
        for (int n = 14; n < 32; ++n) sim[en + 4 * u32(n - 14)] = (k ? "repone_" : "guarda_") + std::to_string(n), dir[en + 4 * u32(n - 14)] = (k ? "biz_repone_" : "biz_guarda_") + std::to_string(n);
    }
    for (int k = 0; k < 6; ++k) { // las llama el juego, con algo en los registros que hay que conservar
        const u32 a = LLAMA + 0x40 * u32(k), f = FUN + (k ? 0x100 + 0x100 * u32(k) : 0);
        pon(a, ("llama" + std::to_string(k)).c_str(), nullptr, {0x7D8802A6, 0x91820000u | 1 << 16, bl(a + 8, f), 0x81810000, 0x7D8803A6, 0x4E800020});
        cod[a][1] = 0x91810000; // stw r12,0(r1)
    }
    for (int n = 14; n < 32; ++n) { // guarda, ensucia todos y repone
        const u32 a = LLAMA + 0x1000 + 0x100 * u32(n - 14);
        std::vector<u32> q = {0x7C0802A6, 0x9421FF80, 0x90010084, 0x39610080};
        q.push_back(bl(a + 4 * u32(q.size()), FUN + 0x800 + 4 * u32(n - 14)));
        for (int r = n; r < 32; ++r) q.push_back(0x38000000u | u32(r) << 21 | u32(r * 77));
        q.push_back(0x39610080);
        q.push_back(bl(a + 4 * u32(q.size()), FUN + 0x880 + 4 * u32(n - 14)));
        q.insert(q.end(), {0x80010084, 0x38210080, 0x7C0803A6, 0x4E800020});
        pon(a, ("salva" + std::to_string(n)).c_str(), nullptr, q);
    }
    Imagen im;
    Tramo tr;
    tr.dir = T; tr.codigo = true; tr.datos.resize(0x5000);
    for (auto& [en, c_] : cod) for (size_t k = 0; k < c_.size(); ++k) { const u32 x = __builtin_bswap32(c_[k]); std::memcpy(&tr.datos[en - T + 4 * k], &x, 4); }
    im.entrada = LLAMA; im.tramos = {tr};
    for (int k = 0; k < 2; ++k) {
        Ajustes aj;
        if (k) for (auto& [en, r] : dir) aj.directa[en] = r;
        Opciones op;
        op.base = 0x1000000000;
        const auto fs = buscar_funciones(im, sim, aj);
        Resultado r = traducir(im, fs, aj, op);
        std::string e;
        const std::string q = d + (k ? "/rap" : "/orig");
        if (!escribir_elf(q + ".o", im, r, Enlace{}, e)) return std::printf("no escribe: %s\n", e.c_str()), 1;
        if (std::system(("ld.lld -static -e pit_entrar --image-base=0x7E00000000 -o " + q + ".elf " + q + ".o " + d + "/puente.o " + d + "/ganchos.o " + d + "/rapidas.o").c_str())) return std::puts("no enlaza"), 1;
    }
    uint8_t* B = memoria_juego();
    std::mt19937 az(7);
    auto f32 = [&](u32 en, float f) { u32 x; std::memcpy(&x, &f, 4); x = __builtin_bswap32(x); std::memcpy(B + en, &x, 4); };
    f32(UNIDAD, 0), f32(UNIDAD + 4, 1);
    constexpr u32 D = 0x80100000, L = 0x10000;
    std::vector<uint8_t> antes(L), sale[2];
    u32 reg[2][32];
    uint64_t ins[2][24] = {};
    Maquina M0(B, 0x1000000000), M1(B, 0x1000000000);
    Maquina* M[2] = {&M0, &M1};
    if (!M0.cargar(d + "/orig.elf") || !M1.cargar(d + "/rap.elf")) return std::puts("no carga"), 1;
    constexpr u32 Z = 0x80180000;
    bool al_final = false;
    for (u32 k = 0; k < 6; ++k) mprotect(B + Z + 0x2000 * k + 0x1000, 0x1000, PROT_NONE);
    long casos[24] = {};
    const long total = v[2] ? std::atol(v[2]) : 24000;
    for (long n = 0; n < total; ++n) {
        const int que = int(n % 24);
        u32 r3 = D, r4 = D + 0x100, r5 = D + 0x200;
        std::memset(B + D, 0xEE, L);
        if (que < 3) {
            static const float raros[] = {0, -0.f, 1, -1, 1e-42f, INFINITY, 3e38f, 1e-20f};
            for (u32 k = 0; k < 0x200; k += 4) f32(D + k, az() % 9 ? float(int(az() % 20001) - 10000) * std::ldexp(1.f, int(az() % 30) - 22) : raros[az() % (az() % 4 ? 4 : 8)]);
            if (que == 0) { const unsigned a = az() % 6; if (a == 0) r5 = r3; else if (a == 1) r5 = r4; else if (a == 2) r4 = r3; }
            if (que == 1 && az() % 3 == 0) r5 = r4;
            if (que == 2) { if (az() % 9 == 0) r4 = r3; }
        } else if (que < 6) { // textos que acaban cerca del final de una página, y detrás no se puede leer
            const u32 p3 = az() % 6, p4 = (p3 + 1 + az() % 5) % 6;
            auto sitio = [&](u32 p) { return Z + 0x2000 * p + 0x1000 - 92 - (az() % 3 ? az() % 24 : az() % 2000); };
            r3 = sitio(p3), r4 = sitio(p4);
            std::memset(B + r3, 0xEE, 92), std::memset(B + r4, 0xEE, 92);
            al_final = az() % 2;
            const u32 n1 = az() % (az() % 3 ? 12 : 90);
            if (al_final) { // el cero (o el segundo, si se alarga) es el último byte de la página
                const u32 q = az() % 3;
                if (q != 1) r3 = (r3 | 0xFFF) - n1 - 1;
                if (q != 0) r4 = (r4 | 0xFFF) - n1;
            }
            for (u32 k = 0; k < n1; ++k) B[r3 + k] = B[r4 + k] = uint8_t(az() % 5 ? 'a' + az() % 26 : 1 + az() % 255);
            B[r3 + n1] = B[r4 + n1] = 0;
            const unsigned a = az() % 4;
            if (a == 0 && n1) B[r4 + az() % n1] = uint8_t(az());
            if (a == 1) B[r3 + n1] = 'x', B[r3 + n1 + 1] = 0;
            r5 = az() % 3 ? az() % 24 : az() % 5 ? 200 : 0xFFFFFFFFu;
            if (que == 5 && az() % 9 == 0) r4 = 0;
        }
        std::memcpy(antes.data(), B + D, L);
        u32 ini[32];
        for (u32& x : ini) x = az();
        for (int k = 0; k < 2; ++k) {
            std::memcpy(B + D, antes.data(), L);
            PitCtx* c_ = M[k]->ctx;
            for (int r = 0; r < 32; ++r) c_->gpr[r] = ini[r];
            c_->gpr[1] = 0x80200000; c_->gpr[3] = r3; c_->gpr[4] = r4; c_->gpr[5] = r5;
            for (int f = 0; f < 32; ++f) c_->ps[f][0] = c_->ps[f][1] = f * 1.5;
            char fn[24];
            std::snprintf(fn, sizeof fn, "pit_f_%08X", que < 6 ? LLAMA + 0x40 * u32(que) : LLAMA + 0x1000 + 0x100 * u32(que - 6));
            const uint64_t i0 = M[k]->c.pasos;
            if (!M[k]->correr(fn)) return std::printf("caso %d (%s): %s\n", que, k ? "rápida" : "original", M[k]->c.error.c_str()), 1;
            ins[k][que] += M[k]->c.pasos - i0;
            sale[k].assign(B + D, B + D + L);
            for (int r = 0; r < 32; ++r) reg[k][r] = c_->gpr[r];
            for (int f = 14; f < 31; ++f) if (c_->ps[f][0] != f * 1.5) return std::printf("caso %d: pierde f%d\n", que, f), 1;
        }
        // Un NaN puede llevar otra carga.
        for (u32 k = 0; k < L; k += 4) { u32 a, b; std::memcpy(&a, &sale[0][k], 4); std::memcpy(&b, &sale[1][k], 4); a = __builtin_bswap32(a), b = __builtin_bswap32(b);
            const bool nan = que < 2 && (a & 0x7FFFFFFF) > 0x7F800000 && (b & 0x7FFFFFFF) > 0x7F800000;
            if (a != b && !nan) return std::printf("caso %d, vuelta %ld: memoria +%x: %08x y era %08x\n", que, n, k, b, a), 1; }
        for (int r = 0; r < 32; ++r) {
            const bool mira = r == 1 || r == 2 || (r >= 13 && !(que == 5 && r >= 28)) || (r == 3 && que >= 3 && que < 6);
            if (mira && reg[0][r] != reg[1][r]) return std::printf("caso %d, vuelta %ld: r%d %08x y era %08x\n", que, n, r, reg[1][r], reg[0][r]), 1;
            if (que >= 6 && r >= 14 && reg[1][r] != ini[r]) return std::printf("salva %d: r%d no vuelve\n", que + 8, r), 1;
        }
        casos[que]++;
    }
    static const char* nom[] = {"PSMTXConcat", "PSMTXMultVec", "PSMTXCopy", "strlen", "strncmp", "strequals"};
    for (int k = 0; k < 6; ++k) std::printf("  bien  %-13s %ld casos; instrucciones por llamada: %.0f antes, %.0f ahora\n", nom[k], casos[k], double(ins[0][k]) / double(casos[k]), double(ins[1][k]) / double(casos[k]));
    uint64_t a = 0, b = 0; long q = 0;
    for (int k = 6; k < 24; ++k) a += ins[0][k], b += ins[1][k], q += casos[k];
    std::printf("  bien  guardar y reponer registros, de r14 a r31, %ld casos: %.0f antes, %.0f ahora\n", q, double(a) / double(q), double(b) / double(q));
}
