// La cámara libre, sin nada del juego: ángulos, distancia y transiciones. Se prueba sola
// (plataforma/pruebas/camara.cpp). Quien la conecta con el juego es camara.h.
//
// La órbita gira alrededor del punto que mira la cámara del juego. El juego sigue decidiendo
// a quién se mira, el campo visual y la distancia; de aquí salen el giro y la inclinación.
#pragma once
#include <algorithm>
#include <cmath>

namespace bz {
struct V3f {
    float x = 0, y = 0, z = 0;
    V3f operator+(V3f o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3f operator-(V3f o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3f operator*(float k) const { return {x * k, y * k, z * k}; }
    float largo() const { return std::sqrt(x * x + y * y + z * z); }
    // Descarta también NaN e infinitos. Todo lo del juego cabe de sobra en un millón.
    bool sano() const { return std::fabs(x) < 1e6f && std::fabs(y) < 1e6f && std::fabs(z) < 1e6f; }
};
struct VistaJuego {
    V3f pos, mira;
    float campo = 0, ladeo = 0;
    bool sana() const { return pos.sano() && mira.sano() && std::fabs(campo) < 180 && std::fabs(ladeo) < 1e4f; }
};
struct Polar {
    float r = 0, sube = 0, gira = 0;  // unidades del juego y radianes
    static Polar de(V3f d) {
        const float h = std::sqrt(d.x * d.x + d.z * d.z), r = d.largo();
        return {r, std::atan2(d.y, h), h > 1e-3f ? std::atan2(d.x, d.z) : 0};
    }
    V3f punto() const {
        const float c = std::cos(sube);
        return {r * c * std::sin(gira), r * std::sin(sube), r * c * std::cos(gira)};
    }
};
inline float vuelta(float a) {  // a (-pi, pi]
    constexpr float dos = 6.28318531f;
    return a - dos * std::floor(a / dos + .5f);
}

struct AjustesOrbita {
    float velGira = 2.9f, velSube = 1.9f;            // rad/s con el stick al borde
    float invX = 1, invY = 1;
    float bajo = -.42f, alto = 1.2f;                 // de -24 a 69 grados
};
// Lo que pide el mando en este paso.
struct PedidoOrbita {
    bool apie = false, gira = false, fija = false, pausa = false;
    float x = 0, y = 0;                              // stick derecho, derecha y arriba positivos
    unsigned epoca = 0;
    double ms = 0;
};

class Orbita {
public:
    enum Estado { Juego, Girando, Volviendo };
    AjustesOrbita aj;
    Estado estado = Juego;
    bool entregar = false;   // hay que pasarle al juego la vista nueva (dCameraGame_c::setView)
    float medida = 0;        // al volver, cuántos grados se había apartado el juego

    // `persigue`: el juego está usando su cámara de seguimiento normal. `chocar(mira, pos)`
    // devuelve la posición libre de obstáculos más lejana hacia pos. Devuelve si `v` cambió.
    template <class Chocar> bool paso(const PedidoOrbita& q, bool persigue, VistaJuego& v, Chocar&& chocar) {
        entregar = false;
        const double lapso = ultimo < 0 ? 0 : q.ms - ultimo;
        if (!v.sana()) return soltar(), false;
        // Otro Link, otra sala, el mando perdido: desde la vista que haya. Una pausa larga no
        // corta la órbita, pero su tiempo no cuenta: ni gira ni salta al volver.
        const bool corte = ultimo < 0 || lapso < 0 || q.epoca != epoca || (v.mira - mira).largo() > 1500;
        const bool parado = lapso > 500;
        ultimo = q.ms, epoca = q.epoca, mira = v.mira;
        if (corte || (parado && estado == Volviendo)) soltar();
        const float dt = corte || parado ? 0 : float(std::min(lapso, 100.0)) * .001f;
        const Polar j = Polar::de(v.pos - v.mira);
        if (j.r < 1) return soltar(), false;

        const bool sigue = estado == Girando && q.pausa && persigue && !q.fija;   // un menú encima: quieta
        const bool puede = (q.apie && persigue && !q.fija) || sigue;
        const bool quiere = (q.gira && q.apie) || sigue;
        if (estado == Girando && !(puede && quiere)) {
            // Se soltó L1: el juego sigue desde aquí. Con L2 o una cámara propia del juego,
            // manda la suya. En los dos casos el cambio se reparte en un momento.
            entregar = puede;
            tarda = puede ? .35f : .2f;
            estado = Volviendo, van = 0, recien = true;
            velX = velY = 0;
            if (entregar) return pon(v, chocar(v.mira, v.mira + Polar{ideal(j.r), p.sube, p.gira}.punto()), dt);
        }
        if (puede && quiere && estado != Girando) {
            if (estado == Juego) p = j;               // desde la vista que hay en pantalla
            estado = Girando;
            velX = velY = 0;
        }
        if (estado == Juego) {
            if (persigue && j.r > 200) normal += (std::min(j.r, 900.f) - normal) * .1f;
            return false;
        }
        if (estado == Girando) {
            const float m = std::sqrt(q.x * q.x + q.y * q.y);
            const float g = m > .18f && !sigue ? std::pow(std::min(1.f, (m - .18f) / .82f), 1.6f) / m : 0;
            const float k = 1 - std::exp(-dt / .06f);
            velX += (q.x * g * aj.invX * aj.velGira - velX) * k;
            velY += (q.y * g * aj.invY * aj.velSube - velY) * k;
            p.gira = vuelta(p.gira - velX * dt);
            // Si la vista ya estaba fuera del límite, no se la devuelve de golpe.
            const float s = p.sube - velY * dt;
            p.sube = std::max(std::min(aj.bajo, p.sube), std::min(std::max(aj.alto, p.sube), s));
            return pon(v, chocar(v.mira, v.mira + Polar{ideal(j.r), p.sube, p.gira}.punto()), dt);
        }
        // Volviendo: de la última vista a la del juego, por el camino corto y sin pasar por dentro.
        if (recien) {
            recien = false;
            falta = {p.r - j.r, p.sube - j.sube, vuelta(p.gira - j.gira)};
            medida = std::max(std::fabs(falta.gira), std::fabs(falta.sube)) * 57.29578f;
            if (medida > 40) tarda *= 1.5f;
        }
        van += dt;
        const float t = std::min(1.f, van / tarda), k = 1 - t * t * (3 - 2 * t);
        if (t >= 1) return soltar(), false;
        p = {j.r + falta.r * k, j.sube + falta.sube * k, vuelta(j.gira + falta.gira * k)};
        V3f d = v.mira + p.punto();
        if (std::fabs(falta.gira * k) + std::fabs(falta.sube * k) > .05f) d = chocar(v.mira, d);
        if (!d.sano()) return soltar(), false;
        v.pos = d;
        return true;
    }
    float distancia() const { return p.r; }
    float gira() const { return p.gira; }
    float sube() const { return p.sube; }

private:
    void soltar() { estado = Juego, velX = velY = 0, recien = false; }
    // Lo que el juego se aparta de Link sin paredes de por medio.
    float ideal(float r) const { return std::max(r, normal); }
    // Se acerca de golpe a una pared y se aparta poco a poco.
    bool pon(VistaJuego& v, V3f libre, float dt) {
        const V3f d = libre - v.mira;
        const float cabe = d.largo();
        if (!libre.sano() || cabe < 1) return soltar(), false;
        if (cabe < p.r) p.r = cabe;
        else p.r += (cabe - p.r) * (1 - std::exp(-dt / .25f));
        v.pos = v.mira + d * (p.r / cabe);
        return true;
    }
    Polar p, falta;
    V3f mira;
    float velX = 0, velY = 0, normal = 320, van = 0, tarda = .35f;
    bool recien = false;
    unsigned epoca = 0;
    double ultimo = -1;
};
}  // namespace bz
