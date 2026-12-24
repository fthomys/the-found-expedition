#ifndef FOUND_EXPEDITION_BOARDS_H
#define FOUND_EXPEDITION_BOARDS_H

#include <stdbool.h>

#include "ui.h"

/* The pages in the grove: planks on ropes under a board with the page's name, and arrow signs on the post
 * beside them. A page is told anew in each frame, from the top on, as the entries of ui.h are; what became of
 * it since the last frame moves there: another value turns its plank over, another page all of them. */
void boards_begin(const char *title);
/* A setting: 1 for the next value, -1 for the one before. With the mouse on the value's halves, with the
 * keyboard by Left, Right and Enter. `at` of `steps` shows as dots below the value. */
int boards_option(const char *caption, const char *value, int at, int steps, bool *pointed);
/* What the player does and the two keys for it, each on a small plank, or one when the first is NULL. Returns the one to be changed, 0 or 1, else -1.
 * The one that waits for a new key says so. */
int boards_keys(const char *caption, const char *const keys[2], int waits, bool *pointed);
/* An entry with the tool that hangs beside it, and in `ink` what there is to say about it. */
bool boards_link(BoardPart tool, const char *label, const char *note, UiInk ink);
/* What a page is for. */
bool boards_action(const char *label);
/* Boards side by side to be written on: any number of boards_say() between these two. */
void boards_text(void);
void boards_say(UiFont font, UiInk ink, const char *text);
void boards_text_end(void);
/* One of the four photos on the line, and what is written below it. */
bool boards_photo(int number, float developed, bool can_choose, const char *label, const char *line, const char *second);
/* A small board at the end. */
void boards_hint(const char *text);
/* An arrow on the post, from the top on, and the one at its foot that leads away. Page Up, Page Down and the
 * shoulders of a controller lead to the arrow above and below the one that is shown. */
bool boards_sign(const char *label, bool shown);
bool boards_back(const char *label);
void boards_end(void);

/* In place of all these: the boards are pulled up and away. */
void boards_leave(void);

#endif
