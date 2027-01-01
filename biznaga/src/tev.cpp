#include "tev.h"

#include <stdarg.h>
#include <stdio.h>

#include <algorithm>

namespace bz {
LecturaDst lecturaDst = LD_NADA;
bool emularFp16 = false;

namespace {
struct Texto {
    std::string s;
    void operator()(const char* f, ...) __attribute__((format(printf, 2, 3))) {
        char b[2048];
        va_list ap;
        va_start(ap, f);
        vsnprintf(b, sizeof b, f, ap);
        va_end(ap);
        s += b;
    }
};
std::string f(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
std::string f(const char* fmt, ...) {
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    return b;
}

// ---------------------------------------------------------- una etapa TEV --
// Fuentes. Color: 0..7 registros (par: color, impar: alfa), 8 tex, 9 tex.a,
// 10 ras, 11 ras.a, 12 uno, 13 medio, 14 konst, 15 cero.
// Alfa: 0..3 registros, 4 tex.a, 5 ras.a, 6 konst, 7 cero.
struct Etapa {
    u8 a, b, c, d, sesgo, resta, recorta, escala, destino;
    bool compara() const { return sesgo == 3; }
};
Etapa etapaColor(u32 v) {
    return {u8(v >> 12 & 15), u8(v >> 8 & 15), u8(v >> 4 & 15), u8(v & 15), u8(v >> 16 & 3),
            u8(v >> 18 & 1), u8(v >> 19 & 1), u8(v >> 20 & 3), u8(v >> 22 & 3)};
}
Etapa etapaAlfa(u32 v) {
    return {u8(v >> 13 & 7), u8(v >> 10 & 7), u8(v >> 7 & 7), u8(v >> 4 & 7), u8(v >> 16 & 3),
            u8(v >> 18 & 1), u8(v >> 19 & 1), u8(v >> 20 & 3), u8(v >> 22 & 3)};
}
constexpr u8 kCeroC = 15, kUnoC = 12, kCeroA = 7;

// Qué entradas de la mezcla a..b por c hacen falta de verdad.
struct Usa { bool a, b, c, d; };
Usa usaColor(const Etapa& e) {
    if (e.compara()) return {e.c != kCeroC, e.c != kCeroC, e.c != kCeroC, e.d != kCeroC};
    Usa u{true, true, true, e.d != kCeroC};
    if (e.c == kCeroC || e.a == e.b) u.b = u.c = false;
    else if (e.c == kUnoC) u.a = u.c = false;
    if (u.a && e.a == kCeroC) u.a = false;
    if (u.b && e.b == kCeroC) u.b = false;
    if (!u.a && !u.b) u.c = false;
    return u;
}
Usa usaAlfa(const Etapa& e) {
    if (e.compara()) return {e.c != kCeroA, e.c != kCeroA, e.c != kCeroA, e.d != kCeroA};
    Usa u{true, true, true, e.d != kCeroA};
    if (e.c == kCeroA || e.a == e.b) u.b = u.c = false;
    if (u.a && e.a == kCeroA) u.a = false;
    if (u.b && e.b == kCeroA) u.b = false;
    if (!u.a && !u.b) u.c = false;
    return u;
}

struct Vivo {
    u8 color = 0, alfa = 0;    // registros por leer más adelante
    bool texC = false, texA = false, rasC = false, rasA = false, kc = false, ka = false;
};
void leeColor(Vivo& v, u8 src) {
    if (src < 8) (src & 1 ? v.alfa : v.color) |= 1 << (src >> 1);
    else if (src == 8) v.texC = true;
    else if (src == 9) v.texA = true;
    else if (src == 10) v.rasC = true;
    else if (src == 11) v.rasA = true;
    else if (src == 14) v.kc = true;
}
void leeAlfa(Vivo& v, u8 src) {
    if (src < 4) v.alfa |= 1 << src;
    else if (src == 4) v.texA = true;
    else if (src == 5) v.rasA = true;
    else if (src == 6) v.ka = true;
}
// Canales de la textura (o del color) que toca una lectura con canje.
bool canjeUsaColor(u8 t) { return (t & 3) != 3 || (t >> 2 & 3) != 3 || (t >> 4 & 3) != 3; }

struct Plan {
    bool color[16] = {}, alfa[16] = {};
    bool tex[16] = {};
    UsoTev uso;
    u8 leidosC = 0, leidosA = 0;  // registros cuyo valor inicial importa
};

bool indirectaActiva(const ClaveTev& k, int s) {
    const u32 c = k.indCmd[s];
    return k.indirectas && (c & 3) < k.indirectas && ((c >> 9 & 15) || (c >> 13 & 7) || (c >> 16 & 7) || (c >> 20 & 1));
}

Plan planear(const ClaveTev& k) {
    Plan p;
    Vivo v;
    const int n = k.etapas;
    v.color = 1 << etapaColor(k.color[n - 1]).destino;
    if (k.alfaViva) v.alfa = 1 << etapaAlfa(k.alfa[n - 1]).destino;
    bool anteriorPide = false;  // la etapa siguiente suma la coordenada de esta
    for (int s = n - 1; s >= 0; s--) {
        const Etapa ec = etapaColor(k.color[s]), ea = etapaAlfa(k.alfa[s]);
        Vivo in;
        const bool cv = v.color >> ec.destino & 1, av = v.alfa >> ea.destino & 1;
        p.color[s] = cv;
        p.alfa[s] = av;
        if (cv) v.color &= ~(1 << ec.destino);
        if (av) v.alfa &= ~(1 << ea.destino);
        if (cv) {
            const Usa u = usaColor(ec);
            if (u.a) leeColor(in, ec.a);
            if (u.b) leeColor(in, ec.b);
            if (u.c) leeColor(in, ec.c);
            if (u.d) leeColor(in, ec.d);
        }
        if (av) {
            const Usa u = usaAlfa(ea);
            // Comparar en alfa (menos el modo A8) mira las entradas de color.
            if (ea.compara() && ea.escala != 3 && u.a) {
                leeColor(in, ec.a);
                leeColor(in, ec.b);
            } else {
                if (u.a) leeAlfa(in, ea.a);
                if (u.b) leeAlfa(in, ea.b);
            }
            if (u.c) leeAlfa(in, ea.c);
            if (u.d) leeAlfa(in, ea.d);
        }
        v.color |= in.color;
        v.alfa |= in.alfa;
        const u16 o = k.orden[s];
        const bool activa = o >> 6 & 1;
        bool tex = activa && (in.texC || in.texA);
        if (k.zTex && s == n - 1 && activa) tex = true;
        p.tex[s] = tex;
        const int coord = o >> 3 & 7;
        const bool ind = indirectaActiva(k, s);
        if (tex) p.uso.texturas |= 1 << (o & 7);
        if (tex || anteriorPide) {
            if (coord < k.generadores) p.uso.coords |= 1 << coord;
            if (ind) {
                const int st = k.indCmd[s] & 3;
                p.uso.texturas |= 1 << (k.indRef >> (6 * st) & 7);
                const int ci = k.indRef >> (6 * st + 3) & 7;
                if (ci < k.generadores) p.uso.coords |= 1 << ci;
            }
            anteriorPide = ind && (k.indCmd[s] >> 20 & 1);
        }
        const int canal = o >> 7 & 7;
        if (canal < 2 && (in.rasC || in.rasA)) {
            const u8 t = k.canjes[k.alfa[s] & 3];
            const bool pideRgb = in.rasC ? canjeUsaColor(t) : false;
            const bool pideA = (in.rasC && ((t & 3) == 3 || (t >> 2 & 3) == 3 || (t >> 4 & 3) == 3)) || (in.rasA && (t >> 6) == 3);
            if (pideRgb || (in.rasA && (t >> 6) != 3)) p.uso.rasteriza |= 1 << canal;
            if (pideA) p.uso.rasteriza |= 4 << canal;
        }
    }
    p.leidosC = v.color;
    p.leidosA = v.alfa;
    return p;
}
}  // namespace

UsoTev simplificar(ClaveTev& k) {
    // Prueba de alfa que siempre pasa, en cualquiera de sus formas.
    {
        const int f0 = k.alfaPrueba & 7, f1 = k.alfaPrueba >> 3 & 7, op = k.alfaPrueba >> 6;
        const bool siempre = (f0 == 7 && f1 == 7 && op != 2) || (op == 1 && (f0 == 7 || f1 == 7)) || (op == 2 && ((f0 == 7 && f1 == 0) || (f0 == 0 && f1 == 7)));
        if (siempre) k.alfaPrueba = 0x3F;
        else k.alfaViva = 1;
    }
    if ((k.niebla >> 1) < 2) k.niebla = 0;
    const Plan p = planear(k);
    UsoTev uso = p.uso;
    // Etapas muertas del principio: fuera (las del final siempre están vivas).
    int primera = 0;
    while (primera < k.etapas - 1 && !p.color[primera] && !p.alfa[primera] && !k.indirectas) primera++;
    ClaveTev r = k;
    for (int s = 0; s < 16; s++) {
        const int o = s + primera;
        const bool hay = o < k.etapas;
        // Una mitad muerta se deja en "cero" con su mismo registro de destino
        // (que nadie lee después) y sus canjes, que la otra mitad usa.
        const bool comparaColor = hay && p.alfa[o] && etapaAlfa(k.alfa[o]).compara();
        r.color[s] = !hay ? 0 : p.color[o] || comparaColor ? k.color[o] : 0x08FFFFu | (k.color[o] & 0xC00000u);
        r.alfa[s] = !hay ? 0 : p.alfa[o] ? k.alfa[o] : 0x08FFF0u | (k.alfa[o] & 0xC0000Fu);
        r.orden[s] = hay ? k.orden[o] : 0;
        if (hay && !p.tex[o]) r.orden[s] &= ~u16(0x40);
        if (hay && !p.tex[o] && !k.indirectas) r.orden[s] &= ~u16(0x3F);
        r.ksel[s] = hay ? k.ksel[o] : 0;
        r.indCmd[s] = hay && k.indirectas ? k.indCmd[o] : 0;
    }
    r.etapas = u8(k.etapas - primera);
    if (!k.indirectas) r.indRef = 0, memset(r.indEscala, 0, 4);
    r.regAcotado &= u8(p.leidosC | p.leidosA);
    r.sesgoLod &= uso.texturas;
    // Vértice: solo lo que el píxel lee.
    for (int i = 0; i < 8; i++)
        if (!(uso.coords >> i & 1)) r.gen[i] = 0;
    r.proyectada &= uso.coords;
    u8 uvs = 0;
    bool pideNormal = false, pideNbt = false, pideTmi = false;
    for (int i = 0; i < 8; i++) {
        if (!(uso.coords >> i & 1)) continue;
        const int tipo = r.gen[i] >> 4 & 7, src = r.gen[i] >> 7 & 31;
        if (tipo == 1) pideNbt = true;
        if (tipo == 2 || tipo == 3) uso.rasteriza |= 5 << (tipo - 2);
        if (tipo == 0) {
            pideTmi = true;
            if (src == 1) pideNormal = true;
            if (src == 3 || src == 4) pideNbt = true;
            if (src >= 5 && src <= 12) uvs |= 1 << (src - 5);
        }
    }
    r.uv = k.uv & uvs;
    if (!pideTmi) r.tmi = 0;
    u8 clr = 0;
    for (int c = 0; c < 2; c++) {
        for (int al = 0; al < 2; al++) {
            u16& ctrl = r.canCtrl[al * 2 + c];
            if (!(uso.rasteriza >> (al * 2 + c) & 1)) {
                ctrl = 0;
                continue;
            }
            if (c >= k.canales) {
                ctrl = 1;  // sin canal: el color del vértice
                clr |= 1 << c;
                continue;
            }
            // Sin luces solo importa de dónde sale el material. Del registro no
            // puede quedar en 0, que significa «canal sin usar» y daba negro
            // con alfa 0.
            if (!(ctrl & 2)) ctrl = ctrl & 1 ? 1 : kMaterialReg;
            if (ctrl & 1) clr |= 1 << c;
            if (ctrl & 2) {
                if (ctrl & 0x40) clr |= 1 << c;
                if (!(ctrl >> 2 & 15) && !(ctrl >> 11 & 15)) ctrl &= 0x43;
                else if (((ctrl >> 7) & 3) || ((ctrl >> 9 & 1) && !(ctrl >> 10 & 1))) pideNormal = true;
            }
        }
    }
    r.clr = k.clr & clr;
    // Un color que el shader usa y el vértice no trae vale blanco.
    r.nrm = pideNbt ? k.nrm : pideNormal ? std::min<u8>(k.nrm, 1) : 0;
    r.generadores = 0;
    for (int i = 0; i < 8; i++)
        if (uso.coords >> i & 1) r.generadores = i + 1;
    r.canales = 0;
    for (int c = 0; c < 2; c++)
        if (uso.rasteriza >> c & 5) r.canales = c + 1;
    k = r;
    return uso;
}

namespace {
bool canalConLuz(const ClaveTev& k, int i) { return (k.canCtrl[i] & 2) && (k.canCtrl[i] & 0x783C); }
bool pideVista(const ClaveTev& k) {
    for (int i = 0; i < 4; i++) {
        const u16 c = k.canCtrl[i];
        // Sin atenuación especular la luz depende de la posición.
        if (canalConLuz(k, i) && (!(c >> 9 & 1) || (c >> 10 & 1))) return true;
    }
    for (int i = 0; i < k.generadores; i++)
        if ((k.gen[i] >> 4 & 7) == 1) return true;
    return false;
}
bool pideNormalVista(const ClaveTev& k) {
    for (int i = 0; i < 4; i++)
        if (canalConLuz(k, i) && k.nrm) return true;
    for (int i = 0; i < k.generadores; i++)
        if ((k.gen[i] >> 4 & 7) == 1) return true;
    return false;
}
}  // namespace

Disposicion disponer(const ClaveTev& k) {
    Disposicion d;
    int n = 4;
    for (int i = 0; i < 8; i++) d.gen[i] = d.post[i] = -1;
    if (!k.paleta) {
        if (pideVista(k)) d.vista = n, n += 3;
        if (pideNormalVista(k)) d.normal = n, n += 3;
    }
    for (int i = 0; i < k.generadores; i++) {
        if ((k.gen[i] >> 4 & 7) != 0 || !k.gen[i]) continue;
        if (!k.tmi) d.gen[i] = n, n += 3;
        if ((k.gen[i] >> 15) || k.tmi) d.post[i] = n, n += 3;
    }
    if (k.paleta) {
        d.paletaP = n, n += 3 * kRanuras;
        if (pideNormalVista(k)) d.paletaN = n, n += 3 * kRanuras;
    }
    if (k.tmi) d.escUv = n, n += 2, d.xm = n, n += 3 * kRanuras;
    d.total = n;
    return d;
}

// ----------------------------------------------------------------- vértices --
static std::string verticesSuelto(const ClaveTev& k) {
    const Disposicion d = disponer(k);
    Texto o;
    o("#version 320 es\nprecision highp float;\nprecision highp int;\n");
    o("layout(std140, binding = 0) uniform Geo { vec4 g[%d]; };\n", d.total);
    bool luces = false;
    for (int i = 0; i < 4; i++) luces |= (k.canCtrl[i] && !(k.canCtrl[i] == 1));
    if (luces) o("layout(std140, binding = 2) uniform Luz { vec4 mat[2]; vec4 amb[2]; vec4 l[40]; };\n");
    o("layout(location = 0) in vec4 a_pos;\n");
    if (k.nrm) o("layout(location = 1) in vec3 a_nrm;\n");
    if (k.nrm > 1) o("layout(location = 2) in vec3 a_bin;\nlayout(location = 3) in vec3 a_tan;\n");
    if (k.clr & 1) o("layout(location = 4) in vec4 a_clr0;\n");
    if (k.clr & 2) o("layout(location = 5) in vec4 a_clr1;\n");
    for (int i = 0; i < 8; i++)
        if (k.uv >> i & 1) o("layout(location = %d) in vec2 a_uv%d;\n", 6 + i, i);
    if (k.tmi) o("layout(location = 14) in uvec4 a_tmA;\nlayout(location = 15) in uvec4 a_tmB;\n");
    for (int c = 0; c < 2; c++)
        if (k.canCtrl[c] || k.canCtrl[2 + c]) o("out mediump vec4 v_clr%d;\n", c);
    for (int i = 0; i < k.generadores; i++)
        if (k.gen[i]) o("out highp %s v_uv%d;\n", k.proyectada >> i & 1 ? "vec3" : "vec2", i);
    o("vec3 por(int r, vec4 v) { return vec3(dot(g[r], v), dot(g[r + 1], v), dot(g[r + 2], v)); }\n");
    o("vec3 por3(int r, vec3 v) { return vec3(dot(g[r].xyz, v), dot(g[r + 1].xyz, v), dot(g[r + 2].xyz, v)); }\n");
    o("void main() {\n  vec4 p = vec4(a_pos.xyz, 1.0);\n");
    const bool vista = pideVista(k) || k.paleta, normal = pideNormalVista(k);
    if (k.paleta) {
        o("  int m = int(a_pos.w) * 3;\n  vec3 pos = por(%d + m, p);\n  vec4 q = vec4(pos, 1.0);\n", d.paletaP);
        o("  gl_Position = vec4(dot(g[0], q), dot(g[1], q), dot(g[2], q), dot(g[3], q));\n");
    } else {
        o("  gl_Position = vec4(dot(g[0], p), dot(g[1], p), dot(g[2], p), dot(g[3], p));\n");
        if (vista) o("  vec3 pos = por(%d, p);\n", d.vista);
    }
    if (normal) {
        const std::string base = k.paleta ? f("%d + m", d.paletaN) : f("%d", d.normal);
        if (k.nrm) o("  vec3 n = por3(%s, a_nrm);\n  n *= inversesqrt(max(dot(n, n), 1e-12));\n", base.c_str());
        else o("  vec3 n = vec3(0.0, 0.0, 1.0);\n");
        if (k.nrm > 1) o("  vec3 bi = por3(%s, a_bin), ta = por3(%s, a_tan);\n", base.c_str(), base.c_str());
    }
    // Canales de color.
    for (int c = 0; c < 2; c++) {
        if (!k.canCtrl[c] && !k.canCtrl[2 + c]) continue;
        const std::string vc = k.clr >> c & 1 ? f("a_clr%d", c) : std::string("vec4(1.0)");
        o("  vec4 cv%d = %s, cs%d = vec4(1.0);\n", c, vc.c_str(), c);
        for (int al = 0; al < 2; al++) {
            const u16 ctrl = k.canCtrl[al * 2 + c];
            if (!ctrl && !(k.canCtrl[(1 - al) * 2 + c])) continue;
            const char* sw = al ? "a" : "rgb";
            const std::string mat = ctrl & 1 ? f("cv%d.%s", c, sw) : luces ? f("mat[%d].%s", c, sw) : f("cv%d.%s", c, sw);
            if (!(ctrl & 2)) {
                o("  cs%d.%s = %s;\n", c, sw, mat.c_str());
                continue;
            }
            const std::string amb = ctrl & 0x40 ? f("cv%d.%s", c, sw) : f("amb[%d].%s", c, sw);
            o("  {\n    %s luz = %s;\n", al ? "float" : "vec3", amb.c_str());
            const int masc = (ctrl >> 2 & 15) | (ctrl >> 11 & 15) << 4;
            const int dif = ctrl >> 7 & 3;
            const bool aten = ctrl >> 9 & 1, foco = ctrl >> 10 & 1;
            const char* nn = normal ? "n" : "vec3(0.0, 0.0, 1.0)";
            for (int i = 0; i < 8; i++) {
                if (!(masc >> i & 1)) continue;
                const int b = i * 5;
                o("    {\n");
                if (aten && !foco) {
                    // Especular: la "posición" es la dirección y se atenúa
                    // con el semivector.
                    o("      vec3 L = l[%d].xyz;\n      L *= inversesqrt(max(dot(L, L), 1e-20));\n", b + 3);
                    o("      float c = dot(%s, L) >= 0.0 ? max(0.0, dot(%s, l[%d].xyz)) : 0.0;\n", nn, nn, b + 4);
                    o("      vec3 e = vec3(1.0, c, c * c);\n");
                    o("      float at = max(0.0, dot(l[%d].xyz, e)) / max(dot(l[%d].xyz, e), 1e-12);\n", b + 1, b + 2);
                } else {
                    // max(): una luz sobre el propio vértice daría NaN, que
                    // la Mali no convierte en 0 al recortar.
                    o("      vec3 L = l[%d].xyz - pos;\n      float d2 = max(dot(L, L), 1e-12), id = inversesqrt(d2);\n      L *= id;\n", b + 3);
                    if (aten) {
                        o("      float c = max(0.0, dot(L, l[%d].xyz));\n", b + 4);
                        o("      float at = max(0.0, dot(l[%d].xyz, vec3(1.0, c, c * c))) / max(dot(l[%d].xyz, vec3(1.0, d2 * id, d2)), 1e-12);\n", b + 1, b + 2);
                    } else {
                        o("      float at = 1.0;\n");
                    }
                }
                if (dif == 1) o("      at *= dot(L, %s);\n", nn);
                else if (dif) o("      at *= max(0.0, dot(L, %s));\n", nn);
                o("      luz += at * l[%d].%s;\n    }\n", b, sw);
            }
            o("    cs%d.%s = %s * clamp(luz, 0.0, 1.0);\n  }\n", c, sw, mat.c_str());
        }
        o("  v_clr%d = cs%d;\n", c, c);
    }
    // Coordenadas. Las matrices ya vienen con la escala del formato, la del
    // tamaño de textura y (sin normalizar) la segunda matriz incluidas.
    for (int i = 0; i < k.generadores; i++) {
        const u16 gi = k.gen[i];
        if (!gi) continue;
        const int tipo = gi >> 4 & 7, src = gi >> 7 & 31;
        const bool q = k.proyectada >> i & 1;
        if (tipo == 2 || tipo == 3) {
            o("  v_uv%d = %s;\n", i, q ? f("vec3(v_clr%d.rg, 1.0)", tipo - 2).c_str() : f("v_clr%d.rg", tipo - 2).c_str());
            continue;
        }
        if (tipo == 1) {  // relieve: necesita la coordenada de otro generador
            o("  v_uv%d%s = vec2(0.0);\n", i, q ? ".xy" : "");
            if (q) o("  v_uv%d.z = 1.0;\n", i);
            continue;
        }
        std::string e = "vec4(0.0, 0.0, 1.0, 1.0)";
        if (src == 0) e = "p";
        else if (src == 1 && k.nrm) e = "vec4(a_nrm, 1.0)";
        else if (src == 3 && k.nrm > 1) e = "vec4(a_tan, 1.0)";
        else if (src == 4 && k.nrm > 1) e = "vec4(a_bin, 1.0)";
        else if (src >= 5 && src <= 12 && (k.uv >> (src - 5) & 1)) e = f("vec4(a_uv%d, 1.0, 1.0)", src - 5);
        o("  {\n    vec4 s = %s;\n", e.c_str());
        if (k.tmi && (src == 0 || src >= 5)) o("    s.xy%s *= g[%d].%c;\n", src ? "" : "z", d.escUv + i / 4, "xyzw"[i & 3]);
        if (!(gi >> 2 & 1)) o("    s.z = 1.0;\n");
        std::string fila = f("%d", d.gen[i]);
        if (k.tmi) {
            o("    int r = %d + int(%s.%c) * 3;\n", d.xm, i < 4 ? "a_tmA" : "a_tmB", "xyzw"[i & 3]);
            fila = "r";
        }
        const bool post = d.post[i] >= 0;
        if (post || q) {
            o("    vec3 t = por(%s, s);\n", fila.c_str());
            if (post && k.tmi && !(gi >> 1 & 1)) o("    t.z = 1.0;\n");
            if (gi >> 15) o("    t *= inversesqrt(max(dot(t, t), 1e-12));\n");
            if (post) o("    t = por(%d, vec4(t, 1.0));\n", d.post[i]);
            o("    v_uv%d = t%s;\n", i, q ? "" : ".xy");
        } else {
            o("    v_uv%d = vec2(dot(g[%s], s), dot(g[%s + 1], s));\n", i, fila.c_str(), fila.c_str());
        }
        o("  }\n");
    }
    o("}\n");
    return o.s;
}

// ------------------------------------------------------------------ píxeles --
namespace {
struct Rango {
    float lo = 0, hi = 1;
    bool cabe() const { return lo >= -0.001f && hi <= 1.001f; }
};
const char* kKonst[4] = {"k[0]", "k[1]", "k[2]", "k[3]"};
std::string konstColor(int sel) {
    if (sel < 8) return f("vec3(%.6f)", (8 - sel) / 8.0);
    if (sel >= 12 && sel < 16) return f("%s.rgb", kKonst[sel - 12]);
    if (sel >= 16) return f("vec3(%s.%c)", kKonst[sel & 3], "rgba"[(sel - 16) >> 2]);
    return "vec3(0.0)";
}
std::string konstAlfa(int sel) {
    if (sel < 8) return f("%.6f", (8 - sel) / 8.0);
    if (sel >= 16) return f("%s.%c", kKonst[sel & 3], "rgba"[(sel - 16) >> 2]);
    return "0.0";
}
std::string canje(u8 t) {
    std::string s = ".";
    for (int i = 0; i < 4; i++) s += "rgba"[t >> (2 * i) & 3];
    return s == ".rgba" ? "" : s;
}

struct Generador {
    const ClaveTev& k;
    Texto o;
    Rango rc[4], ra[4];

