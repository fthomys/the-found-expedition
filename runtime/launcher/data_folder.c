#include "data_folder.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <SDL3/SDL.h>

#include "../android.h"
#include "../log.h"

static char offered[1024], now[1024];
static bool lost, holds, asked_access;
static FolderState state;
static SDL_Thread *thread;
static SDL_AtomicInt moved;     /* 0 while it works, then 1, or -1 when something stayed behind */

static const char *note(void)
{
    static char path[1100];

    SDL_snprintf(path, sizeof path, "%s/data-folder.txt", SDL_GetAndroidInternalStoragePath());
    return path;
}

static void in_app(char *folder, size_t room)
{
    SDL_snprintf(folder, room, "%s/user", SDL_GetAndroidInternalStoragePath());
}

static bool is_in_app(const char *folder)
{
    const char *app = SDL_GetAndroidInternalStoragePath();

    return !strncmp(folder, app, strlen(app));
}

static bool can_write(const char *folder)
{
    return (is_in_app(folder) || android_has_access()) && SDL_CreateDirectory(folder) && !access(folder, W_OK);
}

static void read_note(char *folder, size_t room)
{
    char *text = SDL_LoadFile(note(), NULL);

    SDL_strlcpy(folder, text ? text : "", room);
    SDL_free(text);
}

bool data_folder_known(char *folder, size_t room)
{
    read_note(folder, room);
    return folder[0] && can_write(folder);
}

static SDL_EnumerationResult SDLCALL any(void *found, const char *folder, const char *name)
{
    (void)folder;
    (void)name;
    *(bool *)found = true;
    return SDL_ENUM_SUCCESS;
}

static bool is_empty(const char *folder)
{
    bool found = false;

    SDL_EnumerateDirectory(folder, any, &found);
    return !found;
}

/* One of ours from before, such as from an app that was removed: what is in it counts again. */
static bool is_ours(const char *folder)
{
    static const char *const signs[] = { "settings.ini", "the-found-expedition.log", "Saved games" };
    char path[1200];

    for (size_t i = 0; i < SDL_arraysize(signs); i++) {
        SDL_snprintf(path, sizeof path, "%s/%s", folder, signs[i]);
        if (SDL_GetPathInfo(path, NULL))
            return true;
    }
    return false;
}

void data_folder_ask(const char *folder)
{
    char saves[1100];

    SDL_strlcpy(now, folder, sizeof now);
    read_note(offered, sizeof offered);
    lost = offered[0] && !can_write(offered);
    if (!offered[0] || is_in_app(offered))
        android_usual_folder(offered, sizeof offered);
    /* The settings and the log of the first minute are nothing to tell anybody about. */
    SDL_snprintf(saves, sizeof saves, "%s/Saved games", now);
    holds = SDL_GetPathInfo(saves, NULL);
    asked_access = false;
    state = FOLDER_ASKS;
}

const char *data_folder(void)
{
    return offered;
}

bool data_folder_lost(void)
{
    return lost;
}

bool data_folder_holds(void)
{
    return holds;
}

/* Keeps the time, which the list of the saved games shows. */
static bool copy_file(const char *from, const char *to, const struct stat *about)
{
    const struct timespec times[2] = { about->st_atim, about->st_mtim };
    char draft[1400];

    SDL_snprintf(draft, sizeof draft, "%s.new", to);
    if (!SDL_CopyFile(from, draft) || utimensat(AT_FDCWD, draft, times, 0) || rename(draft, to)) {
        remove(draft);
        return false;
    }
    return true;
}

typedef struct {
    const char *to;
    bool whole;
} Move;

static bool move_all(const char *from, const char *to);

/* What the new folder has already stays, and so does its namesake in the old one. */
static SDL_EnumerationResult SDLCALL move_one(void *data, const char *folder, const char *name)
{
    Move *move = data;
    char from[1300], to[1300];
    struct stat about;

    SDL_snprintf(from, sizeof from, "%s%s", folder, name);
    SDL_snprintf(to, sizeof to, "%s/%s", move->to, name);
    if (lstat(from, &about)) {
        move->whole = false;
    } else if (S_ISDIR(about.st_mode)) {
        move->whole &= move_all(from, to);
    } else if (!SDL_GetPathInfo(to, NULL) && !(copy_file(from, to, &about) && !unlink(from))) {
        log_line(LOG_WARN, "launcher", "cannot move %s to %s: %s", from, to, strerror(errno));
        move->whole = false;
    }
    return SDL_ENUM_CONTINUE;
}

static bool move_all(const char *from, const char *to)
{
    Move move = { to, true };

    if (!SDL_CreateDirectory(to) || !SDL_EnumerateDirectory(from, move_one, &move))
        return false;
    rmdir(from);
    return move.whole;
}

static int SDLCALL work(void *unused)
{
    (void)unused;
    SDL_SetAtomicInt(&moved, move_all(now, offered) ? 1 : -1);
    return 0;
}

static void begin_move(void)
{
    if (!strcmp(now, offered)) {
        SDL_SetAtomicInt(&moved, 1);
        state = FOLDER_MOVES;
        return;
    }
    SDL_SetAtomicInt(&moved, 0);
    thread = SDL_CreateThread(work, "data folder", NULL);
    state = thread ? FOLDER_MOVES : FOLDER_FAILED;
}

void data_folder_use(void)
{
    if (!android_has_access()) {
        asked_access = true;
        state = FOLDER_AWAY;
        android_ask_access();
    } else if (!SDL_CreateDirectory(offered)) {
        log_line(LOG_ERROR, "launcher", "cannot make %s: %s", offered, SDL_GetError());
        state = FOLDER_FAILED;
    } else if (strcmp(now, offered) && !is_empty(offered) && !is_ours(offered)) {
        state = FOLDER_TAKEN;
    } else {
        begin_move();
    }
}

void data_folder_pick(void)
{
    asked_access = false;
    state = FOLDER_AWAY;
    android_pick_folder();
}

void data_folder_keep_in_app(void)
{
    in_app(offered, sizeof offered);
    begin_move();
}

/* The new place is noted only once everything is there. */
static FolderState end_move(void)
{
    if (thread)
        SDL_WaitThread(thread, NULL);
    thread = NULL;
    if (SDL_GetAtomicInt(&moved) < 0 || !SDL_SaveFile(note(), offered, strlen(offered)))
        return FOLDER_FAILED;
    log_line(LOG_INFO, "launcher", "the data folder is %s now", offered);
    return FOLDER_READY;
}

FolderState data_folder_state(void)
{
    char path[1024];
    bool elsewhere;

    if (state == FOLDER_MOVES && SDL_GetAtomicInt(&moved))
        state = end_move();
    /* It may have been asked for before Android ended the launcher and started it again. */
    if ((state == FOLDER_AWAY || state == FOLDER_ASKS) && android_folder_picked(path, sizeof path, &elsewhere)) {
        state = elsewhere ? FOLDER_ELSEWHERE : FOLDER_ASKS;
        if (path[0]) {
            SDL_strlcpy(offered, path, sizeof offered);
            lost = false;
            data_folder_use();
        }
        return state;
    }
    if (state == FOLDER_AWAY && asked_access) {
        /* Android says nothing when the player comes back from there: the window is in front again. */
        if (android_has_access())
            data_folder_use();
        else if (SDL_GetKeyboardFocus())
            state = FOLDER_NO_ACCESS;
    }
    return state;
}
