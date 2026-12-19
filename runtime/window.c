#include "window.h"

#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include "gpu/gpu.h"
#include "keyboard.h"           /* the toolkit's key table */
#include "recomp_exit_hook.h"
#include "settings.h"

enum { GUEST_STACK = 64 << 20 };

static int (*game_start)(void);
static SDL_Window *window;
static Uint32 frame_event, end_event;
static SDL_AtomicInt frame_waiting;
static int frames;

/* The key table is indexed by Windows key codes on every system. */
static int key_code(SDL_Keycode key)
{
    static const struct { SDL_Keycode key; int code; } keys[] = {
        { SDLK_RETURN, XBOX_VK_RETURN }, { SDLK_KP_ENTER, XBOX_VK_RETURN },
        { SDLK_BACKSPACE, XBOX_VK_BACK }, { SDLK_TAB, XBOX_VK_TAB },
        { SDLK_ESCAPE, XBOX_VK_ESCAPE }, { SDLK_SPACE, XBOX_VK_SPACE },
        { SDLK_UP, XBOX_VK_UP }, { SDLK_DOWN, XBOX_VK_DOWN },
        { SDLK_LEFT, XBOX_VK_LEFT }, { SDLK_RIGHT, XBOX_VK_RIGHT },
        { SDLK_LSHIFT, XBOX_VK_LSHIFT }, { SDLK_RSHIFT, XBOX_VK_RSHIFT },
        { SDLK_LCTRL, XBOX_VK_LCONTROL }, { SDLK_RCTRL, XBOX_VK_RCONTROL },
        { SDLK_LALT, XBOX_VK_LMENU }, { SDLK_RALT, XBOX_VK_RMENU },
        { SDLK_PAUSE, XBOX_VK_PAUSE }, { SDLK_CAPSLOCK, XBOX_VK_CAPITAL },
        { SDLK_PAGEUP, XBOX_VK_PRIOR }, { SDLK_PAGEDOWN, XBOX_VK_NEXT },
        { SDLK_END, XBOX_VK_END }, { SDLK_HOME, XBOX_VK_HOME },
        { SDLK_INSERT, XBOX_VK_INSERT }, { SDLK_DELETE, XBOX_VK_DELETE },
        { SDLK_KP_0, XBOX_VK_NUMPAD0 }, { SDLK_KP_MULTIPLY, XBOX_VK_MULTIPLY },
        { SDLK_KP_PLUS, XBOX_VK_ADD }, { SDLK_KP_MINUS, XBOX_VK_SUBTRACT },
        { SDLK_KP_PERIOD, XBOX_VK_DECIMAL }, { SDLK_KP_DIVIDE, XBOX_VK_DIVIDE },
        { SDLK_SEMICOLON, XBOX_VK_OEM_1 }, { SDLK_EQUALS, XBOX_VK_OEM_PLUS },
        { SDLK_COMMA, XBOX_VK_OEM_COMMA }, { SDLK_MINUS, XBOX_VK_OEM_MINUS },
        { SDLK_PERIOD, XBOX_VK_OEM_PERIOD }, { SDLK_SLASH, XBOX_VK_OEM_2 }
    };

    if (key >= SDLK_A && key <= SDLK_Z)
        return (int)(key - SDLK_A) + 'A';
    if (key >= SDLK_0 && key <= SDLK_9)
        return (int)key;
    if (key >= SDLK_F1 && key <= SDLK_F12)
        return XBOX_VK_F1 + (int)(key - SDLK_F1);
    if (key >= SDLK_KP_1 && key <= SDLK_KP_9)
        return XBOX_VK_NUMPAD0 + 1 + (int)(key - SDLK_KP_1);
    for (size_t i = 0; i < SDL_arraysize(keys); i++)
        if (keys[i].key == key)
            return keys[i].code;
    return 0;
}

