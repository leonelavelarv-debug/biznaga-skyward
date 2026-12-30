// El paquete de un incidente: imágenes, tablas y explicación. Corre en el hilo escritor.
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <map>

#include "glitch.h"
#include "pintor.h"

namespace bz {
namespace {
// Letras de 5x7 para los rótulos: filas de arriba abajo, bit 4 a la izquierda.
const u8* letra(char c) {
    static const struct { char c; u8 f[7]; } t[] = {
        {'A', {14, 17, 17, 31, 17, 17, 17}}, {'B', {30, 17, 17, 30, 17, 17, 30}}, {'C', {14, 17, 16, 16, 16, 17, 14}}, {'D', {30, 17, 17, 17, 17, 17, 30}},
        {'E', {31, 16, 16, 30, 16, 16, 31}}, {'F', {31, 16, 16, 30, 16, 16, 16}}, {'G', {14, 17, 16, 23, 17, 17, 14}}, {'H', {17, 17, 17, 31, 17, 17, 17}},
        {'I', {14, 4, 4, 4, 4, 4, 14}}, {'J', {7, 2, 2, 2, 2, 18, 12}}, {'K', {17, 18, 20, 24, 20, 18, 17}}, {'L', {16, 16, 16, 16, 16, 16, 31}},
        {'M', {17, 27, 21, 21, 17, 17, 17}}, {'N', {17, 25, 21, 19, 17, 17, 17}}, {'O', {14, 17, 17, 17, 17, 17, 14}}, {'P', {30, 17, 17, 30, 16, 16, 16}},
        {'Q', {14, 17, 17, 17, 21, 18, 13}}, {'R', {30, 17, 17, 30, 20, 18, 17}}, {'S', {15, 16, 16, 14, 1, 1, 30}}, {'T', {31, 4, 4, 4, 4, 4, 4}},
        {'U', {17, 17, 17, 17, 17, 17, 14}}, {'V', {17, 17, 17, 17, 17, 10, 4}}, {'W', {17, 17, 17, 21, 21, 27, 17}}, {'X', {17, 17, 10, 4, 10, 17, 17}},
        {'Y', {17, 17, 10, 4, 4, 4, 4}}, {'Z', {31, 1, 2, 4, 8, 16, 31}}, {'0', {14, 17, 19, 21, 25, 17, 14}}, {'1', {4, 12, 4, 4, 4, 4, 14}},
        {'2', {14, 17, 1, 2, 4, 8, 31}}, {'3', {31, 2, 4, 2, 1, 17, 14}}, {'4', {2, 6, 10, 18, 31, 2, 2}}, {'5', {31, 16, 30, 1, 1, 17, 14}},
        {'6', {6, 8, 16, 30, 17, 17, 14}}, {'7', {31, 1, 2, 4, 8, 8, 8}}, {'8', {14, 17, 17, 14, 17, 17, 14}}, {'9', {14, 17, 17, 15, 1, 2, 12}}};
    for (auto& x : t)
        if (x.c == c) return x.f;
    return nullptr;
}
// Lienzo RGB de 24 bits con la fila 0 arriba.
struct Lienzo {
    int w, h;
    std::vector<u8> p;
    Lienzo(int w_, int h_, u32 c = 0x202020) : w(w_), h(h_), p(size_t(w_) * size_t(h_) * 3) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) punto(x, y, c);
    }
    void punto(int x, int y, u32 c) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        u8* q = &p[(size_t(y) * size_t(w) + size_t(x)) * 3];
        q[0] = u8(c), q[1] = u8(c >> 8), q[2] = u8(c >> 16);  // BGR, como en el BMP
    }
    void texto(int x, int y, const std::string& s, u32 c) {
        for (char l : s) {
            if (const u8* f = letra(l))
                for (int j = 0; j < 7; j++)
                    for (int i = 0; i < 5; i++)
                        if (f[j] >> (4 - i) & 1) punto(x + i, y + j, c);
            x += 6;
        }
    }
    void imagen(int x, int y, const std::vector<u16>& v, int iw, int ih) {
        for (int j = 0; j < ih; j++)
            for (int i = 0; i < iw; i++) {
                const u16 k = v[size_t(ih - 1 - j) * size_t(iw) + size_t(i)];
                const u32 r = k >> 11, g = k >> 5 & 63, b = k & 31;
                punto(x + i, y + j, (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2));
            }
    }
    void marco(int x, int y, const Rect& r, u32 c) {
        for (int i = r.x0; i < r.x1; i++) punto(x + i, y + r.y0, c), punto(x + i, y + r.y1 - 1, c);
        for (int j = r.y0; j < r.y1; j++) punto(x + r.x0, y + j, c), punto(x + r.x1 - 1, y + j, c);
    }
};
void p32(u8* d, u32 v) { memcpy(d, &v, 4); }
bool volcarArchivo(FILE* f, bool bien) {
    if (!f) return false;
    bien &= !ferror(f) && !fflush(f);
    // Que la tarjeta se lleve esto ya: si se junta, la descarga frena a los demás hilos.
    if (bien) fdatasync(fileno(f));
    return !fclose(f) && bien;
}
bool bmp24(const std::string& ruta, const Lienzo& l) {
    const u32 paso = (u32(l.w) * 3 + 3) & ~3u;
    u8 c[54] = {'B', 'M'};
    p32(c + 2, 54 + paso * u32(l.h)), p32(c + 10, 54), p32(c + 14, 40), p32(c + 18, u32(l.w)), p32(c + 22, u32(l.h)), c[26] = 1, c[28] = 24;
    FILE* f = fopen(ruta.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(c, 1, 54, f) == 54;
    const u8 cero[4] = {};
    for (int y = l.h - 1; y >= 0 && ok; y--) {
        ok = fwrite(&l.p[size_t(y) * size_t(l.w) * 3], 1, size_t(l.w) * 3, f) == size_t(l.w) * 3;
        if (const u32 r = paso - u32(l.w) * 3; r && ok) ok = fwrite(cero, 1, r, f) == r;
    }
    return volcarArchivo(f, ok);
}
// Los 16 bits tal como se leyeron: ni se pierde ni se inventa nada, y pesa la mitad.
bool bmp565(const std::string& ruta, const std::vector<u16>& v, int w, int h) {
    u8 c[66] = {'B', 'M'};
    p32(c + 2, 66 + u32(w * h) * 2), p32(c + 10, 66), p32(c + 14, 40), p32(c + 18, u32(w)), p32(c + 22, u32(h)), c[26] = 1, c[28] = 16;
    p32(c + 30, 3), p32(c + 34, u32(w * h) * 2), p32(c + 54, 0xF800), p32(c + 58, 0x07E0), p32(c + 62, 0x001F);
    FILE* f = fopen(ruta.c_str(), "wb");
    if (!f) return false;
    const bool ok = fwrite(c, 1, 66, f) == 66 && fwrite(v.data(), 2, v.size(), f) == v.size();
    return volcarArchivo(f, ok);
}

// La región de la miniatura, en píxeles del EFB: ahí se mide lo que toca cada dibujo.
Rect aEfb(const Rect& r, const MetaCuadro& m, int w, int h) {
    const float px = float(m.pant[0]) / float(w), py = float(m.pant[1]) / float(h);
    float x0 = (float(r.x0) * px - float(m.vp[0])) / float(m.vp[2]), x1 = (float(r.x1) * px - float(m.vp[0])) / float(m.vp[2]);
    float y0 = (float(r.y0) * py - float(m.vp[1])) / float(m.vp[3]), y1 = (float(r.y1) * py - float(m.vp[1])) / float(m.vp[3]);
    if (m.volteada) std::swap(y0, y1), y0 = 1 - y0, y1 = 1 - y1;
    const float ew = float(m.efb.x1 - m.efb.x0), eh = float(m.efb.y1 - m.efb.y0);
    auto c = [](float v) { return std::clamp(v, 0.f, 1.f); };
    return {m.efb.x0 + int(std::floor(c(x0) * ew)), m.efb.y0 + int(std::floor(c(y0) * eh)), m.efb.x0 + int(std::ceil(c(x1) * ew)), m.efb.y0 + int(std::ceil(c(y1) * eh))};
}
bool toca(const TrazaOp& o, const Rect& r) { return Rect{o.r[0], o.r[1], o.r[2], o.r[3]}.toca(r); }

std::string suerte(const TrazaOp& o) {
    std::string s;
    auto mas = [&](const char* t) { s += (s.empty() ? "" : "+") + std::string(t); };
    if (o.suerte & SU_HECHO) mas("hecho");
    if (o.suerte & SU_SIN_SHADER) mas("OMITIDO: shader sin compilar");
    if (o.suerte & SU_SIN_AREA) mas("omitido: sin área");
    if (o.suerte & SU_FRANJA_IGUAL) mas("omitido: franja igual que antes");
    if (o.suerte & SU_SOBRA) mas("omitida: nadie la lee");
    if (o.suerte & SU_SONDA) mas("sonda");
    return s.empty() ? "no llegó a la GPU" : s;
}
// Empareja las órdenes de dos cuadros por su contenido, no por su puesto.
struct Cambios {
    std::vector<const char*> en;     // por orden de `v`
    std::vector<u32> faltan;         // de `antes`, las que no están en `v`
};
u64 claveOp(const TrazaOp& o) {
    if (o.bits & 1) return u64(o.tri) << 24 ^ u64(o.r[0]) << 12 ^ u64(o.r[1]) ^ 1ull << 63 ^ u64(o.gl) << 32;
    const u32 v[4] = {o.shader, o.tex, o.geo, o.tri};
    return huella(v, sizeof v) & ~(1ull << 63);
}
Cambios comparar(const Traza& antes, const Traza& v) {
    Cambios c;
    std::map<u64, std::vector<u32>> hay;
    for (u32 i = 0; i < antes.op.size(); i++) hay[claveOp(antes.op[i])].push_back(i);
    std::map<u64, size_t> van;
    for (const TrazaOp& o : v.op) {
        const u64 k = claveOp(o);
        auto it = hay.find(k);
        size_t& n = van[k];
        if (it == hay.end() || n >= it->second.size()) {
            c.en.push_back("NUEVA");
            continue;
        }
        const TrazaOp& p = antes.op[it->second[n++]];
        c.en.push_back(p.suerte != o.suerte ? "distinta suerte" : p.mtx != o.mtx ? "otra matriz" : p.cte != o.cte ? "otras constantes" : p.gl != o.gl ? "otro estado" : "igual");
    }
    for (auto& [k, l] : hay)
        for (size_t i = van[k]; i < l.size(); i++) c.faltan.push_back(l[i]);
    std::sort(c.faltan.begin(), c.faltan.end());
    return c;
}
struct Texto {
    std::string s;
    void operator()(const char* f, ...) __attribute__((format(printf, 2, 3))) {
        char b[1024];
        va_list a;
        va_start(a, f);
        vsnprintf(b, sizeof b, f, a);
        va_end(a);
        s += b;
    }
};
bool guardar(const std::string& ruta, const std::string& s) {
    FILE* f = fopen(ruta.c_str(), "wb");
    return f && volcarArchivo(f, fwrite(s.data(), 1, s.size(), f) == s.size());
}
constexpr const char* kCabOps = "papel,presentacion,cuadro_gx,orden_local,tipo,region,suerte,frente_al_anterior,x0,y0,x1,y1,triangulos,malla,shader,texturas,geometria,matrices,constantes,estado_gl,no_finito,destino\n";
void filaOp(Texto& t, const char* papel, const Muestra& m, const TrazaOp& o, bool enRegion, const char* cambio) {
    const bool c = o.bits & 1;
    t("%s,%llu,%llu,%u,%s,%s,%s,%s,%d,%d,%d,%d,", papel, static_cast<unsigned long long>(m.pres), static_cast<unsigned long long>(m.m.gx), o.orden,
      c ? o.bits & 8 ? "copia a pantalla" : "copia" : o.bits & 2 ? "dibujo 2D" : "dibujo 3D", enRegion ? "si" : "no", suerte(o).c_str(), cambio, o.r[0], o.r[1], o.r[2], o.r[3]);
    if (c) t(",,,,,,%08x,%06x,,%06x\n", o.cte, o.gl, o.tri & 0xFFFFFF);
    else t("%u,%s,%08x,%08x%s,%08x,%08x,%08x,%08x,%s,\n", o.tri, o.bits & 4 ? "fija" : "suelta", o.shader, o.tex, o.bits & 32 ? " (falta una)" : "", o.geo, o.mtx, o.cte, o.gl, o.bits & 16 ? "SI" : "");
}
}  // namespace

