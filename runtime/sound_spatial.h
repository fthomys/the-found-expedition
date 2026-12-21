#ifndef FOUND_EXPEDITION_SOUND_SPATIAL_H
#define FOUND_EXPEDITION_SOUND_SPATIAL_H

#include <stdint.h>

/* Dolby Atmos for Headphones, Windows Sonic and the like: the six channels of surround become six
 * objects around the listener. spatial_open() fails without spatial sound and on other systems. */
int spatial_open(void);
void spatial_close(void);
/* 0 once the player switched spatial sound off or the device went away. */
int spatial_alive(void);

/* Interleaved surround in SDL's order, from the sound thread. */
void spatial_put(const int16_t *samples, int frames);
int spatial_queued(void);
void spatial_clear(void);

#endif
