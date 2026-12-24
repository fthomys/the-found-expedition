#ifndef FOUND_EXPEDITION_PAD_BUTTONS_H
#define FOUND_EXPEDITION_PAD_BUTTONS_H

/* Which button of a controller does what in a level, kept in settings.ini as pad-<name>. In menus every button
 * stays what it is. The page "Map" of the game's own options comes behind this. */

#include <stdbool.h>
#include <stdint.h>

#include <SDL3/SDL_events.h>

#include "button_pictures.h"
#include "keys.h"

/* By their place, in the order of the bits the game has for them; the paddles, which it does not know, last. */
typedef enum {
    PAD_RIGHT_SHOULDER, PAD_LEFT_SHOULDER, PAD_LEFT_TRIGGER, PAD_RIGHT_TRIGGER, PAD_NORTH, PAD_EAST, PAD_SOUTH, PAD_WEST,
    PAD_BACK, PAD_LEFT_STICK, PAD_RIGHT_STICK, PAD_START, PAD_UP, PAD_RIGHT, PAD_DOWN, PAD_LEFT,
    PAD_PADDLE_1, PAD_PADDLE_2, PAD_PADDLE_3, PAD_PADDLE_4, PAD_BUTTONS
} PadButton;

/* X(act of keys.h, name in settings.ini, the button the game asks for) */
#define PAD_ACTS(X) \
    X(JUMP, "jump", PAD_SOUTH) \
    X(STRIKE, "strike", PAD_WEST) \
    X(RUN, "run", PAD_EAST) \
    X(CROUCH, "crouch", PAD_NORTH) \
    X(SNEAK, "sneak", PAD_LEFT_SHOULDER) \
    X(LOOK, "look", PAD_RIGHT_SHOULDER) \
    X(TURN_LEFT, "turn-left", PAD_LEFT_TRIGGER) \
    X(TURN_RIGHT, "turn-right", PAD_RIGHT_TRIGGER) \
    X(ITEM_UP, "item-up", PAD_UP) \
    X(ITEM_RIGHT, "item-right", PAD_RIGHT) \
    X(ITEM_DOWN, "item-down", PAD_DOWN) \
    X(ITEM_LEFT, "item-left", PAD_LEFT)

#define PAD_ID(act, text, button) PAD_FOR_##act,
typedef enum { PAD_ACTS(PAD_ID) PAD_ACT_COUNT } PadAct;
#undef PAD_ID

KeyAct pad_act_key(PadAct act);
/* The button the game asks for, and the one the player presses for it. */
PadButton pad_asked(PadAct act);
PadButton pad_pressed(PadAct act);
/* Gives an act another button. The act that had it gets the one that becomes free. */
void pad_change(PadAct act, PadButton button);
void pad_reset(void);
bool pad_as_made(void);

/* What the game shall see of the buttons that are down. Bits from PAD_PADDLE_1 on are the paddles. */
uint32_t pad_translate(uint32_t down);

/* On a Switch controller A lies to the right and chooses, and B below it leads back. For menus: changes the two. */
uint32_t pad_swap_confirm(uint32_t down);

/* The one an event presses, PAD_BUTTONS for none and for Start, which always pauses. */
PadButton pad_pressed_by(const SDL_Event *event);
/* As it is called on such a controller, in UTF-8. */
const char *pad_name(PadButton button, ButtonStyle style, int language);

#endif
