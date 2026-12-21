/* The toolkit's sound device (apu_xaudio2.h) over SDL3, the same on every
 * system in place of the toolkit's SDL2 and XAudio2 (patches 0006, 0016). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "apu_xaudio2.h"
#include "settings.h"
#include "sound_mix.h"
#include "sound_reverb.h"
#include "sound_spatial.h"

/* About a second of periods, how often the device's channels are looked at again. */
enum { RATE = 48000, PERIOD = SOUND_PERIOD, LOOK_AGAIN = RATE / PERIOD };

static SDL_AudioStream *stream;
static int buffer_samples, buffer_count;
static int channels = 2;
static int playing, dry;
static unsigned underruns, periods;
static uint64_t handed_over;
static Uint64 underrun_said;
static int revision_seen = -1, device_seen;
/* Windows' spatial sound is open, and surround goes there instead. */
static int spatial, through_spatial;

/* FE_SOUND_WAV: what the sound stage made, before any muting, for tests. */
static FILE *wav;
static int wav_channels;
static uint32_t wav_frames;

static int env_number(const char *name, int fallback, int low, int high)
{
    const char *text = getenv(name);
    int value = text && *text ? atoi(text) : fallback;

    return value < low ? low : value > high ? high : value;
}

static int frame_bytes(void)
{
    return channels * (int)sizeof(int16_t);
}

static void put32(unsigned char *at, uint32_t value)
{
    for (int i = 0; i < 4; i++)
        at[i] = (unsigned char)(value >> 8 * i);
}

/* Written again each second: the program may end without closing it. */
static void wav_header(void)
{
    unsigned char h[44] = "RIFF....WAVEfmt \x10\0\0\0\x01\0..........\x04\0\x10\0data";
    const uint32_t bytes = wav_frames * (uint32_t)wav_channels * 2;

    put32(h + 4, 36 + bytes);
    h[22] = (unsigned char)wav_channels;
    h[23] = 0;
    put32(h + 24, RATE);
    put32(h + 28, RATE * (uint32_t)wav_channels * 2);
    h[32] = (unsigned char)(wav_channels * 2);
    h[33] = 0;
    put32(h + 40, bytes);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, wav);
    fseek(wav, 0, SEEK_END);
    fflush(wav);
}

static void wav_write(const int16_t *samples)
{
    if (!wav)
        return;
    if (channels != wav_channels) {
        fprintf(stderr, "[AUDIO] FE_SOUND_WAV ends: the sound mode changed\n");
        wav_header();
        fclose(wav);
        wav = NULL;
        return;
    }
    fwrite(samples, (size_t)frame_bytes(), PERIOD, wav);
    wav_frames += PERIOD;
    if (periods % LOOK_AGAIN == 0)
        wav_header();
}

static SoundLayout wanted(int device)
{
    switch (setting(SETTING_SOUND_MODE)) {
    case SOUND_STEREO:
        return LAYOUT_STEREO;
    case SOUND_SURROUND:
        /* SDL would mix it down for fewer speakers, at a third of the level. */
        return device >= 6 ? LAYOUT_SURROUND : LAYOUT_STEREO;
    case SOUND_PRO_LOGIC:
        return LAYOUT_PRO_LOGIC;
    case SOUND_MONO:
        return LAYOUT_MONO;
    default:
        return device >= 6 ? LAYOUT_SURROUND : LAYOUT_STEREO;
    }
}

/* Between two periods: the setting or the device may have changed. Spatial
 * sound is looked for only when the setting changes, as opening it takes a while. */
