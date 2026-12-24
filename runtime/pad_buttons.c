#include "pad_buttons.h"

#include <SDL3/SDL.h>

#include "disc.h"
#include "settings.h"

#define PAD_ROW(act, text, button) { KEY_##act, button },
static const struct { KeyAct key; PadButton asked; } acts[PAD_ACT_COUNT] = { PAD_ACTS(PAD_ROW) };

KeyAct pad_act_key(PadAct act)
{
    return acts[act].key;
}

PadButton pad_asked(PadAct act)
{
    return acts[act].asked;
}

PadButton pad_pressed(PadAct act)
{
    return (PadButton)setting((SettingId)(SETTING_PADS + (int)act));
}

void pad_change(PadAct act, PadButton button)
{
    const PadButton free = pad_pressed(act);

    for (int i = 0; i < PAD_ACT_COUNT; i++)
        if (i != (int)act && pad_pressed((PadAct)i) == button)
            setting_change((SettingId)(SETTING_PADS + i), (int)free);
    setting_change((SettingId)(SETTING_PADS + (int)act), (int)button);
}

bool pad_as_made(void)
{
    for (int i = 0; i < PAD_ACT_COUNT; i++)
        if (pad_pressed((PadAct)i) != acts[i].asked)
            return false;
    return true;
}

void pad_reset(void)
{
    for (int i = 0; i < PAD_ACT_COUNT; i++)
        if (pad_pressed((PadAct)i) != acts[i].asked)
            setting_change((SettingId)(SETTING_PADS + i), (int)acts[i].asked);
}

uint32_t pad_translate(uint32_t down)
{
    uint32_t rest = down, seen = 0;

    for (int i = 0; i < PAD_ACT_COUNT; i++)
        rest &= ~(1u << pad_pressed((PadAct)i) | 1u << acts[i].asked);
    for (int i = 0; i < PAD_ACT_COUNT; i++)
        if (down & 1u << pad_pressed((PadAct)i))
            seen |= 1u << acts[i].asked;
    return seen | (rest & ((1u << PAD_PADDLE_1) - 1));
}

uint32_t pad_swap_confirm(uint32_t down)
{
    const uint32_t south = down >> PAD_SOUTH & 1, east = down >> PAD_EAST & 1;

    return (down & ~(1u << PAD_SOUTH | 1u << PAD_EAST)) | south << PAD_EAST | east << PAD_SOUTH;
}

ButtonStyle button_style_of(SDL_Gamepad *gamepad)
{
    if (SDL_GetGamepadType(gamepad) == SDL_GAMEPAD_TYPE_GAMECUBE
        || SDL_GetGamepadButtonLabel(gamepad, SDL_GAMEPAD_BUTTON_WEST) == SDL_GAMEPAD_BUTTON_LABEL_B)
        return BUTTONS_GAMECUBE;
    switch (SDL_GetGamepadButtonLabel(gamepad, SDL_GAMEPAD_BUTTON_SOUTH)) {
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return BUTTONS_PLAYSTATION;
    case SDL_GAMEPAD_BUTTON_LABEL_B:     return BUTTONS_NINTENDO;
    default:                             return BUTTONS_XBOX;
    }
}

