#ifndef FOUND_EXPEDITION_OPTIONS_H
#define FOUND_EXPEDITION_OPTIONS_H

typedef struct {
    char game_dir[1024];
    char user_dir[1024];
    char scale[4];
    char shots_dir[1024];
    int headless;
    int mute;
    int dump_threads;
    int language;
} Options;

/* Returns -1 to go on, or the exit code of the process. */
int options_parse(Options *o, int argc, char **argv);

#endif
