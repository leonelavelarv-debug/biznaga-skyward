#!/usr/bin/env python3
"""Lo que hace falta para enlazar el código de Pitaya en lugar del de WiiCompiled.

  pitaya.py ajustes <runtime-...>/src [--encima archivo=ruta ...] [--simbolos simbolos.txt] [--fuera DIR ...] -o ajustes.txt
  pitaya.py listas gx_tuna.cpp
  pitaya.py revisar simbolos.txt

«ajustes» escribe las funciones que tienen dueño fuera del código traducido: las nativas del runtime y
las que Biznaga desvía al enlazar. Pitaya las llama a través del motor («fuera»), salvo las de DIRECTAS, que
casi no hacen nada y se llaman miles de veces por cuadro: esas van a una rutina de rt/wiicompiled.S. Con simbolos.txt de una compilación
anterior se descartan las nativas que están en las fuentes pero no se enlazan; si sobra o falta alguna,
el juego lo dice al arrancar («[pitaya] AVISO»).
"""
import argparse
import bisect
import os
import re
import struct
import sys

NATIVA = re.compile(r'(?:PPC_NATIVE_OVERRIDE(?:_VOID)?\(\s*|REGISTER_NATIVE_(?:FUNCTION(?:_AS)?|WRAPPER_AS|REPLACEMENT_AS)\(\s*0x)'
                    r'([0-9A-Fa-f]{8})\s*,\s*(\w+)')
# Nativa del runtime -> rutina de Pitaya que hace lo mismo sin salir al motor.
DIRECTAS = {
    'OS__DisableInterrupts_801a65ac': 'pit_m_cortar',
    'OS__EnableInterrupts_801a65c0': 'pit_m_permitir',
    'OS__RestoreInterrupts_801a65d4': 'pit_m_reponer',
    'LCQueueLength_HLE_801a197c': 'pit_m_cero',
    'LCQueueWait_HLE_801a1988': 'pit_m_nada',
    'PPCSync_8012e59c': 'pit_m_nada',
    'Cache_Maintenance_Stub': 'pit_m_nada',
}
# Función del juego (symbols.txt) -> tamaño que debe tener y rutina de plataforma/pitaya_rapidas.S.
RAPIDAS = {
    'PSMTXConcat': (0xCC, 'biz_matriz'),
    'PSMTXMultVec': (0x54, 'biz_vector'),
    'PSMTXCopy': (0x34, 'biz_copia'),
    'strlen': (0x1C, 'biz_largo'),
    'strncmp': (0x40, 'biz_iguales_n'),
    'strequals': (0x90, 'biz_iguales'),
}
SIMBOLO = re.compile(r'^(\S+) = \.\w+:0x([0-9A-Fa-f]{8}); // type:function size:0x([0-9A-Fa-f]+)', re.M)
COMENTARIO = re.compile(r'/\*.*?\*/|//[^\n]*|^[ \t]*#[ \t]*define[^\n]*', re.S | re.M)


def leer(ruta):
    with open(ruta, encoding='utf-8', errors='replace') as f:
        return f.read()


class Dol:
    def __init__(self, ruta):
        with open(ruta, 'rb') as f:
            self.b = f.read()
        q = [struct.unpack_from('>18I', self.b, o) for o in (0, 0x48, 0x90)]
        self.codigo = [(q[1][k], self.b[q[0][k]:q[0][k] + q[2][k]]) for k in range(7) if q[2][k]]

    def palabras(self, d, n):
        for ini, b in self.codigo:
            if ini <= d and d + 4 * n <= ini + len(b):
                return struct.unpack_from('>%dI' % n, b, d - ini)
        return ()


