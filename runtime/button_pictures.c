#include "button_pictures.h"

#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_mutex.h>

#include "button_art.h"
#include "disc.h"
#include "gpu/texture_packs.h"
#include "key_art.h"
#include "keys.h"
#include "pad_buttons.h"
#include "settings.h"
#include "touch.h"

/* The game's pictures that change, and what each style puts in their place. */
enum {
    A, B, X, Y, BLACK, WHITE, LEFT, RIGHT, START,
    DPAD_UP, DPAD_DOWN, DPAD_LEFT, DPAD_RIGHT, FIXED = DPAD_RIGHT + 1
};
static const char *const sticks[] = {
    "down", "left", "leftright", "none", "right", "up", "updown"
};
enum { STICK_AT_REST = 3 };     /* "none" */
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
/* By where the button is: B lies to the left of A there, and Z behind the right trigger. It has none for black. */
static const char *const gamecube_names[FIXED] = {
    "button_ngc_a", "button_ngc_x", "button_ngc_b", "button_ngc_y", NULL,
    "button_ngc_z", "button_ngc_l", "button_ngc_r", "button_ngc_start",
    "button_ngc_dpad_up", "button_ngc_dpad_down", "button_ngc_dpad_left", "button_ngc_dpad_right"
};
static const char *const our_names[4] = {
    "found_button_lb", "found_button_rb", "found_button_lt", "found_button_rt"
};

static int game[BUTTONS], playstation[BUTTONS], gamecube[BUTTONS], ours[4];
/* Every key that has a picture, as a texture is only added at the start; and the ones for walking. */
static int key_pictures[KEY_CODES], walking[STICKS];
static int walking_keys[4];
/* The back button and the paddles, for which the disc has none: PAD_BACK, then PAD_PADDLE_1 on. */
static int pad_pictures[1 + PAD_BUTTONS - PAD_PADDLE_1];
static int touch_pictures[ICONS];
/* The Switch's from A to START, in the order of the game's buttons, and its minus. */
static int switch_pictures[START + 1], switch_minus;
/* `wanted` and `shown` are a style times MEANINGS and a meaning. */
enum { MEANINGS = BUTTONS_IN_ATARI + 1 };
static SDL_AtomicInt made, wanted = { -1 };
static SDL_Mutex *lock;
static int shown = -1, shown_revision;

static void use(int button, int instead)
{
    if (game[button] >= 0)
        texture_show_instead(game[button], instead);
}

static int picture_of_key(int code)
{
    return code > 0 && code < KEY_CODES ? key_pictures[code] : -1;
}

/* Of an act, the first of its two keys that has one. */
static int picture_of(KeyAct act)
{
    const int first = picture_of_key(key_of(act, 0));

    return first >= 0 ? first : picture_of_key(key_of(act, 1));
}

static void show_keys(ButtonMeaning meaning)
{
    const bool menu = meaning != BUTTONS_IN_LEVEL && meaning != BUTTONS_IN_ATARI;
    static const struct { int button; KeyAct act; } acts[] = {
        { A, KEY_JUMP }, { B, KEY_RUN }, { X, KEY_STRIKE }, { Y, KEY_CROUCH }, { BLACK, KEY_SNEAK }, { WHITE, KEY_LOOK },
        { LEFT, KEY_TURN_LEFT }, { RIGHT, KEY_TURN_RIGHT }, { DPAD_UP, KEY_ITEM_UP }, { DPAD_DOWN, KEY_ITEM_DOWN },
        { DPAD_LEFT, KEY_ITEM_LEFT }, { DPAD_RIGHT, KEY_ITEM_RIGHT }
    };
    /* In the order of `sticks`: the one that stands for them all where a stick can go more than one way. */
    static const KeyAct walk[STICKS] = {
        KEY_BACK, KEY_LEFT, KEY_RIGHT, KEY_FORWARD, KEY_RIGHT, KEY_FORWARD, KEY_FORWARD
    };
    static const KeyAct hands[STICKS] = {
        KEY_HANDS_DOWN, KEY_HANDS_LEFT, KEY_HANDS_RIGHT, KEY_USE, KEY_HANDS_RIGHT, KEY_USE, KEY_HANDS_UP
    };
    static const KeyAct four[4] = { KEY_FORWARD, KEY_LEFT, KEY_BACK, KEY_RIGHT };
    bool as_made = true;

    for (size_t i = 0; i < SDL_arraysize(acts); i++)
        use(acts[i].button, picture_of(acts[i].act));
    use(START, picture_of_key(menu ? SDL_SCANCODE_TAB : SDL_SCANCODE_ESCAPE));
    if (menu) {
        use(A, picture_of_key(SDL_SCANCODE_RETURN));
        use(B, picture_of_key(SDL_SCANCODE_ESCAPE));
        use(X, picture_of_key(SDL_SCANCODE_F));
    }
    if (meaning == BUTTONS_IN_ATARI) {
        use(START, picture_of_key(SDL_SCANCODE_RETURN));
        use(LEFT, picture_of_key(SDL_SCANCODE_BACKSPACE));
        use(RIGHT, picture_of_key(SDL_SCANCODE_ESCAPE));
    }
    for (int i = 0; i < 4; i++)
        as_made &= key_of(four[i], 0) == walking_keys[i];
    for (int i = 0; i < STICKS; i++) {
        use(FIXED + i, as_made && walking[i] >= 0 ? walking[i] : picture_of(walk[i]));
        use(FIXED + STICKS + i, picture_of(hands[i]));
    }
}

