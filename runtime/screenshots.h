#ifndef FOUND_EXPEDITION_SCREENSHOTS_H
#define FOUND_EXPEDITION_SCREENSHOTS_H

/* Writes what the window shows to DIR/shot-0001.bmp and so on, once a second.
 * Unlike the GPU's own dumps this includes films, which are a video overlay. */
void screenshots_start(const char *dir);

#endif
