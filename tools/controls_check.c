/* Checks the keys and the buttons a player can give away, without the game.

       python tools/build.py --program
       build/release/bin/controls-check
       build/release/bin/controls-check --controllers     what is connected, and as what it is known
       build/release/bin/controls-check --press 60        what is pressed on them for so many seconds

   One line a check. Ends with 1 when one of them fails. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "button_pictures.h"
#include "controls.h"
#include "disc.h"
#include "keys.h"
#include "pad_buttons.h"
#include "switch2.h"
#include "xinput_xbox.h"

static int failed;

static void check(int good, const char *what)
{
    printf("%-6s %s\n", good ? "ok" : "FAILED", what);
    failed |= !good;
}

/* No key stands for two acts. */
static int keys_are_single(void)
{
    static int used[KEY_CODES];

    memset(used, 0, sizeof used);
    for (int i = 0; i < KEYS; i++)
        for (int k = 0; k < 2; k++) {
            const int code = key_of((KeyAct)i, k);

            if (code && used[code]++)
                return 0;
        }
    return 1;
}

/* The table of the PC version's Start.exe (docs/game-notes/controls.md). */
static int keys_are_of_2004(void)
{
    static const struct { KeyAct act; int code; } table[] = {
        { KEY_FORWARD, SDL_SCANCODE_W }, { KEY_BACK, SDL_SCANCODE_S }, { KEY_LEFT, SDL_SCANCODE_A },
        { KEY_RIGHT, SDL_SCANCODE_D }, { KEY_HANDS_UP, SDL_SCANCODE_UP }, { KEY_HANDS_DOWN, SDL_SCANCODE_DOWN },
        { KEY_HANDS_LEFT, SDL_SCANCODE_LEFT }, { KEY_HANDS_RIGHT, SDL_SCANCODE_RIGHT }, { KEY_JUMP, SDL_SCANCODE_KP_2 },
        { KEY_CROUCH, SDL_SCANCODE_KP_8 }, { KEY_STRIKE, SDL_SCANCODE_KP_4 }, { KEY_RUN, SDL_SCANCODE_KP_6 },
        { KEY_LOOK, SDL_SCANCODE_KP_1 }, { KEY_SNEAK, SDL_SCANCODE_KP_3 }, { KEY_TURN_LEFT, SDL_SCANCODE_KP_7 },
        { KEY_TURN_RIGHT, SDL_SCANCODE_KP_9 }, { KEY_ITEMS, SDL_SCANCODE_KP_5 }
    };

    for (size_t i = 0; i < sizeof table / sizeof *table; i++)
        if (key_of(table[i].act, 0) != table[i].code)
            return 0;
    return 1;
}

static int everything_has_a_name(void)
{
    char name[64];

    for (int language = 0; language < LANGUAGES; language++) {
        for (int i = 0; i < KEYS; i++) {
            if (!key_act_name((KeyAct)i, language))
                return 0;
            key_name(name, sizeof name, key_of((KeyAct)i, 0), language);
            if (!name[0])
                return 0;
        }
        for (int style = BUTTONS_2001; style <= BUTTONS_GAMECUBE; style++)
            for (int i = 0; i < PAD_BUTTONS; i++)
                if (!pad_name((PadButton)i, (ButtonStyle)style, language))
                    return 0;
    }
    return 1;
}

/* Controllers made by SDL with the numbers of real ones. */
static void check_styles(void)
{
    static const struct { const char *name; Uint16 vendor, product; ButtonStyle style; } known[] = {
        { "Xbox 360", 0x045E, 0x028E, BUTTONS_XBOX }, { "Xbox One", 0x045E, 0x02EA, BUTTONS_XBOX },
        { "Xbox Series", 0x045E, 0x0B12, BUTTONS_XBOX }, { "Xbox Elite Series 2", 0x045E, 0x0B00, BUTTONS_XBOX },
        { "PlayStation 3", 0x054C, 0x0268, BUTTONS_PLAYSTATION }, { "PlayStation 4", 0x054C, 0x05C4, BUTTONS_PLAYSTATION },
        { "PlayStation 4, second model", 0x054C, 0x09CC, BUTTONS_PLAYSTATION },
        { "PlayStation 5", 0x054C, 0x0CE6, BUTTONS_PLAYSTATION }, { "PlayStation 5 Edge", 0x054C, 0x0DF2, BUTTONS_PLAYSTATION },
        { "Switch Pro", 0x057E, 0x2009, BUTTONS_NINTENDO }, { "Switch 2 Pro", 0x057E, 0x2069, BUTTONS_NINTENDO }
    };

    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        printf("       controllers left out: %s\n", SDL_GetError());
        return;
    }
    for (size_t i = 0; i < SDL_arraysize(known); i++) {
        SDL_VirtualJoystickDesc about;
        SDL_JoystickID id;
        SDL_Gamepad *pad;
        char what[96];

        SDL_INIT_INTERFACE(&about);
        about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        about.naxes = SDL_GAMEPAD_AXIS_COUNT;
        about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        about.name = known[i].name;
        about.vendor_id = known[i].vendor;
        about.product_id = known[i].product;
        id = SDL_AttachVirtualJoystick(&about);
        pad = id ? SDL_OpenGamepad(id) : NULL;
        SDL_snprintf(what, sizeof what, "a controller of the kind %s gets its own signs", known[i].name);
        check(pad && button_style_of(pad) == known[i].style, what);
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
    }
    SDL_Quit();
}

