#include "sound_reverb.h"

#include <string.h>

typedef enum { PLACE_NONE, PLACE_OPEN, PLACE_JUNGLE, PLACE_STONE, PLACE_CAVE, PLACE_VALLEY, PLACES } Place;

/* After Schroeder and Moorer: eight damped comb filters side by side, then four allpasses in a row,
 * for each side. The right side's delays are longer, so that the two differ. Lengths at 48 kHz. */
enum { COMBS = 8, ALLPASSES = 4, SPREAD = 25, LONGEST_COMB = 1760 + SPREAD, LONGEST_ALLPASS = 605 + SPREAD,
       LONGEST_WAIT = 2400 };
static const int comb_length[COMBS] = { 1214, 1293, 1390, 1476, 1548, 1623, 1695, 1760 };
static const int allpass_length[ALLPASSES] = { 605, 480, 371, 245 };

typedef struct {
    float comb[COMBS][LONGEST_COMB], kept[COMBS];
    int comb_at[COMBS];
    float allpass[ALLPASSES][LONGEST_ALLPASS];
    int allpass_at[ALLPASSES];
} Side;

/* How each place sounds: how long the tail rings, how much its highs fade, how loud
 * it comes back and how long after the sound it starts. */
typedef struct { float ring, dull, loud, wait_ms; } Sound;
static const Sound sounds[PLACES] = {
    [PLACE_NONE] = { 0.5f, 0.5f, 0.0f, 0.0f },
    [PLACE_OPEN] = { 0.62f, 0.55f, 0.10f, 8.0f },
    [PLACE_JUNGLE] = { 0.70f, 0.50f, 0.14f, 12.0f },
    [PLACE_STONE] = { 0.82f, 0.30f, 0.26f, 18.0f },
    [PLACE_CAVE] = { 0.88f, 0.25f, 0.32f, 25.0f },
    [PLACE_VALLEY] = { 0.78f, 0.45f, 0.16f, 40.0f },
};

/* Every level of the three discs by the hash of its name, sorted by what it is. */
static const struct { uint32_t level; Place place; } levels[] = {
    /* Jungle */
    { 0x0081082C, PLACE_STONE }, { 0x07ECCC35, PLACE_STONE }, { 0x099BF148, PLACE_STONE },
    { 0x0AF1CCFF, PLACE_JUNGLE }, { 0x0EF63551, PLACE_JUNGLE }, { 0x3292B6C9, PLACE_JUNGLE },
    { 0x38C7AE7D, PLACE_STONE }, { 0x4A3E4058, PLACE_NONE }, { 0x619E1126, PLACE_STONE },
    { 0x69F0CDE2, PLACE_JUNGLE }, { 0x70EBFCA3, PLACE_STONE }, { 0x7A9B3870, PLACE_JUNGLE },
    { 0x93F89D45, PLACE_OPEN }, { 0xA85A2793, PLACE_JUNGLE }, { 0xABD7CCD8, PLACE_STONE },
    { 0xB8D5CE86, PLACE_STONE }, { 0xDEDA69BC, PLACE_JUNGLE }, { 0xEE8F6900, PLACE_JUNGLE },
    { 0xF0F99C58, PLACE_JUNGLE },
    /* Native Territory */
    { 0x02C7B675, PLACE_STONE }, { 0x05AA726C, PLACE_OPEN }, { 0x0C1C3E47, PLACE_OPEN },
    { 0x1CB1432D, PLACE_STONE }, { 0x239A2165, PLACE_OPEN }, { 0x3A811024, PLACE_CAVE },
    { 0x72AD42FA, PLACE_OPEN }, { 0xBA9370DF, PLACE_OPEN }, { 0xCD944049, PLACE_JUNGLE },
    { 0xDE524DA6, PLACE_CAVE }, { 0xE6B9138A, PLACE_OPEN }, { 0xECC9D759, PLACE_STONE },
    { 0xF3B4DC8E, PLACE_STONE },
    /* Lost Caverns */
    { 0x0305DC42, PLACE_STONE }, { 0x0DDE5470, PLACE_CAVE }, { 0x4B08BBEB, PLACE_STONE },
    { 0x907C492B, PLACE_VALLEY }, { 0x9A0C8DF8, PLACE_CAVE }, { 0x9D6149E1, PLACE_CAVE },
    { 0xEA667977, PLACE_CAVE },
    /* Snowy Mountains */
    { 0x08E3C641, PLACE_VALLEY }, { 0x1553BBE1, PLACE_CAVE }, { 0x1B11EC74, PLACE_STONE },
    { 0x1B8833D3, PLACE_VALLEY }, { 0x1F237F32, PLACE_STONE }, { 0x3E7EE822, PLACE_CAVE },
    { 0x5511C46C, PLACE_STONE }, { 0x62548B77, PLACE_VALLEY }, { 0x6F498BBD, PLACE_VALLEY },
    { 0x7652BAFC, PLACE_CAVE }, { 0x8147EA91, PLACE_VALLEY }, { 0x8B372E42, PLACE_CAVE },
    { 0xE8362F5F, PLACE_VALLEY },
    /* The native games, the end, the teleport room */
    { 0x0A1F2526, PLACE_OPEN }, { 0x0D72E13F, PLACE_OPEN }, { 0x7A75D1A9, PLACE_OPEN },
    { 0x9316749C, PLACE_OPEN }, { 0xE411440A, PLACE_OPEN }, { 0x99885996, PLACE_STONE },
    { 0xCFD2FE10, PLACE_STONE }, { 0xE97CB47C, PLACE_STONE },
};

