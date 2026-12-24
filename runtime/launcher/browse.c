#include "browse.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define SEPARATOR '\\'
#else
#define SEPARATOR '/'
#endif

#include "../log.h"

/* As many signs as the post has room for. */
enum { MOST_PLACES = 8, PATIENCE = 300 };

typedef struct {
    int number;                 /* of the request it answers */
    BrowseKind kind;
    int place;
    char folder[1024];
    char left[256];             /* the folder that was left by going up */
    BrowseEntry *entries;
    int count, room;
    bool failed;
} Listing;

static BrowsePlace places[MOST_PLACES];
static int place_count;
static char only[1024];
static SDL_Mutex *lock;                 /* for `arrived` */
static Listing *arrived, *shown;
static SDL_AtomicInt wanted;            /* the newest request; older ones end */
static Listing asked;                   /* what it is for, without entries */
static Uint64 asked_at;
static struct {
    char place[1024], folder[1024];
} last[2];

static void let_go(Listing *listing)
{
    if (listing)
        free(listing->entries);
    free(listing);
}

/* Without a box that asks for a disk when a drive is empty. */
static void ask_quietly(void)
{
#ifdef _WIN32
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, NULL);
#endif
}

static bool is_hidden(const char *path, const char *name)
{
#ifdef _WIN32
    WCHAR wide[1300];
    DWORD about;

    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, SDL_arraysize(wide)))
        return true;
    about = GetFileAttributesW(wide);
    if (about != INVALID_FILE_ATTRIBUTES && about & FILE_ATTRIBUTE_HIDDEN)
        return true;
#else
    (void)path;
#endif
    return name[0] == '.';
}

static bool fits(BrowseKind kind, const char *name)
{
    static const char *const endings[2][5] = { { ".iso", ".xiso" }, { ".sav", ".dat", ".ps2", ".psu" } };
    const char *ending = strrchr(name, '.');

    for (int i = 0; ending && endings[kind][i]; i++)
        if (!SDL_strcasecmp(ending, endings[kind][i]))
            return true;
    /* A file from a PlayStation 2 has no ending. */
    return kind == BROWSE_SAVES && !SDL_strncasecmp(name, "PitfallSave", 11);
}

static SDL_EnumerationResult SDLCALL take(void *data, const char *folder, const char *name)
{
    Listing *listing = data;
    BrowseEntry *entry;
    SDL_PathInfo info;
    char path[1300];

    if (SDL_GetAtomicInt(&wanted) != listing->number)
        return SDL_ENUM_FAILURE;
    if (SDL_snprintf(path, sizeof path, "%s%s", folder, name) >= (int)sizeof path || strlen(name) >= sizeof entry->name
        || !SDL_GetPathInfo(path, &info) || is_hidden(path, name)
        || (info.type != SDL_PATHTYPE_DIRECTORY && !fits(listing->kind, name)))
        return SDL_ENUM_CONTINUE;
    if (listing->count == listing->room) {
        const int room = listing->room ? 2 * listing->room : 64;
        BrowseEntry *more = realloc(listing->entries, room * sizeof *more);

        if (!more)
            return SDL_ENUM_FAILURE;
        listing->entries = more;
        listing->room = room;
    }
    entry = &listing->entries[listing->count++];
    SDL_strlcpy(entry->name, name, sizeof entry->name);
    entry->folder = info.type == SDL_PATHTYPE_DIRECTORY;
    entry->size = (Sint64)info.size;
    entry->changed = info.modify_time;
    return SDL_ENUM_CONTINUE;
}

static int SDLCALL compare(const void *one, const void *other)
{
    const BrowseEntry *a = one, *b = other;

    return a->folder != b->folder ? a->folder - b->folder : SDL_strcasecmp(a->name, b->name);
}

static int SDLCALL read_folder(void *data)
{
    Listing *listing = data, *late = listing;

    ask_quietly();
    listing->failed = !SDL_EnumerateDirectory(listing->folder, take, listing);
    if (listing->failed && SDL_GetAtomicInt(&wanted) == listing->number)
        log_line(LOG_WARN, "launcher", "cannot read %s: %s", listing->folder, SDL_GetError());
    if (listing->count)
        SDL_qsort(listing->entries, listing->count, sizeof *listing->entries, compare);
    SDL_LockMutex(lock);
    if (SDL_GetAtomicInt(&wanted) == listing->number) {
        late = arrived;
        arrived = listing;
    }
    SDL_UnlockMutex(lock);
    let_go(late);
    return 0;
}

