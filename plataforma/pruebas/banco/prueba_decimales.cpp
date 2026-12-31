// Compara cada operación de biznaga_decimales.h con la de WiiCompiled, bit a bit, en ARM64.
// Se ejecuta en el emulador del banco (scripts/probar_decimales.sh): deja el resultado en
// RESULTADO y, si algo difiere, la operación y sus entradas.
#include "guest_abi/guest_abi.h"
extern "C" { void* memcpy(void* d,const void* s,size_t n){auto*a=(char*)d;auto*b=(const char*)s;while(n--)*a++=*b++;return d;} void* memset(void* d,int c,size_t n){auto*a=(char*)d;while(n--)*a++=(char)c;return d;} }
#if !defined(MKW_GUEST_FLAT_FIXED_PAGE_SIZE)
namespace GuestFlat { bool g_requiresCheckedAccess=false; }
#endif
// La memoria del juego está donde dicen estas tablas: lo mismo que ve el acceso directo.
namespace MemoryInline { PageEntry g_pageTable[kPageCount]; uintptr_t g_fullPageBias[kPageCount], g_fullReadablePageBias[kPageCount], g_fullWritablePageBias[kPageCount]; const SparseWritablePageTable* g_sparseWritablePageTables[kPageCount]; uint8_t g_deferredReadCoveredPages[kPageCount]; }
static CpuContext C;   // GQR a cero: simple precisión
static constexpr uint32_t P=0x80400010u;
static uint64_t mem(){ return (uint64_t)MemoryInline::FlatRead32(P)<<32|MemoryInline::FlatRead32(P+4); }
static void limpia(){ MemoryInline::FlatWriteRam32(P,0x11223344u); MemoryInline::FlatWriteRam32(P+4,0x55667788u); }
static void crudo(double b){ const uint64_t u=PpcBitCastToU64Inline(b); MemoryInline::FlatWriteRam32(P,(uint32_t)(u>>32)); MemoryInline::FlatWriteRam32(P+4,(uint32_t)u); }
static uint8_t* host(){ return MKW_FLAT_GUEST_BASE+P-8; }
#define LEEN(X) X(pslee,(PPC_PsqLInline<0u,0u>(&C,P))) X(pslee1,(PPC_PsqLInline<1u,0u>(&C,P))) X(psleep,(PPC_PsqLStackInline<0u,0u>(&C,P))) X(psleep1,(PPC_PsqLStackInline<1u,0u>(&C,P))) \
  X(psleeg,(PPC_PsqLGqrInline<0u,1u>(&C,0u,P))) X(psleek,(PPC_PsqLKnownInline<0u,0u,0u>(&C,P))) X(psleekp,(PPC_PsqLKnownStackInline<1u,0u,0u>(&C,P))) X(psleer,(PPC_PsqLResolvedInline<0u,0u>(&C,host(),8u,P))) X(psleer1,(PPC_PsqLResolvedInline<1u,0u>(&C,host(),8u,P)))
#define PONEN(X) X(pspon,(PPC_PsqStInline<0u,0u>(&C,P,b))) X(pspon1,(PPC_PsqStInline<1u,0u>(&C,P,b))) X(psponp,(PPC_PsqStStackInline<0u,0u>(&C,P,b))) X(psponp1,(PPC_PsqStStackInline<1u,0u>(&C,P,b))) \
  X(pspong,(PPC_PsqStGqrInline<0u,1u>(&C,0u,P,b))) X(psponk,(PPC_PsqStKnownInline<1u,0u,0u>(&C,P,b))) X(psponkp,(PPC_PsqStKnownStackInline<0u,0u,0u>(&C,P,b))) X(psponr,(PPC_PsqStResolvedInline<0u,0u>(&C,host(),8u,P,b))) X(psponr1,(PPC_PsqStResolvedInline<1u,0u>(&C,host(),8u,P,b)))
// Las de siempre, antes de que el encabezado cambie los nombres.
#define DE_ANTES(n, args, e) __attribute__((noinline)) static uint64_t n args { return e; }
static uint64_t U(double d){ return PpcBitCastToU64Inline(d); }
#define D3 (double a,double c,double b)
#define D2 (double a,double c,double)
#define TRES(X) X(fmadds,PPC_Fmadds(a,c,b)) X(fmsubs,PPC_Fmsubs(a,c,b)) X(fnmadds,PPC_Fnmadds(a,c,b)) X(fnmsubs,PPC_Fnmsubs(a,c,b)) \
  X(fmuls,PpcFmulsInline(a,c)) X(fadds,(double)PpcForceSingleValueInline(a+b)) X(fsubs,(double)PpcForceSingleValueInline(a-b)) X(fdivs,(double)PpcForceSingleValueInline(a/c)) X(frsp,(double)PpcForceSingleValueInline(b)) \
  X(psmadd,PPC_PsMaddInline(a,c,b)) X(psmsub,PPC_PsMsubInline(a,c,b)) X(psnmadd,PPC_PsNmaddInline(a,c,b)) X(psnmsub,PPC_PsNmsubInline(a,c,b)) \
  X(psmadds0,PPC_PsMadds0Inline(a,c,b)) X(psmadds1,PPC_PsMadds1Inline(a,c,b)) X(psadd,PPC_PsAddInline(a,b)) X(pssub,PPC_PsSubInline(a,b)) X(psmul,PPC_PsMulInline(a,c)) X(psmuls0,PPC_PsMuls0Inline(a,c)) X(psmuls1,PPC_PsMuls1Inline(a,c))
