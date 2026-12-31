#!/usr/bin/env python3
"""Fragmentos ARM64 de prueba con la forma del traductor, a partir de nucleos.c.

  generar.py CLASES CARPETA     ocho funciones por clase, más shards.cmake y orden.txt

Clang compila nucleos.c a ensamblador PowerPC 750 y esto pasa cada instrucción a C++ con
las mismas ayudas que usa WiiCompiled. Sirve para comparar dos formas de compilar el mismo
código, no para estimar la velocidad del juego.
"""
import re,subprocess,sys,os
AQUI=os.path.dirname(os.path.abspath(__file__))
NK=int(sys.argv[1]); OUT=sys.argv[2]; os.makedirs(OUT,exist_ok=True)
NOM=['lista','estado','mover','matriz','choque','despacho','copia','grupo']
AUX={'AUX':0x80005000,'AVISO':0x80005400,'RAIZ':0x80005800}; AUXD={'aux_':'AUX','aviso_':'AVISO','raiz_':'RAIZ'}
def dire(n,k): return 0x80010000+(k-1)*0x2000+NOM.index(n)*0x400
rn=lambda r:'r%s'%r
def lift(name,addr,ls,consts):
    regs=set();fs=set();out=[];tg=set()
    def R(x): regs.add(int(x)); return 'r%d'%int(x)
    def F(x): fs.add(int(x)); return 'f%d'%int(x)
    def ea(o):
        m=re.fullmatch(r'(.+)\((\d+)\)',o); d,b=m[1],int(m[2]); mm=re.fullmatch(r'(\S+)@l',d)
        d=('%du'%(consts[mm[1]]&0xffff) if mm else d)
        if mm: v=consts[mm[1]]&0xffff; d=str(v-65536 if v>=32768 else v)
        return ('(%s + %s)'%(R(b),d) if b else d), b
    ld=lambda n,o:'MemoryInline::FlatRead%s(%s)'%(n,ea(o)[0])
    def st(n,o,v):
        a,b=ea(o); return 'MemoryInline::FlatWrite%s%s(%s, %s);'%('Ram' if b==1 else '',n,a,v)
    WB='@@WB@@'; RL='@@RL@@'
    for l in ls:
        l=l.split('#')[0].strip()
        if not l or (l[0]=='.' and not l.endswith(':')): continue
        if l.endswith(':'):
            t=l[:-1].replace('.','_'); out.append('LAB '+t); continue
        op,_,a=l.partition('\t') if '\t' in l else l.partition(' '); a=[x.strip() for x in a.split(',')] if a.strip() else []
        lab=lambda x:x.replace('.','_')
        W={'lwz':'32','lhz':'16','lbz':'8'}
        if op in W: s='%s = %s;'%(R(a[0]),ld(W[op],a[1]))
        elif op=='lwzu': b=re.search(r'\((\d+)\)',a[1])[1]; e=ea(a[1])[0]; s='{ uint32_t e = %s; %s = MemoryInline::FlatRead32(e); %s = e; }'%(e,R(a[0]),R(b))
        elif op=='lwzx': s='%s = MemoryInline::FlatRead32((%s + %s));'%(R(a[0]),R(a[1]),R(a[2]))
        elif op in('stw','sth','stb'): n={'stw':'32','sth':'16','stb':'8'}[op]; c={'32':'uint32_t','16':'uint16_t','8':'uint8_t'}[n]; s=st(n,a[1],'static_cast<%s>(%s)'%(c,R(a[0])))
        elif op=='stwu': b=re.search(r'\((\d+)\)',a[1])[1]; e=ea(a[1])[0]; s='{ uint32_t e = %s; MemoryInline::FlatWrite%s32(e, %s); %s = e; }'%(e,'Ram' if b=='1' else '',R(a[0]),R(b))
        elif op=='lfs': s='%s.d = PPC_PsFromScalarInline(static_cast<double>(MemoryInline::FlatReadFloat32(%s)));'%(F(a[0]),ea(a[1])[0])
        elif op=='lfsu': b=re.search(r'\((\d+)\)',a[1])[1]; s='{ uint32_t e = %s; %s.d = PPC_PsFromScalarInline(static_cast<double>(MemoryInline::FlatReadFloat32(e))); %s = e; }'%(ea(a[1])[0],F(a[0]),R(b))
        elif op=='lfsux': s='{ uint32_t e = (%s + %s); %s.d = PPC_PsFromScalarInline(static_cast<double>(MemoryInline::FlatReadFloat32(e))); %s = e; }'%(R(a[1]),R(a[2]),F(a[0]),R(a[1]))
        elif op=='lfsx': s='%s.d = PPC_PsFromScalarInline(static_cast<double>(MemoryInline::FlatReadFloat32((%s + %s))));'%(F(a[0]),R(a[1]),R(a[2]))
        elif op=='stfs': s=st('Float32',a[1],'PPC_PsToScalarInline(%s.d)'%F(a[0]))
        elif op=='stfsu': b=re.search(r'\((\d+)\)',a[1])[1]; s='{ uint32_t e = %s; MemoryInline::FlatWriteFloat32(e, PPC_PsToScalarInline(%s.d)); %s = e; }'%(ea(a[1])[0],F(a[0]),R(b))
        elif op=='stfsx': s='MemoryInline::FlatWriteFloat32((%s + %s), PPC_PsToScalarInline(%s.d));'%(R(a[1]),R(a[2]),F(a[0]))
        elif op=='lfd': s='%s.d = MemoryInline::FlatReadFloat64(%s);'%(F(a[0]),ea(a[1])[0])
        elif op=='stfd': s=st('Float64',a[1],F(a[0])+'.d')
        elif op=='mr': s='%s = %s;'%(R(a[0]),R(a[1]))
        elif op=='li': s='%s = %su;'%(R(a[0]),int(a[1])&0xffffffff)
        elif op=='lis':
            m=re.fullmatch(r'(\S+)@ha',a[1]); v=((consts[m[1]]+0x8000)>>16) if m else int(a[1]); s='%s = %du;'%(R(a[0]),(v<<16)&0xffffffff)
        elif op=='addi':
            m=re.fullmatch(r'(\S+)@l',a[2]); v=(consts[m[1]]&0xffff) if m else int(a[2]); v=v-65536 if m and v>=32768 else v; s='%s = (%s + %d);'%(R(a[0]),R(a[1]),v)
        elif op=='addis': s='%s = (%s + %du);'%(R(a[0]),R(a[1]),(int(a[2])<<16)&0xffffffff)
        elif op=='add': s='%s = (%s + %s);'%tuple(map(R,a))
        elif op=='sub': s='%s = (%s - %s);'%tuple(map(R,a))
        elif op=='subf': s='%s = (%s - %s);'%(R(a[0]),R(a[2]),R(a[1]))
        elif op=='neg': s='%s = (0u - %s);'%(R(a[0]),R(a[1]))
        elif op=='mulli': s='%s = (%s * %du);'%(R(a[0]),R(a[1]),int(a[2])&0xffffffff)
        elif op=='mullw': s='%s = (%s * %s);'%tuple(map(R,a))
        elif op=='mulhw': s='%s = static_cast<uint32_t>((static_cast<int64_t>(static_cast<int32_t>(%s)) * static_cast<int32_t>(%s)) >> 32);'%tuple(map(R,a))
        elif op=='mulhwu': s='%s = static_cast<uint32_t>((static_cast<uint64_t>(%s) * %s) >> 32);'%tuple(map(R,a))
        elif op in('or','xor','and'): s='%s = (%s %s %s);'%(R(a[0]),R(a[1]),{'or':'|','xor':'^','and':'&'}[op],R(a[2]))
        elif op in('ori','xori'): s='%s = (%s %s %du);'%(R(a[0]),R(a[1]),'|' if op=='ori' else '^',int(a[2]))
        elif op in('oris','xoris'): s='%s = (%s %s %du);'%(R(a[0]),R(a[1]),'|' if op=='oris' else '^',int(a[2])<<16)
        elif op=='andi.': s='%s = (%s & %du); a0 = static_cast<int32_t>(%s); b0 = 0;'%(R(a[0]),R(a[1]),int(a[2]),R(a[0])); k='s'
        elif op=='andis.': s='%s = (%s & %du); a0 = static_cast<int32_t>(%s); b0 = 0;'%(R(a[0]),R(a[1]),int(a[2])<<16,R(a[0]))
        elif op=='extsb': s='%s = static_cast<uint32_t>(static_cast<int8_t>(%s));'%(R(a[0]),R(a[1]))
        elif op=='extsh': s='%s = static_cast<uint32_t>(static_cast<int16_t>(%s));'%(R(a[0]),R(a[1]))
        elif op=='slwi': s='%s = (%s << %s);'%(R(a[0]),R(a[1]),a[2])
        elif op=='srwi': s='%s = (%s >> %s);'%(R(a[0]),R(a[1]),a[2])
        elif op=='srawi': s='%s = static_cast<uint32_t>(static_cast<int32_t>(%s) >> %s);'%(R(a[0]),R(a[1]),a[2])
        elif op=='slw': s='%s = PpcSlw(%s, %s);'%tuple(map(R,a))
        elif op=='clrlwi': s='%s = (%s & %du);'%(R(a[0]),R(a[1]),0xffffffff>>int(a[2]))
        elif op in('rlwinm','rlwimi'):
            sh,mb,me=map(int,a[2:5]); m=0; i=mb
            while True:
                m|=1<<(31-i)
                if i==me: break
                i=(i+1)&31
            v='std::rotl_(%s, %d)'%(R(a[1]),sh)
            s='%s = (%s & %du);'%(R(a[0]),v,m) if op=='rlwinm' else '%s = ((%s & %du) | (%s & %du));'%(R(a[0]),v,m,R(a[0]),~m&0xffffffff)
        elif op=='fmr': s='%s = %s;'%(F(a[0]),F(a[1]))
        elif op=='fneg': s='%s.d = -%s.d;'%(F(a[0]),F(a[1]))
        elif op in('fadds','fsubs','fmuls','fdivs'): s='%s.d = PPC_PsFromScalarInline(static_cast<double>(PpcForceSingleValueInline(%s.d %s %s.d)));'%(F(a[0]),F(a[1]),{'fadds':'+','fsubs':'-','fmuls':'*','fdivs':'/'}[op],F(a[2]))
        elif op in('fmadds','fmsubs','fnmsubs','fnmadds'): s='%s.d = PPC_PsFromScalarInline(PPC_%s(%s.d, %s.d, %s.d));'%(F(a[0]),op.capitalize(),F(a[1]),F(a[2]),F(a[3]))
        elif op in('cmpwi','cmplwi','cmpw','cmplw','fcmpu'):
            c=a.pop(0) if len(a)==3 else '0'; assert c in '01',l
            if op=='fcmpu': s='fa%s = %s.d; fb%s = %s.d;'%(c,F(a[0]),c,F(a[1]))
            else:
                u='u' if 'l' in op else ''; y=(str(int(a[1]))+('u' if u else '')) if op.endswith('i') else R(a[1])
                s=('ua%s = %s; ub%s = %s;'%(c,R(a[0]),c,y)) if u else 'a%s = static_cast<int32_t>(%s); b%s = static_cast<int32_t>(%s);'%(c,R(a[0]),c,y)
            ty[c]={'fcmpu':'f'}.get(op,'u' if 'l' in op else '')
        elif re.fullmatch(r'b(eq|ne|lt|le|gt|ge)(lr)?',op):
            c=a[0] if len(a)>1 or (a and a[0].isdigit()) else '0'; p=ty.get(c,'')
            q={'eq':'==','ne':'!=','lt':'<','le':'<=','gt':'>','ge':'>='}[op[1:3]]
            cond='(%sa%s %s %sb%s)'%(p,c,q,p,c)
            if p=='f' and op[1:3] in('le','ge'): cond='!(fa%s %s fb%s)'%(c,{'le':'>','ge':'<'}[op[1:3]],c)
            s='if (%s) %s'%(cond,'{ %s return; }'%WB if op.endswith('lr') else 'goto %s;'%lab(a[-1]))
        elif op=='bc':
            bo,bi=int(a[0]),a[1]; assert bo in(4,12),l; n=int(eval(bi.replace('gt','1').replace('lt','0').replace('eq','2').replace('un','3').replace('cr0','0').replace('cr1','1'))) if not bi.isdigit() else int(bi)
            c=str(n//4); p=ty.get(c,''); e='(%sa%s %s %sb%s)'%(p,c,['<','>','=='][n%4],p,c); s='if (%s%s) goto %s;'%('' if bo==12 else '!',e,lab(a[2]))
        elif op=='b':
            s='goto %s;'%lab(a[0]) if a[0][0]=='.' else '%s MKW_STATIC_TRANSLATED_CALL(0x%08Xu, func_%08X, ctx); return;'%(WB,AUX[a[0]],AUX[a[0]])
        elif op=='bl': s='%s MKW_STATIC_TRANSLATED_CALL(0x%08Xu, func_%08X, ctx); %s'%(WB,AUX[a[0]],AUX[a[0]],RL)
        elif op=='bctrl': s='%s InvokeIndirectCpu(ctr, ctx); %s'%(WB,RL)
        elif op=='bctr': s='%s InvokeIndirectCpu(ctr, ctx); return;'%WB
        elif op=='blr': s='%s return;'%WB
        elif op=='mflr': s='%s = lr;'%R(a[0])
        elif op=='mtlr': s='lr = %s;'%R(a[0])
        elif op=='mtctr': s='ctr = %s;'%R(a[0])
        elif op=='bdnz': s='if (--ctr != 0) goto %s;'%lab(a[0])
        elif op=='bdz': s='if (--ctr == 0) goto %s;'%lab(a[0])
        elif op=='nop': continue
        else: raise SystemExit('falta '+l)
        if op in('andi.','andis.'): ty['0']=''
        out.append(s)
    NV=[r for r in sorted(regs)]; wb=' '.join('ctx->gpr[%d] = r%d;'%(r,r) for r in NV)+' '+' '.join('ctx->fpr[%d] = f%d;'%(f,f) for f in sorted(fs)); rl=' '.join('r%d = ctx->gpr[%d];'%(r,r) for r in NV)+' '+' '.join('f%d = ctx->fpr[%d];'%(f,f) for f in sorted(fs))
    usados={x for s in out for x in re.findall(r'goto (\w+);',s)}
    b='extern "C" void func_%08X(CpuContext* MKW_RESTRICT ctx)\n{\n'%addr
    b+=''.join('    uint32_t r%d = ctx->gpr[%d];\n'%(r,r) for r in NV)+''.join('    PPC_FPR f%d = ctx->fpr[%d];\n'%(f,f) for f in sorted(fs))
    b+='    uint32_t lr = ctx->lr, ctr = ctx->ctr; int32_t a0=0,b0=0,a1=0,b1=0; uint32_t ua0=0,ub0=0,ua1=0,ub1=0; double fa0=0,fb0=0,fa1=0,fb1=0;\n'
    for s in out:
        if s.startswith('LAB '): b+= '%s:;\n'%s[4:] if s[4:] in usados else ''
        else: b+='    '+s.replace(WB,wb).replace(RL,rl)+'\n'
    return b+'}\n'
cab='// x\n#include "guest_abi/guest_abi.h"\nnamespace std { static inline uint32_t rotl_(uint32_t v,int s){ return s? (v<<s)|(v>>(32-s)) : v; } }\n#define MKW_STATIC_TRANSLATED_CALL(Target, Entry, Context) do { ApplyRuntimeCallOptions(Target, Context); Entry(Context); } while (false)\n'
decl=''.join('extern "C" void func_%08X(CpuContext* ctx);\n'%d for d in AUX.values())
todas=[]; datos={}
import struct
cz=0x80800000
for k in range(1,NK+1):
    s=subprocess.run(['clang-18','--target=powerpc-unknown-eabi','-mcpu=750','-O2','-ffreestanding','-fno-builtin','-fno-pic','-mhard-float','-fno-jump-tables','-fno-vectorize','-fno-slp-vectorize','-fno-unroll-loops','-DK=%d'%k,'-S',AQUI+'/nucleos.c','-o','-'],capture_output=True,text=True,check=True).stdout
    consts={}
    for m in re.finditer(r'(\.LCPI\w+):\n((?:\t\.long\t.*\n)+)',s):
        consts[m[1]]=cz
        for v in re.findall(r'\.long\t(0x[0-9a-f]+|\d+)',m[2]): datos[cz]=int(v,0); cz+=4
    txt=cab+decl
    for n,cu in re.findall(r'\n(\w+): +# @\w+\n(.*?)\n\.Lfunc_end',s,re.S):
        ty={}
        d=AUX[AUXD[n]] if n in AUXD else dire(n,k)
        txt+='#line 1 "func_%08X.cpp"\n'%d+lift(n,d,cu.split('\n'),consts); todas.append(d)
    open(OUT+'/shard_%03d.cpp'%k,'w').write(txt+'#undef MKW_STATIC_TRANSLATED_CALL\n')
todas.sort()
open(OUT+'/tabla.h','w').write(''.join('extern "C" void func_%08X(CpuContext*);\n'%d for d in todas)+'static const struct{uint32_t d; void(*f)(CpuContext*);} TABLA[]={'+','.join('{0x%08Xu,func_%08X}'%(d,d) for d in todas)+'};\nstatic const struct{uint32_t a,v;} DATOS[]={'+','.join('{0x%08Xu,0x%08Xu}'%x for x in datos.items())+'};\nstatic const int CLASES=%d;\n'%NK)
print(len(todas),'funciones',len(datos),'constantes')
A=os.path.abspath(OUT)
open(OUT+'/shards.cmake','w').write('set(MKW_TRANSLATED_GUEST_REGION 0)\nset(MKW_BASE_COMMON_SHARDS\n'+''.join('  "%s/shard_%03d.cpp"\n'%(A,k) for k in range(1,NK+1))+')\nset(MKW_BASE_PORTABLE_SENSITIVE_SHARDS\n)\n')
open(OUT+'/orden.txt','w').write('# prueba\n'+''.join('func_%08X\n'%d for d in todas))
