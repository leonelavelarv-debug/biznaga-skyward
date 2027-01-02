#!/usr/bin/env python3
"""Dice qué hace cada función del juego, también las que nadie ha nombrado.

  identificar.py --config config/SOUE01 [--dol main_rels.dol --slots rel_slots.json]
                 [--registro launcher.log ...] [-o carpeta] [--una 803B7FB0 ...]

Los nombres salen del estudio público del juego (zeldaret/ss). Para las que no tienen, mira el código
del disco y deduce:

* el puesto que ocupan en la tabla de métodos de una clase, y cómo se llama ese puesto en sus parientes;
* si su código es idéntico al de otra que sí tiene nombre;
* los estados de un actor: el texto «StateID_X» va junto a sus tres funciones;
* a quién llaman, quién las llama, qué textos usan y qué forma tiene el código.

Lo que propone es una deducción, no un dato. Para saber cuánto fiarse, antes hace lo mismo a ciegas con
las que sí tienen nombre y dice en cuántas acierta.

Escribe funciones.txt (en qué se va el tiempo del registro) y sin_nombre.tsv (todas las que no tienen
nombre). Salen de tu disco: no se suben a GitHub.
"""
import argparse
import bisect
import collections
import json
import os
import re
import struct
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)

FUNCION = re.compile(r'^(\S+) = (\.\w+|\w+):0x([0-9A-Fa-f]+); // type:(function|object)(?: size:0x([0-9A-Fa-f]+))?')
TRAMO = re.compile(r'\s+(\.\w+|\w+)\s+start:0x([0-9A-Fa-f]+) end:0x([0-9A-Fa-f]+)')
SIN_NOMBRE = re.compile(r'(?:fn|func|sub|FUN|zz)_(?:\d+_)?[0-9A-F]{2,8}(?![0-9A-Za-z])|vt_0x[0-9A-Fa-f]+')
PERFIL = re.compile(r'(\d+) (\S+)((?: \d+){6})\s*')
PARTES = ('resto', 'mover', 'mover y apuntar', 'escena', 'HUD', 'huesos')
# Qué es cada carpeta del código. Gana la primera que encaja.
ZONAS = [(re.compile(x), n) for x, n in (
    (r'nw4r/lyt/|d/lyt/|hbm/', 'HUD y menús'), (r'nw4r/g3d/|m/m3d/|m_frustum|mdl', 'modelos y animación'),
    (r'nw4r/snd/|d/snd/|egg/audio|hbm/sound|revolution/ax|revolution/(?:ai|dsp)', 'sonido'),
    (r'JParticle|d_emitter|nw4r/ef', 'partículas'), (r'd/col/|toBeSorted/col|c_bg_|cc_', 'colisiones'),
    (r'revolution/gx|egg/gfx|nw4r/db|m_mtx_gx', 'gráficos'),
    (r'revolution/mtx|nw4r/math|egg/math|m/m_(?:mtx|vec|angle|quat)|c/c_(?:math|lib|m3d)|Math/', 'cuentas (matrices, vectores)'),
    (r'd_a_player|d_player', 'Link'), (r'd/a/npc', 'personajes'), (r'd/a/(?:e|b)/', 'enemigos y jefes'),
    (r'd/a/obj', 'objetos'), (r'd/a/', 'actores'), (r'weather|d/tg/|REL/d/t', 'clima, hierba y zonas'),
    (r'^f/|^c/c_(?:tree|list)|d_linkage', 'lista de actores'), (r'd_cs_|JStudio|event|flow|message', 'escenas y textos'),
    (r'd_camera|d/d_cam', 'cámara'), (r'revolution/(?:wpad|kpad|pad|bte|si)|controller', 'mando'),
    (r'revolution/(?:dvd|nand|ipc|fs|cx)|arc|d_dylink|egg/core/eggDvd', 'archivos'),
    (r'revolution/|TRK_|NdevExi|libms', 'sistema'), (r'PowerPC_EABI', 'biblioteca de C'), (r'^s/', 'estados'),
    (r'^THP', 'video'), (r'^egg/|^nw4r/|^m/', 'motor'), (r'^REL/executor|global_destructor', 'módulos'))]