    std::string colorEntrada(u8 s, Rango& r, bool envuelve, const std::string& kc) {
        r = {};
        std::string e;
        switch (s) {
        case 8: return "tx.rgb";
        case 9: return "tx.aaa";
        case 10: return "rs.rgb";
        case 11: return "rs.aaa";
        case 12: r = {1, 1}; return "vec3(1.0)";
        case 13: r = {.502f, .502f}; return "vec3(0.501961)";
        case 14: return kc;
        case 15: r = {0, 0}; return "vec3(0.0)";
        default: break;
        }
        const int n = s >> 1;
        r = s & 1 ? ra[n] : rc[n];
        e = s & 1 ? f("vec3(a%d)", n) : f("c%d", n);
        if (envuelve && !r.cabe()) {
            r = {};
            return "env3(" + e + ")";
        }
        return e;
    }
    std::string alfaEntrada(u8 s, Rango& r, bool envuelve, const std::string& ka) {
        r = {};
        if (s == 4) return "tx.a";
        if (s == 5) return "rs.a";
        if (s == 6) return ka;
        if (s == 7) {
            r = {0, 0};
            return "0.0";
        }
        r = ra[s];
        const std::string e = f("a%d", s);
        if (envuelve && !r.cabe()) {
            r = {};
            return "env1(" + e + ")";
        }
        return e;
    }
    // (d + sesgo ± mezcla(a, b, c)) * escala, sin las partes que valen cero.
    std::string operacion(const Etapa& e, const Usa& u, const std::string in[4], const Rango ri[4], bool color, Rango& r) {
        const char* cero = color ? "vec3(0.0)" : "0.0";
        std::string m;
        Rango rm{0, 0};
        const u8 zero = color ? kCeroC : kCeroA;
        const bool soloA = e.c == zero || e.a == e.b, soloB = color && e.c == kUnoC && !soloA;
        if (soloA) {
            if (u.a) m = in[0], rm = ri[0];
        } else if (soloB) {
            if (u.b) m = in[1], rm = ri[1];
        } else if (u.a && u.b) {
            m = f("mix(%s, %s, %s)", in[0].c_str(), in[1].c_str(), in[2].c_str());
            rm = {std::min(ri[0].lo, ri[1].lo), std::max(ri[0].hi, ri[1].hi)};
        } else if (u.b) {
            m = f("%s * %s", in[1].c_str(), in[2].c_str());
            rm = {0, ri[1].hi * ri[2].hi};
        } else if (u.a) {
            m = f("%s * (1.0 - %s)", in[0].c_str(), in[2].c_str());
            rm = {0, ri[0].hi * (1 - ri[2].lo)};
        }
        std::string s;
        r = {0, 0};
        if (u.d) s = in[3], r = ri[3];
        if (!m.empty()) {
            if (e.resta) {
                s = s.empty() ? "-(" + m + ")" : s + " - " + m;
                r = {r.lo - rm.hi, r.hi - rm.lo};
            } else {
                s = s.empty() ? m : s + " + " + m;
                r = {r.lo + rm.lo, r.hi + rm.hi};
            }
        }
        if (s.empty()) s = cero;
        if (e.sesgo == 1) s += " + 0.501961", r.lo += .502f, r.hi += .502f;
        if (e.sesgo == 2) s += " - 0.501961", r.lo -= .502f, r.hi -= .502f;
        if (e.escala) {
            const float q = e.escala == 1 ? 2.f : e.escala == 2 ? 4.f : .5f;
            s = f("(%s) * %.1f", s.c_str(), q);
            r.lo *= q, r.hi *= q;
        }
        return s;
    }
    std::string comparar(const Etapa& e, const std::string a, const std::string b, const std::string ca, const std::string cb, bool color) {
        const int modo = e.escala;
        const bool igual = e.resta;
        if (modo == 3) {  // canal a canal
            if (color) {
                return igual ? f("(1.0 - step(0.00196, abs(%s - %s)))", a.c_str(), b.c_str())
                             : f("step(0.00196, %s - %s)", a.c_str(), b.c_str());
            }
            return igual ? f("(abs(%s - %s) < 0.00196 ? 1.0 : 0.0)", a.c_str(), b.c_str())
                         : f("(%s - %s > 0.00196 ? 1.0 : 0.0)", a.c_str(), b.c_str());
        }
        if (modo == 0)
            return igual ? f("(abs((%s).r - (%s).r) < 0.00196 ? 1.0 : 0.0)", ca.c_str(), cb.c_str())
                         : f("((%s).r - (%s).r > 0.00196 ? 1.0 : 0.0)", ca.c_str(), cb.c_str());
        const char* fn = modo == 1 ? "junta16" : "junta24";
        return f("(%s(%s) %s %s(%s) ? 1.0 : 0.0)", fn, ca.c_str(), igual ? "==" : ">", fn, cb.c_str());
    }
};

std::string pruebaAlfa(int fn, const char* ref) {
    static const char* op[8] = {"", "<", "==", "<=", ">", "!=", ">=", ""};
    if (fn == 0) return "false";
    if (fn == 7) return "true";
    return f("(at %s %s)", op[fn], ref);
}
}  // namespace

static std::string pixelesSuelto(const ClaveTev& k) {
    const Plan p = planear(k);
    Generador G{k, {}, {}, {}};
    Texto& o = G.o;
    o("#version 320 es\n");
    if ((k.logicaOr & 1) && lecturaDst == LD_EXT) o("#extension GL_EXT_shader_framebuffer_fetch : require\n");
    if ((k.logicaOr & 1) && lecturaDst == LD_ARM) o("#extension GL_ARM_shader_framebuffer_fetch : require\n");
    if (!k.zTex && k.alfaPrueba == 0x3F) o("layout(early_fragment_tests) in;\n");
    o("precision mediump float;\nprecision mediump int;\nprecision mediump sampler2D;\n");
    o("layout(std140, binding = 1) uniform Pix {\n"
      "  vec4 reg[4]; vec4 k[4]; highp vec4 ref; vec4 nieblaColor; highp vec4 niebla;\n"
      "  highp vec4 im[6]; highp vec4 tt[8]; vec4 lod[2];\n};\n");
    for (int i = 0; i < 8; i++)
        if (p.uso.texturas >> i & 1) o("layout(binding = %d) uniform sampler2D t%d;\n", i, i);
    for (int c = 0; c < 2; c++)
        if (k.canCtrl[c] || k.canCtrl[2 + c]) o("in vec4 v_clr%d;\n", c);
    for (int i = 0; i < k.generadores; i++)
        if (k.gen[i]) o("in highp %s v_uv%d;\n", k.proyectada >> i & 1 ? "vec3" : "vec2", i);
    if ((k.logicaOr & 1) && lecturaDst == LD_EXT) o("inout vec4 o_c;\n");
    else o("out vec4 o_c;\n");
    // Las entradas A, B y C del TEV son los 8 bits bajos del registro.
    o("vec3 env3(highp vec3 x) { return x - floor(x * 0.99609375 + 0.00195) * 1.00392157; }\n"
      "float env1(highp float x) { return x - floor(x * 0.99609375 + 0.00195) * 1.00392157; }\n"
      "highp float junta16(highp vec3 v) { return dot(floor(v.rg * 255.0 + 0.5), vec2(1.0, 256.0)); }\n"
      "highp float junta24(highp vec3 v) { return dot(floor(v * 255.0 + 0.5), vec3(1.0, 256.0, 65536.0)); }\n");
    if (emularFp16) {
        o("float h1(highp float x) { return unpackHalf2x16(packHalf2x16(vec2(x, 0.0))).x; }\n"
          "vec3 h3(highp vec3 x) { return vec3(h1(x.x), h1(x.y), h1(x.z)); }\nvec4 h4(highp vec4 x) { return vec4(h3(x.rgb), h1(x.a)); }\n");
    }
    const char *h1 = emularFp16 ? "h1" : "", *h3 = emularFp16 ? "h3" : "", *h4 = emularFp16 ? "h4" : "";
    o("void main() {\n");
    for (int i = 0; i < 4; i++) {
        const bool acotado = k.regAcotado >> i & 1;
        G.rc[i] = G.ra[i] = acotado ? Rango{} : Rango{-4.02f, 4.02f};
        o("  vec3 c%d%s; float a%d%s;\n", i, p.leidosC >> i & 1 ? f(" = reg[%d].rgb", i).c_str() : "", i,
          p.leidosA >> i & 1 ? f(" = reg[%d].a", i).c_str() : "");
    }
    // Coordenada `c` lista para muestrear.
    auto uv = [&](int c) {
        if (c >= k.generadores || !k.gen[c]) return std::string("vec2(0.0)");
        return k.proyectada >> c & 1 ? f("(v_uv%d.xy / v_uv%d.z)", c, c) : f("v_uv%d", c);
    };
    auto muestra = [&](int mapa, const std::string& coord) {
        if (k.sesgoLod >> mapa & 1) return f("texture(t%d, %s, lod[%d].%c)", mapa, coord.c_str(), mapa >> 2, "xyzw"[mapa & 3]);
        return f("texture(t%d, %s)", mapa, coord.c_str());
    };
    for (int s = 0; s < k.indirectas; s++) {
        const int mapa = k.indRef >> (6 * s) & 7, coord = k.indRef >> (6 * s + 3) & 7;
        if (!(p.uso.texturas >> mapa & 1)) {
            o("  highp vec3 in%d = vec3(0.0);\n", s);
            continue;
        }
        const int es = k.indEscala[s] & 15, et = k.indEscala[s] >> 4;
        // Con etapas indirectas las coordenadas llegan en texeles: la misma puede
        // leer dos texturas de distinto tamaño.
        o("  highp vec3 in%d = floor(texture(t%d, %s * tt[%d].zw * vec2(%.8f, %.8f)).abg * 255.0 + 0.5);\n", s, mapa, uv(coord).c_str(), mapa,
          1.0 / (1 << es), 1.0 / (1 << et));
    }
    bool hayAcum = false;
    for (int s = 0; s < k.etapas; s++) hayAcum |= k.indirectas && (k.indCmd[s] >> 20 & 1);
    if (k.indirectas) o("  highp vec2 tc = vec2(0.0);\n");

    std::string zMuestra;
    for (int s = 0; s < k.etapas; s++) {
        const u16 ord = k.orden[s];
        const int mapa = ord & 7, coord = ord >> 3 & 7, canal = ord >> 7 & 7;
        const Etapa ec = etapaColor(k.color[s]), ea = etapaAlfa(k.alfa[s]);
        if (!p.color[s] && !p.alfa[s] && !p.tex[s] && !hayAcum) continue;
        o("  {\n");
        if (k.indirectas && (p.tex[s] || hayAcum)) {
            // En texeles, como el hardware: matriz fija o dinámica (S/T),
            // envoltura de la coordenada normal y suma a la etapa anterior.
            const u32 ind = k.indCmd[s];
            const std::string base = uv(coord);
            if (!indirectaActiva(k, s)) {
                o("    tc = %s;\n", base.c_str());
            } else {
                const int bt = ind & 3, fm = ind >> 2 & 3, sg = ind >> 4 & 7, mid = ind >> 9 & 15;
                // 5, 4 y 3 bits: los de arriba del byte (los de abajo son para el alfa).
                static const char* div[4] = {"", "0.125", "0.0625", "0.03125"};
                o("    highp vec2 T = %s;\n    highp vec3 d = in%d;\n", base.c_str(), bt);
                if (fm) o("    d = floor(d * %s);\n", div[fm]);
                const char* v = fm ? "1.0" : "-128.0";
                if (sg) o("    d += vec3(%s, %s, %s);\n", sg & 1 ? v : "0.0", sg & 2 ? v : "0.0", sg & 4 ? v : "0.0");
                std::string mv = "vec2(0.0)";
                const int m = (mid & 3) - 1;
                if (m >= 0 && mid < 4) mv = f("vec2(dot(im[%d].xyz, d), dot(im[%d].xyz, d))", 2 * m, 2 * m + 1);
                else if (m >= 0 && mid < 8) mv = f("T * d.x * im[%d].w", 2 * m);
                else if (m >= 0 && mid < 12) mv = f("T * d.y * im[%d].w", 2 * m);
                auto env = [&](int w, const char* c) {
                    static const char* t[6] = {"", "256.0", "128.0", "64.0", "32.0", "16.0"};
                    if (w == 6) return std::string("0.0");
                    if (w == 0 || w == 7) return f("T.%s", c);
                    return f("mod(T.%s, %s)", c, t[w]);
                };
                o("    tc = %svec2(%s, %s) + %s;\n", ind >> 20 & 1 ? "tc + " : "", env(ind >> 13 & 7, "x").c_str(),
                  env(ind >> 16 & 7, "y").c_str(), mv.c_str());
            }
        }
        if (p.tex[s]) {
            const std::string t = canje(k.canjes[k.alfa[s] >> 2 & 3]);
            const std::string cd = k.indirectas ? f("tc * tt[%d].zw", mapa) : uv(coord);
            if (!k.indirectas && (k.proyectada >> coord & 1) && coord < k.generadores && k.gen[coord] && !(k.sesgoLod >> mapa & 1))
                o("    vec4 tx = %s(textureProj(t%d, v_uv%d)%s);\n", h4, mapa, coord, t.c_str());
            else o("    vec4 tx = %s(%s%s);\n", h4, muestra(mapa, cd).c_str(), t.c_str());
        } else {
            o("    const vec4 tx = vec4(0.0);\n");
        }
        if (canal < 2 && (k.canCtrl[canal] || k.canCtrl[2 + canal])) o("    vec4 rs = %s(v_clr%d%s);\n", h4, canal, canje(k.canjes[k.alfa[s] & 3]).c_str());
        else o("    const vec4 rs = vec4(0.0);\n");
        const std::string kc = konstColor(k.ksel[s] & 31), ka = konstAlfa(k.ksel[s] >> 5 & 31);
        std::string ca, cb;  // entradas de color para comparar
        Rango ri[4], r;
        std::string in[4];
        const Usa uc = usaColor(ec), ua = usaAlfa(ea);
        const bool alfaMiraColor = p.alfa[s] && ea.compara() && ea.escala != 3 && ua.a;
        if (p.color[s] || alfaMiraColor) {
            in[0] = G.colorEntrada(ec.a, ri[0], true, kc);
            in[1] = G.colorEntrada(ec.b, ri[1], true, kc);
            in[2] = G.colorEntrada(ec.c, ri[2], true, kc);
            in[3] = G.colorEntrada(ec.d, ri[3], false, kc);
            ca = in[0], cb = in[1];
        }
        std::string exC, exA;
        Rango rC, rA;
        if (p.color[s]) {
            if (ec.compara()) {
                if (!uc.c) exC = "vec3(0.0)", r = {0, 0};
                else exC = f("%s * %s", G.comparar(ec, in[0], in[1], ca, cb, true).c_str(), in[2].c_str()), r = {0, ri[2].hi};
                if (uc.d) exC = in[3] + " + " + exC, r.lo += ri[3].lo, r.hi += ri[3].hi;
            } else {
                exC = G.operacion(ec, uc, in, ri, true, r);
            }
            if (ec.recorta) {
                if (!r.cabe()) exC = "clamp(" + exC + ", 0.0, 1.0)", r = {std::max(r.lo, 0.f), std::min(r.hi, 1.f)};
            } else if (r.lo < -4.02f || r.hi > 4.02f) {
                exC = "clamp(" + exC + ", -4.01569, 4.01176)", r = {-4.02f, 4.02f};
            }
            rC = r;
        }
        if (p.alfa[s]) {
            in[0] = G.alfaEntrada(ea.a, ri[0], true, ka);
            in[1] = G.alfaEntrada(ea.b, ri[1], true, ka);
            in[2] = G.alfaEntrada(ea.c, ri[2], true, ka);
            in[3] = G.alfaEntrada(ea.d, ri[3], false, ka);
            if (ea.compara()) {
                if (!ua.c) exA = "0.0", r = {0, 0};
                else exA = f("%s * %s", G.comparar(ea, in[0], in[1], ca, cb, false).c_str(), in[2].c_str()), r = {0, ri[2].hi};
                if (ua.d) exA = in[3] + " + " + exA, r.lo += ri[3].lo, r.hi += ri[3].hi;
            } else {
                exA = G.operacion(ea, ua, in, ri, false, r);
            }
            if (ea.recorta) {
                if (!r.cabe()) exA = "clamp(" + exA + ", 0.0, 1.0)", r = {std::max(r.lo, 0.f), std::min(r.hi, 1.f)};
            } else if (r.lo < -4.02f || r.hi > 4.02f) {
                exA = "clamp(" + exA + ", -4.01569, 4.01176)", r = {-4.02f, 4.02f};
            }
            rA = r;
        }
        // Las dos mitades leen los registros de antes de la etapa.
        if (p.color[s]) o("    vec3 nc = %s(%s);\n", h3, exC.c_str());
        if (p.alfa[s]) o("    a%d = %s(%s);\n", ea.destino, h1, exA.c_str()), G.ra[ea.destino] = rA;
        if (p.color[s]) o("    c%d = nc;\n", ec.destino), G.rc[ec.destino] = rC;
        if (k.zTex && s == k.etapas - 1) {
            static const char* tipo[4] = {"floor(z.a * 255.0 + 0.5)", "floor(z.r * 255.0 + 0.5) + floor(z.a * 255.0 + 0.5) * 256.0",
                                          "dot(floor(z.rgb * 255.0 + 0.5), vec3(65536.0, 256.0, 1.0))",
                                          "dot(floor(z.rgb * 255.0 + 0.5), vec3(65536.0, 256.0, 1.0))"};
            o("    highp vec4 z = tx;\n    highp float zv = (%s) / 16777215.0 + ref.z;\n", tipo[k.zTex & 3]);
            if ((k.zTex >> 2) == 1) o("    zv += gl_FragCoord.z;\n");
            // z de 24 bits: da la vuelta en vez de saturar
            o("    gl_FragDepth = zv - floor(zv);\n");
        }
        o("  }\n");
    }
    const int dc = etapaColor(k.color[k.etapas - 1]).destino, da = etapaAlfa(k.alfa[k.etapas - 1]).destino;
    o("  vec3 col = %s;\n", G.rc[dc].cabe() ? f("c%d", dc).c_str() : f("env3(c%d)", dc).c_str());
    o("  float alf = %s;\n", !k.alfaViva ? "1.0" : G.ra[da].cabe() ? f("a%d", da).c_str() : f("env1(a%d)", da).c_str());
    if (k.alfaPrueba != 0x3F) {
        static const char* op[4] = {"&&", "||", "!=", "=="};
        o("  highp float at = floor(alf * 255.0 + 0.5);\n  if (!(%s %s %s)) discard;\n", pruebaAlfa(k.alfaPrueba & 7, "ref.x").c_str(),
          op[k.alfaPrueba >> 6], pruebaAlfa(k.alfaPrueba >> 3 & 7, "ref.y").c_str());
    }
    if (k.niebla) {
        const char* z = k.zTex ? "gl_FragDepth" : "gl_FragCoord.z";
        if (k.niebla & 1) o("  highp float ze = niebla.x * %s - niebla.y;\n", z);
        else o("  highp float ze = niebla.x / (niebla.z - %s * niebla.w) - niebla.y;\n", z);
        o("  float nb = clamp(ze, 0.0, 1.0);\n");
        switch (k.niebla >> 1) {
        case 4: o("  nb = 1.0 - exp2(-8.0 * nb);\n"); break;
        case 5: o("  nb = 1.0 - exp2(-8.0 * nb * nb);\n"); break;
        case 6: o("  nb = exp2(-8.0 * (1.0 - nb));\n"); break;
        case 7: o("  nb = exp2(-8.0 * (1.0 - nb) * (1.0 - nb));\n"); break;
        default: break;
        }
        o("  col = mix(col, nieblaColor.rgb, nb);\n");
    }
    if ((k.logicaOr & 1) && lecturaDst != LD_NADA) {
        const char* dst = lecturaDst == LD_EXT ? "o_c.rgb" : "gl_LastFragColorARM.rgb";
        o("  col = vec3(uvec3(col * 255.0 + 0.5) | uvec3(%s * 255.0 + 0.5)) * 0.00392157;\n", dst);
    }
    o("  o_c = vec4(col, alf);\n}\n");
    return o.s;
}
// -------------------------------------------------------------------- lotes --
// Se parte del shader normal y se cambia de dónde salen las constantes: las mismas cuentas
// en el mismo orden dan los mismos números.
namespace {
void cambiar(std::string& s, const std::string& a, const std::string& b, size_t desde = 0) {
    for (size_t p = desde; (p = s.find(a, p)) != std::string::npos; p += b.size()) s.replace(p, a.size(), b);
}
std::string nombrePix(int r) { return r < 4 ? f("reg[%d]", r) : f("k[%d]", r - 4); }
int variables(const ClaveTev& k) {
    int n = 0;
    for (int c = 0; c < 2; c++) n += k.canCtrl[c] || k.canCtrl[2 + c];
    for (int i = 0; i < k.generadores; i++) n += k.gen[i] != 0;
    return n;
}
}  // namespace
u32 registrosLote(const ClaveTev& k) {
    const std::string s = pixelesSuelto(k);
    u32 m = 0;
    for (int r = 0; r < 8; r++)
        if (s.find(nombrePix(r)) != std::string::npos) m |= 1u << r;
    return m;
}
bool loteable(const ClaveTev& k) {
    if (k.paleta || k.tmi || (k.logicaOr & 1)) return false;
    return variables(k) + __builtin_popcount(registrosLote(k)) <= 15;  // lo mínimo que da GLES 3
}
std::string fuenteVertices(const ClaveTev& k) {
    if (!k.lote()) return verticesSuelto(k);
    const int total = disponer(k).total;
    const u32 regs = registrosLote(k);
    std::string s = verticesSuelto(k);
    const std::string decl = f("uniform Geo { vec4 g[%d]; };\n", total);
    const size_t p = s.find(decl), fin = p + decl.size();
    cambiar(s, "g[", "g[base + ", fin);
    std::string extra = "int base;\n", cuerpo = f("void main() {\n  base = (int(a_pos.w) + gl_InstanceID) * %d;\n", total + __builtin_popcount(regs));
    int n = total;
    for (int r = 0; r < 8; r++)
        if (regs >> r & 1) extra += f("flat out mediump vec4 v_pix%d;\n", r), cuerpo += f("  v_pix%d = g[base + %d];\n", r, n++);
    cambiar(s, "void main() {\n", cuerpo);
    s.replace(p, decl.size(), "uniform Geo { vec4 g[1024]; };\n" + extra);
    return s;
}
std::string fuentePixeles(const ClaveTev& k) {
    std::string s = pixelesSuelto(k);
    if (!k.lote()) return s;
    std::string decl;
    for (int r = 0; r < 8; r++)
        if (s.find(nombrePix(r)) != std::string::npos) cambiar(s, nombrePix(r), f("v_pix%d", r)), decl += f("flat in mediump vec4 v_pix%d;\n", r);
    const std::string aqui = "layout(std140, binding = 1)";
    s.insert(s.find(aqui), decl);
    return s;
}
}  // namespace bz
