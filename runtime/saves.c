/* The formats of the game's files are in docs/game-notes/saved-games.md; ours is in
 * docs/architecture/saved-games.md. */

#include "saves.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <xbox/xboxrecomp.h>

#include "disc.h"

enum {
    GAME_FILE = 0x60400,        /* save.dat without its signature */
    SIGNATURE = 20,
    FIRST_PLACE = 0x400,
    PLACE = 0x18000,
    SUMMARY = 0x24,             /* what the save page shows of a place */
    EMPTY_FLAG = 0x20,
    LIST = 0x400,               /* the values of a place */
    HEADER = 256,
    BACKUPS_KEPT = 100,
    MOST_IN_FILE = 16,
};
static const uint32_t CURRENT_LEVEL = 0x9C4B2A1C;
static const char MAGIC[8] = "TFESAVE1";
static const char CARD_MAGIC[] = "Sony PS2 Memory Card Format ";
/* The clock of a PlayStation 2 is set to Japanese time. */
static const SDL_Time CARD_TIME_ZONE = SDL_SECONDS_TO_NS(9 * 3600);

/* A place as the game keeps it. */
typedef struct {
    uint8_t bytes[PLACE];
    SDL_Time saved;
    char title[96];
} Place;

static char folder[1100], backups[1120], disc_dir[1024];

