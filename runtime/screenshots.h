#ifndef FOUND_EXPEDITION_SCREENSHOTS_H
#define FOUND_EXPEDITION_SCREENSHOTS_H

/* Saves the game's picture to `dir` once a second, through `request` or, when
 * that is NULL, from the toolkit's window. */
void screenshots_start(const char *dir, void (*request)(const char *path));

#endif
