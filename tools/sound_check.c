/* Checks the sound stage's mixes with test tones, without the game.

       python tools/build.py --program
       build/release/bin/sound-check

   Each line puts a 1 kHz tone on one speaker, in dB below the tone, and says what
   comes out. For Pro Logic II it adds what a passive decoder makes of it: the sum
   of the two channels is the front, their difference the back. The program ends
   with 1 when a mix is not as it should be. */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "sound_mix.h"

enum { BINS = 32, SAMPLES = 32, PARTS = SOUND_PERIOD / SAMPLES, RATE = 48000, SECONDS = 2 };

typedef struct {
    const char *name;
    int bin;
} Speaker;

static const Speaker speakers[] = {
    { "front left", 6 }, { "front right", 7 }, { "centre", 2 }, { "back left", 8 }, { "back right", 9 },
};

static int failed;

static double decibels(double power)
{
    return power > 1e-12 ? 10 * log10(power) : -99.0;
}

/* Power of each channel and of the sum and difference of the first two, the
 * second second only, after the filters have settled. */
static void play(SoundLayout layout, int bin, double power[8])
{
    const double tone = 0.25;
    const int channels = sound_mix_channels(layout);
    static float bins[BINS][SAMPLES];
    int16_t stereo[SAMPLES][2];
    long n = 0;

    memset(power, 0, 8 * sizeof power[0]);
    sound_mix_use(layout);
    for (int period = 0; period < SECONDS * RATE / SOUND_PERIOD; period++) {
        for (int part = 0; part < PARTS; part++) {
            for (int i = 0; i < SAMPLES; i++, n++)
                bins[bin][i] = (float)(tone * sin(2 * 3.14159265358979 * 1000 * n / RATE));
            sound_mix_frame((const float (*)[SAMPLES])bins, part, stereo);
        }
        if (period < RATE / SOUND_PERIOD)
            continue;
        for (int f = 0; f < SOUND_PERIOD; f++) {
            const int16_t *frame = sound_mix_period() + f * channels;

            for (int c = 0; c < channels; c++)
                power[c] += (double)frame[c] * frame[c];
            power[6] += ((double)frame[0] + frame[1]) * ((double)frame[0] + frame[1]);
            power[7] += ((double)frame[0] - frame[1]) * ((double)frame[0] - frame[1]);
        }
    }
    memset(bins, 0, sizeof bins);
    for (int c = 0; c < 8; c++)
        power[c] /= (double)RATE * (SECONDS - 1) * (tone * 32767) * (tone * 32767) / 2;
}

static void expect(int ok, const char *what)
{
    if (!ok) {
        printf("    not as it should be: %s\n", what);
        failed = 1;
    }
}

int main(void)
{
    static const char *const names[] = { "stereo", "surround 5.1", "Pro Logic II", "mono" };
    double p[8];

    for (SoundLayout layout = LAYOUT_STEREO; layout <= LAYOUT_MONO; layout++) {
        printf("%s\n", names[layout]);
        for (size_t s = 0; s < sizeof speakers / sizeof speakers[0]; s++) {
            const int back = speakers[s].bin >= 8, left = speakers[s].bin == 6 || speakers[s].bin == 8;
            const int centre = speakers[s].bin == 2;

            play(layout, speakers[s].bin, p);
            printf("  %-12s", speakers[s].name);
            for (int c = 0; c < sound_mix_channels(layout); c++)
                printf(" %6.1f", decibels(p[c]));
            if (layout == LAYOUT_PRO_LOGIC)
                printf("   front %6.1f  back %6.1f", decibels(p[6] / 4), decibels(p[7] / 4));
            printf("\n");
            switch (layout) {
            case LAYOUT_STEREO:
                expect(fabs(decibels(p[left || centre ? 0 : 1]) - (centre || back ? -3.0 : 0.0)) < 0.2,
                       "the level on its side");
                expect(centre || decibels(p[left ? 1 : 0]) < -90, "silence on the other side");
                break;
            case LAYOUT_SURROUND: {
                const int own = speakers[s].bin == 2 ? 2 : speakers[s].bin - (speakers[s].bin >= 8 ? 4 : 6);

                expect(fabs(decibels(p[own])) < 0.2, "the level on its own speaker");
                break;
            }
            case LAYOUT_PRO_LOGIC:
                if (centre)
                    expect(decibels(p[7] / 4) < -40, "no back from the centre");
                else if (back)
                    expect(decibels(p[7]) - decibels(p[6]) > 10, "the back louder than the front");
                else
                    expect(fabs(decibels(p[6]) - decibels(p[7])) < 0.5, "a front side as loud in front as behind");
                if (!centre)
                    expect((decibels(p[0]) > decibels(p[1])) == left, "louder on its own side");
                break;
            case LAYOUT_MONO:
                expect(fabs(decibels(p[0]) - decibels(p[1])) < 0.01, "both channels the same");
                break;
            }
        }
    }
    printf(failed ? "Not every mix is right.\n" : "Every mix is right.\n");
    return failed;
}
