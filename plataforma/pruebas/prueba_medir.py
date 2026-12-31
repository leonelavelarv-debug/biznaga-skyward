#!/usr/bin/env python3
"""Pruebas de plataforma/medir.py con registros inventados que tienen la forma de los reales."""
import contextlib
import importlib.util
import io
import os
import random
import sys
import tempfile
import unittest

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
esp = importlib.util.spec_from_file_location('medir', os.path.join(AQUI, '..', 'medir.py'))
medir = importlib.util.module_from_spec(esp)
esp.loader.exec_module(medir)


def tramo(pasos, dib, l1=41.5, escala=100, salto='encendido', p95=None, sinshader=0., libre=700, imagenes=None, gpu='24.4 ms a 696 MHz'):
    p95 = 1400 / pasos if p95 is None else p95
    im = pasos / 2 if imagenes is None else imagenes
    return f'''[biznaga] {im:.1f} fps (juego {pasos:.1f}/s) | escala {escala} % | dibujo 42.6 ms, swap 0.6, peor 57, p95 entre cuadros 104 | GPU {gpu} | GX 24.3 ms (el juego espera 1.3)
[biznaga] por cuadro: {dib} dibujos, 94880 triángulos, 62.0 pases, 31.0 copias (2.0 evitadas), formatos 2.0 (2.0 evitados), mallas 352 fijas y 0.0 nuevas, 807 KiB, sin shader {sinshader:.1f}
[biznaga] GX por cuadro: 24.1 ms en su hilo y 0.3 en el del juego | el juego espera al hilo 0.0, lee 1.3, recoloca 0.0 | sin imagen 1.0 | 100 medidas de GPU, 0 esperas fallidas
[biznaga] pasos: {pasos:.1f}/s de 30 (66 % de velocidad) | salto {salto}, 100 de 200 imágenes | un paso: mover y apuntar 32.4 ms, solo mover 22.0 | p95 entre pasos {p95:.0f}
[biznaga] lo demás del paso: escena 16.5 ms (sin imagen 0.0), HUD 5.1, huesos 1.3, resto 11.1
[biznaga] CPU por hilo: JUEGO juego 97 %, dibujo 45 %, biznaga-gx 24 % | 1512 MHz, 59 C
[biznaga] memoria: {libre + 5} MB libres (mínimo {libre}), el juego usa 190 (máximo 195)
[biznaga] [cpu] 0.36 instrucciones por ciclo | espera código 44.2 % | traducción de código 1.6 % | fallos L1 código {l1:.2f} | fallos TLB código 0.38 | fallos L1 datos 3.72
'''


