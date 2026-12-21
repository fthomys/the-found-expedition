#include <stdio.h>

#include "sound_mix.h"

enum { BINS = 32, SAMPLES = 32, FIRST_SEND = 10 };
enum { FRONT_LEFT, FRONT_RIGHT, CENTRE, LOW, BACK_LEFT, BACK_RIGHT, SPEAKERS };

/* -3 dB, the level of the centre and the back in a stereo downmix (ITU-R BS.775). */
#define HALF_POWER 0.70710678f

static void speakers(const float bins[BINS][SAMPLES], int i, float out[SPEAKERS])
{
    out[FRONT_LEFT] = bins[0][i] + bins[6][i];
    out[FRONT_RIGHT] = bins[1][i] + bins[7][i];
    out[CENTRE] = bins[2][i];
    out[LOW] = bins[3][i];
    out[BACK_LEFT] = bins[4][i] + bins[8][i];
    out[BACK_RIGHT] = bins[5][i] + bins[9][i];
}

static int16_t sample(float x)
{
    if (x > 1.0f)
        x = 1.0f;
    if (x < -1.0f)
        x = -1.0f;
    return (int16_t)(x * 32767.0f);
}

void sound_mix_frame(const float bins[32][32], int part, int16_t stereo[32][2])
{
    static unsigned named;
    float s[SPEAKERS];

    (void)part;
    for (int i = 0; i < SAMPLES; i++) {
        float left, right;

        speakers(bins, i, s);
        left = s[FRONT_LEFT] + HALF_POWER * (s[CENTRE] + s[BACK_LEFT]);
        right = s[FRONT_RIGHT] + HALF_POWER * (s[CENTRE] + s[BACK_RIGHT]);
        /* The chip's effects do not run, so what is sent to them plays dry, as it always did. */
        for (int b = FIRST_SEND; b < BINS; b++) {
            if (b & 1)
                right += bins[b][i];
            else
                left += bins[b][i];
        }
        stereo[i][0] = sample(left);
        stereo[i][1] = sample(right);
    }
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