static void ask(void)
{
    Listing *listing = malloc(sizeof *listing);
    SDL_Thread *thread;

    asked.number = SDL_AddAtomicInt(&wanted, 1) + 1;
    asked_at = SDL_GetTicks();
    SDL_strlcpy(last[asked.kind].folder, asked.folder, sizeof last[0].folder);
    SDL_strlcpy(last[asked.kind].place, places[asked.place].path, sizeof last[0].place);
    if (!listing)
        return;
    *listing = asked;
    thread = SDL_CreateThread(read_folder, "folder", listing);
    if (thread)
        SDL_DetachThread(thread);
    else
        read_folder(listing);
}

static void add_place(BrowseStart start, const char *path, const char *name)
{
    BrowsePlace *place = &places[place_count];
    size_t length;

    if (!path || !path[0] || place_count == MOST_PLACES)
        return;
    SDL_strlcpy(place->path, path, sizeof place->path - 1);
    length = strlen(place->path);
    if (place->path[length - 1] != SEPARATOR && place->path[length - 1] != '/') {
        place->path[length] = SEPARATOR;
        place->path[length + 1] = 0;
    }
    for (int i = 0; i < place_count; i++)
        if (!strcmp(places[i].path, place->path))
            return;
    place->start = start;
    SDL_strlcpy(place->name, name, sizeof place->name);
    place_count++;
}

#ifdef _WIN32
static void add_drives(void)
{
    const DWORD drives = GetLogicalDrives();
    DWORD before;

    SetThreadErrorMode(SEM_FAILCRITICALERRORS, &before);
    for (int i = 0; i < 26; i++) {
        char path[] = "A:\\", name[] = "A:";
        UINT type;

        path[0] = name[0] = (char)('A' + i);
        type = drives & 1u << i ? GetDriveTypeA(path) : DRIVE_NO_ROOT_DIR;
        /* A card reader has a letter without a card too. */
        if (type == DRIVE_FIXED || type == DRIVE_REMOTE || (type == DRIVE_REMOVABLE && SDL_GetPathInfo(path, NULL)))
            add_place(BROWSE_DRIVE, path, name);
    }
    SetThreadErrorMode(before, NULL);
}
#else
static SDL_EnumerationResult SDLCALL add_drive(void *user, const char *folder, const char *name)
{
    SDL_PathInfo info;
    char path[1024];

    SDL_snprintf(path, sizeof path, "%s%s", folder, name);
    if (name[0] != '.' && strcmp(name, user) && SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
        add_place(BROWSE_DRIVE, path, name);
    return SDL_ENUM_CONTINUE;
}

/* Where the systems put what is plugged in, for one user or for all. */
static void add_drives(void)
{
    static const char *const folders[] = { "/run/media/", "/media/", "/mnt/", "/Volumes/" };
    const char *user = SDL_getenv("USER") ? SDL_getenv("USER") : "";
    char own[300];

    add_place(BROWSE_HOME, SDL_GetUserFolder(SDL_FOLDER_HOME), "");
    /* Before the drives, or many of them could push it off the post. */
    add_place(BROWSE_COMPUTER, "/", "");
    for (size_t i = 0; i < SDL_arraysize(folders); i++) {
        SDL_snprintf(own, sizeof own, "%s%s/", folders[i], user);
        if (user[0])
            SDL_EnumerateDirectory(own, add_drive, (void *)user);
        SDL_EnumerateDirectory(folders[i], add_drive, (void *)user);
    }
}
#endif

#ifdef __ANDROID__
/* A memory card or a stick has a folder named after its number. */
static SDL_EnumerationResult SDLCALL add_card(void *unused, const char *folder, const char *name)
{
    char path[1024];

    (void)unused;
    SDL_snprintf(path, sizeof path, "%s%s", folder, name);
    if (strlen(name) == 9 && name[4] == '-')
        add_place(BROWSE_DRIVE, path, name);
    return SDL_ENUM_CONTINUE;
}
#endif

static void find_places(void)
{
    place_count = 0;
    if (only[0]) {
        add_place(BROWSE_DOWNLOADS, only, "");
        return;
    }
#ifdef __ANDROID__
    add_place(BROWSE_DOWNLOADS, "/storage/emulated/0/Download", "");
    add_place(BROWSE_DOCUMENTS, "/storage/emulated/0/Documents", "");
    add_place(BROWSE_COMPUTER, "/storage/emulated/0", "");
    SDL_EnumerateDirectory("/storage", add_card, NULL);
    return;
#endif
    add_place(BROWSE_DOWNLOADS, SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS), "");
    add_place(BROWSE_DESKTOP, SDL_GetUserFolder(SDL_FOLDER_DESKTOP), "");
    add_place(BROWSE_DOCUMENTS, SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS), "");
    add_drives();
}