# De qué hablan las funciones a las que llama.
TEMAS = [(re.compile(x), n) for x, n in (
    (r'^(?:GX|__GX)', 'da órdenes de dibujo'), (r'^(?:PSMTX|PSVEC|C_MTX|PSQUAT|MTX)|mMtx_c|mVec3_c|mQuat_c|^nw4r::math', 'hace cuentas con matrices o vectores'),
    (r'dSoundSource|^nw4r::snd|dSnd|^SmallSoundManager|startSound|holdSound', 'maneja sonidos'), (r'^JPA|dEmitter|dJEff|createEffect|JPA', 'maneja partículas'),
    (r'dBgS|cBgS|dBgW|dBg_|^dAcBgObj', 'mira el suelo y las paredes'), (r'dCc|cCc|dColl', 'mira choques entre cuerpos'),
    (r'^m3d::|^nw4r::g3d|dMdl|scnLeaf', 'maneja modelos o animaciones'), (r'd2d::|^nw4r::lyt|dLyt|dTextBox', 'maneja el HUD'),
    (r'EventManager|ActorEvent|dFlow|dMsg|TextWindow', 'maneja escenas o textos'), (r'FlagManager|dStoryFlag|dSceneflag|ItemFlag|getFlag|setFlag', 'lee o pone marcas de la partida'),
    (r'sStateMgr|sFStateMgr|changeState|sFState', 'cambia de estado'), (r'^(?:__nw|operator new|__dl|operator delete|EGG::.*[Hh]eap|mHeap|fBase_c::operator)', 'pide o suelta memoria'),
    (r'dRawArc|dAcRes|getRes|ResFile|dvd|DVD|NAND', 'usa archivos'), (r'^(?:OS|__OS)', 'usa el sistema'),
    (r'cM::rnd|rndF|rndInt', 'usa el azar'), (r'dAcPy_c|getLink|dPlayer|daPlayer', 'mira a Link'),
    (r'cLib::|addCalc|chase|sLib', 'acerca valores poco a poco'), (r'fManager_c|createActor|createBase|dAcObjBase_c::create', 'crea o busca actores'),
    (r'^(?:sin|cos|atan|tan)|SinFIdx|CosFIdx|cM::(?:atan|s)|mAng', 'usa ángulos'))]
LOGICAS = frozenset((28, 60, 124, 284, 316, 412, 444, 476, 24, 536, 792, 824, 26, 922, 954))
CARGAS = {32: 'lwz', 33: 'lwzu', 34: 'lbz', 35: 'lbzu', 40: 'lhz', 41: 'lhzu', 42: 'lha', 43: 'lhau'}
GUARDAS = frozenset((36, 37, 38, 39, 44, 45))


# ----------------------------------------------------------------- nombres --
def _clase(s, i):
    """El nombre de clase que empieza en i: 7dAcPy_c o Q34nw4r3lyt4Pane. -> (texto, fin) o None."""
    partes, n = [], 1
    if s[i:i + 1] == 'Q' and s[i + 1:i + 2].isdigit():
        n, i = int(s[i + 1]), i + 2
    for _ in range(n):
        m = re.compile(r'\d+').match(s, i)
        if not m:
            return None
        i = m.end()
        fin = i + int(m[0])
        if fin > len(s):
            return None
        partes.append(s[i:fin])
        i = fin
    return '::'.join(p for p in partes if not p.startswith('@unnamed@')), i


TIPOS = dict(v='void', b='bool', c='char', s='short', i='int', l='long', x='long long', f='float', d='double', w='wchar_t', e='...')


def _tipos(s):
    """Argumentos de CodeWarrior, legibles. Si algo no se entiende, None."""
    out, i = [], 0
    while i < len(s) and s[i] != '_':
        cola, antes = '', ''
        while i < len(s) and s[i] in 'PRCVU':
            if s[i] == 'P':
                cola = '*' + cola
            elif s[i] == 'R':
                cola = '&' + cola
            elif s[i] == 'C':
                antes = 'const '
            elif s[i] == 'U':
                antes += 'unsigned '
            i += 1
        if i >= len(s):
            return None
        if s[i] in TIPOS:
            t, i = TIPOS[s[i]], i + 1
        elif s[i].isdigit() or s[i] == 'Q':
            c = _clase(s, i)
            if not c:
                return None
            t, i = c
        else:
            return None
        out.append(antes + t + cola)
    return [] if out == ['void'] else out


def legible(s):
    """-> (método, clase, argumentos o None)"""
    k = s.find('__', 1)
    while k > 0:
        r = s[k + 2:]
        if re.match(r'\d|Q\d', r):
            c = _clase(r, 0)
            if c and (c[1] == len(r) or r[c[1]] in 'CF_'):
                m = re.match(r'C?F', r[c[1]:])
                return s[:k], c[0], _tipos(r[c[1] + m.end():]) if m else None
        elif r[:1] == 'F' and len(r) > 1:
            a = _tipos(r[1:])
            if a is not None:
                return s[:k], '', a
        k = s.find('__', k + 1)
    return s, '', None


def bonito(s):
    m, c, _ = legible(s)
    corta = c.split('::')[-1].split('<')[0]
    m = {'__ct': corta, '__dt': '~' + corta, '__nw': 'operator new', '__dl': 'operator delete', '__cl': 'operator()', '__vt': 'métodos'}.get(m, m)
    return c + '::' + m if c else m


