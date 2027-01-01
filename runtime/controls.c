#include "controls.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "button_pictures.h"
#include "keys.h"
#include "library_host.h"
#include "menu.h"
#include "pad_buttons.h"
#include "recomp_types.h"
#include "settings.h"
#include "touch.h"
#include "window.h"

/* docs/game-notes/controls.md */
enum {
    PAD_STATE = 0x80,           /* a controller's buttons, then its four axes as floats */
    STATE_LEFT_X = 0x04, STATE_LEFT_Y = 0x08, STATE_RIGHT_X = 0x0C, STATE_RIGHT_Y = 0x10,

    ACTIONS_BUTTONS = 0x00, ACTIONS_BEFORE = 0x04, ACTIONS_FIRST = 0x1AC,
    ACTION_NEXT = 0x10, ACTION_NUMBER = 0x18, ACTION_FLAGS = 0x1C,
    FLAG_HELD = 1, FLAG_PRESSED = 2, FLAG_RELEASED = 4,

    /* The directions of the two sticks among the buttons, and one that nothing asks for. */
    LEFT_UP = 0x10000, LEFT_RIGHT = 0x20000, LEFT_DOWN = 0x40000, LEFT_LEFT = 0x80000,
    ANY_KEY = 0x40000000,

    HARRY_TURN = 0x340, HARRY_STATE = 0x3DC, HARRY_THINGS = 0x93C, HARRY_AIM = 0x1308,
    HARRY_PICK = 0x12C0, HARRY_PICKS_READY = 0x12C4, HARRY_PICK_TIME = 0x12C8,
    HARRY_BREAKDANCE = 0x1914, HARRY_DASH = 0x191C,
    THINGS_HAND = 0x10, THINGS_PLACES = 4,
    ATARI_GAME = 0x18,          /* of the emulator, 0 while no game is in it */

    CAMERA_YAW_WANTED = 0x140, CAMERA_PITCH_WANTED = 0x148, CAMERA_PITCH = 0x150, CAMERA_YAW = 0x154,
    CAMERA_PITCH_MOST = 0x3B0, CAMERA_PITCH_LEAST = 0x3D0, CAMERA_TARGET = 0x64C,

    /* A menu page: the list of its items, each entry an item and where the next entry is; the one that is
     * chosen; and the virtual method that chooses another. An item has its place from a method of its own. */
    PAGE_ITEMS = 0x64, PAGE_CHOSEN = 0xB0, PAGE_CHOOSE = 0xEC, ENTRY_ITEM = 0x00, ENTRY_NEXT = 0x08,
    ITEM_FLAGS = 0x74, ITEM_CAN_BE_CHOSEN = 0x10, ITEM_PLACE = 0xD0,

    /* A question in a window of its own: which answer is chosen, how much room all of them take, how high the first one
     * stands, and how many there are. */
    QUESTION_CHOSEN = 0x18, QUESTION_HEIGHT = 0x44, QUESTION_FIRST = 0x4C, QUESTION_ANSWERS = 0x5C
};

enum {
    NAVIGATE_UP = 1, NAVIGATE_DOWN, NAVIGATE_LEFT, NAVIGATE_RIGHT, SELECT, CANCEL, QUIT, PAUSE, START_GAME,
    SPIN_CAMERA_RIGHT, SPIN_CAMERA_LEFT, STRIKE = 13, JUMP, SWIM, CROUCH, SNEAK, SUBMERGE, LOOK_AROUND, HEROIC_SHIFT,
    PENGUIN_SLIDE = 27, PENGUIN_JUMP, SCORPION_ATTACK, MONKEY_JUMP, SKIP_CINEMATIC = 34, DISMISS_DIALOG,
    TOGGLE_QUICK_ITEM = 36, GRID_UP = 40, GRID_DOWN, GRID_LEFT, GRID_RIGHT, EXIT_EMULATOR = 45, EMULATOR_UP,
    EMULATOR_DOWN, EMULATOR_LEFT, EMULATOR_RIGHT, EMULATOR_FIRE1, EMULATOR_FIRE2, EMULATOR_RESET, SKIP_THIS_SCREEN = 54,
    SKIP_ALL_SCREENS, SLING_ROLL_LEFT, SLING_ROLL_RIGHT, DISPLAY_LEGEND, NEXT, ACTIONS = 64
};

enum {
    STATE_CHANGES_FIRST = 0x17, STATE_CHANGES_LAST = 0x19, STATE_SLING_FIRST = 0x11, STATE_SLING_AIM = 0x13, STATE_SLING_LAST = 0x14, STATE_LOOK = 0x2D,
    STATE_ICE_PICKS = 0x38, STATE_VINE_SWING = 0x39, STATE_VINE_CLIMB = 0x49, STATE_THROW_BEGIN = 0x4A,
    STATE_THROW_AIM = 0x4B, STATE_VINE_TO_STILL = 0x61, STATE_VINE_STILL = 0x62, STATE_RAFT = 0x6D,

    ITEM_KIND = 0x34,           /* a virtual method */
    ITEM_TNT = 3, ITEM_GRENADE = 8
};

/* What the window's thread writes: whether a key is down, and how often it went down since the last frame, so
 * that a short press is never lost. The mouse's way is in 1/256 of its counts. */
