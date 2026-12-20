#include "log.h"

#include <stdarg.h>
#include <stdio.h>

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_time.h>

static char path[1200];
static FILE *file;

void log_open(const char *folder)
{
    char previous[1200];

    snprintf(path, sizeof path, "%s/the-found-expedition.log", folder);
    snprintf(previous, sizeof previous, "%s/the-found-expedition-previous.log", folder);
    SDL_RenamePath(path, previous);
    file = fopen(path, "w");
    if (!file)
        fprintf(stderr, "Cannot write %s\n", path);
}

const char *log_path(void)
{
    return path;
}

void log_line(const char *who, const char *format, ...)
{
    char text[4096];
    SDL_DateTime at = { 0 };
    SDL_Time now = 0;
    va_list arguments;

    va_start(arguments, format);
    vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    if (SDL_GetCurrentTime(&now))
        SDL_TimeToDateTime(now, &at, true);
    fprintf(stderr, "[%s] %s\n", who, text);
    if (!file)
        return;
    fprintf(file, "%02d:%02d:%02d.%03d [%s] %s\n", at.hour, at.minute, at.second, at.nanosecond / 1000000, who, text);
    /* The last line before a crash is the one that counts. */
    fflush(file);
}
