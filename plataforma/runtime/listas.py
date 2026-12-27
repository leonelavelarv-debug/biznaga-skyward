#!/usr/bin/env python3
"""Listas de comandos GX que el juego fabrica en marcha (GXBegin/EndDisplayList).

  listas.py <gx_tuna.cpp> --symbols <symbols.txt> [-o <salida.cpp>]

EGG dibuja casi todos sus rectángulos de pantalla completa con listas hechas al
arrancar. La versión heredada de Mario Kart las dejaba vacías si no encontraba
alguna de sus variables del SDK, y no rellenaba la longitud a 32 bytes como el
SDK. Esta guarda su estado en el propio runtime y solo usa `__GXData`.

También deja las escrituras sueltas de comandos en una sola llamada.

Se puede correr las veces que haga falta; solo escribe si algo cambia.
"""
import argparse
import os
import re
import sys

MARCA = "// biznaga: listas propias"
INICIO = MARCA + r'''
namespace {
std::vector<uint8_t> sDlContexto;  // copia de __GXData mientras se graba
}
extern "C" void GX__BeginDisplayList_80172e00(CpuContext* ctx) {
    const uint32_t la = static_cast<uint32_t>(ctx->gpr[3]);
    const uint32_t s = static_cast<uint32_t>(ctx->gpr[4]);
    sDlContexto.clear();
    try {
        if (const uint32_t gd = gxData()) {
            if (Memory::Read32(gd + 0x5FCu)) setDirtyState(ctx);
            if (Memory::Read8(gd + 0x5F9u)) {
                const uint8_t* p = Memory::GetPointer(gd, 0x600);
                sDlContexto.assign(p, p + 0x600);
            }
            Memory::Write8(gd + 0x5F8u, 1u);
        }
    } catch (const Memory::AccessViolation&) {
        RT_LOGF(RT_TAG_GX, "biznaga: __GXData no responde; la lista se graba igual\n");
    }
    tuna_gx_flush();  // lo anterior a la lista va a la GPU primero
    sDl = DisplayList{la, s, la, 0, la != 0 && s != 0};
    sDlDesborda = false;
}
'''
FIN = MARCA + r''' (fin)
extern "C" uint32_t GX__EndDisplayList_80172eb4() {
    // Como el SDK: la lista acaba en un múltiplo de 32 bytes, con NOP. Si el
    // búfer es más justo que eso, se queda en su largo real.
    if (sDl.active && !sDlDesborda && ((sDl.count + 31u) & ~31u) <= sDl.size)
        while (sDl.count & 31u) {
            const uint32_t antes = sDl.count;
            dlWrite(0, 1);
            if (sDl.count == antes) break;
        }
    const uint32_t largo = sDl.active && !sDlDesborda ? sDl.count : 0;
    static int avisos = 0;
    if (avisos < 3) avisos++, RT_LOGF(RT_TAG_GX, "biznaga: lista de comandos en 0x%08X, %u bytes\n", sDl.base, largo);
    sDl.active = false;
    try {
        if (const uint32_t gd = gxData()) {
            if (sDlContexto.size() == 0x600) {
                const int32_t level = OS__DisableInterrupts_801a65ac();
                const uint32_t savedWord8 = Memory::Read32(gd + 0x08u);
                std::memcpy(Memory::GetPointer(gd, 0x600), sDlContexto.data(), 0x600);
                Memory::Write32(gd + 0x08u, savedWord8);
                OS__RestoreInterrupts_801a65d4(level);
            }
            Memory::Write8(gd + 0x5F8u, 0);
        }
    } catch (const Memory::AccessViolation&) {
    }
    return largo;
}
'''


