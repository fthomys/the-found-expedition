#ifndef FOUND_EXPEDITION_LAUNCHER_H
#define FOUND_EXPEDITION_LAUNCHER_H

/* Takes a disc, has it prepared and starts the game. `home` holds the prepared discs, `user` the
 * settings and saved games. Returns the exit code of the program. */
int launcher_run(const char *home, const char *user);

/* The same two steps without a window, for RecompLauncher and others that start games.
 * `image` is a disc image or an unpacked disc, or empty for the disc that is there. Prints
 * "progress 0.4 Text" lines, and the reason last when it fails. */
int launcher_prepare(const char *home, const char *user, const char *image);
/* `more` goes to the game as it is. Returns the game's exit code, or EXIT_NO_DISC. */
#define EXIT_NO_DISC 4
int launcher_play(const char *home, const char *user, const char *const *more, int count);

#endif
