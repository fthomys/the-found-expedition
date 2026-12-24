#include "pads.h"

#include <stdlib.h>
#include <string.h>

#include "../button_pictures.h"
#include "../log.h"
#include "../switch2.h"
#include "ui.h"

enum { TILTED = 18000, UPRIGHT = 11000 };                   /* of 32767 */
enum { BEFORE_REPEAT = 400, REPEAT = 130, SETTLING = 300 }; /* milliseconds */

static bool wanted_now, only_made;
/* A button that is still down from the game or a file dialog comes as a new press when the window is back. */
static Uint64 deaf_until;
static struct {
    int x, y;
    bool by_stick;
    Uint64 next;
} held;

static void let_go(void)
{
    held.x = held.y = 0;
}

static void settle(void)
{
    let_go();
    deaf_until = SDL_GetTicks() + SETTLING;
}

void pads_follow(bool wanted)
{
    Uint64 before;

    if (wanted == wanted_now)
        return;
    wanted_now = wanted;
    settle();
    if (!wanted) {
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        return;
    }
    before = SDL_GetTicks();
    if (SDL_InitSubSystem(SDL_INIT_GAMEPAD))
        log_line(LOG_DEBUG, "launcher", "looked for controllers in %d ms", (int)(SDL_GetTicks() - before));
    else
        log_line(LOG_WARN, "launcher", "no controllers: %s", SDL_GetError());
}

static SDL_JoystickID used;

bool pads_style(ButtonStyle *style)
{
    SDL_Gamepad *pad = SDL_GetGamepadFromID(used);
    SDL_JoystickID *all = pad ? NULL : SDL_GetGamepads(NULL);

    for (int i = 0; !pad && all && all[i]; i++)
        pad = SDL_GetGamepadFromID(all[i]);
    SDL_free(all);
    if (pad)
        *style = button_style_of(pad);
    return pad != NULL;
}

static void in_use(SDL_JoystickID id)
{
    used = id;
    ui_controller(button_style_of(SDL_GetGamepadFromID(id)));
}

static void add(SDL_JoystickID id)
{
    SDL_Gamepad *pad;

    if (only_made && !SDL_IsJoystickVirtual(id))
        return;
    pad = SDL_OpenGamepad(id);
    if (!pad) {
        log_line(LOG_WARN, "launcher", "cannot open a controller: %s", SDL_GetError());
        return;
    }
    log_line(LOG_INFO, "launcher", "controller: %s", SDL_GetGamepadName(pad));
    switch2_opened(pad);
    /* Who starts with a controller in hand sees at once where it is. */
    if (ui_untouched()) {
        in_use(id);
        ui_go(0, 0, false);
    }
}

static void direct(int x, int y, bool by_stick)
{
    held.x = x;
    held.y = y;
    held.by_stick = by_stick;
    held.next = SDL_GetTicks() + BEFORE_REPEAT;
    ui_go(x, y, false);
}

