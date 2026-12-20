#include "credit.h"
#include "d3d.h"
#include "imports.h"
#include "manual.h"
#include "menu.h"
#include "script.h"
#include "startup.h"
#include "widescreen.h"

/* Direct3D calls this with its device right after it made the GPU semaphore. */
void sub_0036E4D0_enter(void)
{
    d3d_semaphore_created(g_ecx);
}

static const MenuAddresses menu = {
    .hash_name = 0x0030A140, .read_value = 0x002AEBA0, .write_value = 0x002AEC60, .values = 0x00480E50,
    .ink = 0x0047FB00, .ink_alpha = 0x004603F4
};

/* The end of a frame in the main loop. */
void sub_00279A00_enter(void)
{
    script_run_calls();
    menu_frame(&menu);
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

void sub_00290840(void)
{
    menu_find_record();
}

void sub_002AF100(void)
{
    menu_read_value(&menu);
}

void sub_002AF1A0(void)
{
    menu_write_value(&menu);
}

void sub_0012AA40_enter(void)
{
    menu_choice_made();
}

void sub_000D9C70_enter(void)
{
    menu_command();
}

void sub_000C6020_enter(void)
{
    startup_step();
}

void sub_0006C1A0_enter(void)
{
    startup_title();
}

/* Built without a game there is no body to wrap. */
#ifndef FE_WITHOUT_GAME
static const CreditAddresses credit = {
    .draw = 0x002B09E0, .set_size = 0x002AFDE0, .rebind = 0x002AFFD0,
    .measure = 0x002B0760, .screen = 0x00480F60
};

extern void sub_0006C860_gen(void);

/* The title screen draws itself and the main menu; the credit goes on top. */
void sub_0006C860(void)
{
    const uint32_t title = g_ecx, context = MEM32(g_esp + 4);

    sub_0006C860_gen();
    credit_draw(&credit, title, context);
}
#endif

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    return imports_lookup(va);
}