PadButton pad_pressed_by(const SDL_Event *event)
{
    static const struct { SDL_GamepadButton button; PadButton is; } known[] = {
        { SDL_GAMEPAD_BUTTON_SOUTH, PAD_SOUTH }, { SDL_GAMEPAD_BUTTON_EAST, PAD_EAST },
        { SDL_GAMEPAD_BUTTON_WEST, PAD_WEST }, { SDL_GAMEPAD_BUTTON_NORTH, PAD_NORTH },
        { SDL_GAMEPAD_BUTTON_BACK, PAD_BACK }, { SDL_GAMEPAD_BUTTON_LEFT_STICK, PAD_LEFT_STICK },
        { SDL_GAMEPAD_BUTTON_RIGHT_STICK, PAD_RIGHT_STICK }, { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, PAD_LEFT_SHOULDER },
        { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, PAD_RIGHT_SHOULDER }, { SDL_GAMEPAD_BUTTON_DPAD_UP, PAD_UP },
        { SDL_GAMEPAD_BUTTON_DPAD_DOWN, PAD_DOWN }, { SDL_GAMEPAD_BUTTON_DPAD_LEFT, PAD_LEFT },
        { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, PAD_RIGHT }, { SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, PAD_PADDLE_1 },
        { SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, PAD_PADDLE_2 }, { SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2, PAD_PADDLE_3 },
        { SDL_GAMEPAD_BUTTON_LEFT_PADDLE2, PAD_PADDLE_4 }
    };

    if (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && event->gaxis.value > SDL_JOYSTICK_AXIS_MAX / 2) {
        if (event->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER)
            return PAD_LEFT_TRIGGER;
        if (event->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
            return PAD_RIGHT_TRIGGER;
    }
    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
        for (size_t i = 0; i < SDL_arraysize(known); i++)
            if (event->gbutton.button == known[i].button)
                return known[i].is;
    return PAD_BUTTONS;
}

const char *pad_name(PadButton button, ButtonStyle style, int language)
{
    static const char *const everywhere[PAD_BUTTONS][LANGUAGES] = {
        [PAD_RIGHT_SHOULDER] = { "RB", "RB", "RB" }, [PAD_LEFT_SHOULDER] = { "LB", "LB", "LB" },
        [PAD_LEFT_TRIGGER] = { "LT", "LT", "LT" }, [PAD_RIGHT_TRIGGER] = { "RT", "RT", "RT" },
        [PAD_NORTH] = { "Y", "Y", "Y" }, [PAD_EAST] = { "B", "B", "B" }, [PAD_SOUTH] = { "A", "A", "A" },
        [PAD_WEST] = { "X", "X", "X" }, [PAD_BACK] = { "Back", "Back", "Back" },
        [PAD_LEFT_STICK] = { "Left Stick", "Linker Stick", "Stick gauche" },
        [PAD_RIGHT_STICK] = { "Right Stick", "Rechter Stick", "Stick droit" }, [PAD_START] = { "Start", "Start", "Start" },
        [PAD_UP] = { "D-pad Up", "Kreuz oben", "Croix haut" }, [PAD_RIGHT] = { "D-pad Right", "Kreuz rechts", "Croix droite" },
        [PAD_DOWN] = { "D-pad Down", "Kreuz unten", "Croix bas" }, [PAD_LEFT] = { "D-pad Left", "Kreuz links", "Croix gauche" },
        [PAD_PADDLE_1] = { "Paddle 1", "Paddle 1", "Palette 1" }, [PAD_PADDLE_2] = { "Paddle 2", "Paddle 2", "Palette 2" },
        [PAD_PADDLE_3] = { "Paddle 3", "Paddle 3", "Palette 3" }, [PAD_PADDLE_4] = { "Paddle 4", "Paddle 4", "Palette 4" }
    };
    static const char *const playstation[][LANGUAGES] = {
        [PAD_RIGHT_SHOULDER] = { "R1", "R1", "R1" }, [PAD_LEFT_SHOULDER] = { "L1", "L1", "L1" },
        [PAD_LEFT_TRIGGER] = { "L2", "L2", "L2" }, [PAD_RIGHT_TRIGGER] = { "R2", "R2", "R2" },
        [PAD_NORTH] = { "Triangle", "Dreieck", "Triangle" }, [PAD_EAST] = { "Circle", "Kreis", "Rond" },
        [PAD_SOUTH] = { "Cross", "Kreuz", "Croix" }, [PAD_WEST] = { "Square", "Quadrat", "Carr\xC3\xA9" }
    };
    static const char *const nintendo[] = { "R", "L", "ZL", "ZR", "X", "A", "B", "Y", "Minus" };
    static const char *const gamecube[] = { "Z", "L1", "L", "R", "Y", "X", "A", "B" };

    if (button <= PAD_WEST && style == BUTTONS_PLAYSTATION)
        return playstation[button][language];
    if (button <= PAD_BACK && style == BUTTONS_NINTENDO)
        return nintendo[button];
    if (button <= PAD_WEST && style == BUTTONS_GAMECUBE)
        return gamecube[button];
    return everywhere[button][language];
}
