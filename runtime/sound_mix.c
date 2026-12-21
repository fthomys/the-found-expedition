#include <math.h>
#include <stdio.h>

#include "sound_mix.h"
#include "sound_reverb.h"

enum { BINS = 32, SAMPLES = 32, FIRST_SEND = 10 };
enum { FRONT_LEFT, FRONT_RIGHT, CENTRE, LOW, BACK_LEFT, BACK_RIGHT, SPEAKERS };

/* -3 dB, the level of the centre and the back in a stereo downmix (ITU-R BS.775). */
#define HALF_POWER 0.70710678f
/* Pro Logic II puts each back channel into both sides, -1.2 dB on its own and
 * -6.2 dB on the other, turned by 90 degrees the other way round on each side. */
#define NEAR_SIDE 0.8718f
#define FAR_SIDE 0.4899f

/* The 90 degrees: a Hilbert filter, exact down to about 200 Hz; the direct
 * parts wait for it as long as it lags. */
enum { TAPS = 255, LAG = TAPS / 2 };

static SoundLayout layout = LAYOUT_STEREO;
static int16_t period[SOUND_PERIOD * SPEAKERS];

void sound_mix_use(SoundLayout next)
{
    layout = next;
}

SoundLayout sound_mix_layout(void)
{
    return layout;
}

int sound_mix_channels(SoundLayout of)
{
    return of == LAYOUT_SURROUND ? SPEAKERS : 2;
}

const int16_t *sound_mix_period(void)
{
    return period;
}

static void speakers(const float bins[BINS][SAMPLES], int i, float out[SPEAKERS])
{
    out[FRONT_LEFT] = bins[0][i] + bins[6][i];
    out[FRONT_RIGHT] = bins[1][i] + bins[7][i];
    out[CENTRE] = bins[2][i];
    out[LOW] = bins[3][i];
    out[BACK_LEFT] = bins[4][i] + bins[8][i];
    out[BACK_RIGHT] = bins[5][i] + bins[9][i];
    /* The game sends nothing to the chip's reverb. Ours hears the positioned effects
     * where the music never plays: the centre and behind. */
    float send = bins[2][i] + bins[8][i] + bins[9][i], wet_left, wet_right;

    /* The chip's effects do not run, so what is sent to them plays dry, as it always did. */
    for (int b = FIRST_SEND; b < BINS; b++) {
        out[b & 1 ? FRONT_RIGHT : FRONT_LEFT] += bins[b][i];
        send += bins[b][i];
    }
    sound_reverb(send, &wet_left, &wet_right);
    out[FRONT_LEFT] += wet_left;
    out[FRONT_RIGHT] += wet_right;
    out[BACK_LEFT] += HALF_POWER * wet_left;
    out[BACK_RIGHT] += HALF_POWER * wet_right;
}

typedef struct {
    float filter[TAPS];
    float back_left[TAPS], back_right[TAPS], left[TAPS], right[TAPS];
    int at;
} Matrix;

static void matrix_start(Matrix *m)
{
    const float pi = 3.14159265f;

    for (int k = 0; k < TAPS; k++) {
        const int n = k - LAG;
        const float window = 0.42f - 0.5f * cosf(2 * pi * k / (TAPS - 1)) + 0.08f * cosf(4 * pi * k / (TAPS - 1));

        m->filter[k] = n & 1 ? 2.0f / (pi * (float)n) * window : 0.0f;
    }
}

/* The Hilbert transform of the newest TAPS samples of one ring, LAG samples late.
 * Only the taps an odd distance from the middle are not zero. */
static float turned(const Matrix *m, const float *ring)
{
    float sum = 0.0f;

    for (int k = (LAG + 1) % 2; k < TAPS; k += 2)
        sum += m->filter[k] * ring[(m->at - k + TAPS) % TAPS];
    return sum;
}

static void pro_logic(const float s[SPEAKERS], float *lt, float *rt)
{
    static Matrix m;
    static int ready;
    int late;

    if (!ready) {
        matrix_start(&m);
        ready = 1;
    }
    m.at = (m.at + 1) % TAPS;
    m.left[m.at] = s[FRONT_LEFT] + HALF_POWER * s[CENTRE];
    m.right[m.at] = s[FRONT_RIGHT] + HALF_POWER * s[CENTRE];
    m.back_left[m.at] = NEAR_SIDE * s[BACK_LEFT] + FAR_SIDE * s[BACK_RIGHT];
    m.back_right[m.at] = FAR_SIDE * s[BACK_LEFT] + NEAR_SIDE * s[BACK_RIGHT];
    late = (m.at - LAG + TAPS) % TAPS;
    *lt = m.left[late] + turned(&m, m.back_left);
    *rt = m.right[late] - turned(&m, m.back_right);
}

static int16_t sample(float x)
{
    if (x > 1.0f)
        x = 1.0f;
    if (x < -1.0f)
        x = -1.0f;
    return (int16_t)(x * 32767.0f);
}

static void name_sends(const float bins[BINS][SAMPLES])
{
    static unsigned named;

    for (int b = FIRST_SEND; b < BINS; b++) {
        if (named & 1u << b)
            continue;
        for (int i = 0; i < SAMPLES; i++) {
            if (bins[b][i] != 0.0f) {
                named |= 1u << b;
                fprintf(stderr, "[AUDIO] mix bin %d sends to an effect of the sound chip, "
                                "which does not run: it plays dry\n", b);
                break;
            }
        }
    }
}

void sound_mix_frame(const float bins[32][32], int part, int16_t stereo[32][2])
{
    const int channels = sound_mix_channels(layout);
    int16_t *out = period + part * SAMPLES * channels;
    float s[SPEAKERS];

    for (int i = 0; i < SAMPLES; i++, out += channels) {
        float left, right;

        speakers(bins, i, s);
        left = s[FRONT_LEFT] + HALF_POWER * (s[CENTRE] + s[BACK_LEFT]);
        right = s[FRONT_RIGHT] + HALF_POWER * (s[CENTRE] + s[BACK_RIGHT]);
        stereo[i][0] = sample(left);
        stereo[i][1] = sample(right);
        switch (layout) {
        case LAYOUT_SURROUND:
            for (int c = 0; c < SPEAKERS; c++)
                out[c] = sample(s[c]);
            break;
        case LAYOUT_PRO_LOGIC:
            pro_logic(s, &left, &right);
            stereo[i][0] = out[0] = sample(left);
            stereo[i][1] = out[1] = sample(right);
            break;
        case LAYOUT_MONO:
            stereo[i][0] = stereo[i][1] = out[0] = out[1] = sample(0.5f * (left + right));
            break;
        default:
            out[0] = stereo[i][0];
            out[1] = stereo[i][1];
            break;
        }
    }
    name_sends(bins);
}
