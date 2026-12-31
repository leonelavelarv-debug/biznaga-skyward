#!/usr/bin/env python3
"""Junta en el ejecutable las funciones del juego que más se usan.

El procesador de la consola pasa media partida esperando código: las ~1000
funciones que hacen casi todo el trabajo están repartidas entre 77 000. Aquí se
vuelven a compilar solo esas, cada una en su sección, y el enlazador las pone
seguidas. El código es el mismo y lo ya compilado no se toca: las copias viejas
se quedan sin usar.

  orden.py perfil -o orden/SOUE01.txt launcher.log [...]   qué funciones y en qué orden
  orden.py fragmentos orden/SOUE01.txt --shards .../build_shards/shards.cmake -o salida/calientes
"""
import argparse
import collections
import os
import re
import sys

# Columnas de perfil.txt: resto, mover, mover y apuntar, escena, HUD, huesos.
GRUPOS = {'resto': (0,), 'logica': (1, 2), 'escena': (3,), 'hud': (4,), 'huesos': (5,)}
FILA = re.compile(r'(\d+) (\S+)((?: \d+){6})\s*')
# Lo que está en los fragmentos traducidos, y las plantillas que llevan dentro.
TRADUCIDA = re.compile(r'func_[0-9A-F]{8}\w*|_Z(?:38DispatchKnownTranslatedCpuTargetStatic|15InvokeDirectCpu)\w+')
DEFINE = re.compile(r'^extern "C"\s+[^;{}()]*?\b(\w+)\s*\([^;{}]*\)\s*\{', re.M)
MITAD = re.compile(r'(\b(?:FlatWrite(?:Ram)?|WriteResolved)Float32\((?:[^;"\n]*?), )PPC_PsToScalarInline\((?=[^()]*\)\);)')
# `registro + desplazamiento` como primer argumento de memoria: biznaga_direcciones.h.
DIRECCION = re.compile(r'(\b(?:MemoryInline::Flat(?:Read|WriteRam|Write)(?:Float)?(?:8|16|32|64)\(|PPC_Psq(?:L|St)(?:Known)?(?:Stack|Gqr)?Inline<[^<>;]*>\((?:[\w.\[\]>-]+, ){0,2}))'
                       r'\(((?:cached_)?r(\d+)\w*|ctx->gpr\[(\d+)\]) \+ (-?\d+)u?\)(?=[,)])')


def compartir(m):
    n = int(m[5])
    if not -32768 <= n <= 32767:
        return m[0]
    return '%sbz_mem::D<%d%s>{%s}' % (m[1], n, ', true' if (m[3] or m[4]) == '1' else '', m[2])


PALABRA = re.compile(r'\b[A-Za-z_]\w*\b')


def escribir(ruta, texto):
    """Solo si cambia: así no se recompila sin motivo."""
    try:
        with open(ruta, encoding='utf-8', newline='') as f:
            if f.read() == texto:
                return
    except (OSError, UnicodeDecodeError):
        pass
    with open(ruta, 'w', encoding='utf-8', newline='') as f:
        f.write(texto)


def hacer_perfil(a):
    cuenta = collections.defaultdict(lambda: [0] * 6)
    for ruta in a.registros:
        with open(ruta, encoding='utf-8', errors='replace') as f:
            for linea in f:
                m = FILA.fullmatch(linea)
                if m and TRADUCIDA.fullmatch(m[2]):
                    for i, v in enumerate(m[3].split()):
                        cuenta[m[2]][i] += int(v)
    if not cuenta:
        sys.exit('ningún registro trae la tabla del perfil (sale al cerrar el juego)')
    total = sum(map(sum, cuenta.values()))
    comun, por, cola = [], {g: [] for g in GRUPOS}, []
    van = 0
    for s, v in sorted(cuenta.items(), key=lambda x: (-sum(x[1]), x[0])):
        partes = {g: sum(v[i] for i in c) for g, c in GRUPOS.items()}
        g, mas = max(partes.items(), key=lambda x: x[1])
        if van > total * a.parte:
            cola.append(s)
        else:
            (por[g] if mas * 10 >= sum(v) * 7 else comun).append(s)
        van += sum(v)
    # Dentro de cada grupo, por dirección: lo vecino en el juego se llama entre sí.
    clave = lambda s: (re.search(r'ILj(\d+)', s) and '%08X' % int(re.search(r'ILj(\d+)', s)[1]) or s[5:13], s)
    sal = ['# Hecho por plataforma/orden.py con %d muestras de %d partidas. Un símbolo por línea.' % (total, len(a.registros))]
    for nombre, lista in [('común', comun), *por.items(), ('poco usadas', cola)]:
        sal += ['# ' + nombre, *sorted(lista, key=clave)]
    escribir(a.o, '\n'.join(sal) + '\n')
    print('%d funciones, %d muestras: %s' % (len(cuenta), total, ', '.join('%s %d' % (n, len(l)) for n, l in [('común', comun), *por.items(), ('poco usadas', cola)])))


def leer_lista(cmake, nombre):
    m = re.search(r'^set\(%s\s*\n(.*?)^\)' % nombre, cmake, re.S | re.M)
    return re.findall(r'"([^"]+)"', m[1]) if m else []