static void set_key(const SDL_KeyboardEvent *event)
{
    int code = key_code(event->key), either = 0;

    if (!code)
        return;
    xbox_InputKeySet(code, event->down);
    /* Shift, Ctrl and Alt also count without their side. */
    if (code == XBOX_VK_LSHIFT || code == XBOX_VK_RSHIFT)
        either = XBOX_VK_SHIFT;
    else if (code == XBOX_VK_LCONTROL || code == XBOX_VK_RCONTROL)
        either = XBOX_VK_CONTROL;
    else if (code == XBOX_VK_LMENU || code == XBOX_VK_RMENU)
        either = XBOX_VK_MENU;
    if (either)
        xbox_InputKeySet(either, event->down);
}

/* The part of the window the picture fills: 4:3, whatever the window's shape. */
static SDL_Rect picture_area(int width, int height)
{
    int fit_width = width * 3 > height * 4 ? height * 4 / 3 : width;
    int fit_height = width * 3 > height * 4 ? height : width * 3 / 4;

    return (SDL_Rect){ (width - fit_width) / 2, (height - fit_height) / 2, fit_width, fit_height };
}

/* Hands changed settings to the renderer, and the size of the window. */
static void use_settings(void)
{
    static int revision = -1, last_height;
    int width = 640 * setting(SETTING_WINDOW_SIZE), height = 480 * setting(SETTING_WINDOW_SIZE);
    GpuPicture picture = {
        .scale = setting(SETTING_RENDER_SCALE), .samples = setting(SETTING_ANTI_ALIASING),
        .anisotropy = setting(SETTING_ANISOTROPY)
    };

    if (window) {
        SDL_GetWindowSizeInPixels(window, &width, &height);
        height = picture_area(width, height).h;
    }
    if (settings_revision() == revision && height == last_height)
        return;
    if (window && settings_revision() != revision)
        SDL_SetWindowFullscreen(window, setting(SETTING_FULLSCREEN) != 0);
    revision = settings_revision();
    last_height = height;
    if (setting(SETTING_ORIGINAL_PICTURE))
        picture = (GpuPicture){ 1, 1, 1 };
    else if (!picture.scale)
        picture.scale = SDL_clamp((height + 479) / 480, 1, 8);
    gpu_set_picture(&picture);
}

static void show_frame(void)
{
    SDL_GPUCommandBuffer *commands;
    SDL_GPUTexture *screen;
    Uint32 width, height;
    GpuFrame frame = { 0 };

    frames += gpu_take_frame(&frame);
    if (!window || !frame.texture)
        return;
    commands = SDL_AcquireGPUCommandBuffer(gpu_device());
    if (!commands)
        return;
    if (SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, &width, &height)
        && screen) {
        const SDL_Rect area = picture_area((int)width, (int)height);
        Uint32 level = 0;
        SDL_GPUBlitInfo info = {
            .destination = {
                .texture = screen, .x = (Uint32)area.x, .y = (Uint32)area.y,
                .w = (Uint32)area.w, .h = (Uint32)area.h
            },
            .load_op = SDL_GPU_LOADOP_CLEAR, .clear_color = { 0, 0, 0, 1 },
            .filter = SDL_GPU_FILTER_LINEAR
        };

        /* From more than twice the size pixels would be skipped. */
        while (level + 1 < frame.levels && frame.height >> (level + 1) >= (Uint32)area.h)
            level++;
        info.source = (SDL_GPUBlitRegion){
            .texture = frame.texture, .mip_level = level,
            .w = frame.width >> level, .h = frame.height >> level
        };
        SDL_BlitGPUTexture(commands, &info);
    }
    SDL_SubmitGPUCommandBuffer(commands);
}

#ifndef _WIN32
/* The toolkit's executor reports to its CPU picture's window, which is left
 * out here (patch 0006); the renderer shows the frames instead. */
void xbox_FramebufferWindowStart(void) {}
void xbox_FramebufferWindowSet(uint32_t va, uint32_t pitch) { (void)va; (void)pitch; }
void xbox_FramebufferWindowSetAA(uint32_t rows) { (void)rows; }
void xbox_FramebufferWindowPresent(uint32_t va, uint32_t pitch) { (void)va; (void)pitch; }
void xbox_FramebufferWindowSetTitle(const uint16_t *name, int length) { (void)name; (void)length; }
void xbox_FramebufferWindowFrameStats(uint32_t draws) { (void)draws; }
#endif