static SDL_AtomicInt down[KEY_CODES], presses[KEY_CODES], mouse_x, mouse_y;
typedef enum { BY_PAD, BY_KEYS, BY_TOUCH } PlayedBy;
#ifdef __ANDROID__
/* A console with Android has a controller, which says so by itself when it is touched. */
static SDL_AtomicInt played_by = { BY_TOUCH };
#else
static SDL_AtomicInt played_by = { BY_KEYS };
#endif
static SDL_AtomicInt playing_now, meaning_now = { BUTTONS_IN_MENU };
static SDL_AtomicInt is_away;
static SDL_AtomicInt tapped;    /* a finger let go in a menu */
static bool pauses;             /* the game's pause menu is wanted, as nobody is looking */
/* Where the free pointer is, in 1/65536 of the picture, and how often it moved. */
static SDL_AtomicInt point_x, point_y, point_moves;

/* The game's thread: the keys and actions of this frame and the one before. */
static bool keys[KEY_CODES], acts[KEYS], acts_before[KEYS], wants[ACTIONS], wanted[ACTIONS];
static float turn_x, turn_y;    /* of the mouse in this frame, in counts */
static uint32_t frame_number, harry_frame, harry;
static float left_x, left_y, right_x, right_y;
static float hands_x, hands_y;  /* where the mouse holds Harry's hands while USE is down */
static float look_x, look_y;
static int flick;               /* frames for which the sling's band is let go */
static int item_wanted = -1;
static TouchInput finger;       /* of this frame */
static bool plays_atari;
static uint32_t page_frame;     /* when a menu page was there last */
static bool on_item;            /* the pointer is on one of its items */
static int on_value;            /* and that is a value: 1 where a click takes the next one, -1 for the one before */

bool controls_by_keys(void)
{
    return SDL_GetAtomicInt(&played_by) == BY_KEYS;
}

bool controls_by_touch(void)
{
    return SDL_GetAtomicInt(&played_by) == BY_TOUCH;
}

void controls_touched(void)
{
    SDL_SetAtomicInt(&played_by, BY_TOUCH);
}

ButtonMeaning controls_meaning(void)
{
    return (ButtonMeaning)SDL_GetAtomicInt(&meaning_now);
}

void controls_pad_used(void)
{
    SDL_SetAtomicInt(&played_by, BY_PAD);
}

void controls_away(bool away)
{
    SDL_SetAtomicInt(&is_away, away);
}

static void press(int code, bool is_down)
{
    if (code <= 0 || code >= KEY_CODES)
        return;
    if (is_down && !SDL_GetAtomicInt(&down[code]))
        SDL_AddAtomicInt(&presses[code], 1);
    SDL_SetAtomicInt(&down[code], is_down);
    SDL_SetAtomicInt(&played_by, BY_KEYS);
}

void controls_event(const SDL_Event *event)
{
    static const int buttons[] = { 0, MOUSE_LEFT, MOUSE_MIDDLE, MOUSE_RIGHT, MOUSE_BACK, MOUSE_FORWARD };

    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (!event->key.repeat)
            press((int)event->key.scancode, event->key.down);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event->button.button < SDL_arraysize(buttons))
            press(buttons[event->button.button], event->button.down);
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        /* Every notch is a press of its own, but a fast turn does not go on for long. */
        if (event->wheel.y != 0) {
            const int code = event->wheel.y > 0 ? MOUSE_WHEEL_UP : MOUSE_WHEEL_DOWN;

            if (SDL_GetAtomicInt(&presses[code]) < 3)
                SDL_AddAtomicInt(&presses[code], 1);
            SDL_SetAtomicInt(&played_by, BY_KEYS);
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (SDL_GetAtomicInt(&playing_now)) {
            SDL_AddAtomicInt(&mouse_x, (int)(event->motion.xrel * 256));
            SDL_AddAtomicInt(&mouse_y, (int)(event->motion.yrel * 256));
        } else {
            float x, y;

            window_place(event->motion.x, event->motion.y, &x, &y);
            controls_test_point(x, y);
            /* A table that is bumped into is no reason to change the hints. */
            if (fabsf(event->motion.xrel) + fabsf(event->motion.yrel) > 3)
                SDL_SetAtomicInt(&played_by, BY_KEYS);
        }
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        for (int i = 0; i < KEY_CODES; i++)
            SDL_SetAtomicInt(&down[i], 0);
        break;
    default:
        break;
    }
}

/* The window's own units are pixels on a phone, where this is called. */
void controls_tap(float x, float y, bool done)
{
    float across, below;

    window_place(x, y, &across, &below);
    controls_test_point(across, below);
    if (done)
        SDL_SetAtomicInt(&tapped, 1);
}

/* While Harry can be moved the mouse belongs to the game. In menus and films it is free. */
void controls_window(SDL_Window *window)
{
    const bool focus = window && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS);
    const bool take = focus && SDL_GetAtomicInt(&playing_now) && controls_by_keys() && setting(SETTING_MOUSE_CAMERA);

    if (!window)
        return;
    if (SDL_GetWindowRelativeMouseMode(window) != take && !SDL_SetWindowRelativeMouseMode(window, take))
        fprintf(stderr, "[KEYS] %s\n", SDL_GetError());
    if (SDL_CursorVisible() != controls_by_keys())
        controls_by_keys() ? SDL_ShowCursor() : SDL_HideCursor();
}

/* Until when a key a test holds stays down. Only the game's thread uses it. */
static Uint64 test_until[KEY_CODES];

