#ifndef FOUND_EXPEDITION_SOUND_MIX_H
#define FOUND_EXPEDITION_SOUND_MIX_H

#include <stdint.h>

/* The sound chip's last stage: DirectSound's 32 mix bins
 * (docs/game-notes.md#sound) become the player's speakers. Plain C without the
 * system, so that every sound device can use it.
 *
 * The toolkit calls this for every 32-sample frame of its 256-sample period,
 * part 0 to 7, from its sound thread. */
void sound_mix_frame(const float bins[32][32], int part, int16_t stereo[32][2]);

#endif
