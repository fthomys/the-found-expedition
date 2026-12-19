#include "screenshots.h"

#include <stdio.h>

#include <SDL3/SDL.h>

#include "video/video_player.h"

static const char *folder;
static void (*take)(const char *path);

static int SDLCALL shot_loop(void *unused)
{
    char path[1200];

    (void)unused;
    for (int number = 1;;) {
        SDL_Delay(1000);
        snprintf(path, sizeof path, "%s/shot-%04d.bmp", folder, number);
        if (take) {
            take(path);
            number++;
        }
#ifdef _WIN32
        else if (xbox_FramebufferDumpBmp(path) == 0) {
            number++;
        }
#endif
    }
}

void screenshots_start(const char *dir, void (*request)(const char *path))
{
    folder = dir;
    take = request;
    SDL_DetachThread(SDL_CreateThread(shot_loop, "screenshots", NULL));
}