static uint32_t word(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

static void put_word(uint8_t *at, uint32_t value)
{
    for (int i = 0; i < 4; i++)
        at[i] = (uint8_t)(value >> 8 * i);
}

static size_t length_of(const uint8_t *place)
{
    size_t length = PLACE;

    while (length > SUMMARY && !place[length - 1])
        length--;
    return length;
}

static bool is_empty(const uint8_t *place)
{
    return place[EMPTY_FLAG] || length_of(place) <= LIST;
}

static uint32_t level_of(const uint8_t *place)
{
    const uint32_t count = word(place + LIST);

    for (uint32_t i = 0; i < count && i < (PLACE - LIST - 4) / 12; i++) {
        const uint8_t *entry = place + LIST + 4 + 12 * i;

        if (word(entry) == CURRENT_LEVEL)
            return word(entry + 8);
    }
    return 0;
}

/* The titles of the levels, from the set "levels" in quickdat.arc. */
typedef struct {
    uint32_t level;
    char title[96];
} Title;
static Title titles[128];
static int title_count;

static uint8_t *read_part(const char *path, Sint64 offset, size_t size)
{
    SDL_IOStream *file = SDL_IOFromFile(path, "rb");
    uint8_t *data = file && SDL_SeekIO(file, offset, SDL_IO_SEEK_SET) == offset ? malloc(size) : NULL;

    if (data && SDL_ReadIO(file, data, size) != size) {
        free(data);
        data = NULL;
    }
    if (file)
        SDL_CloseIO(file);
    return data;
}

/* Where the directory says an entry of a category is. */
static bool find_resource(const char *category, uint32_t name, uint32_t *offset, uint32_t *size)
{
    char path[1100];
    size_t length;
    uint8_t *index;
    bool found = false;

    SDL_snprintf(path, sizeof path, "%s/index.ind", disc_dir);
    index = SDL_LoadFile(path, &length);
    if (!index)
        return false;
    for (uint32_t i = 0; length >= 4 && i + 1 < word(index) && 12 + 4 * (size_t)i <= length && !found; i += 2) {
        const uint32_t text = word(index + 4 + 4 * i), table = word(index + 8 + 4 * i);
        uint32_t count;

        if (text >= length || table > length - 4 || strncmp((char *)index + text, category, length - text))
            continue;
        count = word(index + table);
        if (count > (length - table - 4) / 12)
            break;
        for (uint32_t k = 0; k < count && !found; k++)
            if (word(index + table + 4 + 4 * k) == name) {
                *offset = word(index + table + 4 + 4 * count + 8 * k);
                *size = word(index + table + 8 + 4 * count + 8 * k);
                found = true;
            }
    }
    SDL_free(index);
    return found;
}

static void read_titles(void)
{
    enum { TABLE = 0x30, ROW = 20, TITLE = 0x44 };
    uint32_t offset, size, base, second, second_at, records = 0, count = 0, step = 0;
    char path[1100];
    uint8_t *set;

    title_count = 0;
    SDL_snprintf(path, sizeof path, "%s/quickdat.arc", disc_dir);
    if (!find_resource("QuickDatas", SDL_crc32(0, "LEVELS", 6), &offset, &size) || size < TABLE + 8
        || !(set = read_part(path, offset, size)))
        return;
    base = word(set + 0x2C);
    second_at = word(set + 0x1C);
    second = (base + word(set + 8) + 7) & ~7u;
#define IN_FIRST(pointer) ((pointer) - base + TABLE)
#define IN_SECOND(pointer) ((pointer) - second + second_at)
    for (uint32_t i = 0; i < word(set + TABLE + 4) && TABLE + 8 + ROW * (i + 1) <= size; i++) {
        const uint8_t *row = set + TABLE + 8 + ROW * i;
        const uint32_t name = IN_FIRST(word(row));

        if (name < size - 17 && !memcmp(set + name, "LevelDescription", 17)) {
            records = IN_FIRST(word(row + 4));
            count = word(row + 12);
            step = word(row + 16);
        }
    }
    for (uint32_t i = 0; step > TITLE && i < count && title_count < (int)SDL_arraysize(titles); i++) {
        const uint32_t record = records + step * i;
        uint32_t text, end;
        char *title;

        if (record > size - step)
            break;
        text = IN_SECOND(word(set + record + TITLE));
        if (text > size - 4)
            continue;
        text = end = IN_SECOND(word(set + text));
        while (end <= size - 2 && (set[end] || set[end + 1]))
            end += 2;
        if (end > size - 2)
            continue;
        title = SDL_iconv_string("UTF-8", "UTF-16LE", (char *)set + text, end - text);
        if (!title)
            continue;
        titles[title_count].level = word(set + record + 4);
        SDL_strlcpy(titles[title_count++].title, title, sizeof titles[0].title);
        SDL_free(title);
    }
#undef IN_FIRST
#undef IN_SECOND
    free(set);
}

const char *saves_level_title(uint32_t level)
{
    for (int i = 0; i < title_count; i++)
        if (titles[i].level == level)
            return titles[i].title;
    return NULL;
}

/* In the language of the disc, else as it was when it was saved. */
static const char *title_of(const Place *place)
{
    const char *title = saves_level_title(level_of(place->bytes));

    return title ? title : place->title;
}

static void describe(const Place *place, const char *path, int index, SavedGame *save)
{
    SDL_strlcpy(save->path, path, sizeof save->path);
    save->index = index;
    save->hours = word(place->bytes);
    save->minutes = word(place->bytes + 4);
    save->seconds = word(place->bytes + 8);
    save->percent = word(place->bytes + 12);
    save->saved = place->saved;
    SDL_strlcpy(save->title, title_of(place), sizeof save->title);
}

/* Found places are added to a list that grows. */
typedef struct {
    Place *list;
    int count;
} Found;

static Place *add(Found *found)
{
    Place *list = found->count < MOST_IN_FILE ? realloc(found->list, (found->count + 1) * sizeof *list) : NULL;

    if (!list)
        return NULL;
    found->list = list;
    return memset(&list[found->count++], 0, sizeof *list);
}

static void read_own(const uint8_t *data, size_t size, Found *found)
{
    const size_t length = size >= HEADER ? word(data + 12) : 0;
    Place *place;

    if (length < SUMMARY || length > PLACE || word(data + 8) != HEADER || size - HEADER < length
        || SDL_crc32(0, data + HEADER, length) != word(data + 16) || !(place = add(found)))
        return;
    memcpy(place->bytes, data + HEADER, length);
    place->saved = (SDL_Time)((Uint64)word(data + 24) | (Uint64)word(data + 28) << 32);
    SDL_strlcpy(place->title, (const char *)data + 32, sizeof place->title);
}

static bool is_game_file(const uint8_t *data, size_t size)
{
    static const uint8_t zero[4];

    return size >= GAME_FILE && SDL_crc32(SDL_crc32(0, zero, 4), data + 4, GAME_FILE - 4) == word(data);
}

/* The four places of a save.dat or a PitfallSave. */
static void read_game_file(const uint8_t *data, size_t size, SDL_Time saved, Found *found)
{
    if (!is_game_file(data, size))
        return;
    for (int i = 0; i < SAVE_PLACES; i++) {
        const uint8_t *bytes = data + FIRST_PLACE + PLACE * i;
        Place *place;

        if (is_empty(bytes) || !(place = add(found)))
            continue;
        memcpy(place->bytes, bytes, PLACE);
        place->saved = saved;
    }
}

/* An entry of a memory card's folder, 512 bytes, as it also is in a .psu file. */
enum { ENTRY = 512, ENTRY_FOLDER = 0x20, ENTRY_EXISTS = 0x8000 };

static SDL_Time entry_time(const uint8_t *entry)
{
    const SDL_DateTime at = { .year = entry[30] | entry[31] << 8, .month = entry[29], .day = entry[28],
                              .hour = entry[27], .minute = entry[26], .second = entry[25] };
    SDL_Time time = 0;

    return SDL_DateTimeToTime(&at, &time) ? time - CARD_TIME_ZONE : 0;
}

static bool entry_is_save(const uint8_t *entry)
{
    return !(word(entry) & ENTRY_FOLDER) && word(entry + 4) >= GAME_FILE && word(entry + 4) < 4 * GAME_FILE
        && !strncmp((const char *)entry + 64, "PitfallSave", 11);
}

/* One folder of a memory card: its entry, those in it, each file's content filled up to 1024. */
static void read_psu(const uint8_t *data, size_t size, Found *found)
{
    size_t at = ENTRY;

    for (uint32_t i = 0; i < word(data + 4) && at + ENTRY <= size; i++) {
        const uint8_t *entry = data + at;
        const size_t length = word(entry) & ENTRY_FOLDER ? 0 : word(entry + 4);

        at += ENTRY;
        if (length > size - at)
            return;
        if (entry_is_save(entry))
            read_game_file(data + at, length, entry_time(entry), found);
        at += (length + 1023) & ~(size_t)1023;
    }
}

typedef struct {
    const uint8_t *data;
    size_t size, page, stored;  /* a page, and with its check data */
    uint32_t pages, cluster, first;
} Card;

static bool read_cluster(const Card *card, uint32_t number, uint8_t *out)
{
    for (uint32_t i = 0; i < card->pages; i++) {
        const size_t at = ((size_t)number * card->pages + i) * card->stored;

        if (at + card->page > card->size)
            return false;
        memcpy(out + i * card->page, card->data + at, card->page);
    }
    return true;
}

/* The content of a file or folder that starts at a cluster, whose chain is in a table of
 * tables. */
static uint8_t *read_chain(const Card *card, uint32_t number, size_t length)
{
    const uint32_t entries = card->cluster / 4;
    uint8_t *out = malloc(length + card->cluster), *table = malloc(card->cluster);
    size_t done = 0;

    while (out && table && read_cluster(card, card->first + number, out + done)) {
        uint32_t next;

        done += card->cluster;
        if (done >= length) {
            free(table);
            return out;
        }
        if (number / entries / entries >= 32
            || !read_cluster(card, word(card->data + 0x50 + 4 * (number / entries / entries)), table)
            || !read_cluster(card, word(table + 4 * (number / entries % entries)), table))
            break;
        next = word(table + 4 * (number % entries));
        if (next == 0xFFFFFFFF || !(next & 0x80000000))
            break;
        number = next & 0x7FFFFFFF;
    }
    free(table);
    free(out);
    return NULL;
}

static void read_card(const uint8_t *data, size_t size, Found *found)
{
    Card card = { .data = data, .size = size };
    uint32_t root, count;
    uint8_t *entries;

    if (size < 0x2000)
        return;
    card.page = card.stored = data[0x28] | data[0x29] << 8;
    card.pages = data[0x2A] | data[0x2B] << 8;
    card.cluster = (uint32_t)card.page * card.pages;
    card.first = word(data + 0x34);
    root = word(data + 0x3C);
    if (card.page != 512 || !card.pages || card.pages > 16)
        return;
    if (size / (card.page + 16) >= (size_t)word(data + 0x30) * card.pages)
        card.stored += 16;
    entries = read_chain(&card, root, ENTRY);
    count = entries ? SDL_min(word(entries + 4), 1000) : 0;
    free(entries);
    entries = count ? read_chain(&card, root, count * ENTRY) : NULL;
    for (uint32_t i = 2; entries && i < count; i++) {
        const uint8_t *entry = entries + i * ENTRY;
        const uint32_t inside = SDL_min(word(entry + 4), 1000);
        uint8_t *files;

        if (!(word(entry) & ENTRY_EXISTS) || !(word(entry) & ENTRY_FOLDER) || !inside
            || !SDL_strnstr((const char *)entry + 64, "Pitfall", 32)
            || !(files = read_chain(&card, word(entry + 16), inside * ENTRY)))
            continue;
        for (uint32_t k = 2; k < inside; k++) {
            const uint8_t *file = files + k * ENTRY;
            uint8_t *content;

            if (!(word(file) & ENTRY_EXISTS) || !entry_is_save(file)
                || !(content = read_chain(&card, word(file + 16), word(file + 4))))
                continue;
            read_game_file(content, word(file + 4), entry_time(file), found);
            free(content);
        }
        free(files);
    }
    free(entries);
}

/* False when the file cannot be read. */
static bool read_file(const char *path, Found *found)
{
    /* More than the largest memory card there is. */
    const Uint64 most = 80 << 20;
    SDL_PathInfo info;
    size_t size;
    uint8_t *data;

    memset(found, 0, sizeof *found);
    if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE)
        return false;
    if (info.size > most)
        return true;
    data = SDL_LoadFile(path, &size);
    if (!data)
        return false;
    if (size >= sizeof MAGIC && !memcmp(data, MAGIC, sizeof MAGIC))
        read_own(data, size, found);
    else if (size >= sizeof CARD_MAGIC && !memcmp(data, CARD_MAGIC, sizeof CARD_MAGIC - 1))
        read_card(data, size, found);
    else if (is_game_file(data, size))
        read_game_file(data, size, info.modify_time, found);
    else if (size > ENTRY && word(data) & ENTRY_FOLDER && word(data) & ENTRY_EXISTS)
        read_psu(data, size, found);
    SDL_free(data);
    return true;
}

