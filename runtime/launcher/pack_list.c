#include "pack_list.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "../log.h"
#include "../packs.h"
#include "remaster.h"
#include "system_tools.h"

enum { MOST = 32, DEPTH = 5 /* folders in a pack are searched to four levels */ };

static PackEntry packs[MOST];
static int count;
static char user[1024], game[1200];
static bool has_disc;
static SDL_Mutex *lock;         /* for `packs` */
static SDL_Thread *thread;
static SDL_AtomicInt stop, deleting, gone;

typedef struct {
    int depth, pictures;
    Sint64 bytes;
} Files;

static SDL_EnumerationResult SDLCALL count_file(void *data, const char *folder, const char *name)
{
    const size_t length = strlen(name);
    Files *files = data;
    SDL_PathInfo info;
    char path[1700];

    SDL_snprintf(path, sizeof path, "%s%s", folder, name);
    if (SDL_GetAtomicInt(&stop))
        return SDL_ENUM_FAILURE;
    if (!SDL_GetPathInfo(path, &info))
        return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY && files->depth < DEPTH) {
        files->depth++;
        SDL_EnumerateDirectory(path, count_file, files);
        files->depth--;
    } else if (info.type == SDL_PATHTYPE_FILE) {
        files->bytes += (Sint64)info.size;
        files->pictures += length > 4 && !SDL_strcasecmp(name + length - 4, ".png");
    }
    return SDL_ENUM_CONTINUE;
}

static void folder_of(char *path, size_t room, const char *name)
{
    SDL_snprintf(path, room, "%s/Texture packs/%s", user, name);
}

static int SDLCALL count_all(void *unused)
{
    (void)unused;
    for (int i = 0; i < count && !SDL_GetAtomicInt(&stop); i++) {
        Files files = { 0 };
        int missing = 0, older = 0;
        char path[1300];

        folder_of(path, sizeof path, packs[i].name);
        SDL_EnumerateDirectory(path, count_file, &files);
        if (packs[i].model >= 0 && has_disc)
            remaster_compare(packs[i].model, user, game, &stop, &missing, &older);
        SDL_LockMutex(lock);
        packs[i].pictures = files.pictures;
        packs[i].bytes = files.bytes;
        packs[i].missing = missing;
        packs[i].older = older;
        packs[i].counted = !SDL_GetAtomicInt(&stop);
        SDL_UnlockMutex(lock);
    }
    return 0;
}

/* Counting ends at once, deleting when it is through. */
static void wait_for_thread(void)
{
    SDL_SetAtomicInt(&stop, 1);
    SDL_WaitThread(thread, NULL);
    thread = NULL;
    SDL_SetAtomicInt(&stop, 0);
}

void pack_list_open(const char *user_dir, const char *game_dir)
{
    if (!lock)
        lock = SDL_CreateMutex();
    wait_for_thread();
    SDL_strlcpy(user, user_dir, sizeof user);
    has_disc = game_dir != NULL;
    SDL_strlcpy(game, game_dir ? game_dir : "", sizeof game);
    packs_look(user_dir);
    memset(packs, 0, sizeof packs);
    count = 0;
    for (int i = 0; i < packs_choices() && count < MOST; i++)
        if (packs_name(i)) {
            SDL_strlcpy(packs[count].name, packs_name(i), sizeof packs[count].name);
            packs[count].model = remaster_model_of(packs_name(i));
            count++;
        }
    if (count)
        thread = SDL_CreateThread(count_all, "packs", NULL);
}

int pack_list_count(void)
{
    return count;
}

bool pack_list_get(int number, PackEntry *entry)
{
    if (number < 0 || number >= count)
        return false;
    SDL_LockMutex(lock);
    *entry = packs[number];
    SDL_UnlockMutex(lock);
    return true;
}

static int SDLCALL delete_one(void *data)
{
    char path[1300];

    folder_of(path, sizeof path, data);
    remove_tree(path);
    SDL_SetAtomicInt(&gone, !SDL_GetPathInfo(path, NULL));
    log_line(SDL_GetAtomicInt(&gone) ? LOG_INFO : LOG_WARN, "launcher", "texture pack %s: %s", (const char *)data,
             SDL_GetAtomicInt(&gone) ? "deleted" : "not all of it could be deleted");
    SDL_SetAtomicInt(&deleting, 0);
    return 0;
}

void pack_list_delete(int number)
{
    /* An empty name would be the folder of all packs. */
    if (number < 0 || number >= count || !packs[number].name[0] || pack_list_deleting())
        return;
    wait_for_thread();
    SDL_SetAtomicInt(&gone, 0);
    SDL_SetAtomicInt(&deleting, 1);
    thread = SDL_CreateThread(delete_one, "delete pack", packs[number].name);
    if (!thread)
        SDL_SetAtomicInt(&deleting, 0);
}

bool pack_list_deleting(void)
{
    return SDL_GetAtomicInt(&deleting) != 0;
}

bool pack_list_deleted(void)
{
    return SDL_GetAtomicInt(&gone) != 0;
}

void pack_list_close(void)
{
    wait_for_thread();
}
