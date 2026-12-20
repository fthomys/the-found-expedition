#ifndef FOUND_EXPEDITION_MENU_H
#define FOUND_EXPEDITION_MENU_H

/* "The Found Expedition" in the main menu and the pause menu: pages in Harry's
 * notebook that change our settings, and a way out of the program. The game looks
 * up everything it shows there by name, and here it finds records of ours next to
 * its own. Nothing of it is on the disc or goes into a saved game. */

#include <stdint.h>

/* The parts of the two functions below that do the work for the game's own
 * values. */
typedef struct {
    uint32_t hash_name, read_value, write_value;
    uint32_t values;            /* what both get as their first argument */
    uint32_t ink, ink_alpha;    /* the menu's colours, and the alpha of its dark ink */
} MenuAddresses;

/* In place of the game's function that finds a record by type and name. */
void menu_find_record(void);
/* In place of the two that read and write a whole number by its name. Ours never
 * reach the game's list of values, which it saves. */
void menu_read_value(const MenuAddresses *game);
void menu_write_value(const MenuAddresses *game);
/* On entry of the function that makes a choice ready to be shown. */
void menu_choice_made(void);
/* On entry of the function that carries out what a menu item or an answer asks for. */
void menu_command(void);
/* Once a frame: the ink of every menu text, see menu.c. */
void menu_frame(const MenuAddresses *game);

#endif
