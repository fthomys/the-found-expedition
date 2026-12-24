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
    .hash_name = 0x0030A140, .read_value = 0x002AEBA0, .write_value = 0x002AEC60, .values = 0x00480E50,
    .ink = 0x0047FB00, .ink_alpha = 0x004603F4
};

static const TextAddresses text = {
    .draw = 0x002B09E0, .set_size = 0x002AFDE0, .rebind = 0x002AFFD0,
    .measure = 0x002B0760, .screen = 0x00480F60,
    .fonts = 0x00481108, .font_take = 0x00286320
};

static const CheatAddresses cheats = { .flags = 0x0046C350 };

static const ControlAddresses controls = {
    .pads = 0x00481098, .make_actions = 0x002B26E0, .menu_moved = 0x0047FAC0,
    .text_item = 0x00425A80, .choice = 0x00425580, .slider = 0x00425928,
    .atari = 0x004709A4
};

static const FramePaceAddresses pace = { .shortest_frame = 0x004786C0 };

static const ActivityAddresses activity = { .level = 0x00480648, .progress = 0x0046099C, .percent = 0x000C04A0 };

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

    library_original(0x00369AD0);
    frame_pace_field_status(status);
}

/* A camera works out its level-of-detail scale, after a new projection or by itself. */
static void lod_scale(void)
{
    const uint32_t camera = g_ecx;

    library_original(0x0029E560);
    detail_after_lod_scale(camera);
}

static void lod_scale_projected(void)
{
    const uint32_t camera = g_ecx;

    library_original(0x0029ED10);
    detail_after_lod_scale(camera);
}

static void camera_used(void)
{
    widescreen_camera_used(0x0028C820);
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

    library_original(0x0006C860);
    credit_draw(&text, title, context);
}

/* The graphics object ends a frame: everything is drawn, the fade included. */
static void frame_drawn(void)
{
    frame_rate_draw(&text, MEM32(g_esp + 4));
    notice_draw(&text, MEM32(g_esp + 4));
    library_original(0x002C6C40);
}

/* Writes save.dat, and is called again while the page says so. */
static void write_save(void)
{
    library_original(0x00107060);
    saves_from_console();
}

/* Out of sight and far from the camera an explorer stands still. */
static void explorer_goes_on(void)
{
    const uint32_t explorer = g_ecx;

    library_original(0x000696A0);
    fix_explorer_leaves(explorer);
}

/* Everything that touches one of the game's music streams. */
STREAM_HOOK(stream_walk, 0x002F2B20)
STREAM_HOOK(stream_start, 0x002F2780)
STREAM_HOOK(stream_ready, 0x002F2630)
STREAM_HOOK(stream_stop, 0x002F1ED0)
STREAM_HOOK(stream_volume, 0x002F29A0)
STREAM_HOOK(stream_pause, 0x002F2A00)
STREAM_HOOK(stream_resume, 0x002F2A40)

static const DiscHook hooks[] = {
    HOOK_REPLACE(0x0029E560, lod_scale),
    HOOK_REPLACE(0x0029ED10, lod_scale_projected),
    HOOK_ENTER(0x002C2990, tweaks_registered),
    HOOK_ENTER(0x002B35E0, controls_frame),
    HOOK_REPLACE(0x002B26E0, make_actions),
    HOOK_ENTER(0x00089DE0, controls_harry),
    HOOK_ENTER(0x00296420, menu_page_frame),
    HOOK_ENTER(0x0003FEC0, question_frame),
    HOOK_ENTER(0x0004D840, controls_camera),
    HOOK_ENTER(0x00098E90, controls_aim),
    HOOK_ENTER(0x000A1390, controls_aim),
    HOOK_ENTER(0x0036E4D0, device_made),
    HOOK_ENTER(0x00279A00, frame_ends),
    HOOK_ENTER(0x00279890, frame_measured),
    HOOK_REPLACE(0x00369AD0, field_status),
    HOOK_REPLACE(0x002B1210, widescreen_answer),
    HOOK_ENTER(0x0029E5A0, widescreen_projection_set),
    HOOK_ENTER(0x0028C820, widescreen_projection_set),
    HOOK_ENTER(0x0028C6D0, camera_used),
    HOOK_REPLACE(0x00290840, menu_find_record),
    HOOK_REPLACE(0x002AF100, read_menu_value),
    HOOK_REPLACE(0x002AF1A0, write_menu_value),
    HOOK_ENTER(0x0012AA40, menu_choice_made),
    HOOK_ENTER(0x000D9C70, menu_command),
    HOOK_ENTER(0x000C6020, startup_step),
    HOOK_ENTER(0x0006C1A0, startup_title),
    HOOK_REPLACE(0x0006C860, draw_title),
    HOOK_REPLACE(0x00107060, write_save),
    HOOK_ENTER(0x0009A9B0, fix_quick_turn),
    HOOK_ENTER(0x0009C8A0, fix_quick_turn),
    HOOK_REPLACE(0x000696A0, explorer_goes_on),
    HOOK_REPLACE(0x002C6C40, frame_drawn),
    HOOK_REPLACE(0x002F2B20, stream_walk),
    HOOK_REPLACE(0x002F2780, stream_start),
    HOOK_REPLACE(0x002F2630, stream_ready),
    HOOK_REPLACE(0x002F1ED0, stream_stop),
    HOOK_REPLACE(0x002F29A0, stream_volume),
    HOOK_REPLACE(0x002F2A00, stream_pause),
    HOOK_REPLACE(0x002F2A40, stream_resume),
};

const Disc disc_europe = {
    "europe", EUROPE_TITLE, EUROPE_XBE_SHA256, EUROPE_ALSO_SHA256, EUROPE_REFRESH, ENGLISH,
    EUROPE_SAVE_FOLDER, EUROPE_SAVE_NAME, EUROPE_SAVE_VERSION,
    hooks, sizeof hooks / sizeof *hooks
};