static void choose_layout(void)
{
    static const char *const names[] = { "stereo", "surround 5.1", "Pro Logic II", "mono" };
    SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, RATE };
    const int changed = settings_revision() != revision_seen;
    const char *driver = SDL_GetCurrentAudioDriver();
    int device = 2, to_spatial;
    SoundLayout layout;

    if (spatial && !spatial_alive()) {
        spatial_close();
        spatial = 0;
    }
    /* Spatial sound plays on the real device behind SDL's back, also in a test with
     * SDL's dummy driver. */
    if (!spatial && changed && driver && !strcmp(driver, "wasapi"))
        spatial = spatial_open();
    if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream), &spec, NULL))
        device = spec.channels;
    revision_seen = settings_revision();
    sound_reverb_strength(setting(SETTING_REVERB));
    layout = wanted(spatial ? 6 : device);
    to_spatial = spatial && layout == LAYOUT_SURROUND;
    if (layout == sound_mix_layout() && to_spatial == through_spatial && device == device_seen && periods)
        return;
    device_seen = device;
    if (to_spatial && !through_spatial) {
        SDL_PauseAudioStreamDevice(stream);
        SDL_ClearAudioStream(stream);
        playing = 0;
    } else if (!to_spatial && through_spatial) {
        spatial_clear();
    }
    through_spatial = to_spatial;
    sound_mix_use(layout);
    channels = sound_mix_channels(layout);
    spec.format = SDL_AUDIO_S16;
    spec.channels = through_spatial ? 2 : channels;
    spec.freq = RATE;
    if (!SDL_SetAudioStreamFormat(stream, &spec, NULL))
        fprintf(stderr, "[AUDIO] %s\n", SDL_GetError());
    if (through_spatial)
        fprintf(stderr, "[AUDIO] surround 5.1 through spatial sound\n");
    else
        fprintf(stderr, "[AUDIO] %s for a device with %d channels\n", names[layout], device);
}

int xa2_init(void)
{
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, RATE };
    const char *headless = getenv("RECOMP_HEADLESS");
    const char *path = getenv("FE_SOUND_WAV");
    const char *driver;
    char frames[16];

    if (stream)
        return 1;
    buffer_samples = env_number("RECOMP_AUDIO_BUF_SAMPLES", 512, 128, 4096);
    buffer_count = env_number("RECOMP_AUDIO_BUF_COUNT", 4, 2, 8);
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
    periods = 0;
    driver = SDL_GetCurrentAudioDriver();
    fprintf(stderr, "[AUDIO] %s, %d Hz, %d buffers of %d samples\n",
            driver ? driver : "?", RATE, buffer_count, buffer_samples);
    choose_layout();
    if (path && *path && (wav = fopen(path, "wb")) != NULL) {
        wav_channels = channels;
        wav_frames = 0;
        wav_header();
    }
    return 1;
}

void xa2_shutdown(void)
{
    if (!stream)
        return;
    if (wav) {
        wav_header();
        fclose(wav);
        wav = NULL;
    }
    spatial_close();
    spatial = through_spatial = 0;
    SDL_DestroyAudioStream(stream);
    stream = NULL;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    fprintf(stderr, "[AUDIO] closed, %u underruns\n", underruns);
}

int xa2_is_active(void)
{
    return stream != NULL;
}

static int silent(const int16_t *samples, int count)
{
    for (int i = 0; i < count; i++)
        if (samples[i])
            return 0;
    return 1;
}

int xa2_submit_samples(const int16_t *samples, int count)
{
    static int16_t quiet[PERIOD * 6];
    const int16_t *data = samples;
    int low, high;

    if (!stream || count <= 0)
        return 0;
    if (count == PERIOD) {
        data = sound_mix_period();
        wav_write(data);
        /* The toolkit's mutes clear the stereo it hands over, never our period. */
        if (silent(samples, 2 * count))
            data = quiet;
    } else if (channels != 2) {
        return 0;
    }
    if (through_spatial) {
        spatial_put(data, count);
    } else if (!SDL_PutAudioStreamData(stream, data, count * frame_bytes())) {
        fprintf(stderr, "[AUDIO] %s\n", SDL_GetError());
        return 0;
    }
    handed_over += (uint64_t)count;
    if (!playing && !through_spatial) {
        xa2_pacing_marks(buffer_samples, buffer_count, PERIOD, &low, &high);
        if (SDL_GetAudioStreamQueued(stream) / frame_bytes() >= low) {
            playing = 1;
            SDL_ResumeAudioStreamDevice(stream);
        }
    }
    if (++periods % LOOK_AGAIN == 0 || settings_revision() != revision_seen)
        choose_layout();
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
    queued = through_spatial ? spatial_queued() : SDL_GetAudioStreamQueued(stream) / frame_bytes();
    if (queued > 0 || (!playing && !through_spatial)) {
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
    queued = (uint64_t)(through_spatial ? spatial_queued() : SDL_GetAudioStreamQueued(stream) / frame_bytes());
    return handed_over > queued ? handed_over - queued : 0;
}
