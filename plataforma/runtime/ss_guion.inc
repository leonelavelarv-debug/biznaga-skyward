// Guion: graba una vez cómo se entra a la partida y lo repite solo. Es para las pruebas A/B
// de velocidad (port/switch/serie.sh); sin estas variables no hace nada.
//   BIZNAGA_GUION_GRABAR=<archivo>   graba. Se guarda al pulsar Select + Start con Link quieto.
//   BIZNAGA_GUION=<archivo>          repite, espera BIZNAGA_GUION_SEGUNDOS (160) y cierra el juego.
//   BIZNAGA_GUION_GIRO=1             mientras espera, L1 y el derecho giran la cámara: 20 s sí, 4 s no.
// Se graba lo que recibe el juego, no el mando: el puntero cae siempre en el mismo sitio. El
// tiempo se cuenta desde la última vez que Link apareció o desapareció (título, carga,
// partida), así una carga más larga no descoloca lo que sigue. Al repetir va un 25 % más
// despacio: en un menú, llegar tarde no estorba y llegar pronto sí.
struct Guion {
    static constexpr char kMarca[9] = "BZGUION1";
    static constexpr uint32_t kMaximo = 60000;   // muestras
    struct Muestra { uint32_t parte, ms; uint8_t kpad[kKpadSize]; };
    struct Cabeza { char marca[8]; uint32_t kpad, total, parte; float x, z; };
    enum { Nada, Graba, Repite, Mide, Fin } fase = Nada;
    std::string ruta;
    std::vector<Muestra> m;
    Cabeza cab{};
    uint32_t segundos = 160, t0 = 0, ahora = 0, parte = 0, desde = 0, cambio = 0, sitio = 0;
    uint32_t suelto = 0, tocado = 0, limite = 180000;
    size_t sigue = 0;      // siguiente muestra por entregar
    int ultima = -1;       // la última entregada en esta parte
    bool hay = false, dudo = false, graba = false, giro = false;

    Guion() {
        const char* g = std::getenv("BIZNAGA_GUION_GRABAR");
        const char* r = std::getenv("BIZNAGA_GUION");
        if (g && *g) {
            ruta = g, fase = Graba, graba = true;
            std::fprintf(stderr,"[guion] grabando: entra a la partida, deja a Link quieto y pulsa Select + Start\n");
        } else if (r && *r) {
            ruta = r;
            if (const char* s = std::getenv("BIZNAGA_GUION_GIRO")) giro = *s == '1';
            if (const char* s = std::getenv("BIZNAGA_GUION_SEGUNDOS")) segundos = uint32_t(std::max(1,std::min(3600,std::atoi(s))));
            fase = leer() ? Repite : Fin;
            // Lo que duró al grabar, más despacio, y tres minutos de margen.
            for (size_t j = 0; j < m.size(); j++) if (j+1 == m.size() || m[j+1].parte != m[j].parte) limite += lento(m[j]);
            if (fase == Repite) std::fprintf(stderr,"[guion] repitiendo %u muestras en %u partes\n",cab.total,cab.parte+1);
            else fallar("no pude leer el guion");
        }
    }
    static void cerrar() { std::fflush(stderr); std::raise(SIGTERM); }   // el cierre limpio de siempre
    bool manda() const { return fase == Repite || fase == Mide || (fase == Fin && !graba); }   // el mando real no cuenta
    // La ruta de giro entra por el mando, como si alguien apretara las teclas.
    void finge(TunaSSRaw& r) const {
        const uint32_t t = (ahora-sitio) % 24000;
        if (fase != Mide || !giro || t >= 20000) return;
        r.buttons = kTunaSSLShoulder;
        r.rx = .7f, r.ry = .3f*std::sin(float(t)*.0025f);
    }
    void fallar(const char* que) {
        std::fprintf(stderr,"[guion] FALLA: %s\n",que);
        fase = Fin;
        cerrar();
    }
    bool leer() {
        std::FILE* f = std::fopen(ruta.c_str(),"rb");
        if (!f) return false;
        bool ok = std::fread(&cab,sizeof cab,1,f) == 1 && !std::memcmp(cab.marca,kMarca,8) && cab.kpad == kKpadSize && cab.total <= kMaximo && cab.parte;
        if (ok) m.resize(cab.total), ok = std::fread(m.data(),sizeof(Muestra),m.size(),f) == m.size();
        std::fclose(f);
        return ok;
    }
    void guardar(const PlayerView& p) {
        // Fuera lo de después del último toque, y la propia orden de salir.
        const uint32_t fin = std::min(suelto,tocado+500);
        while (!m.empty() && (m.back().parte > parte || inicio(m.back()) > fin)) m.pop_back();
        fase = Fin;
        if (!hay || !p.ptr || !parte) {
            std::fprintf(stderr,"[guion] NO guardado: hay que salir con Link ya en la partida\n");
            return;
        }
        std::memcpy(cab.marca,kMarca,8);
        cab.kpad = kKpadSize, cab.total = uint32_t(m.size()), cab.parte = parte, cab.x = p.x, cab.z = p.z;
        const std::string tmp = ruta + ".tmp";
        std::FILE* f = std::fopen(tmp.c_str(),"wb");
        bool ok = f && std::fwrite(&cab,sizeof cab,1,f) == 1 && std::fwrite(m.data(),sizeof(Muestra),m.size(),f) == m.size();
        if (f && std::fclose(f)) ok = false;
        ok = ok && !std::rename(tmp.c_str(),ruta.c_str());
        std::fprintf(stderr,ok ? "[guion] guardado: %u muestras, %u partes, Link en %.0f %.0f\n" : "[guion] NO guardado: no pude escribir\n",
                     cab.total,parte+1,double(p.x),double(p.z));
    }
    std::vector<uint32_t> inicios;   // al grabar, a qué hora empezó cada parte
    uint32_t inicio(const Muestra& s) const { return inicios[s.parte] + s.ms; }