PIPE_VIEJO = """void pipeWrite(uint32_t val, uint32_t sizeBytes) {
    if (sDl.active) {
"""
# Miles de escrituras por cuadro, casi todas de 1 a 4 bytes: si hay sitio, se
# escriben aquí mismo. `tope` es nulo hasta que Biznaga arranca.
PIPE_NUEVO = """void pipeLento(uint32_t val, uint32_t sizeBytes);
__attribute__((always_inline)) inline void pipeWrite(uint32_t val, uint32_t sizeBytes) {
    if (__builtin_expect(!sDl.active && tuna_gx_libre < tuna_gx_tope, 1)) {
        uint8_t* const p = tuna_gx_libre;
        if (sizeBytes == 1) {
            *p = static_cast<uint8_t>(val);
            tuna_gx_libre = p + 1;
        } else if (sizeBytes == 2) {
            const uint16_t v = __builtin_bswap16(static_cast<uint16_t>(val));
            std::memcpy(p, &v, 2);
            tuna_gx_libre = p + 2;
        } else {
            const uint32_t v = __builtin_bswap32(val);
            std::memcpy(p, &v, 4);
            tuna_gx_libre = p + 4;
        }
        return;
    }
    pipeLento(val, sizeBytes);
}
__attribute__((noinline)) void pipeLento(uint32_t val, uint32_t sizeBytes) {
    if (sDl.active) {
"""


def cambiar(texto, symbols):
    if "tuna_gx_libre" not in texto:
        if texto.count(PIPE_VIEJO) != 1:
            raise ValueError("no encuentro pipeWrite")
        texto = texto.replace(PIPE_VIEJO, PIPE_NUEVO)
    if MARCA not in texto:
        for nombre, nuevo in (("BeginDisplayList_80172e00", INICIO), ("EndDisplayList_80172eb4", FIN)):
            rx = re.compile(r'extern "C" \w+ GX__' + nombre + r'\(.*?\n}\n(?=PPC_NATIVE_OVERRIDE)', re.S)
            if len(rx.findall(texto)) != 1:
                raise ValueError("no encuentro GX__" + nombre)
            texto = rx.sub(lambda _: nuevo, texto)
        for viejo, nuevo in (
                ("void dlWrite(uint32_t val, uint32_t sizeBytes) {", "bool sDlDesborda = false;\n\nvoid dlWrite(uint32_t val, uint32_t sizeBytes) {"),
                ("            Memory::Write8(kDlFifoAddr + kDlWrapFlagOffset, 1);  // la lista no cupo\n",
                 "            sDlDesborda = true;  // la lista no cupo\n"),
                ("#include <cstring>\n", "#include <cstring>\n#include <vector>\n")):
            if texto.count(viejo) != 1:
                raise ValueError("gx_tuna.cpp cambió: " + viejo.strip()[:60])
            texto = texto.replace(viejo, nuevo)
        # Ya no se usan; sin ellas el compilador no avisa.
        texto = re.sub(r"^const(?:expr)? uint32_t kDl\w+ = .*\n", "", texto, flags=re.M)
    # Solo direcciones confirmadas (los símbolos portados dudosos llevan "puerto:").
    m = [x for x in re.findall(r"^__GXData = \.\w+:0x([0-9A-Fa-f]{8});(.*)$", symbols, re.M) if "puerto:" not in x[1]]
    dir_ = None
    if len(m) == 1:
        dir_ = m[0][0].upper()
        texto, n = re.subn(r"(const uint32_t kGXDataPtrAddr = )[^;]+;", r"\g<1>0x%su;" % dir_, texto)
        if n != 1:
            raise ValueError("no encuentro kGXDataPtrAddr")
    return texto, dir_


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("fuente")
    a.add_argument("--symbols", required=True)
    a.add_argument("-o", "--salida")
    a = a.parse_args()
    with open(a.fuente, encoding="utf-8") as f:
        texto = f.read()
    sym = ""
    if os.path.isfile(a.symbols):
        with open(a.symbols, encoding="utf-8", errors="replace") as f:
            sym = f.read()
    try:
        nuevo, d = cambiar(texto, sym)
    except ValueError as e:
        sys.exit("listas de comandos sin cambiar: %s" % e)
    destino = a.salida or a.fuente
    viejo = None
    if os.path.isfile(destino):
        with open(destino, encoding="utf-8") as f:
            viejo = f.read()
    if nuevo != viejo:
        with open(destino, "w", encoding="utf-8", newline="\n") as f:
            f.write(nuevo)
    print("listas de comandos: %s, __GXData %s" % ("ya estaban" if nuevo == viejo else "puestas", "0x" + d if d else "por referencias"))


if __name__ == "__main__":
    main()