static void local_time(SDL_Time time, SDL_DateTime *at)
{
    if (!SDL_TimeToDateTime(time, at, true))
        memset(at, 0, sizeof *at);
}

/* Such as "1 - Crash Site - 12 % - 0h42 - 2026-12-20.sav". The number at its start is the
 * place; the rest is for people. */
static void name_file(int number, const Place *place, char *out, size_t size)
{
    char title[96];
    SDL_DateTime at;

    SDL_strlcpy(title, title_of(place), sizeof title);
    for (char *c = title; *c; c++)
        if ((unsigned char)*c < 32 || strchr("\\/:*?\"<>|", *c))
            *c = '-';
    local_time(place->saved, &at);
    SDL_snprintf(out, size, "%d - %s%s%u %% - %uh%02u - %04d-%02d-%02d.sav", number + 1, title,
                 title[0] ? " - " : "", word(place->bytes + 12), word(place->bytes), word(place->bytes + 4), at.year,
                 at.month, at.day);
}

static bool write_file(const char *path, const void *const *parts, const size_t *sizes, int count)
{
    SDL_IOStream *file = SDL_IOFromFile(path, "wb");
    bool done = file != NULL;

    for (int i = 0; done && i < count; i++)
        done = SDL_WriteIO(file, parts[i], sizes[i]) == sizes[i];
    done = done && SDL_FlushIO(file);
    if (file && !SDL_CloseIO(file))
        done = false;
    if (!done)
        fprintf(stderr, "[SAVES] cannot write %s: %s\n", path, SDL_GetError());
    return done;
}

