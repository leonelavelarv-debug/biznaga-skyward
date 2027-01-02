// Un juego de mentira: una base de actores, hijos, listas y cuentas.
typedef unsigned u32;
extern "C" { void GXBegin(int,int,int); void PSMTXConcat(const float*,const float*,float*); void startSound(int); float sinf_(float); void borra(void*); int strequals(const char*,const char*); }
struct Vec{float x,y,z;};
struct Base { virtual int create(); virtual int execute(); virtual int draw(); virtual int doDelete(); virtual void vacio(); virtual ~Base(); int estado; float m[12]; Vec p; Base* sig; };
int Base::create(){ estado=1; return 1; } int Base::execute(){ p.x+=p.y; p.z*=1.5f; return estado; } int Base::draw(){ GXBegin(1,2,3); return 1; } int Base::doDelete(){ estado=0; return 1; } void Base::vacio(){} Base::~Base(){ estado=9; }
void operator delete(void* p) noexcept { borra(p);} void operator delete(void* p, unsigned long) noexcept { borra(p);}
#define HIJO(N,K) struct N: Base { int q[K]; int create() override; int execute() override; int draw() override; virtual int propio(int); }; \
 int N::create(){ for(int i=0;i<K;i++) q[i]=i*K; return Base::create()+K; } int N::execute(){ startSound(K); for(Base*b=sig;b;b=b->sig) if(b->estado==K) return b->execute(); return K; } int N::draw(){ PSMTXConcat(m,m,m); GXBegin(K,K,K); return K; } int N::propio(int a){ return strequals("archivo" #N ".arc","otro")+a*K; }\
 Base* hace##N(){ return new N; } N g##N;
void* operator new(unsigned long n){ static char z[4096]; static int k; k+=n; return z+k; }
HIJO(Zorro,3) HIJO(Loro,5) HIJO(Tapir,7) HIJO(Ajolote,9)
extern "C" {
void GXBegin(int a,int b,int c){ *(volatile unsigned char*)0xCC008000=a; *(volatile short*)0xCC008000=b+c; }
void PSMTXConcat(const float*a,const float*b,float*c){ for(int i=0;i<12;i++) c[i]=a[i]*b[i]; }
volatile int s; void startSound(int a){ s=a; } void borra(void*p){ s=*(int*)p; } float sinf_(float x){ return x*.5f; }
int strequals(const char*a,const char*b){ while(*a&&*a==*b) a++,b++; return *a==*b; }
int campo(Base*b){ return b->estado; } int siete(){ return 7; }
int cuentaA(int*p,int n){ int t=0; for(int i=0;i<n;i++) t+=p[i]*3^i; s=t; return t+n*5; } int cuentaB(int*p,int n){ int t=0; for(int i=0;i<n;i++) t+=p[i]*3^i; s=t; return t+n*5; }
int casos(int k){ switch(k){case 0:s=5;return 1;case 1:s=8;return 9;case 2:startSound(2);return 4;case 3:s=1;return 77;case 4:s=2;return 5;case 5:return s;case 6: s=12; return 1;} return 0; }
int atexit(void(*)()){return 0;} void _start(){ gZorro.execute(); casos(s); campo(&gLoro); siete(); cuentaA((int*)&s,1); cuentaB((int*)&s,1); }
}
extern "C" {
struct Puntero { int a, b; void (*f)(); };
void iniA(){ s=11; } void ejeA(){ s=12; } void finA(){ s=13; } void iniB(){ s=21; } void ejeB(){ s=22; } void finB(){ s=23; }
static const Puntero PA1={0,-1,iniA},PA2={0,-1,ejeA},PA3={0,-1,finA},PB1={0,-1,iniB},PB2={0,-1,ejeB},PB3={0,-1,finB};
__attribute__((optnone)) void Estado(const char* n,const Puntero*i,const Puntero*e,const Puntero*f){ s=n[0]+i->a+e->a+f->a; }
void __sinit_prueba(){ Estado("Zorro::StateID_Espera",&PA1,&PA2,&PA3); Estado("Zorro::StateID_Ataca",&PB1,&PB2,&PB3); }
}