#define X(n,e) DE_ANTES(v_##n, D3, U(e))
TRES(X)
#undef X
#define X(n,e) __attribute__((noinline)) static uint64_t v_##n D3 { crudo(b); return U(e); }
LEEN(X)
#undef X
#define X(n,e) __attribute__((noinline)) static uint64_t v_##n D3 { limpia(); e; return mem(); }
PONEN(X)
#undef X
static uint32_t LEE(uint32_t p){ return MemoryInline::FlatRead32(p); }
__attribute__((noinline)) static uint64_t v_stfs D3 { MemoryInline::FlatWriteFloat32(0x80400000u,b); return LEE(0x80400000u); }
__attribute__((noinline)) static uint64_t v_stfsram D3 { MemoryInline::FlatWriteRamFloat32(0x80400000u,b); return LEE(0x80400000u); }
__attribute__((noinline)) static uint64_t v_stfsps D3 { MemoryInline::FlatWriteFloat32(0x80400000u,PPC_PsToScalarInline(b)); return LEE(0x80400000u); }
#include "biznaga_decimales.h"
#define X(n,e) DE_ANTES(n_##n, D3, U(e))
TRES(X)
#undef X
#define X(n,e) __attribute__((noinline)) static uint64_t n_##n D3 { crudo(b); return U(e); }
LEEN(X)
#undef X
#define X(n,e) __attribute__((noinline)) static uint64_t n_##n D3 { limpia(); e; return mem(); }
PONEN(X)
#undef X
__attribute__((noinline)) static uint64_t n_stfs D3 { MemoryInline::FlatWriteFloat32(0x80400000u,b); return LEE(0x80400000u); }
__attribute__((noinline)) static uint64_t n_stfsram D3 { MemoryInline::FlatWriteRamFloat32(0x80400000u,b); return LEE(0x80400000u); }
__attribute__((noinline)) static uint64_t n_stfsps D3 { MemoryInline::FlatWriteFloat32(0x80400000u, bz_dec::mitad(b)); return LEE(0x80400000u); }
#define X(n,e) {#n,v_##n,n_##n},
static const struct { const char* n; uint64_t (*v)(double,double,double); uint64_t (*w)(double,double,double); } OPS[]={ TRES(X) LEEN(X) PONEN(X) {"stfs",v_stfs,n_stfs},{"stfsram",v_stfsram,n_stfsram},{"stfsps",v_stfsps,n_stfsps} };
#undef X
char RESULTADO[256]; uint64_t CUENTA; uint32_t PARADA;
static uint64_t s=0x9E3779B97F4A7C15ull; static uint64_t R(){ s^=s<<13; s^=s>>7; s^=s<<17; return s*0x2545F4914F6CDD1Dull; }
static double D(uint64_t u){ return PpcBitCastToDoubleInline(u); }
static double dF(uint32_t f){ return (double)PpcBitCastToFloatInline(f); }
static const uint32_t RAROS[]={0,0x80000000u,1,0x007fffffu,0x00800000u,0x00800001u,0x80800000u,0x3f800000u,0xbf800000u,0x7f7fffffu,0x7f800000u,0xff800000u,0x7fc00000u,0xffc12345u,0x7fa00001u,0x34000000u,0x33800000u,0x4b800000u,0x4b7fffffu,0x0d000000u,0x1f800000u,0x20000000u};
static double escalar(int m){ uint64_t r=R();
  switch(m){ case 0: return dF((uint32_t)r); case 1: return dF(((uint32_t)r&0x807fffffu)|((100+(r>>40)%56)<<23)); case 2: return dF(RAROS[r%22]);
    case 3: return D(r); case 4: return D((r&0x800fffffffffffffull)|((uint64_t)(870+(r>>33)%32)<<52)); case 5: return D((r&0x800fffffe0000000ull)|((uint64_t)(1000+(r>>33)%50)<<52)|0x10000000ull);
    case 6: return dF(((uint32_t)r&0x807fffffu)|((55+(r>>40)%20)<<23)); case 7: return D((r&0x800ffffff0000000ull)|((uint64_t)(1010+(r>>33)%30)<<52)|(r&1<<5?0x8000000ull:0)); case 8: return dF((uint32_t)(r&0x80000000u)|0x3f800000u|((r>>40)&7)); default: return dF(((uint32_t)r&0x80ffff00u)|0x3f000000u); } }
