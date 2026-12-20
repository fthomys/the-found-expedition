#ifndef FOUND_EXPEDITION_LIBRARY_HOST_H
#define FOUND_EXPEDITION_LIBRARY_HOST_H

#include <stdint.h>

#if defined(_WIN32)
#define LIBRARY_SUFFIX ".dll"
#elif defined(__APPLE__)
#define LIBRARY_SUFFIX ".dylib"
#else
#define LIBRARY_SUFFIX ".so"
#endif

/* The program ends with this when the library has to be made again. The launcher does so. */
#define EXIT_LIBRARY 3

/* The program's side of game_library.h. Both return 0 and say why when it fails. */
int library_load(const char *path);
/* Once the guest's memory is mapped: hands over our functions and sets the hooks. */
int library_start(void);

/* Loads a library of a few lines and runs it, for tools/translator.py: does what the
 * compiler in a package makes fit this program? The exit code of the process. */
int library_test(const char *path);

/* The game's entry point; returns when the game does. */
void library_run(void);
/* The game's own code of a function that one of our hooks replaces. */
void library_original(uint32_t address);

#endif
