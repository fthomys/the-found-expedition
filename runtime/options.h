#ifndef FOUND_EXPEDITION_OPTIONS_H
#define FOUND_EXPEDITION_OPTIONS_H

typedef struct {
    char game_dir[1024];
    char user_dir[1024];
    int window_size;
    int render_scale;
    int anti_aliasing;
    int anisotropy;
    char gpu[16];
    int software;
    char shots_dir[1024];
    int headless;
    int mute;
    int dump_threads;
} Options;

/* Returns -1 to go on, or the exit code of the process. */
int options_parse(Options *o, int argc, char **argv);
/* Sets up the toolkit's own renderer and window. Call before the game starts. */
void options_use_software(const Options *o);

#endif