def sin_nombre(s):
    return bool(SIN_NOMBRE.match(s))


# ------------------------------------------------------------------- disco --
class Juego:
    def __init__(self, config, slots=None, dol=None):
        self.f = {}         # dirección -> (tamaño, nombre)
        self.datos = {}     # dirección -> (tamaño, nombre)
        self.tramos = []    # (inicio, fin, archivo)
        self._lee(config, lambda sec, v: v)
        if slots and os.path.isfile(slots):
            with open(slots, encoding='utf-8') as fh:
                for m in json.load(fh).get('modulos', []):
                    c = os.path.join(config, 'rels', m['nombre'])
                    if not os.path.isfile(os.path.join(c, 'splits.txt')):
                        continue
                    nombres = self._secciones(os.path.join(c, 'splits.txt'))
                    secs = sorted(m['secciones'], key=lambda x: x['indice'])
                    if len(secs) != len(nombres):
                        continue
                    base = {n: int(x['dir'], 16) for n, x in zip(nombres, secs)}
                    self._lee(c, lambda sec, v, b=base: b[sec] + v if b.get(sec) else None)
        self.tramos.sort()
        self.orden = sorted(self.f)
        self._ini = [t[0] for t in self.tramos]
        self.seg = []
        if dol:
            with open(dol, 'rb') as fh:
                b = fh.read()
            o, a, n = (struct.unpack_from('>18I', b, x) for x in (0, 0x48, 0x90))
            self.seg = sorted((a[i], a[i] + n[i], b[o[i]:o[i] + n[i]]) for i in range(18) if n[i])
        self._seg = [s[0] for s in self.seg]

    @staticmethod
    def _secciones(ruta):
        nombres = []
        with open(ruta, encoding='utf-8') as fh:
            for l in fh:
                m = re.match(r'\s+(\.?\w+)\s+type:', l)
                if m:
                    nombres.append(m[1])
                elif nombres and l.strip():
                    break
        return nombres

    def _lee(self, config, donde):
        with open(os.path.join(config, 'symbols.txt'), encoding='utf-8') as fh:
            for l in fh:
                m = FUNCION.match(l)
                d = donde(m[2], int(m[3], 16)) if m else None
                if d is None:
                    continue
                if m[4] == 'object':
                    self.datos[d] = (int(m[5] or '0', 16), m[1])
                elif m[2] in ('.text', '.init'):
                    self.f[d] = (int(m[5] or '0', 16), m[1])
        cual = None
        with open(os.path.join(config, 'splits.txt'), encoding='utf-8') as fh:
            for l in fh:
                if not l[:1].isspace() and l.rstrip().endswith(':'):
                    cual = l.rstrip()[:-1]
                    continue
                m = TRAMO.match(l)
                if m and cual and m[1] in ('.text', '.init'):
                    a, b = donde(m[1], int(m[2], 16)), donde(m[1], int(m[3], 16))
                    if a is not None:
                        self.tramos.append((a, b, cual))

    def archivo(self, d):
        i = bisect.bisect_right(self._ini, d) - 1
        return self.tramos[i][2] if i >= 0 and d < self.tramos[i][1] else ''

    def funcion_en(self, d):
        i = bisect.bisect_right(self.orden, d) - 1
        if i < 0:
            return None
        a = self.orden[i]
        return a if d < a + max(self.f[a][0], 4) else None

    def bytes_(self, d, n):
        i = bisect.bisect_right(self._seg, d) - 1
        if i < 0 or d >= self.seg[i][1]:
            return b''
        a, _, b = self.seg[i]
        return b[d - a:d - a + n]

    def palabra(self, d):
        b = self.bytes_(d, 4)
        return struct.unpack('>I', b)[0] if len(b) == 4 else None

    def texto(self, d):
        b = self.bytes_(d, 96).split(b'\0')
        if len(b) < 2 or len(b[0]) < 4:
            return None
        try:
            t = b[0].decode('shift_jis')
        except UnicodeDecodeError:
            return None
        return t if t.isprintable() and sum(c.isalnum() for c in t) * 2 >= len(t) else None


def zona(ruta):
    for r, n in ZONAS:
        if r.search(ruta):
            return n
    return 'otras cosas del juego' if ruta else 'sin archivo'


# ------------------------------------------------------------------ código --
class Hecho:
    """Lo que se ve al recorrer una función una vez."""
    __slots__ = ('n', 'llama', 'salta', 'refs', 'dec', 'par', 'lazos', 'lista', 'virt', 'casos', 'tablas', 'cola', 'huella', 'borra')

    def __init__(self):
        self.n = self.dec = self.par = self.lazos = self.virt = 0
        self.llama, self.refs, self.tablas = [], [], []
        self.salta = None
        self.lista = self.casos = self.cola = self.borra = False
        self.huella = None