/* As the system would tell it, so that tests go the whole way through the window's thread. */
static void send_test_key(int code, bool is_down)
{
    static const Uint8 buttons[] = { SDL_BUTTON_LEFT, SDL_BUTTON_MIDDLE, SDL_BUTTON_RIGHT, SDL_BUTTON_X1, SDL_BUTTON_X2 };
    SDL_Event event = { 0 };

    if (code == MOUSE_WHEEL_UP || code == MOUSE_WHEEL_DOWN) {
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.y = !is_down ? 0.0f : code == MOUSE_WHEEL_UP ? 1.0f : -1.0f;
    } else if (code >= MOUSE_LEFT) {
        event.type = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.button = buttons[code - MOUSE_LEFT];
        event.button.down = is_down;
    } else {
        event.type = is_down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.scancode = (SDL_Scancode)code;
        event.key.key = SDL_GetKeyFromScancode((SDL_Scancode)code, SDL_KMOD_NONE, false);
        event.key.down = is_down;
    }
    SDL_PushEvent(&event);
}

bool controls_test_keys(const char *names, int milliseconds)
{
    static const char *const mouse[] = { "mouse-left", "mouse-middle", "mouse-right", "mouse-back", "mouse-forward",
                                         "wheel-up", "wheel-down" };
    char text[128], *rest = text, *name;

    SDL_strlcpy(text, names, sizeof text);
    while ((name = SDL_strtok_r(rest, "+", &rest))) {
        int code = 0;

        for (int i = 0; i < (int)SDL_arraysize(mouse); i++)
            if (!strcmp(name, mouse[i]))
                code = MOUSE_LEFT + i;
        /* SDL's names have spaces, which a line of a script does not. */
        for (char *at = name; *at; at++)
            if (*at == '_')
                *at = ' ';
        if (!code)
            code = (int)SDL_GetScancodeFromName(name);
        if (!code)
            return false;
        send_test_key(code, true);
        test_until[code] = SDL_GetTicks() + (Uint64)milliseconds;
    }
    return true;
}

void controls_test_mouse(int x, int y)
{
    SDL_Event event = { .type = SDL_EVENT_MOUSE_MOTION };

    event.motion.xrel = (float)x;
    event.motion.yrel = (float)y;
    SDL_PushEvent(&event);
}

void controls_test_point(float x, float y)
{
    SDL_SetAtomicInt(&point_x, (int)(x * 65536));
    SDL_SetAtomicInt(&point_y, (int)(y * 65536));
    SDL_AddAtomicInt(&point_moves, 1);
}

bool controls_test_finger(int number, const char *what, float x, float y)
{
    const Uint32 type = !strcmp(what, "down") ? SDL_EVENT_FINGER_DOWN : !strcmp(what, "move") ? SDL_EVENT_FINGER_MOTION
                      : !strcmp(what, "up") ? SDL_EVENT_FINGER_UP : 0;

    /* Without a window window_place() takes 4 by 3 pixels for all of it. */
    if (type && touch_finger(type, (SDL_FingerID)number, x, y, 832, 384))
        controls_tap(4 * x, 3 * y, type == SDL_EVENT_FINGER_UP);
    return type != 0;
}

static bool playing(void)
{
    return harry && frame_number - harry_frame <= 2;
}

void controls_harry(void)
{
    harry = g_ecx;
    harry_frame = frame_number;
}

static int harry_state(void)
{
    return playing() ? MEM16(harry + HARRY_STATE) : -1;
}

static bool aims_sling(int state)
{
    return state >= STATE_SLING_FIRST && state <= STATE_SLING_LAST;
}

static bool aims_throw(int state)
{
    return state == STATE_THROW_BEGIN || state == STATE_THROW_AIM;
}

/* The next of his four things from the one in his hand on, or from the one that is on its way there. -1 when there
 * is no other. */
static int other_item(int step)
{
    const uint32_t things = MEM32(harry + HARRY_THINGS), hand = things ? MEM32(things + THINGS_HAND) : 0;
    int at = step > 0 ? THINGS_PLACES - 1 : 0;

    if (!things)
        return -1;
    for (int i = 0; hand && i < THINGS_PLACES; i++)
        if (MEM32(things + 4 * i) == hand)
            at = i;
    if (item_wanted >= 0)
        at = item_wanted;
    for (int i = 1; i <= THINGS_PLACES; i++) {
        const int place = (at + step * i + 4 * THINGS_PLACES) % THINGS_PLACES;
        const uint32_t thing = MEM32(things + 4 * place);

        if (thing && thing != hand)
            return place;
    }
    return -1;
}

/* Calls a virtual method, with an argument when `argument` is not 0, which it takes off the stack. The registers stay as
 * they were: we are at the start of one of the game's functions. */
static uint32_t ask(uint32_t object, uint32_t method, uint32_t argument)
{
    const uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx;
    uint32_t answer;

    if (argument)
        PUSH32(g_esp, argument);
    PUSH32(g_esp, 0);
    g_ecx = object;
    recomp_lookup(MEM32(MEM32(object) + method))();
    answer = g_eax;
    g_eax = eax;
    g_ecx = ecx;
    g_edx = edx;
    return answer;
}

/* TNT and stink bombs are aimed with the stick down and thrown with it up. */
static bool is_thrown(uint32_t item)
{
    const uint32_t kind = ask(item, ITEM_KIND, 0);

    return kind == ITEM_TNT || kind == ITEM_GRENADE;
}

