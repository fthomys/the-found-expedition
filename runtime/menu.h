#ifndef FOUND_EXPEDITION_MENU_H
#define FOUND_EXPEDITION_MENU_H

/* "The Found Expedition" in the main menu and the pause menu. The game looks up its menu records
 * by name and finds ours here next to its own. None of them goes into a saved game. */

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
/* The page that is open gives the buttons of a controller their actions, and shows one. */
int menu_shows_controller(void);
/* On entry of the function that makes a choice ready to be shown. */
void menu_choice_made(void);
/* On entry of the function that carries out what a menu item or an answer asks for. */
void menu_command(void);
/* Once a frame: the ink of every menu text, see menu.c. */
void menu_frame(const MenuAddresses *game);

#endif
