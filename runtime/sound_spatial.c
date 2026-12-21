#include "sound_spatial.h"

#ifdef _WIN32

#define COBJMACROS
#include <stdio.h>
#include <string.h>

#include <windows.h>
#include <mmdeviceapi.h>
#include <spatialaudioclient.h>

#include <SDL3/SDL.h>

/* From the Windows SDK's headers, which declare but do not define them for C. */
static const GUID clsid_enumerator = { 0xBCDE0395, 0xE52F, 0x467C, { 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E } };
static const GUID iid_enumerator = { 0xA95664D2, 0x9614, 0x4F35, { 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6 } };
static const GUID iid_client = { 0xBBF8E066, 0xAAAA, 0x49BE, { 0x9A, 0x4D, 0xFD, 0x2A, 0x85, 0x8E, 0xA2, 0x7F } };
static const GUID iid_stream = { 0xBAB5F473, 0xB423, 0x477B, { 0x85, 0xF5, 0xB5, 0xA3, 0x32, 0xA0, 0x41, 0x53 } };

enum { RATE = 48000, SPEAKERS = 6, MOST_FRAMES = RATE / 10, STARTING = 0, RUNNING = 1, ENDED = -1 };

static const AudioObjectType speakers[SPEAKERS] = {
    AudioObjectType_FrontLeft, AudioObjectType_FrontRight, AudioObjectType_FrontCenter,
    AudioObjectType_LowFrequency, AudioObjectType_BackLeft, AudioObjectType_BackRight,
};

static SDL_AudioStream *queue;      /* 16-bit in, float out */
static SDL_Thread *thread;
static SDL_AtomicInt state, stopping;
static HANDLE wake;

typedef struct {
    IMMDeviceEnumerator *enumerator;
    IMMDevice *device;
    ISpatialAudioClient *client;
    ISpatialAudioObjectRenderStream *stream;
    ISpatialAudioObject *objects[SPEAKERS];
} Renderer;

static HRESULT start(Renderer *r)
{
    static const WAVEFORMATEX format = { WAVE_FORMAT_IEEE_FLOAT, 1, RATE, RATE * 4, 4, 32, 0 };
    SpatialAudioObjectRenderStreamActivationParams params;
    PROPVARIANT blob;
    UINT32 dynamic = 0;
    AudioObjectType mask = 0;
    HRESULT hr;

    hr = CoCreateInstance(&clsid_enumerator, NULL, CLSCTX_ALL, &iid_enumerator, (void **)&r->enumerator);
    if (SUCCEEDED(hr))
        hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(r->enumerator, eRender, eConsole, &r->device);
    if (SUCCEEDED(hr))
        hr = IMMDevice_Activate(r->device, &iid_client, CLSCTX_INPROC_SERVER, NULL, (void **)&r->client);
    if (SUCCEEDED(hr))
        hr = ISpatialAudioClient_IsAudioObjectFormatSupported(r->client, &format);
    /* Without a renderer for headphones chosen, Windows only mixes the objects down again. */
    if (SUCCEEDED(hr))
        hr = ISpatialAudioClient_GetMaxDynamicObjectCount(r->client, &dynamic);
    if (SUCCEEDED(hr) && !dynamic)
        hr = E_NOTIMPL;
    if (FAILED(hr))
        return hr;
    for (int i = 0; i < SPEAKERS; i++)
        mask |= speakers[i];
    memset(&params, 0, sizeof params);
    params.ObjectFormat = &format;
    params.StaticObjectTypeMask = mask;
    params.Category = AudioCategory_GameEffects;
    params.EventHandle = wake;
    memset(&blob, 0, sizeof blob);
    blob.vt = VT_BLOB;
    blob.blob.cbSize = sizeof params;
    blob.blob.pBlobData = (BYTE *)&params;
    hr = ISpatialAudioClient_ActivateSpatialAudioStream(r->client, &blob, &iid_stream, (void **)&r->stream);
    for (int i = 0; i < SPEAKERS && SUCCEEDED(hr); i++)
        hr = ISpatialAudioObjectRenderStream_ActivateSpatialAudioObject(r->stream, speakers[i], &r->objects[i]);
    if (SUCCEEDED(hr))
        hr = ISpatialAudioObjectRenderStream_Start(r->stream);
    return hr;
}

static void finish(Renderer *r)
{
    if (r->stream)
        ISpatialAudioObjectRenderStream_Stop(r->stream);
    for (int i = 0; i < SPEAKERS; i++)
        if (r->objects[i])
            ISpatialAudioObject_Release(r->objects[i]);
    if (r->stream)
        ISpatialAudioObjectRenderStream_Release(r->stream);
    if (r->client)
        ISpatialAudioClient_Release(r->client);
    if (r->device)
        IMMDevice_Release(r->device);
    if (r->enumerator)
        IMMDeviceEnumerator_Release(r->enumerator);
}

