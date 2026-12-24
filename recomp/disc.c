#include "recomp.h"
#include "../runtime/sha256.h"
#include "../runtime/xbe_form.h"

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

typedef struct {
    char *path;                 /* with slashes, from the top of the disc */
    uint32_t sector, size;
    bool folder;
} DiscFile;

/* The file system of the game partition, XDVDFS. */
enum { SECTOR = 2048, DESCRIPTOR = 32, ENTRY = 14, FOLDER = 0x10 };
static const char MAGIC[] = "MICROSOFT*XBOX*MEDIA";
/* A bare image, then dumps that keep the video partition in front of the game's. */
static const uint64_t BASES[] = { 0, 0xFD90, 0x30600, 0x2080000, 0xFD90000, 0x18300000 };

char disc_problem[1024];
bool disc_unknown;

static void problem(const char *format, const char *a, const char *b)
{
    snprintf(disc_problem, sizeof disc_problem, format, a, b);
}

static uint32_t word(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

static size_t read_at(Disc *disc, uint64_t at, void *into, size_t size)
{
    return SDL_SeekIO(disc->file, (Sint64)(disc->base + at), SDL_IO_SEEK_SET) >= 0 ? SDL_ReadIO(disc->file, into, size) : 0;
}

#ifndef _WIN32
static Sint64 SDLCALL input_size(void *unused)
{
    struct stat about;

    (void)unused;
    return fstat(STDIN_FILENO, &about) ? -1 : (Sint64)about.st_size;
}

static Sint64 SDLCALL input_seek(void *unused, Sint64 offset, SDL_IOWhence whence)
{
    (void)unused;
    return lseek(STDIN_FILENO, (off_t)offset, whence == SDL_IO_SEEK_SET ? SEEK_SET : whence == SDL_IO_SEEK_CUR ? SEEK_CUR : SEEK_END);
}

static size_t SDLCALL input_read(void *unused, void *into, size_t size, SDL_IOStatus *status)
{
    const ssize_t length = read(STDIN_FILENO, into, size);

    (void)unused;
    if (length <= 0)
        *status = length ? SDL_IO_STATUS_ERROR : SDL_IO_STATUS_EOF;
    return length > 0 ? (size_t)length : 0;
}
#endif

/* "-" is the standard input: Android hands over what a player picks as an open file without a path. */
static SDL_IOStream *open_image(const char *path)
{
#ifndef _WIN32
    if (!strcmp(path, "-")) {
        SDL_IOStreamInterface input;

        SDL_INIT_INTERFACE(&input);
        input.size = input_size;
        input.seek = input_seek;
        input.read = input_read;
        return lseek(STDIN_FILENO, 0, SEEK_SET) ? NULL : SDL_OpenIO(&input, NULL);
    }
#endif
    return SDL_IOFromFile(path, "rb");
}

bool disc_readable(const char *path)
{
    SDL_IOStream *file = is_folder(path) ? NULL : open_image(path);
    uint8_t first;
    const bool readable = file && SDL_ReadIO(file, &first, 1) == 1;

    if (file)
        SDL_CloseIO(file);
    return readable || is_folder(path);
}

Disc *disc_open(const char *path, DiscError *error)
{
    Disc *disc = must(calloc(1, sizeof *disc));
    uint8_t descriptor[SECTOR];

    if (is_folder(path)) {
        disc->folder = text_copy(path);
        *error = DISC_OK;
        return disc;
    }
    *error = DISC_NO_FILE;
    problem("cannot read %s%s", path, "");
    if (!(disc->file = open_image(path)) || !disc_readable(path)) {
        disc_close(disc);
        return NULL;
    }
    *error = DISC_NOT_A_DISC;
    problem("%s is no Xbox disc: no %s at any known start of the game partition", path, MAGIC);
    for (size_t i = 0; i < sizeof BASES / sizeof *BASES; i++) {
        disc->base = BASES[i];
        if (read_at(disc, DESCRIPTOR * SECTOR, descriptor, sizeof descriptor) == sizeof descriptor
            && !memcmp(descriptor, MAGIC, sizeof MAGIC - 1)) {
            disc->root_sector = word(descriptor + 0x14);
            disc->root_size = word(descriptor + 0x18);
            *error = DISC_OK;
            disc_problem[0] = 0;
            return disc;
        }
    }
    disc_close(disc);
    return NULL;
}

void disc_close(Disc *disc)
{
    if (disc && disc->file)
        SDL_CloseIO(disc->file);
    if (disc)
        free(disc->folder);
    free(disc);
}

/* Where a file begins in disc->file, which for an unpacked disc is that file. */
static bool open_entry(Disc *disc, const DiscFile *file, uint64_t *start)
{
    char *path;

    *start = (uint64_t)file->sector * SECTOR;
    if (!disc->folder)
        return true;
    if (disc->file)
        SDL_CloseIO(disc->file);
    path = path_join(disc->folder, file->path);
    disc->file = SDL_IOFromFile(path, "rb");
    if (!disc->file)
        problem("cannot read %s%s", path, "");
    free(path);
    return disc->file != NULL;
}

/* The same as folder_entries() for an unpacked disc; `inside` is empty at its top. */
static DiscFile *unpacked_entries(Disc *disc, const char *inside, size_t *count)
{
    char *folder = inside[0] ? path_join(disc->folder, inside) : text_copy(disc->folder);
    char **names = folder_names(folder, count);
    DiscFile *entries = must(calloc(*count + 1, sizeof *entries));

    for (size_t i = 0; i < *count; i++) {
        char *path = path_join(folder, names[i]);

        entries[i].path = text_copy(names[i]);
        entries[i].folder = is_folder(path);
        entries[i].size = entries[i].folder ? 0 : (uint32_t)file_length(path);
        free(path);
    }
    free_names(names);
    free(folder);
    return entries;
}

/* The entries are a tree, but they also lie one after another in each sector: read that
 * way, a broken link in the tree cannot hide a file. */
static DiscFile *folder_entries(Disc *disc, uint32_t sector, uint32_t size, size_t *count)
{
    uint8_t *data = must(malloc((size_t)size + 1));
    const size_t length = read_at(disc, (uint64_t)sector * SECTOR, data, size);
    DiscFile *entries = NULL;

    *count = 0;
    for (size_t start = 0; start < length; start += SECTOR) {
        const size_t end = start + SECTOR < length ? start + SECTOR : length;

        for (size_t at = start; at + ENTRY <= end;) {
            const uint8_t *entry = data + at;
            const unsigned name_length = entry[13];
            bool ascii = true;

            if ((entry[0] == 0xFF && entry[1] == 0xFF && entry[2] == 0xFF && entry[3] == 0xFF) || !name_length
                || at + ENTRY + name_length > end)
                break;
            for (unsigned i = 0; i < name_length; i++)
                ascii &= entry[ENTRY + i] < 0x80;
            if (!ascii)
                break;
            entries = must(realloc(entries, (*count + 1) * sizeof *entries));
            entries[*count].path = must(calloc(1, name_length + 1));
            memcpy(entries[*count].path, entry + ENTRY, name_length);
            entries[*count].sector = word(entry + 4);
            entries[*count].size = word(entry + 8);
            entries[(*count)++].folder = entry[12] & FOLDER;
            at += (ENTRY + name_length + 3) & ~3u;
        }
    }
    free(data);
    return entries;
}

static bool same_name(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        const char x = *a >= 'A' && *a <= 'Z' ? (char)(*a + 32) : *a, y = *b >= 'A' && *b <= 'Z' ? (char)(*b + 32) : *b;

        if (x != y)
            return false;
    }
    return *a == *b;
}

