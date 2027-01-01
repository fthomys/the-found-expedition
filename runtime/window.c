#include "window.h"

#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#ifdef __ANDROID__
#include "android.h"
#endif
#include "controls.h"
#include "disc.h"
#include "gpu/gpu.h"
#include "gpu/timing.h"
#include "icon.h"
#include "notice.h"
#include "packs.h"
#include "recomp_exit_hook.h"
#include "settings.h"
#include "touch.h"
#include "widescreen.h"

enum { GUEST_STACK = 64 << 20 };

static int (*game_start)(void);
static SDL_Window *window;
static Uint32 frame_event, end_event;
static SDL_AtomicInt frame_waiting;
static int frames;
static SDL_AtomicInt frame_width, frame_height, refresh_hundredths;

/* The game leaves this many of its 480 lines black at the top and bottom, which
 * a TV hid behind its frame. */
enum { BLACK_LINES = 16 };

/* Width over height of the picture in a window of this size. */
static float picture_shape(int width, int height)
{
    const float narrowest = 4.0f / 3.0f, widest = 32.0f / 9.0f;

    if (setting(SETTING_ORIGINAL_PICTURE) || !setting(SETTING_WIDESCREEN))
        return narrowest;
    return SDL_clamp((float)width / (float)height, narrowest, widest);
}

/* The part of the window that a picture of this shape fills. */
static SDL_Rect picture_area(int width, int height, float shape)
{
    int fit_width = SDL_min(width, (int)((float)height * shape + 0.5f));
    int fit_height = SDL_min(height, (int)((float)width / shape + 0.5f));

    return (SDL_Rect){ (width - fit_width) / 2, (height - fit_height) / 2, fit_width, fit_height };
}

/* What no camera housing covers of a window with this many pixels. */
static SDL_Rect free_area(int width, int height)
{
#ifdef __ANDROID__
    int left, top, right, bottom;

    android_cutout(&left, &top, &right, &bottom);
    return (SDL_Rect){ left, top, width - left - right, height - top - bottom };
#else
    const float density = window ? SDL_GetWindowPixelDensity(window) : 0.0f;
    SDL_Rect safe;
    int w, h;

    if (density <= 0.0f || !SDL_GetWindowSafeArea(window, &safe) || !SDL_GetWindowSize(window, &w, &h)
        || (safe.w == w && safe.h == h))
        return (SDL_Rect){ 0, 0, width, height };
    return (SDL_Rect){ (int)((float)safe.x * density), (int)((float)safe.y * density),
                       SDL_min(width, (int)((float)safe.w * density)), SDL_min(height, (int)((float)safe.h * density)) };
#endif
}

/* Without a mode of its own SDL makes a borderless window of the size of the screen. */
static void use_display(DisplayKind kind)
{
    static DisplayKind now = DISPLAY_WINDOW;
    const SDL_DisplayMode *desktop = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window));
    SDL_DisplayMode mode;
    bool own;

#ifdef __ANDROID__
    /* An app always has the whole screen. */
    kind = now;
#endif
    if (kind == now)
        return;
    now = kind;
    own = kind == DISPLAY_FULLSCREEN && desktop
          && SDL_GetClosestFullscreenDisplayMode(desktop->displayID, desktop->w, desktop->h, desktop->refresh_rate,
                                                 true, &mode);
    if (!SDL_SetWindowFullscreenMode(window, own ? &mode : NULL)
        || !SDL_SetWindowFullscreen(window, kind != DISPLAY_WINDOW))
        fprintf(stderr, "[WINDOW] %s\n", SDL_GetError());
}

/* Between the window and what covered the screen last. */
static void switch_display(void)
{
    static int last = DISPLAY_BORDERLESS;
    const int now = setting(SETTING_FULLSCREEN);

    if (now != DISPLAY_WINDOW)
        last = now;
    setting_change(SETTING_FULLSCREEN, now == DISPLAY_WINDOW ? last : DISPLAY_WINDOW);
}

/* Of a new window, and what tests without one draw for. */
static void start_size(int *width, int *height)
{
    const bool wide = setting(SETTING_WIDESCREEN) && !setting(SETTING_ORIGINAL_PICTURE);

    *height = 480 * setting(SETTING_WINDOW_SIZE);
    *width = wide ? *height * 16 / 9 : *height * 4 / 3;
}

/* Off takes the mode without waiting that the system has, immediate before mailbox. */
static void use_vsync(void)
{
    static int applied = -1;
    const int vsync = setting(SETTING_VSYNC);
    SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;

    if (!window || vsync == applied)
        return;
    applied = vsync;
    if (!vsync) {
        if (SDL_WindowSupportsGPUPresentMode(gpu_device(), window, SDL_GPU_PRESENTMODE_IMMEDIATE))
            mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
        else if (SDL_WindowSupportsGPUPresentMode(gpu_device(), window, SDL_GPU_PRESENTMODE_MAILBOX))
            mode = SDL_GPU_PRESENTMODE_MAILBOX;
        else
            fprintf(stderr, "[WINDOW] VSync stays on: the system shows pictures only with it\n");
    }
    if (!SDL_SetGPUSwapchainParameters(gpu_device(), window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode))
        fprintf(stderr, "[WINDOW] %s\n", SDL_GetError());
}

