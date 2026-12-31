#!/usr/bin/env python3
"""Lee launcher.log y mide el rendimiento, o compara dos variantes.

  medir.py resumen launcher.log [...]          qué limita y cuánto, por tipo de tramo
  medir.py comparar A1.log B1.log B2.log A2.log ...   A frente a B, con veredicto

En `comparar`, la variante sale del propio registro («variante de prueba: A-…»), no del
nombre. Cada A se empareja con la B más cercana en el orden dado. Solo se comparan tramos de
10 s del mismo modo y con parecido número de dibujos. Reglas fijadas
antes de medir B: al menos tres pares, +5 % de pasos por segundo, más que lo que varía
A consigo misma y en la mayoría de los pares; y sin perder más del 3 % de pasos o imágenes ni
empeorar más del 5 % el p95 en ninguna escena. Con --sin-perder no se pide mejora: B pasa si
cumple lo segundo (para cambios que no buscan velocidad, como los controles).
"""
import argparse
import re
import statistics as st
import sys

GANA, PIERDE, P95_PEOR, PARES, TOPE = .05, .03, .05, 3, 29.5
RX = {
    'fps': re.compile(r'\] ([\d.]+) fps \(juego ([\d.]+)/s\) \| escala (\d+) %.*?dibujo ([\d.]+) ms.*?GPU (\S+)(?: ms)?.*?el juego espera ([\d.]+)'),
    'dib': re.compile(r'por cuadro: (\d+) dibujos.*?sin shader ([\d.]+)'),
    'pasos': re.compile(r'pasos: ([\d.]+)/s.*?salto (\w+), (\d+) de (\d+) .*?mover y apuntar ([\d.]+) ms, solo mover ([\d.]+)(?: \| p95 entre pasos (\d+))?'),
    'demas': re.compile(r'escena ([\d.]+) ms \(sin imagen ([\d.]+)\), HUD ([\d.]+), huesos ([\d.]+), resto ([\d.]+)'),
    'cpu': re.compile(r'CPU por hilo:.*?JUEGO [^,]*? (\d+) %.*\| (\d+) MHz, (\d+) C'),
    'mem': re.compile(r'memoria: (-?\d+) MB libres \(mínimo (-?\d+)\), el juego usa (-?\d+) \(máximo (-?\d+)\)'),
    'ipc': re.compile(r'\[cpu\] ([\d.]+) instrucciones por ciclo.*?espera c\S+ ([\d.]+) %.*?fallos L1 c\S+ ([\d.]+)'),
}
AJUSTES = ('BIZNAGA_ESCALA', 'BIZNAGA_SALTO', 'BIZNAGA_SONDA', 'BIZNAGA_FOTOS', 'BIZNAGA_GLITCH', 'BIZNAGA_PERFIL', 'BIZNAGA_VOCES', 'BIZNAGA_SIN',
           'BIZNAGA_HILO_GX', 'BIZNAGA_RELOJES', 'TUNA_DEBUG')
MALO = {'valores que no son números': re.compile(r'\[nan\]'), 'atascos': re.compile(r'\[atasco\]|se quedó (?:trabado|parado)'),
        'accesos fuera de la memoria': re.compile(r'WARNING unmapped guest touch')}