/* What gamepads.c tells the rest of the game. */
static ButtonStyle shown;

void controls_pad_used(void) {}
bool controls_by_keys(void) { return false; }
bool controls_by_touch(void) { return false; }
ButtonMeaning controls_meaning(void) { return BUTTONS_IN_LEVEL; }
void button_pictures_use(ButtonStyle controller, ButtonMeaning meaning)
{
    (void)meaning;
    shown = controller;
}

static SDL_JoystickID made(Uint16 vendor, Uint16 product)
{
    SDL_VirtualJoystickDesc about;

    SDL_INIT_INTERFACE(&about);
    about.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    about.naxes = SDL_GAMEPAD_AXIS_COUNT;
    about.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    about.vendor_id = vendor;
    about.product_id = product;
    return SDL_AttachVirtualJoystick(&about);
}

/* The state of the game's first port, with one button of a controller held. */
static WORD first_port(SDL_JoystickID id, SDL_GamepadButton button)
{
    SDL_Joystick *stick = SDL_OpenJoystick(id);
    XBOX_INPUT_STATE state;

    memset(&state, 0, sizeof state);
    SDL_SetJoystickVirtualButton(stick, button, true);
    xbox_InputGetState(0, &state);
    SDL_SetJoystickVirtualButton(stick, button, false);
    SDL_UpdateGamepads();
    SDL_CloseJoystick(stick);
    return state.Gamepad.wButtons;
}

static void check_two_controllers(void)
{
    SDL_JoystickID sony, nintendo;
    XBOX_INPUT_STATE rest;

    /* Those on the desk stay out of it. */
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0x054C/0x0CE6,0x057E/0x2009");
    if (!SDL_Init(SDL_INIT_GAMEPAD))
        return;
    sony = made(0x054C, 0x0CE6);
    nintendo = made(0x057E, 0x2009);
    SDL_UpdateGamepads();
    xbox_InputGetState(0, &rest);
    check(shown == BUTTONS_PLAYSTATION, "the first of two controllers is the game's at first");
    check(first_port(nintendo, SDL_GAMEPAD_BUTTON_START) & XBOX_GAMEPAD_START && shown == BUTTONS_NINTENDO,
          "the game listens to the second one as soon as it is used");
    check(first_port(sony, SDL_GAMEPAD_BUTTON_BACK) & XBOX_GAMEPAD_BACK && shown == BUTTONS_PLAYSTATION,
          "and to the first one again");
    SDL_DetachVirtualJoystick(sony);
    SDL_UpdateGamepads();
    xbox_InputGetState(0, &rest);
    check(shown == BUTTONS_NINTENDO, "the one that is left takes over when the other is unplugged");
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT);
}

/* As the game would show it. A joystick that is no gamepad to SDL has no buttons for us. */
static int list_controllers(void)
{
    static const char *const styles[] = { "original", "Xbox", "PlayStation", "Switch", "GameCube" };
    SDL_JoystickID *all;
    int count = 0;

    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    /* Some drivers need a moment to ask what is there. */
    for (int i = 0; i < 20; i++) {
        SDL_PumpEvents();
        SDL_Delay(50);
    }
    all = SDL_GetJoysticks(&count);
    printf("%d connected\n", count);
    for (int i = 0; i < count; i++) {
        SDL_Gamepad *pad = SDL_OpenGamepad(all[i]);
        int paddles = 0;

        printf("%s (%04X:%04X)", SDL_GetJoystickNameForID(all[i]), SDL_GetJoystickVendorForID(all[i]),
               SDL_GetJoystickProductForID(all[i]));
        if (!pad) {
            SDL_Joystick *stick = SDL_OpenJoystick(all[i]);
            char guid[40];

            SDL_GUIDToString(SDL_GetJoystickGUIDForID(all[i]), guid, sizeof guid);
            printf(": not known as a gamepad, %s with %d axes, %d buttons, %d hats\n", guid, SDL_GetNumJoystickAxes(stick),
                   SDL_GetNumJoystickButtons(stick), SDL_GetNumJoystickHats(stick));
            SDL_CloseJoystick(stick);
            continue;
        }
        for (int button = SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1; button <= SDL_GAMEPAD_BUTTON_LEFT_PADDLE2; button++)
            paddles += SDL_GamepadHasButton(pad, (SDL_GamepadButton)button);
        printf(": %s, shown with the signs of %s, %d paddles\n", SDL_GetGamepadStringForType(SDL_GetGamepadType(pad)),
               styles[button_style_of(pad)], paddles);
        SDL_CloseGamepad(pad);
    }
    SDL_free(all);
    SDL_Quit();
    return 0;
}

