#include "credit.h"
#include "d3d.h"
#include "imports.h"
#include "manual.h"
#include "menu.h"
#include "script.h"
#include "startup.h"
#include "widescreen.h"

/* Direct3D calls this with its device right after it made the GPU semaphore. */
void sub_0036B930_enter(void)
{
    d3d_semaphore_created(g_ecx);
}

static const MenuAddresses menu = {
    .hash_name = 0x00307A70, .read_value = 0x002AC4A0, .write_value = 0x002AC560, .values = 0x0047D970,
    .ink = 0x0047C620, .ink_alpha = 0x0045D0FC
};

/* The end of a frame in the main loop. */
void sub_00277300_enter(void)
{
    script_run_calls();
    menu_frame(&menu);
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

void sub_0028E140(void)
{
    menu_find_record();
}

void sub_002ACA00(void)
{
    menu_read_value(&menu);
}

void sub_002ACAA0(void)
{
    menu_write_value(&menu);
}

void sub_00128270_enter(void)
{
    menu_choice_made();
}

void sub_000D7430_enter(void)
{
    menu_command();
}

void sub_000C6080_enter(void)
{
    startup_step();
}

void sub_0006C200_enter(void)
{
    startup_title();
}

/* Built without a game there is no body to wrap. */
#ifndef FE_WITHOUT_GAME
static const CreditAddresses credit = {
    .draw = 0x002AE2E0, .set_size = 0x002AD6E0, .rebind = 0x002AD8D0,
    .measure = 0x002AE060, .screen = 0x0047DA80
};

extern void sub_0006C8C0_gen(void);

/* The title screen draws itself and the main menu; the credit goes on top. */
void sub_0006C8C0(void)
{
    const uint32_t title = g_ecx, context = MEM32(g_esp + 4);

    sub_0006C8C0_gen();
    credit_draw(&credit, title, context);
}
#endif

recomp_func_t recomp_lookup_manual(uint32_t va)
{
    return imports_lookup(va);
}
