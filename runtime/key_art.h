#ifndef FOUND_EXPEDITION_KEY_ART_H
#define FOUND_EXPEDITION_KEY_ART_H

/* Keys and the mouse as pictures for the hints. They are made of the dark marble of a button on the player's
 * disc, so the program holds nothing of the game's pictures. */

#include <stdint.h>

#include "touch_icons.h"

enum { KEY_ART_SIZE = 128, KEY_ART_BASE_SIZE = 32 };
#define KEY_ART_BASE "button_xbx_black"

/* 0xAARRGGBB, KEY_ART_SIZE square, rows from the top; `base` is KEY_ART_BASE_SIZE square. One key of keys.h in the
 * middle; 0 when there is no short text for it. */
int key_art_make(uint32_t *pixels, int code, int language, const uint32_t *base);
/* A key with this on it, in the letters A to Z, 0 to 9. */
void key_art_word(uint32_t *pixels, const char *word, const uint32_t *base);
/* The same as a round button with one sign, + and - among them. */
void key_art_round(uint32_t *pixels, char sign, const uint32_t *base);
/* Up to four keys as they lie on the keyboard: above, left, below, right, 0 where there is none. */
int key_art_cross(uint32_t *pixels, const int codes[4], int language, const uint32_t *base);

/* The buttons on a touch screen, `size` square, and the ring a stick moves in. ICONS is one without a sign. */
#define ICON_ID(name, ...) ICON_##name,
typedef enum { TOUCH_ICONS(ICON_ID) ICONS } TouchIcon;
#undef ICON_ID
void key_art_touch(uint32_t *pixels, int size, TouchIcon icon, const uint32_t *base);
void key_art_ring(uint32_t *pixels, int size);

#endif
