/* The toolkit's sound device (apu_xaudio2.h) over SDL3, the same on every
 * system in place of the toolkit's SDL2 and XAudio2 (patches 0006, 0016). */
#include <stdio.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include "apu_xaudio2.h"

enum { RATE = 48000, FRAME = 2 * sizeof(int16_t), PERIOD = 256 };

static SDL_AudioStream *stream;
static int buffer_samples, buffer_count;
static int playing, dry;
static unsigned underruns;
static uint64_t handed_over;
static Uint64 underrun_said;

static int setting(const char *name, int fallback, int low, int high)
{
    const char *text = getenv(name);
    int value = text && *text ? atoi(text) : fallback;

    return value < low ? low : value > high ? high : value;
}

int xa2_init(void)
{
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, RATE };
    const char *headless = getenv("RECOMP_HEADLESS");
    const char *driver;
    char frames[16];

    if (stream)
        return 1;
    buffer_samples = setting("RECOMP_AUDIO_BUF_SAMPLES", 512, 128, 4096);
    buffer_count = setting("RECOMP_AUDIO_BUF_COUNT", 4, 2, 8);
    /* SDL_AUDIO_DRIVER in the environment still wins, to hear a headless run. */
    if (headless && *headless && *headless != '0')
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    snprintf(frames, sizeof frames, "%d", buffer_samples);
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, frames);
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        fprintf(stderr, "[AUDIO] %s\n", SDL_GetError());
        return 0;
    }
    stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
    if (!stream) {
        fprintf(stderr, "[AUDIO] %s\n", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return 0;
    }
    /* The device opens paused and plays once the first periods are queued:
     * started at once, it pulled a whole buffer before the game had one. */
    playing = dry = 0;
    handed_over = 0;
    driver = SDL_GetCurrentAudioDriver();
    fprintf(stderr, "[AUDIO] %s, %d Hz stereo, %d buffers of %d samples\n",
            driver ? driver : "?", RATE, buffer_count, buffer_samples);
    return 1;
}

void xa2_shutdown(void)
{
    if (!stream)
        return;
    SDL_DestroyAudioStream(stream);
    stream = NULL;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    fprintf(stderr, "[AUDIO] closed, %u underruns\n", underruns);
}

int xa2_is_active(void)
{
    return stream != NULL;
}

int xa2_submit_samples(const int16_t *samples, int count)
{
    int low, high;

    if (!stream || count <= 0)
        return 0;
    if (!SDL_PutAudioStreamData(stream, samples, count * FRAME)) {
        fprintf(stderr, "[AUDIO] %s\n", SDL_GetError());
        return 0;
    }
    handed_over += (uint64_t)count;
    if (!playing) {
        xa2_pacing_marks(buffer_samples, buffer_count, PERIOD, &low, &high);
        if (SDL_GetAudioStreamQueued(stream) / FRAME >= low) {
            playing = 1;
            SDL_ResumeAudioStreamDevice(stream);
        }
    }
    return 1;
}

int xa2_get_buffer_size(void)
{
    return buffer_samples;
}

int xa2_get_buffer_count(void)
{
    return buffer_count;
}

/* An empty queue while playing means the device padded with silence: one
 * underrun per dry spell, said at most once a second. */
int xa2_queued_samples(void)
{
    int queued;
    Uint64 now;

    if (!stream)
        return 0;
    queued = SDL_GetAudioStreamQueued(stream) / FRAME;
    if (queued > 0 || !playing) {
        dry = 0;
    } else if (!dry) {
        dry = 1;
        underruns++;
        now = SDL_GetTicks();
        if (now - underrun_said >= 1000) {
            underrun_said = now;
            fprintf(stderr, "[AUDIO] underrun x%u\n", underruns);
        }
    }
    return queued;
}

void xa2_expect_drain(void)
{
    dry = 1;
}

unsigned xa2_underruns(void)
{
    return underruns;
}

uint64_t xa2_samples_played(void)
{
    uint64_t queued;

    if (!stream)
        return 0;
    queued = (uint64_t)(SDL_GetAudioStreamQueued(stream) / FRAME);
    return handed_over > queued ? handed_over - queued : 0;
}