/* Hands changed settings to the renderer, and the size of the window. */
static void use_settings(void)
{
    static int revision = -1, last_width, last_height;
    int width, height;
    SDL_Rect area;
    float shape;
    GpuPicture picture = {
        .scale = setting(SETTING_RENDER_SCALE), .samples = setting(SETTING_ANTI_ALIASING),
        .anisotropy = setting(SETTING_ANISOTROPY)
    };

    start_size(&width, &height);
    if (window) {
        SDL_GetWindowSizeInPixels(window, &width, &height);
        area = free_area(width, height);
        width = area.w;
        height = area.h;
    }
    if (settings_revision() == revision && width == last_width && height == last_height)
        return;
    if (window && settings_revision() != revision) {
        use_display((DisplayKind)setting(SETTING_FULLSCREEN));
        use_vsync();
    }
    revision = settings_revision();
    last_width = width;
    last_height = height;
    if (setting(SETTING_ORIGINAL_PICTURE)) {
        picture = (GpuPicture){ 1, 1, 1, 1.0f };
        shape = 0.0f;
    } else {
        picture.texture_packs = setting(SETTING_TEXTURE_PACKS);
        picture.sharpen = setting(SETTING_SHARPEN);
        picture.bloom = setting(SETTING_BLOOM);
        picture.colors = setting(SETTING_COLORS);
        shape = picture_shape(width, height);
        area = picture_area(width, height, shape);
        if (!picture.scale)
            picture.scale = SDL_clamp(SDL_max((area.w + 639) / 640, (area.h + 447) / 448), 1, 8);
        picture.squeeze = WIDESCREEN_FLAT / shape;
    }
    picture.write_textures = setting(SETTING_WRITE_TEXTURES);
    widescreen_set(shape);
    gpu_set_picture(&picture);
}

static void show_frame(void)
{
    SDL_GPUCommandBuffer *commands;
    SDL_GPUTexture *screen;
    Uint32 width, height;
    GpuFrame frame = { 0 };
    const uint64_t start = timing_start();

    frames += gpu_take_frame(&frame);
    if (frame.texture) {
        SDL_SetAtomicInt(&frame_width, (int)frame.width);
        SDL_SetAtomicInt(&frame_height, (int)frame.height);
    }
    if (!window || !frame.texture)
        return;
    commands = SDL_AcquireGPUCommandBuffer(gpu_device());
    if (!commands)
        return;
    if (SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &screen, &width, &height)
        && screen) {
        const bool whole = setting(SETTING_ORIGINAL_PICTURE) != 0;
        const SDL_Rect all = free_area((int)width, (int)height);
        const SDL_Rect area = picture_area(all.w, all.h, whole ? 4.0f / 3.0f : picture_shape(all.w, all.h));
        Uint32 level = 0, hidden;
        SDL_GPUBlitInfo info = {
            .destination = {
                .texture = screen, .x = (Uint32)(all.x + area.x), .y = (Uint32)(all.y + area.y),
                .w = (Uint32)area.w, .h = (Uint32)area.h
            },
            .load_op = SDL_GPU_LOADOP_CLEAR, .clear_color = { 0, 0, 0, 1 },
            .filter = SDL_GPU_FILTER_LINEAR
        };

        /* From more than twice the size pixels would be skipped. */
        while (level + 1 < frame.levels && frame.height >> (level + 1) >= (Uint32)area.h)
            level++;
        hidden = whole ? 0 : (frame.height >> level) * BLACK_LINES / 480;
        info.source = (SDL_GPUBlitRegion){
            .texture = frame.texture, .mip_level = level, .y = hidden,
            .w = frame.width >> level, .h = (frame.height >> level) - 2 * hidden
        };
        SDL_BlitGPUTexture(commands, &info);
        touch_draw(gpu_device(), commands, screen, window);
    }
    SDL_SubmitGPUCommandBuffer(commands);
    timing_moment(MOMENT_SHOWN, start);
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

void window_numbers(WindowNumbers *numbers)
{
    numbers->width = SDL_GetAtomicInt(&frame_width);
    numbers->height = SDL_GetAtomicInt(&frame_height);
    numbers->refresh = (float)SDL_GetAtomicInt(&refresh_hundredths) / 100.0f;
}

