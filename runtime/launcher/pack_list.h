#ifndef FOUND_EXPEDITION_PACK_LIST_H
#define FOUND_EXPEDITION_PACK_LIST_H

#include <stdbool.h>

#include <SDL3/SDL_stdinc.h>

/* The texture packs, with what the pages about them show. A thread counts and deletes. */

typedef struct {
    char name[128];             /* of the folder */
    bool counted;
    int pictures;
    Sint64 bytes;
    int model;                  /* of the remaster that made it, -1 for any other */
    int missing, older;         /* textures of the disc it lacks, or has from an older method */
} PackEntry;

/* Looks for the packs and begins to count. Without a disc `game_dir` is NULL. */
void pack_list_open(const char *user_dir, const char *game_dir);
int pack_list_count(void);
/* False when there is no such pack. */
bool pack_list_get(int number, PackEntry *entry);

/* Deletes the pack for good. Then pack_list_deleting() is true until it ends, and
 * pack_list_open() shows what is left. */
void pack_list_delete(int number);
bool pack_list_deleting(void);
/* Whether everything of the last one is gone. */
bool pack_list_deleted(void);

void pack_list_close(void);

#endif
