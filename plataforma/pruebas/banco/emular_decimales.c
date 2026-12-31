// emular_decimales programa.elf VUELTAS: ejecuta prueba_decimales.cpp en Unicorn (ARM64).
#include <unicorn/unicorn.h>
#include <elf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned long long u64;
int main(int c,char**v){ FILE*f=fopen(v[1],"rb"); fseek(f,0,2); long n=ftell(f); rewind(f); char*b=malloc(n); fread(b,1,n,f); Elf64_Ehdr*e=(void*)b; Elf64_Phdr*p=(void*)(b+e->e_phoff); (void)c;
 uc_engine*u; if(uc_open(UC_ARCH_ARM64,UC_MODE_ARM,&u)) return 1; uc_mem_map(u,0x200000,96<<20,UC_PROT_ALL);
 for(int i=0;i<e->e_phnum;i++){ if(p[i].p_type==PT_LOAD) uc_mem_write(u,p[i].p_vaddr,b+p[i].p_offset,p[i].p_filesz); if(p[i].p_type==PT_TLS) uc_mem_write(u,0x5f00000+((16+p[i].p_align-1)&~(p[i].p_align-1)),b+p[i].p_offset,p[i].p_filesz); }
 uc_mem_map(u,0x1080000000ull,24<<20,UC_PROT_ALL); uc_mem_map(u,0x7000000,1<<20,UC_PROT_ALL);
 Elf64_Shdr*s=(void*)(b+e->e_shoff); u64 pr=0,res=0,cu=0; for(int i=0;i<e->e_shnum;i++) if(s[i].sh_type==SHT_SYMTAB){ Elf64_Sym*y=(void*)(b+s[i].sh_offset); char*ys=b+s[s[i].sh_link].sh_offset; for(u64 j=0;j<s[i].sh_size/sizeof*y;j++){ char*q=ys+y[j].st_name; if(!strcmp(q,"principal"))pr=y[j].st_value; if(!strcmp(q,"RESULTADO"))res=y[j].st_value; if(!strcmp(q,"CUENTA"))cu=y[j].st_value; } }
 u64 sp=0x70f0000,lr=0x7000000,tp=0x5f00000,x0=atoi(v[2]); uc_reg_write(u,UC_ARM64_REG_CPACR_EL1,&(u64){3<<20}); uc_reg_write(u,UC_ARM64_REG_SP,&sp); uc_reg_write(u,UC_ARM64_REG_LR,&lr); uc_reg_write(u,UC_ARM64_REG_TPIDR_EL0,&tp); uc_reg_write(u,UC_ARM64_REG_X0,&x0);
 uc_err r=uc_emu_start(u,pr,lr,0,0); if(r){ u64 pc; uc_reg_read(u,UC_ARM64_REG_PC,&pc); printf("ERROR %s pc %llx\n",uc_strerror(r),pc); return 2; }
 char t[256]={0}; u64 k=0; uc_mem_read(u,res,t,255); uc_mem_read(u,cu,&k,8); printf("%s (%llu comparaciones)\n",t,k); return strcmp(t,"IGUAL")!=0; }