static bool direction_of(Uint8 button, int *x, int *y)
{
    *x = (button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - (button == SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    *y = (button == SDL_GAMEPAD_BUTTON_DPAD_DOWN) - (button == SDL_GAMEPAD_BUTTON_DPAD_UP);
    return *x || *y;
}

static void wish(UiWish which)
{
    ui_ask(which);
    ui_go(0, 0, false);
}

/* On a Switch controller A lies to the right and B below it, and there A chooses too. */
static void press(Uint8 button, bool a_is_right)
{
    int x, y;

    if (a_is_right && (button == SDL_GAMEPAD_BUTTON_SOUTH || button == SDL_GAMEPAD_BUTTON_EAST))
        button = button == SDL_GAMEPAD_BUTTON_SOUTH ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH;

    if (direction_of(button, &x, &y))
        direct(x, y, false);
    else if (button == SDL_GAMEPAD_BUTTON_SOUTH)
        ui_press();
    else if (button == SDL_GAMEPAD_BUTTON_EAST)
        wish(UI_BACK);
    else if (button == SDL_GAMEPAD_BUTTON_START)
        wish(UI_PLAY);
    else if (button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
        wish(UI_BEFORE);
    else if (button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
        wish(UI_AFTER);
}

static void release(Uint8 button)
{
    int x, y;

    if (direction_of(button, &x, &y) && !held.by_stick && x == held.x && y == held.y)
        let_go();
}

static void lean(SDL_JoystickID id)
{
    SDL_Gamepad *pad = SDL_GetGamepadFromID(id);
    const int x = switch2_axis(pad, SDL_GAMEPAD_AXIS_LEFTX, SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX));
    const int y = switch2_axis(pad, SDL_GAMEPAD_AXIS_LEFTY, SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY));
    const int most = SDL_max(abs(x), abs(y)), less = SDL_min(abs(x), abs(y));
    const int to_x = abs(x) > abs(y) ? (x > 0) - (x < 0) : 0, to_y = to_x ? 0 : (y > 0) - (y < 0);
    const bool leans = held.by_stick && (held.x || held.y);

    if (leans && most < UPRIGHT) {
        let_go();
        return;
    }
    /* Between two directions it stays with the one it has. */
    if (most < TILTED || (leans && ((to_x == held.x && to_y == held.y) || 5 * most < 7 * less)))
        return;
    in_use(id);
    direct(to_x, to_y, true);
}

void pads_event(const SDL_Event *event)
{
    switch (event->type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        add(event->gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        SDL_CloseGamepad(SDL_GetGamepadFromID(event->gdevice.which));
        let_go();
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (SDL_GetTicks() < deaf_until)
            break;
        press(event->gbutton.button, button_style_of(SDL_GetGamepadFromID(event->gbutton.which)) == BUTTONS_NINTENDO);
        in_use(event->gbutton.which);
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        release(event->gbutton.button);
        break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (SDL_GetTicks() >= deaf_until
            && (event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY))
            lean(event->gaxis.which);
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        settle();
        break;
    default:
        break;
    }
}

bool pads_repeat(void)
{
    if (!held.x && !held.y)
        return false;
    if (SDL_GetTicks() >= held.next) {
        ui_go(held.x, held.y, true);
        held.next = SDL_GetTicks() + REPEAT;
    }
    return true;
}

static SDL_JoystickID made;

void pads_only_made(void)
{
    only_made = true;
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
}

void pads_make(const char *kind)
{
    SDL_VirtualJoystickDesc about;

    SDL_INIT_INTERFACE(&about);
    about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    about.naxes = SDL_GAMEPAD_AXIS_COUNT;
    about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    about.name = kind;
    /* The numbers SDL knows a DualSense, a Switch Pro and an Xbox 360 controller by. */
    about.vendor_id = !strcmp(kind, "playstation") ? 0x054C : !strcmp(kind, "nintendo") ? 0x057E : 0x045E;
    about.product_id = !strcmp(kind, "playstation") ? 0x0CE6 : !strcmp(kind, "nintendo") ? 0x2009 : 0x028E;
    if (made)
        SDL_DetachVirtualJoystick(made);
    made = SDL_AttachVirtualJoystick(&about);
    if (!made)
        log_line(LOG_ERROR, "launcher", "no controller for the test: %s", SDL_GetError());
    deaf_until = 0;
}

void pads_push(const char *button)
{
    SDL_Joystick *stick = SDL_GetJoystickFromID(made);
    const SDL_GamepadButton which = SDL_GetGamepadButtonFromString(button);

    for (int down = 1; down >= 0; down--) {
        if (!stick || !SDL_SetJoystickVirtualButton(stick, which, down))
            log_line(LOG_ERROR, "launcher", "cannot push %s: %s", button, SDL_GetError());
        SDL_UpdateGamepads();
    }
}

void pads_tilt(float x, float y)
{
    SDL_Joystick *stick = SDL_GetJoystickFromID(made);

    if (!stick || !SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFTX, (Sint16)(x * SDL_JOYSTICK_AXIS_MAX))
        || !SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFTY, (Sint16)(y * SDL_JOYSTICK_AXIS_MAX)))
        log_line(LOG_ERROR, "launcher", "cannot tilt: %s", SDL_GetError());
    SDL_UpdateGamepads();
}
