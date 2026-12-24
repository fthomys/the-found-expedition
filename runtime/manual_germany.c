#include "activity.h"
#include "cheats.h"
#include "controls.h"
#include "credit.h"
#include "d3d.h"
#include "detail.h"
#include "disc.h"
#include "disc_constants.h"
#include "fixes.h"
#include "frame_pace.h"
#include "frame_rate.h"
#include "gpu/timing.h"
#include "library_host.h"
#include "menu.h"
#include "notice.h"
#include "recomp_types.h"
#include "saves.h"
#include "script.h"
#include "startup.h"
#include "streams.h"
#include "tweaks.h"
#include "widescreen.h"

static const MenuAddresses menu = {
    .hash_name = 0x00307A70, .read_value = 0x002AC4A0, .write_value = 0x002AC560, .values = 0x0047D970,
    .ink = 0x0047C620, .ink_alpha = 0x0045D0FC
};

static const TextAddresses text = {
    .draw = 0x002AE2E0, .set_size = 0x002AD6E0, .rebind = 0x002AD8D0,
    .measure = 0x002AE060, .screen = 0x0047DA80,
    .fonts = 0x0047DC28, .font_take = 0x00283C20
};

static const CheatAddresses cheats = { .flags = 0x00469050 };

static const ControlAddresses controls = {
    .pads = 0x0047DBB8, .make_actions = 0x002AFFE0, .menu_moved = 0x0047C5E0,
    .text_item = 0x00422838, .choice = 0x00422338, .slider = 0x004226E0,
    .atari = 0x0046D4C4
};

static const FramePaceAddresses pace = { .shortest_frame = 0x004751E0 };

static const ActivityAddresses activity = { .level = 0x0047D168, .progress = 0x0045D6A4, .percent = 0x000C0500 };

/* Direct3D calls this with its device right after it made the GPU semaphore. */
static void device_made(void)
{
    d3d_semaphore_created(g_ecx);
}

/* In the main loop. */
static void frame_ends(void)
{
    timing_moment(MOMENT_GAME, timing_start());
    script_run_calls();
    menu_frame(&menu);
    activity_frame(&activity);
    tweaks_frame();
    cheats_frame(&cheats);
    frame_pace_frame(&pace);
}

/* The end of a frame hands on the time it measured, to count the screen's pictures in it. */
static void frame_measured(void)
{
    frame_pace_measured(&pace);
}

/* The film decoder asks Direct3D how many blanks the screen has had. */
static void field_status(void)
{
    const uint32_t status = MEM32(g_esp + 4);

    library_original(0x00366F30);
    frame_pace_field_status(status);
}

/* A camera works out its level-of-detail scale, after a new projection or by itself. */
static void lod_scale(void)
{
    const uint32_t camera = g_ecx;

    library_original(0x0029BE60);
    detail_after_lod_scale(camera);
}

static void lod_scale_projected(void)
{
    const uint32_t camera = g_ecx;

    library_original(0x0029C610);
    detail_after_lod_scale(camera);
}

static void camera_used(void)
{
    widescreen_camera_used(0x0028A120);
}

static void make_actions(void)
{
    controls_feed(&controls);
}

static void menu_page_frame(void)
{
    controls_page(&controls);
}

static void question_frame(void)
{
    controls_question(&controls);
}

static void read_menu_value(void)
{
    menu_read_value(&menu);
}

static void write_menu_value(void)
{
    menu_write_value(&menu);
}

/* The title screen draws itself and the main menu; the credit goes on top. */
static void draw_title(void)
{
    const uint32_t title = g_ecx, context = MEM32(g_esp + 4);

    library_original(0x0006C8C0);
    credit_draw(&text, title, context);
}

/* The graphics object ends a frame: everything is drawn, the fade included. */
static void frame_drawn(void)
{
    frame_rate_draw(&text, MEM32(g_esp + 4));
    notice_draw(&text, MEM32(g_esp + 4));
    library_original(0x002C4540);
}

