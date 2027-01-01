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
import os
import re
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
COMENTARIO = re.compile(r'/\*.*?\*/|//[^\n]*|^[ \t]*#[ \t]*define[^\n]*', re.S | re.M)


def leer(ruta):
    with open(ruta, encoding='utf-8', errors='replace') as f:
        return f.read()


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
    x.add_argument('--fuera', nargs='*', default=[], metavar='DIR')
    x.add_argument('--sin-directas', action='store_true', help='todas las nativas por el motor, para comparar')
    x.add_argument('-o', required=True)
    s.add_parser('listas').add_argument('fuente')
    s.add_parser('revisar').add_argument('simbolos')
    a = p.parse_args()
    {'ajustes': ajustes, 'listas': listas, 'revisar': revisar}[a.que](a)


if __name__ == '__main__':
    main()
