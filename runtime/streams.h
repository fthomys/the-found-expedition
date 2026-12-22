#ifndef FOUND_EXPEDITION_STREAMS_H
#define FOUND_EXPEDITION_STREAMS_H

#include <stdint.h>

/* The game has no lock for its music streams: on the console the scheduler's priority kept the
 * game's thread out while it worked on one. Here that thread could free the stream meanwhile. */
void streams_init(void);
/* The game's own function, while no other thread is in one of these. */
void streams_call(uint32_t address);

#define STREAM_HOOK(name, address) static void name(void) { streams_call(address); }

#endif
