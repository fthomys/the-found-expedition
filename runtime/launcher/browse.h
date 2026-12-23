#ifndef FOUND_EXPEDITION_BROWSE_H
#define FOUND_EXPEDITION_BROWSE_H

#include <stdbool.h>

#include <SDL3/SDL.h>

/* The folders of this computer, for choosing a file with a controller. A thread reads them, because a disk may be
 * asleep or far away: until it is through, what was read before stays. */

typedef enum { BROWSE_DISCS, BROWSE_SAVES } BrowseKind;

/* Where one can begin: the player's own folders, then drives. */
typedef enum { BROWSE_DOWNLOADS, BROWSE_DESKTOP, BROWSE_DOCUMENTS, BROWSE_HOME, BROWSE_DRIVE, BROWSE_COMPUTER } BrowseStart;
typedef struct {
    BrowseStart start;
    char path[1024];
    char name[64];              /* of a drive */
} BrowsePlace;

typedef struct {
    char name[256];
    bool folder;
    Sint64 size;
    SDL_Time changed;
} BrowseEntry;

/* Goes to the folder in which something of this kind was looked for last. */
void browse_open(BrowseKind kind);
int browse_places(void);
const BrowsePlace *browse_place(int number);
/* The place that is open. */
int browse_at(void);
void browse_go(int place);
void browse_into(int entry);
/* False at the top of the place. */
bool browse_up(void);

/* True once when another folder was read. `left` is the entry it was reached from by going up, or -1. */
bool browse_arrived(int *left);
/* Whether reading takes so long that something should be said. */
bool browse_waits(void);
bool browse_failed(void);
/* What is in it, files first; -1 before the first one was read. */
int browse_count(void);
const BrowseEntry *browse_entry(int number);
/* The folder with a separator at its end, and its own name, which is empty at the top of a place. */
const char *browse_folder(void);
const char *browse_name(void);

/* For test scripts: from now on this folder is the only place. */
void browse_only(const char *path);

#endif