static volatile int strength = 1;
static volatile Place place = PLACE_NONE;

static Side sides[2];
static float waiting[LONGEST_WAIT];
static int wait_at;
static Sound now;               /* moves towards the place's sound, so that no change clicks */

void sound_reverb_strength(int value)
{
    strength = value < 0 ? 0 : value > 2 ? 2 : value;
}

static Place place_of(uint32_t level)
{
    for (size_t i = 0; i < sizeof levels / sizeof levels[0]; i++)
        if (levels[i].level == level)
            return levels[i].place;
    return level ? PLACE_OPEN : PLACE_NONE;
}

void sound_reverb_level(uint32_t level)
{
    place = place_of(level);
}

static float side(Side *s, float in, int longer, float ring, float dull)
{
    float out = 0.0f;

    for (int i = 0; i < COMBS; i++) {
        float *line = s->comb[i];
        const int length = comb_length[i] + longer;
        const float back = line[s->comb_at[i]];

        s->kept[i] = back * (1.0f - dull) + s->kept[i] * dull;
        line[s->comb_at[i]] = in + s->kept[i] * ring;
        s->comb_at[i] = (s->comb_at[i] + 1) % length;
        out += back;
    }
    for (int i = 0; i < ALLPASSES; i++) {
        float *line = s->allpass[i];
        const int length = allpass_length[i] + longer;
        const float back = line[s->allpass_at[i]];

        line[s->allpass_at[i]] = out + back * 0.5f;
        out = back - out;
        s->allpass_at[i] = (s->allpass_at[i] + 1) % length;
    }
    return out;
}

void sound_reverb(float send, float *left, float *right)
{
    static const float follow = 0.0005f, input = 0.015f;
    const Sound *target = &sounds[strength ? place : PLACE_NONE];
    const float louder = strength == 2 ? 1.6f : 1.0f;
    int wait;

    now.ring += (target->ring - now.ring) * follow;
    now.dull += (target->dull - now.dull) * follow;
    now.loud += (target->loud * louder - now.loud) * follow;
    now.wait_ms += (target->wait_ms - now.wait_ms) * follow;
    if (now.loud < 1e-4f && target->loud == 0.0f) {
        *left = *right = 0.0f;
        return;
    }
    waiting[wait_at] = send;
    wait = (int)(now.wait_ms * 48.0f);
    wait = wait >= LONGEST_WAIT ? LONGEST_WAIT - 1 : wait;
    send = waiting[(wait_at - wait + LONGEST_WAIT) % LONGEST_WAIT];
    wait_at = (wait_at + 1) % LONGEST_WAIT;
    *left = side(&sides[0], send * input, 0, now.ring, now.dull) * now.loud;
    *right = side(&sides[1], send * input, SPREAD, now.ring, now.dull) * now.loud;
}
