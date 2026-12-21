#ifndef FOUND_EXPEDITION_GAME_TEXT_H
#define FOUND_EXPEDITION_GAME_TEXT_H

#include <stddef.h>
#include <stdint.h>

/* Lines on the game's screens, written by its own font code in the light colour of
 * its title screen over a dark edge. */

typedef struct {
    uint32_t draw, set_size, rebind, measure;   /* the font's functions */
    uint32_t screen;            /* holds the graphics object, which knows the screen's size */
    uint32_t fonts, font_take;  /* the fonts manager and its function that hands out a font */
} TextAddresses;

typedef enum { TEXT_LEFT = 0, TEXT_CENTRE = 2 } TextAcross;
typedef enum { TEXT_TOP = 0, TEXT_BOTTOM = 1 } TextDown;

/* The title screen has taken the menu font from the manager. Taking it earlier
 * trips one of the game's threads, see docs/game-notes/graphics.md. */
void game_text_title_font(const TextAddresses *game, uint32_t font);
/* The menu font, 0 until the title screen came. */
uint32_t game_text_font(void);

/* Room in guest memory for `length` characters and the end. */
uint32_t game_text_room(size_t length);
/* UTF-8 as the letters the game's font has, Latin-1, with ? for the rest. */
void game_text_letters(char *letters, size_t size, const char *text);
/* Into room from game_text_room(), cut to `length`. */
void game_text_set(uint32_t room, size_t length, const char *text);

/* Between these the font may be changed; the end gives it back to the game's
 * writing as it was, with the registers of the hooked function. */
typedef struct {
    uint8_t size[12], color[16];
    uint32_t eax, ecx, edx;
} TextSaved;
void game_text_begin(uint32_t font, TextSaved *saved);
void game_text_end(uint32_t font, const TextSaved *saved);

/* x and y from 0 to 1 across the 640 columns and the 448 lines from line 16.
 * Returns the line's height, from 0 to 1 of the screen. */
float game_text_line(const TextAddresses *game, uint32_t font, uint32_t context, uint32_t text,
                     float size, float x, float y, TextAcross across, TextDown down);

#endif
