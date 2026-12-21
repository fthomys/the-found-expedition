#include "frame_rate.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_timer.h>

#include "disc.h"
#include "frame_pace.h"
#include "gpu/gpu.h"
#include "gpu/timing.h"
#include "gpu/video_memory.h"
#include "gpu/wide.h"
#include "recomp_types.h"
#include "settings.h"
#include "version.h"
#include "window.h"

/* What the context draws into, 0 for the screen, see docs/game-notes.md. */
enum { CONTEXT_TARGET = 0x18 };

enum { LINES = 4, LONGEST = 80 };
static const float sizes[LINES] = { 10.0f, 9.0f, 9.0f, 9.0f };
static const float left = 8.0f / 640.0f, top = 6.0f / 448.0f;

static struct {
    Uint64 start, last, gap;    /* ns */
    int frames, ready;          /* ready: a whole second has been counted */
    uint32_t text[LINES];       /* in guest memory */
} rate;

static const char *times(int value, char *text, size_t size)
{
    if (value <= 1)
        return "off";
    snprintf(text, size, "%dx", value);
    return text;
}

static double per_frame(Uint64 spent, uint32_t frames)
{
    return frames ? (double)spent / SDL_NS_PER_MS / frames : 0.0;
}

/* The picture as it is drawn, then what the renderer did for it in the last second. */
static void write_details(void)
{
    const int original = setting(SETTING_ORIGINAL_PICTURE);
    const char *api = gpu_device() ? version_renderer_name(SDL_GetGPUDeviceDriver(gpu_device())) : NULL;
    const uint64_t memory = video_memory_used();
    char line[LONGEST], samples[8], anisotropy[8], screen[24] = "", card[24] = "";
    TimingSecond renderer;
    WindowNumbers window;

    window_numbers(&window);
    timing_last_second(&renderer);
    if (window.refresh > 0)
        snprintf(screen, sizeof screen, "  screen %.0f Hz", (double)window.refresh);
    if (memory)
        snprintf(card, sizeof card, "  VRAM %u MB", (unsigned)(memory >> 20));
    snprintf(line, sizeof line, "%s  %dx%d  AA %s  AF %s  game %d Hz%s", api ? api : "no GPU", window.width,
             window.height, times(original ? 1 : setting(SETTING_ANTI_ALIASING), samples, sizeof samples),
             times(original ? 1 : setting(SETTING_ANISOTROPY), anisotropy, sizeof anisotropy), frame_pace_rate(),
             screen);
    game_text_set(rate.text[1], LONGEST - 1, line);
    snprintf(line, sizeof line, "%u draws  renderer %.1f ms  waiting %.1f ms%s",
             renderer.frames ? renderer.count[TIME_DRAWING] / renderer.frames : 0,
             per_frame(renderer.spent[TIME_DRAWING], renderer.frames),
             per_frame(renderer.spent[TIME_WAITING], renderer.frames), card);
    game_text_set(rate.text[2], LONGEST - 1, line);
    snprintf(line, sizeof line, "new this second: %u shaders  %u pipelines  %u textures",
             renderer.count[TIME_SHADERS], renderer.count[TIME_PIPELINES], renderer.count[TIME_TEXTURES]);
    game_text_set(rate.text[3], LONGEST - 1, line);
}

static void count(void)
{
    const Uint64 now = SDL_GetTicksNS();
    char line[LONGEST];
    double seconds;

    if (rate.last && now - rate.last > rate.gap)
        rate.gap = now - rate.last;
    rate.last = now;
    if (!rate.start) {
        rate.start = now;
        return;
    }
    rate.frames++;
    if (now - rate.start < SDL_NS_PER_SECOND)
        return;
    seconds = (double)(now - rate.start) / SDL_NS_PER_SECOND;
    snprintf(line, sizeof line, "%.0f fps  %.1f ms  max %.1f ms", rate.frames / seconds,
             seconds * 1000.0 / rate.frames, (double)rate.gap / SDL_NS_PER_MS);
    game_text_set(rate.text[0], LONGEST - 1, line);
    write_details();
    rate.ready = 1;
    rate.start = now;
    rate.frames = 0;
    rate.gap = 0;
}

void frame_rate_draw(const TextAddresses *game, uint32_t context)
{
    TextSaved saved;
    uint32_t font;
    float squeeze, x, y = top;

    /* A frame drawn into a texture comes back later as part of another one. */
    if (MEM32(context + CONTEXT_TARGET))
        return;
    /* Counting starts again when the setting comes on, so the time it was off does not show. */
    if (!setting(SETTING_SHOW_FRAME_RATE)) {
        uint32_t text[LINES];

        memcpy(text, rate.text, sizeof text);
        memset(&rate, 0, sizeof rate);
        memcpy(rate.text, text, sizeof text);
        return;
    }
    for (int i = 0; i < LINES; i++)
        if (!rate.text[i] && !(rate.text[i] = game_text_room(LONGEST - 1)))
            return;
    count();
    if (!rate.ready || !(font = game_text_font()))
        return;
    /* Flat drawings stay in the middle of a wide window; the lines go to its edge. */
    squeeze = wide_squeeze();
    x = left - (1.0f - squeeze) / (2.0f * squeeze);
    game_text_begin(font, &saved);
    for (int i = 0; i < LINES; i++)
        y += game_text_line(game, font, context, rate.text[i], sizes[i], x, y, TEXT_LEFT, TEXT_TOP) * 1.15f;
    game_text_end(font, &saved);
}
