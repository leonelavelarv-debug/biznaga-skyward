// El mínimo para ejecutar los fragmentos de prueba sin sistema operativo: memoria del juego
// con objetos inventados, despacho por puntero y un bucle. El perfil de Clang es opcional.
#include "guest_abi/guest_abi.h"
#include "tabla.h"
extern "C" { void* memcpy(void* d,const void* s,size_t n){auto*a=(char*)d;auto*b=(const char*)s;while(n--)*a++=*b++;return d;} void* memset(void* d,int c,size_t n){auto*a=(char*)d;while(n--)*a++=(char)c;return d;} int memcmp(const void*x,const void*y,size_t n){auto*a=(const unsigned char*)x,*b=(const unsigned char*)y;for(;n--;a++,b++)if(*a!=*b)return *a-*b;return 0;} void* memmove(void*d,const void*s,size_t n){auto*a=(char*)d;auto*b=(const char*)s;if(a<b)while(n--)*a++=*b++;else while(n--)a[n]=b[n];return d;} size_t strlen(const char*s){size_t n=0;while(s[n])n++;return n;} }
extern "C" __attribute__((weak)) unsigned long long __llvm_profile_get_size_for_buffer(void); extern "C" __attribute__((weak)) int __llvm_profile_write_buffer(char*);
#if !defined(MKW_GUEST_FLAT_FIXED_PAGE_SIZE)
namespace GuestFlat { bool g_requiresCheckedAccess=false; }
#endif
static uint8_t* G=(uint8_t*)MKW_FLAT_GUEST_BASE;
static void w32(uint32_t a,uint32_t v){v=__builtin_bswap32(v);__builtin_memcpy(G+a,&v,4);} static void w16(uint32_t a,uint16_t v){v=__builtin_bswap16(v);__builtin_memcpy(G+a,&v,2);} static void wf(uint32_t a,float f){uint32_t v;__builtin_memcpy(&v,&f,4);w32(a,v);}
static void (*D[1<<14])(CpuContext*);
extern "C" void func_malo(CpuContext*){ for(;;) __asm__("brk #7"); }
// Despacho por tabla, del tamaño del de Biznaga
extern "C" __attribute__((noinline)) void __wrap__Z17InvokeIndirectCpujP10CpuContext(uint32_t d, CpuContext* c){ uint32_t i=(d-0x80000000u)>>10; D[i&16383](c); }
extern "C" double PPC_Fdivs(double a,double b){return a/b;}
static CpuContext C; char SALIDA_PERFIL[8<<20]; unsigned long long N_PERFIL; uint32_t PARADA;
extern "C" void principal(uint32_t vueltas){
  for(auto&e:D) e=func_malo; for(auto&t:TABLA) D[(t.d-0x80000000u)>>10]=t.f; for(auto&x:DATOS) w32(x.a,x.v);
  const uint32_t VT=0x80900000,OB=0x80A00000; const int M=CLASES*2; uint32_t s=12345+vueltas*7919; auto R=[&]{s=s*1103515245u+12345u;return s>>8;};
  for(int k=1;k<=CLASES;k++){ uint32_t b=0x80010000u+(k-1)*0x2000u; const int o[6]={1,2,3,4,6,1}; for(int i=0;i<6;i++) w32(VT+k*32+i*4,b+o[i]*0x400); }
  for(int i=0;i<M;i++){ uint32_t p=OB+i*0x100,k=i%CLASES+1; w32(p,VT+k*32); w32(p+4,i+1<M&&i%8!=7?p+0x100:0); w32(p+8,i%3?OB+((i*7+3)%M)*0x100:0); w32(p+12,R()&0xff);
    for(int j=0;j<3;j++) wf(p+16+j*4,float(int(R()%400)-200)),wf(p+28+j*4,float(int(R()%20)-10)*.1f),w16(p+40+j*2,R()); w16(p+46,R()%8); w32(p+48,R()%50); for(int j=0;j<12;j++) wf(p+52+j*4,j%5==0?1.f:float(R()%10)*.05f); wf(p+100,10+R()%30); for(int j=0;j<8;j++) w32(p+104+j*4,R()); G[p+136]=R()%5; G[p+137]=R()%10?1:0; w16(p+138,i);}
  CpuContextScope sc(&C);
  for(uint32_t v=0;v<vueltas;v++) for(int i=0;i<M;i++){ uint32_t k=i%CLASES+1,b=0x80010000u+(k-1)*0x2000u; static const int F[4]={5,7,0,2};
    for(int f:F){ C.gpr[1]=0x81700000; C.gpr[3]=OB+i*0x100; C.gpr[4]=v&7; __wrap__Z17InvokeIndirectCpujP10CpuContext(b+f*0x400,&C); } }
  if(__llvm_profile_write_buffer){ N_PERFIL=__llvm_profile_get_size_for_buffer(); __llvm_profile_write_buffer(SALIDA_PERFIL); }
  PARADA=1;
}
