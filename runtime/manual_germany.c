#include "d3d.h"
#include "imports.h"
#include "manual.h"

/* Direct3D calls this with its device right after it made the GPU semaphore. */
void sub_0036B930_enter(void)
{
    d3d_semaphore_created(g_ecx);
}

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    return imports_lookup(va);
}
