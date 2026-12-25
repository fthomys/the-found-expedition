#ifndef FOUND_EXPEDITION_TOUCH_H
#define FOUND_EXPEDITION_TOUCH_H

/* Playing with the fingers (docs/android.md). The left thumb has a stick wherever it lands, the right one turns the
 * camera by swiping and has buttons for the game's own actions, which change with what Harry does. No mouse and no
 * controller is imitated: controls.c takes what the fingers want beside the keys. */

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "keys.h"

typedef enum {
    TOUCH_NOWHERE,              /* films, dialogs, loading: a tap goes on */
    TOUCH_IN_MENU,              /* a tap chooses what it is on */
    TOUCH_WALKS, TOUCH_LOOKS, TOUCH_SLINGS, TOUCH_THROWS, TOUCH_ON_VINE, TOUCH_ON_RAFT, TOUCH_ON_ICE,
    TOUCH_PLAYS_ATARI,
    TOUCH_PLACES
} TouchPlace;

/* What Harry has or has learned; the button of anything else is not there. */
enum { TOUCH_CAN_RUN = 1, TOUCH_CAN_CHANGE_ITEM = 2, TOUCH_CAN_THROW = 4 /* what is in his hand */,
       TOUCH_CAN_LET_GO = 8 /* he has drawn back far enough */ };

typedef struct {
    bool acts[KEYS];            /* of keys.h, held in this frame */
    float left_x, left_y, right_x, right_y;     /* -1 to 1, y upwards, as the console's sticks */
    float turn_x, turn_y;       /* how far the camera was swiped, in counts of a mouse */
    bool back, skip;            /* pause or one page back; the rest of a film */
    bool pause, again;          /* of an Atari game; `again` is the reset switch */
    int item;                   /* one of Harry's four things, above, right, below, left; else -1 */
} TouchInput;

/* Takes a finger's event of the game's window. True when it was one. `area` is where the game's picture is. */
bool touch_event(const SDL_Event *event, SDL_Window *window);
/* The same for a finger at x, y, from 0 to 1, on a window of `wide` by `high` points. True when it is on a page, where
 * what it touches is chosen, and letting go takes it. */
bool touch_finger(Uint32 type, SDL_FingerID id, float x, float y, float wide, float high);
/* The game's thread, once a frame: where Harry is, and what the fingers did since the last time. */
void touch_take(TouchPlace place, unsigned can, TouchInput *input);
/* All fingers off, as when the app goes to the background. */
void touch_release(void);

/* Makes the buttons' pictures of a button of the disc; on the renderer's texture thread. */
void touch_make_pictures(const uint32_t *base);
/* Draws the buttons over the finished picture on the screen. The window's thread. */
void touch_draw(SDL_GPUDevice *device, SDL_GPUCommandBuffer *commands, SDL_GPUTexture *screen, SDL_Window *window);

#endif
