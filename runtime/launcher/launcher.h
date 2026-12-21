#ifndef FOUND_EXPEDITION_LAUNCHER_H
#define FOUND_EXPEDITION_LAUNCHER_H

/* Takes a disc, has it prepared and starts the game. `home` holds the prepared discs, `user` the
 * settings and saved games. Returns the exit code of the program. */
int launcher_run(const char *home, const char *user);

#endif