static bool write_own(const char *path, const Place *place)
{
    const size_t length = length_of(place->bytes);
    uint8_t header[HEADER] = { 0 };

    memcpy(header, MAGIC, sizeof MAGIC);
    put_word(header + 8, HEADER);
    put_word(header + 12, (uint32_t)length);
    put_word(header + 16, SDL_crc32(0, place->bytes, length));
    put_word(header + 20, level_of(place->bytes));
    put_word(header + 24, (uint32_t)(Uint64)place->saved);
    put_word(header + 28, (uint32_t)((Uint64)place->saved >> 32));
    SDL_strlcpy((char *)header + 32, title_of(place), sizeof place->title);
    return write_file(path, (const void *const[]){ header, place->bytes }, (const size_t[]){ HEADER, length }, 2);
}

/* The files of ours in a folder, as SDL_GlobDirectory gives them. */
static char **list_files(const char *where, int *count)
{
    char **names = SDL_GlobDirectory(where, "*.sav", SDL_GLOB_CASEINSENSITIVE, count);

    if (!names)
        *count = 0;
    return names;
}

static bool belongs_to(const char *name, int number)
{
    return name[0] == '1' + number && !SDL_isdigit(name[1]);
}

/* The newest file of a place, since a player may have put a second one there. */
static bool read_place(int number, Place *place, char *path, size_t path_size)
{
    int count;
    char **names = list_files(folder, &count);
    bool any = false;

    for (int i = 0; i < count; i++) {
        char full[1300];
        Found found;

        if (!belongs_to(names[i], number))
            continue;
        SDL_snprintf(full, sizeof full, "%s/%s", folder, names[i]);
        if (read_file(full, &found) && found.count && (!any || found.list[0].saved > place->saved)) {
            *place = found.list[0];
            if (path)
                SDL_strlcpy(path, full, path_size);
            any = true;
        }
        free(found.list);
    }
    SDL_free(names);
    return any;
}