/* The names are SDL's, by place: "a" is the lowest face button. */
static int watch_controllers(int seconds)
{
    const Uint64 end = SDL_GetTicks() + (Uint64)seconds * 1000;
    int reached[SDL_GAMEPAD_AXIS_COUNT] = { 0 };

    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    while (SDL_GetTicks() < end) {
        SDL_Event event;

        SDL_Delay(5);
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
                SDL_Gamepad *pad = SDL_OpenGamepad(event.gdevice.which);

                printf("%s\n", SDL_GetGamepadName(pad));
                switch2_opened(pad);
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                SDL_Gamepad *pad = SDL_GetGamepadFromID(event.gbutton.which);
                const PadButton button = pad_pressed_by(&event);

                printf("%s: %s, for us %s\n", SDL_GetGamepadName(pad),
                       SDL_GetGamepadStringForButton((SDL_GamepadButton)event.gbutton.button),
                       button == PAD_BUTTONS ? "nothing" : pad_name(button, button_style_of(pad), ENGLISH));
            } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
                SDL_Gamepad *pad = SDL_GetGamepadFromID(event.gaxis.which);
                const int value = switch2_axis(pad, (SDL_GamepadAxis)event.gaxis.axis, event.gaxis.value);

                /* Once for each end a stick or a trigger reaches. */
                if (abs(value) > 30000 && reached[event.gaxis.axis] != (value > 0 ? 1 : -1))
                    printf("%s: %s %d, measured %d\n", SDL_GetGamepadName(pad),
                           SDL_GetGamepadStringForAxis((SDL_GamepadAxis)event.gaxis.axis), value, event.gaxis.value);
                if (abs(value) > 30000 || abs(value) < 8000)
                    reached[event.gaxis.axis] = abs(value) < 8000 ? 0 : value > 0 ? 1 : -1;
            }
            fflush(stdout);
        }
    }
    SDL_Quit();
    return 0;
}

int main(int argc, char **argv)
{
    int same = 1;

    switch2_teach();
    if (argc > 2 && !strcmp(argv[1], "--press"))
        return watch_controllers(atoi(argv[2]));
    if (argc > 1 && !strcmp(argv[1], "--controllers"))
        return list_controllers();

    check(key_set() == KEYS_OURS && keys_are_single(), "our keys are set at first, and each has one action");
    key_set_change(KEYS_2004);
    check(key_set() == KEYS_2004 && keys_are_of_2004() && keys_are_single(), "\"PC 2004\" has the keys of that version");
    key_set_change(KEYS_OURS);
    key_change(KEY_JUMP, 0, SDL_SCANCODE_W);
    check(key_set() == KEYS_OWN && key_of(KEY_JUMP, 0) == SDL_SCANCODE_W && !key_of(KEY_FORWARD, 0),
          "a key that is given away leaves the action that had it");
    key_set_change(KEYS_OURS);
    check(key_set() == KEYS_OURS, "the set brings our keys back");

    for (int i = 0; i < PAD_PADDLE_1; i++)
        same &= pad_translate(1u << i) == 1u << i;
    check(pad_as_made() && same, "a controller's buttons are what they are at first");
    pad_change(PAD_FOR_JUMP, PAD_WEST);
    check(pad_translate(1u << PAD_WEST) == 1u << PAD_SOUTH && pad_translate(1u << PAD_SOUTH) == 1u << PAD_WEST,
          "two buttons change places");
    pad_reset();
    pad_change(PAD_FOR_SNEAK, PAD_PADDLE_2);
    check(pad_translate(1u << PAD_PADDLE_2) == 1u << PAD_LEFT_SHOULDER && !pad_translate(1u << PAD_PADDLE_3)
          && !pad_translate(1u << PAD_LEFT_SHOULDER), "a paddle takes over a button");
    pad_reset();
    check(pad_as_made(), "the buttons go back to the original");
    check(pad_swap_confirm(1u << PAD_EAST) == 1u << PAD_SOUTH && pad_swap_confirm(1u << PAD_SOUTH) == 1u << PAD_EAST
          && pad_swap_confirm(1u << PAD_START) == 1u << PAD_START, "A chooses in the menus of a Switch controller");
    check(everything_has_a_name(), "everything has a name in every language");
    check_styles();
    check_two_controllers();
    return failed;
}
