#ifndef FOUND_EXPEDITION_BUTTON_ART_H
#define FOUND_EXPEDITION_BUTTON_ART_H

/* The buttons a newer controller has where the Xbox of 2001 had black, white, L
 * and R. Each is made from a button of the player's disc with the same shape:
 * its letters go, ours come in the same style. Nothing of them is in the program. */

#include <stdint.h>

enum { BUTTON_ART_SIZE = 32 };
typedef enum { BUTTON_ART_LB, BUTTON_ART_RB, BUTTON_ART_LT, BUTTON_ART_RT, BUTTON_ART_COUNT } ButtonArt;

/* The disc's picture each is made from: shoulders from the PlayStation 2's, the
 * triggers from the Xbox's own L and R. */
static const char *const button_art_base[BUTTON_ART_COUNT] = {
    "button_ps2_l1", "button_ps2_r1", "button_xbx_l", "button_xbx_r"
};

/* 0xAARRGGBB, BUTTON_ART_SIZE square, rows from the top, the same for `base`.
 * 0 when `base` has no letters where they were expected. */
int button_art_make(uint32_t *pixels, ButtonArt which, const uint32_t *base);

#endif