static int SDLCALL newest_first(const void *a, const void *b)
{
    return strcmp(*(char *const *)b, *(char *const *)a);
}

/* Their names start with the time, so the order of the names is that of time. */
static char **list_backups(int *count)
{
    char **names = list_files(backups, count);

    if (names)
        SDL_qsort(names, (size_t)*count, sizeof *names, newest_first);
    return names;
}

static void name_backup(SDL_Time time, const char *name, char *out, size_t size)
{
    SDL_DateTime at;

    local_time(time, &at);
    SDL_snprintf(out, size, "%s/%04d-%02d-%02d %02d.%02d.%02d.%03d, %s", backups, at.year, at.month, at.day, at.hour,
                 at.minute, at.second, at.nanosecond / 1000000, name);
}

static bool back_up(const char *name)
{
    char from[1300], to[1400];
    SDL_Time now = 0;

    SDL_GetCurrentTime(&now);
    SDL_snprintf(from, sizeof from, "%s/%s", folder, name);
    name_backup(now, name, to, sizeof to);
    if (SDL_CreateDirectory(backups) && SDL_CopyFile(from, to))
        return true;
    fprintf(stderr, "[SAVES] cannot back up %s: %s\n", from, SDL_GetError());
    return false;
}

static void drop_old_backups(void)
{
    int count;
    char **names = list_backups(&count);

    for (int i = BACKUPS_KEPT; i < count; i++) {
        char path[1400];

        SDL_snprintf(path, sizeof path, "%s/%s", backups, names[i]);
        SDL_RemovePath(path);
    }
    SDL_free(names);
}