static void want(int action, bool when)
{
    wants[action] |= when;
}

static bool either(int code, int other)
{
    return keys[code] || keys[other];
}

/* Two keys that pull against each other. */
static float pull(bool to, bool away)
{
    return (float)to - (float)away;
}

static void take_keys(void)
{
    const Uint64 now = SDL_GetTicks();
    static bool waits[KEY_CODES];
    static int tap_waited;

    for (int i = 0; i < KEY_CODES; i++) {
        const bool wheel = i == MOUSE_WHEEL_UP || i == MOUSE_WHEEL_DOWN;
        const int count = SDL_GetAtomicInt(&presses[i]);

        if (test_until[i] && test_until[i] <= now) {
            test_until[i] = 0;
            send_test_key(i, false);
        }
        if (wheel) {
            /* Down for one frame and up for the next, so that each notch counts. */
            keys[i] = count && !waits[i];
            waits[i] = keys[i];
            if (keys[i])
                SDL_AddAtomicInt(&presses[i], -1);
            continue;
        }
        keys[i] = count || SDL_GetAtomicInt(&down[i]);
        if (count)
            SDL_AddAtomicInt(&presses[i], -count);
    }
    /* One frame after the finger was seen, as the page chooses the item only then. */
    if (SDL_GetAtomicInt(&tapped) && tap_waited++) {
        SDL_SetAtomicInt(&tapped, 0);
        tap_waited = 0;
        keys[MOUSE_LEFT] = true;
    }
    for (int i = 0; i < KEYS; i++) {
        acts_before[i] = acts[i];
        acts[i] = false;
        for (int k = 0; k < 2; k++) {
            const int code = key_of((KeyAct)i, k);

            acts[i] |= code > 0 && keys[code];
        }
    }
    turn_x = (float)SDL_SetAtomicInt(&mouse_x, 0) / 256;
    turn_y = (float)SDL_SetAtomicInt(&mouse_y, 0) / 256;
}

static TouchPlace place_of(int state)
{
    if (plays_atari)
        return TOUCH_PLAYS_ATARI;
    if (state < 0)
        return frame_number - page_frame <= 2 ? TOUCH_IN_MENU : TOUCH_NOWHERE;
    if (aims_sling(state))
        return TOUCH_SLINGS;
    if (aims_throw(state))
        return TOUCH_THROWS;
    switch (state) {
    case STATE_LOOK:
        return TOUCH_LOOKS;
    case STATE_VINE_SWING:
    case STATE_VINE_CLIMB:
    case STATE_VINE_TO_STILL:
    case STATE_VINE_STILL:
        return TOUCH_ON_VINE;
    case STATE_RAFT:
        return TOUCH_ON_RAFT;
    case STATE_ICE_PICKS:
        return TOUCH_ON_ICE;
    default:
        return TOUCH_WALKS;
    }
}

/* HEROIC_SHIFT does nothing before Harry has learned one of the two moves that begin with it. */
static unsigned what_he_can(int state)
{
    const uint32_t things = state < 0 ? 0 : MEM32(harry + HARRY_THINGS), hand = things ? MEM32(things + THINGS_HAND) : 0;

    if (state < 0)
        return 0;
    return (hand && is_thrown(hand) ? TOUCH_CAN_THROW : 0)
        | (state == STATE_THROW_AIM || aims_sling(state) ? TOUCH_CAN_LET_GO : 0)
        | (MEM32(harry + HARRY_DASH) || MEM32(harry + HARRY_BREAKDANCE) ? TOUCH_CAN_RUN : 0)
        | (other_item(1) >= 0 ? TOUCH_CAN_CHANGE_ITEM : 0);
}

/* The fingers want the same acts as the keys do, so both can be used at once. */
static void take_fingers(int state)
{
    touch_take(place_of(state), what_he_can(state), &finger);
    for (int i = 0; i < KEYS; i++)
        acts[i] |= finger.acts[i];
    keys[SDL_SCANCODE_ESCAPE] |= finger.back;
    keys[SDL_SCANCODE_RETURN] |= finger.skip;
    turn_x += finger.turn_x;
    turn_y += finger.turn_y;
    if (finger.item >= 0)
        item_wanted = finger.item;
}

/* Whether an act is wanted by another key than the left mouse button, which shoots while Harry aims. */
static bool by_other_key(KeyAct act)
{
    for (int k = 0; k < 2; k++) {
        const int code = key_of(act, k);

        if (code > 0 && code != MOUSE_LEFT && keys[code])
            return true;
    }
    return false;
}

static float limited(float value)
{
    return SDL_clamp(value, -1.0f, 1.0f);
}

/* Each stick has one of the ice picks: it has to rest in the middle first, then be pushed all the way, and one that
 * strikes again too early slips. A key strikes when it is pressed, whichever pick's turn it is, and while it is
 * held at a pace that never slips and is a little slower than the best. */
static void climb_ice(float side, float ahead)
{
    /* The game's own waits, in seconds, and a little more. */
    const float pace = (ahead > 0 ? 0.2f : ahead < 0 ? 0.3f : 0.4f) + 0.1f;
    static bool pressed_before;
    static int strike;
    const bool pressed = side != 0 || ahead != 0;
    const int turn = (MEM32(harry + HARRY_PICK) & 1) ^ 1;
    const bool ready = MEM8(harry + HARRY_PICKS_READY + (uint32_t)turn) != 0;

    strike = pressed && !pressed_before ? 3 : strike - (strike > 0);
    pressed_before = pressed;
    left_x = left_y = 0;
    if (!pressed || !ready || (!strike && MEMF(harry + HARRY_PICK_TIME) < pace))
        return;
    if (turn) {
        right_x = side;
        right_y = ahead;
    } else {
        left_x = side;
        left_y = ahead;
    }
}

