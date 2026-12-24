#ifndef FOUND_EXPEDITION_SYSTEM_TOOLS_H
#define FOUND_EXPEDITION_SYSTEM_TOOLS_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL3/SDL.h>

/* Programs every system has, for what this one does not do itself. */

/* Without a console window. Elsewhere than on Windows nobody can wait for one that runs alone. */
SDL_Process *tool_launch(const char *const *arguments, bool alone);
/* Until it ends or `cancelled` is set, which stops it. False when it did not start or was
 * stopped; whether it did its work shows in what it made. */
bool tool_run(const char *const *arguments, SDL_AtomicInt *cancelled);

typedef enum { FETCHED, FETCH_NOT_STARTED, FETCH_FAILED } Fetched;
/* A file from the net with curl, or on Android with its own classes, so the program needs no encryption of its own.
 * `why` gets what they said. `accept` may be NULL. */
Fetched tool_fetch(const char *from, const char *to, const char *accept, SDL_AtomicInt *cancelled, char *why,
                   size_t room);

bool file_has_sha256(const char *path, const char *sha256);
/* Files and folders. A link goes as the link it is, so nothing behind it is touched. */
void remove_tree(const char *path);
/* In bytes, -1 when unknown. */
Sint64 free_space(const char *folder);

#endif
