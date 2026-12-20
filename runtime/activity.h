#ifndef FOUND_EXPEDITION_ACTIVITY_H
#define FOUND_EXPEDITION_ACTIVITY_H

#include <stdint.h>

/* What the player's Discord profile shows of the game: the level and how much is done. */

typedef struct {
    uint32_t level;             /* holds the object of the running level */
    uint32_t progress;          /* holds the object that counts what is done */
    uint32_t percent;           /* its function for that, 0 to 1 */
} ActivityAddresses;

/* Once a frame on the game's own thread; looks only every few seconds. */
void activity_frame(const ActivityAddresses *game);

#endif