/* The same signs that are on the screen. In a menu there is nothing to press but the entries themselves. */
static void show_touch(ButtonMeaning meaning)
{
    static const TouchIcon level[FIXED] = {
        [A] = ICON_JUMP, [B] = ICON_RUN, [X] = ICON_STRIKE, [Y] = ICON_CROUCH, [BLACK] = ICON_SNEAK, [WHITE] = ICON_LOOK,
        [LEFT] = ICON_SWIPE, [RIGHT] = ICON_SWIPE, [START] = ICON_PAUSE,
        [DPAD_UP] = ICON_ITEM, [DPAD_DOWN] = ICON_ITEM, [DPAD_LEFT] = ICON_ITEM, [DPAD_RIGHT] = ICON_ITEM
    };
    const bool menu = meaning != BUTTONS_IN_LEVEL && meaning != BUTTONS_IN_ATARI;

    for (int i = 0; i < FIXED; i++)
        use(i, touch_pictures[!menu ? level[i] : i == B ? ICON_BACK : ICON_TAP]);
    if (meaning == BUTTONS_IN_ATARI) {
        use(LEFT, touch_pictures[ICON_AGAIN]);
        use(RIGHT, touch_pictures[ICON_BACK]);
    }
    for (int i = 0; i < STICKS; i++) {
        use(FIXED + i, touch_pictures[ICON_STICK]);
        use(FIXED + STICKS + i, touch_pictures[ICON_HAND]);
    }
}

/* What a controller of this style has at a place. */
static int picture_of_button(ButtonStyle style, PadButton button)
{
    static const int buttons[] = {
        [PAD_RIGHT_SHOULDER] = WHITE, [PAD_LEFT_SHOULDER] = BLACK, [PAD_LEFT_TRIGGER] = LEFT, [PAD_RIGHT_TRIGGER] = RIGHT,
        [PAD_NORTH] = Y, [PAD_EAST] = B, [PAD_SOUTH] = A, [PAD_WEST] = X, [PAD_BACK] = -1,
        [PAD_LEFT_STICK] = FIXED + STICK_AT_REST, [PAD_RIGHT_STICK] = FIXED + STICKS + STICK_AT_REST, [PAD_START] = START,
        [PAD_UP] = DPAD_UP, [PAD_RIGHT] = DPAD_RIGHT, [PAD_DOWN] = DPAD_DOWN, [PAD_LEFT] = DPAD_LEFT
    };
    const int at = button < PAD_PADDLE_1 ? buttons[button] : -1;

    if (button == PAD_BACK && style == BUTTONS_NINTENDO)
        return switch_minus;
    if (at < 0)
        return pad_pictures[button == PAD_BACK ? 0 : 1 + button - PAD_PADDLE_1];
    if (style == BUTTONS_PLAYSTATION || style == BUTTONS_GAMECUBE)
        return (style == BUTTONS_PLAYSTATION ? playstation : gamecube)[at];
    if (style == BUTTONS_NINTENDO && at <= START)
        return switch_pictures[at];
    if (style != BUTTONS_2001 && at >= BLACK && at <= RIGHT)
        return ours[at - BLACK];
    return game[at];
}

