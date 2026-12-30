// emular programa.elf VUELTAS [perfil.profraw]
// Ejecuta el banco en Unicorn (ARM64) y cuenta instrucciones, accesos y fallos de una caché de
// código de 32 KB y dos vías, como la del Cortex-A53. Imprime también la huella de la memoria del
// juego: dos compilaciones correctas del mismo código dan la misma. No mide tiempo.
#include <unicorn/unicorn.h>
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned long long u64; typedef unsigned u32;
static u64 I,ML1,LD,ST; static u64 L1[256][2],T1[256][2],t,ult=~0ull; static u64 a0,a1; static unsigned char* vis; static int on;
static void ln(u64 l){ t++; int s=l&255; for(int w=0;w<2;w++) if(L1[s][w]==l+1){T1[s][w]=t;return;} int w=T1[s][0]<=T1[s][1]?0:1; L1[s][w]=l+1;T1[s][w]=t; ML1++; }
static void cod(uc_engine*u,uint64_t a,uint32_t n,void*x){ (void)u;(void)x;(void)n; if(!on) return; I++; if(a-a0<a1) vis[(a-a0)>>2]=1; u64 l=a>>6; if(l!=ult){ult=l;ln(l);} }
static void mem(uc_engine*u,uc_mem_type ty,uint64_t a,int n,int64_t v,void*x){ if(!on) return; if(ty==UC_MEM_READ) LD++; else ST++; }
static bool inv(uc_engine*u,uc_mem_type ty,uint64_t a,int n,int64_t v,void*x){ printf("acceso %d a %llx\n",ty,(u64)a); return false; }
int main(int c,char**v){ FILE*f=fopen(v[1],"rb"); fseek(f,0,2); long n=ftell(f); rewind(f); char*b=malloc(n); fread(b,1,n,f); Elf64_Ehdr*e=(void*)b; Elf64_Phdr*p=(void*)(b+e->e_phoff);
 uc_engine*u; if(uc_open(UC_ARCH_ARM64,UC_MODE_ARM,&u)) return 1; uc_mem_map(u,0x200000,96<<20,UC_PROT_ALL); u64 tls=0; (void)tls;
 for(int i=0;i<e->e_phnum;i++){ if(p[i].p_type==PT_LOAD) uc_mem_write(u,p[i].p_vaddr,b+p[i].p_offset,p[i].p_filesz); if(p[i].p_type==PT_TLS) uc_mem_write(u,0x5f00000+((16+p[i].p_align-1)&~(p[i].p_align-1)),b+p[i].p_offset,p[i].p_filesz); }
 uc_mem_map(u,0x1080000000ull,24<<20,UC_PROT_ALL); uc_mem_map(u,0x7000000,1<<20,UC_PROT_ALL);
 Elf64_Shdr*s=(void*)(b+e->e_shoff); Elf64_Sym*y=0;int ny=0;char*ys=0; for(int i=0;i<e->e_shnum;i++){ if(s[i].sh_type==SHT_SYMTAB){y=(void*)(b+s[i].sh_offset);ny=s[i].sh_size/sizeof*y;ys=b+s[s[i].sh_link].sh_offset;} if((s[i].sh_flags&SHF_EXECINSTR)&&s[i].sh_type==SHT_PROGBITS){ if(!a0) a0=s[i].sh_addr; if(s[i].sh_addr+s[i].sh_size>a0+a1) a1=s[i].sh_addr+s[i].sh_size-a0; } }
 u64 pr=0,np=0,sp_=0; for(int i=0;i<ny;i++){ char*q=ys+y[i].st_name; if(!strcmp(q,"principal"))pr=y[i].st_value; if(!strcmp(q,"SALIDA_PERFIL"))sp_=y[i].st_value; if(!strcmp(q,"N_PERFIL"))np=y[i].st_value; }
 vis=calloc(a1/4+1,1); u64 sp=0x70f0000,lr=0x7000000,tp=0x5f00000; u32 fp=3<<20; uc_reg_write(u,UC_ARM64_REG_CPACR_EL1,&(u64){3<<20}); (void)fp; uc_reg_write(u,UC_ARM64_REG_SP,&sp); uc_reg_write(u,UC_ARM64_REG_LR,&lr); uc_reg_write(u,UC_ARM64_REG_TPIDR_EL0,&tp);
 u64 x0=atoi(v[2]); uc_reg_write(u,UC_ARM64_REG_X0,&x0); uc_hook h,h2,h3; uc_hook_add(u,&h3,UC_HOOK_MEM_INVALID,inv,0,1,0); if(c<5) {uc_hook_add(u,&h,UC_HOOK_CODE,cod,0,1,0); uc_hook_add(u,&h2,UC_HOOK_MEM_READ|UC_HOOK_MEM_WRITE,mem,0,1,0);} on=1;
 uc_err r=uc_emu_start(u,pr,lr,0,0); u64 pc; uc_reg_read(u,UC_ARM64_REG_PC,&pc); if(r){printf("ERROR %s pc %llx\n",uc_strerror(r),pc);return 2;}
 unsigned char*g=malloc(24<<20); uc_mem_read(u,0x1080000000ull,g,24<<20); memset(g+0x16f0000,0,0x10000); u64 k=1469598103934665603ull; for(long i=0;i<24<<20;i++) k=(k^g[i])*1099511628211ull;
 u64 vv=0; long lin=0; for(u64 i=0;i<a1/4;i++) vv+=vis[i]; for(u64 i=0;i<a1/4;i+=16){int q=0;for(int j=0;j<16&&i+j<=a1/4;j++)q|=vis[i+j];lin+=q;}
 printf("memoria %016llx | instr %llu | cargas %llu escrituras %llu | fallos L1I %llu (%.2f por mil) | código tocado %llu KiB en %ld KiB de líneas\n",k,I,LD,ST,ML1,I?1e3*ML1/I:0,vv*4/1024,lin*64/1024);
 if(c>3&&np){ u64 m=0; uc_mem_read(u,np,&m,8); if(m){ char*q=malloc(m); uc_mem_read(u,sp_,q,m); FILE*o=fopen(v[3],"wb"); fwrite(q,1,m,o); fclose(o); fprintf(stderr,"perfil %llu bytes\n",m);} } return 0; }