def leer(ruta):
    s = dict(ruta=ruta, variante=None, version=None, disco=None, env={}, tramos=[], malo={k: 0 for k in MALO}, salida=None, pagina=None, fallidas=0)
    modo, f, nuevo = '?', None, True
    with open(ruta, encoding='utf-8', errors='replace') as h:
        for l in h:
            if l.startswith('env.txt: ') and '=' in l:
                k, _, v = l[9:].strip().partition('=')
                s['env'][k] = v
            elif (m := re.search(r'variante de prueba: (\S+)', l)): s['variante'] = m[1]
            elif (m := re.search(r'\[biznaga\] versión (\S+)', l)): s['version'] = m[1]
            elif (m := re.match(r'disco: (\w{6})', l)): s['disco'] = m[1]
            elif (m := re.search(r'páginas de memoria de (\d+)', l)): s['pagina'] = int(m[1])
            elif (m := re.search(r'código de salida: (\d+)', l)): s['salida'] = int(m[1])
            elif (m := re.search(r'\[ss-pad\] modo=(\S+)', l)):
                nuevo = nuevo or m[1] != modo
                modo = m[1]
            elif '[guion] en el sitio' in l: s['desde'] = len(s['tramos']) + 1   # el siguiente es entero de la medida
            elif '[guion] fin' in l: s['hasta'] = len(s['tramos'])
            for k, r in MALO.items(): s['malo'][k] += bool(r.search(l))
            if (m := re.search(r', (\d+) esperas fallidas', l)): s['fallidas'] += int(m[1])
            if (m := RX['fps'].search(l)):
                f = dict(modo=modo, cambio=nuevo, imagenes=float(m[1]), escala=int(m[3]), dibujo=float(m[4]), espera=float(m[6]))
                if re.fullmatch(r'[\d.]+', m[5]): f['gpu'] = float(m[5])
                s['tramos'].append(f)
                nuevo = False
            elif f is None: continue
            elif (m := RX['dib'].search(l)): f.update(n=int(m[1]), sinshader=float(m[2]))
            elif (m := RX['pasos'].search(l)):
                f.update(pasos=float(m[1]), salto=m[2], saltadas=int(m[3]), total=int(m[4]), con=float(m[5]), sin=float(m[6]))
                if m[7]: f['p95'] = float(m[7])
            elif (m := RX['demas'].search(l)): f.update(escena=float(m[1]), hud=float(m[3]), huesos=float(m[4]), resto=float(m[5]))
            elif (m := RX['cpu'].search(l)): f.update(cpu=int(m[1]), mhz=int(m[2]), temp=int(m[3]))
            elif (m := RX['mem'].search(l)): f.update(libre=int(m[2]), usa=int(m[4]))
            elif (m := RX['ipc'].search(l)): f.update(ipc=float(m[1]), codigo=float(m[2]), l1=float(m[3]))
    # En la prueba automática solo cuenta lo de después de llegar al sitio.
    s['tramos'] = [t for t in s['tramos'][s.get('desde', 0):s.get('hasta')] if 'pasos' in t and 'n' in t]
    return s


def utiles(s, calentar):
    """Sin los primeros tramos ni los que cambian de modo o aún preparan shaders."""
    return [t for i, t in enumerate(s['tramos']) if i >= calentar and not t['cambio'] and not t['sinshader']]


