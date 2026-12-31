// Compara cada acceso de biznaga_direcciones.h con el de WiiCompiled, en ARM64: mismos bytes en
// memoria, mismo valor leído y mismas llamadas hacia la GPU. Las direcciones salen de cada zona de
// la Wii y, sobre todo, de los bordes de los registros de la GPU, que aquí no existen: guardar en
// ellos por el camino rápido detiene el emulador. Se ejecuta con scripts/probar_direcciones.sh.
#include "guest_abi/guest_abi.h"
extern "C" { void* memcpy(void* d,const void* s,size_t n){auto*a=(char*)d;auto*b=(const char*)s;while(n--)*a++=*b++;return d;} void* memset(void* d,int c,size_t n){auto*a=(char*)d;while(n--)*a++=(char)c;return d;} }
extern "C" { char RESULTADO[256]; uint64_t CUENTA; volatile int PARADA; }
namespace MemoryInline { PageEntry g_pageTable[kPageCount]; uintptr_t g_fullPageBias[kPageCount], g_fullReadablePageBias[kPageCount], g_fullWritablePageBias[kPageCount]; const SparseWritablePageTable* g_sparseWritablePageTables[kPageCount]; uint8_t g_deferredReadCoveredPages[kPageCount]; }
static CpuContext C;
static uint64_t LLAMADAS;   // resumen de lo que llega al camino de la GPU
static void apunta(int que,uint32_t p,uint64_t v){ LLAMADAS=(LLAMADAS^(uint64_t(que)<<56)^p^(v*0x9E3779B97F4A7C15ull))*0x100000001B3ull+1; }
namespace MemoryInline {
void Write8Slow(uint32_t p,uint8_t v){ apunta(1,p,v); } void Write16Slow(uint32_t p,uint16_t v){ apunta(2,p,v); } void Write32Slow(uint32_t p,uint32_t v){ apunta(4,p,v); }
void WriteFloat32Slow(uint32_t p,double v){ apunta(5,p,PpcBitCastToU64Inline(v)); } void WriteFloat64Slow(uint32_t p,double v){ apunta(8,p,PpcBitCastToU64Inline(v)); }
}
static double dd(uint64_t u){ return PpcBitCastToDoubleInline(u); } static uint64_t uu(double d){ return PpcBitCastToU64Inline(d); }
static uint64_t fu(float f){ return PpcBitCastToU32Inline(f); }
using namespace MemoryInline;
#define NS(X) X(0) X(1) X(2) X(4) X(6) X(8) X(12) X(124) X(256) X(2047) X(4088) X(4096) X(16380) X(32764) X(32767) X(-1) X(-4) X(-8) X(-28) X(-256) X(-257) X(-4096) X(-32768)
#define PRUEBAS(Y) \
  Y(lbz,0,FlatRead8(A)) Y(lhz,0,FlatRead16(A)) Y(lwz,0,FlatRead32(A)) Y(lfs,0,fu(FlatReadFloat32(A))) Y(lfd,0,uu(FlatReadFloat64(A))) \
  Y(stb,1,(FlatWrite8(A,(uint8_t)v),0)) Y(sth,1,(FlatWrite16(A,(uint16_t)v),0)) Y(stw,1,(FlatWrite32(A,(uint32_t)v),0)) Y(stfs,1,(FlatWriteFloat32(A,dd(v)),0)) Y(stfd,1,(FlatWriteFloat64(A,dd(v)),0)) \
  Y(stbr,0,(FlatWriteRam8(A,(uint8_t)v),0)) Y(sthr,0,(FlatWriteRam16(A,(uint16_t)v),0)) Y(stwr,0,(FlatWriteRam32(A,(uint32_t)v),0)) Y(stfsr,0,(FlatWriteRamFloat32(A,dd(v)),0)) Y(stfdr,0,(FlatWriteRamFloat64(A,dd(v)),0)) \
  Y(psql,0,uu(PPC_PsqLInline<0u,0u>(&C,A))) Y(psql1,0,uu(PPC_PsqLInline<1u,0u>(&C,A))) Y(psqlp,0,uu(PPC_PsqLStackInline<0u,0u>(&C,A))) Y(psqlg,0,uu(PPC_PsqLGqrInline<0u,1u>(&C,0u,A))) Y(psqlk,0,uu(PPC_PsqLKnownInline<0u,0u,0u>(&C,A))) \
  Y(psqst,0,(PPC_PsqStInline<0u,0u>(&C,A,dd(v)),0)) Y(psqst1,0,(PPC_PsqStInline<1u,0u>(&C,A,dd(v)),0)) Y(psqstp,0,(PPC_PsqStStackInline<0u,0u>(&C,A,dd(v)),0)) Y(psqstg,0,(PPC_PsqStGqrInline<0u,1u>(&C,0u,A,dd(v)),0)) Y(psqstk,0,(PPC_PsqStKnownInline<0u,0u,0u>(&C,A,dd(v)),0))
