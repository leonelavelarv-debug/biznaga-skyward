// Funciones con la forma de las de un juego: listas, estados, movimiento, matrices, choques,
// llamadas por puntero y copias. Se compilan a PowerPC 750 y generar.py las pasa al estilo
// del traductor. No hay nada del juego aquí. K hace de cada copia una función distinta.
typedef unsigned u32; typedef int s32; typedef unsigned short u16; typedef short s16; typedef unsigned char u8; typedef float f32;
typedef struct Nodo Nodo; typedef struct { void (*f[6])(Nodo*, s32); } Vt;
typedef struct { f32 x,y,z; } V3; typedef struct { f32 m[3][4]; } M34;
struct Nodo { Vt* vt; Nodo* sig; Nodo* hijo; u32 flags; V3 pos; V3 vel; s16 ang[3]; u16 est; s32 cont; M34 mtx; f32 rad; u32 datos[8]; u8 tipo; u8 vivo; u16 id; };
extern s32 AUX(Nodo*, s32); extern void AVISO(Nodo*, u32); extern f32 RAIZ(f32);
#ifndef K
#define K 1
#endif
void lista(Nodo* n, s32 p){ s32 t=0; while(n){ if(n->flags&(1u<<(K&7))){ n->cont+=p; t+=n->cont; } else if(n->vivo==0){ AVISO(n,K); n->flags=0; } if(n->est==K+900){ n->est=0; n->cont=0; n->datos[1]=n->datos[2]^n->datos[3]; n->datos[4]+=K; AVISO(n,1);} n=n->sig; } if(t<-1000000) AVISO(0,t); }
void estado(Nodo* n, s32 p){ switch((n->est+p)&7){ case 0: n->cont++; if(n->cont>K*100) n->est=1; break; case 1: n->ang[0]+=K; n->ang[1]-=K*3; n->est=2; break; case 2: if(n->flags&0x100){ n->vel.x=0; n->vel.y=0; n->vel.z=0; n->flags&=~0x100u;} n->est=3; break; case 3: n->datos[0]=n->datos[1]+n->datos[2]; n->est=(u16)(n->cont&3); break; case 4: AVISO(n,4); n->est=0; break; case 5: n->datos[5]=K; n->datos[6]=K*7; n->est=0; break; case 6: n->tipo^=1; n->est=4; break; default: n->est=0; n->id+=K; } }
void mover(Nodo* n, s32 p){ if(!n->vivo) return; n->pos.x+=n->vel.x; n->pos.y+=n->vel.y; n->pos.z+=n->vel.z; n->vel.y-=0.25f*K; if(n->pos.y<-500.0f*K){ n->pos.y=-500.0f*K; n->vel.y=0; n->flags|=2; AVISO(n,2);} if(n->vel.y<-60.0f) n->vel.y=-60.0f; n->ang[1]+=(s16)(p*K); n->mtx.m[0][3]=n->pos.x; n->mtx.m[1][3]=n->pos.y; n->mtx.m[2][3]=n->pos.z; }
void matriz(Nodo* n, s32 p){ Nodo* h=n->hijo; if(!h) return; M34 r; for(int i=0;i<3;i++) for(int j=0;j<4;j++){ f32 s=n->mtx.m[i][0]*h->mtx.m[0][j]+n->mtx.m[i][1]*h->mtx.m[1][j]+n->mtx.m[i][2]*h->mtx.m[2][j]; if(j==3) s+=n->mtx.m[i][3]; r.m[i][j]=s*0.5f; } for(int i=0;i<3;i++) for(int j=0;j<4;j++) h->mtx.m[i][j]=r.m[i][j]; h->datos[7]=p+K; }
void choque(Nodo* a, s32 p){ Nodo* b=a->sig; s32 c=0; while(b&&c<6){ f32 dx=a->pos.x-b->pos.x, dy=a->pos.y-b->pos.y, dz=a->pos.z-b->pos.z; f32 d=dx*dx+dy*dy+dz*dz, r=a->rad+b->rad; if(d<r*r){ if(d>0.0001f){ f32 q=RAIZ(d); a->vel.x+=dx*q*0.01f; b->vel.x-=dx*q*0.01f; a->flags|=4; b->flags|=4; if(AUX(b,K)>100000) AVISO(b,9); } else { a->pos.y+=1; } } b=b->sig; c++; } a->cont+=c; }
void despacho(Nodo* n, s32 p){ s32 i=(n->tipo+p)%5; if(n->flags&0x80000000u){ AVISO(n,77); return; } n->vt->f[i](n,p+1); if(n->hijo && (n->flags&8)) n->hijo->vt->f[(i+1)%5](n->hijo,p); n->datos[3]=i; }
void copia(Nodo* n, s32 p){ Nodo* h=n->hijo; if(!h||h==n) return; for(int i=0;i<8;i++){ u32 v=n->datos[i]; if(v&1) h->datos[i]=(v>>1)+K; else h->datos[i]=v*3; } h->ang[0]=n->ang[0]; h->ang[1]=n->ang[1]; h->ang[2]=(s16)(n->ang[2]+p); h->id=n->id; }
void grupo(Nodo* n, s32 p){ s32 a=AUX(n,p), b=0; if(a>50) b=AUX(n->sig?n->sig:n,a&31); else if(a<-50){ AVISO(n,a); b=1; } n->cont=(a+b)&0xffff; if(n->sig&&n->sig->vivo) n->sig->flags|=1u<<(K&3); if(((u32)n->cont%97)==K%97) { n->est=6; } n->vt->f[5](n,b); }
#if K==1
s32 aux_(Nodo* n, s32 p){ s32 h=p*31; for(int i=0;i<4;i++){ h^=(s32)n->datos[i]; h=(h<<5)+(h>>3)+i; if(h==0x1234567) n->flags|=0x40; } if(n->rad<0) return -h; return (h>>9); }
void aviso_(Nodo* n, u32 m){ if(!n){ return; } n->datos[(m&3)+4]+=m; if(m==0xdeadbeef){ n->cont=0; n->est=0; n->flags=0; n->ang[0]=0;} }
f32 raiz_(f32 x){ f32 y=x>1.0f?1.0f/(x*0.5f+0.5f):1.0f; for(int i=0;i<3;i++) y=y*(1.5f-0.5f*x*y*y); return y; }
#endif
