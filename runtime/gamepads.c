/* The controllers behind the emulated USB ports, from SDL3's gamepads. These
 * functions take the place of the toolkit's, which know XInput or SDL2. */
#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "button_pictures.h"
#include "keyboard.h"
#include "xinput_xbox.h"

static SDL_Gamepad *pads[XBOX_MAX_CONTROLLERS];
static DWORD packets[XBOX_MAX_CONTROLLERS];
static Uint64 last_search;

static int is_open(SDL_JoystickID id)
{
    for (int port = 0; port < XBOX_MAX_CONTROLLERS; port++)
        if (pads[port] && SDL_GetGamepadID(pads[port]) == id)
            return 1;
    return 0;
}

/* New gamepads take the free ports in SDL's order. Every port asks at every
 * poll, so the list is read at most twice a second. */
static void search(void)
{
    SDL_JoystickID *ids;
    int count, port = 0;

    if (last_search && SDL_GetTicks() - last_search < 500)
        return;
    last_search = SDL_GetTicks();
    ids = SDL_GetGamepads(&count);
    for (int i = 0; ids && i < count; i++) {
        if (is_open(ids[i]))
            continue;
        while (port < XBOX_MAX_CONTROLLERS && pads[port])
            port++;
        if (port == XBOX_MAX_CONTROLLERS)
            break;
        pads[port] = SDL_OpenGamepad(ids[i]);
        if (pads[port])
            fprintf(stderr, "[PAD] %s on port %d\n", SDL_GetGamepadName(pads[port]), port + 1);
    }
    SDL_free(ids);
}

static SDL_Gamepad *pad(DWORD port)
{
    if (pads[port] && !SDL_GamepadConnected(pads[port])) {
        SDL_CloseGamepad(pads[port]);
        pads[port] = NULL;
    }
    if (!pads[port])
        search();
    return pads[port];
}

static BYTE pressed(SDL_Gamepad *gamepad, SDL_GamepadButton button)
{
    return SDL_GetGamepadButton(gamepad, button) ? 255 : 0;
}

/* SDL's Y axes point down, the Xbox's up; -1 - v keeps -32768 in range. */
static SHORT upward(SDL_Gamepad *gamepad, SDL_GamepadAxis axis)
{
    return (SHORT)(-1 - SDL_GetGamepadAxis(gamepad, axis));
}

/* Which pictures of buttons it should get, by what its lowest face button says. */
static ButtonStyle style_of(SDL_Gamepad *gamepad)
{
    switch (SDL_GetGamepadButtonLabel(gamepad, SDL_GAMEPAD_BUTTON_SOUTH)) {
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return BUTTONS_PLAYSTATION;
    case SDL_GAMEPAD_BUTTON_LABEL_B:     return BUTTONS_NINTENDO;
    default:                             return BUTTONS_XBOX;
    }
}

static void read_pad(SDL_Gamepad *gamepad, XBOX_GAMEPAD *out)
{
    static const struct { SDL_GamepadButton button; WORD bit; } digital[] = {
        { SDL_GAMEPAD_BUTTON_DPAD_UP, XBOX_GAMEPAD_DPAD_UP },
        { SDL_GAMEPAD_BUTTON_DPAD_DOWN, XBOX_GAMEPAD_DPAD_DOWN },
        { SDL_GAMEPAD_BUTTON_DPAD_LEFT, XBOX_GAMEPAD_DPAD_LEFT },
        { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, XBOX_GAMEPAD_DPAD_RIGHT },
        { SDL_GAMEPAD_BUTTON_START, XBOX_GAMEPAD_START },
        { SDL_GAMEPAD_BUTTON_BACK, XBOX_GAMEPAD_BACK },
        { SDL_GAMEPAD_BUTTON_LEFT_STICK, XBOX_GAMEPAD_LEFT_THUMB },
        { SDL_GAMEPAD_BUTTON_RIGHT_STICK, XBOX_GAMEPAD_RIGHT_THUMB }
    };

    for (size_t i = 0; i < SDL_arraysize(digital); i++)
        if (SDL_GetGamepadButton(gamepad, digital[i].button))
            out->wButtons |= digital[i].bit;
    out->bAnalogButtons[XBOX_BUTTON_A] = pressed(gamepad, SDL_GAMEPAD_BUTTON_SOUTH);
    out->bAnalogButtons[XBOX_BUTTON_B] = pressed(gamepad, SDL_GAMEPAD_BUTTON_EAST);
    out->bAnalogButtons[XBOX_BUTTON_X] = pressed(gamepad, SDL_GAMEPAD_BUTTON_WEST);
    out->bAnalogButtons[XBOX_BUTTON_Y] = pressed(gamepad, SDL_GAMEPAD_BUTTON_NORTH);
    out->bAnalogButtons[XBOX_BUTTON_BLACK] = pressed(gamepad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    out->bAnalogButtons[XBOX_BUTTON_WHITE] = pressed(gamepad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    out->bAnalogButtons[XBOX_BUTTON_LTRIGGER] =
        (BYTE)(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) >> 7);
    out->bAnalogButtons[XBOX_BUTTON_RTRIGGER] =
        (BYTE)(SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) >> 7);
    out->sThumbLX = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
    out->sThumbLY = upward(gamepad, SDL_GAMEPAD_AXIS_LEFTY);
    out->sThumbRX = SDL_GetGamepadAxis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX);
    out->sThumbRY = upward(gamepad, SDL_GAMEPAD_AXIS_RIGHTY);
}