/* One pass for each buffer Windows asks for, about every 10 ms; what the queue
 * lacks is silence. */
static HRESULT render(Renderer *r, float *mix)
{
    UINT32 dynamic, frames;
    int have;
    HRESULT hr = ISpatialAudioObjectRenderStream_BeginUpdatingAudioObjects(r->stream, &dynamic, &frames);

    if (FAILED(hr))
        return hr;
    if (frames > MOST_FRAMES)
        frames = MOST_FRAMES;
    have = SDL_GetAudioStreamData(queue, mix, (int)(frames * SPEAKERS * sizeof(float)));
    have = have > 0 ? have / (int)(SPEAKERS * sizeof(float)) : 0;
    memset(mix + have * SPEAKERS, 0, (frames - have) * SPEAKERS * sizeof(float));
    for (int i = 0; i < SPEAKERS; i++) {
        BYTE *buffer;
        UINT32 bytes;

        if (FAILED(ISpatialAudioObject_GetBuffer(r->objects[i], &buffer, &bytes)))
            continue;
        for (UINT32 f = 0; f < frames && f < bytes / sizeof(float); f++)
            ((float *)buffer)[f] = mix[f * SPEAKERS + i];
    }
    return ISpatialAudioObjectRenderStream_EndUpdatingAudioObjects(r->stream);
}

static int run(void *unused)
{
    static float mix[MOST_FRAMES * SPEAKERS];
    Renderer r;
    HRESULT hr;

    (void)unused;
    memset(&r, 0, sizeof r);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    hr = start(&r);
    if (FAILED(hr))
        fprintf(stderr, "[AUDIO] no spatial sound for headphones (0x%08lX)\n", (unsigned long)hr);
    else
        fprintf(stderr, "[AUDIO] spatial sound for headphones: six objects\n");
    SDL_SetAtomicInt(&state, SUCCEEDED(hr) ? RUNNING : ENDED);
    while (SUCCEEDED(hr) && !SDL_GetAtomicInt(&stopping)) {
        if (WaitForSingleObject(wake, 200) != WAIT_OBJECT_0)
            continue;
        hr = render(&r, mix);
        if (FAILED(hr))
            fprintf(stderr, "[AUDIO] spatial sound ended (0x%08lX)\n", (unsigned long)hr);
    }
    finish(&r);
    CoUninitialize();
    SDL_SetAtomicInt(&state, ENDED);
    return 0;
}

int spatial_open(void)
{
    const SDL_AudioSpec in = { SDL_AUDIO_S16, SPEAKERS, RATE }, out = { SDL_AUDIO_F32, SPEAKERS, RATE };

    if (thread)
        return spatial_alive();
    queue = SDL_CreateAudioStream(&in, &out);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!queue || !wake) {
        spatial_close();
        return 0;
    }
    SDL_SetAtomicInt(&state, STARTING);
    SDL_SetAtomicInt(&stopping, 0);
    thread = SDL_CreateThread(run, "spatial sound", NULL);
    while (thread && SDL_GetAtomicInt(&state) == STARTING)
        SDL_Delay(1);
    if (!spatial_alive()) {
        spatial_close();
        return 0;
    }
    return 1;
}

void spatial_close(void)
{
    if (thread) {
        SDL_SetAtomicInt(&stopping, 1);
        SetEvent(wake);
        SDL_WaitThread(thread, NULL);
        thread = NULL;
    }
    if (queue)
        SDL_DestroyAudioStream(queue);
    queue = NULL;
    if (wake)
        CloseHandle(wake);
    wake = NULL;
}

int spatial_alive(void)
{
    return thread && SDL_GetAtomicInt(&state) == RUNNING;
}

void spatial_put(const int16_t *samples, int frames)
{
    if (queue)
        SDL_PutAudioStreamData(queue, samples, frames * SPEAKERS * (int)sizeof(int16_t));
}

int spatial_queued(void)
{
    return queue ? SDL_GetAudioStreamQueued(queue) / (SPEAKERS * (int)sizeof(int16_t)) : 0;
}

void spatial_clear(void)
{
    if (queue)
        SDL_ClearAudioStream(queue);
}

#else

int spatial_open(void)
{
    return 0;
}

void spatial_close(void)
{
}

int spatial_alive(void)
{
    return 0;
}

void spatial_put(const int16_t *samples, int frames)
{
    (void)samples;
    (void)frames;
}

int spatial_queued(void)
{
    return 0;
}

void spatial_clear(void)
{
}

#endif