def recorre(j, d, fijos):
    tam = j.f[d][0]
    b = j.bytes_(d, tam)
    h = Hecho()
    h.n = len(b) // 4
    if not h.n:
        return h
    W = struct.unpack('>%dI' % h.n, b[:h.n * 4])
    K = dict(fijos)
    huella, sigue, atras = [], [], []
    for i, w in enumerate(W):
        op, rd, ra = w >> 26, w >> 21 & 31, w >> 16 & 31
        s16 = (w & 0xFFFF) - ((w & 0x8000) << 1)
        mascara = w
        if op == 18:
            li = w & 0x3FFFFFC
            t = (li - ((li & 0x2000000) << 1) + d + 4 * i) & 0xFFFFFFFF
            mascara = w & 0xFC000003
            if w & 1:
                h.llama.append(t)
                for r in (0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12):
                    K.pop(r, None)
            elif not d <= t < d + tam:
                h.salta = t
            elif t < d + 4 * i:
                atras.append((t, d + 4 * i))
        elif op == 16:
            bd = (w & 0xFFFC) - ((w & 0x8000) << 1)
            if bd < 0 and not w & 1:
                atras.append((d + 4 * i + bd, d + 4 * i))
        elif op == 15:
            mascara = w & 0xFFFF0000
            if ra == 0:
                K[rd] = (w & 0xFFFF) << 16
            elif ra in K:
                K[rd] = K[ra] + (s16 << 16) & 0xFFFFFFFF
            else:
                K.pop(rd, None)
        elif op == 14:
            if ra and ra in K:
                v = K[rd] = K[ra] + s16 & 0xFFFFFFFF
                h.refs.append(v)
                mascara = w & 0xFFFF0000
            else:
                K.pop(rd, None)
                if not ra:
                    K[rd] = s16 & 0xFFFFFFFF
        elif op == 24 and rd in K:
            K[ra] = K[rd] | w & 0xFFFF
            mascara = w & 0xFFFF0000
        elif 32 <= op <= 55:
            if ra in K and ra:
                v = K[ra] + s16 & 0xFFFFFFFF
                h.refs.append(v)
                mascara = w & 0xFFFF0000
                if v >> 16 == 0xCC00 and v & 0xFFFF >= 0x8000:
                    h.cola = True
            if op in GUARDAS:
                if op == 36 and rd in K and s16 >= 0 and K[rd] >= 0x80000000:
                    h.tablas.append(K[rd])
            elif op in CARGAS:
                if op == 32:
                    if rd == ra and rd > 1:
                        sigue.append(d + 4 * i)
                    elif rd == 12 and ra == 12:
                        h.virt += 1
                K.pop(rd, None)
            elif op >= 48:
                h.dec += 1
        elif op in (4, 56, 57, 60, 61):
            h.par += 1
        elif op in (59, 63):
            h.dec += 1
        elif op == 19:
            if w >> 1 & 0x3FF == 528 and not w & 1:
                h.casos = True
            if w & 1:
                for r in (0, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12):
                    K.pop(r, None)
        elif op == 31:
            x = w >> 1 & 0x3FF
            if x in LOGICAS:
                if x == 444 and rd == w >> 11 & 31 and rd in K:
                    K[ra] = K[rd]
                else:
                    K.pop(ra, None)
            elif x not in (0, 32, 467, 144):
                K.pop(rd, None)
        elif 20 <= op <= 29:
            K.pop(ra, None)
        elif op in (7, 8, 12, 13):
            K.pop(rd, None)
        huella.append(mascara)
    h.lazos = len(atras)
    h.lista = any(a <= s <= z for a, z in atras for s in sigue)
    h.huella = hash(tuple(huella)) if h.n >= 6 else None
    return h


def fijos_de(j):
    """r2 y r13: los pone __init_registers."""
    K = {}
    for d, (tam, n) in j.f.items():
        if n == '__init_registers':
            for i in range(0, tam, 4):
                w = j.palabra(d + i) or 0
                op, rd, ra = w >> 26, w >> 21 & 31, w >> 16 & 31
                if op == 15 and rd in (2, 13):
                    K[rd] = (w & 0xFFFF) << 16
                elif op == 24 and ra in (2, 13) and rd == ra and ra in K:
                    K[ra] |= w & 0xFFFF
                elif op == 14 and rd in (2, 13) and ra == rd and rd in K:
                    K[rd] = K[rd] + (w & 0xFFFF) - ((w & 0x8000) << 1) & 0xFFFFFFFF
    return K