/* In the top folder, whatever the case of its letters. */
static bool disc_find(Disc *disc, const char *name, DiscFile *found)
{
    size_t count;
    DiscFile *entries = disc->folder ? unpacked_entries(disc, "", &count)
                                     : folder_entries(disc, disc->root_sector, disc->root_size, &count);
    bool there = false;

    for (size_t i = 0; i < count; i++) {
        if (!there && same_name(entries[i].path, name)) {
            *found = entries[i];
            there = true;
        } else {
            free(entries[i].path);
        }
    }
    free(entries);
    return there;
}

static void walk(Disc *disc, const char *folder, uint32_t sector, uint32_t size, DiscFile **files, size_t *count)
{
    size_t entry_count;
    DiscFile *entries = disc->folder ? unpacked_entries(disc, folder, &entry_count)
                                     : folder_entries(disc, sector, size, &entry_count);

    for (size_t i = 0; i < entry_count; i++) {
        char *path = folder[0] ? path_join(folder, entries[i].path) : text_copy(entries[i].path);

        free(entries[i].path);
        if (entries[i].folder) {
            walk(disc, path, entries[i].sector, entries[i].size, files, count);
            free(path);
            continue;
        }
        *files = must(realloc(*files, (*count + 1) * sizeof **files));
        (*files)[*count] = entries[i];
        (*files)[(*count)++].path = path;
    }
    free(entries);
}

