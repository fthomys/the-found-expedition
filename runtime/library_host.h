#ifndef FOUND_EXPEDITION_LIBRARY_HOST_H
#define FOUND_EXPEDITION_LIBRARY_HOST_H

#include <stdint.h>

/* The program's side of game_library.h. Both return 0 and say why when it fails. */
int library_load(const char *path);
/* Once the guest's memory is mapped: hands over our functions and sets the hooks. */
int library_start(void);

/* The game's entry point; returns when the game does. */
void library_run(void);
/* The game's own code of a function that one of our hooks replaces. */
void library_original(uint32_t address);

#endif
