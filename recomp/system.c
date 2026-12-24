#include "recomp.h"

#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/statvfs.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

char *text_copy(const char *text)
{
    const size_t size = strlen(text) + 1;

    return memcpy(must(malloc(size)), text, size);
}

char *text_format(const char *format, ...)
{
    va_list arguments;
    int length;
    char *text;

    va_start(arguments, format);
    length = vsnprintf(NULL, 0, format, arguments);
    va_end(arguments);
    text = must(malloc((size_t)length + 1));
    va_start(arguments, format);
    vsnprintf(text, (size_t)length + 1, format, arguments);
    va_end(arguments);
    return text;
}

char *path_join(const char *folder, const char *name)
{
    const size_t length = strlen(folder);
    const bool ends = length && (folder[length - 1] == '/' || folder[length - 1] == '\\');

    return text_format("%s%s%s", folder, ends || !length ? "" : "/", name);
}

bool is_folder(const char *path)
{
    SDL_PathInfo info;

    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

bool is_file(const char *path)
{
    SDL_PathInfo info;

    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

int64_t file_length(const char *path)
{
    SDL_PathInfo info;

    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE ? (int64_t)info.size : -1;
}

bool make_folders(const char *path)
{
    return SDL_CreateDirectory(path);
}

typedef struct {
    char **names;
    size_t count, room;
} Names;

static SDL_EnumerationResult SDLCALL add_name(void *data, const char *folder, const char *name)
{
    Names *found = data;

    (void)folder;
    if (strcmp(name, ".") && strcmp(name, "..")) {
        if (found->count + 1 >= found->room)
            found->names = must(realloc((void *)found->names, (found->room = 2 * found->room + 16) * sizeof *found->names));
        found->names[found->count++] = text_copy(name);
    }
    return SDL_ENUM_CONTINUE;
}

static int by_text(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

char **folder_names(const char *path, size_t *count)
{
    Names found = { 0 };

    *count = 0;
    if (!is_folder(path) || !SDL_EnumerateDirectory(path, add_name, &found)) {
        if (found.names)
            found.names[found.count] = NULL;
        free_names(found.names);
        return NULL;
    }
    if (!found.names)
        found.names = must(calloc(1, sizeof *found.names));
    found.names[found.count] = NULL;
    qsort((void *)found.names, found.count, sizeof *found.names, by_text);
    *count = found.count;
    return found.names;
}

void free_names(char **names)
{
    for (size_t i = 0; names && names[i]; i++)
        free(names[i]);
    free((void *)names);
}

/* Only for folders of our own: a link in them would be followed. */
bool remove_tree(const char *path)
{
    SDL_PathInfo info;
    bool removed = true;

    if (!SDL_GetPathInfo(path, &info))
        return true;
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        size_t count;
        char **names = folder_names(path, &count);

        removed = names != NULL;
        for (size_t i = 0; i < count; i++) {
            char *inside = path_join(path, names[i]);

            removed &= remove_tree(inside);
            free(inside);
        }
        free_names(names);
    }
    return removed && SDL_RemovePath(path);
}

bool rename_path(const char *from, const char *to)
{
    return SDL_RenamePath(from, to);
}

uint64_t free_space(const char *path)
{
#ifdef _WIN32
    ULARGE_INTEGER free_bytes;

    return GetDiskFreeSpaceExA(path, &free_bytes, NULL, NULL) ? free_bytes.QuadPart : UINT64_MAX;
#else
    struct statvfs found;

    return statvfs(path, &found) ? UINT64_MAX : (uint64_t)found.f_bavail * found.f_frsize;
#endif
}

SDL_Process *start_program(const char *const *arguments)
{
    SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_Process *process;

    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    return process;
}

char *run_program(const char *const *arguments, int *code)
{
    SDL_Process *process = start_program(arguments);
    size_t size;
    char *output, *copy;

    if (!process)
        return NULL;
    output = SDL_ReadProcess(process, &size, code);
    copy = text_format("%.*s", (int)(output ? size : 0), output ? output : "");
    SDL_free(output);
    SDL_DestroyProcess(process);
    return copy;
}

const char *home_folder(const char *given)
{
    const char *named = SDL_getenv("FE_HOME");

    return given ? given : named && *named ? named : recomp_root();
}

const char *program_path(void)
{
    static char path[4096];

    if (path[0])
        return path;
#ifdef _WIN32
    if (!GetModuleFileNameA(NULL, path, sizeof path) || GetLastError() == ERROR_INSUFFICIENT_BUFFER)
        fail("Where is this program?");
    for (char *at = path; *at; at++)
        if (*at == '\\')
            *at = '/';
#elif defined(__APPLE__)
    uint32_t size = sizeof path;
    char *real;

    if (_NSGetExecutablePath(path, &size) || !(real = realpath(path, NULL)))
        fail("Where is this program?");
    snprintf(path, sizeof path, "%s", real);
    free(real);
#else
    const ssize_t length = readlink("/proc/self/exe", path, sizeof path - 1);

    if (length <= 0)
        fail("Where is this program?");
    path[length] = 0;
#endif
    return path;
}

/* bin/ in the folder a package calls "translator", build/<preset>/bin/ in a checkout. */
const char *recomp_root(void)
{
    static char *root;

    if (root)
        return root;
#ifdef __ANDROID__
    /* Programs lie in a folder of their own there, away from what they read. */
    if (SDL_getenv("FE_TRANSLATOR"))
        return root = text_copy(SDL_getenv("FE_TRANSLATOR"));
#endif
    for (int up = 1; up <= 3; up += 2) {
        char *folder = text_copy(program_path()), *config;

        for (int i = 0; i <= up; i++) {
            char *slash = strrchr(folder, '/');

            if (!slash)
                fail("Where is this program?");
            *slash = 0;
        }
        config = path_join(folder, "config");
        if (is_folder(config)) {
            free(config);
            return root = folder;
        }
        free(config);
        free(folder);
    }
    fail("%s: no config folder beside it or in the checkout above it.", program_path());
}