def escenas(tr, ancho):
    d = {}
    for t in tr: d.setdefault((t['modo'], t['n'] // ancho * ancho), []).append(t)
    return d


def med(v, k):
    x = [t[k] for t in v if k in t]
    return st.median(x) if x else None


num = lambda x, d=1: 'sin medir' if x is None else f'{x:.{d}f}'
por = lambda x: 'sin medir' if x is None else f'{100 * x:+.1f} %'


def resumen(a):
    for ruta in a.registros:
        s = leer(ruta)
        tr = utiles(s, a.calentar)
        print(f"== {ruta}: {s['disco'] or '?'} {s['version'] or 'versión sin anotar'} {s['variante'] or ''} · {len(tr)} tramos útiles de {len(s['tramos'])}")
        if not tr: continue
        print('modo      dibujos  tramos  pasos/s  img/s   p95  juego%  código%  L1/mil  GPU ms  espera GX')
        for (m, n), v in sorted(escenas(tr, a.ancho).items()):
            if len(v) < 3: continue
            print(f"{m:9} {n:4}+   {len(v):5}  {num(med(v, 'pasos')):>7} {num(med(v, 'imagenes')):>6} {num(med(v, 'p95'), 0):>5}  {num(med(v, 'cpu'), 0):>5}  "
                  f"{num(med(v, 'codigo')):>6}  {num(med(v, 'l1')):>6}  {num(med(v, 'gpu')):>6}  {num(med(v, 'espera')):>6}")
        r = [abs(x['pasos'] / y['pasos'] - 1) for y, x in zip(tr, tr[1:]) if x['modo'] == y['modo'] and abs(x['n'] - y['n']) <= 15 and x['pasos'] < TOPE and y['pasos'] > 0]
        if r: print(f'ruido entre tramos seguidos iguales: {100 * st.median(r):.1f} % de mediana')
        print(f"a 30 pasos/s: {100 * sum(t['pasos'] >= TOPE for t in tr) / len(tr):.0f} % de los tramos · temperatura máxima {max((t.get('temp', 0) for t in tr))} C · "
              f"memoria libre mínima {num(min((t['libre'] for t in tr if 'libre' in t), default=None), 0)} MB")
        lim = [t for t in tr if t['pasos'] < TOPE and 'cpu' in t]
        if lim:
            c = med(lim, 'cpu')
            print('limita:', 'el hilo del juego' if c >= 90 else 'no está claro: el hilo del juego espera', f'({c:.0f} % ocupado)')


def razon(x, y, k, ancho):
    """y/x - 1 en las escenas comunes, con el peso de la que tiene menos tramos."""
    ex, ey, w, r, tabla = escenas(x, ancho), escenas(y, ancho), 0, 0, {}
    for e in ex.keys() & ey.keys():
        p, q = med(ex[e], k), med(ey[e], k)
        if len(ex[e]) < 2 or len(ey[e]) < 2 or not p or q is None: continue
        if k == 'pasos' and min(p, q) >= TOPE: continue   # las dos ya van al tope
        c = min(len(ex[e]), len(ey[e]))
        w, r, tabla[e] = w + c, r + c * (q / p - 1), q / p - 1
    return (r / w if w else None), tabla


def comparar(a):
    S = [leer(r) for r in a.registros]
    problemas = []
    for s in S:
        if not s['variante'] or s['variante'][0] not in 'AB': problemas.append(f"{s['ruta']}: no dice qué variante es")
        s['ok'] = utiles(s, a.calentar)
        if not s['ok']: problemas.append(f"{s['ruta']}: no tiene tramos útiles")
    if problemas: return print('NO VALE\n  ' + '\n  '.join(problemas)) or 2
    base = S[0]
    for s in S[1:]:
        for k in ('version', 'disco', 'pagina'):
            if s[k] != base[k]: problemas.append(f"{s['ruta']}: {k} {s[k]}, y el primero {base[k]}")
        for k in AJUSTES:
            if s['env'].get(k) != base['env'].get(k): problemas.append(f"{s['ruta']}: {k}={s['env'].get(k)}, y el primero {base['env'].get(k)}")
    for k in ('escala', 'salto'):
        v = {t[k] for s in S for t in s['ok']}
        if len(v) > 1: problemas.append(f"{k} cambia durante la prueba: {', '.join(map(str, sorted(v)))}")
    if problemas: return print('NO VALE: A y B no se midieron igual\n  ' + '\n  '.join(problemas)) or 2
    A, B = [s for s in S if s['variante'][0] == 'A'], [s for s in S if s['variante'][0] == 'B']
    pos = {id(s): i for i, s in enumerate(S)}
    libres, pares = B[:], []
    for x in A:
        if libres:
            y = min(libres, key=lambda s: abs(pos[id(s)] - pos[id(x)]))
            libres.remove(y)
            pares.append((x, y))
    todoA, todoB = [t for s in A for t in s['ok']], [t for s in B for t in s['ok']]
    print(f"{base['disco']} {base['version']} · {len(A)} partidas de A, {len(B)} de B, {len(pares)} pares")
    print('\nescena          tramos A/B  pasos/s A → B            img/s A → B          p95 ms A → B')
    peor = []
    ea, eb = escenas(todoA, a.ancho), escenas(todoB, a.ancho)
    for e in sorted(ea.keys() & eb.keys()):
        x, y = ea[e], eb[e]
        if min(len(x), len(y)) < 3: continue
        c = {}
        for k in ('pasos', 'imagenes', 'p95'):
            p, q = med(x, k), med(y, k)
            c[k] = (p, q, q / p - 1 if p and q is not None else None)
        tope = min(c['pasos'][0], c['pasos'][1]) >= TOPE
        print(f"{e[0]:8} {e[1]:4}+   {len(x):4}/{len(y):<4}  " + '  '.join(f"{num(p):>5} → {num(q):<5} {por(r):>8}" for p, q, r in c.values()) + ('  (las dos al tope)' if tope else ''))
        for k in ('pasos', 'imagenes'):
            if c[k][2] is not None and c[k][2] < -PIERDE: peor.append(f'{e[0]} {e[1]}+: {k} {por(c[k][2])}')
        if c['p95'][2] is not None and c['p95'][2] > P95_PEOR: peor.append(f"{e[0]} {e[1]}+: p95 {por(c['p95'][2])}")
    # Estas dos dicen el porqué, no deciden.
    for k, n in (('l1', 'fallos de caché de código'), ('codigo', 'tiempo esperando código'), ('ipc', 'instrucciones por ciclo')):
        print(f'{n}: {por(razon(todoA, todoB, k, a.ancho)[0])}')
    d = [razon(x['ok'], y['ok'], 'pasos', a.ancho)[0] for x, y in pares]
    vale = [x for x in d if x is not None]
    # Lo que cambia A consigo misma, entre cualquier par de partidas.
    aa = [abs(r) for i, x in enumerate(A) for y in A[i + 1:] if (r := razon(x['ok'], y['ok'], 'pasos', a.ancho)[0]) is not None]
    ruido = max(aa) if aa else None
    print('\npasos/s, par a par:', ', '.join(map(por, d)) or 'ninguno', '· A consigo misma: hasta', 'sin medir' if ruido is None else f'{100 * ruido:.1f} %')
    for n, X, T in (('A', A, todoA), ('B', B, todoB)):
        print(f"{n}: a 30 pasos/s el {100 * sum(t['pasos'] >= TOPE for t in T) / len(T):.0f} % de los tramos · temperatura máxima {max(t.get('temp', 0) for t in T)} C · "
              f"memoria libre mínima {num(min((t['libre'] for t in T if 'libre' in t), default=None), 0)} MB, el juego usa hasta {num(max((t['usa'] for t in T if 'usa' in t), default=None), 0)}")
    fallos = []
    for k in MALO:
        x, y = max(s['malo'][k] for s in A), max(s['malo'][k] for s in B)
        if y and not x: fallos.append(f'{k}: {y} en B y ninguno en A')
    if max(s['fallidas'] for s in B) > max(s['fallidas'] for s in A): fallos.append('más esperas fallidas de la GPU en B')
    fallos += [f"{s['ruta']}: B terminó con el código {s['salida']}" for s in B if s['salida'] not in (None, 0)]
    fallos += [f"{s['ruta']}: B no llegó a cerrarse bien" for s in B if s['salida'] is None]
    if fallos: v, p = 'NO PASA', fallos
    elif peor: v, p = 'NO PASA', peor
    elif len(vale) < PARES or ruido is None: v, p = 'INCONCLUSO', [f'hacen falta {PARES} pares comparables y hay {len(vale)}']
    else:
        m = st.median(vale)
        p = [f'{"diferencia" if a.sin_perder else "mejora"} mediana {por(m)}']
        if m < -PIERDE: v = 'NO PASA'
        elif a.sin_perder: v = 'PASA'
        elif m >= GANA and m > ruido and sum(x > 0 for x in vale) * 2 > len(vale): v = 'PASA'
        else:
            v = 'INCONCLUSO' if m > 0 else 'NO PASA'
            if m < GANA: p.append('no llega al 5 %')
            if m <= ruido: p.append('no supera lo que A varía sola')
    print(f"\n{v}: {'; '.join(p)}")
    print('Este veredicto solo mira números. Imagen, sonido, controles y partidas hay que comprobarlos jugando.')
    return {'PASA': 0, 'INCONCLUSO': 3, 'NO PASA': 1}[v]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='que', required=True)
    for n, f in (('resumen', resumen), ('comparar', comparar)):
        q = sub.add_parser(n)
        q.add_argument('registros', nargs='+')
        q.add_argument('--calentar', type=int, default=3, help='tramos de 10 s que se descartan al principio')
        q.add_argument('--ancho', type=int, default=100, help='dibujos por escena')
        if n == 'comparar': q.add_argument('--sin-perder', action='store_true', help='basta con que B no vaya peor')
        q.set_defaults(f=f)
    a = p.parse_args()
    return a.f(a) or 0


if __name__ == '__main__':
    sys.exit(main())