/* At every moment a complete file of the place is there: first the new one under another
 * name, then the backup, and only then is the old one replaced. */
static bool store(int number, const Place *place)
{
    static Place before;
    char draft[1200], name[256], path[1400];
    int count;
    char **names;
    bool done;

    if (read_place(number, &before, NULL, 0) && !memcmp(before.bytes, place->bytes, PLACE))
        return true;
    name_file(number, place, name, sizeof name);
    SDL_snprintf(draft, sizeof draft, "%s/new.tmp", folder);
    SDL_snprintf(path, sizeof path, "%s/%s", folder, name);
    if (!SDL_CreateDirectory(folder) || !write_own(draft, place))
        return false;
    names = list_files(folder, &count);
    done = true;
    for (int i = 0; done && i < count; i++)
        if (belongs_to(names[i], number))
            done = back_up(names[i]);
    done = done && SDL_RenamePath(draft, path);
    for (int i = 0; done && i < count; i++)
        if (belongs_to(names[i], number) && strcmp(names[i], name)) {
            SDL_snprintf(path, sizeof path, "%s/%s", folder, names[i]);
            SDL_RemovePath(path);
        }
    SDL_free(names);
    if (!done)
        SDL_RemovePath(draft);
    drop_old_backups();
    return done;
}

/* Earlier builds kept the Xbox's layout in the user folder. Every disc had its own four
 * places there; what does not find room here goes to the backups. */
static void take_over(const char *user_dir)
{
    for (size_t i = 0; i < SDL_arraysize(discs); i++) {
        char path[1300];
        Found found;

        /* Europe and USA shared one file. */
        if (i && !strcmp(discs[i]->save_folder, discs[i - 1]->save_folder))
            continue;
        SDL_snprintf(path, sizeof path, "%s/UDATA/41560018/%s/save.dat", user_dir, discs[i]->save_folder);
        read_file(path, &found);
        for (int k = 0; k < found.count; k++) {
            static Place there;
            int number = 0;

            while (number < SAVE_PLACES && read_place(number, &there, NULL, 0))
                number++;
            if (number < SAVE_PLACES) {
                store(number, &found.list[k]);
            } else {
                char name[256], backup[1400];

                name_file(k, &found.list[k], name, sizeof name);
                name_backup(found.list[k].saved, name, backup, sizeof backup);
                if (SDL_CreateDirectory(backups))
                    write_own(backup, &found.list[k]);
            }
        }
        free(found.list);
    }
}

void saves_open(const char *user_dir, const char *game_dir)
{
    SDL_snprintf(folder, sizeof folder, "%s/Saved games", user_dir);
    SDL_snprintf(backups, sizeof backups, "%s/Backups", folder);
    if (strcmp(disc_dir, game_dir)) {
        SDL_strlcpy(disc_dir, game_dir, sizeof disc_dir);
        read_titles();
    }
    if (!SDL_GetPathInfo(folder, NULL) && SDL_CreateDirectory(folder))
        take_over(user_dir);
}

const char *saves_folder(void)
{
    return folder;
}

bool saves_at(int place, SavedGame *save)
{
    static Place found;
    char path[1300];

    if (!read_place(place, &found, path, sizeof path))
        return false;
    describe(&found, path, 0, save);
    return true;
}

int saves_in_file(const char *path, SavedGame *list, int room)
{
    Found found;
    int count;

    if (!read_file(path, &found))
        return -1;
    count = SDL_min(found.count, room);
    for (int i = 0; i < count; i++)
        describe(&found.list[i], path, i, &list[i]);
    free(found.list);
    return count;
}

