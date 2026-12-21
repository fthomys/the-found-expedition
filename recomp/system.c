#include "recomp.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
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
    struct stat found;

    return !stat(path, &found) && (found.st_mode & S_IFMT) == S_IFDIR;
}

bool is_file(const char *path)
{
    struct stat found;

    return !stat(path, &found) && (found.st_mode & S_IFMT) == S_IFREG;
}

int64_t file_length(const char *path)
{
#ifdef _WIN32
    struct _stat64 found;

    return _stat64(path, &found) ? -1 : found.st_size;
#else
    struct stat found;

    return stat(path, &found) ? -1 : (int64_t)found.st_size;
#endif
}

static bool make_one(const char *path)
{
#ifdef _WIN32
    return CreateDirectoryA(path, NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
#else
    return !mkdir(path, 0777) || is_folder(path);
#endif
}

bool make_folders(const char *path)
{
    char *part = text_copy(path);
    bool made = true;

    for (char *at = part + 1; *at && made; at++) {
        if (*at != '/' && *at != '\\')
            continue;
        *at = 0;
        /* A drive such as C: is there already. */
        made = (at - part == 2 && part[1] == ':') || make_one(part);
        *at = '/';
    }
    made = made && make_one(part);
    free(part);
    return made;
}

static int by_text(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

char **folder_names(const char *path, size_t *count)
{
    char **names = NULL;
    size_t room = 0;

    *count = 0;
#ifdef _WIN32
    char *pattern = path_join(path, "*");
    WIN32_FIND_DATAA found;
    HANDLE search = FindFirstFileA(pattern, &found);

    free(pattern);
    if (search == INVALID_HANDLE_VALUE)
        return NULL;
    do {
        const char *name = found.cFileName;
#else
    DIR *folder = opendir(path);
    struct dirent *found;

    if (!folder)
        return NULL;
    while ((found = readdir(folder))) {
        const char *name = found->d_name;
#endif
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            continue;
        if (*count + 1 >= room)
            names = must(realloc(names, (room = 2 * room + 16) * sizeof *names));
        names[(*count)++] = text_copy(name);
#ifdef _WIN32
    } while (FindNextFileA(search, &found));
    FindClose(search);
#else
    }
    closedir(folder);
#endif
    if (!names)
        names = must(calloc(1, sizeof *names));
    names[*count] = NULL;
    qsort((void *)names, *count, sizeof *names, by_text);
    return names;
}

void free_names(char **names)
{
    for (size_t i = 0; names && names[i]; i++)
        free(names[i]);
    free((void *)names);
}

bool remove_tree(const char *path)
{
#ifdef _WIN32
    const DWORD kind = GetFileAttributesA(path);

    if (kind == INVALID_FILE_ATTRIBUTES)
        return true;
    /* A link to a folder goes, what it points to stays. */
    if (!(kind & FILE_ATTRIBUTE_DIRECTORY) || (kind & FILE_ATTRIBUTE_REPARSE_POINT)) {
        if (kind & FILE_ATTRIBUTE_READONLY)
            SetFileAttributesA(path, kind & ~(DWORD)FILE_ATTRIBUTE_READONLY);
        return kind & FILE_ATTRIBUTE_DIRECTORY ? RemoveDirectoryA(path) : DeleteFileA(path);
    }
#else
    struct stat found;

    if (lstat(path, &found))
        return true;
    if ((found.st_mode & S_IFMT) != S_IFDIR)
        return !unlink(path);
#endif
    size_t count;
    char **names = folder_names(path, &count);
    bool removed = names != NULL;

    for (size_t i = 0; i < count; i++) {
        char *inside = path_join(path, names[i]);

        removed &= remove_tree(inside);
        free(inside);
    }
    free_names(names);
#ifdef _WIN32
    return removed && RemoveDirectoryA(path);
#else
    return removed && !rmdir(path);
#endif
}

bool rename_path(const char *from, const char *to)
{
#ifdef _WIN32
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING);
#else
    return !rename(from, to);
#endif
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

bool seek_to(FILE *file, uint64_t at)
{
#ifdef _WIN32
    return !_fseeki64(file, (__int64)at, SEEK_SET);
#else
    return !fseeko(file, (off_t)at, SEEK_SET);
#endif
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
    return NULL;
}
