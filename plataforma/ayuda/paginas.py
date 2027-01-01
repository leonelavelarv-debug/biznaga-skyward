"""Genera la ayuda de la RG35XX H sin imágenes ni datos del disco."""
from pathlib import Path
import sys
from PIL import Image, ImageDraw, ImageFont

PAGES = [
    ('Botones a pie', 'MotionPlus es virtual. Usa los botones de la consola.',
     [('A · derecha','Hablar, abrir, recoger, confirmar.'),('B · abajo','Cancela o guarda. Mantén para correr.'),
      ('X · arriba','Lira.'),('L3','Escudo. Corriendo, voltereta.')]),
    ('La espada', 'El stick derecho la mueve despacio y corta si es rápido.',
     [('← → ←','Giro horizontal. ↑ ↓ ↑ es el vertical.'),('R3','Estocada.'),
      ('Arriba','Mantén para el rayo. Luego da un corte.'),('L2 y ↑ ↓ ↑','Remate del enemigo en el suelo.')]),
    ('Cámara y objetivo', 'Suelta el stick derecho antes de volver a la espada.',
     [('L1+derecho','Gira la cámara mientras caminas.'),('L2','Centra la cámara o fija un objetivo.'),
      ('↑','Primera persona y rastreo.'),('↓ / →','Fay / ayuda del juego.')]),
    ('Objetos y mapa', 'Elige con el stick derecho y suelta el botón.',
     [('R2','Mantén para la rueda. Un toque: usar.'),('R1','Mantén para la alforja.'),
      ('Bombas','Arriba y R2 lanza. Abajo y R2, rueda.'),('Start / Select','Inventario / mapa.')]),
    ('Menús, vuelo y salida', 'En cuerdas y enredaderas, el stick derecho balancea y salta.',
     [('Menús','Stick derecho. R1 afina, Y centra.'),('Pelícaro','Izquierdo. A aletea, X ataca, R2 baja.'),
      ('Agua, caída','A bucea, L3 impulso. R2 paravela.'),('Salir','Mantén Select y Start para ir a KNULLI.')])
]

def generar(dest):
    dest.mkdir(parents=True,exist_ok=True)
    laminas(dest,PAGES)

def laminas(dest,PAGES):
    for num,(titulo,sub,items) in enumerate(PAGES,1):
        im=Image.new('RGB',(1280,960),'#102F37')
        d=ImageDraw.Draw(im)
        def text(x,y,s,size,color='#f7f6ed',bold=False,w=590):
            while size>14:
                f=ImageFont.truetype('DejaVuSans'+('-Bold' if bold else '')+'.ttf',size*2)
                if d.textlength(s,font=f)<=w*2: break
                size-=1
            assert d.textlength(s,font=f)<=w*2
            d.text((x*2,y*2),s,font=f,fill=color,anchor='lt')
        mint='#86E5C7'
        text(26,24,'BIZNAGA SKYWARD    /    GUÍA DE CONTROLES',16,mint,True)
        text(552,24,f'0{num} / 0{len(PAGES)}',15,mint,True,80)
        text(24,61,titulo,34,'#ffcf7a',True)
        text(26,111,sub,20)
        for i,(b,desc) in enumerate(items):
            y=150+i*62
            d.rounded_rectangle((48,y*2,1232,(y+54)*2),radius=18,fill='#1e4650')
            text(38,y+16,b,19,mint,True,136)
            text(184,y+16,desc,20,w=417)
        text(25,425,'B   Volver al título',17,'#ffcf7a',True)
        text(241,425,'Cruceta   Anterior / siguiente',16)
        text(526,425,'A   Volver' if num==len(PAGES) else 'A   Seguir',17,mint,True,94)
        im.resize((640,480),getattr(Image,'Resampling',Image).LANCZOS).quantize(128).save(dest/f'pagina-{num}.bmp')

if __name__=='__main__':
    generar(Path(sys.argv[1]))