/* The sticks of the console: the left one walks, the right one moves Harry's hands and what they hold. */
static void move_sticks(int state)
{
    static bool pulled;
    const float reach = 0.006f * (float)setting(SETTING_MOUSE_SPEED) / 100;
    float side = pull(acts[KEY_RIGHT], acts[KEY_LEFT]), ahead = pull(acts[KEY_FORWARD], acts[KEY_BACK]);

    if (finger.left_x != 0 || finger.left_y != 0) {
        /* A key is pushed all the way or not at all, which is also what the picks and the paddles want. */
        const bool aside = fabsf(finger.left_x) > fabsf(finger.left_y);

        side = aside && fabsf(finger.left_x) > 0.4f ? (finger.left_x > 0 ? 1.0f : -1.0f) : 0;
        ahead = !aside && fabsf(finger.left_y) > 0.4f ? (finger.left_y > 0 ? 1.0f : -1.0f) : 0;
        left_x = finger.left_x;
        left_y = finger.left_y;
    } else {
        left_x = side;
        left_y = ahead;
    }
    right_x = right_y = 0;
    if (!acts[KEY_ITEMS]) {
        right_x = pull(acts[KEY_HANDS_RIGHT], acts[KEY_HANDS_LEFT]);
        right_y = pull(acts[KEY_HANDS_UP], acts[KEY_HANDS_DOWN]);
    }

    if (finger.right_x != 0 || finger.right_y != 0) {
        /* Touch draws the band back and lets it go itself. On the raft each thumb has one of his arms. */
        right_x = finger.right_x;
        right_y = finger.right_y;
        pulled = false;
        return;
    }
    if (aims_sling(state)) {
        /* The band is pulled with the stick down and let go with it up. */
        const bool pulls = keys[MOUSE_LEFT] || acts[KEY_USE];

        if (pulled && !pulls)
            flick = 3;
        pulled = pulls;
        if (pulls)
            right_y = -1;
        else if (flick > 0)
            right_y = flick-- > 0 ? 1.0f : 0.0f;
        return;
    }
    pulled = false;
    flick = 0;

    if (aims_throw(state) && keys[MOUSE_LEFT]) {
        right_y = 1;
    } else if (acts[KEY_USE] && playing()) {
        const uint32_t things = MEM32(harry + HARRY_THINGS), hand = things ? MEM32(things + THINGS_HAND) : 0;
        const bool throws = hand && is_thrown(hand);

        if (!acts_before[KEY_USE]) {
            hands_x = 0;
            hands_y = throws ? -1.0f : 1.0f;
        } else if (!throws) {
            hands_x = limited(hands_x + turn_x * reach);
            hands_y = limited(hands_y - turn_y * reach);
        }
        right_x = hands_x;
        right_y = hands_y;
    }

    if (state == STATE_LOOK) {
        /* Where the stick is, is where he looks. */
        look_x = limited(look_x + turn_x * reach);
        look_y = limited(look_y - (setting(SETTING_MOUSE_INVERT) ? -turn_y : turn_y) * reach);
        if (side == 0)
            left_x = look_x;
        if (ahead == 0)
            left_y = look_y;
    } else {
        look_x = look_y = 0;
    }

    if (acts[KEY_RUN] && (state == STATE_VINE_SWING || state == STATE_VINE_CLIMB || state == STATE_VINE_TO_STILL
                          || state == STATE_VINE_STILL)) {
        right_y = ahead;
        left_y = 0;
    } else if (state == STATE_ICE_PICKS) {
        climb_ice(side, ahead);
    } else if (state == STATE_RAFT && controls_by_touch()) {
        left_x = 0;
    } else if (state == STATE_RAFT) {
        /* Each stick has one of his arms, and to turn one of them paddles. */
        const float paddle = ahead != 0 ? ahead : side != 0 ? 1.0f : 0.0f;

        left_x = 0;
        left_y = side < 0 ? 0 : paddle;
        right_y = side > 0 ? 0 : paddle;
    }
}

