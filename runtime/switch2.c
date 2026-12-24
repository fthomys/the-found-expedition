#include "switch2.h"

#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

enum { NINTENDO = 0x057E, SWITCH2_PRO = 0x2069 };

/* The order of its buttons is that of its report 9: B, A, Y, X, R, ZR, plus, right stick, down, right, left, up, L, ZL,
 * minus, left stick, home, capture, GR, GL, C. On its sticks up is more. */
#define MAPPING "030000007e0500006920000000000000,Nintendo Switch 2 Pro Controller,a:b0,b:b1,x:b2,y:b3," \
    "rightshoulder:b4,righttrigger:b5,start:b6,rightstick:b7,dpdown:b8,dpright:b9,dpleft:b10,dpup:b11," \
    "leftshoulder:b12,lefttrigger:b13,back:b14,leftstick:b15,guide:b16,misc1:b17,paddle1:b18,paddle2:b19,misc2:b20," \
    "leftx:a0,lefty:a1~,rightx:a2,righty:a3~,type:switchpro,platform:Windows,"

/* On other systems SDL reaches them with the system's libusb and does all of this itself. */
static bool is_switch2(SDL_Gamepad *gamepad)
{
#ifdef _WIN32
    return SDL_GetGamepadVendor(gamepad) == NINTENDO && SDL_GetGamepadProduct(gamepad) == SWITCH2_PRO;
#else
    (void)gamepad;
    return false;
#endif
}

#ifdef _WIN32
#include <windows.h>
#include <cfgmgr32.h>
#include <winusb.h>

/* By which the controller itself says how to find its part for commands. */
static const GUID commands = { 0x6F13725E, 0xEF0E, 0x4FD3, { 0xAE, 0x5F, 0xB2, 0xDE, 0x98, 0x9E, 0xC8, 0x25 } };

void switch2_teach(void)
{
    /* Steam and players put mappings of their own into the environment, which would win over ours. */
    const char *theirs = SDL_GetHint(SDL_HINT_GAMECONTROLLERCONFIG);
    char *all = NULL;

    if (theirs && *theirs && SDL_asprintf(&all, "%s\n%s", MAPPING, theirs) < 0)
        all = NULL;
    SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLERCONFIG, all ? all : MAPPING, SDL_HINT_OVERRIDE);
    SDL_free(all);
}

/* Each command is answered, and the next one waits for that. */
static bool command(WINUSB_INTERFACE_HANDLE usb, UCHAR out, UCHAR in, const UCHAR *bytes, ULONG size)
{
    UCHAR answer[64];
    ULONG done;

    if (!WinUsb_WritePipe(usb, out, (UCHAR *)bytes, size, &done, NULL))
        return false;
    WinUsb_ReadPipe(usb, in, answer, sizeof answer, &done, NULL);
    return true;
}

static bool start_reports(WINUSB_INTERFACE_HANDLE usb)
{
    /* The same as SDL sends: begin with the reports, and the first light for player 1. */
    static const UCHAR begin[] = { 0x03, 0x91, 0, 0x0D, 0, 8, 0, 0, 1, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
    static const UCHAR light[] = { 0x09, 0x91, 0, 0x07, 0, 8, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0 };
    USB_INTERFACE_DESCRIPTOR about;
    UCHAR out = 0, in = 0;
    ULONG patience = 200;

    if (!WinUsb_QueryInterfaceSettings(usb, 0, &about))
        return false;
    for (UCHAR i = 0; i < about.bNumEndpoints; i++) {
        WINUSB_PIPE_INFORMATION pipe;

        if (!WinUsb_QueryPipe(usb, 0, i, &pipe) || pipe.PipeType != UsbdPipeTypeBulk)
            continue;
        WinUsb_SetPipePolicy(usb, pipe.PipeId, PIPE_TRANSFER_TIMEOUT, sizeof patience, &patience);
        if (USB_ENDPOINT_DIRECTION_IN(pipe.PipeId))
            in = pipe.PipeId;
        else
            out = pipe.PipeId;
    }
    return out && in && command(usb, out, in, begin, sizeof begin) && command(usb, out, in, light, sizeof light);
}

/* All of them that are there; one that is awake does not mind. */
static void wake(void)
{
    ULONG length = 0;
    wchar_t *paths;

    if (CM_Get_Device_Interface_List_SizeW(&length, (GUID *)&commands, NULL, CM_GET_DEVICE_INTERFACE_LIST_PRESENT)
        || length < 2 || !(paths = calloc(length, sizeof *paths)))
        return;
    if (CM_Get_Device_Interface_ListW((GUID *)&commands, NULL, paths, length, CM_GET_DEVICE_INTERFACE_LIST_PRESENT))
        *paths = 0;
    for (const wchar_t *path = paths; *path; path += wcslen(path) + 1) {
        HANDLE file = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                  OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
        WINUSB_INTERFACE_HANDLE usb = NULL;
        bool started = false;

        if (file == INVALID_HANDLE_VALUE) {
            fprintf(stderr, "[PAD] a Switch 2 controller belongs to another program (%lu)\n", GetLastError());
            continue;
        }
        if (WinUsb_Initialize(file, &usb)) {
            started = start_reports(usb);
            WinUsb_Free(usb);
        }
        fprintf(stderr, "[PAD] a Switch 2 controller was %s\n", started ? "started" : "not started");
        CloseHandle(file);
    }
    free(paths);
}

void switch2_opened(SDL_Gamepad *gamepad)
{
    if (is_switch2(gamepad))
        wake();
}
#else
void switch2_teach(void) {}
void switch2_opened(SDL_Gamepad *gamepad) { (void)gamepad; }
#endif

Sint16 switch2_axis(SDL_Gamepad *gamepad, SDL_GamepadAxis axis, Sint16 value)
{
    /* How far a stick surely goes, of 32767. It grows with what is seen. */
    enum { STICKS = SDL_GAMEPAD_AXIS_RIGHTY + 1, SURE = 21000, MIDDLE = 6000, STILL = 200, LONG = 25 };
    static struct { SDL_JoystickID id; int rest[STICKS], reach[STICKS], last[STICKS], calm[STICKS]; } now;
    int from_rest;

    if ((int)axis >= STICKS || !is_switch2(gamepad))
        return value;
    if (now.id != SDL_GetGamepadID(gamepad)) {
        SDL_zero(now);
        now.id = SDL_GetGamepadID(gamepad);
    }
    /* Where it stays for a while near the middle, it rests. 0 is what SDL has before the first report. */
    if (now.calm[axis] < LONG) {
        now.calm[axis] = value && abs(value) < MIDDLE && abs(value - now.last[axis]) < STILL ? now.calm[axis] + 1 : 0;
        now.last[axis] = value;
        if (now.calm[axis] == LONG)
            now.rest[axis] = value;
    }
    from_rest = value - now.rest[axis];
    now.reach[axis] = SDL_max(SDL_max(now.reach[axis], SURE), abs(from_rest));
    return (Sint16)SDL_clamp(from_rest * SDL_JOYSTICK_AXIS_MAX / now.reach[axis], SDL_JOYSTICK_AXIS_MIN, SDL_JOYSTICK_AXIS_MAX);
}