def hacer_fragmentos(a):
    with open(a.orden, encoding='utf-8') as f:
        orden = [l.strip() for l in f if l.strip() and l[0] != '#']
    fuera = {'func_' + d.upper() for d in a.sin if d != '00000000'}
    pedidas = {m[0] for s in orden if (m := re.match(r'func_[0-9A-F]{8}', s))} - fuera
    with open(a.shards, encoding='utf-8') as f:
        cmake = f.read()
    shards = leer_lista(cmake, 'MKW_BASE_COMMON_SHARDS') + leer_lista(cmake, 'MKW_BASE_PORTABLE_SENSITIVE_SHARDS')
    if not shards:
        sys.exit('%s no trae fragmentos' % a.shards)
    os.makedirs(a.o, exist_ok=True)
    fuentes, puestas, vecinas, vistas, mitades, direcciones = [], 0, 0, set(), 0, 0
    for ruta in shards:
        with open(ruta, encoding='utf-8', newline='') as f:
            texto = f.read()
        if '#undef MKW_STATIC_TRANSLATED_CALL' not in texto:
            sys.exit('%s no tiene la forma esperada' % ruta)
        texto, _, _ = texto.rpartition('#undef MKW_STATIC_TRANSLATED_CALL')
        trozos = re.split(r'(?m)^(?=#line 1 ")', texto)
        cabeza, trozos = trozos[0], trozos[1:]
        define = [set(DEFINE.findall(t)) for t in trozos]
        donde = {s: i for i, d in enumerate(define) for s in d}
        elegidos = {donde[s] for s in pedidas if s in donde}
        vistas |= {s for s in pedidas if s in donde}
        if not elegidos:
            continue
        puestas += len(elegidos)
        # Las pequeñas a las que llaman, dos niveles: ahora van metidas dentro de
        # quien las llama, y sin su código delante dejarían de ir.
        frontera, extra = elegidos, set()
        for _ in range(2):
            nuevas = set()
            for i in frontera:
                for s in set(PALABRA.findall(trozos[i])) & donde.keys():
                    j = donde[s]
                    if j not in elegidos and j not in extra and len(trozos[j]) <= a.chica and not define[j] & fuera:
                        nuevas.add(j)
            extra |= nuevas
            frontera = nuevas
        vecinas += len(extra)
        nombre = os.path.join(a.o, 'caliente_' + os.path.basename(ruta))
        cuerpo = ''.join(trozos[i] for i in sorted(elegidos | extra))
        if a.decimales:   # biznaga_decimales.h: un stfs de media pareja no necesita comprobaciones
            cuerpo, n = MITAD.subn(r'\1bz_dec::mitad(', cuerpo)
            mitades += n
        if a.direcciones:
            cuerpo, n = DIRECCION.subn(compartir, cuerpo)
            direcciones += n
        escribir(nombre, cabeza + cuerpo + '#undef MKW_STATIC_TRANSLATED_CALL\n')
        fuentes.append(nombre)
    if puestas < len(pedidas) * a.minimo:
        sys.exit('solo encontré %d de %d funciones: ese orden no es de este disco' % (puestas, len(pedidas)))
    for f in os.listdir(a.o):
        if f.endswith('.cpp') and os.path.join(a.o, f) not in fuentes:
            os.remove(os.path.join(a.o, f))
    lista = os.path.join(a.o, 'orden.txt')
    escribir(lista, '\n'.join(s for s in orden if s[:13] not in fuera) + '\n')
    cm = 'set(BIZNAGA_CALIENTES_FUENTES\n%s)\nset(BIZNAGA_CALIENTES_RUTAS\n%s)\nset(BIZNAGA_CALIENTES_ORDEN "%s")\n' % (
        ''.join('  "%s"\n' % f for f in fuentes), ''.join('  "%s"\n' % d for d in sorted({os.path.dirname(s) for s in shards})), lista)
    escribir(os.path.join(a.o, 'calientes.cmake'), cm)
    print('funciones más usadas: %d de %d, con %d pequeñas de al lado, en %d archivos' % (puestas, len(pedidas), vecinas, len(fuentes)))
    if a.decimales:
        print('guardados de decimales sin comprobaciones: %d' % mitades)
    if a.direcciones:
        print('accesos con la dirección compartida: %d' % direcciones)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='que', required=True)
    q = sub.add_parser('perfil')
    q.add_argument('registros', nargs='+')
    q.add_argument('-o', required=True)
    q.add_argument('--parte', type=float, default=.985, help='fracción de las muestras que va delante')
    q = sub.add_parser('fragmentos')
    q.add_argument('orden')
    q.add_argument('--shards', required=True)
    q.add_argument('-o', required=True)
    q.add_argument('--sin', nargs='*', default=[], help='direcciones que desvía el enlazador')
    q.add_argument('--chica', type=int, default=6000, help='caracteres de una función pequeña')
    q.add_argument('--minimo', type=float, default=.8)
    q.add_argument('--decimales', action='store_true', help='para compilar con biznaga_decimales.h')
    q.add_argument('--direcciones', action='store_true', help='para compilar con biznaga_direcciones.h')
    a = p.parse_args()
    hacer_perfil(a) if a.que == 'perfil' else hacer_fragmentos(a)


if __name__ == '__main__':
    main()
