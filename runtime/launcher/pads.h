#ifndef FOUND_EXPEDITION_PADS_H
#define FOUND_EXPEDITION_PADS_H

#include <stdbool.h>

#include <SDL3/SDL.h>

#include "../button_pictures.h"

/* Every controller that is connected drives the launcher: the directions and the left stick go from entry to entry,
 * the lower face button chooses, the right one leads back (A and B on a Switch controller), the shoulders turn to the sign above or below, Start plays. */

/* Opens them, or lets go of them while the game has them. As often as wanted. */
void pads_follow(bool wanted);
void pads_event(const SDL_Event *event);
/* Goes on in a direction that is held. True while one is. */
bool pads_repeat(void);

/* The style of the controller that was used last, or of any that is there. False when there is none. */
bool pads_style(ButtonStyle *style);

/* For test scripts: from now on only controllers that pads_make() made count, not the ones of who is at the
 * computer. `kind` is xbox, playstation or nintendo, `button` SDL's name of one. */
void pads_only_made(void);
void pads_make(const char *kind);
void pads_push(const char *button);
void pads_tilt(float x, float y);

#endif
