#ifndef FOUND_EXPEDITION_SOUND_REVERB_H
#define FOUND_EXPEDITION_SOUND_REVERB_H

#include <stdint.h>

/* A reverb in the shape of the place for the game's positioned sound effects. The
 * game sets none on the sound chip and sends nothing to it. Plain C without the
 * system, like sound_mix.c. */

typedef enum { PLACE_NONE, PLACE_OPEN, PLACE_JUNGLE, PLACE_STONE, PLACE_CAVE, PLACE_VALLEY, PLACES } Place;

/* 0 off, 1 as the place sounds, 2 stronger. Any thread. */
void sound_reverb_strength(int strength);
/* The level that runs now, by the hash of its name; 0 for none. Any thread. */
void sound_reverb_level(uint32_t level);
Place sound_reverb_place(uint32_t level);

/* One sample of the send in, what comes back for the left and right side. On
 * the sound thread. */
void sound_reverb(float send, float *left, float *right);

#endif