/* Where the player gave an act another button, the hint for it shows that one. */
static void show_changed(ButtonStyle style)
{
    static const int asked[] = {
        [PAD_FOR_JUMP] = A, [PAD_FOR_STRIKE] = X, [PAD_FOR_RUN] = B, [PAD_FOR_CROUCH] = Y, [PAD_FOR_SNEAK] = BLACK,
        [PAD_FOR_LOOK] = WHITE, [PAD_FOR_TURN_LEFT] = LEFT, [PAD_FOR_TURN_RIGHT] = RIGHT, [PAD_FOR_ITEM_UP] = DPAD_UP,
        [PAD_FOR_ITEM_RIGHT] = DPAD_RIGHT, [PAD_FOR_ITEM_DOWN] = DPAD_DOWN, [PAD_FOR_ITEM_LEFT] = DPAD_LEFT
    };

    for (int i = 0; i < PAD_ACT_COUNT; i++)
        if (pad_pressed((PadAct)i) != pad_asked((PadAct)i))
            use(asked[i], picture_of_button(style, pad_pressed((PadAct)i)));
}

static void show(ButtonStyle style, ButtonMeaning meaning)
{
    for (int i = 0; i < BUTTONS; i++)
        use(i, -1);
    switch (style) {
    case BUTTONS_PLAYSTATION:
        for (int i = 0; i < BUTTONS; i++)
            use(i, playstation[i]);
        break;
    case BUTTONS_GAMECUBE:
        for (int i = 0; i < BUTTONS; i++)
            use(i, gamecube[i]);
        break;
    case BUTTONS_NINTENDO:
        for (int i = A; i <= START; i++)
            use(i, switch_pictures[i]);
        break;
    case BUTTONS_XBOX:
        for (int i = 0; i < 4; i++)
            use(BLACK + i, ours[i]);
        break;
    case BUTTONS_KEYS:
        show_keys(meaning);
        return;
    case BUTTONS_TOUCH:
        show_touch(meaning);
        return;
    default:
        break;
    }
    if (meaning == BUTTONS_IN_LEVEL)
        show_changed(style);
    if (meaning == BUTTONS_IN_SWITCH_MENU && style != BUTTONS_2001) {
        use(A, picture_of_button(style, PAD_EAST));
        use(B, picture_of_button(style, PAD_SOUTH));
    }
}

static void update(void)
{
    const int style = SDL_GetAtomicInt(&wanted);

    if (!SDL_GetAtomicInt(&made) || style < 0)
        return;
    SDL_LockMutex(lock);
    if (style != shown || shown_revision != settings_revision()) {
        shown_revision = settings_revision();
        show((ButtonStyle)(style / MEANINGS), (ButtonMeaning)(style % MEANINGS));
        shown = style;
    }
    SDL_UnlockMutex(lock);
}

/* From A to START by their place. L and R are wide although they have one letter. */
static const char *const switch_signs[START + 1] = { "B", "A", "Y", "X", " L", " R", "ZL", "ZR", "+" };