// Los cuadros válidos más cercanos a cada lado, saltando solo repeticiones de la misma imagen.
Vecinos vecinos(const std::vector<Muestra*>& v, int b) {
    Vecinos r;
    auto ir = [&](int paso) {
        for (int i = b + paso; i >= 0 && i < int(v.size()); i += paso) {
            if (v[size_t(i)]->pres != v[size_t(i - paso)]->pres + u64(static_cast<long long>(paso))) return -1;
            const Muestra& s = *v[size_t(i)];
            if (!s.m.nueva && s.estado == Muestra::LISTA && !s.m.intervenida && !s.m.negra) continue;
            return sirve(s) ? i : -1;
        }
        return -1;
    };
    if (b >= 0 && b < int(v.size())) r.a = ir(-1), r.c = ir(1);
    return r;
}

bool escribirPaquete(const Incidente& in, const ConfigGlitch& cfg, const std::string& dir, const std::function<bool()>& seguir, std::string& resumen) {
    const std::vector<Muestra*>& v = in.muestras;
    const int w = cfg.ancho, h = cfg.alto, n = int(v.size());
    auto ull = [](u64 x) { return static_cast<unsigned long long>(x); };
    // Si se corta la escritura, este archivo se queda y avisa.
    const std::string aviso = dir + "/INCOMPLETO.txt";
    guardar(aviso, "Este paquete no se terminó de escribir (tarjeta llena, lenta o salida durante la escritura).\nLo que hay es correcto, pero faltan archivos.\n");
    auto fallo = [&](const char* q) {
        resumen = std::string(q) + (errno ? std::string(": ") + strerror(errno) : "");
        return false;
    };
    errno = 0;
    if (mkdir((dir + "/cuadros").c_str(), 0755) && errno != EEXIST) return fallo("no pude crear la carpeta");

    // Todas las comparaciones posibles, con el mismo detector: puntuación por cuadro.
    std::vector<Hallazgo> hz(static_cast<size_t>(n));
    std::vector<float> ab(size_t(bloquesX(w) * bloquesY(h))), bc(ab.size()), ac(ab.size());
    int mejor = -1;
    for (int i = 0; i < n; i++) {
        const Vecinos q = vecinos(v, i);
        if (!sirve(*v[size_t(i)]) || !v[size_t(i)]->m.nueva || q.a < 0 || q.c < 0) continue;
        const u16 *A = v[size_t(q.a)]->px.data(), *B = v[size_t(i)]->px.data(), *C = v[size_t(q.c)]->px.data();
        difBloques(A, B, w, h, ab.data()), difBloques(B, C, w, h, bc.data()), difBloques(A, C, w, h, ac.data());
        hz[size_t(i)] = analizar(A, B, C, ab.data(), bc.data(), ac.data(), w, h, cfg.umbral);
        const Hallazgo& x = hz[size_t(i)];
        auto peso = [](const Hallazgo& k) { return (k.hay && !k.movil ? 2e6f : k.hay ? 1e6f : 0.f) + k.punt; };
        if (mejor < 0 || peso(x) > peso(hz[size_t(mejor)])) mejor = i;
    }
    // El sospechoso: lo que marcó el detector al abrir; si no, el mejor de la ventana.
    int B = -1;
    bool provisional = false;
    float p = -1;
    for (const Candidato& c : in.autos)
        for (int i = 0; i < n; i++)
            if (v[size_t(i)]->pres == c.pres && c.h.punt > p) p = c.h.punt, B = i;
    if (B < 0) {
        B = mejor, provisional = B < 0 || !hz[size_t(B)].hay || hz[size_t(B)].movil;
        if (B < 0)  // sin un solo trío comparable: el cuadro de la marca
            for (int i = 0; i < n; i++)
                if (!in.marcas.empty() && v[size_t(i)]->pres == in.marcas[0].pres) B = i;
        if (B < 0 && n) B = n - 1;
    }
    const Vecinos ve = vecinos(v, B);
    const Muestra *mA = ve.a >= 0 ? v[size_t(ve.a)] : nullptr, *mB = B >= 0 ? v[size_t(B)] : nullptr, *mC = ve.c >= 0 ? v[size_t(ve.c)] : nullptr;
    const Hallazgo H = B >= 0 ? hz[size_t(B)] : Hallazgo{};
    const bool hayRegion = H.punt > 0 && !H.r.vacio();
    const Rect zona = mB && hayRegion ? aEfb(H.r, mB->m, w, h) : Rect{};

    // ------------------------------------------------------- comparacion.bmp --
    {
        Lienzo l(w * 3 + 16, h + 16);
        const struct { const Muestra* m; const char* t; } q[3] = {{mA, "ANTES"}, {mB, provisional ? "SOSPECHOSA PROVISIONAL" : "SOSPECHOSA"}, {mC, "DESPUES"}};
        for (int i = 0; i < 3; i++) {
            const int x = i * (w + 8);
            const bool img = q[i].m && q[i].m->estado == Muestra::LISTA;
            char b[96];
            if (q[i].m) snprintf(b, sizeof b, "%s %llu", q[i].t, ull(q[i].m->pres));
            else snprintf(b, sizeof b, "%s", q[i].t);
            l.texto(x + 2, 4, b, i == 1 ? 0xFFC040 : 0xE0E0E0);
            if (img) l.imagen(x, 16, q[i].m->px, w, h);
            else {
                l.marco(x, 16, {0, 0, w, h}, 0x808080);
                l.texto(x + w / 2 - 21, 16 + h / 2 - 3, "AUSENTE", 0xE0E0E0);
            }
        }
        if (!bmp24(dir + "/comparacion.bmp", l)) return fallo("comparacion.bmp");
        // Aparte, dónde B se separa de los dos: oscuro igual, claro distinto.
        Lienzo d(w, h, 0x000000);
        if (mA && mC && mB) {
            for (int y = 0; y < h; y++)
                for (int x = 0; x < w; x++) {
                    const size_t k = size_t(h - 1 - y) * size_t(w) + size_t(x);
                    auto dif = [](u16 a, u16 b) {
                        return (abs(int(a >> 11) - int(b >> 11)) * 8 + abs(int(a >> 5 & 63) - int(b >> 5 & 63)) * 4 + abs(int(a & 31) - int(b & 31)) * 8) / 3;
                    };
                    const int e = std::min(255, std::max(0, std::min(dif(mA->px[k], mB->px[k]), dif(mB->px[k], mC->px[k])) - dif(mA->px[k], mC->px[k])) * 3);
                    d.punto(x, y, u32(e) << 16 | u32(e * 3 / 4) << 8 | u32(e / 4));
                }
            if (hayRegion) d.marco(0, 0, H.r, 0x40FF40);
        } else d.texto(w / 2 - 54, h / 2 - 3, "SIN VECINOS VALIDOS", 0xE0E0E0);
        if (!bmp24(dir + "/diferencias.bmp", d)) return fallo("diferencias.bmp");
    }
    if (!seguir()) return fallo("interrumpido");

    // ------------------------------------------------------------ cuadros.csv --
    {
        Texto t;
        t("archivo,presentacion,cuadro_gx,tiempo_s,papel,imagen,puntuacion,repetida,negra_pedida,intervenida,sonda,video,escala_pct,salto,imagenes_saltadas,dibujos,triangulos,pases,copias_hechas,copias_omitidas,"
          "formatos_hechos,formatos_evitados,dibujos_franja,mallas_fijas,mallas_nuevas,sinPrograma,bytes_subidos,ms_pintar,ms_gpu,esperas_fallidas,error_gl,ordenes,ordenes_guardadas,no_finitos\n");
        for (int i = 0; i < n; i++) {
            const Muestra& m = *v[size_t(i)];
            const BiznagaCuenta& c = m.m.cuenta;
            std::string papel;
            auto mas = [&](const char* q) { papel += (papel.empty() ? "" : "+") + std::string(q); };
            if (i == B) mas(provisional ? "sospechosa provisional" : "SOSPECHOSA");
            if (i == ve.a) mas("antes");
            if (i == ve.c) mas("despues");
            for (const Marca& k : in.marcas)
                if (k.pres == m.pres) mas("MARCA");
            for (const Candidato& k : in.autos)
                if (k.pres == m.pres && i != B) mas("otro candidato");
            t("%02d,%llu,", i + 1, ull(m.pres));
            if (m.m.gx) t("%llu", ull(m.m.gx));
            t(",%.4f,%s,%s,", m.m.t, papel.c_str(), m.estado == Muestra::LISTA ? "si" : m.motivo);
            if (hz[size_t(i)].mapa.empty()) t(",");
            else t("%.1f,", double(hz[size_t(i)].punt));
            t("%d,%d,%d,", !m.m.nueva, m.m.negra, m.m.intervenida);
            if (m.m.sonda >= 0) t("%s", nombreSonda(m.m.sonda));
            t(",%d,%.0f,%d,%u,", m.m.video, double(m.m.escala) * 100, m.m.salto, m.m.saltados);
            if (m.m.nueva)
                t("%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%.2f,", c.dibujos, c.triangulos, c.pases, c.copias, c.copiasOmitidas, c.formatosHechos, c.formatosEvitados, c.taller, c.mallasFijas, c.mallasNuevas, c.sinPrograma,
                  c.bytesSubidos, m.m.msPintar);
            else t(",,,,,,,,,,,,,");
            if (m.msGpu > 0) t("%.2f", m.msGpu);
            t(",%u,", m.m.sinSoltar);
            if (m.m.glError) t("0x%04x", m.m.glError);
            t(",%u,%zu,%u\n", m.traza.total, m.traza.op.size(), m.traza.malos);
        }
        if (!guardar(dir + "/cuadros.csv", t.s)) return fallo("cuadros.csv");
    }

    // ------------------------------------------------------------ dibujos.csv --
    Cambios cB, cC;
    u32 enZona[3] = {}, sinShaderZona = 0, sinShader = 0, nuevasZona = 0, faltanZona = 0;
    const Muestra* tres[3] = {mA, mB, mC};
    for (int i = 0; i < 3; i++)
        if (tres[i])
            for (const TrazaOp& o : tres[i]->traza.op) enZona[i] += hayRegion && !(o.bits & 1) && toca(o, zona);
    {
        if (mA && mB) cB = comparar(mA->traza, mB->traza);
        if (mB && mC) cC = comparar(mB->traza, mC->traza);
        Texto t;
        t("%s", kCabOps);
        // Primero lo que toca la región; dentro, en el orden en que se pintó.
        const struct { const Muestra* m; const char* p; const Cambios* c; } q[3] = {{mB, "SOSPECHOSA", &cB}, {mA, "antes", nullptr}, {mC, "despues", &cC}};
        for (int vuelta = 0; vuelta < 2; vuelta++) {
            for (auto& x : q) {
                if (!x.m) continue;
                for (size_t i = 0; i < x.m->traza.op.size(); i++) {
                    const TrazaOp& o = x.m->traza.op[i];
                    const bool z = hayRegion && toca(o, zona);
                    if (z != (vuelta == 0)) continue;
                    filaOp(t, x.p, *x.m, o, z, x.c && i < x.c->en.size() ? x.c->en[i] : "");
                }
                if (x.m == mB && mA)
                    for (u32 i : cB.faltan) {
                        const TrazaOp& o = mA->traza.op[i];
                        const bool z = hayRegion && toca(o, zona);
                        if (z == (vuelta == 0)) filaOp(t, "FALTA EN LA SOSPECHOSA", *mA, o, z, "estaba antes");
                    }
            }
        }
        for (auto& x : q)
            if (x.m && x.m->traza.total > x.m->traza.op.size()) t("# TRUNCADA: el cuadro %llu tuvo %u órdenes y se guardaron las primeras %zu\n", ull(x.m->pres), x.m->traza.total, x.m->traza.op.size());
        if (mB) {
            for (size_t i = 0; i < mB->traza.op.size(); i++) {
                const TrazaOp& o = mB->traza.op[i];
                const bool z = hayRegion && toca(o, zona);
                if (o.suerte & SU_SIN_SHADER) sinShader++, sinShaderZona += z;
                if (z && i < cB.en.size() && !(o.bits & 1) && !strcmp(cB.en[i], "NUEVA")) nuevasZona++;
            }
            if (mA)
                for (u32 i : cB.faltan) faltanZona += hayRegion && !(mA->traza.op[i].bits & 1) && toca(mA->traza.op[i], zona);
        }
        if (!guardar(dir + "/dibujos.csv", t.s)) return fallo("dibujos.csv");
        // Sin sospechoso claro puede ser cualquiera: las órdenes de todos los cuadros.
        if (provisional) {
            FILE* f = fopen((dir + "/dibujos_todos.csv").c_str(), "wb");
            bool ok = f && fputs(kCabOps, f) >= 0;
            for (int i = 0; i < n && ok; i++) {
                Texto k;
                for (const TrazaOp& o : v[size_t(i)]->traza.op) filaOp(k, "", *v[size_t(i)], o, false, "");
                ok = fwrite(k.s.data(), 1, k.s.size(), f) == k.s.size();
            }
            if (!volcarArchivo(f, ok)) return fallo("dibujos_todos.csv");
        }
    }
    if (!seguir()) return fallo("interrumpido");

    // ---------------------------------------------------------- incidente.txt --
    {
        Texto t;
        char fecha[64];
        const time_t ahora = time(nullptr);
        tm l{};
        localtime_r(&ahora, &l);
        strftime(fecha, sizeof fecha, "%Y-%m-%d %H:%M:%S", &l);
        t("INCIDENTE %d - Biznaga Skyward %s\n", in.id, cfg.version.c_str());
        t("Fecha: %s\nDisco: %s\nModo: BIZNAGA_GLITCH=%d, miniaturas de %dx%d\n", fecha, cfg.region.empty() ? "sin dato" : cfg.region.c_str(), cfg.modo, w, h);
        t("Motivo:");
        if (in.automatico) t(" detector automático");
        for (const Marca& m : in.marcas) t("%s marca manual en la presentación %llu (t = %.3f s)", in.automatico || &m != &in.marcas[0] ? " +" : "", ull(m.pres), m.t);
        t("\nVentana pedida: presentaciones %llu a %llu. Guardadas: %d", ull(in.desde), ull(in.hasta), n);
        if (n) t(" (%llu a %llu)", ull(v[0]->pres), ull(v[size_t(n - 1)]->pres));
        t("\n");
        std::string faltan;
        u64 sig = in.desde;
        auto rango = [&](u64 a, u64 b) {
            char s[64];
            snprintf(s, sizeof s, a == b ? "%s%llu" : "%s%llu-%llu", faltan.empty() ? "" : ", ", ull(a), ull(b));
            faltan += s;
        };
        for (const Muestra* m : v) {
            if (m->pres > sig) rango(sig, m->pres - 1);
            sig = m->pres + 1;
        }
        if (sig <= in.hasta) rango(sig, in.hasta);
        if (!faltan.empty()) t("AUSENTES: %s%s\n", faltan.c_str(), in.alSalir ? " (el juego se cerró antes de completar la ventana)" : "");
        int perdidas = 0;
        for (const Muestra* m : v) perdidas += m->estado != Muestra::LISTA;
        if (perdidas) t("Sin imagen: %d muestras (motivo en cuadros.csv); sus contadores sí están.\n", perdidas);

        t("\n== CUADRO SOSPECHOSO\n");
        if (!mB) t("Ninguno: no hay imágenes.\n");
        else {
            t("Presentación %llu, cuadro GX %llu%s\n", ull(mB->pres), ull(mB->m.gx), provisional ? "  ** SELECCIÓN PROVISIONAL **" : "");
            if (provisional) t("El detector no encontró un cuadro claro. Este es el que más se separa de sus vecinos;\nel fallo puede estar en cualquier imagen de cuadros/ anterior a la marca.\n");
            if (H.movil) t("OJO: parece un objeto en movimiento (se le ve a un lado antes y al otro después).\n");
            t("Tipo: %s\n", !H.hay ? "sin alerta" : H.global ? "destello de pantalla completa. AMBIGUO: un relámpago o un efecto del juego también es así" : "parche local");
            t("Puntuación: %.1f (mejor bloque %.1f) en %d bloques de 16x16. Umbrales: bloque %.0f, grupo %.0f, aislado %.0f, global %.0f en el %.0f %%\n", double(H.punt), double(H.pico), H.bloques,
              double(cfg.umbral.bloque), double(cfg.umbral.grupo), double(cfg.umbral.solo), double(cfg.umbral.global), double(cfg.umbral.parteGlobal) * 100);
            if (hayRegion)
                t("Región: (%d,%d)-(%d,%d) en la miniatura, origen arriba a la izquierda; (%d,%d)-(%d,%d) en el EFB de 640x456\n", H.r.x0, H.r.y0, H.r.x1, H.r.y1, zona.x0, zona.y0, zona.x1, zona.y1);
            if (!mA) t("Vecino anterior: AUSENTE (perdido, repintado, pantalla negra o fuera de la ventana)\n");
            if (!mC) t("Vecino posterior: AUSENTE\n");
        }
        if (in.autos.size() > 1 || in.agrupados) {
            t("Otros candidatos en la ventana:");
            for (const Candidato& c : in.autos)
                if (!mB || c.pres != mB->pres) t(" %llu (%.0f puntos)", ull(c.pres), double(c.h.punt));
            if (in.agrupados) t(" y %u más", in.agrupados);
            t("\n");
        }
        if (mB && (mA || mC)) {
            t("\n== QUÉ CAMBIÓ\n%-28s %12s %12s %12s\n", "", "antes", "SOSPECHOSA", "después");
            auto fila = [&](const char* q, auto f) {
                t("%-28s", q);
                for (const Muestra* m : tres) m ? t(" %12.1f", double(f(*m))) : t(" %12s", "-");
                t("\n");
            };
            fila("presentación", [](const Muestra& m) { return m.pres; });
            fila("cuadro GX", [](const Muestra& m) { return m.m.gx; });
            fila("dibujos hechos", [](const Muestra& m) { return m.m.cuenta.dibujos; });
            fila("dibujos sin shader", [](const Muestra& m) { return m.m.cuenta.sinPrograma; });
            fila("triángulos", [](const Muestra& m) { return m.m.cuenta.triangulos; });
            fila("pases", [](const Muestra& m) { return m.m.cuenta.pases; });
            fila("copias hechas", [](const Muestra& m) { return m.m.cuenta.copias; });
            fila("copias omitidas", [](const Muestra& m) { return m.m.cuenta.copiasOmitidas; });
            fila("cambios de formato", [](const Muestra& m) { return m.m.cuenta.formatosHechos; });
            fila("mallas nuevas", [](const Muestra& m) { return m.m.cuenta.mallasNuevas; });
            fila("escala, %", [](const Muestra& m) { return m.m.escala * 100; });
            fila("imágenes saltadas antes", [](const Muestra& m) { return m.m.saltados; });
            fila("KiB subidos", [](const Muestra& m) { return m.m.cuenta.bytesSubidos / 1024.f; });
            fila("esperas fallidas (total)", [](const Muestra& m) { return m.m.sinSoltar; });
            fila("valores no finitos", [](const Muestra& m) { return m.traza.malos; });
            if (hayRegion) t("%-28s %12u %12u %12u\n", "dibujos en la región", enZona[0], enZona[1], enZona[2]);
        }
        t("\n== PISTAS (no son la causa: hay que reproducirlo)\n");
        int pistas = 0;
        auto pista = [&](const char* f, auto... a) {
            t("- ");
            t(f, a...);
            t("\n");
            pistas++;
        };
        if (mB) {
            if (sinShader) pista("dibujos saltados porque su shader aún se compilaba: %u, en la región %u. Prueba BIZNAGA_SHADERS_ESPERA=1", sinShader, sinShaderZona);
            if (faltanZona) pista("dibujos de la región que estaban antes y aquí faltan: %u (busca FALTA en dibujos.csv)", faltanZona);
            if (nuevasZona) pista("dibujos de la región que antes no estaban: %u (busca NUEVA)", nuevasZona);
            if (mB->traza.malos) pista("matrices o vértices con valores no finitos: %u, ver abajo", mB->traza.malos);
            if (mB->m.glError) pista("OpenGL dio el error 0x%04x en este cuadro", mB->m.glError);
            if (mA && mB->m.sinSoltar != mA->m.sinSoltar) pista("%s", "la GPU no soltó a tiempo los datos de un cuadro anterior");
            if (mA && std::fabs(mB->m.escala - mA->m.escala) > .001f) pista("cambió la escala interna: de %.0f a %.0f %%. Prueba BIZNAGA_ESCALA=100", double(mA->m.escala) * 100, double(mB->m.escala) * 100);
            if (mA && mB->m.cuenta.copiasOmitidas != mA->m.cuenta.copiasOmitidas) pista("cambió el número de copias omitidas: de %u a %u", mA->m.cuenta.copiasOmitidas, mB->m.cuenta.copiasOmitidas);
            if (mB->traza.total > mB->traza.op.size()) pista("la lista de órdenes está truncada: %zu de %u", mB->traza.op.size(), mB->traza.total);
        }
        if (!pistas) t("- Ninguna: las órdenes y los contadores no explican la diferencia. Quedan la mezcla, el contenido de una textura o el driver.\n");
        if (mB && mB->traza.malos) {
            t("\n== VALORES NO FINITOS (los primeros 8)\n");
            for (u32 i = 0; i < std::min(8u, mB->traza.malos); i++) {
                const ValorMalo& x = mB->traza.malo[i];
                t("orden %u, %s, elemento %u = 0x%08x:", x.orden, nombreCampo(x.campo), x.indice, x.valor);
                for (int k = 0; k < (x.campo == 8 ? 3 : 12); k++) t(" %g", double(x.m[k]));
                t("\n");
            }
            t("Se revisan proyección, matrices y posiciones en coma flotante; no texturas ni constantes de color.\n");
        }
        t("\n== AJUSTES\nsalto de dibujo %s", mB && mB->m.salto ? "encendido" : "apagado");
        for (const char* e : {"BIZNAGA_GLITCH", "BIZNAGA_GLITCH_MAX", "BIZNAGA_GLITCH_ANCHO", "BIZNAGA_ESCALA", "BIZNAGA_META_FPS", "BIZNAGA_HUD_NITIDO", "BIZNAGA_SALTO", "BIZNAGA_HILO_GX", "BIZNAGA_MALLAS",
                              "BIZNAGA_LUZ_CACHE", "BIZNAGA_LEER_DST", "BIZNAGA_SHADERS_ESPERA", "BIZNAGA_SHADERS_HILO", "BIZNAGA_TRILINEAL", "BIZNAGA_SIN", "BIZNAGA_SONDA", "BIZNAGA_FOTOS", "BIZNAGA_MAPA",
                              "BIZNAGA_CONTROLES", "TUNA_DEBUG"})
            if (const char* q = getenv(e); q && *q) t(", %s=%s", e, q);
        t("\n\n== ARCHIVOS\ncomparacion.bmp   antes, sospechosa y después\ndiferencias.bmp   en claro, lo que solo está en la sospechosa; en verde, la región\n"
          "cuadros/          todas las imágenes; el número es el de cuadros.csv\ncuadros.csv       contadores de cada imagen\n"
          "dibujos.csv       órdenes gráficas de los tres cuadros, primero las de la región\n%s"
          "orden_local es el puesto dentro de su cuadro. shader, texturas, geometria, matrices y constantes son\nhuellas del contenido: iguales entre cuadros de la misma sesión si nada cambió.\n"
          "region=si dice que la orden puede tocar la zona; en muchos dibujos 3D solo se sabe que caen en la pantalla.\n"
          "Es un resumen: no basta para volver a dibujar el cuadro.\n", provisional ? "dibujos_todos.csv las órdenes de todos los cuadros\n" : "");
        if (!guardar(dir + "/incidente.txt", t.s)) return fallo("incidente.txt");
    }
    // ----------------------------------------------------------------- cuadros --
    for (int i = 0; i < n; i++) {
        if (!seguir()) return fallo("interrumpido");
        const Muestra& m = *v[size_t(i)];
        if (m.estado != Muestra::LISTA) continue;
        bool marca = false;
        for (const Marca& k : in.marcas) marca |= k.pres == m.pres;
        char b[96];
        snprintf(b, sizeof b, "/cuadros/%02d_p%06llu%s%s.bmp", i + 1, ull(m.pres), i == B ? provisional ? "_PROVISIONAL" : "_SOSPECHOSA" : "", marca ? "_MARCA" : "");
        if (!bmp565(dir + b, m.px, w, h)) return fallo("cuadros");
    }
    unlink(aviso.c_str());
    char b[200];
    if (mB) snprintf(b, sizeof b, "%s %llu, %.0f puntos, %d imágenes", provisional ? "sin candidato claro; provisional" : "sospechosa", ull(mB->pres), double(H.punt), n);
    else snprintf(b, sizeof b, "sin imágenes");
    resumen = b;
    return true;
}
}  // namespace bz