static double pareja(int m){ auto L=[&]{ uint64_t r=R(); return m==2?RAROS[r%22]:m==0?(uint32_t)r:(((uint32_t)r&0x807fffffu)|((100+(r>>40)%56)<<23)); }; uint64_t h=L(); return D(h<<32|L()); }
static bool n64(uint64_t u){ return (u<<1)>0xffe0000000000000ull; } static bool n32(uint32_t u){ return (u<<1)>0xff000000u; }
static bool varios(double a,double c,double b,bool ps){ int k=0; for(double d:{a,c,b}) k+=ps?(n32(U(d))||n32(U(d)>>32)):n64(U(d)); return k>1; }
static bool soloNaN(uint64_t x,uint64_t y,bool ps){ if(!ps) return n64(x)&&n64(y); for(int i=0;i<2;i++,x>>=32,y>>=32) if((uint32_t)x!=(uint32_t)y && !(n32(x)&&n32(y))) return false; return true; }
static char* pon(char* p,const char* t){ while(*t)*p++=*t++; return p; }
static char* hex(char* p,uint64_t v){ *p++=' '; for(int i=60;i>=0;i-=4) *p++="0123456789abcdef"[(v>>i)&15]; return p; }
extern "C" void principal(uint32_t vueltas){
  for(auto*t:{MemoryInline::g_fullPageBias,MemoryInline::g_fullReadablePageBias,MemoryInline::g_fullWritablePageBias}) for(uint32_t i=0;i<MemoryInline::kPageCount;i++) t[i]=(uintptr_t)MKW_FLAT_GUEST_BASE+1;
  for(int ni=0;ni<2;ni++){ MkwApplyHostNiMode(ni?4u:0u);
    for(uint32_t v=0;v<vueltas;v++) for(unsigned o=0;o<sizeof OPS/sizeof*OPS;o++){
      const bool ps=OPS[o].n[0]=='p'||OPS[o].n[4]=='p'; uint64_t r=R(); double a,b,c;
      if(ps){ int m=(v%4==0)?2:(v%4==1)?0:1; a=pareja(r&8?m:1); c=pareja(r&16?m:1); b=pareja(r&32?m:1); }
      else { a=escalar(r%10); c=escalar((r>>8)%10); b=escalar((r>>16)%10); if(v%8==0){ b=-(a*c); if(r&1<<20) b=dF(PpcBitCastToU32Inline((float)b)^((r>>30)&3)); }
        // Empates: a*c + b cae a medio camino entre dos simples y lo que se pierde decide.
        if(v%8==1){ const int i=(int)((r>>24)%40)-20,j=(int)((r>>30)%60)-30; const double e=D((uint64_t)(1023+i)<<52),f=D((uint64_t)(1023-24-i+j)<<52),g=D((uint64_t)(1023+j)<<52);
          a=dF(0x3f800001u)*e; c=dF(0x3f7ffffeu)*f; b=dF(0x3f800000u|((uint32_t)(r>>40)&0x7ffffeu)|1u)*g; if(r&1<<20) a=-a; if(r&1<<21) b=-b; if(r&1<<22){ double t=a; a=c; c=t; } }
        // Justo por debajo de 2^-126: antes de redondear es subnormal y después ya no.
        if(v%8==2){ const double m=D(0x380fffffe0000000ull|(R()&0x1fffffffull)); b=r&1<<20?m:-m; a=r&1<<21?0.0:D(0x3800000000000000ull>>(r>>50&1)); if(r&1<<22) a=0; c=1.0; if((r>>23&3)==0){ a=b; b=0; } } }
      uint64_t x=OPS[o].v(a,c,b), y=OPS[o].w(a,c,b); CUENTA++;
      // Con dos operandos NaN gana uno u otro según el orden que elija el compilador, también en
      // WiiCompiled (ppc_isa_float.h lo explica): ahí basta con que los dos resultados sean NaN.
      if(x!=y && varios(a,c,b,ps) && soloNaN(x,y,ps)) continue;
      if(x!=y){ char* p=pon(RESULTADO,"DISTINTO "); p=pon(p,OPS[o].n); p=pon(p,ni?" ni":" ieee"); p=hex(hex(hex(p,U(a)),U(c)),U(b)); p=pon(p," antes"); p=hex(p,x); p=pon(p," ahora"); p=hex(p,y); *p=0; PARADA=1; return; } } }
  pon(RESULTADO,"IGUAL"); PARADA=1; }
