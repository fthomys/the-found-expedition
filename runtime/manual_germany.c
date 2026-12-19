#include "d3d.h"
#include "imports.h"
#include "manual.h"
#include "script.h"
#include "widescreen.h"

/* Direct3D calls this with its device right after it made the GPU semaphore. */
void sub_0036B930_enter(void)
{
    d3d_semaphore_created(g_ecx);
}

/* The end of a frame in the main loop. */
void sub_00277300_enter(void)
{
    script_run_calls();
}

/* The shape of the screen, width over height. */
void sub_002AEB10(void)
{
    widescreen_answer();
}

void sub_0029BEA0_enter(void)
{
    widescreen_projection_set();
}

void sub_0028A120_enter(void)
{
    widescreen_projection_set();
}

void sub_00289FD0_enter(void)
{
    widescreen_camera_used(0x0028A120);
}

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    return imports_lookup(va);
}