static void find_wants(int state)
{
    const bool level = playing(), aims = aims_sling(state) || aims_throw(state);
    const bool up = keys[SDL_SCANCODE_UP], low = keys[SDL_SCANCODE_DOWN];
    const bool before = keys[SDL_SCANCODE_LEFT], after = keys[SDL_SCANCODE_RIGHT];
    const bool enter = either(SDL_SCANCODE_RETURN, SDL_SCANCODE_KP_ENTER), escape = either(SDL_SCANCODE_ESCAPE, SDL_SCANCODE_AC_BACK);
    const bool space_is_free = key_of(KEY_JUMP, 0) != SDL_SCANCODE_SPACE && key_of(KEY_JUMP, 1) != SDL_SCANCODE_SPACE;
    const bool page = frame_number - page_frame <= 2, jump = acts[KEY_JUMP];
    const bool click = keys[MOUSE_LEFT] && !level && (!page || on_item);

    memcpy(wanted, wants, sizeof wanted);
    memset(wants, 0, sizeof wants);

    want(JUMP, jump);
    want(SWIM, jump);
    want(PENGUIN_JUMP, jump);
    want(MONKEY_JUMP, jump);
    want(EMULATOR_FIRE1, jump);
    want(STRIKE, aims ? by_other_key(KEY_STRIKE) : acts[KEY_STRIKE]);
    want(PENGUIN_SLIDE, acts[KEY_STRIKE]);
    want(SCORPION_ATTACK, acts[KEY_STRIKE]);
    want(EMULATOR_FIRE2, acts[KEY_STRIKE]);
    want(EMULATOR_RESET, finger.again || keys[SDL_SCANCODE_BACKSPACE]);
    want(HEROIC_SHIFT, acts[KEY_RUN]);
    want(CROUCH, acts[KEY_CROUCH]);
    want(SUBMERGE, acts[KEY_CROUCH]);
    want(SNEAK, acts[KEY_SNEAK]);
    want(LOOK_AROUND, acts[KEY_LOOK]);
    want(SPIN_CAMERA_LEFT, acts[KEY_TURN_LEFT]);
    want(SPIN_CAMERA_RIGHT, acts[KEY_TURN_RIGHT]);
    want(SLING_ROLL_LEFT, acts[KEY_TURN_LEFT]);
    want(SLING_ROLL_RIGHT, acts[KEY_TURN_RIGHT]);

    want(TOGGLE_QUICK_ITEM, acts[KEY_ITEM_UP] || (acts[KEY_ITEMS] && acts[KEY_HANDS_UP]));
    want(TOGGLE_QUICK_ITEM + 1, acts[KEY_ITEM_RIGHT] || (acts[KEY_ITEMS] && acts[KEY_HANDS_RIGHT]));
    want(TOGGLE_QUICK_ITEM + 2, acts[KEY_ITEM_DOWN] || (acts[KEY_ITEMS] && acts[KEY_HANDS_DOWN]));
    want(TOGGLE_QUICK_ITEM + 3, acts[KEY_ITEM_LEFT] || (acts[KEY_ITEMS] && acts[KEY_HANDS_LEFT]));
    if (level && ((acts[KEY_ITEM_NEXT] && !acts_before[KEY_ITEM_NEXT]) || (acts[KEY_ITEM_BEFORE] && !acts_before[KEY_ITEM_BEFORE])))
        item_wanted = other_item(acts[KEY_ITEM_NEXT] ? 1 : -1);
    /* While one thing is put away or taken out the game does not listen. */
    if (item_wanted >= 0 && (state < STATE_CHANGES_FIRST || state > STATE_CHANGES_LAST)) {
        want(TOGGLE_QUICK_ITEM + item_wanted, true);
        item_wanted = -1;
    }

    want(SELECT, enter || jump || (click && !(page && on_value)));
    want(NEXT, enter || jump || click);
    want(DISMISS_DIALOG, enter || jump || click);
    want(START_GAME, enter || jump || click || escape);
    want(SKIP_CINEMATIC, enter || jump || escape);
    want(SKIP_THIS_SCREEN, enter || jump || click);
    want(SKIP_ALL_SCREENS, escape);
    /* An Atari game begins with a pause, and on Escape it would be left at once. */
    want(PAUSE, (plays_atari ? enter || finger.pause : escape) || pauses);
    want(EXIT_EMULATOR, escape);
    want(CANCEL, escape || keys[SDL_SCANCODE_BACKSPACE] || acts[KEY_RUN] || (space_is_free && keys[SDL_SCANCODE_SPACE])
                 || (keys[MOUSE_RIGHT] && !level));
    want(QUIT, keys[SDL_SCANCODE_TAB] && !level);
    want(DISPLAY_LEGEND, keys[SDL_SCANCODE_F] || by_other_key(KEY_STRIKE));

    want(NAVIGATE_UP, up || (keys[MOUSE_WHEEL_UP] && !level));
    want(NAVIGATE_DOWN, low || (keys[MOUSE_WHEEL_DOWN] && !level));
    want(NAVIGATE_LEFT, before || (click && page && on_value < 0));
    want(NAVIGATE_RIGHT, after || (click && page && on_value > 0));
    want(EMULATOR_UP, up);
    want(EMULATOR_DOWN, low);
    want(EMULATOR_LEFT, before);
    want(EMULATOR_RIGHT, after);
    if (!level) {
        want(GRID_UP, up || acts[KEY_FORWARD]);
        want(GRID_DOWN, low || acts[KEY_BACK]);
        want(GRID_LEFT, before || acts[KEY_LEFT]);
        want(GRID_RIGHT, after || acts[KEY_RIGHT]);
    }
}

/* On the game's thread. The menu gets some frames to open before everything stands still. */
static void wait_while_away(void)
{
    enum { PRESSED = 2, OPENS = 20 };
    static int frames;

    if (!SDL_GetAtomicInt(&is_away)) {
        if (frames)
            touch_release();
        frames = 0;
        pauses = false;
        return;
    }
    pauses = frames < PRESSED && playing();
    if (++frames < OPENS)
        return;
    while (SDL_GetAtomicInt(&is_away))
        SDL_Delay(30);
}