typedef uint64_t F(uint32_t,uint64_t);
struct Op { const char* n; bool gpu; int d; bool pila; F* antes; F* ahora; };
// Las de siempre.
#define Y(n,g,e) template <int N> __attribute__((noinline)) uint64_t v_##n(uint32_t r,uint64_t v){ const uint32_t A=r+(uint32_t)N; return (uint64_t)(e); }
PRUEBAS(Y)
#undef Y
#include "biznaga_direcciones.h"
#define Y(n,g,e) template <int N,bool P> __attribute__((noinline)) uint64_t n_##n(uint32_t r,uint64_t v){ const bz_mem::D<N,P> A{r}; return (uint64_t)(e); } \
  __attribute__((noinline)) uint64_t x_##n(uint32_t A,uint64_t v){ return (uint64_t)(e); }
PRUEBAS(Y)
#undef Y
#define X(N) Y1(N)
#define Y(n,g,e) {#n,g,ND,false,v_##n<ND>,n_##n<ND,false>},{#n,false,ND,true,v_##n<ND>,n_##n<ND,true>},
template <int ND> struct Lista { static const Op ops[]; static const int cuantas; };
template <int ND> const Op Lista<ND>::ops[]={ PRUEBAS(Y) };
template <int ND> const int Lista<ND>::cuantas=sizeof(ops)/sizeof*ops;
#undef Y
#undef X
#define Y(n,g,e) {#n,g,0,false,v_##n<0>,x_##n},   // sin desplazamiento a la vista
static const Op SUELTAS[]={ PRUEBAS(Y) };
#undef Y
static uint64_t s=0x9E3779B97F4A7C15ull; static uint64_t R(){ s^=s<<13; s^=s>>7; s^=s<<17; return s*0x2545F4914F6CDD1Dull; }
static char* pon(char* p,const char* t){ while(*t)*p++=*t++; return p; }
static char* hex(char* p,uint64_t v){ *p++=' '; for(int i=60;i>=0;i-=4) *p++="0123456789abcdef"[(v>>i)&15]; return p; }
// Zonas con memoria en el emulador, y la ventana de la GPU, sin ella.
static const uint32_t ZONA[]={0x80000000u,0x80400000u,0x817f0000u,0x90000000u,0x93ff0000u,0x97ff0000u,0xc0000000u,0xd0000000u,0xe0000000u,0xcbff0000u,0xce000000u};
static uint32_t final_(bool gpu,uint64_t r){
  if(gpu && (r&3)==0) return 0xcc000000u+(uint32_t)(r>>8&0x1ffffffu);                         // dentro
  if(gpu && (r&3)==1) return (r&4?0xcc000000u:0xcdfffff0u)+(uint32_t)(r>>8&15);                // en los bordes
  uint32_t z=ZONA[(r>>3)%11], o=(uint32_t)(r>>40&0xffff); if(o<16) o=16; if(o>0xffe0) o=0xffe0;
  if((r&0xf00)==0){ if(z==0xcbff0000u) o=0xfff8-(o&15); else if(z==0xce000000u) o=o&15; }      // pegado a la ventana
  return z+o; }