def partida(letra, pasos, dib=(620,), escala=100, n=9, semilla=0, fin='código de salida: 0\n', extra='', version='0.2.20', **k):
    a = random.Random(semilla)
    s = f'''== Biznaga Skyward
disco: SOUE01 en /userdata/roms/ports/biznagaskyward/data
env.txt: BIZNAGA_ESCALA={escala}
env.txt: BIZNAGA_SALTO=1
[biznaga] versión {version}
[biznaga] variante de prueba: {letra}-x
[biznaga] páginas de memoria de 4096 bytes
{extra}[ss-pad] modo=pie actor=80a1 accion=0
'''
    for i in range(n * len(dib) + 4):
        d = dib[i % len(dib)] if len(dib) == 1 or i < 4 else dib[(i - 4) // n]
        v = pasos[d] if isinstance(pasos, dict) else pasos
        s += tramo(v * (1 + a.uniform(-.004, .004)), d + a.randint(-5, 5), escala=escala, **k)
    return s + fin


class Medir(unittest.TestCase):
    def corre(self, *textos, que='comparar', mas=()):
        with tempfile.TemporaryDirectory() as t:
            r = []
            for i, x in enumerate(textos):
                r.append(os.path.join(t, f'{i:02}.log'))
                with open(r[-1], 'w', encoding='utf-8') as f: f.write(x)
            viejo, sys.argv = sys.argv, ['medir.py', que, *mas, *r]
            o = io.StringIO()
            try:
                with contextlib.redirect_stdout(o): c = medir.main()
            finally: sys.argv = viejo
        return c, o.getvalue()

    def ab(self, a, b, pares=3, **k):
        o = []
        for i in range(pares):
            x, y = partida('A', a, semilla=i, **k), partida('B', b, semilla=50 + i, **k)
            o += [x, y] if i % 2 == 0 else [y, x]
        return self.corre(*o)

    def test_mejora_clara(self):
        c, o = self.ab(20, 24)
        self.assertEqual(c, 0, o)
        self.assertIn('\nPASA: mejora mediana +20', o)
        self.assertIn('+20.', o)

    def test_mejora_corta(self):
        c, o = self.ab(20, 20.6)
        self.assertEqual(c, 3, o)
        self.assertIn('no llega al 5 %', o)

    def test_iguales_no_pasan(self):
        c, o = self.ab(20, 20)
        self.assertIn(c, (1, 3), o)
        self.assertNotIn('\nPASA', o)

    def test_dos_pares_no_bastan(self):
        c, o = self.ab(20, 26, pares=2)
        self.assertEqual(c, 3, o)
        self.assertIn('hacen falta 3 pares', o)

    def test_una_escena_peor_lo_invalida(self):
        c, o = self.ab({620: 20, 950: 18}, {620: 24, 950: 17}, dib=(620, 950))
        self.assertEqual(c, 1, o)
        self.assertIn('pie 900+: pasos', o)

    def test_menos_imagenes_lo_invalida(self):
        o = []
        for i in range(3): o += [partida('A', 20, semilla=i), partida('B', 24, semilla=9 + i, imagenes=8)]
        c, s = self.corre(*o)
        self.assertEqual(c, 1, s)
        self.assertIn('imagenes -20', s)

    def test_ruido_mayor_que_la_mejora(self):
        o = []
        for i, (a, b) in enumerate(((20, 21.6), (22, 23.8), (20, 21.6))): o += [partida('A', a, semilla=i), partida('B', b, semilla=9 + i)]
        c, s = self.corre(*o)
        self.assertEqual(c, 3, s)
        self.assertIn('no supera lo que A varía sola', s)

    def test_sin_perder_basta_con_no_ir_peor(self):
        def hace(b, **k):
            o = []
            for i in range(3): o += [partida('A', 20, semilla=i), partida('B', b, semilla=9 + i, **k)]
            return self.corre(*o, mas=('--sin-perder',))
        for b, codigo in ((20, 0), (19.7, 0), (22, 0), (19.2, 1)):
            c, s = hace(b)
            self.assertEqual(c, codigo, s)
        self.assertEqual(hace(20, p95=77)[0], 1)   # p95 de 70 a 77: +10 %
        self.assertEqual(hace(20, p95=72)[0], 0)

    def test_ajustes_distintos_no_valen(self):
        c, o = self.corre(partida('A', 20), partida('B', 24, escala=80))
        self.assertEqual(c, 2, o)
        self.assertIn('BIZNAGA_ESCALA=80', o)

    def test_version_o_salto_distintos_no_valen(self):
        self.assertEqual(self.corre(partida('A', 20), partida('B', 24, version='0.2.21'))[0], 2)
        self.assertEqual(self.corre(partida('A', 20), partida('B', 24, salto='apagado'))[0], 2)

    def test_variante_del_registro_no_del_nombre(self):
        c, o = self.corre(partida('A', 20).replace('[biznaga] variante de prueba: A-x\n', ''), partida('B', 24))
        self.assertEqual(c, 2, o)
        self.assertIn('no dice qué variante es', o)

    def test_al_tope_no_cuenta_como_mejora(self):
        c, o = self.ab(30, 30)
        self.assertEqual(c, 3, o)
        self.assertIn('las dos al tope', o)

    def test_cierre_malo_en_b(self):
        for fin, dice in (('código de salida: 139\n', 'código 139'), ('', 'no llegó a cerrarse')):
            o = []
            for i in range(3): o += [partida('A', 20, semilla=i), partida('B', 24, semilla=9 + i, fin=fin if i == 1 else 'código de salida: 0\n')]
            c, s = self.corre(*o)
            self.assertEqual(c, 1, s)
            self.assertIn(dice, s)

    def test_descarta_calentamiento_y_gpu_mala(self):
        x = partida('A', 20, sinshader=2.)
        self.assertEqual(self.corre(x, partida('B', 24))[0], 2)
        with tempfile.NamedTemporaryFile('w', suffix='.log', encoding='utf-8') as f:
            f.write(partida('A', 20, gpu='sin medir'))
            f.flush()
            s = medir.leer(f.name)
        self.assertEqual(len(s['tramos']), 13)
        self.assertNotIn('gpu', s['tramos'][5])

    def test_accesos_malos_solo_si_son_nuevos(self):
        malo = '[memory] WARNING unmapped guest touch: no mapped region for 0x0\n'
        fin = '[memory] shutdown summary: no unmapped guest touches (efb=0)\ncódigo de salida: 0\n'
        for en_a, codigo in (('', 1), (malo, 0)):
            o = []
            for i in range(3): o += [partida('A', 20, semilla=i, extra=en_a, fin=fin), partida('B', 24, semilla=9 + i, extra=malo, fin=fin)]
            c, s = self.corre(*o)
            self.assertEqual(c, codigo, s)

    def test_prueba_automatica_solo_mide_en_el_sitio(self):
        cuerpo = ''.join(tramo(5, 60) for _ in range(6)) + '[guion] en el sitio: mide 160 s\n' + tramo(12, 300) + ''.join(tramo(20, 620) for _ in range(9)) + '[guion] fin\n' + tramo(3, 10)
        with tempfile.NamedTemporaryFile('w', suffix='.log', encoding='utf-8') as f:
            f.write('[ss-pad] modo=pie actor=80a1 accion=0\n' + cuerpo)
            f.flush()
            s = medir.leer(f.name)
        self.assertEqual([t['pasos'] for t in s['tramos']], [20.] * 9)

    def test_cierre_pegado_a_otra_linea(self):
        # Así sale en 12 de los 17 registros reales.
        o = []
        for i in range(3): o += [partida('A', 20, semilla=i), partida('B', 24, semilla=9 + i, fin='[runtime] saliendocódigo de salida: 0\n')]
        self.assertEqual(self.corre(*o)[0], 0)

    def test_resumen(self):
        c, o = self.corre(partida('A', 20), que='resumen')
        self.assertEqual(c, 0)
        self.assertIn('limita: el hilo del juego (97 % ocupado)', o)
        self.assertIn('memoria libre mínima 700 MB', o)


if __name__ == '__main__':
    unittest.main()