void window_place(float x, float y, float *across, float *down)
{
    const float density = window ? SDL_GetWindowPixelDensity(window) : 1.0f;
    int width = 4, height = 3;
    SDL_Rect all, area;

    if (window)
        SDL_GetWindowSizeInPixels(window, &width, &height);
    all = free_area(width, height);
    area = picture_area(all.w, all.h, setting(SETTING_ORIGINAL_PICTURE) ? 4.0f / 3.0f : picture_shape(all.w, all.h));
    x = (x * density - (float)(all.x + area.x)) / (float)area.w;
    y = (y * density - (float)(all.y + area.y)) / (float)area.h;
    *across = 0.5f + (x - 0.5f) * ((float)area.w / (float)area.h) / (4.0f / 3.0f);
    *down = setting(SETTING_ORIGINAL_PICTURE) ? y : (BLACK_LINES + y * (480 - 2 * BLACK_LINES)) / 480;
}

static void show_rate(void)
{
    static Uint64 since;
    Uint64 now = SDL_GetTicks();
    const SDL_DisplayMode *mode;
    char title[80];

    if (!window || now - since < 1000)
        return;
    mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    SDL_SetAtomicInt(&refresh_hundredths, mode ? (int)(mode->refresh_rate * 100.0f + 0.5f) : 0);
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

void window_close_game(void)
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
#ifdef __ANDROID__
    /* A game that goes without a word has crashed, as far as the launcher can tell. */
    android_end(0);
#endif
    _Exit(0);
#endif
}

static void next_pack(void)
{
    static const char *const words[][LANGUAGES] = {
        { "Texture packs off", "Texturpakete aus", "Sans packs de textures" },
        { "All texture packs", "Alle Texturpakete", "Tous les packs de textures" },
        { "Texture pack: ", "Texturpaket: ", "Pack de textures : " },
        { "No texture packs", "Keine Texturpakete", "Aucun pack de textures" }
    };
    const int choice = packs_next();
    const char *name = packs_name(choice);
    char text[160];

    SDL_snprintf(text, sizeof text, "%s%s", words[packs_choices() == 1 ? 3 : name ? 2 : choice != 0][disc->language],
                 name ? name : "");
    notice_show(text);
}

static void handle(const SDL_Event *event)
{
#ifdef __ANDROID__
    if (window && touch_event(event, window))
        return;
#endif
    controls_event(event);
    switch (event->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        window_close_game();
        break;
    case SDL_EVENT_KEY_DOWN:
        if (event->key.key == SDLK_F11
            || (event->key.key == SDLK_RETURN && event->key.mod & SDL_KMOD_ALT)) {
            if (!event->key.repeat)
                switch_display();
            break;
        }
        if (event->key.key == SDLK_F3) {
            if (!event->key.repeat)
                setting_change(SETTING_SHOW_FRAME_RATE, !setting(SETTING_SHOW_FRAME_RATE));
            break;
        }
        if (event->key.key == SDLK_F9) {
            if (!event->key.repeat)
                next_pack();
            break;
        }
        if (event->key.key == SDLK_F10 && !event->key.repeat)
            setting_change(SETTING_ORIGINAL_PICTURE, !setting(SETTING_ORIGINAL_PICTURE));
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

/* Until the game has a picture. A new window can be white. */
static void show_black(void)
{
    SDL_GPUCommandBuffer *commands = SDL_AcquireGPUCommandBuffer(gpu_device());
    SDL_GPUColorTargetInfo target = { .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE, .clear_color = { 0, 0, 0, 1 } };

    if (!commands)
        return;
    if (SDL_WaitAndAcquireGPUSwapchainTexture(commands, window, &target.texture, NULL, NULL) && target.texture)
        SDL_EndGPURenderPass(SDL_BeginGPURenderPass(commands, &target, 1, NULL));
    SDL_SubmitGPUCommandBuffer(commands);
}

static void wait_for_line(void)
{
    int c;

    printf("[WINDOW] waiting\n");
    do
        c = getchar();
    while (c != '\n' && c != EOF);
}

int window_run(int (*game)(void), int visible, int wait)
{
    int width, height;
    SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_Thread *thread;
    SDL_Event event;
    int status = 1, running = 1;

    frame_event = SDL_RegisterEvents(2);
    end_event = frame_event + 1;
#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    android_watch();
#endif
    if (visible) {
        start_size(&width, &height);
        window = SDL_CreateWindow("The Found Expedition", width, height,
#ifdef __ANDROID__
                                  /* Without the bars of the system. */
                                  SDL_WINDOW_FULLSCREEN |
#endif
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
                                  | (wait || getenv("FE_HIDE_WINDOW") ? SDL_WINDOW_HIDDEN : 0));
        if (!window || !SDL_ClaimWindowForGPUDevice(gpu_device(), window)) {
            fprintf(stderr, "[WINDOW] %s\n", SDL_GetError());
            return 1;
        }
        icon_game(window);
    }
    use_settings();
    gpu_on_frame(frame_ready);
    if (wait) {
        wait_for_line();
        if (window && !getenv("FE_HIDE_WINDOW")) {
            SDL_ShowWindow(window);
            SDL_RaiseWindow(window);
            show_black();
        }
        printf("[WINDOW] open\n");
    }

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
        controls_window(window);
        show_rate();
    }
    SDL_WaitThread(thread, &status);
    return status;
}