static bool enGpu(uint32_t p){ return (p&0xfe000000u)==0xcc000000u; }
static uint64_t valor(uint64_t r){ if(r%5==0) return r; uint32_t a=(uint32_t)(R()&0x807fffffu)|((60+(R()>>40)%140)<<23); if(r%5==1) return uu((double)PpcBitCastToFloatInline(a)); if(r%5==2) return (r&0xffffffff00000000ull)|a; if(r%5==3) return ((uint64_t)a<<32)|0x3f800000u; return 0; }
static bool prueba(const Op& o){
  const uint32_t p=final_(o.gpu,R()), r=p-(uint32_t)o.d; const uint64_t v=valor(R());
  if((uint64_t)(uint32_t)r+(int64_t)o.d!=(uint64_t)p) return true;   // da la vuelta: no es un acceso válido
  const bool g=enGpu(p); uint32_t w=(p&~7u)-8; if(w<(p&~0xffffu)||w>p) w=p&~0xffffu; if(w>(p|0xffffu)-31) w=(p|0xffffu)-31; uint8_t* h=MKW_FLAT_GUEST_BASE+w;
  uint8_t ini[32],a[32]; const bool mem=!g;
  if(mem) for(int i=0;i<32;i++) h[i]=ini[i]=(uint8_t)(R()>>32);
  if(mem && (R()&7)==0) for(int i=0;i<32;i++) h[i]=ini[i]=i&3?0:0x7f;   // casi NaN
  LLAMADAS=0; const uint64_t x=o.antes(r,v), lx=LLAMADAS;
  if(mem) for(int i=0;i<32;i++) a[i]=h[i],h[i]=ini[i];
  LLAMADAS=0; const uint64_t y=o.ahora(r,v), ly=LLAMADAS;
  bool igual=x==y && lx==ly && (!g || lx!=0); if(mem) for(int i=0;i<32;i++) igual&=a[i]==h[i];
  CUENTA++; if(igual) return true;
  char* q=pon(RESULTADO,"DISTINTO "); q=pon(q,o.n); q=pon(q,o.pila?" pila":""); q=hex(hex(hex(hex(hex(q,(uint32_t)o.d),r),v),x),y); *q=0; PARADA=1; return false; }
template <int N> static bool tanda(){ for(int i=0;i<Lista<N>::cuantas;i++) if(!prueba(Lista<N>::ops[i])) return false; return true; }
// La dirección final es la misma para cualquier registro, y lo que toca la GPU siempre se nota.
template <int N> static bool cuentas(){ for(int k=0;k<8;k++){ uint64_t q=R(); uint32_t r=(k&1)?(uint32_t)q:final_(true,q)-(uint32_t)N+(uint32_t)(q>>60)-8; if(k==7) r=(uint32_t)(q>>50); const uint32_t p=r+(uint32_t)N; const bz_mem::D<N> d{r}; const bz_mem::D<N,true> e{r};
    const bool vuelta=(uint64_t)r+(int64_t)N!=(uint64_t)p; CUENTA++; bool ok=(uint32_t)d==p;
    if(!vuelta) ok&=sitio(d)==MKW_FLAT_GUEST_BASE+p && sitio(e)==MKW_FLAT_GUEST_BASE+p;
    if(N<0) ok&=sitio(d)==MKW_FLAT_GUEST_BASE+p;                                                  // puntero nulo: donde siempre
    if(!vuelta && enGpu(p)) ok&=quizaGpu(d); if(!vuelta && (enGpu(p)||enGpu(p+7))) ok&=cercaGpu(d);
    for(uint32_t z:ZONA) if(z!=0xcbff0000u && z!=0xce000000u) ok&=!quizaGpu(bz_mem::D<0>{z+(uint32_t)(q&0xffff)});   // la RAM nunca da el rodeo
    if(!ok){ char* t=pon(RESULTADO,"DISTINTO cuentas"); t=hex(hex(t,(uint32_t)N),r); *t=0; PARADA=1; return false; } } return true; }
extern "C" void principal(uint32_t vueltas){
  for(auto*t:{g_fullPageBias,g_fullReadablePageBias,g_fullWritablePageBias}) for(uint32_t i=0;i<kPageCount;i++) t[i]=(uintptr_t)MKW_FLAT_GUEST_BASE+1;
  for(int ni=0;ni<2;ni++){ MkwApplyHostNiMode(ni?4u:0u);
    for(uint32_t v=0;v<vueltas;v++){
#define X(N) if(!tanda<N>()||!cuentas<N>()) return;
      NS(X)
#undef X
      for(const Op& o:SUELTAS) if(!prueba(o)) return; } }
  pon(RESULTADO,"IGUAL"); PARADA=1; }
