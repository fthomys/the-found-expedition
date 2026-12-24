#include "system_tools.h"

#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/statvfs.h>
#endif

#include "../sha256.h"
#ifdef __ANDROID__
#include "../android.h"
#endif

SDL_Process *tool_launch(const char *const *arguments, bool alone)
{
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_Process *process;

    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
#ifdef _WIN32
    alone = true;
#endif
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, alone);
    process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    return process;
}

bool tool_run(const char *const *arguments, SDL_AtomicInt *cancelled)
{
    SDL_Process *process = tool_launch(arguments, false);

    if (!process)
        return false;
    while (!SDL_WaitProcess(process, false, NULL)) {
        if (SDL_GetAtomicInt(cancelled))
            SDL_KillProcess(process, true);
        SDL_Delay(30);
    }
    SDL_DestroyProcess(process);
    return !SDL_GetAtomicInt(cancelled);
}

#ifdef __ANDROID__
Fetched tool_fetch(const char *from, const char *to, const char *accept, SDL_AtomicInt *cancelled, char *why,
                   size_t room)
{
    SDL_RemovePath(to);
    return android_fetch(from, to, accept ? accept : "*/*", cancelled, why, room) ? FETCHED : FETCH_FAILED;
}
#else
/* curl tells what went wrong in a file, because on Windows a program in the background has
 * no exit code. */
Fetched tool_fetch(const char *from, const char *to, const char *accept, SDL_AtomicInt *cancelled, char *why,
                   size_t room)
{
    const char *curl = "curl";
    char header[96], said[1500], *text;
    SDL_PathInfo info;
    Fetched result = FETCHED;
#ifdef _WIN32
    char path[300];

    SDL_snprintf(path, sizeof path, "%s\\System32\\curl.exe", SDL_getenv("SystemRoot") ? SDL_getenv("SystemRoot") : "");
    if (SDL_GetPathInfo(path, NULL))
        curl = path;
#endif
    SDL_snprintf(header, sizeof header, "Accept: %s", accept ? accept : "*/*");
    SDL_snprintf(said, sizeof said, "%s.txt", to);
    SDL_RemovePath(to);
    if (!tool_run((const char *const[]){ curl, "-fsSL", "--connect-timeout", "15", "--speed-time", "30", "--speed-limit",
                                         "1", "-A", "the-found-expedition", "-H", header, "-o", to, "--stderr", said, from,
                                         NULL }, cancelled)) {
        SDL_strlcpy(why, SDL_GetError(), room);
        return FETCH_NOT_STARTED;
    }
    text = SDL_GetPathInfo(said, NULL) ? SDL_LoadFile(said, NULL) : NULL;
    SDL_RemovePath(said);
    if (text)
        text[strcspn(text, "\r\n")] = 0;
    if ((text && *text) || !SDL_GetPathInfo(to, &info) || !info.size) {
        SDL_strlcpy(why, text ? text : "", room);
        result = FETCH_FAILED;
    }
    SDL_free(text);
    return result;
}
#endif

bool file_has_sha256(const char *path, const char *sha256)
{
    char found[65] = "";
    size_t length = 0;
    void *data = SDL_LoadFile(path, &length);

    if (data)
        sha256_hex(data, length, found);
    SDL_free(data);
    return !strcmp(found, sha256);
}

static SDL_EnumerationResult SDLCALL remove_one(void *unused, const char *in, const char *name)
{
    char path[1600];

    (void)unused;
    SDL_snprintf(path, sizeof path, "%s%s", in, name);
    remove_tree(path);
    return SDL_ENUM_CONTINUE;
}

void remove_tree(const char *path)
{
    if (SDL_RemovePath(path))
        return;
    SDL_EnumerateDirectory(path, remove_one, NULL);
    SDL_RemovePath(path);
}

Sint64 free_space(const char *folder)
{
#ifdef _WIN32
    wchar_t wide[1200];
    ULARGE_INTEGER left;

    if (!MultiByteToWideChar(CP_UTF8, 0, folder, -1, wide, SDL_arraysize(wide))
        || !GetDiskFreeSpaceExW(wide, &left, NULL, NULL))
        return -1;
    return (Sint64)left.QuadPart;
#else
    struct statvfs disk;

    return statvfs(folder, &disk) ? -1 : (Sint64)disk.f_bavail * (Sint64)disk.f_frsize;
#endif
}
