#ifndef FOUND_EXPEDITION_DISC_H
#define FOUND_EXPEDITION_DISC_H

#include <stddef.h>

#include "game_library.h"

/* Runs at the start of a game function, or in its place. recomp arrange reads
 * these lines too: one hook a line, with all eight digits of the address. */
typedef struct DiscHook {
    uint32_t address;
    int replaces;
    GuestFunction function;
} DiscHook;
#define HOOK_ENTER(address, function) { address, 0, function }
#define HOOK_REPLACE(address, function) { address, 1, function }

/* Of the disc's texts, and so of what we add to them. */
enum { ENGLISH, GERMAN, FRENCH, LANGUAGES };

/* What differs from disc to disc; each is in its manual_<version>.c. */
typedef struct Disc {
    /* The second hash is that of a copy somebody changed, empty where none is known. */
    const char *name, *title, *xbe_sha256, *also_sha256;
    int refresh;
    int language;
    /* The folder and the name XAPI gives its saved game, and the version text in it. */
    const char *save_folder, *save_name, *save_version;
    const DiscHook *hooks;
    size_t hook_count;
} Disc;

extern const Disc disc_germany, disc_europe, disc_usa, disc_france;
/* The setting `disc` counts in this order: a new one goes to the end. */
enum { DISCS = 4 };
extern const Disc *const discs[DISCS];

/* The one that is played. Set once, before the game starts. */
extern const Disc *disc;

/* The hash is that of xbe_known_hash(). */
const Disc *disc_by_sha256(const char *digest);

#endif
