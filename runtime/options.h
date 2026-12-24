#ifndef FOUND_EXPEDITION_OPTIONS_H
#define FOUND_EXPEDITION_OPTIONS_H

enum { PASSED_ON = 64 };

typedef struct {
    /* Without the launcher's window: get a disc image or an unpacked disc ready, or play
     * the one that is. */
    int prepare, play;
    char game_dir[1024];        /* empty: open the launcher */
    char library[1024];
    char test_library[1024];
    char home_dir[1024];
    char user_dir[1024];
    char gpu[16];
    int software;
    char shots_dir[1024];
    int headless;
    int wait;           /* for a line on the input before the window opens and the game begins */
    int mute;
    int dump_threads;
    /* What --play hands on to the game. */
    const char *passed_on[PASSED_ON];
    int passed_on_count;
} Options;

/* Settings named on the command line count for this run.
 * Returns -1 to go on, or the exit code of the process. */
int options_parse(Options *o, int argc, char **argv);
/* What depends on the disc, once it is known. */
void options_use_disc(Options *o);
/* Sets up the toolkit's own renderer and window. Call before the game starts. */
void options_use_software(void);

#endif