int saves_backups(SavedGame *list, int room)
{
    int count, filled = 0;
    char **names = list_backups(&count);

    for (int i = 0; i < count && filled < room; i++) {
        char path[1300];

        SDL_snprintf(path, sizeof path, "%s/%s", backups, names[i]);
        if (saves_in_file(path, &list[filled], 1) == 1)
            filled++;
    }
    SDL_free(names);
    return filled;
}

bool saves_put(const SavedGame *save, int place)
{
    Found found;
    bool done;

    done = read_file(save->path, &found) && save->index < found.count && store(place, &found.list[save->index]);
    free(found.list);
    return done;
}

static char console_file[1300];
static uint8_t known[SAVE_PLACES][PLACE];
static SDL_Time known_time;

void saves_to_console(const char *console_dir)
{
    static const UCHAR key[16];
    static Place place;
    static uint8_t data[GAME_FILE + SIGNATURE];
    uint8_t meta[64] = { 0xFF, 0xFE };
    char where[1200], path[1300], text[32];
    size_t length = 2;
    bool any = false;
    SDL_PathInfo info;

    SDL_snprintf(where, sizeof where, "%s/UDATA/41560018/%s", console_dir, disc->save_folder);
    SDL_snprintf(console_file, sizeof console_file, "%s/save.dat", where);
    for (int i = 0; i < SAVE_PLACES; i++) {
        memset(known[i], 0, PLACE);
        known[i][EMPTY_FLAG] = 1;
        if (read_place(i, &place, NULL, 0)) {
            memcpy(known[i], place.bytes, PLACE);
            any = true;
        }
        memcpy(data + FIRST_PLACE + PLACE * i, known[i], PLACE);
    }
    if (!any) {
        SDL_RemovePath(console_file);
        return;
    }
    put_word(data + 4, SDL_crc32(0, disc->save_version, strlen(disc->save_version)));
    put_word(data, 0);
    put_word(data, SDL_crc32(0, data, GAME_FILE));
    /* Our kernel gives the game a key of zeros. */
    xbox_XcHMAC(key, sizeof key, data, GAME_FILE, NULL, 0, data + GAME_FILE);

    /* XAPI knows the saved game by this name, in UTF-16 behind a byte order mark. */
    SDL_snprintf(text, sizeof text, "Name=%s\r\n", disc->save_name);
    for (const char *c = text; *c; length += 2) {
        const Uint32 letter = SDL_StepUTF8(&c, NULL);

        meta[length] = (uint8_t)letter;
        meta[length + 1] = (uint8_t)(letter >> 8);
    }
    SDL_snprintf(path, sizeof path, "%s/SaveMeta.xbx", where);
    if (SDL_CreateDirectory(where) && write_file(path, (const void *const[]){ meta }, &length, 1)
        && write_file(console_file, (const void *const[]){ data }, (const size_t[]){ sizeof data }, 1)
        && SDL_GetPathInfo(console_file, &info))
        known_time = info.modify_time;
}

void saves_from_console(void)
{
    static Place place;
    SDL_PathInfo info;
    size_t size;
    uint8_t *data;

    if (!SDL_GetPathInfo(console_file, &info) || info.modify_time == known_time)
        return;
    data = SDL_LoadFile(console_file, &size);
    if (!data || !is_game_file(data, size)) {
        SDL_free(data);
        return;
    }
    known_time = info.modify_time;
    for (int i = 0; i < SAVE_PLACES; i++) {
        const uint8_t *bytes = data + FIRST_PLACE + PLACE * i;

        if (!memcmp(bytes, known[i], PLACE))
            continue;
        memcpy(known[i], bytes, PLACE);
        if (is_empty(bytes))
            continue;
        memset(&place, 0, sizeof place);
        memcpy(place.bytes, bytes, PLACE);
        place.saved = info.modify_time;
        if (store(i, &place))
            fprintf(stderr, "[SAVES] place %d saved\n", i + 1);
    }
    SDL_free(data);
}
