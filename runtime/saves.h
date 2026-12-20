#ifndef FOUND_EXPEDITION_SAVES_H
#define FOUND_EXPEDITION_SAVES_H

#include <stdbool.h>
#include <stdint.h>

/* The player's saved games: a file for each place of the game's save page in the folder
 * "Saved games", and what was replaced in its folder "Backups". The game still reads and
 * writes the save.dat of the Xbox, which is made from these files before it starts. */
#define SAVE_PLACES 4

typedef struct {
    /* The file it is in, and which one of those in that file. */
    char path[1300];
    int index;
    uint32_t hours, minutes, seconds, percent;
    /* SDL_Time of when it was saved. */
    int64_t saved;
    /* Of the level it continues in; empty when no disc can tell. */
    char title[96];
} SavedGame;

/* The levels' titles are read from the disc in `game_dir`. The first time, the saves of
 * earlier builds are taken over; their files stay as they are. */
void saves_open(const char *user_dir, const char *game_dir);
const char *saves_folder(void);

/* In the disc's language; NULL for a level it does not know. */
const char *saves_level_title(uint32_t level);

/* False when the place, from 0 on, is empty. */
bool saves_at(int place, SavedGame *save);
/* The replaced ones, newest first. */
int saves_backups(SavedGame *list, int room);
/* Those in a file of ours, of an Xbox or of a PlayStation 2, which is only read.
 * -1 when the file cannot be read. */
int saves_in_file(const char *path, SavedGame *list, int room);
/* Puts one into a place. What is there goes to the backups. */
bool saves_put(const SavedGame *save, int place);

/* For the running game: its save.dat below `console_dir`, made before it starts and
 * looked at after each time it was written. */
void saves_to_console(const char *console_dir);
void saves_from_console(void);

#endif
