// La tabla de funciones por dirección del ejecutable, en su propio archivo como allí: el
// enlazador también manda sus entradas al desvío. InvokeIndirectCpu es la del runtime.
#include "guest_abi/cpu_context.h"
#include <cstdint>
#include <cstdlib>
extern "C" void func_8007EAD0(CpuContext*);
extern "C" void func_8007F6B0(CpuContext*);
extern "C" void func_8007FE10(CpuContext*);
extern "C" void func_80082020(CpuContext*);
void InvokeIndirectCpu(uint32_t dir, CpuContext* c) {
    static const struct { uint32_t dir; void (*f)(CpuContext*); } tabla[] = {
        {0x8007EAD0, func_8007EAD0}, {0x8007F6B0, func_8007F6B0}, {0x8007FE10, func_8007FE10}, {0x80082020, func_80082020}};
    for (auto& t : tabla) if (t.dir == dir) return t.f(c);
    std::abort();
}