static DiscFile *disc_files(Disc *disc, size_t *count)
{
    DiscFile *files = NULL;

    *count = 0;
    walk(disc, "", disc->root_sector, disc->root_size, &files, count);
    return files;
}

static uint8_t *disc_read(Disc *disc, const DiscFile *file)
{
    uint8_t *data = must(malloc((size_t)file->size + 1));
    uint64_t start;

    if (!open_entry(disc, file, &start)) {
        free(data);
        return NULL;
    }
    if (read_at(disc, start, data, file->size) != file->size) {
        problem("the image ends inside %s%s", file->path, "");
        free(data);
        return NULL;
    }
    return data;
}

static bool disc_extract(Disc *disc, const DiscFile *file, const char *target, DiscProgress progress, void *data)
{
    enum { PART = 1 << 20 };
    static uint8_t buffer[PART];
    char *folder = text_copy(target), *slash = strrchr(folder, '/');
    SDL_IOStream *out;
    uint64_t start;
    bool done = true;

    if (!open_entry(disc, file, &start)) {
        free(folder);
        return false;
    }
    if (slash)
        *slash = 0;
    if (slash && !make_folders(folder)) {
        problem("cannot make the folder %s%s", folder, "");
        free(folder);
        return false;
    }
    free(folder);
    if (!(out = SDL_IOFromFile(target, "wb"))) {
        problem("cannot write %s%s", target, "");
        return false;
    }
    for (uint32_t left = file->size, at = 0; left && done; at += PART) {
        const size_t size = left < PART ? left : PART;

        if (read_at(disc, start + at, buffer, size) != size) {
            problem("the image ends inside %s%s", file->path, "");
            done = false;
        } else if (SDL_WriteIO(out, buffer, size) != size) {
            problem("cannot write %s%s", target, "");
            done = false;
        } else {
            left -= (uint32_t)size;
            if (progress)
                progress(size, data);
        }
    }
    if (!SDL_CloseIO(out) && done) {
        problem("cannot write %s%s", target, "");
        done = false;
    }
    return done;
}

/* The names come from the image: none may lead out of the folder it is unpacked to. */
static bool safe_path(const char *path)
{
    const char *part = path;

    for (const char *at = path;; at++) {
        if (*at == '/' || !*at) {
            const size_t length = (size_t)(at - part);

            if (!length || (length == 1 && part[0] == '.') || (length == 2 && part[0] == '.' && part[1] == '.'))
                return false;
            if (!*at)
                return true;
            part = at + 1;
        } else if (*at == '\\' || *at == ':') {
            return false;
        }
    }
}

uint64_t disc_size(Disc *disc)
{
    size_t count;
    DiscFile *files = disc_files(disc, &count);
    uint64_t size = 0;

    for (size_t i = 0; i < count; i++) {
        size += files[i].size;
        free(files[i].path);
    }
    free(files);
    return size;
}

bool disc_unpack(Disc *disc, const char *folder, DiscProgress progress, void *data)
{
    size_t count, written = 0;
    DiscFile *files = disc_files(disc, &count);
    bool done = true;

    for (size_t i = 0; i < count; i++) {
        char *target = path_join(folder, files[i].path);

        if (!safe_path(files[i].path))
            printf("skipping unsafe disc path: %s\n", files[i].path);
        else if (done && (done = disc_extract(disc, &files[i], target, progress, data)))
            written++;
        free(target);
        free(files[i].path);
    }
    free(files);
    if (done)
        printf("extracted %zu files to %s\n", written, folder);
    return done;
}

static bool has_text(const Json *config, const char *name, const char *text)
{
    const char *found = json_text(config, name);

    return found && !strcmp(found, text);
}

