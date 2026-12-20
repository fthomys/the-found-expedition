#ifndef FOUND_EXPEDITION_CREDIT_H
#define FOUND_EXPEDITION_CREDIT_H

#include <stdint.h>

/* The project's name and the build line at the foot of the title screen and the
 * main menu, written by the game's own font code in its light title colour. */

typedef struct {
    uint32_t draw, set_size, rebind, measure;   /* the font's functions */
    uint32_t screen;            /* holds the graphics object, which knows the screen's size */
} CreditAddresses;

/* After the title screen has drawn itself into `context`. */
void credit_draw(const CreditAddresses *game, uint32_t title, uint32_t context);

#endif
