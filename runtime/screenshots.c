#include "screenshots.h"

#include <stdio.h>

#include "video/video_player.h"

#ifdef _WIN32

#include <windows.h>

static DWORD WINAPI shot_loop(void *dir)
{
    char path[1200];

    for (int number = 1;;) {
        Sleep(1000);
        snprintf(path, sizeof path, "%s/shot-%04d.bmp", (const char *)dir, number);
        if (xbox_FramebufferDumpBmp(path) == 0)
            number++;
    }
}

void screenshots_start(const char *dir)
{
    HANDLE thread = CreateThread(NULL, 0, shot_loop, (void *)dir, 0, NULL);
    if (thread)
        CloseHandle(thread);
}

#else

void screenshots_start(const char *dir)
{
    (void)dir;
    fprintf(stderr, "--shots works on Windows only\n");
}

#endif