void controls_frame(void)
{
    int state;

    wait_while_away();
    frame_number++;
    take_keys();
    state = harry_state();
    take_fingers(state);
    SDL_SetAtomicInt(&playing_now, playing());
    /* The page with the controller names the buttons as they are in a level, so there they stay so. */
    SDL_SetAtomicInt(&meaning_now, plays_atari ? BUTTONS_IN_ATARI : playing() ? BUTTONS_IN_LEVEL : controller_style() == BUTTONS_NINTENDO
                     && !menu_shows_controller() ? BUTTONS_IN_SWITCH_MENU : BUTTONS_IN_MENU);
    move_sticks(state);
    find_wants(state);
    if (controls_by_touch())
        button_pictures_use(BUTTONS_TOUCH, controls_meaning());
    else if (controls_by_keys())
        button_pictures_use(menu_shows_controller() && !playing() ? controller_style() : BUTTONS_KEYS, controls_meaning());
}

/* The stick that is pushed further counts, the controller's or ours. */
static void push(uint32_t at, float x, float y)
{
    const float theirs_x = MEMF(at), theirs_y = MEMF(at + 4);

    if (x * x + y * y > theirs_x * theirs_x + theirs_y * theirs_y) {
        MEMF(at) = x;
        MEMF(at + 4) = y;
    }
}

static uint32_t directions(float x, float y, int shift)
{
    uint32_t bits = 0;

    bits |= y > 0.5f ? LEFT_UP : 0;
    bits |= x > 0.5f ? LEFT_RIGHT : 0;
    bits |= y < -0.5f ? LEFT_DOWN : 0;
    bits |= x < -0.5f ? LEFT_LEFT : 0;
    return bits << shift;
}

/* The controller's buttons as the player gave them to the acts, and in the menus of a Switch controller as its letters say.
 * What is down while they begin to mean something else does nothing until it is let go. */
static uint32_t given_buttons(uint32_t down)
{
    enum { BUTTONS = 0xFFFF };
    static ButtonMeaning before = BUTTONS_IN_MENU;
    static uint32_t left_over;
    const ButtonMeaning meaning = controls_meaning();
    const uint32_t all = (down & BUTTONS) | gamepad_paddles() << PAD_PADDLE_1;

    if (meaning != before)
        left_over = all;
    before = meaning;
    left_over &= all;
    if (pad_as_made() && controller_style() != BUTTONS_NINTENDO)
        return down;
    down &= ~(uint32_t)BUTTONS;
    if (meaning == BUTTONS_IN_LEVEL)
        return down | pad_translate(all & ~left_over);
    return down | (BUTTONS & (meaning == BUTTONS_IN_SWITCH_MENU ? pad_swap_confirm(all & ~left_over) : all & ~left_over));
}

void controls_feed(const ControlAddresses *game)
{
    static uint32_t fed_frame;
    const uint32_t actions = MEM32(g_ecx), state = MEM32(g_esp + 4);
    const uint32_t pads = MEM32(game->pads), pad = pads ? MEM32(pads) : 0;
    const bool ours = pad && state == pad + PAD_STATE;

    /* More than one object is made from the same state, which must not be changed twice. */
    if (ours && fed_frame != frame_number) {
        bool any = false;

        fed_frame = frame_number;
        for (int i = 0; i < KEYS; i++)
            any |= acts[i];
        for (int i = 0; i < ACTIONS; i++)
            any |= wants[i];
        push(state + STATE_LEFT_X, left_x, left_y);
        push(state + STATE_RIGHT_X, right_x, right_y);
        MEM32(state) = given_buttons(MEM32(state));
        MEM32(state) |= directions(left_x, left_y, 0) | directions(right_x, right_y, 4) | (any ? ANY_KEY : 0);
    }
    if (ours) {
        /* The same buttons as before would keep what was held, ours included. */
        if (MEM32(actions + ACTIONS_BEFORE) == MEM32(actions + ACTIONS_BUTTONS))
            MEM32(actions + ACTIONS_BEFORE) = ~MEM32(actions + ACTIONS_BUTTONS);
    }
    library_original(game->make_actions);
    if (!ours)
        return;
    plays_atari = MEM32(game->atari) && MEM32(MEM32(game->atari) + ATARI_GAME);
    for (uint32_t at = MEM32(actions + ACTIONS_FIRST); at; at = MEM32(at + ACTION_NEXT)) {
        const uint32_t number = MEM32(at + ACTION_NUMBER);
        uint32_t flags = MEM32(at + ACTION_FLAGS);

        if (number >= ACTIONS)
            continue;
        flags |= wants[number] ? FLAG_HELD : 0;
        flags |= wants[number] && !wanted[number] ? FLAG_PRESSED : 0;
        flags |= !wants[number] && wanted[number] ? FLAG_RELEASED : 0;
        MEM32(at + ACTION_FLAGS) = flags;
    }
}

/* Radians for a count of the mouse. */
static float radians(void)
{
    return 0.0025f * (float)setting(SETTING_MOUSE_SPEED) / 100;
}

/* The camera keeps its way around Harry as an angle, a height and a distance and moves each towards the one it
 * wants. The mouse changes both, so the camera stays where it was put, and the game looks after the walls. */