/* Writes save.dat, and is called again while the page says so. */
static void write_save(void)
{
    library_original(0x00104860);
    saves_from_console();
}

/* Out of sight and far from the camera an explorer stands still. */
static void explorer_goes_on(void)
{
    const uint32_t explorer = g_ecx;

    library_original(0x00069700);
    fix_explorer_leaves(explorer);
}

/* Everything that touches one of the game's music streams. */
STREAM_HOOK(stream_walk, 0x002F0450)
STREAM_HOOK(stream_start, 0x002F00B0)
STREAM_HOOK(stream_ready, 0x002EFF60)
STREAM_HOOK(stream_stop, 0x002EF800)
STREAM_HOOK(stream_volume, 0x002F02D0)
STREAM_HOOK(stream_pause, 0x002F0330)
STREAM_HOOK(stream_resume, 0x002F0370)

static const DiscHook hooks[] = {
    HOOK_REPLACE(0x0029BE60, lod_scale),
    HOOK_REPLACE(0x0029C610, lod_scale_projected),
    HOOK_ENTER(0x002C0290, tweaks_registered),
    HOOK_ENTER(0x002B0EE0, controls_frame),
    HOOK_REPLACE(0x002AFFE0, make_actions),
    HOOK_ENTER(0x00089E40, controls_harry),
    HOOK_ENTER(0x00293D20, menu_page_frame),
    HOOK_ENTER(0x0003FEC0, question_frame),
    HOOK_ENTER(0x0004D840, controls_camera),
    HOOK_ENTER(0x00098EF0, controls_aim),
    HOOK_ENTER(0x000A13F0, controls_aim),
    HOOK_ENTER(0x0036B930, device_made),
    HOOK_ENTER(0x00277300, frame_ends),
    HOOK_ENTER(0x00277190, frame_measured),
    HOOK_REPLACE(0x00366F30, field_status),
    HOOK_REPLACE(0x002AEB10, widescreen_answer),
    HOOK_ENTER(0x0029BEA0, widescreen_projection_set),
    HOOK_ENTER(0x0028A120, widescreen_projection_set),
    HOOK_ENTER(0x00289FD0, camera_used),
    HOOK_REPLACE(0x0028E140, menu_find_record),
    HOOK_REPLACE(0x002ACA00, read_menu_value),
    HOOK_REPLACE(0x002ACAA0, write_menu_value),
    HOOK_ENTER(0x00128270, menu_choice_made),
    HOOK_ENTER(0x000D7430, menu_command),
    HOOK_ENTER(0x000C6080, startup_step),
    HOOK_ENTER(0x0006C200, startup_title),
    HOOK_REPLACE(0x0006C8C0, draw_title),
    HOOK_REPLACE(0x00104860, write_save),
    HOOK_ENTER(0x0009AA10, fix_quick_turn),
    HOOK_ENTER(0x0009C900, fix_quick_turn),
    HOOK_REPLACE(0x00069700, explorer_goes_on),
    HOOK_REPLACE(0x002C4540, frame_drawn),
    HOOK_REPLACE(0x002F0450, stream_walk),
    HOOK_REPLACE(0x002F00B0, stream_start),
    HOOK_REPLACE(0x002EFF60, stream_ready),
    HOOK_REPLACE(0x002EF800, stream_stop),
    HOOK_REPLACE(0x002F02D0, stream_volume),
    HOOK_REPLACE(0x002F0330, stream_pause),
    HOOK_REPLACE(0x002F0370, stream_resume),
};

const Disc disc_germany = {
    "germany", GERMANY_TITLE, GERMANY_XBE_SHA256, GERMANY_ALSO_SHA256, GERMANY_REFRESH, GERMAN,
    GERMANY_SAVE_FOLDER, GERMANY_SAVE_NAME, GERMANY_SAVE_VERSION,
    hooks, sizeof hooks / sizeof *hooks
};
