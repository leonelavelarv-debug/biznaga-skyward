#!/usr/bin/env bash
# Prueba que el port reconoce la pantalla de elegir partida, con un disco simulado.
#   bash scripts/probar_selector.sh [carpeta config/<juego>/rels]     (python3 y g++ o clang++)
# Genera el enlazador de módulos de verdad, estropea su número como lo dejaba la 0.2.20, lo
# corrige con selector.py y ejecuta la carga y descarga del módulo.
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
CXX="${CXX:-$(command -v g++ || command -v clang++)}"
python3 - "$REPO/plataforma/runtime" "$T" "${1:-}" <<'P'
import os, re, subprocess, sys
sys.dont_write_bytecode = True
RT, T, RELS = sys.argv[1:]
sys.path.insert(0, RT)
import selector, ss_runtime
nombres = sorted(os.listdir(RELS)) if RELS else ["d_a_barrelNP", "d_lyt_file_selectNP", "d_lyt_seeker_stoneNP", "d_lyt_title_BGNP", "d_title_managerNP"]
num = {n: i + 1 for i, n in enumerate(nombres)}
BASE = 0x81800000
mods = [dict(nombre=n, id=i, prolog="%08X" % (BASE + i), epilog="%08X" % (BASE + i), unresolved="%08X" % (BASE + i),
             secciones=[dict(dir="%08X" % (BASE + 0x100000 + 32 * i), tam=32, indice=1, tipo="datos")]) for n, i in num.items()]
slots = dict(codigo_hasta="%08X" % (BASE + 0x100000), datos_hasta="%08X" % (BASE + 0x200000), modulos=mods)
sim = T + "/symbols.txt"
open(sim, "w").write("".join("%s = .text:0x%08X; // type:function size:0x8\n" % x for x in (("OSLink", 0x803A9AE0), ("OSLinkFixed", 0x803A9AF0), ("OSUnlink", 0x803A9D50))))
os.makedirs(T + "/src/hle/os")
ss_runtime.write_tuna_rel(T, slots, sim, "PRUEBA", "x")
inc = T + "/src/hle/os/tuna_rel_x.inc"
bueno = open(inc, encoding="utf-8").read()
assert "kFileSelectId = %du;" % num["d_lyt_file_selectNP"] in bueno, "preparar.sh no encuentra el módulo"
print("  bien  preparar desde cero: módulo %d de %d" % (num["d_lyt_file_selectNP"], len(num)))
viejo = re.sub(r"kFileSelectId = \d+u", "kFileSelectId = 4294967295u", bueno)
def corre(*a): return subprocess.run([sys.executable, "-B", RT + "/selector.py", *a], capture_output=True, text=True)
open(inc, "w", encoding="utf-8").write(viejo)
r = corre(inc, "-o", T + "/copia.inc"); assert r.returncode == 0 and open(T + "/copia.inc").read() == bueno and open(inc).read() == viejo, r
r = corre(inc); assert r.returncode == 0 and "corregido" in r.stdout and open(inc).read() == bueno, r
antes = os.stat(inc).st_mtime_ns; r = corre(inc); assert "ya estaba" in r.stdout and os.stat(inc).st_mtime_ns == antes, r
print("  bien  corrige lo ya preparado, y a la segunda no toca nada")
open(T + "/raro.inc", "w").write(viejo.replace("d_lyt_file_selectNP", "otro")); assert corre(T + "/raro.inc").returncode == 1
print("  bien  si no está el módulo, avisa y no escribe")
open(T + "/viejo.inc", "w").write(viejo)
cpp = open(T + "/src/hle/os/tuna_rel_x.cpp", encoding="utf-8").read()
open(T + "/nuevo.cpp", "w").write(cpp); open(T + "/viejo.cpp", "w").write(cpp.replace("tuna_rel_x.inc", "viejo.inc"))
open(T + "/ids.h", "w").write("constexpr unsigned kSel = %d, kOtro = %d;\n" % (num["d_lyt_file_selectNP"], num["d_title_managerNP"]))
P
cat > "$T/ppc_runtime.h" <<'C'
#pragma once
#include <cstdint>
struct CpuContext { uint32_t gpr[32]; };
#define PPC_NATIVE_OVERRIDE_VOID(a, f, p, c)
C
echo '#pragma once' > "$T/hle_stubs.h"
cat > "$T/memory.h" <<'C'
#pragma once
#include <cstdint>
#include <vector>
namespace Memory {
inline std::vector<uint8_t> m(0x2000000);
inline uint8_t* GetPointer(uint32_t a, uint32_t) { return &m[a - 0x80000000u]; }
inline uint32_t Read32(uint32_t a) { auto* p = GetPointer(a, 4); return uint32_t(p[0]) << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
inline void Write32(uint32_t a, uint32_t v) { auto* p = GetPointer(a, 4); p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }
inline uint16_t Read16(uint32_t a) { return uint16_t(Read32(a) >> 16); }
}
C
cat > "$T/prueba.inc" <<'C'
#include "ids.h"
extern "C" bool TunaSS_FileSelect();
int main() {
    CpuContext c{};
    const uint32_t sel = 0x80600000, otro = 0x80610000;
    auto carga = [&](uint32_t dir, uint32_t id) { Memory::Write32(dir, id); Memory::Write32(dir + 0x10, 0x4c); c.gpr[3] = dir; LinkImpl(dir); };
    int r = 0;
    carga(otro, kOtro); r |= TunaSS_FileSelect() << 0;
    carga(sel, kSel);   r |= TunaSS_FileSelect() << 1;
    UnlinkImpl(otro);   r |= TunaSS_FileSelect() << 2;
    UnlinkImpl(sel);    r |= TunaSS_FileSelect() << 3;
    carga(sel, kSel);   r |= TunaSS_FileSelect() << 4;   // volver al título
    UnlinkImpl(sel);    r |= TunaSS_FileSelect() << 5;
    std::printf("%d\n", r);
}
C
for v in viejo nuevo; do cat "$T/prueba.inc" >> "$T/$v.cpp"; "$CXX" -std=c++20 -w -I"$T" -I"$T/src/hle/os" "$T/$v.cpp" -o "$T/$v"; done
[ "$("$T/viejo" 2>/dev/null)" = 0 ] && echo "  bien  con el número de antes no se reconocía nunca" || { echo "  FALLA el fallo de antes no se reproduce"; exit 1; }
[ "$("$T/nuevo")" = 22 ] && echo "  bien  se reconoce mientras está cargada, y deja de hacerlo al empezar la partida" || { echo "  FALLA carga y descarga: $("$T/nuevo")"; exit 1; }
echo "SELECTOR: TODO BIEN"