static void make_keys(void)
{
    static uint32_t pixels[KEY_ART_SIZE * KEY_ART_SIZE];
    /* Above, left, below, right for each of `sticks`. */
    static const char ways[STICKS][4] = {
        { 0, 0, 1, 0 }, { 0, 1, 0, 0 }, { 0, 1, 0, 1 }, { 1, 1, 1, 1 }, { 0, 0, 0, 1 }, { 1, 0, 0, 0 }, { 1, 0, 1, 0 }
    };
    static const KeyAct four[4] = { KEY_FORWARD, KEY_LEFT, KEY_BACK, KEY_RIGHT };
    uint32_t width = 0, height = 0, *base = texture_disc_pixels(texture_named(KEY_ART_BASE), &width, &height);
    const bool fits = base && width == KEY_ART_BASE_SIZE && height == KEY_ART_BASE_SIZE;
    char name[64];

    for (int i = 0; i < KEY_CODES; i++) {
        SDL_snprintf(name, sizeof name, "found_key_%d", i);
        key_pictures[i] = fits && i && key_art_make(pixels, i, disc->language, base)
                          ? texture_add(name, KEY_ART_SIZE, KEY_ART_SIZE, pixels) : -1;
    }
    for (int i = 0; i < 4; i++)
        walking_keys[i] = key_of(four[i], 0);
    for (int i = 0; i < STICKS; i++) {
        int codes[4], count = 0;

        for (int k = 0; k < 4; k++) {
            codes[k] = ways[i][k] ? walking_keys[k] : 0;
            count += ways[i][k];
        }
        SDL_snprintf(name, sizeof name, "found_keys_%s", sticks[i]);
        walking[i] = fits && count > 1 && key_art_cross(pixels, codes, disc->language, base)
                     ? texture_add(name, KEY_ART_SIZE, KEY_ART_SIZE, pixels) : -1;
    }
    for (int i = 0; i < (int)SDL_arraysize(pad_pictures); i++) {
        static const char *const words[] = { "BACK", "P1", "P2", "P3", "P4" };

        if (fits)
            key_art_word(pixels, words[i], base);
        SDL_snprintf(name, sizeof name, "found_button_%s", words[i]);
        pad_pictures[i] = fits ? texture_add(name, KEY_ART_SIZE, KEY_ART_SIZE, pixels) : -1;
    }
    for (int i = A; i <= START; i++) {
        SDL_snprintf(name, sizeof name, "found_switch_%s", switch_signs[i]);
        if (fits && switch_signs[i][1])
            key_art_word(pixels, switch_signs[i] + (switch_signs[i][0] == ' '), base);
        else if (fits)
            key_art_round(pixels, switch_signs[i][0], base);
        switch_pictures[i] = fits ? texture_add(name, KEY_ART_SIZE, KEY_ART_SIZE, pixels) : -1;
    }
    if (fits)
        key_art_round(pixels, '-', base);
    switch_minus = fits ? texture_add("found_switch_-", KEY_ART_SIZE, KEY_ART_SIZE, pixels) : -1;
    for (int i = 0; i < ICONS; i++) {
        if (fits)
            key_art_touch(pixels, KEY_ART_SIZE, (TouchIcon)i, base);
        SDL_snprintf(name, sizeof name, "found_touch_%d", i);
        touch_pictures[i] = fits ? texture_add(name, KEY_ART_SIZE, KEY_ART_SIZE, pixels) : -1;
    }
    if (fits)
        touch_make_pictures(base);
    free(base);
}

void button_pictures_make(void)
{
    lock = SDL_CreateMutex();
    for (int i = 0; i < FIXED; i++) {
        game[i] = texture_named(xbox_names[i]);
        playstation[i] = texture_named(playstation_names[i]);
        gamecube[i] = gamecube_names[i] ? texture_named(gamecube_names[i]) : -1;
    }
    for (int stick = 0; stick < 2; stick++)
        for (int i = 0; i < STICKS; i++) {
            char name[64];

            snprintf(name, sizeof name, "button_xbx_analog_%s_%s", stick ? "right" : "left", sticks[i]);
            game[FIXED + stick * STICKS + i] = texture_named(name);
            snprintf(name, sizeof name, "button_ps2_analog_%s_%s", stick ? "right" : "left", sticks[i]);
            playstation[FIXED + stick * STICKS + i] = texture_named(name);
            snprintf(name, sizeof name, "button_ngc_analog_%s_%s", stick ? "right" : "left", sticks[i]);
            gamecube[FIXED + stick * STICKS + i] = texture_named(name);
        }
    for (int i = 0; i < BUTTON_ART_COUNT; i++) {
        uint32_t pixels[BUTTON_ART_SIZE * BUTTON_ART_SIZE], width = 0, height = 0;
        uint32_t *base = texture_disc_pixels(texture_named(button_art_base[i]), &width, &height);

        ours[i] = base && width == BUTTON_ART_SIZE && height == BUTTON_ART_SIZE
                  && button_art_make(pixels, (ButtonArt)i, base)
                  ? texture_add(our_names[i], BUTTON_ART_SIZE, BUTTON_ART_SIZE, pixels) : -1;
        free(base);
    }
    make_keys();
    if (game[A] < 0)
        fprintf(stderr, "[BUTTONS] the disc's button pictures are not there, they stay as they are\n");
    SDL_SetAtomicInt(&made, 1);
    update();
}

void button_pictures_use(ButtonStyle controller, ButtonMeaning meaning)
{
    const int chosen = setting(SETTING_BUTTON_PICTURES);
    const int style = MEANINGS * (chosen == BUTTON_PICTURES_AUTOMATIC ? (int)controller : chosen - 1) + (int)meaning;

    if (SDL_SetAtomicInt(&wanted, style) != style || shown_revision != settings_revision())
        update();
}
