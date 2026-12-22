#ifndef FOUND_EXPEDITION_FRAME_PACE_H
#define FOUND_EXPEDITION_FRAME_PACE_H

#include <stdint.h>

/* The game at the rate `frame-rate` names in place of the disc's 50 or 60
 * (docs/game-notes/frame-time.md). */

typedef struct {
    uint32_t shortest_frame;    /* a float: no frame counts as shorter */
} FramePaceAddresses;

/* Once a frame on the game's thread. */
void frame_pace_frame(const FramePaceAddresses *game);

/* Before the game counts a frame it measured, on its thread. Its clock has whole
 * milliseconds; above the disc's rate ours to the nanosecond takes its place. */
void frame_pace_measured(const FramePaceAddresses *game);

/* After Direct3D filled in a D3DFIELD_STATUS. Only the film decoder asks for it: the count of
 * blanks in it is its clock, at the disc's rate whatever the game is paced at. */
void frame_pace_field_status(uint32_t status);

/* The frames a second the game is paced at now. Any thread. */
int frame_pace_rate(void);

#endif