const char *version_by_hash(const char *hash)
{
    static char version[64];
    char *config_folder = path_join(recomp_root(), "config"), **names, supported[512] = "";
    size_t count, length = 0;

    names = folder_names(config_folder, &count);
    version[0] = 0;
    for (size_t i = 0; i < count && !version[0]; i++) {
        char *path = path_join(config_folder, names[i]);
        const char *end = strstr(names[i], ".json");
        Json *config;

        if (!end || end[5] || strstr(names[i], ".seeds.json")) {
            free(path);
            continue;
        }
        config = json_read(path);
        if (has_text(config, "xbe_sha256", hash) || has_text(config, "also_sha256", hash))
            snprintf(version, sizeof version, "%.*s", (int)(end - names[i]), names[i]);
        else if (json_text(config, "title"))
            length += (size_t)snprintf(supported + length, sizeof supported - length, "%s%s",
                                       length ? ", " : "", json_text(config, "title"));
        json_free(config);
        free(path);
        length = length < sizeof supported ? length : sizeof supported - 1;
    }
    free_names(names);
    free(config_folder);
    disc_unknown = !version[0];
    if (!version[0]) {
        snprintf(disc_problem, sizeof disc_problem, "unknown default.xbe (sha256 %s). Supported: %s", hash, supported);
        return NULL;
    }
    return version;
}

const char *disc_version(Disc *disc)
{
    char hash[65];
    DiscFile xbe;
    uint8_t *data;

    if (!disc_find(disc, "default.xbe", &xbe)) {
        problem("no default.xbe on the disc%s%s", "", "");
        return NULL;
    }
    data = disc_read(disc, &xbe);
    free(xbe.path);
    if (!data)
        return NULL;
    xbe_known_hash(data, xbe.size, hash);
    free(data);
    return version_by_hash(hash);
}

static void count_bytes(uint64_t bytes, void *data)
{
    *(uint64_t *)data += bytes;
}

int disc_main(int argc, char **argv)
{
    static const char usage[] = "recomp disc version IMAGE\nrecomp disc list IMAGE\n"
                                "recomp disc get IMAGE NAME -o FILE\nrecomp disc unpack IMAGE -o FOLDER";
    const char *out = NULL, *name = NULL;
    DiscError error;
    Disc *disc;
    int code = 0;

    if (argc < 2)
        fail("%s", usage);
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc)
            out = argv[++i];
        else if (!name)
            name = argv[i];
        else
            fail("recomp disc: what is %s?", argv[i]);
    }
    if (!(disc = disc_open(argv[1], &error))) {
        fprintf(stderr, "%s\n", disc_problem);
        return error == DISC_NO_FILE ? 2 : 3;
    }
    if (!strcmp(argv[0], "version")) {
        const char *version = disc_version(disc);

        if (version)
            printf("%s\n", version);
        else
            fprintf(stderr, "%s\n", disc_problem);
        code = version ? 0 : disc_readable(argv[1]) ? 4 : 2;
    } else if (!strcmp(argv[0], "list")) {
        size_t count;
        uint64_t total = 0;
        DiscFile *files = disc_files(disc, &count);

        printf("partition base : 0x%08llX\n", (unsigned long long)disc->base);
        for (size_t i = 0; i < count; i++) {
            printf("  %10u  %s\n", files[i].size, files[i].path);
            total += files[i].size;
            free(files[i].path);
        }
        printf("  %10llu  total\n", (unsigned long long)total);
        free(files);
    } else if (!strcmp(argv[0], "get") && name && out) {
        DiscFile file;
        char *target = is_folder(out) ? path_join(out, name) : text_copy(out);
        uint64_t bytes = 0;

        if (!disc_find(disc, name, &file))
            fail("not found in image: %s", name);
        if (!disc_extract(disc, &file, target, count_bytes, &bytes))
            fail("%s", disc_problem);
        printf("%s -> %s (%llu bytes)\n", file.path, target, (unsigned long long)bytes);
        free(file.path);
        free(target);
    } else if (!strcmp(argv[0], "unpack") && out && !name) {
        if (!disc_unpack(disc, out, NULL, NULL))
            fail("%s", disc_problem);
    } else {
        fail("%s", usage);
    }
    disc_close(disc);
    return code;
}