def parejas(dol, guarda, repone, inicios):
    """_savegpr_N y _restgpr_N dejan de voltear los números: solo vale si nadie más lee ese trozo de la pila. Son las de
    siempre y cada función que llama a una llama a la otra con el mismo N. Devuelve lo que no cuadre."""
    for d, op in ((guarda, 0x900B), (repone, 0x800B)):
        if dol.palabras(d, 19) != tuple(((op << 16) | n << 21 | (4 * (n - 32)) & 0xFFFF) for n in range(14, 32)) + (0x4E800020,):
            return ['la rutina de %08X no es la esperada' % d]
    usa, vuelve = {}, set()
    for ini, b in dol.codigo:
        for k, w in enumerate(struct.unpack('>%dI' % (len(b) // 4), b[:len(b) & ~3])):
            d = ini + 4 * k
            if w == 0x4E800020:
                vuelve.add(bisect.bisect_right(inicios, d) - 1)
            if w >> 26 != 18 or w & 2:
                continue
            a = (d + ((w & 0x3FFFFFC) ^ 0x2000000) - 0x2000000) & 0xFFFFFFFF
            for q, base in enumerate((guarda, repone)):
                if base <= a < base + 72 and not guarda <= d < guarda + 76 and not repone <= d < repone + 76:
                    usa.setdefault(bisect.bisect_right(inicios, d) - 1, (set(), set()))[q].add((a - base) // 4 + 14)
    # Si no vuelve nunca (un error, el bucle principal), no tiene que reponer nada.
    return ['%08X guarda desde %s y repone desde %s' % (inicios[f] if f >= 0 else 0, sorted(g), sorted(r))
            for f, (g, r) in sorted(usa.items()) if g != r and (r or f in vuelve)]


def rapidas(a):
    if not (a.juego and a.dol and os.path.isfile(a.juego) and os.path.isfile(a.dol)) or a.sin_directas:
        return {}
    tam = {}
    for n, d, t in SIMBOLO.findall('\n'.join(x for x in leer(a.juego).split('\n') if 'puerto:' not in x)):
        tam.setdefault(n, (int(d, 16), int(t, 16)))
    dol, q = Dol(a.dol), {}
    for n, (t, rutina) in RAPIDAS.items():
        if n in tam and tam[n][1] == t and dol.palabras(tam[n][0], 1):
            q[tam[n][0]] = (rutina, n)
    g, r = tam.get('__save_gpr'), tam.get('__restore_gpr')
    if g and r:
        ini = {d for d, t in tam.values()}
        for m in a.mapa:
            if os.path.isfile(m):
                ini |= {int(x, 16) for x in re.findall(r'^([0-9A-Fa-f]{8}) ', leer(m), re.M)}
        mal = parejas(dol, g[0], r[0], sorted(ini))
        if mal:
            print('guardar y reponer registros siguen como en la Wii; %d no cuadran: %s' % (len(mal), '; '.join(mal[:4])))
        else:
            for n in range(14, 32):
                q[g[0] + 4 * (n - 14)] = ('biz_guarda_%d' % n, '_savegpr_%d' % n)
                q[r[0] + 4 * (n - 14)] = ('biz_repone_%d' % n, '_restgpr_%d' % n)
    return q


def ajustes(a):
    encima = dict((os.path.normpath(r), f) for f, r in (x.split('=', 1) for x in a.encima))
    nombres = leer(a.simbolos) if a.simbolos and os.path.isfile(a.simbolos) else None
    nativas, sin_enlazar = {}, 0
    for carpeta, subs, archivos in os.walk(a.fuentes):
        if os.path.basename(carpeta) == 'hle' and 'gx' in subs:
            subs.remove('gx')  # la capa de Aurora: con Biznaga no se compila
        for n in sorted(archivos):
            if not n.endswith(('.cpp', '.cc', '.h', '.inc')):
                continue
            ruta = os.path.normpath(os.path.join(carpeta, n))
            for d, nombre in NATIVA.findall(COMENTARIO.sub('', leer(encima.get(ruta, ruta)))):
                # El nombre puede llevar adornos de C++; basta con que aparezca.
                if nombres is not None and nombre not in nombres:
                    sin_enlazar += 1
                    continue
                nativas.setdefault(int(d, 16), nombre)
    if not nativas:
        sys.exit('no encuentro ninguna función nativa en ' + a.fuentes)
    desvios = sorted({int(d, 16) for d in a.fuera} - {0})
    rapida = {d: x for d, x in rapidas(a).items() if d not in desvios and d not in nativas}
    with open(a.o, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# Hecho por plataforma/pitaya.py. Funciones que Pitaya llama a través del motor.\n')
        for d in desvios:
            f.write('fuera %08X  # desvío de Biznaga\n' % d)
        directas = 0
        for d, n in sorted(nativas.items()):
            if d in desvios:
                continue
            if n in DIRECTAS and not a.sin_directas:
                directas += 1
                f.write('directa %08X %s  # %s\n' % (d, DIRECTAS[n], n))
            else:
                f.write('fuera %08X  # %s\n' % (d, n))
        for d, (rutina, n) in sorted(rapida.items()):
            f.write('directa %08X %s  # %s\n' % (d, rutina, n))
    if a.juego:
        print('escritas a mano: ' + (', '.join(sorted({n.split('pr_')[0] for _, n in rapida.values()})) or 'ninguna'))
    print('a través del motor: %d nativas y %d desvíos; %d sin salir%s' % (len([d for d in nativas if d not in desvios]) - directas, len(desvios), directas, '; %d de las fuentes no se enlazan' % sin_enlazar if nombres is not None else ''))


def listas(a):
    """Mientras se graba una lista de comandos, la cola directa de Pitaya se aparta."""
    texto = leer(a.fuente)
    if 'pit_w_lista' in texto:
        return
    if 'tuna_gx_libre' not in texto:
        sys.exit('gx_tuna.cpp no tiene la vía directa (plataforma/runtime/listas.py)')
    nuevo, n = re.subn(r'\bsDl = DisplayList\{[^;]*\};|\bsDl\.active = [^;]+;', lambda m: m[0] + ' pit_w_lista(sDl.active);', texto)
    nuevo, k = re.subn(r'^#include "tuna_gx\.h"\n', lambda m: m[0] + '\nextern "C" void pit_w_lista(int grabando);  // Pitaya\n', nuevo, count=1, flags=re.M)
    if n < 2 or k != 1:
        sys.exit('gx_tuna.cpp cambió: no encuentro dónde empieza y acaba una lista')
    with open(a.fuente, 'w', encoding='utf-8', newline='\n') as f:
        f.write(nuevo)


def revisar(a):
    fila = re.compile(r'^([0-9a-f]+) (pit_f_|func_)([0-9A-F]{8})$', re.M)
    pit, func = {}, {}
    for v, q, d in fila.findall(leer(a.simbolos)):
        (pit if q == 'pit_f_' else func)[d] = int(v, 16)
    if not pit:
        sys.exit('el ejecutable no lleva el código de Pitaya')
    # Las puertas func_ de Pitaya van justo detrás de su última función.
    desde = min(pit.values())
    fin = max(pit.values()) + (1 << 20) + 12 * len(pit)
    otras = sorted(d for d, v in func.items() if not desde <= v < fin or d not in pit)
    print('código del juego: %d funciones de Pitaya, %.1f MiB; %d siguen siendo de WiiCompiled' % (len(pit), (max(pit.values()) - desde) / 1048576, len(otras)))
    for d in otras[:10]:
        print('  func_' + d)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    s = p.add_subparsers(dest='que', required=True)
    x = s.add_parser('ajustes')
    x.add_argument('fuentes')
    x.add_argument('--encima', nargs='*', default=[], metavar='ARCHIVO=RUTA')
    x.add_argument('--simbolos')
    x.add_argument('--juego', help='symbols.txt del disco: para las rutinas de pitaya_rapidas.S')
    x.add_argument('--dol')
    x.add_argument('--mapa', nargs='*', default=[])
    x.add_argument('--fuera', nargs='*', default=[], metavar='DIR')
    x.add_argument('--sin-directas', action='store_true', help='todas las nativas por el motor, para comparar')
    x.add_argument('-o', required=True)
    s.add_parser('listas').add_argument('fuente')
    s.add_parser('revisar').add_argument('simbolos')
    a = p.parse_args()
    {'ajustes': ajustes, 'listas': listas, 'revisar': revisar}[a.que](a)


if __name__ == '__main__':
    main()