# -------------------------------------------------------------- deducciones --
class Analisis:
    def __init__(self, j, dice=lambda t: None):
        self.j = j
        fijos = fijos_de(j)
        self.h = {}
        for i, d in enumerate(j.orden):
            self.h[d] = recorre(j, d, fijos)
            if i % 20000 == 19999:
                dice('  %d funciones leídas' % (i + 1))
        self.llaman = collections.defaultdict(list)
        for d, h in self.h.items():
            for t in set(h.llama) | ({h.salta} if h.salta else set()):
                self.llaman[t].append(d)
        self.metodo = {d: legible(n)[0] for d, (_, n) in j.f.items() if not sin_nombre(n)}
        self._tablas()
        self._iguales()
        self._estados()

    def _tablas(self):
        """Tablas de métodos con nombre: clase -> [función por puesto]. Las dos primeras palabras no son métodos."""
        self.tabla, self.puestos = {}, collections.defaultdict(list)
        for d, (tam, n) in self.j.datos.items():
            if not n.startswith('__vt__') or tam < 12:
                continue
            c = _clase(n[6:], 0)
            if not c:
                continue
            fs = [self.j.palabra(d + 8 + 4 * k) for k in range((tam - 8) // 4)]
            self.tabla[d] = (c[0], fs)
            for k, f in enumerate(fs):
                if f in self.j.f:
                    self.puestos[f].append((d, k))
        self.conjunto = {d: {(k, f) for k, f in enumerate(fs) if f in self.j.f} for d, (_, fs) in self.tabla.items()}
        self.usan = collections.defaultdict(set)      # (puesto, función) -> tablas
        for d, s in self.conjunto.items():
            for x in s:
                self.usan[x].add(d)
        self._par = {}

    def parientes(self, d):
        """Tablas que heredan de lo mismo: comparten métodos en el mismo puesto. -> {tabla: cuántos}"""
        if d not in self._par:
            c = collections.Counter()
            for x in self.conjunto[d]:
                # Los de relleno (no hacen nada) los comparte cualquiera.
                if len(self.usan[x]) < 1500:
                    c.update(self.usan[x])
            c.pop(d, None)
            self._par[d] = {t: n for t, n in c.items() if n >= 2}
        return self._par[d]

    def _iguales(self):
        self.igual = collections.defaultdict(list)
        for d, h in self.h.items():
            if h.huella is not None:
                self.igual[h.huella, h.n].append(d)

    def _estados(self):
        """Los estados de un actor se crean al arrancar: texto «Clase::StateID_X» y tres punteros a método."""
        self.estado = {}
        for d, h in self.h.items():
            n = self.j.f[d][1]
            if not (n.startswith('__sinit') or sin_nombre(n)) or len(h.refs) < 4:
                continue
            sec = []
            for v in h.refs:
                t = self.j.texto(v) if v >= 0x80000000 else None
                if t and '::StateID_' in t:
                    sec.append(t)
                elif v >= 0x80000000 and self.j.palabra(v) == 0 and self.j.palabra(v + 4) == 0xFFFFFFFF and self.j.palabra(v + 8) in self.j.f:
                    f = self.j.palabra(v + 8)
                    if f not in sec:
                        sec.append(f)
            tx, fs = [x for x in sec if isinstance(x, str)], [x for x in sec if isinstance(x, int)]
            if tx and len(fs) == 3 * len(tx):
                for k, t in enumerate(tx):
                    c, e = t.split('::StateID_', 1)
                    for f, q in zip(fs[3 * k:3 * k + 3], ('initializeState_', 'executeState_', 'finalizeState_')):
                        self.estado[f] = (c, q + e)

    def propone(self, d):
        """Un nombre para d sin mirar el suyo. -> (clase, método, seguridad, por qué) o None"""
        if d in self.estado:
            c, m = self.estado[d]
            return c, m, 'segura', 'está junto al texto «%s»' % m.split('State_')[1]
        mejor = None
        pv = self.puestos.get(d, ())
        # El puesto en la tabla. Si la heredan varias, la dueña es la que tiene la tabla más corta.
        if pv:
            t, k = min(pv, key=lambda x: (len(self.tabla[x[0]][1]), x[0]))
            clase = self.tabla[t][0]
            votos, pesa = collections.Counter(), 0
            for otra, comunes in self.parientes(t).items():
                fs = self.tabla[otra][1]
                if k < len(fs) and fs[k] != d and fs[k] in self.metodo:
                    votos[self.metodo[fs[k]]] += comunes
                    pesa += 1
            if votos:
                m, v = votos.most_common(1)[0]
                parte = v / sum(votos.values())
                mejor = clase, m, 'segura' if parte >= .9 and pesa >= 2 else 'probable' if parte >= .5 else 'dudosa', 'puesto %d de la tabla de %s; así se llama en %d parientes' % (k, clase, pesa)
                if mejor[2] == 'segura':
                    return mejor
            else:
                mejor = clase, None, 'clase', 'puesto %d de la tabla de %s' % (k, clase)
        h = self.h[d]
        ig = [x for x in self.igual.get((h.huella, h.n), ()) if x != d and x in self.metodo] if h.huella is not None else []
        if ig:
            ms = collections.Counter(self.metodo[x] for x in ig)
            m, v = ms.most_common(1)[0]
            if v == sum(ms.values()) and h.n >= 10:
                clase = mejor[0] if mejor else self.clase_del_archivo(d) if legible(self.j.f[ig[0]][1])[1] else ''
                return clase, m, 'segura' if h.n >= 16 or len(ig) > 2 else 'probable', 'mismo código que %s' % bonito(self.j.f[ig[0]][1])
        return mejor

    def clase_del_archivo(self, d):
        a = self.j.archivo(d)
        if not hasattr(self, '_ca'):
            c = collections.defaultdict(collections.Counter)
            for x, (_, n) in self.j.f.items():
                if not sin_nombre(n):
                    k = legible(n)[1]
                    if k:
                        c[self.j.archivo(x)][k] += 1
            for t, (k, _) in self.tabla.items():
                for f in self.tabla[t][1]:
                    if f in self.j.f:
                        c[self.j.archivo(f)][k] += 1
            self._ca = {k: v.most_common(1)[0][0] for k, v in c.items()}
        return self._ca.get(a, '')

    def simple(self, d):
        """Funciones de una a tres instrucciones, y las que solo pasan a otra."""
        h, n = self.h[d], self.h[d].n
        W = [self.j.palabra(d + 4 * k) for k in range(min(n, 4))]
        if not W or W[0] is None:
            return None
        if h.salta and n <= 3:
            return 'pasa directamente a ' + self.nombra(h.salta)
        if W[0] == 0x4E800020:
            return 'no hace nada (puesto vacío)'
        if n > 3 or W[-1] != 0x4E800020:
            return None
        w = W[0]
        op, rd, ra, v = w >> 26, w >> 21 & 31, w >> 16 & 31, (w & 0xFFFF) - ((w & 0x8000) << 1)
        if n == 2:
            if op == 14 and not ra and rd == 3:
                return 'devuelve %d' % v
            if op == 14 and ra == 3 and rd == 3:
                return 'devuelve dónde está el campo +0x%X' % v
            if (op in CARGAS and rd == 3 or op in (48, 50) and rd == 1) and ra == 3:
                return 'lee el campo +0x%X' % v
            if op in (36, 38, 44, 52, 54) and ra == 3:
                return 'guarda en el campo +0x%X' % v
        return 'lee o cambia un campo'

    def nombra(self, d):
        x = self.j.f.get(d)
        if not x:
            return '%08X' % d
        return bonito(x[1]) if not sin_nombre(x[1]) else '%08X' % d

    def hace(self, d):
        """En palabras, lo que se ve en el código."""
        s = self.simple(d)
        if s:
            return [s]
        h, out = self.h[d], []
        vt = [self.tabla[t][0] for v in h.tablas for t in (v, v - 8) if t in self.tabla]
        nombres = [self.nombra(t) for t in dict.fromkeys(h.llama + ([h.salta] if h.salta else []))]
        suelta = any('operator delete' in n for n in nombres)
        if vt:
            out.append('%s de %s' % ('destruye un objeto' if suelta else 'construye un objeto', vt[-1]))
        if h.cola:
            out.append('manda datos directo a la cola gráfica')
        temas = collections.Counter()
        for n in nombres:
            for r, t in TEMAS:
                if r.search(n):
                    temas[t] += 1
                    break
        out += [t for t, _ in temas.most_common(4) if not (vt and t.startswith('pide o suelta'))]
        if h.casos:
            out.append('elige entre varios casos')
        if h.lista:
            out.append('recorre una lista')
        elif h.lazos:
            out.append('repite algo en %s' % ('un bucle' if h.lazos == 1 else '%d bucles' % h.lazos))
        if h.par * 4 > h.n:
            out.append('cuenta con parejas de decimales')
        elif h.dec * 4 > h.n:
            out.append('sobre todo cuentas con decimales')
        return out or ['%d instrucciones%s' % (h.n, ', sin llamar a nadie' if not nombres else ', casi todo lo hacen otras')]

    def pistas(self, d):
        h, out = self.h[d], []
        quien = self.llaman.get(d, [])
        if quien:
            v = [self.nombra(q) for q in sorted(quien, key=lambda q: q not in self.metodo)]
            out.append('la %s %s%s' % ('llama' if len(quien) == 1 else 'llaman', ', '.join(v[:3]), ' y %d más' % (len(v) - 3) if len(v) > 3 else ''))
        a = [self.nombra(t) for t in dict.fromkeys(h.llama) if t in self.metodo and not re.match(r'__(?:save|restore)_[gf]pr|_(?:save|rest)', self.j.f[t][1])]
        if a:
            out.append('llama a %s%s' % (', '.join(a[:5]), ' y %d más' % (len(a) - 5) if len(a) > 5 else ''))
        tx = [t for t in (self.j.texto(v) for v in dict.fromkeys(h.refs) if v >= 0x80000000) if t]
        if tx:
            out.append('usa los textos ' + ', '.join('«%s»' % t[:40] for t in tx[:3]))
        da = [bonito(self.j.datos[v][1]) for v in dict.fromkeys(h.refs) if v in self.j.datos and not re.match(r'lbl_|@|__vt|jumptable|gap_', self.j.datos[v][1])]
        if da:
            out.append('usa ' + ', '.join(da[:4]))
        return out

    def a_ciegas(self):
        """Adivina las que sí tienen nombre, sin mirarlo. -> {seguridad: [aciertos, intentos]}"""
        r = collections.defaultdict(lambda: [0, 0])
        for d, m in self.metodo.items():
            if d not in self.puestos and d not in self.estado and m in ('__ct', '__dt'):
                continue
            p = self.propone(d)
            if p and p[1]:
                r[p[2]][1] += 1
                r[p[2]][0] += p[1] == m
        return r

    def ficha(self, d):
        tam, n = self.j.f[d]
        _, c, args = legible(n)
        if not sin_nombre(n):
            return bonito(n), '', self.hace(d), self.pistas(d), ''
        p = self.propone(d)
        if p and p[1]:
            nom = {'__ct': p[0].split('::')[-1], '__dt': '~' + p[0].split('::')[-1]}.get(p[1], p[1])
            t, seg, por = (p[0] + '::' if p[0] else '') + nom, p[2], p[3]
        elif p:
            t, seg, por = p[0] + '::?', 'solo la clase', p[3]
        else:
            quien = self.llaman.get(d, [])
            k = c or self.clase_del_archivo(d)
            if len(quien) == 1 and quien[0] in self.metodo:
                t, seg, por = 'parte de ' + self.nombra(quien[0]), 'por quien la llama', 'solo la llama esa'
            else:
                t, seg, por = ('algo de ' + k if k else '?'), 'por su archivo', ''
        pi = self.pistas(d)
        if args:
            pi.insert(0, 'recibe (%s)' % ', '.join(args))
        return t, seg, self.hace(d), pi, por


# ------------------------------------------------------------------ informe --
def lee_registros(rutas):
    c = collections.defaultdict(lambda: [0] * 6)
    for r in rutas:
        with open(r, encoding='utf-8', errors='replace') as fh:
            for l in fh:
                m = PERFIL.fullmatch(l)
                if m:
                    for i, v in enumerate(m[3].split()):
                        c[m[2]][i] += int(v)
    return c


def informe(j, an, cuenta, ciegas, sal, cuantas):
    total = sum(map(sum, cuenta.values()))
    por, zonas, motor = collections.defaultdict(lambda: [0] * 6), collections.defaultdict(lambda: [0] * 6), 0
    for s, v in cuenta.items():
        m = re.match(r'(?:pit_f|func)_([0-9A-F]{8})', s)
        d = j.funcion_en(int(m[1], 16)) if m else None
        if d is None:
            k = ('módulos sin ubicar (falta rel_slots.json)' if m and int(m[1], 16) >= 0x81800000 else 'llamadas a métodos de clases (salto por puntero)' if s == 'pit_texto'
                 else 'rutinas de Pitaya' if s.startswith(('pit_', 'biz_')) else 'motor de la consola (sonido, sistema, cola gráfica)')
            motor += sum(v)
        else:
            k = zona(j.archivo(d))
            por[d] = [a + b for a, b in zip(por[d], v)]
        zonas[k] = [a + b for a, b in zip(zonas[k], v)]
    L = ['En qué se va el hilo del juego: %d muestras.' % total, '',
         '%7s  %-44s %s' % ('', '', 'sobre todo al')]
    for k, v in sorted(zonas.items(), key=lambda x: -sum(x[1])):
        L.append('%6.1f %%  %-44s %s' % (100 * sum(v) / max(1, total), k, PARTES[v.index(max(v))]))
    sn = [d for d in por if sin_nombre(j.f[d][1])]
    L += ['', 'Sin nombre conocido: %d funciones, %.1f %% del tiempo.' % (len(sn), 100 * sum(sum(por[d]) for d in sn) / max(1, total))]
    if ciegas is not None:
        L += ['', 'Cuánto fiarse: la herramienta adivinó a ciegas funciones que sí tienen nombre.']
        for k in ('segura', 'probable', 'dudosa'):
            if ciegas[k][1]:
                L.append('  deducción %-9s acierta %5.1f %% de %d' % (k, 100 * ciegas[k][0] / ciegas[k][1], ciegas[k][1]))

    def pone(d, v):
        tam, n = j.f[d]
        cab = '%5.2f %%  %08X  ' % (100 * sum(v) / max(1, total), d)
        if an is None:
            L.append(cab + (bonito(n) if not sin_nombre(n) else '(sin nombre)') + '   [' + j.archivo(d) + ']')
            return
        t, seg, hace, pistas, por_que = an.ficha(d)
        L.append(cab + t + ('   <- deducción: ' + seg if seg else ''))
        L.append('         %s · %s' % (zona(j.archivo(d)), j.archivo(d)))
        L.append('         ' + '; '.join(hace))
        if seg:
            if por_que:
                L.append('         por qué: ' + por_que)
            L.extend('         ' + p for p in pistas)
    orden = sorted(por, key=lambda d: -sum(por[d]))
    L += ['', '', '== Las que más tiempo gastan', '']
    for d in orden[:cuantas]:
        pone(d, por[d])
    L += ['', '', '== Las que no tienen nombre y gastan tiempo', '']
    for d in [d for d in orden if sin_nombre(j.f[d][1])][:cuantas]:
        pone(d, por[d])
    with open(os.path.join(sal, 'funciones.txt'), 'w', encoding='utf-8', newline='\n') as fh:
        fh.write('\n'.join(L) + '\n')
    return L


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--config', required=True)
    p.add_argument('--dol')
    p.add_argument('--slots')
    p.add_argument('--registro', nargs='*', default=[])
    p.add_argument('--cuantas', type=int, default=150)
    p.add_argument('--una', nargs='*', default=[], metavar='DIRECCIÓN')
    p.add_argument('-o', default='.')
    a = p.parse_args()
    j = Juego(a.config, a.slots, a.dol)
    sn = [d for d in j.orden if sin_nombre(j.f[d][1])]
    print('%d funciones; %d sin nombre (%.0f %%)' % (len(j.f), len(sn), 100 * len(sn) / max(1, len(j.f))), flush=True)
    an = ciegas = None
    if j.seg:
        an = Analisis(j, lambda t: print(t, flush=True))
    else:
        print('sin el código del disco: solo los nombres que ya se conocen')
    if a.una:
        for x in a.una:
            d = j.funcion_en(int(re.sub(r'^(?:pit_f_|func_|0x)', '', x), 16))
            if d is None:
                print('%s: ahí no hay ninguna función conocida' % x)
                continue
            print('\n%08X  %d bytes  %s · %s' % (d, j.f[d][0], zona(j.archivo(d)), j.archivo(d)))
            if an is None:
                print('  ' + bonito(j.f[d][1]))
                continue
            t, seg, hace, pistas, por = an.ficha(d)
            print('  ' + t + ('   (deducción: %s%s)' % (seg, '; ' + por if por else '') if seg else ''))
            print('  ' + '; '.join(hace))
            for q in pistas:
                print('  ' + q)
        return 0
    os.makedirs(a.o, exist_ok=True)
    if an:
        ciegas = an.a_ciegas()
        cu = collections.Counter()
        with open(os.path.join(a.o, 'sin_nombre.tsv'), 'w', encoding='utf-8', newline='\n') as fh:
            fh.write('dirección\tbytes\tarchivo\tdeducción\tseguridad\tqué hace\tpistas\n')
            for d in sn:
                t, seg, hace, pistas, por = an.ficha(d)
                cu[seg] += 1
                fh.write('\t'.join(('%08X' % d, str(j.f[d][0]), j.archivo(d), t, seg, '; '.join(hace), ' | '.join(([por] if por else []) + pistas))) + '\n')
        print('sin nombre, según lo que se pudo deducir: ' + ', '.join('%s %d' % x for x in cu.most_common()))
        for k in ('segura', 'probable', 'dudosa'):
            if ciegas[k][1]:
                print('  a ciegas, la deducción %s acierta %.1f %% de %d' % (k, 100 * ciegas[k][0] / ciegas[k][1], ciegas[k][1]))
    cuenta = lee_registros(a.registro)
    if cuenta:
        L = informe(j, an, cuenta, ciegas, a.o, a.cuantas)
        print('\n' + '\n'.join(L[:L.index('== Las que más tiempo gastan')]).rstrip())
    elif a.registro:
        print('ese registro no trae la tabla del perfil: sale al cerrar el juego con Select + Start')
    return 0


if __name__ == '__main__':
    sys.exit(main())
