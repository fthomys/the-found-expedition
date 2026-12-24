#include "settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_mutex.h>

#include "disc.h"

typedef struct {
    const char *name;
    int low, high;
    int standard;
    int saved;
    SDL_AtomicInt value;
    int overridden;
} Setting;

#define KEY_SETTINGS(name, text, first, second) \
    [SETTING_KEYS + 2 * KEY_##name] = { "key-" text, 0, KEY_CODES - 1, first, first, { first } }, \
    [SETTING_KEYS + 2 * KEY_##name + 1] = { "key-" text "-2", 0, KEY_CODES - 1, second, second, { second } },

#define PAD_SETTINGS(act, text, button) \
    [SETTING_PADS + PAD_FOR_##act] = { "pad-" text, 0, PAD_BUTTONS - 1, button, button, { button } },

/* A phone pays for every pixel with its battery, and its screen is too small to show them all. */
#ifdef __ANDROID__
enum { USUAL_SCALE = 3, USUAL_SAMPLES = 2 };
#else
enum { USUAL_SCALE = 0, USUAL_SAMPLES = 4 };
#endif

static Setting settings[SETTINGS] = {
    [SETTING_WINDOW_SIZE] = { "window-size", 1, 8, 2, 2, { 2 } },
    [SETTING_FULLSCREEN] = { "fullscreen", 0, 2, 0, 0, { 0 } },
    [SETTING_ORIGINAL_PICTURE] = { "original-picture", 0, 1, 0, 0, { 0 } },
    [SETTING_WIDESCREEN] = { "widescreen", 0, 1, 1, 1, { 1 } },
    [SETTING_RENDER_SCALE] = { "render-scale", 0, 8, USUAL_SCALE, USUAL_SCALE, { USUAL_SCALE } },
    [SETTING_ANTI_ALIASING] = { "anti-aliasing", 1, 8, USUAL_SAMPLES, USUAL_SAMPLES, { USUAL_SAMPLES } },
    [SETTING_ANISOTROPY] = { "anisotropy", 1, 16, 16, 16, { 16 } },
    [SETTING_QUICK_START] = { "quick-start", 0, 1, 1, 1, { 1 } },
    [SETTING_QUICK_TURN] = { "quick-turn", 0, 1, 0, 0, { 0 } },
    [SETTING_LANGUAGE] = { "launcher-language", 0, 2, 0, 0, { 0 } },
    [SETTING_DISC] = { "disc", 0, DISCS, 0, 0, { 0 } },
    [SETTING_GRAPHICS] = { "graphics", 0, 2, 0, 0, { 0 } },
    [SETTING_DISCORD] = { "discord", 0, 1, 1, 1, { 1 } },
    [SETTING_UPDATES] = { "updates", 0, 3, 0, 0, { 0 } },
    [SETTING_LOG_LEVEL] = { "log-level", 1, 5, 3, 3, { 3 } },
    [SETTING_SHOW_FRAME_RATE] = { "show-frame-rate", 0, 1, 0, 0, { 0 } },
    [SETTING_SOUND_MODE] = { "sound-mode", 0, 4, 0, 0, { 0 } },
    [SETTING_TEXTURE_PACKS] = { "texture-packs", 0, SDL_MAX_SINT32, 1, 1, { 1 } },
    [SETTING_WRITE_TEXTURES] = { "write-textures", 0, 1, 0, 0, { 0 } },
    [SETTING_BUTTON_PICTURES] = { "button-pictures", 0, 5, 0, 0, { 0 } },
    [SETTING_SHARPEN] = { "sharpen", 0, 2, 1, 1, { 1 } },
    [SETTING_BLOOM] = { "bloom", 0, 2, 0, 0, { 0 } },
    [SETTING_COLORS] = { "colors", 0, 2, 0, 0, { 0 } },
    [SETTING_REVERB] = { "reverb", 0, 2, 1, 1, { 1 } },
    [SETTING_RUN_SPEED] = { "run-speed", 0, 2, 0, 0, { 0 } },
    [SETTING_JUMP_HEIGHT] = { "jump-height", 0, 2, 0, 0, { 0 } },
    [SETTING_FALL_DAMAGE] = { "fall-damage", 0, 2, 0, 0, { 0 } },
    [SETTING_CAMERA_DISTANCE] = { "camera-distance", 0, 2, 0, 0, { 0 } },
    [SETTING_CHEAT_OUTFIT] = { "cheat-outfit", 0, 3, 0, 0, { 0 } },
    [SETTING_CHEAT_SPEED] = { "cheat-speed", 0, 3, 0, 0, { 0 } },
    [SETTING_CHEAT_CANTEEN] = { "cheat-canteen", 0, 1, 0, 0, { 0 } },
    [SETTING_CHEAT_HYPERPUNCH] = { "cheat-hyperpunch", 0, 1, 0, 0, { 0 } },
    [SETTING_CHEAT_STINK_BOMBS] = { "cheat-stink-bombs", 0, 1, 0, 0, { 0 } },
    [SETTING_CHEAT_ATARI] = { "cheat-atari", 0, 1, 0, 0, { 0 } },
    [SETTING_DETAIL] = { "detail", 0, 2, 1, 1, { 1 } },
    [SETTING_FRAME_RATE] = { "frame-rate", 0, FRAME_RATE_UNLIMITED, 0, 0, { 0 } },
    [SETTING_VSYNC] = { "vsync", 0, 1, 1, 1, { 1 } },
    [SETTING_MOUSE_CAMERA] = { "mouse-camera", 0, 1, 1, 1, { 1 } },
    [SETTING_MOUSE_SPEED] = { "mouse-speed", 10, 400, 100, 100, { 100 } },
    [SETTING_MOUSE_INVERT] = { "mouse-invert", 0, 1, 0, 0, { 0 } },
    [SETTING_CAMERA_RETURN] = { "camera-return", 0, 10, 3, 3, { 3 } },
    [SETTING_TOUCH_SIZE] = { "touch-size", 70, 140, 100, 100, { 100 } },
    [SETTING_TOUCH_OPACITY] = { "touch-opacity", 20, 100, 80, 80, { 80 } },
    [SETTING_TOUCH_CAMERA] = { "touch-camera", 25, 300, 100, 100, { 100 } },
    [SETTING_TOUCH_FLIP] = { "touch-flip", 0, 1, 0, 0, { 0 } },
    KEY_ACTS(KEY_SETTINGS)
    PAD_ACTS(PAD_SETTINGS)
};

static char path[1200];
static SDL_Mutex *lock;
static SDL_AtomicInt revision;

int settings_find(const char *name)
{
    for (int i = 0; i < SETTINGS; i++)
        if (!strcmp(settings[i].name, name))
            return i;
    return -1;
}

int setting_allows(SettingId id, int value)
{
    /* Older files hold 1 for the screen's rate, which no step means. */
    if (id == SETTING_FRAME_RATE && value > 0 && value < 60)
        return 0;
    return value >= settings[id].low && value <= settings[id].high;
}

int setting_default(SettingId id)
{
    return settings[id].standard;
}

int setting(SettingId id)
{
    return SDL_GetAtomicInt(&settings[id].value);
}

void settings_print(void)
{
    char line[2048];
    int used = snprintf(line, sizeof line, "[BOOT] settings:");

    /* Of the keys and buttons only those the player changed. */
    for (int i = 0; i < SETTINGS && used < (int)sizeof line; i++)
        if (i < SETTING_KEYS || setting(i) != settings[i].standard)
            used += snprintf(line + used, sizeof line - (size_t)used, " %s %d", settings[i].name, setting(i));
    fprintf(stderr, "%s\n", line);
}

int settings_revision(void)
{
    return SDL_GetAtomicInt(&revision);
}

void setting_override(SettingId id, int value)
{
    settings[id].overridden = 1;
    SDL_SetAtomicInt(&settings[id].value, value);
    SDL_AddAtomicInt(&revision, 1);
}

/* Written next to the old file first, so that a crash cannot leave half of one. */
static void save(void)
{
    char draft[sizeof path + 4];
    FILE *file;

    snprintf(draft, sizeof draft, "%s.new", path);
    file = fopen(draft, "w");
    if (!file) {
        fprintf(stderr, "[SETTINGS] cannot write %s\n", draft);
        return;
    }
    for (int i = 0; i < SETTINGS; i++)
        fprintf(file, "%s = %d\n", settings[i].name, settings[i].saved);
    if (fclose(file) || !SDL_RenamePath(draft, path))
        fprintf(stderr, "[SETTINGS] cannot write %s\n", path);
}

void setting_change(SettingId id, int value)
{
    if (!setting_allows(id, value))
        return;
    SDL_LockMutex(lock);
    settings[id].saved = value;
    SDL_SetAtomicInt(&settings[id].value, value);
    SDL_AddAtomicInt(&revision, 1);
    if (path[0])
        save();
    SDL_UnlockMutex(lock);
    /* The launcher keeps the log and learns of a change in the game from this line. */
    if (id == SETTING_LOG_LEVEL)
        fprintf(stderr, "[SETTINGS] %s = %d\n", settings[id].name, value);
}

void settings_load(const char *folder)
{
    char line[256], name[64];
    int value;
    FILE *file;

    /* The launcher reads it again after each game. */
    if (!lock)
        lock = SDL_CreateMutex();
    SDL_CreateDirectory(folder);
    snprintf(path, sizeof path, "%s/settings.ini", folder);
    file = fopen(path, "r");
    if (!file)
        return;
    while (fgets(line, sizeof line, file)) {
        int id;

        if (sscanf(line, " %63[^ =] = %d", name, &value) != 2)
            continue;
        id = settings_find(name);
        if (id < 0 || !setting_allows(id, value)) {
            fprintf(stderr, "[SETTINGS] ignored in %s: %s", path, line);
            continue;
        }
        settings[id].saved = value;
        if (!settings[id].overridden)
            SDL_SetAtomicInt(&settings[id].value, value);
    }
    fclose(file);
}

static const struct { int scale, anti_aliasing, anisotropy, sharpen, bloom, detail; } stages[] = {
    [PICTURE_GOOD] = { USUAL_SCALE, USUAL_SAMPLES, 16, 1, 0, 1 }, [PICTURE_BEST] = { 0, 8, 16, 1, 1, 2 }
};

PictureStage picture_stage(void)
{
    if (setting(SETTING_ORIGINAL_PICTURE))
        return PICTURE_2004;
    for (int i = PICTURE_GOOD; i <= PICTURE_BEST; i++)
        if (setting(SETTING_RENDER_SCALE) == stages[i].scale
            && setting(SETTING_ANTI_ALIASING) == stages[i].anti_aliasing
            && setting(SETTING_ANISOTROPY) == stages[i].anisotropy
            && setting(SETTING_SHARPEN) == stages[i].sharpen && setting(SETTING_BLOOM) == stages[i].bloom
            && setting(SETTING_DETAIL) == stages[i].detail)
            return (PictureStage)i;
    return PICTURE_OWN;
}

void picture_stage_change(PictureStage stage)
{
    setting_change(SETTING_ORIGINAL_PICTURE, stage == PICTURE_2004);
    if (stage != PICTURE_GOOD && stage != PICTURE_BEST)
        return;
    setting_change(SETTING_RENDER_SCALE, stages[stage].scale);
    setting_change(SETTING_ANTI_ALIASING, stages[stage].anti_aliasing);
    setting_change(SETTING_ANISOTROPY, stages[stage].anisotropy);
    setting_change(SETTING_SHARPEN, stages[stage].sharpen);
    setting_change(SETTING_BLOOM, stages[stage].bloom);
    setting_change(SETTING_DETAIL, stages[stage].detail);
}

const char *setting_graphics(void)
{
    static const char *const drivers[] = { NULL, "vulkan", "direct3d12" };

    return drivers[setting(SETTING_GRAPHICS)];
}
