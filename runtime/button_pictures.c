#include "button_pictures.h"

#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_mutex.h>

#include "button_art.h"
#include "gpu/texture_packs.h"
#include "settings.h"

/* The game's pictures that change, and what each style puts in their place. */
enum {
    A, B, X, Y, BLACK, WHITE, LEFT, RIGHT, START,
    DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT, FIXED = DPAD_RIGHT + 1
};
static const char *const sticks[] = {
    "down", "left", "leftright", "none", "right", "up", "updown"
};
enum { STICKS = sizeof sticks / sizeof sticks[0], BUTTONS = FIXED + 2 * STICKS };

static const char *const xbox_names[FIXED] = {
    "button_xbx_a", "button_xbx_b", "button_xbx_x", "button_xbx_y", "button_xbx_black",
    "button_xbx_white", "button_xbx_l", "button_xbx_r", "button_xbx_start",
    "button_xbx_dpad_up", "button_xbx_dpad_down", "button_xbx_dpad_left", "button_xbx_dpad_right"
};
static const char *const playstation_names[FIXED] = {
    "button_ps2_x", "button_ps2_circle", "button_ps2_square", "button_ps2_triangle", "button_ps2_l1",
    "button_ps2_r1", "button_ps2_l2", "button_ps2_r2", "button_ps2_start",
    "button_ps2_dpad_up", "button_ps2_dpad_down", "button_ps2_dpad_left", "button_ps2_dpad_right"
};
static const char *const our_names[4] = {
    "found_button_lb", "found_button_rb", "found_button_lt", "found_button_rt"
};

static int game[BUTTONS], playstation[BUTTONS], ours[4];
static SDL_AtomicInt made, wanted = { -1 };
static SDL_Mutex *lock;
static int shown = -1;

ButtonStyle button_style_of(SDL_Gamepad *gamepad)
{
    switch (SDL_GetGamepadButtonLabel(gamepad, SDL_GAMEPAD_BUTTON_SOUTH)) {
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return BUTTONS_PLAYSTATION;
    case SDL_GAMEPAD_BUTTON_LABEL_B:     return BUTTONS_NINTENDO;
    default:                             return BUTTONS_XBOX;
    }
}

static void use(int button, int instead)
{
    if (game[button] >= 0)
        texture_show_instead(game[button], instead);
}

static void show(ButtonStyle style)
{
    static const int nintendo[4] = { B, A, Y, X };

    for (int i = 0; i < BUTTONS; i++)
        use(i, -1);
    switch (style) {
    case BUTTONS_PLAYSTATION:
        for (int i = 0; i < BUTTONS; i++)
            use(i, playstation[i]);
        break;
    case BUTTONS_NINTENDO:
        for (int i = 0; i < 4; i++)
            use(i, game[nintendo[i]]);
        /* fallthrough */
    case BUTTONS_XBOX:
        for (int i = 0; i < 4; i++)
            use(BLACK + i, ours[i]);
        break;
    default:
        break;
    }
}

static void update(void)
{
    const int style = SDL_GetAtomicInt(&wanted);

    if (!SDL_GetAtomicInt(&made) || style < 0)
        return;
    SDL_LockMutex(lock);
    if (style != shown) {
        show((ButtonStyle)style);
        shown = style;
    }
    SDL_UnlockMutex(lock);
}

void button_pictures_make(void)
{
    lock = SDL_CreateMutex();
    for (int i = 0; i < FIXED; i++) {
        game[i] = texture_named(xbox_names[i]);
        playstation[i] = texture_named(playstation_names[i]);
    }
    for (int stick = 0; stick < 2; stick++)
        for (int i = 0; i < STICKS; i++) {
            char name[64];

            snprintf(name, sizeof name, "button_xbx_analog_%s_%s", stick ? "right" : "left", sticks[i]);
            game[FIXED + stick * STICKS + i] = texture_named(name);
            snprintf(name, sizeof name, "button_ps2_analog_%s_%s", stick ? "right" : "left", sticks[i]);
            playstation[FIXED + stick * STICKS + i] = texture_named(name);
        }
    for (int i = 0; i < BUTTON_ART_COUNT; i++) {
        uint32_t pixels[BUTTON_ART_SIZE * BUTTON_ART_SIZE], width = 0, height = 0;
        uint32_t *base = texture_disc_pixels(texture_named(button_art_base[i]), &width, &height);

        ours[i] = base && width == BUTTON_ART_SIZE && height == BUTTON_ART_SIZE
                  && button_art_make(pixels, (ButtonArt)i, base)
                  ? texture_add(our_names[i], BUTTON_ART_SIZE, BUTTON_ART_SIZE, pixels) : -1;
        free(base);
    }
    if (game[A] < 0)
        fprintf(stderr, "[BUTTONS] the disc's button pictures are not there, they stay as they are\n");
    SDL_SetAtomicInt(&made, 1);
    update();
}

void button_pictures_use(ButtonStyle controller)
{
    const int chosen = setting(SETTING_BUTTON_PICTURES);
    const int style = chosen == BUTTON_PICTURES_AUTOMATIC ? (int)controller : chosen - 1;

    if (SDL_GetAtomicInt(&wanted) != style) {
        SDL_SetAtomicInt(&wanted, style);
        update();
    }
}
