#include "d3d.h"
#include "imports.h"
#include "manual.h"
#include "script.h"
#include "widescreen.h"

/* Direct3D calls this with its device right after it made the GPU semaphore. */
void sub_0036E4D0_enter(void)
{
    d3d_semaphore_created(g_ecx);
}

/* The end of a frame in the main loop. */
void sub_00279A00_enter(void)
{
    script_run_calls();
}

/* The shape of the screen, width over height. */
void sub_002B1210(void)
{
    widescreen_answer();
}

void sub_0029E5A0_enter(void)
{
    widescreen_projection_set();
}

void sub_0028C820_enter(void)
{
    widescreen_projection_set();
}

void sub_0028C6D0_enter(void)
{
    widescreen_camera_used(0x0028C820);
}

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    return imports_lookup(va);
}