static void show_rate(void)
{
    static Uint64 since;
    Uint64 now = SDL_GetTicks();
    char title[80];

    if (!window || now - since < 1000)
        return;
    SDL_snprintf(title, sizeof title, "The Found Expedition - %.0f fps",
                 frames * 1000.0 / (double)(now - since));
    SDL_SetWindowTitle(window, title);
    since = now;
    frames = 0;
}

static void frame_ready(void)
{
    SDL_Event event = { .type = frame_event };

    if (!SDL_SetAtomicInt(&frame_waiting, 1))
        SDL_PushEvent(&event);
}

static int SDLCALL game_thread(void *unused)
{
    SDL_Event event = { .type = end_event };
    int status = game_start();

    (void)unused;
    SDL_PushEvent(&event);
    return status;
}

static void close_game(void)
{
    recomp_exit_hook_run("window");
    fflush(stdout);
    fflush(stderr);
#ifdef _WIN32
    /* The game's threads are still running, and an orderly exit can wait for
     * a lock one of them holds. */
    extern __declspec(dllimport) int __stdcall TerminateProcess(void *, unsigned);
    TerminateProcess((void *)-1, 0);
#else
    _Exit(0);
#endif
}

static void handle(const SDL_Event *event)
{
    switch (event->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        close_game();
        break;
    case SDL_EVENT_KEY_DOWN:
        if (event->key.key == SDLK_F11
            || (event->key.key == SDLK_RETURN && event->key.mod & SDL_KMOD_ALT)) {
            if (!event->key.repeat)
                setting_change(SETTING_FULLSCREEN, !setting(SETTING_FULLSCREEN));
            break;
        }
        if (event->key.key == SDLK_F10 && !event->key.repeat)
            setting_change(SETTING_ORIGINAL_PICTURE, !setting(SETTING_ORIGINAL_PICTURE));
        set_key(&event->key);
        break;
    case SDL_EVENT_KEY_UP:
        set_key(&event->key);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        xbox_InputKeysClear();
        break;
    case SDL_EVENT_WINDOW_EXPOSED:
        show_frame();
        break;
    default:
        if (event->type == frame_event) {
            SDL_SetAtomicInt(&frame_waiting, 0);
            show_frame();
        }
        break;
    }
}

int window_run(int (*game)(void), int visible)
{
    const int size = setting(SETTING_WINDOW_SIZE);
    SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_Thread *thread;
    SDL_Event event;
    int status = 1, running = 1;

    frame_event = SDL_RegisterEvents(2);
    end_event = frame_event + 1;
    if (visible) {
        window = SDL_CreateWindow("The Found Expedition", 640 * size, 480 * size,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
                                  | (getenv("FE_HIDE_WINDOW") ? SDL_WINDOW_HIDDEN : 0));
        if (!window || !SDL_ClaimWindowForGPUDevice(gpu_device(), window)) {
            fprintf(stderr, "[WINDOW] %s\n", SDL_GetError());
            return 1;
        }
    }
    use_settings();
    gpu_on_frame(frame_ready);

    game_start = game;
    SDL_SetPointerProperty(properties, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER,
                           (void *)game_thread);
    SDL_SetStringProperty(properties, SDL_PROP_THREAD_CREATE_NAME_STRING, "game");
    SDL_SetNumberProperty(properties, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, GUEST_STACK);
    thread = SDL_CreateThreadWithProperties(properties);
    if (!thread) {
        fprintf(stderr, "[WINDOW] %s\n", SDL_GetError());
        return 1;
    }
    while (running) {
        if (SDL_WaitEventTimeout(&event, 200)) {
            if (event.type == end_event)
                running = 0;
            else
                handle(&event);
        }
        use_settings();
        show_rate();
    }
    SDL_WaitThread(thread, &status);
    return status;
}