/* The keyboard adds to the pad on port 0, or stands in for a missing one. */
static void add_keyboard(XBOX_INPUT_STATE *state)
{
    XBOX_INPUT_STATE keys;

    if (!xbox_InputKeyboardPoll(&keys))
        return;
    state->Gamepad.wButtons |= keys.Gamepad.wButtons;
    for (int i = 0; i < 8; i++)
        if (keys.Gamepad.bAnalogButtons[i] > state->Gamepad.bAnalogButtons[i])
            state->Gamepad.bAnalogButtons[i] = keys.Gamepad.bAnalogButtons[i];
    if (keys.Gamepad.sThumbLX) state->Gamepad.sThumbLX = keys.Gamepad.sThumbLX;
    if (keys.Gamepad.sThumbLY) state->Gamepad.sThumbLY = keys.Gamepad.sThumbLY;
    if (keys.Gamepad.sThumbRX) state->Gamepad.sThumbRX = keys.Gamepad.sThumbRX;
    if (keys.Gamepad.sThumbRY) state->Gamepad.sThumbRY = keys.Gamepad.sThumbRY;
    /* The game looks for edges: an old packet number would hide the press. */
    state->dwPacketNumber = keys.dwPacketNumber;
}

DWORD xbox_InputGetState(DWORD port, XBOX_INPUT_STATE *state)
{
    SDL_Gamepad *gamepad;

    if (port >= XBOX_MAX_CONTROLLERS || !state)
        return ERROR_DEVICE_NOT_CONNECTED;
    /* The window's thread can be a picture behind, waiting for the screen. */
    if (port == 0)
        SDL_UpdateGamepads();
    SDL_LockJoysticks();
    gamepad = pad(port);
    if (gamepad) {
        memset(state, 0, sizeof *state);
        state->dwPacketNumber = ++packets[port];
        read_pad(gamepad, &state->Gamepad);
        if (port == 0)
            button_pictures_use(style_of(gamepad));
    }
    SDL_UnlockJoysticks();
    /* The keyboard keeps the game's own pictures: it has no buttons of its own yet. */
    if (!gamepad && port == 0)
        button_pictures_use(BUTTONS_2001);
    if (!gamepad)
        return port == 0 && xbox_InputKeyboardPoll(state) ? ERROR_SUCCESS
                                                          : ERROR_DEVICE_NOT_CONNECTED;
    if (port == 0)
        add_keyboard(state);
    return ERROR_SUCCESS;
}

/* The game sends the motors again and again, so each lasts a second. */
DWORD xbox_InputSetState(DWORD port, const XBOX_VIBRATION *vibration)
{
    SDL_Gamepad *gamepad;

    if (port >= XBOX_MAX_CONTROLLERS || !vibration)
        return ERROR_DEVICE_NOT_CONNECTED;
    SDL_LockJoysticks();
    gamepad = pad(port);
    if (gamepad)
        SDL_RumbleGamepad(gamepad, vibration->wLeftMotorSpeed, vibration->wRightMotorSpeed, 1000);
    SDL_UnlockJoysticks();
    return gamepad ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
}
