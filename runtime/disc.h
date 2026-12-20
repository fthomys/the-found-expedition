#ifndef FOUND_EXPEDITION_DISC_H
#define FOUND_EXPEDITION_DISC_H

#include <stddef.h>

#include "game_library.h"

/* Runs at the start of a game function, or in its place. tools/arrange_code.py reads
 * these lines too: one hook a line, with all eight digits of the address. */
typedef struct DiscHook {
    uint32_t address;
    int replaces;
    GuestFunction function;
} DiscHook;
#define HOOK_ENTER(address, function) { address, 0, function }
#define HOOK_REPLACE(address, function) { address, 1, function }

/* What differs from disc to disc; each is in its manual_<version>.c. */
typedef struct Disc {
    const char *name, *title, *xbe_sha256;
    int refresh;
    int german;
    /* The folder and the name XAPI gives its saved game, and the version text in it. */
    const char *save_folder, *save_name, *save_version;
    const DiscHook *hooks;
    size_t hook_count;
} Disc;

extern const Disc disc_germany, disc_europe, disc_usa;
extern const Disc *const discs[3];

/* The one that is played. Set once, before the game starts. */
extern const Disc *disc;

const Disc *disc_by_sha256(const char *digest);

#endif