void controls_camera(void)
{
    static Uint64 moved;
    static uint32_t held;
    const uint32_t camera = g_ecx;
    const int back = setting(SETTING_CAMERA_RETURN), state = harry_state();
    const bool hands = acts[KEY_USE] && playing() && !aims_throw(state);
    float least, most;

    if ((!setting(SETTING_MOUSE_CAMERA) && !controls_by_touch()) || !harry || MEM32(camera + CAMERA_TARGET) != harry)
        return;
    if ((turn_x != 0 || turn_y != 0) && !hands && !aims_sling(state) && !aims_throw(state) && state != STATE_LOOK) {
        moved = SDL_GetTicks();
        held = camera;
        MEMF(camera + CAMERA_YAW) += turn_x * radians();
        least = MEMF(camera + CAMERA_PITCH_LEAST);
        most = MEMF(camera + CAMERA_PITCH_MOST);
        /* Level with his feet the camera is in the ground. */
        least = SDL_max(least, 0.12f);
        most = SDL_max(most, least);
        MEMF(camera + CAMERA_PITCH) = SDL_clamp(MEMF(camera + CAMERA_PITCH)
            + (setting(SETTING_MOUSE_INVERT) ? -turn_y : turn_y) * radians(), least, most);
        turn_x = turn_y = 0;
    }
    if (held != camera || !moved || (back && SDL_GetTicks() - moved > (Uint64)back * 1000))
        return;
    MEMF(camera + CAMERA_YAW_WANTED) = MEMF(camera + CAMERA_YAW);
    MEMF(camera + CAMERA_PITCH_WANTED) = MEMF(camera + CAMERA_PITCH);
}

/* The stick turns Harry at a steady speed; the mouse turns him as far as it moves. */
void controls_aim(void)
{
    const uint32_t him = g_ecx;

    if (him != harry || (turn_x == 0 && turn_y == 0))
        return;
    MEMF(him + HARRY_TURN) -= turn_x * radians();
    MEMF(him + HARRY_AIM) = SDL_clamp(MEMF(him + HARRY_AIM)
        - (setting(SETTING_MOUSE_INVERT) ? -turn_y : turn_y) * radians(), -0.9f, 1.2f);
    turn_x = turn_y = 0;
}

/* The item in whose line the pointer is, and of two in one line the nearer. A finger has to be on the words, unless there
 * is a value further on in the line. */
static uint32_t item_at(const ControlAddresses *game, uint32_t page, float x, float y)
{
    float best = 0.045f;
    uint32_t found = 0;

    for (uint32_t entry = MEM32(page + PAGE_ITEMS); entry; entry = MEM32(entry + ENTRY_NEXT)) {
        const uint32_t item = MEM32(entry + ENTRY_ITEM), place = ask(item, ITEM_PLACE, 0);
        const float far = fabsf(MEMF(place + 8) + 0.02f - y) + 0.02f * fabsf(MEMF(place) - x);

        if (!(MEM32(item + ITEM_FLAGS) & ITEM_CAN_BE_CHOSEN) || far >= best
            || (controls_by_touch() && MEM32(item) == game->text_item && fabsf(MEMF(place) - x) > 0.2f))
            continue;
        best = far;
        found = item;
    }
    return found;
}

/* Values stand on the right page of the notebook, between two arrows. */
#define BEFORE_VALUE 0.49f
#define MIDDLE_OF_VALUE 0.6f

static void sound_of_moving(const ControlAddresses *game)
{
    const uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx, sound = MEM32(game->menu_moved);

    if (!sound)
        return;
    PUSH32(g_esp, 0);
    recomp_lookup(sound)();
    g_eax = eax;
    g_ecx = ecx;
    g_edx = edx;
}

void controls_page(const ControlAddresses *game)
{
    static int moves;
    const uint32_t page = g_ecx, chosen = MEM32(page + PAGE_CHOSEN);
    const int now = SDL_GetAtomicInt(&point_moves);
    const float x = (float)SDL_GetAtomicInt(&point_x) / 65536;
    uint32_t item;

    page_frame = frame_number;
    if (now == moves || !chosen)
        return;
    moves = now;
    item = item_at(game, page, x, (float)SDL_GetAtomicInt(&point_y) / 65536);
    on_item = item != 0;
    on_value = !item || (MEM32(item) != game->choice && MEM32(item) != game->slider) ? 0
             : x > BEFORE_VALUE && x < MIDDLE_OF_VALUE ? -1 : 1;
    if (!item || item == chosen)
        return;
    sound_of_moving(game);
    ask(page, PAGE_CHOOSE, item);
}

void controls_question(const ControlAddresses *game)
{
    static int moves;
    const uint32_t question = g_ecx, answers = MEM32(question + QUESTION_ANSWERS);
    const int now = SDL_GetAtomicInt(&point_moves);
    const float x = (float)SDL_GetAtomicInt(&point_x) / 65536, y = (float)SDL_GetAtomicInt(&point_y) / 65536;
    float line, at;

    page_frame = frame_number;
    on_value = 0;
    /* Only an OK, for which a click anywhere will do. */
    if (answers <= 1)
        on_item = true;
    if (now == moves || answers <= 1)
        return;
    moves = now;
    line = MEMF(question + QUESTION_HEIGHT) / (float)answers;
    /* The words stand in the upper half of their lines. Half a line above and below them still counts. */
    at = (y - MEMF(question + QUESTION_FIRST)) / line + 0.25f;
    on_item = at > -0.5f && at < (float)answers + 0.5f && !(controls_by_touch() && fabsf(x - 0.5f) > 0.2f);
    at = SDL_clamp(floorf(at), 0.0f, (float)answers - 1);
    if (!on_item || MEM32(question + QUESTION_CHOSEN) == (uint32_t)at)
        return;
    sound_of_moving(game);
    MEM32(question + QUESTION_CHOSEN) = (uint32_t)at;
}

