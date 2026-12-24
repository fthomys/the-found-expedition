/* The controllers behind the emulated USB ports, from SDL3's gamepads. These
 * functions take the place of the toolkit's, which know XInput or SDL2. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "button_pictures.h"
#include "controls.h"
#include "switch2.h"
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

/* New gamepads take the free ports in SDL's order. The list is read at most twice a second. */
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
        if (pads[port])
            switch2_opened(pads[port]);
        /* Until a key is pressed the hints show its buttons. */
        if (pads[port] && port == 0)
            controls_pad_used();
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

static SHORT axis_of(SDL_Gamepad *gamepad, SDL_GamepadAxis axis)
{
    return switch2_axis(gamepad, axis, SDL_GetGamepadAxis(gamepad, axis));
}

static BYTE pressed(SDL_Gamepad *gamepad, SDL_GamepadButton button)
{
    return SDL_GetGamepadButton(gamepad, button) ? 255 : 0;
}

/* SDL's Y axes point down, the Xbox's up; -1 - v keeps -32768 in range. */
static SHORT upward(SDL_Gamepad *gamepad, SDL_GamepadAxis axis)
{
    return (SHORT)(-1 - axis_of(gamepad, axis));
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
    out->sThumbLX = axis_of(gamepad, SDL_GAMEPAD_AXIS_LEFTX);
    out->sThumbLY = upward(gamepad, SDL_GAMEPAD_AXIS_LEFTY);
    out->sThumbRX = axis_of(gamepad, SDL_GAMEPAD_AXIS_RIGHTX);
    out->sThumbRY = upward(gamepad, SDL_GAMEPAD_AXIS_RIGHTY);
}

/* Worn sticks do not rest quite in the middle. */
static int is_used(const XBOX_GAMEPAD *pad)
{
    enum { REST = 12000 };
    int used = pad->wButtons != 0 || abs(pad->sThumbLX) > REST || abs(pad->sThumbLY) > REST
               || abs(pad->sThumbRX) > REST || abs(pad->sThumbRY) > REST;

    for (int i = 0; i < 8; i++)
        used |= pad->bAnalogButtons[i] > 100;
    return used;
}

/* The game's controller had none, so they do not go through its state. */
static int paddles_down(SDL_Gamepad *gamepad)
{
    static const SDL_GamepadButton four[] = {
        SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2,
        SDL_GAMEPAD_BUTTON_LEFT_PADDLE2
    };
    int down = 0;

    for (int i = 0; i < (int)SDL_arraysize(four); i++)
        down |= SDL_GetGamepadButton(gamepad, four[i]) << i;
    return down;
}

static int in_hand(SDL_Gamepad *gamepad)
{
    XBOX_GAMEPAD now;

    memset(&now, 0, sizeof now);
    read_pad(gamepad, &now);
    return is_used(&now) || paddles_down(gamepad);
}

/* The game listens to port 1 alone, so the controller someone plays with goes there. */
static void choose_first(void)
{
    search();
    if (pads[0] && in_hand(pads[0]))
        return;
    for (int port = 1; port < XBOX_MAX_CONTROLLERS; port++) {
        SDL_Gamepad *other = pad(port);

        if (!other || (pads[0] && !in_hand(other)))
            continue;
        pads[port] = pads[0];
        pads[0] = other;
        fprintf(stderr, "[PAD] %s is on port 1 now\n", SDL_GetGamepadName(other));
        return;
    }
}

static SDL_AtomicInt style_now = { BUTTONS_XBOX }, test_style = { -1 };

ButtonStyle controller_style(void)
{
    const int test = SDL_GetAtomicInt(&test_style);

    return (ButtonStyle)(test >= 0 ? test : SDL_GetAtomicInt(&style_now));
}

void controller_test_style(ButtonStyle style)
{
    SDL_SetAtomicInt(&test_style, (int)style);
}

static SDL_AtomicInt paddles;

uint32_t gamepad_paddles(void)
{
    return (uint32_t)SDL_GetAtomicInt(&paddles);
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
    if (port == 0) {
        choose_first();
        gamepad = pads[0];
    }
    if (gamepad) {
        const int paddles_now = port == 0 ? paddles_down(gamepad) : 0;

        memset(state, 0, sizeof *state);
        state->dwPacketNumber = ++packets[port];
        read_pad(gamepad, &state->Gamepad);
        if (port == 0 && (paddles_now || is_used(&state->Gamepad)))
            controls_pad_used();
        if (port == 0) {
            SDL_SetAtomicInt(&paddles, paddles_now);
            SDL_SetAtomicInt(&style_now, (int)button_style_of(gamepad));
        }
        if (port == 0 && !controls_by_keys() && !controls_by_touch())
            button_pictures_use(controller_style(), controls_meaning());
    } else if (port == 0) {
        SDL_SetAtomicInt(&style_now, BUTTONS_XBOX);
    }
    SDL_UnlockJoysticks();
    if (gamepad)
        return ERROR_SUCCESS;
    if (port)
        return ERROR_DEVICE_NOT_CONNECTED;
    /* The game stops without a controller, so there is one at rest for whoever plays with the keyboard. */
    memset(state, 0, sizeof *state);
    state->dwPacketNumber = ++packets[0];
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
