# ELF de plataforma/pruebas/identificar.cpp -> DOL, symbols.txt y splits.txt como los del estudio del juego.
#   identificar_dol.py carpeta con el j.elf, carpeta de salida, nombres que se ocultan
import subprocess,re,struct,sys,os
E=sys.argv[1]+'/j.elf'
nm=subprocess.run(['llvm-nm','-S',E],capture_output=True,text=True).stdout
def cw(n):
    m=re.match(r'_ZN(\d+)([A-Za-z]+)',n)
    if m:
        L=int(m[1]); r=n[3+len(m[1]):]; c=r[:L]; r=r[L:]
        if r[:2] in('C2','C1'): return '__ct__%d%sFv'%(L,c)
        if r[0]=='D': return ('__dt__%d%sFv' if r[1]!='0' else 'borrar__%d%sFv')%(L,c)
        k=re.match(r'(\d+)',r); q=int(k[1]); return '%s__%d%sF%s'%(r[len(k[1]):][:q],L,c,r[len(k[1])+q+1:] or 'v')
    m=re.match(r'_ZTV(\d+)(\w+)',n)
    if m: return '__vt__'+m[1]+m[2]
    return {'_Znwm':'__nw__FUl','_ZdlPv':'__dl__FPv','_ZdlPvm':'__dl__FPvUl'}.get(n,re.sub(r'^_Z(\d+)(\w+?)v$',r'\2__Fv',n))
S=[]
for l in nm.split('\n'):
    p=l.split()
    if len(p)==4: S.append((int(p[0],16),int(p[1],16),p[2],cw(p[3])))
ocultas=set(sys.argv[3:]); out=sys.argv[2]; os.makedirs(out,exist_ok=True); verdad={}
with open(out+'/symbols.txt','w') as f:
    for a,z,t,n in sorted(S):
        if t.lower()=='t':
            q=n
            if n in ocultas: q='fn_%08X'%a; verdad[a]=n
            f.write('%s = .text:0x%08X; // type:function size:0x%X\n'%(q,a,z))
        else: f.write('%s = .data:0x%08X; // type:object size:0x%X\n'%(n,a,z))
T=[a for a,z,t,n in S if t.lower()=='t']; 
open(out+'/splits.txt','w').write('Sections:\n\t.text       type:code align:16\n\nd/a/obj/d_a_prueba.cpp:\n\t.text       start:0x%08X end:0x%08X\n'%(min(T),max(a+z for a,z,t,n in S if t.lower()=='t')))
import json; json.dump({'%08X'%k:v for k,v in verdad.items()},open(out+'/verdad.json','w'))
secs=[]
for l in subprocess.run(['llvm-readelf','-S','-W',E],capture_output=True,text=True).stdout.split('\n'):
    m=re.match(r'\s*\[\s*\d+\]\s+(\.\w+)\s+PROGBITS\s+(\w+)\s+(\w+)\s+(\w+)',l)
    if m and m[1] in('.text','.rodata','.data','.init_array','.ctors'): secs.append((m[1],int(m[2],16),int(m[3],16),int(m[4],16)))
b=open(E,'rb').read(); h=bytearray(0x100); body=b''; i=[0,7]
for n,a,o,z in secs:
    k=0 if n=='.text' else 1; s=i[k]; i[k]+=1
    struct.pack_into('>I',h,4*s,0x100+len(body)); struct.pack_into('>I',h,0x48+4*s,a); struct.pack_into('>I',h,0x90+4*s,z); body+=b[o:o+z]+b'\0'*(-z%32)
open(out+'/j.dol','wb').write(h+body)