void browse_open(BrowseKind kind)
{
    if (!lock)
        lock = SDL_CreateMutex();
    find_places();
    let_go(shown);
    shown = NULL;
    asked = (Listing){ .kind = kind };
    SDL_strlcpy(asked.folder, places[0].path, sizeof asked.folder);
    for (int i = 0; i < place_count; i++)
        if (!strcmp(places[i].path, last[kind].place)) {
            asked.place = i;
            SDL_strlcpy(asked.folder, last[kind].folder, sizeof asked.folder);
        }
    ask();
}

int browse_places(void)
{
    return place_count;
}

const BrowsePlace *browse_place(int number)
{
    return &places[number];
}

int browse_at(void)
{
    return asked.place;
}

void browse_go(int place)
{
    asked.place = place;
    asked.left[0] = 0;
    SDL_strlcpy(asked.folder, places[place].path, sizeof asked.folder);
    ask();
}

void browse_into(int entry)
{
    const char end[] = { SEPARATOR, 0 };

    if (strlen(shown->folder) + strlen(shown->entries[entry].name) + 2 > sizeof asked.folder)
        return;
    asked.left[0] = 0;
    SDL_strlcpy(asked.folder, shown->folder, sizeof asked.folder);
    SDL_strlcat(asked.folder, shown->entries[entry].name, sizeof asked.folder);
    SDL_strlcat(asked.folder, end, sizeof asked.folder);
    ask();
}

/* Where the last name in a folder's path begins. */
static size_t name_in(const char *folder)
{
    size_t at = strlen(folder);

    if (at)
        at--;
    while (at && folder[at - 1] != SEPARATOR && folder[at - 1] != '/')
        at--;
    return at;
}

bool browse_up(void)
{
    const size_t at = name_in(asked.folder);

    if (!at || strlen(asked.folder) <= strlen(places[asked.place].path))
        return false;
    SDL_strlcpy(asked.left, asked.folder + at, sizeof asked.left);
    asked.left[strlen(asked.left) - 1] = 0;
    asked.folder[at] = 0;
    ask();
    return true;
}

bool browse_arrived(int *left)
{
    Listing *next;

    SDL_LockMutex(lock);
    next = arrived;
    arrived = NULL;
    SDL_UnlockMutex(lock);
    if (next && next->number != asked.number) {
        let_go(next);
        next = NULL;
    }
    if (!next)
        return false;
    let_go(shown);
    shown = next;
    *left = -1;
    for (int i = 0; next->left[0] && i < next->count; i++)
        if (next->entries[i].folder && !strcmp(next->entries[i].name, next->left))
            *left = i;
    return true;
}

bool browse_waits(void)
{
    return (!shown || shown->number != asked.number) && SDL_GetTicks() - asked_at > PATIENCE;
}

bool browse_failed(void)
{
    return shown && shown->failed;
}

int browse_count(void)
{
    return shown ? shown->count : -1;
}

const BrowseEntry *browse_entry(int number)
{
    return &shown->entries[number];
}

const char *browse_folder(void)
{
    return shown ? shown->folder : asked.folder;
}

const char *browse_name(void)
{
    static char name[256];
    const char *folder = browse_folder();

    name[0] = 0;
    if (strlen(folder) > strlen(places[shown ? shown->place : asked.place].path)) {
        SDL_strlcpy(name, folder + name_in(folder), sizeof name);
        name[strlen(name) - 1] = 0;
    }
    return name;
}

void browse_only(const char *path)
{
    SDL_strlcpy(only, path, sizeof only);
#ifdef _WIN32
    for (char *at = only; *at; at++)
        if (*at == '/')
            *at = SEPARATOR;
#endif
}