    // Con la muestra ya escrita en la memoria del juego: la guarda o la cambia por la grabada.
    void paso(uint32_t dir, const TunaSSRaw& r, const PlayerView& p) {
        if (fase == Nada || fase == Fin) return;
        uint8_t* k = Memory::GetPointer(dir,kKpadSize);
        if (!k) return;
        if (!t0) t0 = ahora = desde = std::max(1u,r.ms), inicios.assign(1,t0), suelto = tocado = t0;
        ahora = std::max(ahora,r.ms);
        // Link aparece o desaparece: parte nueva, si dura.
        if (bool(p.ptr) == hay) dudo = false;
        else if (!dudo) dudo = true, cambio = ahora;
        else if (ahora-cambio >= 300) {
            hay = !hay, dudo = false, desde = ahora, ultima = -1;
            ++parte;
            inicios.push_back(ahora);
            while (sigue < m.size() && m[sigue].parte < parte) ++sigue;
        }
        const uint32_t t = ahora-desde;
        if (fase == Graba) {
            const uint32_t salir = kTunaSSStart|kTunaSSBack;
            if (!(r.buttons & salir)) suelto = ahora;
            if ((r.buttons & ~salir & 0x7fffu) || r.lt > .5f || r.rt > .5f || r.lx*r.lx+r.ly*r.ly > .06f || r.rx*r.rx+r.ry*r.ry > .06f) tocado = ahora;
            else if ((r.buttons & salir) && (r.buttons & salir) != salir) tocado = ahora;
            if ((r.buttons & salir) == salir) return guardar(p);
            if (m.size() < kMaximo) {
                m.push_back({parte,t,{}});
                std::memcpy(m.back().kpad,k,kKpadSize);
            }
            return;
        }
        if (fase == Mide) {
            if (!p.ptr) return fallar("Link desapareció durante la medida");
            if (ahora-sitio < segundos*1000) return;
            std::fprintf(stderr,"[guion] fin\n");
            fase = Fin;
            return cerrar();
        }
        if (ahora-t0 > limite) return fallar("no llegó a la partida a tiempo");
        if (parte > cab.parte) return fallar("la partida cargó más veces que al grabar");
        // La muestra que toca, sin saltarse ningún cambio de botones aunque el juego lea menos.
        int toca = -1;
        for (; sigue < m.size() && m[sigue].parte == parte && lento(m[sigue]) <= t; ++sigue) {
            if (toca >= 0 && boton(m[sigue]) != boton(m[toca])) break;
            toca = int(sigue);
        }
        if (toca >= 0) ultima = toca;
        if (ultima >= 0) poner(k,m[ultima]);
        else antes = 0;
        const bool acabo = parte == cab.parte && sigue >= m.size();
        if (!acabo || !p.ptr || t < 3000 || (ultima >= 0 && t < lento(m[ultima])+3000)) return;
        const float dx = p.x-cab.x, dz = p.z-cab.z;
        std::fprintf(stderr,"[guion] Link en %.0f %.0f; al grabar, %.0f %.0f\n",double(p.x),double(p.z),double(cab.x),double(cab.z));
        if (dx*dx+dz*dz > 200.f*200.f) return fallar("Link no está donde se grabó");
        std::fprintf(stderr,"[guion] en el sitio: mide %u s%s\n",segundos,giro ? ", girando la cámara" : "");
        fase = Mide, sitio = ahora;
    }
    static uint32_t lento(const Muestra& s) { return s.ms+s.ms/4; }
    static uint32_t boton(const Muestra& s) { return SSBe32(s.kpad+kHold); }
    uint32_t antes = 0;
    void poner(uint8_t* k, const Muestra& s) {
        std::memcpy(k,s.kpad,kKpadSize);
        // Pulsado y soltado se cuentan con lo que de verdad se ha entregado.
        const uint32_t b = boton(s);
        auto w = [k](uint32_t o, uint32_t v) { k[o] = uint8_t(v>>24), k[o+1] = uint8_t(v>>16), k[o+2] = uint8_t(v>>8), k[o+3] = uint8_t(v); };
        w(kTrig,b & ~antes), w(kRelease,antes & ~b);
        antes = b;
    }
};
Guion& guion() { static Guion g; return g; }   // al leer el mando por primera vez: el cierre ya está instalado
