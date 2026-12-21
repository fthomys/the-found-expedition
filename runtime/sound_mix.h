#ifndef FOUND_EXPEDITION_SOUND_MIX_H
#define FOUND_EXPEDITION_SOUND_MIX_H

#include <stdint.h>

/* Mixes DirectSound's 32 bins (docs/game-notes.md#sound) to the player's speakers. Uses nothing
 * of the system, so that every sound device can take it. */

/* Surround is in SDL's order: front left, front right, centre, low frequencies, back left, back
 * right. Pro Logic II is surround folded into two channels, mono plays on two. */
typedef enum { LAYOUT_STEREO, LAYOUT_SURROUND, LAYOUT_PRO_LOGIC, LAYOUT_MONO } SoundLayout;

enum { SOUND_PERIOD = 256 };

/* The toolkit calls this for every 32-sample frame of its period, part 0 to
 * 7, on its sound thread, and hands the stereo it fills in to the device. */
void sound_mix_frame(const float bins[32][32], int part, int16_t stereo[32][2]);

/* For the next period: call it on the sound thread between two of them. */
void sound_mix_use(SoundLayout layout);
SoundLayout sound_mix_layout(void);
int sound_mix_channels(SoundLayout layout);

/* The last whole period in the channels of the layout, before any muting. */
const int16_t *sound_mix_period(void);

#endif
