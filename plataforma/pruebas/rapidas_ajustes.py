#!/usr/bin/env python3
"""Qué funciones del juego cambia plataforma/pitaya.py, con un programa de mentira."""
import os
import struct
import sys
import tempfile
from types import SimpleNamespace

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import pitaya  # noqa: E402

B, G, R = 0x80004000, 0x80004100, 0x8000414C


def bl(de, a):
    return 0x48000001 | (a - de) & 0x3FFFFFC


def prueba(funciones, tam=0x1C, guarda=None):
    c = {}
    for k, op in enumerate((0x900B, 0x800B)):
        for n in range(14, 32):
            c[(G, R)[k] + 4 * (n - 14)] = op << 16 | n << 21 | (4 * (n - 32)) & 0xFFFF
        c[(G, R)[k] + 72] = 0x4E800020
    if guarda:
        c[G] = guarda
    sim = 'strlen = .text:0x%08X; // type:function size:0x%X scope:weak\n' % (B, tam)
    sim += '__save_gpr = .text:0x%08X; // type:function size:0x4C\n__restore_gpr = .text:0x%08X; // type:function size:0x4C\n' % (G, R)
    for k, (g, r, vuelve) in enumerate(funciones):
        d = B + 0x200 + 0x40 * k
        sim += 'f%d = .text:0x%08X; // type:function size:0x40\n' % (k, d)
        w = [bl(d, G + 4 * (g - 14))] if g else [0x60000000]
        for x in r:
            w.append(bl(d + 4 * len(w), R + 4 * (x - 14)))
        w.append(0x4E800020 if vuelve else 0x48000000)
        c.update({d + 4 * i: x for i, x in enumerate(w)})
    t = b''.join(struct.pack('>I', c.get(B + 4 * k, 0x60000000)) for k in range(0x200))
    h = bytearray(0x100)
    struct.pack_into('>I', h, 0, 0x100), struct.pack_into('>I', h, 0x48, B), struct.pack_into('>I', h, 0x90, len(t))
    with tempfile.TemporaryDirectory() as d:
        with open(d + '/s', 'w') as f:
            f.write(sim)
        with open(d + '/d', 'wb') as f:
            f.write(bytes(h) + t)
        return pitaya.rapidas(SimpleNamespace(juego=d + '/s', dol=d + '/d', mapa=[], sin_directas=False))


sys.stdout = open(os.devnull, 'w')
bien = prueba([(26, [26], True), (29, [29, 29], True), (14, [], False), (None, [], True)])
casos = {
    'pone las de siempre y los dos juegos de 18': len(bien) == 37 and bien[B] == ('biz_largo', 'strlen') and bien[G + 48][0] == 'biz_guarda_26' and bien[R + 68][0] == 'biz_repone_31',
    'con otro tamaño, la del juego': B not in prueba([], tam=0x20),
    'si repone desde otro registro, no': len(prueba([(26, [27], True)])) == 1,
    'si guarda y vuelve sin reponer, no': len(prueba([(26, [], True)])) == 1,
    'si repone sin haber guardado, no': len(prueba([(None, [30], True)])) == 1,
    'si la rutina es otra, no': len(prueba([], guarda=0x60000000)) == 1,
}
sys.stdout = sys.__stdout__
for n, si in casos.items():
    print('  %s  %s' % ('bien ' if si else 'FALLA', n))
sys.exit(not all(casos.values()))
