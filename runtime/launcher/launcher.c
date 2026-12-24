#include "launcher.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#ifdef _WIN32
#include <windows.h>
#endif

#include "../disc.h"
#include "../gpu/gpu.h"
#include "../gpu/texture_packs.h"
#include "../keys.h"
#include "../library_host.h"
#include "../log.h"
#include "../packs.h"
#include "../pad_buttons.h"
#include "../saves.h"
#include "../settings.h"
#include "../version.h"
#include "boards.h"
#include "browse.h"
#include "pack_list.h"
#include "pads.h"
#ifdef __ANDROID__
#include "../android.h"
#include "data_folder.h"
#endif
#include "remaster.h"
#include "texts.h"
#include "ui.h"
#include "update.h"

#define DISCORD "https://discord.gg/8hA4rgVzBG"
#define GITHUB "https://github.com/fthomys/the-found-expedition"

typedef enum {
    PAGE_WELCOME, PAGE_MAIN, PAGE_PREPARE, PAGE_ERROR, PAGE_TOOLS, PAGE_SETTINGS, PAGE_SAVES, PAGE_PICK, PAGE_UPDATE,
    PAGE_TEXTURES, PAGE_REMASTER, PAGE_PACKS, PAGE_PACK, PAGE_DELETE_PACK, PAGE_FILES,
    PAGE_KEYS, PAGE_DATA
} Page;

static const char *const texts[2][T_COUNT] = {
#define IN_ENGLISH(id, english, german) english,
#define IN_GERMAN(id, english, german) german,
    { LAUNCHER_TEXTS(IN_ENGLISH) },
    { LAUNCHER_TEXTS(IN_GERMAN) },
};
static const LauncherText disc_names[DISCS] = { T_GERMANY, T_EUROPE, T_USA, T_FRANCE };
static const LauncherText disc_languages[LANGUAGES] = { T_IN_ENGLISH, T_IN_GERMAN, T_IN_FRENCH };

static Page page;
static int settings_page;       /* of settings_pages[], the tab that is open */
static int german;
static char home_dir[1024], user_dir[1024], translator[1100];
static bool installed[DISCS];
static int chosen = -1;
static struct {
    LauncherText text;
    int code;
    /* What exactly, as the log has it; may be empty. */
    char detail[400];
} failure;

/* A program of ours that runs in the background, and the name its output has in the log. */
typedef struct {
    SDL_Process *process;
    SDL_IOStream *output;
    const char *name;
    LogSource log;
    char line[2048];
    size_t length;
} Child;

static Child preparing, game;
/* On Android the game is an activity instead. */
static bool game_away;
static struct {
    LauncherText step;
    float done;
    int seconds;
    int disc;
    char error[32], detail[400];
    bool finished, cancelled, again;
    Uint64 finished_at;
} progress;

/* The dialog may answer on a thread of its own. */
static SDL_Mutex *answer_lock;
static char answer[2048];
static bool answered;
/* What was asked for: a saved game, or else a disc image. */
static bool wants_save;

static const char *tr(LauncherText text)
{
#ifdef __ANDROID__
    text = text == T_WELCOME_TIME ? T_WELCOME_TIME_PHONE : text == T_COMPILE ? T_COMPILE_PHONE
           : text == T_COMPUTER ? T_THIS_DEVICE : text;
#endif
    return texts[german][text];
}

static const char *path_in(const char *folder, const char *name)
{
    static char path[1200];

    SDL_snprintf(path, sizeof path, "%s/%s", folder, name);
    return path;
}

static bool exists(const char *path)
{
    return SDL_GetPathInfo(path, NULL);
}

static void choose_language(void)
{
    SDL_Locale **locales;

    german = setting(SETTING_LANGUAGE) == 2;
    if (setting(SETTING_LANGUAGE))
        return;
    locales = SDL_GetPreferredLocales(NULL);
    german = locales && locales[0] && !strcmp(locales[0]->language, "de");
    SDL_free(locales);
}

static const char *library_of(int disc_index)
{
    static char path[1200];

    SDL_snprintf(path, sizeof path, "%s/gen/%s/game" LIBRARY_SUFFIX, home_dir, discs[disc_index]->name);
    return path;
}

static const char *folder_of(int disc_index)
{
    static char path[1200];

    SDL_snprintf(path, sizeof path, "%s/orig/%s", home_dir, discs[disc_index]->name);
    return path;
}

/* The one played last, else one in the launcher's language, else any. */
static int suits(int disc_index)
{
    return disc_index == setting(SETTING_DISC) - 1 ? 2 : discs[disc_index]->language == (german ? GERMAN : ENGLISH);
}

static bool all_installed(void)
{
    for (int i = 0; i < DISCS; i++)
        if (!installed[i])
            return false;
    return true;
}

static SavedGame places[SAVE_PLACES], choices[100];
static bool filled[SAVE_PLACES];

/* The place that was saved last, -1 when all are empty. */
static int newest_save(void)
{
    int newest = -1;

    for (int i = 0; i < SAVE_PLACES; i++)
        if (filled[i] && (newest < 0 || places[i].saved > places[newest].saved))
            newest = i;
    return newest;
}

static void look_at_saves(void)
{
    saves_open(user_dir, chosen < 0 ? "" : folder_of(chosen));
    for (int i = 0; i < SAVE_PLACES; i++)
        filled[i] = saves_at(i, &places[i]);
}

static void find_discs(void)
{
    chosen = -1;
    for (int i = 0; i < DISCS; i++) {
        installed[i] = exists(library_of(i)) && exists(path_in(folder_of(i), "default.xbe"));
        if (installed[i] && (chosen < 0 || suits(i) > suits(chosen)))
            chosen = i;
    }
    look_at_saves();
    page = chosen < 0 ? PAGE_WELCOME : PAGE_MAIN;
}

/* The package has the translator in a folder beside the program, a checkout beside it. */
#ifdef __ANDROID__
/* A program may only be started from the folder Android unpacked it into, and what it reads needs paths. */
static void find_tools(void)
{
    const char *folder = android_unpack_translator();

    translator[0] = 0;
    if (!folder) {
        log_line(LOG_ERROR, "launcher", "the translator could not be unpacked");
        return;
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "FE_TRANSLATOR", folder, true);
    SDL_snprintf(translator, sizeof translator, "%s/librecomp.so", android_program_folder());
    log_line(LOG_INFO, "launcher", "translator %s, its files in %s", translator, folder);
}
#else
static void find_tools(void)
{
    const char *base = SDL_GetBasePath();
    const char *places[] = { "translator/bin/", "../Resources/translator/bin/", "" };
#ifdef _WIN32
    const char *name = "recomp.exe";
#else
    const char *name = "recomp";
#endif

    translator[0] = 0;
    log_line(LOG_INFO, "launcher", "program folder %s", base ? base : "unknown");
    for (size_t i = 0; base && i < SDL_arraysize(places); i++) {
        char path[1100];

        SDL_snprintf(path, sizeof path, "%s%s%s", base, places[i], name);
        if (!exists(path)) {
            log_line(LOG_DEBUG, "launcher", "no translator at %s", path);
            continue;
        }
        SDL_strlcpy(translator, path, sizeof translator);
        log_line(LOG_INFO, "launcher", "translator %s", translator);
        return;
    }
}
#endif

static void fail(LauncherText text, int code, const char *detail)
{
    char shown[512];

    failure.text = text;
    failure.code = code;
    SDL_strlcpy(failure.detail, detail ? detail : "", sizeof failure.detail);
    SDL_snprintf(shown, sizeof shown, texts[0][text], code);
    log_line(LOG_ERROR, "launcher", "error page: %s %s", shown, failure.detail);
    page = PAGE_ERROR;
}

/* `input` is a file for its standard input, or NULL for a pipe from here. */
static bool start(Child *child, const char *const *arguments, const char *name, bool hidden, SDL_IOStream *input)
{
    SDL_PropertiesID properties = SDL_CreateProperties();
    char command[2048] = "";

    for (int i = 0; arguments[i]; i++) {
        SDL_strlcat(command, i ? " \"" : "\"", sizeof command);
        SDL_strlcat(command, arguments[i], sizeof command);
        SDL_strlcat(command, "\"", sizeof command);
    }
    log_line(LOG_INFO, "launcher", "start %s", command);

#ifdef _WIN32
    /* The translator is a console program and would open a window. Its exit code is lost with this. */
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, hidden);
#else
    (void)hidden;
#endif
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, input ? SDL_PROCESS_STDIO_REDIRECT : SDL_PROCESS_STDIO_APP);
    if (input)
        SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_POINTER, input);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    memset(child, 0, sizeof *child);
    child->process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    child->name = name;
    if (!child->process) {
        log_line(LOG_ERROR, "launcher", "cannot start %s: %s", arguments[0], SDL_GetError());
        return false;
    }
    child->output = SDL_GetProcessOutput(child->process);
    return true;
}

static void read_output(Child *child, void (*take)(const char *line))
{
    char part[4096];
    size_t size;

    while (child->output && (size = SDL_ReadIO(child->output, part, sizeof part)) > 0) {
        for (size_t i = 0; i < size; i++) {
            if (part[i] == '\n' || part[i] == '\r') {
                child->line[child->length] = 0;
                if (child->length && strncmp(child->line, "@progress ", 10))
                    log_printed(&child->log, child->name, child->line);
                if (take && child->length)
                    take(child->line);
                child->length = 0;
            } else if (child->length + 1 < sizeof child->line) {
                child->line[child->length++] = part[i];
            }
        }
    }
}

/* True once, when the program has ended. */
static bool ended(Child *child, void (*take)(const char *line), int *code)
{
    if (!child->process)
        return false;
    read_output(child, take);
    if (!SDL_WaitProcess(child->process, false, code))
        return false;
    read_output(child, take);
    log_line(*code ? LOG_WARN : LOG_INFO, "launcher", "%s ended with %d", child->name, *code);
    SDL_DestroyProcess(child->process);
    memset(child, 0, sizeof *child);
    return true;
}

static int disc_index(const char *name)
{
    for (int i = 0; i < DISCS; i++)
        if (!strcmp(discs[i]->name, name))
            return i;
    return -1;
}

static LauncherText step_text(const char *step)
{
    if (!strcmp(step, "read"))
        return T_READ;
    if (!strcmp(step, "unpack"))
        return T_UNPACK;
    if (!strcmp(step, "recomp") || !strcmp(step, "arrange"))
        return T_TRANSLATE;
    return strcmp(step, "compile") ? T_ANALYSE : T_COMPILE;
}

/* A line of recomp prepare. */
static void take_progress(const char *line)
{
    char word[32];
    float done;
    int seconds;

    if (sscanf(line, "@progress %f %d", &done, &seconds) == 2) {
        progress.done = SDL_max(progress.done, done);
        progress.seconds = seconds;
    } else if (sscanf(line, "@step %31s", word) == 1) {
        progress.step = step_text(word);
    } else if (sscanf(line, "@disc %31s", word) == 1) {
        progress.disc = disc_index(word);
    } else if (sscanf(line, "@error %31s", word) == 1) {
        SDL_strlcpy(progress.error, word, sizeof progress.error);
        line += SDL_min(strlen(line), 7 + strlen(word) + 1);
        SDL_strlcpy(progress.detail, line, sizeof progress.detail);
    } else if (!strncmp(line, "@done ", 6)) {
        progress.finished = true;
        progress.finished_at = SDL_GetTicks();
    }
}

/* A line of the game, whose notebook changes the same settings. */
/* The game's window is there, or it was started without waiting for us. */
static bool game_open;

static void take_game(const char *line)
{
    if (!strcmp(line, "[WINDOW] open"))
        game_open = true;
    if (strstr(line, "[SETTINGS] log-level = "))
        settings_load(user_dir);
}

/* From a disc image, or once more for a disc that is there when `image` is NULL. */
static void prepare(const char *image, int disc)
{
    const char *arguments[12] = { translator, "prepare" };
    SDL_IOStream *input = NULL;
    bool started;
    int count = 2;

    memset(&progress, 0, sizeof progress);
    progress.disc = disc;
    progress.seconds = -1;
    progress.step = image ? T_READ : T_ANALYSE;
    progress.again = !image;
#ifdef __ANDROID__
    /* What was picked has no path, so the translator gets it as an open file. */
    if (image && !strncmp(image, "content:", 8)) {
        input = SDL_IOFromFile(image, "rb");
        if (!input) {
            fail(T_NO_FILE, 0, SDL_GetError());
            return;
        }
        image = "-";
    }
#endif
    if (image) {
        arguments[count++] = image;
    } else {
        arguments[count++] = "--again";
        arguments[count++] = discs[disc]->name;
    }
    arguments[count++] = "--home";
    arguments[count++] = home_dir;
    arguments[count++] = "--watch";
    started = translator[0] && start(&preparing, arguments, "prepare", true, input);
    if (input)
        SDL_CloseIO(input);
    if (!started) {
        char missing[1200];

        SDL_snprintf(missing, sizeof missing, tr(T_MISSING), translator[0] ? translator : "translator/bin/recomp");
        fail(T_NO_TOOLS, 0, missing);
        return;
    }
    page = PAGE_PREPARE;
}

/* The game runs in the same program. In a Mac app the folder SDL names is Resources. */
static const char *own_program(void)
{
#ifdef _WIN32
    const char *name = "the-found-expedition.exe";
#else
    const char *name = "the-found-expedition";
#endif
    static char path[1200];

    SDL_snprintf(path, sizeof path, "%s%s", SDL_GetBasePath(), name);
    if (!exists(path))
        SDL_snprintf(path, sizeof path, "%s../MacOS/%s", SDL_GetBasePath(), name);
    return path;
}

static bool start_game(const char *const *more, int count)
{
    char folder[1200], library[1200];
    const char *arguments[8 + 64] = { own_program(), "--game", folder, "--library", library, "--user-dir", user_dir };

    SDL_strlcpy(folder, folder_of(chosen), sizeof folder);
    SDL_strlcpy(library, library_of(chosen), sizeof library);
    for (int i = 0; i < count && i < 64; i++)
        arguments[7 + i] = more[i];
    setting_change(SETTING_DISC, chosen + 1);
#ifdef __ANDROID__
    game_away = true;
    log_line(LOG_INFO, "launcher", "start the game: %s", folder);
    android_start_game(arguments + 1);
    return true;
#else
    return start(&game, arguments, "game", false, NULL);
#endif
}

static bool game_runs(void)
{
    return game.process || game_away;
}

static bool game_ended(int *code)
{
#ifdef __ANDROID__
    /* Also when Android ended the launcher while the game ran. */
    if (!android_game_ended(code))
        return false;
    game_away = false;
    log_line(*code ? LOG_WARN : LOG_INFO, "launcher", "game ended with %d", *code);
    return true;
#else
    return ended(&game, take_game, code);
#endif
}

/* When the way down to the cross begins, which is seen while the game starts. The table comes to rest before. */
enum { REST = 160 };
static Uint64 diving;
/* Since when it is over and dark. The game loads meanwhile and opens its window when it is told to; on a slow computer
 * the dark lasts until then, but not longer than this. */
enum { LONGEST_DARK = 20000 };
static Uint64 dark;
/* How much of the way on the map is red in the next picture. */
static float way = 1;
/* Where a card leaves all of it in view. */
enum { BELOW_WAY = 540 };

static void hide_for_game(void)
{
    SDL_HideWindow(ui_window());
    ui_rest();
}

static void play(void)
{
    static const char *const wait[] = { "--wait" };
#ifdef __ANDROID__
    /* Its activity covers ours at once. */
    const bool dive = false;
#else
    const bool dive = ui_moves();
#endif

    game_open = false;
    dark = 0;
    if (!start_game(wait, dive))
        fail(T_GAME_FAILED, -1, own_program());
    else if (dive)
        diving = SDL_GetTicks() + REST;
    else
        hide_for_game();
}

/* It ends by itself, with all it started, and what it had finished stays. */
static void stop_preparing(void)
{
    SDL_IOStream *input = preparing.process ? SDL_GetProcessInput(preparing.process) : NULL;

    if (input)
        SDL_CloseIO(input);
#ifdef __ANDROID__
    /* Its input may be the disc instead of us. */
    else if (preparing.process)
        SDL_KillProcess(preparing.process, false);
#endif
}

static void let_game_begin(void)
{
    SDL_IOStream *input = SDL_GetProcessInput(game.process);

#ifdef _WIN32
    /* Its window may come to the front, as ours is there now. */
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    if (!input || SDL_WriteIO(input, "\n", 1) != 1 || !SDL_FlushIO(input))
        log_line(LOG_WARN, "launcher", "the game cannot be told to begin: %s", SDL_GetError());
}

/* True once, when the translator has ended. One that is done but stays is ended: its work is whole. */
static bool preparing_ended(void)
{
    enum { PATIENCE = 3000 };
    int code;

    if (ended(&preparing, take_progress, &code))
        return true;
    if (preparing.process && progress.finished && SDL_GetTicks() - progress.finished_at > PATIENCE) {
        log_line(LOG_WARN, "launcher", "prepare is done and does not end, ending it");
        progress.finished_at = SDL_GetTicks();
        stop_preparing();
    }
    return false;
}

/* How long it still takes, in words. */
static const char *still_to_go(void)
{
    static char text[96];

    if (progress.seconds >= 90)
        SDL_snprintf(text, sizeof text, tr(T_MINUTES), (progress.seconds + 30) / 60);
    else
        SDL_strlcpy(text, progress.seconds < 0 ? "" : tr(progress.seconds >= 45 ? T_MINUTE : T_SECONDS), sizeof text);
    return text;
}

#ifdef __ANDROID__
/* The screen stays on meanwhile, and what the player sees of the app while it is away says how far it is. */
static void show_work(void)
{
    static bool shown;
    static Uint64 told;
    char text[160];

    if (!preparing.process) {
        if (shown) {
            android_end_work();
            SDL_EnableScreenSaver();
        }
        shown = false;
        return;
    }
    if (shown && SDL_GetTicks() - told < 1000)
        return;
    if (!shown)
        SDL_DisableScreenSaver();
    shown = true;
    told = SDL_GetTicks();
    SDL_snprintf(text, sizeof text, "%s%s%s", tr(progress.step), still_to_go()[0] ? ", " : "", still_to_go());
    android_show_work(tr(T_PREPARING), text, progress.done);
}
#endif

static void follow_children(void)
{
    /* The game runs with a library that was just made again. */
    static bool made_again;
    int code;

    if (preparing_ended()) {
        if (progress.cancelled)
            find_discs();
        else if (!strcmp(progress.error, "no-file"))
            fail(T_NO_FILE, 0, NULL);
        else if (!strcmp(progress.error, "not-a-disc"))
            fail(T_NOT_A_DISC, 0, NULL);
        else if (!strcmp(progress.error, "unknown-disc"))
            fail(T_UNKNOWN_DISC, 0, NULL);
        else if (!strcmp(progress.error, "no-space"))
            fail(T_NO_SPACE, 0, NULL);
        else if (!progress.finished)
            fail(T_PREPARE_FAILED, 0, progress.detail);
        else {
            setting_change(SETTING_DISC, progress.disc + 1);
            find_discs();
            /* Play was pressed before the disc had to be prepared again. */
            made_again = progress.again && chosen == progress.disc;
            if (made_again)
                play();
        }
    }
    if (game_ended(&code)) {
        /* F11 and the notebook in the game change the same settings. */
        settings_load(user_dir);
        look_at_saves();
        diving = 0;
        ui_wake();
        if (!SDL_getenv("FE_HIDE_WINDOW")) {
            SDL_ShowWindow(ui_window());
            SDL_RaiseWindow(ui_window());
        }
        if (code == EXIT_LIBRARY && !made_again)
            prepare(NULL, chosen);
        else if (code)
            fail(T_GAME_FAILED, code, NULL);
        made_again = false;
    }
}

static void SDLCALL take_answer(void *data, const char *const *files, int filter)
{
    (void)data;
    (void)filter;
    if (!files || !files[0])
        return;
    SDL_LockMutex(answer_lock);
    SDL_strlcpy(answer, files[0], sizeof answer);
    answered = true;
    SDL_UnlockMutex(answer_lock);
}

/* The system's, for who has it and a mouse: a console's desktop may have none. */
static void open_file_window(void)
{
#ifdef __ANDROID__
    android_pick_file(wants_save);
#else
    /* SDL reads them until the dialog answers. */
    static SDL_DialogFileFilter filters[2];
    const bool save = wants_save;

    filters[save] = save ? (SDL_DialogFileFilter){ tr(T_SAVES_FILES), "sav;dat;ps2;psu" }
                         : (SDL_DialogFileFilter){ tr(T_IMAGES), "iso;xiso" };
    /* The first one is shown, and a PitfallSave1 has no ending. */
    filters[!save] = (SDL_DialogFileFilter){ tr(T_ALL_FILES), "*" };
    SDL_ShowOpenFileDialog(take_answer, NULL, ui_window(), filters, 2, NULL, false);
#endif
}

static char script_answer[2048];
/* The page the files were asked for on, and which part of a long folder is shown. */
static Page files_from;
static int files_part;

static void ask_for_file(bool save)
{
    const char *const given[] = { script_answer, NULL };

    wants_save = save;
    if (script_answer[0]) {
        take_answer(NULL, given, 0);
        return;
    }
#ifdef __ANDROID__
    /* Without the access an app sees none of the player's files but those they pick there. */
    if (!android_has_access()) {
        open_file_window();
        return;
    }
#endif
    if (page != PAGE_ERROR)
        files_from = page;
    browse_open(save ? BROWSE_SAVES : BROWSE_DISCS);
    files_part = 0;
    page = PAGE_FILES;
}

static void ask_for_image(void)
{
    ask_for_file(false);
}

static int choice_count, first_choice;
static bool choosing_backup;
/* The one that is to be put into a place, or none. */
static const SavedGame *picked;

static void open_saves(void)
{
    look_at_saves();
    picked = NULL;
    page = PAGE_SAVES;
}

static void open_backups(void)
{
    choice_count = saves_backups(choices, SDL_arraysize(choices));
    first_choice = 0;
    choosing_backup = true;
    page = PAGE_PICK;
}

static void look_into(const char *path)
{
    choice_count = saves_in_file(path, choices, SDL_arraysize(choices));
    first_choice = 0;
    choosing_backup = false;
    if (choice_count > 0)
        page = PAGE_PICK;
    else
        fail(choice_count ? T_NO_FILE : T_NO_SAVES, 0, NULL);
}

#ifdef __ANDROID__
/* What was picked has an address instead of a path: a saved game is small enough to copy. */
static const char *copy_of(const char *address)
{
    static char path[1100];
    size_t size;
    void *data;

    if (strncmp(address, "content:", 8))
        return address;
    data = SDL_LoadFile(address, &size);

    SDL_snprintf(path, sizeof path, "%s/picked", home_dir);
    if (!data || !SDL_SaveFile(path, data, size))
        log_line(LOG_WARN, "launcher", "cannot copy %s: %s", address, SDL_GetError());
    SDL_free(data);
    return path;
}
#endif

static void take_file(const char *path)
{
#ifdef __ANDROID__
    if (wants_save)
        path = copy_of(path);
#endif
    if (wants_save)
        look_into(path);
    else if (!preparing.process)
        prepare(path, -1);
}

static void follow_dialog(void)
{
    char image[sizeof answer];
    bool ready;

    SDL_LockMutex(answer_lock);
    ready = answered;
    answered = false;
    SDL_strlcpy(image, answer, sizeof image);
    SDL_UnlockMutex(answer_lock);
#ifdef __ANDROID__
    ready |= android_file_picked(image, sizeof image, &wants_save);
#endif
    if (ready)
        take_file(image);
}

static void open_page(const char *url)
{
    if (!SDL_OpenURL(url))
        log_line(LOG_WARN, "launcher", "cannot open %s: %s", url, SDL_GetError());
}

static void open_folder(const char *path)
{
    char url[1300];

    SDL_CreateDirectory(path);
    SDL_snprintf(url, sizeof url, "file:///%s", path[0] == '/' ? path + 1 : path);
    if (!SDL_OpenURL(url))
        log_line(LOG_WARN, "launcher", "cannot open %s: %s", path, SDL_GetError());
}

static void open_log(void)
{
    const char *path = log_path();
    char url[1300];

    SDL_snprintf(url, sizeof url, "file:///%s", path[0] == '/' ? path + 1 : path);
    if (!SDL_OpenURL(url))
        log_line(LOG_WARN, "launcher", "cannot open %s: %s", path, SDL_GetError());
}

static bool leaves(LauncherText text)
{
    return boards_back(tr(text)) || ui_asked(UI_BACK);
}

static void draw_offer(void)
{
    if (update_state() != UPDATE_OFFERED)
        return;
    if (ui_telegram(tr(T_INSTALL))) {
        update_start(home_dir, user_dir);
        if (update_state() == UPDATE_LOADING)
            page = PAGE_UPDATE;
    }
    ui_sized(FONT_HEAD, 78, 60, 93, INK_THIN, tr(T_NEW_VERSION));
    ui_sized(FONT_STEP, 58, 62, 224, INK_THIN, update_version());
    ui_line(56, 440, 60 + ui_sized(FONT_HEAD, 88, 56, 384, INK_PAINT, tr(T_INSTALL)), 438, 9, INK_PAINT);
}

/* The pages about the texture packs, and the one that is looked at there. */
static int pack_shown = -1, first_pack;
/* Its upscaler is a program from elsewhere, which Android starts none of. A pack made on a computer works. */
#ifdef __ANDROID__
static const bool can_remaster = false;
#else
static const bool can_remaster = true;
#endif
/* Where the remaster was asked for. */
static Page remaster_from = PAGE_TEXTURES;

static void open_packs(void)
{
    pack_list_open(user_dir, chosen >= 0 && installed[chosen] ? folder_of(chosen) : NULL);
    pack_shown = -1;
    page = PAGE_PACKS;
}

/* The remaster's pack from an older version that the game draws, -1 when there is none. */
static int older_pack(void)
{
    const int packs = setting(SETTING_ORIGINAL_PICTURE) || !can_remaster ? 0 : setting(SETTING_TEXTURE_PACKS);

    for (int i = 0; packs && i < REMASTER_MODELS; i++)
        if ((packs == TEXTURE_PACKS_ALL || packs == texture_pack_key(remaster_pack(i)))
            && remaster_pack_is_older(i, user_dir))
            return i;
    return -1;
}

static void draw_older_pack(float x, float middle)
{
    static Uint64 looked;
    static int older = -1;
    PackEntry pack;

    /* Not in every frame: it looks into files. */
    if (!looked || SDL_GetTicks() - looked > 1000) {
        looked = SDL_GetTicks();
        older = older_pack();
    }
    if (older < 0)
        return;
    ui_slip(x, middle, 0, 1.3f);
    if (!ui_entry(FONT_NOTE, 0, 0, tr(T_OLDER_PACK)))
        return;
    open_packs();
    for (int i = 0; pack_list_get(i, &pack); i++)
        if (pack.model == older) {
            pack_shown = i;
            page = PAGE_PACK;
        }
}

static void choose_disc(int i)
{
    chosen = i;
    setting_change(SETTING_DISC, i + 1);
    look_at_saves();
}

/* The stamps in the passport, one for each disc. On its paper: the middle and the turn. On the stage: the
 * middle, the size and the turn of the ring around it. */
static const struct { float x, y, degrees; UiInk ink; float at_x, at_y, w, h, turn; } stamps[DISCS] = {
    { 484, 314, -7, INK_STAMP_RED, 170, 645, 164, 78, -8 }, { 464, 868, 9, INK_STAMP_BLUE, 150, 752, 146, 104, -8 },
    { 1406, 352, 5, INK_STAMP_GREEN, 400, 622, 176, 82, -4 }, { 1416, 890, -8, INK_STAMP_VIOLET, 406, 720, 190, 82, -10 }
};

/* How much of a place's photo is to be seen. It develops when something is saved there. */
static float developed(int place)
{
    enum { SECONDS = 3 };
    static float share[SAVE_PLACES];
    static bool known;
    const float passed = ui_passed();

    for (int i = 0; !known && i < SAVE_PLACES; i++)
        share[i] = filled[i];
    known = true;
    share[place] = !filled[place] ? 0 : passed < 0 ? 1 : SDL_min(1.0f, share[place] + passed / SECONDS);
    if (share[place] > 0 && share[place] < 1)
        ui_stir();
    return share[place];
}

/* What is on the papers whatever page is open: the stamps, and how much of the photos is to be seen. */
static void draw_lasting(void)
{
    for (int i = 0; i < DISCS; i++) {
        const SDL_FRect part = { i % 2 * 0.5f, i / 2 * 0.5f, 0.5f, 0.5f };

        if (!installed[i] || !ui_paper(PAPER_PASSPORT, 1900, 1300))
            continue;
        ui_slip(stamps[i].x, stamps[i].y, stamps[i].degrees, 1);
        ui_print(SHEET_STAMPS, &part, -380, -280, 760, 560, stamps[i].ink);
    }
    for (int i = 0; i < SAVE_PLACES; i++)
        if (ui_paper((TablePaper)(PAPER_PHOTO_0 + i), 100, 100))
            ui_undeveloped(-1.5f, -1.5f, 103, 103, developed(i));
    ui_flat();
}

/* A straight line in dashes, as many as fit, with the same room at both ends. */
static void draw_dashes(float x, float y, float half, bool down, UiInk ink)
{
    enum { DASH = 40, GAP = 27 };
    const int count = (int)((2 * half + GAP) / (DASH + GAP));

    for (int i = 0; i < count; i++) {
        const float at = (DASH + GAP) * (i - count / 2.0f) + GAP / 2.0f;

        ui_line(down ? x : x + at, down ? y + at : y, down ? x : x + at + DASH, down ? y + at + DASH : y, 10, ink);
    }
}

/* Where the next stamp goes: its frame in dashes, as printed in the passport for it. */
static void draw_empty_place(int place, bool pointed)
{
    enum { HALF_W = 318, HALF_H = 196, CORNER = 14, PLUS = 34, LETTERS = 44 };
    const UiInk ink = pointed ? INK_RED : INK_FADED;
    const char *label = tr(T_ADD);
    const float wide = ui_text_width(FONT_STEP, label) / LETTERS, size = SDL_min(92.0f, 520 / wide);

    if (!ui_paper(PAPER_PASSPORT, 1900, 1300))
        return;
    ui_slip(stamps[place].x, stamps[place].y, stamps[place].degrees, 1);
    for (int side = -1; side < 2; side += 2) {
        draw_dashes(0, side * HALF_H, HALF_W - CORNER, false, ink);
        draw_dashes(side * HALF_W, 0, HALF_H - CORNER, true, ink);
    }
    ui_line(-PLUS, -62, PLUS, -62, 12, ink);
    ui_line(0, -62 - PLUS, 0, -62 + PLUS, 12, ink);
    ui_sized(FONT_STEP, size, -wide * size / 2, 72, pointed ? INK_RED : INK_THIN, label);
}

/* A stamp to choose for each disc that is ready, and the empty place of the next one. */
static void draw_passport(void)
{
    bool offered = false;

    for (int i = 0; i < DISCS; i++) {
        const float w = stamps[i].w, h = stamps[i].h;
        bool pointed;

        if (!installed[i] && offered)
            continue;
        if (!ui_beside(PAPER_PASSPORT))
            return;
        if (ui_area(stamps[i].at_x - w / 2, stamps[i].at_y - h / 2, w, h, tr(installed[i] ? disc_names[i] : T_ADD), &pointed)) {
            if (installed[i])
                choose_disc(i);
            else
                ask_for_image();
        }
        if (pointed)
            ui_light(THING_DISCS);
        if (!installed[i]) {
            offered = true;
            draw_empty_place(i, pointed);
        } else if (i == chosen) {
            ui_slip(stamps[i].at_x, stamps[i].at_y, stamps[i].turn, 1);
            ui_ring(0, 0, 0.47f * (w + 26), 0.45f * (h + 26), 6, INK_RING);
        }
    }
    ui_flat();
}

static void date_text(SDL_Time time, char *text, size_t room)
{
    SDL_DateTime at;

    text[0] = 0;
    if (!time || !SDL_TimeToDateTime(time, &at, true))
        return;
    if (german)
        SDL_snprintf(text, room, "%d.%d.%04d, %02d:%02d", at.day, at.month, at.year, at.hour, at.minute);
    else
        SDL_snprintf(text, room, "%04d-%02d-%02d, %02d:%02d", at.year, at.month, at.day, at.hour, at.minute);
}

/* What of a saved game is told in one line. */
static void save_line(const SavedGame *save, bool with_date, char *text, size_t room)
{
    char date[64];

    SDL_snprintf(text, room, tr(T_SAVE_DETAILS), save->percent, save->hours, save->minutes);
    date_text(save->saved, date, sizeof date);
    if (with_date && date[0]) {
        SDL_strlcat(text, ", ", room);
        SDL_strlcat(text, date, room);
    }
}

/* The page of the notebook with the disc, Play and the newest saved game. */
static void draw_right_page(void)
{
    const int newest = newest_save();
    char line[128];

    if (!ui_paper(PAPER_RIGHT_PAGE, 760, 720))
        return;
    ui_sized(FONT_STEP, 44, 60, 72, INK_THIN, tr(T_DISCS));
    ui_sized(FONT_STEP, 70, 58, 159, INK, tr(disc_names[chosen]));
    ui_sized(FONT_PLAY, 172, 46, 321, INK_PAINT, tr(T_PLAY));
    ui_line(52, 424, 660, 421, 11, INK_PAINT);
    if (newest >= 0) {
        SDL_snprintf(line, sizeof line, "%d  %s", newest + 1, places[newest].title[0] ? places[newest].title : tr(T_UNKNOWN_LEVEL));
        ui_sized(FONT_STEP, 44, 60, 499, INK_THIN, line);
        save_line(&places[newest], false, line, sizeof line);
        ui_sized(FONT_STEP, 44, 60, 568, INK_THIN, line);
    }
    if (update_state() != UPDATE_OFFERED)
        draw_older_pack(60, 650);
}

/* What is written on the papers while no page lies over them. */
static void draw_papers(void)
{
    const char *discord = tr(T_DISCORD), *gap = strchr(discord, ' ');
    char first[32];

    if (ui_paper(PAPER_LEFT_PAGE, 760, 720)) {
        ui_sized(FONT_STEP, 43, 62, 263, INK_THIN, tr(T_RECOMPILATION));
        ui_sized(FONT_STEP, 43, 62, 331, INK_THIN, "Pitfall: The Lost Expedition (Xbox)");
    }
    if (!ui_paper(PAPER_POSTCARD, 760, 456))
        return;
    if (gap && ui_text_width(FONT_STEP, discord) * 76 / 44 > 330) {
        SDL_snprintf(first, sizeof first, "%.*s", (int)(gap - discord), discord);
        ui_sized(FONT_STEP, 76, 40, 126, INK_BLUE, first);
        ui_sized(FONT_STEP, 76, 40, 210, INK_BLUE, gap + 1);
    } else {
        ui_sized(FONT_STEP, 76, 40, 126, INK_BLUE, discord);
    }
    ui_flat();
}

static void draw_build(void)
{
    char build[160];

    version_short_line(build, sizeof build);
    ui_near(STAGE_W / 2.0f, 1057);
    ui_text(FONT_SMALL, STAGE_W / 2.0f - ui_text_width(FONT_SMALL, build) / 2, 1057, INK_WHITE, build);
}

/* The lamp goes out before the window closes. */
static Uint64 leaving;

static void open_settings(int which)
{
    page = PAGE_SETTINGS;
    settings_page = which;
    packs_look(user_dir);
}

enum {
    SETTINGS_DISPLAY, SETTINGS_GRAPHICS, SETTINGS_EFFECTS, SETTINGS_SOUND, SETTINGS_CONTROLS, SETTINGS_GAME, SETTINGS_CHEATS,
    SETTINGS_SYSTEM
};

/* The things on the table, each of which leads to its page. */
static void draw_things(void)
{
    if (ui_thing(THING_SOUND, tr(T_SOUND), 330, 338, -3))
        open_settings(SETTINGS_SOUND);
    if (ui_thing(THING_PICTURE, tr(T_ON_GRAPHICS), 1484, 462, 3))
        open_settings(SETTINGS_GRAPHICS);
    if (ui_thing(THING_SETTINGS, tr(T_SETTINGS), 1786, 449, -2))
        open_settings(SETTINGS_DISPLAY);
    if (ui_thing(THING_CONTROLS, tr(T_CONTROLS), page == PAGE_WELCOME ? 500.0f : 588.0f, page == PAGE_WELCOME ? 470.0f : 503.0f, -2))
        open_settings(SETTINGS_CONTROLS);
    if (ui_thing(THING_SAVES, tr(T_SAVES), 1640, 795, -4))
        open_saves();
    if (ui_thing(THING_TOOLS, tr(T_TOOLS), 1600, 170, 3))
        page = PAGE_TOOLS;
    if (ui_thing(THING_DISCORD, tr(T_DISCORD), 0, 0, 0))
        open_page(DISCORD);
    if (ui_thing(THING_GITHUB, "GitHub", 0, 0, 0))
        open_page(GITHUB);
    /* Only Escape: the last of many presses to go back on a controller should not quit. */
    if (ui_thing(THING_QUIT, tr(T_QUIT), 1131, 308, -2) || ui_key(SDLK_ESCAPE))
        leaving = SDL_GetTicks();
}

static void draw_welcome(void)
{
    float y = 0;

    draw_papers();
    draw_offer();
    ui_card(430, 550);
    ui_text(FONT_HEAD, 0, y + 22, INK, tr(T_WELCOME));
    y += 62;
    y += ui_paragraph(FONT_TEXT, 0, y, NOTE_W, INK, tr(T_WELCOME_TEXT)) + 14;
    y += ui_paragraph(FONT_SMALL, 0, y, NOTE_W, INK_PENCIL, tr(T_WELCOME_TIME));
#ifdef __ANDROID__
    if (android_is_weak())
        y += 10 + ui_paragraph(FONT_SMALL, 0, y + 10, NOTE_W, INK_RED, tr(T_WEAK_PHONE));
#endif
    y += 38;
    if (ui_entry(FONT_HEAD, 0, y, tr(T_CHOOSE)))
        ask_for_image();
    ui_line(-2, y + 30, ui_text_width(FONT_HEAD, tr(T_CHOOSE)) + 4, y + 28, 6, INK_RED);
    if (ui_entry(FONT_ENTRY, 0, y + 76, tr(T_LANGUAGE))) {
        setting_change(SETTING_LANGUAGE, german ? 1 : 2);
        choose_language();
    }
    ui_flat();
    draw_things();
    draw_build();
}

static void draw_main(void)
{
    bool plays;

    draw_papers();
    /* Before the notebook what lies on it, so that an entry there goes first. */
    draw_right_page();
    draw_offer();
    plays = ui_thing(THING_PLAY, tr(T_PLAY), 0, 0, 0);
    draw_passport();
    ui_tag(tr(T_DISCS), 300, 512, -4, false, true);
    draw_things();
    draw_build();
    if (page == PAGE_MAIN && !leaving && (plays || ui_key(SDLK_RETURN) || ui_asked(UI_PLAY)))
        play();
}

/* The way on the map shows how far something is, and a sign at its end says it. */
static void draw_way(float done)
{
    char now[16], all[16];

    done = SDL_clamp(done, 0.0f, 1.0f);
    way = WAY_BEGIN + (1 - WAY_BEGIN) * done;
    SDL_snprintf(now, sizeof now, tr(T_PERCENT), (int)(100 * done));
    SDL_snprintf(all, sizeof all, tr(T_PERCENT), 100);
    ui_way_sign(now, all);
}

static void draw_update(void)
{
    const UpdateState state = update_state();
    int loaded, all;
    char text[96];

    draw_papers();
    if (state == UPDATE_LOADING)
        draw_way(update_progress(&loaded, &all));
    ui_card(BELOW_WAY, 480);
    ui_text(FONT_HEAD, 0, 22, INK, tr(T_NEW_VERSION));
    ui_text(FONT_SMALL, 0, 72, INK_PENCIL, update_version());
    ui_text(FONT_STEP, 0, 136, INK_RED, tr(state == UPDATE_LOADING ? T_LOADING : T_INSTALLING));
    if (state == UPDATE_LOADING) {
        SDL_snprintf(text, sizeof text, tr(T_MEGABYTES), loaded, all);
        ui_text(FONT_NOTE, 0, 195, INK, text);
    }
    ui_paragraph(FONT_SMALL, 0, 228, NOTE_W, INK_PENCIL, tr(T_STARTS_AGAIN));
    ui_disabled(state != UPDATE_LOADING);
    if (ui_entry(FONT_TAB, 0, 360, tr(T_CANCEL)) || ui_key(SDLK_ESCAPE))
        update_cancel();
    ui_disabled(false);
}

/* What is said about the setting that was pointed at last. */
static LauncherText hint = T_COUNT;

static int option(LauncherText caption, LauncherText about, const char *value, int at, int steps)
{
    bool pointed;
    const int step = boards_option(tr(caption), value, at, steps, &pointed);

    if (pointed || hint == T_COUNT)
        hint = about;
    return step;
}

/* A setting with a list of values, which starts again at its end. */
static void list(LauncherText caption, LauncherText about, SettingId id, const int *values, int count,
                 const char *value)
{
    int at = 0, step;

    while (at < count - 1 && values[at] < setting(id))
        at++;
    step = option(caption, about, value, at, count);
    if (step)
        setting_change(id, values[(at + step + count) % count]);
}

/* One whose values are 0, 1 and so on, each with a name. */
static void named(LauncherText caption, LauncherText about, SettingId id, const LauncherText *names, int count)
{
    static const int values[] = { 0, 1, 2, 3, 4, 5 };

    list(caption, about, id, values, count, tr(names[SDL_clamp(setting(id), 0, count - 1)]));
}

static void switched(LauncherText caption, LauncherText about, SettingId id)
{
    static const LauncherText names[] = { T_OFF, T_ON };

    named(caption, about, id, names, 2);
}

static const char *times(int value)
{
    static char text[16];

    SDL_snprintf(text, sizeof text, "%dx", value);
    return value > 1 ? text : tr(T_OFF);
}

static void window_option(void)
{
    const SDL_DisplayMode *screen = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(ui_window()));
    const bool wide = setting(SETTING_WIDESCREEN) && !setting(SETTING_ORIGINAL_PICTURE);
    const int height = 480 * setting(SETTING_WINDOW_SIZE);
    int values[8], count = 0;
    char text[32];

    for (int i = 1; i <= 8; i++)
        if (i == 1 || !screen || 480 * i <= screen->h * (screen->pixel_density > 0 ? screen->pixel_density : 1))
            values[count++] = i;
    SDL_snprintf(text, sizeof text, "%d x %d", wide ? height * 16 / 9 : height * 4 / 3, height);
    list(T_WINDOW_SIZE, T_WINDOW_SIZE_HINT, SETTING_WINDOW_SIZE, values, count, text);
}

/* Only what works here, and nothing at all where there is no choice. */
static void graphics_option(void)
{
    static const char *const names[] = { NULL, "Vulkan", "DirectX 12" };
    static int values[3], count;

    if (!count) {
        count = 1;
        if (gpu_works("vulkan"))
            values[count++] = 1;
        if (gpu_works("direct3d12"))
            values[count++] = 2;
    }
    if (count > 2)
        list(T_GRAPHICS, T_GRAPHICS_HINT, SETTING_GRAPHICS, values, count,
             setting(SETTING_GRAPHICS) ? names[setting(SETTING_GRAPHICS)] : tr(T_AUTOMATIC));
}

static void updates_option(void)
{
    static const int channels[] = { UPDATES_OFF, UPDATES_STABLE, UPDATES_NIGHTLY };
    static const LauncherText names[] = { T_OFF, T_STABLE, T_NIGHTLY };
    const int at = update_channel() - UPDATES_OFF;
    const int step = option(T_UPDATES, T_UPDATES_HINT, tr(names[at]), at, 3);

    if (step) {
        setting_change(SETTING_UPDATES, channels[(at + step + 3) % 3]);
        update_look(user_dir);
    }
}

static void frame_rate_option(void)
{
    static const int rates[] = { 0, 60, 120, 144, 240, FRAME_RATE_UNLIMITED };
    const int rate = setting(SETTING_FRAME_RATE);
    char text[16];

    SDL_snprintf(text, sizeof text, "%d", rate);
    list(T_FRAMES, T_FRAMES_HINT, SETTING_FRAME_RATE, rates, SDL_arraysize(rates),
         !rate ? tr(T_ORIGINAL) : rate == FRAME_RATE_UNLIMITED ? tr(T_UNLIMITED) : text);
}

static void packs_option(void)
{
    const int now = packs_choice(), count = packs_choices();
    const int step = option(T_PACKS, T_PACKS_HINT, count == 1 ? tr(T_NO_PACKS) : packs_name(now) ? packs_name(now)
                            : tr(now ? T_ALL_PACKS : T_OFF), now, count);

    if (step)
        packs_choose((now + step + count) % count);
}

static void display_options(void)
{
#ifndef __ANDROID__
    static const LauncherText displays[] = { T_IN_WINDOW, T_BORDERLESS, T_WHOLE_SCREEN };

    named(T_DISPLAY, T_DISPLAY_HINT, SETTING_FULLSCREEN, displays, SDL_arraysize(displays));
    ui_disabled(setting(SETTING_FULLSCREEN));
    window_option();
    ui_disabled(false);
#endif
    frame_rate_option();
    switched(T_VSYNC, T_VSYNC_HINT, SETTING_VSYNC);
    ui_disabled(setting(SETTING_ORIGINAL_PICTURE));
    switched(T_WIDESCREEN, T_WIDESCREEN_HINT, SETTING_WIDESCREEN);
    ui_disabled(false);
    switched(T_FRAME_RATE, T_FRAME_RATE_HINT, SETTING_SHOW_FRAME_RATE);
    graphics_option();
}

static void graphics_options(void)
{
    static const LauncherText stages[] = { T_ORIGINAL, T_GOOD, T_BEST, T_OWN };
    static const LauncherText details[] = { T_NORMAL, T_DETAIL_MORE, T_DETAIL_MOST };
    static const int scales[] = { 0, 1, 2, 3, 4, 5, 6, 8 }, samples[] = { 1, 2, 4, 8 };
    static const int anisotropy[] = { 1, 2, 4, 8, 16 };
    const int stage = picture_stage();
    char lines[16];
    /* Custom is what the rows below make of it, not a step of its own. */
    const int step = option(T_PICTURE, T_PICTURE_HINT, tr(stages[stage]), stage, 3);

    if (step)
        picture_stage_change((PictureStage)(stage == PICTURE_OWN ? PICTURE_GOOD : (stage + step + 3) % 3));
    ui_disabled(stage == PICTURE_2004);
    SDL_snprintf(lines, sizeof lines, "%d", 480 * setting(SETTING_RENDER_SCALE));
    list(T_RESOLUTION, T_RESOLUTION_HINT, SETTING_RENDER_SCALE, scales, SDL_arraysize(scales),
         setting(SETTING_RENDER_SCALE) ? lines : tr(T_SCREEN));
    list(T_EDGES, T_EDGES_HINT, SETTING_ANTI_ALIASING, samples, SDL_arraysize(samples),
         times(setting(SETTING_ANTI_ALIASING)));
    list(T_TEXTURES, T_TEXTURES_HINT, SETTING_ANISOTROPY, anisotropy, SDL_arraysize(anisotropy),
         times(setting(SETTING_ANISOTROPY)));
    named(T_DETAIL, T_DETAIL_HINT, SETTING_DETAIL, details, SDL_arraysize(details));
    packs_option();
    ui_disabled(false);
}

static void effects_options(void)
{
    static const LauncherText sharpen[] = { T_OFF, T_LIGHT, T_STRONG }, bloom[] = { T_OFF, T_SOFT, T_STRONG };
    static const LauncherText colors[] = { T_NORMAL, T_RICHER, T_VIVID };

    ui_disabled(setting(SETTING_ORIGINAL_PICTURE));
    named(T_SHARPEN, T_SHARPEN_HINT, SETTING_SHARPEN, sharpen, SDL_arraysize(sharpen));
    named(T_BLOOM, T_BLOOM_HINT, SETTING_BLOOM, bloom, SDL_arraysize(bloom));
    named(T_COLORS, T_COLORS_HINT, SETTING_COLORS, colors, SDL_arraysize(colors));
    ui_disabled(false);
}

static void sound_options(void)
{
    static const LauncherText modes[] = { T_AUTOMATIC, T_STEREO, T_SURROUND, T_PRO_LOGIC, T_MONO };
    static const LauncherText reverbs[] = { T_OFF, T_OF_THE_PLACE, T_STRONG };

    named(T_SOUND_MODE, T_SOUND_MODE_HINT, SETTING_SOUND_MODE, modes, SDL_arraysize(modes));
    named(T_REVERB, T_REVERB_HINT, SETTING_REVERB, reverbs, SDL_arraysize(reverbs));
}

/* The pages behind "Keys and mouse". The acts of each, up to KEYS. */
enum { KEYS_MOVE, KEYS_ACT, KEYS_ITEMS, KEYS_HANDS, KEYS_MOUSE, KEYS_PAD, KEYS_PAD_ITEMS, KEYS_PAGES };
static const struct { LauncherText name, about; KeyAct acts[8]; } keys_pages[KEYS_PAGES] = {
    [KEYS_MOVE] = { T_KEYS_MOVE, T_KEYS_HINT, { KEY_FORWARD, KEY_BACK, KEY_LEFT, KEY_RIGHT, KEY_JUMP, KEY_CROUCH, KEY_SNEAK, KEYS } },
    [KEYS_ACT] = { T_KEYS_ACT, T_KEYS_HINT, { KEY_STRIKE, KEY_USE, KEY_RUN, KEY_LOOK, KEY_TURN_LEFT, KEY_TURN_RIGHT, KEYS } },
    [KEYS_ITEMS] = { T_KEYS_ITEMS, T_KEYS_ITEMS_HINT, { KEY_ITEM_UP, KEY_ITEM_RIGHT, KEY_ITEM_DOWN, KEY_ITEM_LEFT, KEY_ITEM_NEXT,
                                                        KEY_ITEM_BEFORE, KEY_ITEMS, KEYS } },
    [KEYS_HANDS] = { T_KEYS_HANDS, T_KEYS_HANDS_HINT, { KEY_HANDS_UP, KEY_HANDS_DOWN, KEY_HANDS_LEFT, KEY_HANDS_RIGHT, KEYS } },
    [KEYS_MOUSE] = { T_KEYS_MOUSE, T_MOUSE_CAMERA_HINT, { KEYS } },
    [KEYS_PAD] = { T_KEYS_PAD, T_KEYS_PAD_HINT, { KEYS } }, [KEYS_PAD_ITEMS] = { T_KEYS_PAD_ITEMS, T_KEYS_PAD_HINT, { KEYS } }
};
/* The first act of the second page of a controller. */
enum { PADS_FIRST_ITEM = PAD_FOR_TURN_LEFT };
static int keys_page;
static struct { KeyAct act; int which; bool on, pad; PadAct pad_act; } key_wait;

/* Before anything else gets it: the key that was asked for. */
static bool take_new_key(const SDL_Event *event)
{
    const int code = key_wait.pad ? 0 : key_pressed_by(event);
    const PadButton button = key_wait.pad ? pad_pressed_by(event) : PAD_BUTTONS;

    if (!key_wait.on)
        return false;
    if (event->type == SDL_EVENT_KEY_DOWN && event->key.scancode == SDL_SCANCODE_ESCAPE) {
        key_wait.on = false;
    } else if (button != PAD_BUTTONS) {
        pad_change(key_wait.pad_act, button);
        key_wait.on = false;
        return true;
    } else if (key_wait.pad && event->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        key_wait.on = false;
    } else if (code) {
        key_change(key_wait.act, key_wait.which, code == SDL_SCANCODE_DELETE ? 0 : code);
        key_wait.on = false;
    }
    return event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_MOUSE_BUTTON_DOWN || event->type == SDL_EVENT_MOUSE_WHEEL
           || event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
}

static const int disc_language[] = { ENGLISH, GERMAN };     /* by `german` */

/* The acts have their names in the letters of the game. */
static char *name_of_act(KeyAct act)
{
    const char *name = key_act_name(act, disc_language[german]);

    return SDL_iconv_string("UTF-8", "ISO-8859-1", name, strlen(name) + 1);
}

static void pad_option(PadAct act, ButtonStyle style)
{
    char *caption = name_of_act(pad_act_key(act));
    const bool waits = key_wait.on && key_wait.pad && key_wait.pad_act == act;
    const char *shown[2] = { NULL, waits ? tr(T_PRESS_BUTTON) : pad_name(pad_pressed(act), style, disc_language[german]) };
    bool pointed;

    if (boards_keys(caption ? caption : "", shown, waits ? 1 : -1, &pointed) >= 0) {
        key_wait.on = key_wait.pad = true;
        key_wait.pad_act = act;
    }
    SDL_free(caption);
}

/* True while a controller is there. */
static bool pad_options(bool items)
{
    ButtonStyle style = BUTTONS_XBOX;
    const bool there = pads_style(&style);

    ui_disabled(!there);
    for (int i = items ? PADS_FIRST_ITEM : 0; i < (items ? PAD_ACT_COUNT : PADS_FIRST_ITEM); i++)
        pad_option((PadAct)i, style);
    ui_disabled(pad_as_made());
    if (items && boards_link(BOARD_COUNT, tr(T_PAD_RESET), NULL, INK_CREAM))
        pad_reset();
    ui_disabled(false);
    return there;
}

static void key_option(KeyAct act)
{
    char *caption = name_of_act(act);
    const bool waits = key_wait.on && !key_wait.pad && key_wait.act == act;
    char names[2][64];
    const char *shown[2] = { names[0], names[1] };
    bool pointed;
    int which;

    for (int i = 0; i < 2; i++)
        key_name(names[i], sizeof names[i], key_of(act, i), disc_language[german]);
    if (waits)
        shown[key_wait.which] = tr(T_PRESS_KEY);
    which = boards_keys(caption ? caption : "", shown, waits ? key_wait.which : -1, &pointed);
    SDL_free(caption);
    if (which >= 0) {
        key_wait.act = act;
        key_wait.which = which;
        key_wait.on = true;
        key_wait.pad = false;
    }
}

static void mouse_options(void)
{
    static const int speeds[] = { 25, 50, 75, 100, 125, 150, 200, 300 }, seconds[] = { 0, 1, 2, 3, 5, 10 };
    static const LauncherText ways[] = { T_NORMAL, T_REVERSED };
    char text[32];

    switched(T_MOUSE_CAMERA, T_MOUSE_CAMERA_HINT, SETTING_MOUSE_CAMERA);
    ui_disabled(!setting(SETTING_MOUSE_CAMERA));
    SDL_snprintf(text, sizeof text, "%d %%", setting(SETTING_MOUSE_SPEED));
    list(T_MOUSE_SPEED, T_MOUSE_SPEED_HINT, SETTING_MOUSE_SPEED, speeds, SDL_arraysize(speeds), text);
    named(T_MOUSE_INVERT, T_MOUSE_INVERT_HINT, SETTING_MOUSE_INVERT, ways, SDL_arraysize(ways));
    SDL_snprintf(text, sizeof text, tr(T_AFTER_SECONDS), setting(SETTING_CAMERA_RETURN));
    list(T_CAMERA_RETURN, T_CAMERA_RETURN_HINT, SETTING_CAMERA_RETURN, seconds, SDL_arraysize(seconds),
         setting(SETTING_CAMERA_RETURN) ? text : tr(T_NEVER));
    ui_disabled(false);
}

static void draw_keys(void)
{
    const int shown = keys_page;
    bool there = true;

    boards_begin(tr(keys_pages[shown].name));
    if (shown == KEYS_PAD || shown == KEYS_PAD_ITEMS)
        there = pad_options(shown == KEYS_PAD_ITEMS);
    if (shown == KEYS_MOUSE)
        mouse_options();
    for (const KeyAct *act = keys_pages[shown].acts; *act != KEYS; act++)
        key_option(*act);
    boards_hint(tr(!there ? T_NO_CONTROLLER : shown == KEYS_MOUSE && hint != T_COUNT ? hint : keys_pages[shown].about));
    for (int i = 0; i < KEYS_PAGES; i++)
        if (boards_sign(tr(keys_pages[i].name), i == shown) && !key_wait.on) {
            keys_page = i;
            hint = T_COUNT;
        }
    if (leaves(T_BACK)) {
        if (!key_wait.on)
            page = PAGE_SETTINGS;
        key_wait.on = false;
    }
}

#ifdef __ANDROID__
static void touch_options(void)
{
    static const int sizes[] = { 70, 80, 90, 100, 110, 120, 130, 140 }, opacities[] = { 20, 30, 40, 50, 60, 70, 80, 90, 100 };
    static const int speeds[] = { 25, 50, 75, 100, 125, 150, 200, 300 };
    static const LauncherText hands[] = { T_TOUCH_RIGHT, T_TOUCH_LEFT };
    char text[16];

    SDL_snprintf(text, sizeof text, "%d %%", setting(SETTING_TOUCH_SIZE));
    list(T_TOUCH_SIZE, T_TOUCH_SIZE_HINT, SETTING_TOUCH_SIZE, sizes, SDL_arraysize(sizes), text);
    SDL_snprintf(text, sizeof text, "%d %%", setting(SETTING_TOUCH_OPACITY));
    list(T_TOUCH_OPACITY, T_TOUCH_OPACITY_HINT, SETTING_TOUCH_OPACITY, opacities, SDL_arraysize(opacities), text);
    SDL_snprintf(text, sizeof text, "%d %%", setting(SETTING_TOUCH_CAMERA));
    list(T_TOUCH_CAMERA, T_TOUCH_CAMERA_HINT, SETTING_TOUCH_CAMERA, speeds, SDL_arraysize(speeds), text);
    named(T_TOUCH_HAND, T_TOUCH_HAND_HINT, SETTING_TOUCH_FLIP, hands, SDL_arraysize(hands));
}
#endif

static void controls_options(void)
{
    static const LauncherText sets[] = { T_KEY_SET_OURS, T_KEY_SET_2004, T_OWN };
    static const char *const signs[] = { NULL, NULL, "Xbox", "PlayStation", "Switch", "GameCube" };
    static const int values[] = { 0, 1, 2, 3, 4, 5 };
    static const LauncherText turns[] = { T_ORIGINAL, T_AT_ONCE };
    const int set = key_set(), buttons = setting(SETTING_BUTTON_PICTURES);

#ifdef __ANDROID__
    (void)sets;
    (void)set;
    touch_options();
#else
    /* Custom is what the page with the keys makes of it, not a step of its own. */
    if (option(T_KEY_SET, T_KEY_SET_HINT, tr(sets[set]), set, 2))
        key_set_change(set == KEYS_OURS ? KEYS_2004 : KEYS_OURS);
#endif
    if (boards_link(BOARD_COG, tr(T_KEYS), NULL, INK_CREAM))
        page = PAGE_KEYS;
    list(T_BUTTONS, T_BUTTONS_HINT, SETTING_BUTTON_PICTURES, values, SDL_arraysize(values),
         signs[buttons] ? signs[buttons] : tr(buttons ? T_ORIGINAL : T_OF_CONTROLLER));
    named(T_TURNING, T_TURNING_HINT, SETTING_QUICK_TURN, turns, SDL_arraysize(turns));
}

static void game_options(void)
{
    static const LauncherText speeds[] = { T_NORMAL, T_FASTER, T_MUCH_FASTER }, heights[] = { T_NORMAL, T_HIGHER, T_MUCH_HIGHER };
    static const LauncherText damages[] = { T_NORMAL, T_LESS, T_NO_DAMAGE }, distances[] = { T_NORMAL, T_FARTHER, T_MUCH_FARTHER };

    named(T_RUNNING, T_RUNNING_HINT, SETTING_RUN_SPEED, speeds, SDL_arraysize(speeds));
    named(T_JUMPING, T_JUMPING_HINT, SETTING_JUMP_HEIGHT, heights, SDL_arraysize(heights));
    named(T_FALLING, T_FALLING_HINT, SETTING_FALL_DAMAGE, damages, SDL_arraysize(damages));
    named(T_CAMERA, T_CAMERA_HINT, SETTING_CAMERA_DISTANCE, distances, SDL_arraysize(distances));
}

static void cheats_options(void)
{
    static const LauncherText outfits[] = { T_OFF, T_NICOLE, T_NATIVE, T_RETRO_HARRY }, speeds[] = { T_OFF, T_SLOW, T_VERY_SLOW, T_FAST };
    static const LauncherText canteens[] = { T_OFF, T_BOTTOMLESS }, games[] = { T_OFF, T_UNLOCKED };

    named(T_OUTFIT, T_OUTFIT_HINT, SETTING_CHEAT_OUTFIT, outfits, SDL_arraysize(outfits));
    named(T_GAME_SPEED, T_GAME_SPEED_HINT, SETTING_CHEAT_SPEED, speeds, SDL_arraysize(speeds));
    named(T_CANTEEN, T_CANTEEN_HINT, SETTING_CHEAT_CANTEEN, canteens, SDL_arraysize(canteens));
    switched(T_HYPERPUNCH, T_HYPERPUNCH_HINT, SETTING_CHEAT_HYPERPUNCH);
    switched(T_STINK_BOMBS, T_STINK_BOMBS_HINT, SETTING_CHEAT_STINK_BOMBS);
    named(T_ATARI, T_ATARI_HINT, SETTING_CHEAT_ATARI, games, SDL_arraysize(games));
}

static void system_options(void)
{
    static const int levels[] = { LOG_TRACE, LOG_DEBUG, LOG_INFO, LOG_WARN, LOG_ERROR };
    static const char *const level_names[] = { NULL, "Trace", "Debug", "Info", "Warn", "Error" };
    static const LauncherText starts[] = { T_FULL, T_QUICK };

    named(T_START, T_START_HINT, SETTING_QUICK_START, starts, SDL_arraysize(starts));
#ifndef __ANDROID__
    /* The Discord app on a phone does not listen to other programs. */
    switched(T_DISCORD_PROFILE, T_DISCORD_HINT, SETTING_DISCORD);
#endif
    if (update_packaged())
        updates_option();
    if (option(T_LANGUAGE_CAPTION, T_LANGUAGE_HINT, tr(T_LANGUAGE_NAME), german, 2)) {
        setting_change(SETTING_LANGUAGE, german ? 1 : 2);
        choose_language();
    }
    switched(T_SAVE_TEXTURES, T_SAVE_TEXTURES_HINT, SETTING_WRITE_TEXTURES);
    list(T_LOG_LEVEL, T_LOG_LEVEL_HINT, SETTING_LOG_LEVEL, levels, SDL_arraysize(levels),
         level_names[setting(SETTING_LOG_LEVEL)]);
}

static const struct { LauncherText name; void (*options)(void); } settings_pages[] = {
    [SETTINGS_DISPLAY] = { T_ON_DISPLAY, display_options }, [SETTINGS_GRAPHICS] = { T_ON_GRAPHICS, graphics_options },
    [SETTINGS_EFFECTS] = { T_ON_EFFECTS, effects_options }, [SETTINGS_SOUND] = { T_SOUND, sound_options },
    [SETTINGS_CONTROLS] = { T_CONTROLS, controls_options }, [SETTINGS_GAME] = { T_ON_GAME, game_options },
    [SETTINGS_CHEATS] = { T_ON_CHEATS, cheats_options }, [SETTINGS_SYSTEM] = { T_SYSTEM, system_options }
};

static void draw_settings(void)
{
    const int shown = settings_page;

    boards_begin(tr(settings_pages[shown].name));
    settings_pages[shown].options();
    boards_hint(tr(hint));
    for (int i = 0; i < (int)SDL_arraysize(settings_pages); i++)
        if (boards_sign(tr(settings_pages[i].name), i == shown))
            settings_page = i;
    if (leaves(T_BACK))
        find_discs();
}

/* The signs beside the pages that are not settings. True when one was followed. */
static bool tools_signs(Page shown)
{
    static const struct { LauncherText name; Page page; } signs[] = {
        { T_TOOLS, PAGE_TOOLS }, { T_TEXTURES_PAGE, PAGE_TEXTURES }, { T_PACKS, PAGE_PACKS }, { T_SYSTEM, PAGE_SETTINGS }
    };
    bool followed = false;

    for (int i = 0; i < (int)SDL_arraysize(signs); i++) {
        if (!boards_sign(tr(signs[i].name), signs[i].page == shown))
            continue;
        followed = true;
        if (signs[i].page == PAGE_PACKS)
            open_packs();
        else if (signs[i].page == PAGE_SETTINGS)
            open_settings(SETTINGS_SYSTEM);
        else
            page = signs[i].page;
    }
    return followed;
}

/* "Save all textures", on a thread of its own. `written` is -2 before the first time. */
static struct {
    SDL_AtomicInt running, done, total, written;
    char game[1200];
} all_textures = { .written = { -2 } };

static int SDLCALL write_all_textures(void *unused)
{
    (void)unused;
    SDL_SetAtomicInt(&all_textures.written, texture_packs_write_all(all_textures.game, user_dir,
                                                                    &all_textures.done, &all_textures.total));
    SDL_SetAtomicInt(&all_textures.running, 0);
    return 0;
}

/* The entry, and beside it how far it is or how it went. */
static void write_all_option(void)
{
    const bool running = SDL_GetAtomicInt(&all_textures.running);
    const int written = SDL_GetAtomicInt(&all_textures.written);
    char line[96] = "";
    SDL_Thread *thread;
    bool clicked;

    if (running)
        SDL_snprintf(line, sizeof line, tr(T_WRITING_ALL), SDL_GetAtomicInt(&all_textures.done),
                     SDL_GetAtomicInt(&all_textures.total));
    else if (written > -2)
        SDL_snprintf(line, sizeof line, tr(written < 0 ? T_WRITE_ALL_FAILED : T_WRITTEN_ALL), written);
    ui_disabled(running);
    clicked = boards_link(BOARD_GLASS, tr(T_WRITE_ALL), line, INK_CREAM);
    ui_disabled(false);
    if (!clicked)
        return;
    SDL_strlcpy(all_textures.game, folder_of(chosen), sizeof all_textures.game);
    SDL_SetAtomicInt(&all_textures.done, 0);
    SDL_SetAtomicInt(&all_textures.total, 0);
    SDL_SetAtomicInt(&all_textures.running, 1);
    thread = SDL_CreateThread(write_all_textures, "all textures", NULL);
    if (thread)
        SDL_DetachThread(thread);
    else
        SDL_SetAtomicInt(&all_textures.running, 0);
}

static void draw_textures(void)
{
    const bool disc = chosen >= 0 && installed[chosen];
    char folder[1100];

    boards_begin(tr(T_TEXTURES_PAGE));
    if (disc && can_remaster && boards_link(BOARD_BRUSH, tr(T_REMASTER), NULL, INK_CREAM)) {
        remaster_from = PAGE_TEXTURES;
        page = PAGE_REMASTER;
    }
    if (disc)
        write_all_option();
    if (boards_link(BOARD_FOLDER, tr(T_OPEN_WRITTEN), NULL, INK_CREAM)) {
        SDL_snprintf(folder, sizeof folder, "%s/Textures of the game", user_dir);
        open_folder(folder);
    }
    boards_hint(tr(T_TEXTURES_TEXT));
    tools_signs(PAGE_TEXTURES);
    if (leaves(T_BACK))
        find_discs();
}

static int remaster_model;

static void time_left(char *text, size_t room, int seconds, LauncherText minutes, LauncherText minute)
{
    if (seconds >= 90)
        SDL_snprintf(text, room, tr(minutes), (seconds + 30) / 60);
    else
        SDL_strlcpy(text, tr(minute), room);
}

static void draw_remaster_choice(void)
{
    static const LauncherText about[] = {
        [REMASTER_ULTRASHARP] = T_ABOUT_ULTRASHARP, [REMASTER_HDCUBE] = T_ABOUT_HDCUBE, [REMASTER_REMACRI] = T_ABOUT_REMACRI,
        [REMASTER_NOMOS] = T_ABOUT_NOMOS
    };
    const RemasterModel *model = &remaster_models[remaster_model];
    const int missing = remaster_missing(remaster_model, user_dir);
    const int step = boards_option(tr(T_MODEL), model->name, remaster_model, REMASTER_MODELS, &(bool){ false });
    char text[200];

    boards_text();
    boards_say(FONT_NOTE, INK_CREAM, tr(about[remaster_model]));
    SDL_snprintf(text, sizeof text, tr(model->commercial ? T_MODEL_FROM : T_MODEL_NOT_SOLD), model->name, model->author, model->license);
    boards_say(FONT_TEXT, INK_CREAM, text);
    if (missing)
        SDL_snprintf(text, sizeof text, tr(T_WILL_LOAD), missing);
    boards_say(FONT_TEXT, INK_CREAM, missing ? text : tr(T_ALL_LOADED));
    boards_text_end();
    if (step)
        remaster_model = (remaster_model + step + REMASTER_MODELS) % REMASTER_MODELS;
    else if (boards_action(tr(missing ? T_LOAD_AND_TEST : T_TEST)))
        remaster_test(remaster_model, user_dir, folder_of(chosen));
}

/* The end of the way: from here on the pack is used, so OK leads to Play. */
static void end_remaster(void)
{
    char text[200];

    SDL_snprintf(text, sizeof text, tr(T_PACK_READY), remaster_pack(remaster_model));
    boards_say(FONT_NOTE, INK_CREAM, text);
    boards_text_end();
    if (boards_action(tr(T_OK)) || ui_key(SDLK_RETURN) || ui_asked(UI_BACK)) {
        remaster_forget();
        find_discs();
    }
}

static void draw_remaster_ready(const RemasterReport *report)
{
    char text[200], time[64];

    boards_text();
    SDL_snprintf(text, sizeof text, "%s: %s", report->card[0] ? report->card : tr(T_CARD), tr(T_WORKS));
    boards_say(FONT_NOTE, INK_CREAM, text);
    SDL_snprintf(text, sizeof text, "%s: %s", remaster_models[remaster_model].name, tr(T_WORKS));
    boards_say(FONT_NOTE, INK_CREAM, text);
    if (!report->all) {
        end_remaster();
        return;
    }
    time_left(time, sizeof time, report->seconds, T_ABOUT_MINUTES, T_ABOUT_A_MINUTE);
    SDL_snprintf(text, sizeof text, tr(T_WORK_AHEAD), report->all, time);
    boards_say(FONT_TEXT, INK_CREAM, text);
    if (report->seconds > 45 * 60)
        boards_say(FONT_TEXT, INK_CREAM, tr(T_LONG));
    boards_text_end();
    if (boards_action(tr(T_START_IT)))
        remaster_start();
}

static void draw_remaster_work(RemasterState state, const RemasterReport *report)
{
    const LauncherText what = state == REMASTER_LOADING ? T_LOADING : state == REMASTER_UNPACKING ? T_UNPACKING
                              : state == REMASTER_TESTING ? T_TESTING : T_REMASTERING;
    char text[96];

    boards_text();
    boards_say(FONT_STEP, INK_AMBER, tr(what));
    if (state == REMASTER_LOADING || state == REMASTER_WORKING) {
        SDL_snprintf(text, sizeof text, tr(state == REMASTER_LOADING ? T_MEGABYTES : T_TEXTURES_DONE), report->done,
                     report->all);
        boards_say(FONT_NOTE, INK_CREAM, text);
    }
    if (state == REMASTER_WORKING) {
        if (report->seconds >= 0) {
            time_left(text, sizeof text, report->seconds, T_MINUTES, report->seconds < 45 ? T_SECONDS : T_MINUTE);
            boards_say(FONT_NOTE, INK_CREAM, text);
        }
        boards_say(FONT_TEXT, INK_CREAM, tr(T_GOES_ON));
    }
    boards_text_end();
}

static void draw_log_entry(void)
{
    if (boards_link(BOARD_BOOK, tr(T_OPEN_LOG), NULL, INK_CREAM))
        open_log();
}

static void draw_remaster_problem(const RemasterReport *report)
{
    static const LauncherText problems[] = {
        [REMASTER_NO_SYSTEM] = T_NO_UPSCALER, [REMASTER_NO_NET] = T_NO_NET, [REMASTER_DAMAGED] = T_BAD_FILE,
        [REMASTER_NOT_UNPACKED] = T_NOT_UNPACKED, [REMASTER_NO_SPACE] = T_NO_SPACE, [REMASTER_NO_CARD] = T_NO_CARD,
        [REMASTER_SOFTWARE_CARD] = T_SOFTWARE_CARD, [REMASTER_TOO_SLOW] = T_TOO_SLOW,
        [REMASTER_WRONG_PICTURE] = T_WRONG_PICTURE, [REMASTER_ENDED] = T_UPSCALER_ENDED,
        [REMASTER_NO_DISC] = T_DISC_UNREADABLE, [REMASTER_NOT_WRITTEN] = T_CANNOT_WRITE
    };

    boards_text();
    boards_say(FONT_STEP, INK_AMBER, tr(T_FAILED));
    boards_say(FONT_NOTE, INK_CREAM, tr(problems[report->problem]));
    if (report->detail[0])
        boards_say(FONT_SMALL, INK_CREAM, report->detail);
    boards_text_end();
    draw_log_entry();
    if (report->problem != REMASTER_NO_SYSTEM && boards_action(tr(T_AGAIN)))
        remaster_test(remaster_model, user_dir, folder_of(chosen));
}

/* The new pack is the one that is drawn. */
static void switch_on_remaster(void)
{
    packs_look(user_dir);
    for (int i = 0; i < packs_choices(); i++)
        if (packs_name(i) && !strcmp(packs_name(i), remaster_pack(remaster_model)))
            packs_choose(i);
}

static void draw_remaster(void)
{
    static RemasterState before;
    RemasterReport report;
    const RemasterState state = remaster_state(&report);
    const bool working = remaster_working();
    const bool done = state == REMASTER_DONE || (state == REMASTER_READY && !report.all);

    if (state != before) {
        ui_new_page(THING_NONE);
        if (done)
            switch_on_remaster();
    }
    before = state;
    boards_begin(tr(T_REMASTER));
    if (working) {
        draw_remaster_work(state, &report);
        if (leaves(T_CANCEL))
            remaster_cancel();
        ui_disabled(true);
        tools_signs(remaster_from);
        ui_disabled(false);
        return;
    }
    if (state == REMASTER_READY) {
        draw_remaster_ready(&report);
    } else if (state == REMASTER_FAILED) {
        draw_remaster_problem(&report);
    } else if (done) {
        boards_text();
        end_remaster();
    } else {
        draw_remaster_choice();
        boards_hint(tr(T_REMASTER_TEXT));
    }
    if (page != PAGE_REMASTER)
        return;
    if (tools_signs(remaster_from)) {
        remaster_forget();
    } else if (!done && leaves(T_BACK)) {
        /* From a result back to the choice, from there to the page before. A pack has no choice. */
        remaster_forget();
        if (remaster_from == PAGE_PACKS)
            open_packs();
        else if (state == REMASTER_IDLE || state == REMASTER_CANCELLED)
            page = PAGE_TEXTURES;
    }
}

static void size_text(char *text, size_t room, Sint64 bytes)
{
    const double megabytes = (double)bytes / (1 << 20);

    if (megabytes < 1024) {
        SDL_snprintf(text, room, "%.0f MB", megabytes < 1 && bytes ? 1.0 : megabytes);
        return;
    }
    SDL_snprintf(text, room, "%.1f GB", megabytes / 1024);
    if (german && strchr(text, '.'))
        *strchr(text, '.') = ',';
}

/* A folder may have any name: cut to what fits. */
static const char *fitting(UiFont font, const char *name, float width)
{
    static char text[sizeof(((PackEntry *)0)->name) + 4];
    size_t length = strlen(name);

    SDL_strlcpy(text, name, sizeof text);
    while (length && ui_text_width(font, text) > width) {
        /* A letter can have several bytes. */
        do
            length--;
        while (length && ((unsigned char)name[length] & 0xC0) == 0x80);
        SDL_strlcpy(text + length, "...", sizeof text - length);
    }
    return text;
}

static bool pack_is_on(const PackEntry *pack)
{
    const int packs = setting(SETTING_ORIGINAL_PICTURE) ? 0 : setting(SETTING_TEXTURE_PACKS);

    return packs == TEXTURE_PACKS_ALL || packs == texture_pack_key(pack->name);
}

/* What is in it, and what is to be done about it: then the ink is another. */
static UiInk pack_line(const PackEntry *pack, char *text, size_t room)
{
    char size[32], pictures[48];
    const bool lacks = pack->counted && (pack->older || pack->missing);

    if (!pack->counted) {
        SDL_strlcpy(text, tr(T_COUNTING), room);
        return INK_CREAM;
    }
    size_text(size, sizeof size, pack->bytes);
    SDL_snprintf(pictures, sizeof pictures, tr(pack->pictures == 1 ? T_ONE_PICTURE : T_PICTURES), pack->pictures);
    SDL_snprintf(text, room, "%s, %s%s%s%s%s", pictures, size, pack_is_on(pack) ? ", " : "", pack_is_on(pack) ? tr(T_IS_ON) : "",
                 lacks ? ", " : "", lacks ? tr(pack->older ? T_OLDER_VERSION : T_NOT_FINISHED) : "");
    return lacks ? INK_AMBER : INK_CREAM;
}

static void draw_packs(void)
{
    enum { ON_PAGE = 5, NAME = 560 };
    char folder[1100], line[160];
    PackEntry pack;

    boards_begin(tr(T_PACKS));
    if (!pack_list_count()) {
        boards_text();
        boards_say(FONT_NOTE, INK_CREAM, tr(T_NO_PACKS_YET));
        boards_text_end();
    }
    if (first_pack >= pack_list_count())
        first_pack = 0;
    for (int i = first_pack; i < first_pack + ON_PAGE && pack_list_get(i, &pack); i++) {
        const UiInk ink = pack_line(&pack, line, sizeof line);

        if (boards_link(BOARD_CHEST, fitting(FONT_ENTRY, pack.name, NAME), line, ink)) {
            pack_shown = i;
            page = PAGE_PACK;
        }
    }
    if (pack_list_count() > ON_PAGE && boards_link(BOARD_COUNT, tr(T_MORE), NULL, INK_CREAM))
        first_pack += ON_PAGE;
    if (boards_link(BOARD_FOLDER, tr(T_FOLDER), NULL, INK_CREAM)) {
        SDL_snprintf(folder, sizeof folder, "%s/Texture packs", user_dir);
        open_folder(folder);
    }
    boards_hint(tr(T_MANAGE_TEXT));
    tools_signs(PAGE_PACKS);
    if (leaves(T_BACK))
        find_discs();
}

static void switch_pack(const PackEntry *pack, bool on)
{
    setting_change(SETTING_TEXTURE_PACKS, on ? texture_pack_key(pack->name) : 0);
    if (on)
        setting_change(SETTING_ORIGINAL_PICTURE, 0);
}

/* The name and what is in it, on the board that boards_text() has begun. */
static void say_pack(const PackEntry *pack)
{
    char line[160];
    const UiInk ink = pack_line(pack, line, sizeof line);

    boards_say(FONT_TAB, INK_AMBER, fitting(FONT_TAB, pack->name, 1050));
    boards_say(FONT_TEXT, ink, line);
}

static void draw_pack_entries(const PackEntry *pack)
{
    const bool all = !setting(SETTING_ORIGINAL_PICTURE) && setting(SETTING_TEXTURE_PACKS) == TEXTURE_PACKS_ALL;
    const bool on = pack_is_on(pack);
    char folder[1300];

    if (can_remaster && (pack->older || pack->missing)
        && boards_link(BOARD_HAMMER, tr(pack->older ? T_BRING_UP_TO_DATE : T_GO_ON), NULL, INK_CREAM)) {
        remaster_from = PAGE_PACKS;
        remaster_model = pack->model;
        page = PAGE_REMASTER;
        remaster_test(remaster_model, user_dir, folder_of(chosen));
    }
    if (boards_link(BOARD_BRUSH, tr(all ? T_ONLY_THIS : on ? T_SWITCH_OFF : T_SWITCH_ON), NULL, INK_CREAM))
        switch_pack(pack, all || !on);
    if (boards_link(BOARD_FOLDER, tr(T_FOLDER), NULL, INK_CREAM)) {
        SDL_snprintf(folder, sizeof folder, "%s/Texture packs/%s", user_dir, pack->name);
        open_folder(folder);
    }
    if (boards_link(BOARD_AXE, tr(T_DELETE), NULL, INK_CREAM))
        page = PAGE_DELETE_PACK;
}

static void draw_pack(void)
{
    char text[240];
    PackEntry pack;

    if (!pack_list_get(pack_shown, &pack)) {
        page = PAGE_PACKS;
        return;
    }
    boards_begin(tr(T_PACK));
    boards_text();
    say_pack(&pack);
    if (pack.counted && (pack.older || pack.missing)) {
        SDL_snprintf(text, sizeof text, tr(pack.older ? T_OLDER_TEXT : T_MISSING_TEXT), pack.older ? pack.older : pack.missing);
        boards_say(FONT_TEXT, INK_CREAM, text);
    }
    boards_text_end();
    /* What is offered depends on the count, and nothing should move under the pointer. */
    if (pack.counted)
        draw_pack_entries(&pack);
    if (page != PAGE_PACK)
        return;
    tools_signs(PAGE_PACKS);
    if (leaves(T_BACK))
        page = PAGE_PACKS;
}

static void draw_delete_pack(void)
{
    static bool asked;
    const bool deleting = pack_list_deleting();
    PackEntry pack;

    pack_list_get(pack_shown, &pack);
    if (asked && !deleting) {
        asked = false;
        if (pack_list_deleted() && setting(SETTING_TEXTURE_PACKS) == texture_pack_key(pack.name))
            switch_pack(&pack, false);
        open_packs();
        if (!pack_list_deleted())
            fail(T_NOT_DELETED, 0, pack.name);
        return;
    }
    boards_begin(tr(T_DELETE_PACK));
    boards_text();
    say_pack(&pack);
    boards_say(deleting ? FONT_STEP : FONT_NOTE, deleting ? INK_AMBER : INK_CREAM, tr(deleting ? T_DELETING : T_DELETE_TEXT));
    boards_text_end();
    if (deleting)
        return;
    /* The harmless one first, where the keyboard starts. */
    if (boards_link(BOARD_CHEST, tr(T_KEEP), NULL, INK_CREAM) || ui_asked(UI_BACK))
        page = PAGE_PACK;
    if (boards_link(BOARD_AXE, tr(T_DELETE), NULL, INK_CREAM)) {
        pack_list_delete(pack_shown);
        asked = true;
    }
}

/* What there is to say beside "Look for a new version". */
static const char *update_line(bool asked)
{
    if (update_channel() == UPDATES_OFF)
        return tr(T_UPDATES_ARE_OFF);
    if (asked && update_state() == UPDATE_LOOKING)
        return tr(T_LOOKING);
    return asked && update_state() == UPDATE_NONE ? tr(T_NEWEST) : NULL;
}

#ifdef __ANDROID__
static void open_folders(const char *home, const char *user);

static void ask_for_folder(void)
{
    data_folder_ask(user_dir);
    page = PAGE_DATA;
}

/* From here on everything is written there. */
static void take_folder(void)
{
    char home[sizeof home_dir];

    SDL_strlcpy(home, home_dir, sizeof home);
    open_folders(home, data_folder());
    choose_language();
    find_discs();
}

static void draw_data_folder(void)
{
    static const LauncherText problems[] = {
        [FOLDER_NO_ACCESS] = T_DATA_NO_ACCESS, [FOLDER_TAKEN] = T_DATA_TAKEN, [FOLDER_ELSEWHERE] = T_DATA_ELSEWHERE,
        [FOLDER_FAILED] = T_DATA_FAILED
    };
    static bool in_app;
    const FolderState state = data_folder_state();

    if (state == FOLDER_READY) {
        in_app = false;
        take_folder();
        return;
    }
    boards_begin(tr(T_DATA_FOLDER));
    boards_text();
    if (state == FOLDER_MOVES) {
        boards_say(FONT_STEP, INK_AMBER, tr(T_DATA_MOVES));
        boards_text_end();
        return;
    }
    if (in_app) {
        boards_say(FONT_NOTE, INK_CREAM, tr(T_DATA_APP_TEXT));
    } else {
        boards_say(FONT_NOTE, INK_AMBER, fitting(FONT_NOTE, data_folder(), 1050));
        boards_say(FONT_TEXT, INK_CREAM, tr(data_folder_lost() ? T_DATA_LOST : T_DATA_TEXT));
        if (data_folder_holds())
            boards_say(FONT_TEXT, INK_CREAM, tr(T_DATA_MOVE));
    }
    if (state >= FOLDER_NO_ACCESS)
        boards_say(FONT_TEXT, INK_AMBER, tr(problems[state]));
    boards_text_end();
    if (!in_app && boards_action(tr(T_DATA_USE)))
        data_folder_use();
    if (boards_link(BOARD_FOLDER, tr(T_DATA_PICK), NULL, INK_CREAM)) {
        in_app = false;
        data_folder_pick();
    }
    if (boards_link(BOARD_CHEST, tr(in_app ? T_DATA_APP_USE : T_DATA_APP), NULL, INK_CREAM)) {
        if (in_app)
            data_folder_keep_in_app();
        in_app = true;
    }
    if (page == PAGE_DATA && leaves(T_BACK)) {
        /* Without an answer the data stays in the app, and the next start asks again. */
        if (in_app)
            in_app = false;
        else
            find_discs();
    }
}
#endif

/* What the launcher does besides playing and the settings. */
static void draw_tools(void)
{
    static bool asked;
    char line[160];

    boards_begin(tr(T_TOOLS));
    if (chosen >= 0 && installed[chosen] && boards_link(BOARD_HAMMER, tr(T_PREPARE_AGAIN), tr(disc_names[chosen]), INK_CREAM)) {
        prepare(NULL, chosen);
        return;
    }
    if (!all_installed() && boards_link(BOARD_DISC, tr(T_ADD), NULL, INK_CREAM))
        ask_for_image();
    if (boards_link(BOARD_FOLDER, tr(T_OPEN_USER_FOLDER), NULL, INK_CREAM))
        open_folder(user_dir);
    if (boards_link(BOARD_BOOK, tr(T_OPEN_LOG), NULL, INK_CREAM))
        open_log();
#ifdef __ANDROID__
    if (boards_link(BOARD_CHEST, tr(T_DATA_FOLDER), NULL, INK_CREAM)) {
        ask_for_folder();
        return;
    }
#endif
    if (update_packaged()) {
        if (boards_link(BOARD_SPYGLASS, tr(T_LOOK_FOR_UPDATE), update_line(asked), INK_CREAM)) {
            update_look(user_dir);
            asked = true;
        }
        SDL_snprintf(line, sizeof line, "%s: %s", tr(T_INSTALL), update_version());
        if (update_state() == UPDATE_OFFERED && boards_action(line)) {
            update_start(home_dir, user_dir);
            if (update_state() == UPDATE_LOADING)
                page = PAGE_UPDATE;
        }
    }
    if (update_state() != UPDATE_OFFERED)
        boards_hint(tr(!update_packaged() && update_by_recomplauncher() ? T_KEPT_UP_TO_DATE : T_TOOLS_TEXT));
    if (page != PAGE_TOOLS)
        return;
    tools_signs(PAGE_TOOLS);
    if (leaves(T_BACK))
        find_discs();
}

static void saves_signs(bool backups)
{
    if (boards_sign(tr(T_SAVES), !backups))
        open_saves();
    if (boards_sign(tr(T_BACKUPS), backups))
        open_backups();
}

static const char *title_of(const SavedGame *save)
{
    return !save ? tr(T_EMPTY) : save->title[0] ? save->title : tr(T_UNKNOWN_LEVEL);
}

/* The places as photos, with what is saved there. */
static void draw_saves(void)
{
    boards_begin(tr(picked ? T_WHICH_PLACE : T_SAVES));
    for (int i = 0; i < SAVE_PLACES; i++) {
        const SavedGame *save = filled[i] ? &places[i] : NULL;
        char line[96] = "", date[64] = "";

        if (save) {
            save_line(save, false, line, sizeof line);
            date_text(save->saved, date, sizeof date);
        }
        if (!boards_photo(i, developed(i), picked != NULL, title_of(save), line, date))
            continue;
        if (saves_put(picked, i))
            open_saves();
        else
            fail(T_SAVE_FAILED, 0, NULL);
        return;
    }
    if (!picked) {
        if (boards_link(BOARD_CHEST, tr(T_IMPORT), NULL, INK_CREAM))
            ask_for_file(true);
        if (boards_link(BOARD_FOLDER, tr(T_FOLDER), NULL, INK_CREAM))
            open_folder(saves_folder());
    }
    boards_hint(tr(picked ? T_PLACE_KEPT : T_IMPORT_HINT));
    if (page != PAGE_SAVES)
        return;
    if (!picked)
        saves_signs(false);
    if (leaves(T_BACK)) {
        if (picked) {
            picked = NULL;
            page = PAGE_PICK;
        } else {
            find_discs();
        }
    }
}

static void draw_pick(void)
{
    enum { ON_PAGE = 6 };
    char line[96];

    boards_begin(tr(choosing_backup ? T_BACKUPS : T_WHICH_SAVE));
    if (!choice_count) {
        boards_text();
        boards_say(FONT_NOTE, INK_CREAM, tr(T_NO_BACKUPS));
        boards_text_end();
    }
    for (int i = first_choice; i < choice_count && i < first_choice + ON_PAGE; i++) {
        save_line(&choices[i], true, line, sizeof line);
        if (boards_link(BOARD_BOOK, title_of(&choices[i]), line, INK_CREAM)) {
            picked = &choices[i];
            page = PAGE_SAVES;
        }
    }
    if (choice_count > ON_PAGE && boards_link(BOARD_COUNT, tr(T_OLDER), NULL, INK_CREAM))
        first_choice = first_choice + ON_PAGE < choice_count ? first_choice + ON_PAGE : 0;
    if (choice_count && choosing_backup)
        boards_hint(tr(T_BACKUPS_HINT));
    if (page != PAGE_PICK)
        return;
    saves_signs(choosing_backup);
    if (leaves(T_BACK))
        open_saves();
}

static const char *place_name(const BrowsePlace *place)
{
    static const LauncherText names[] = {
        [BROWSE_DOWNLOADS] = T_DOWNLOADS, [BROWSE_DESKTOP] = T_DESKTOP, [BROWSE_DOCUMENTS] = T_DOCUMENTS, [BROWSE_HOME] = T_HOME,
        [BROWSE_DRIVE] = T_DRIVE, [BROWSE_COMPUTER] = T_COMPUTER
    };
    static char text[100];

    if (place->start != BROWSE_DRIVE)
        return tr(names[place->start]);
    /* Only Windows has letters, elsewhere a drive has a name. */
    SDL_snprintf(text, sizeof text, strchr(place->name, ':') ? tr(T_DRIVE) : "%s", place->name);
    return text;
}

/* The end of a path says more than its beginning. */
static void path_line(char *text, size_t room, const char *path, float width)
{
    const char *from = path;

    SDL_strlcpy(text, path, room);
    while (*from && ui_text_width(FONT_SMALL, text) > width) {
        do
            from++;
        while (((unsigned char)*from & 0xC0) == 0x80);
        SDL_snprintf(text, room, "...%s", from);
    }
}

static void draw_file(int number)
{
    const BrowseEntry *entry = browse_entry(number);
    char note[64] = "", path[1400];

    if (!entry->folder && wants_save)
        date_text(entry->changed, note, sizeof note);
    else if (!entry->folder)
        size_text(note, sizeof note, entry->size);
    if (!boards_link(entry->folder ? BOARD_FOLDER : wants_save ? BOARD_BOOK : BOARD_DISC, fitting(FONT_ENTRY, entry->name, 690), note,
                     INK_CREAM))
        return;
    if (entry->folder) {
        browse_into(number);
        return;
    }
    SDL_snprintf(path, sizeof path, "%s%s", browse_folder(), entry->name);
    take_file(path);
}

/* The rows of the open folder: all of them, or a part and a plank that turns to the others. */
static void draw_folder(int left)
{
    enum { MOST = 6 };
    const int count = browse_count(), rows = SDL_min(count, count > MOST ? MOST - 1 : MOST), parts = rows ? (count + rows - 1) / rows : 1;
    char text[32];
    int first, step = 0;

    if (left >= 0)
        files_part = left / rows;
    files_part = SDL_clamp(files_part - ui_wheel(), 0, parts - 1);
    /* The last part is as long as the others, so that nothing moves away from under the pointer. */
    first = SDL_min(files_part * rows, count - rows);
    if (left >= 0)
        ui_start_at(left - first);
    for (int i = first; i < first + rows; i++)
        draw_file(i);
    if (parts > 1) {
        SDL_snprintf(text, sizeof text, tr(T_PART_OF), files_part + 1, parts);
        step = boards_option(tr(T_PART), text, files_part, parts, &(bool){ false });
    }
    files_part = (files_part + step + parts) % parts;
}

static void leave_files(void)
{
    if (files_from == PAGE_TOOLS || files_from == PAGE_SAVES)
        page = files_from;
    else
        find_discs();
}

static void draw_files(void)
{
    char text[1400];
    int left = -1;

    if (browse_arrived(&left)) {
        files_part = 0;
        ui_new_page(THING_NONE);
    }
    boards_begin(browse_name()[0] ? fitting(FONT_PLAY, browse_name(), 760) : place_name(browse_place(browse_at())));
    if (browse_waits() || browse_count() == 0) {
        boards_text();
        boards_say(FONT_NOTE, INK_CREAM, tr(browse_waits() ? T_READING_FOLDER : browse_failed() ? T_FOLDER_CLOSED : T_NOTHING_HERE));
        boards_text_end();
    } else if (browse_count() > 0) {
        draw_folder(left);
    }
    if (page != PAGE_FILES)
        return;
    if (boards_link(BOARD_GLASS, tr(T_SYSTEM_WINDOW), NULL, INK_CREAM))
        open_file_window();
    path_line(text, sizeof text, browse_folder(), 420);
    SDL_strlcat(text, "\n", sizeof text);
    SDL_strlcat(text, tr(wants_save ? T_IMPORT_HINT : T_DISC_HINT), sizeof text);
    boards_hint(text);
    for (int i = 0; i < browse_places(); i++)
        if (boards_sign(fitting(FONT_ENTRY, place_name(browse_place(i)), 300), i == browse_at()))
            browse_go(i);
    if (leaves(T_BACK) && !browse_up())
        leave_files();
}

static void draw_prepare(void)
{
    char text[128];

    draw_papers();
    draw_way(progress.done);
    ui_card(BELOW_WAY, progress.again ? 480.0f : 380.0f);
    SDL_snprintf(text, sizeof text, progress.disc >= 0 ? "%s: %s" : "%s", tr(T_PREPARING), progress.disc >= 0 ? tr(disc_names[progress.disc]) : "");
    ui_sized(FONT_HEAD, 40, 0, 22, INK, text);
    ui_text(FONT_STEP, 0, 96, INK_RED, tr(progress.step));
    ui_text(FONT_NOTE, 0, 155, INK, still_to_go());
    if (progress.again)
        ui_paragraph(FONT_SMALL, 0, 192, NOTE_W, INK_PENCIL, tr(T_AFTER_UPDATE));
    ui_disabled(progress.cancelled);
    if (ui_entry(FONT_TAB, 0, progress.again ? 358.0f : 234.0f, tr(T_CANCEL)) || (ui_key(SDLK_ESCAPE) && !progress.cancelled)) {
        progress.cancelled = true;
        stop_preparing();
    }
    ui_disabled(false);
}

static void draw_error(void)
{
    char text[512];

    boards_begin(tr(T_FAILED));
    SDL_snprintf(text, sizeof text, tr(failure.text), failure.code);
    boards_text();
    boards_say(FONT_NOTE, INK_CREAM, text);
    if (failure.detail[0])
        boards_say(FONT_SMALL, INK_CREAM, failure.detail);
    boards_text_end();
    draw_log_entry();
    if (failure.text == T_NO_SAVES || (failure.text == T_NO_FILE && wants_save)) {
        if (boards_action(tr(T_IMPORT)))
            ask_for_file(true);
    } else if (failure.text == T_NO_FILE || failure.text == T_NOT_A_DISC || failure.text == T_UNKNOWN_DISC) {
        if (boards_action(tr(T_CHOOSE)))
            ask_for_image();
    }
    if (page == PAGE_ERROR && leaves(T_BACK))
        find_discs();
}

/* From 1 to 0 as the lamp goes out. */
static float lamp_light(bool *quit)
{
    enum { GOES_OUT = 900 };
    const float t = leaving ? SDL_min(1.0f, (float)(SDL_GetTicks() - leaving) / GOES_OUT) : 0;

    if (leaving && (t >= 1 || !ui_moves()))
        *quit = true;
    return 1 - t * t * (3 - 2 * t);
}

/* Whether a page hangs in the grove behind the table. */
static bool in_grove(Page which)
{
    return which != PAGE_WELCOME && which != PAGE_MAIN && which != PAGE_PREPARE && which != PAGE_UPDATE;
}

/* Only to be seen, while the camera moves. */
static void draw_all_papers(void)
{
    ui_disabled(true);
    draw_lasting();
    draw_papers();
    if (chosen >= 0) {
        draw_right_page();
        draw_passport();
    }
    draw_offer();
    ui_disabled(false);
    ui_forget_entries();
}

/* Back on the table the thing that led away is marked, and after anything else the notebook. */
static TableThing first_thing(Page before)
{
    if (page != PAGE_MAIN && page != PAGE_WELCOME)
        return THING_NONE;
    return in_grove(before) ? ui_opened() : page == PAGE_MAIN ? THING_PLAY : THING_NONE;
}

static void begin_page(Page before)
{
    ui_new_page(first_thing(before));
    /* Cancel is all there is, and a second press on what led here should not reach it. */
    if (page == PAGE_PREPARE || page == PAGE_UPDATE)
        ui_unmark();
}

static void draw(bool *quit)
{
    static Page before = PAGE_WELCOME;
    static int settings_before;

    if (page != before || settings_page != settings_before) {
        begin_page(before);
        hint = T_COUNT;
    }
    before = page;
    settings_before = settings_page;
    ui_steady(diving != 0);
    ui_begin(way, lamp_light(quit), in_grove(page) ? PLACE_GROVE : PLACE_TABLE);
    way = 1;
    if (SDL_GetTicks() < diving)
        ui_dive_soon();
    if (diving && (SDL_GetTicks() < diving || ui_dive((float)(SDL_GetTicks() - diving) / 1000))) {
        draw_all_papers();
        return;
    }
    if (diving) {
        ui_dark();
        if (!dark) {
            dark = SDL_GetTicks();
            let_game_begin();
        } else if (game_open || SDL_GetTicks() - dark > LONGEST_DARK) {
            log_line(LOG_INFO, "launcher", "the game was there %d ms after the way down", (int)(SDL_GetTicks() - dark));
            diving = 0;
            hide_for_game();
        }
        return;
    }
    if (!ui_there()) {
        draw_all_papers();
        if (!in_grove(page))
            boards_leave();
        /* The boards come down while the camera is still rising. */
        if (!in_grove(page) || ui_risen() < 0.6f)
            return;
    }
    ui_disabled(leaving != 0);
    if (!in_grove(page))
        draw_lasting();
    switch (page) {
    case PAGE_WELCOME: way = 0; draw_welcome(); break;
    case PAGE_MAIN: draw_main(); break;
    case PAGE_PREPARE: draw_prepare(); break;
    case PAGE_ERROR: draw_error(); break;
    case PAGE_TOOLS: draw_tools(); break;
    case PAGE_SETTINGS: draw_settings(); break;
    case PAGE_SAVES: draw_saves(); break;
    case PAGE_PICK: draw_pick(); break;
    case PAGE_UPDATE: draw_update(); break;
    case PAGE_TEXTURES: draw_textures(); break;
    case PAGE_REMASTER: draw_remaster(); break;
    case PAGE_PACKS: draw_packs(); break;
    case PAGE_PACK: draw_pack(); break;
    case PAGE_DELETE_PACK: draw_delete_pack(); break;
    case PAGE_FILES: draw_files(); break;
    case PAGE_KEYS: draw_keys(); break;
#ifdef __ANDROID__
    case PAGE_DATA: draw_data_folder(); break;
#else
    case PAGE_DATA: break;
#endif
    }
    if (in_grove(before))
        boards_end();
    ui_disabled(false);
}

/* True when the launcher has to make room for the new version. */
static bool follow_update(void)
{
    const UpdateState state = update_state();

    if (page != PAGE_UPDATE)
        return false;
    if (state == UPDATE_FAILED) {
        failure.text = T_NOT_UPDATED;
        SDL_strlcpy(failure.detail, update_error(), sizeof failure.detail);
        page = PAGE_ERROR;
    } else if (state == UPDATE_CANCELLED) {
        find_discs();
        update_look(user_dir);
    }
    return state == UPDATE_RESTART;
}

/* For tests: FE_LAUNCHER_SCRIPT names a file with a step a line, wait MS, choose ENTRY, point X Y, click X Y,
 * key NAME, controller KIND, pad BUTTON, stick X Y, shot FILE, answer FILE in place of the page Files, folder DIR for it, motion, quit, or until
 * with a page, "game", "looked" (update) or "rested" (remaster). ENTRY is the name of its text in texts.h without T_, or the text. */
static struct {
    char *text, *next;
    Uint64 ready;
} script;

static void load_script(void)
{
    const char *path = SDL_getenv("FE_LAUNCHER_SCRIPT");

    if (!path)
        return;
    script.text = script.next = SDL_LoadFile(path, NULL);
    if (!script.text)
        fprintf(stderr, "Cannot read %s: %s\n", path, SDL_GetError());
    ui_calm(true);
    pads_only_made();
}

static const char *entry_named(const char *name)
{
#define NAME(id, english, german) #id,
    static const char *const names[] = { LAUNCHER_TEXTS(NAME) };
#undef NAME

    for (int i = 0; i < T_COUNT; i++)
        if (!strcmp(names[i] + 2, name))
            return tr((LauncherText)i);
    return name;
}

static bool run_script(bool *quit)
{
    static const char *const pages[] = {
        [PAGE_WELCOME] = "welcome", [PAGE_MAIN] = "main", [PAGE_PREPARE] = "prepare", [PAGE_ERROR] = "error",
        [PAGE_TOOLS] = "tools", [PAGE_SETTINGS] = "settings", [PAGE_SAVES] = "saves", [PAGE_PICK] = "pick",
        [PAGE_UPDATE] = "update", [PAGE_TEXTURES] = "textures", [PAGE_REMASTER] = "remaster",
        [PAGE_PACKS] = "packs", [PAGE_PACK] = "pack", [PAGE_DELETE_PACK] = "delete", [PAGE_FILES] = "files",
        [PAGE_KEYS] = "keys", [PAGE_DATA] = "data"
    };
    const char *now = game_runs() ? "game" : pages[page];
    char line[2100], word[32] = "", rest[2048] = "";
    size_t length;

    if (!script.next || !*script.next || SDL_GetTicks() < script.ready || ui_choosing())
        return false;
    length = strcspn(script.next, "\r\n");
    SDL_snprintf(line, sizeof line, "%.*s", (int)length, script.next);
    sscanf(line, "%31s %2047[^\n]", word, rest);
    if (!strcmp(word, "until") && strcmp(rest, now)
        && (strcmp(rest, "looked") || update_state() == UPDATE_LOOKING)
        && (strcmp(rest, "rested") || remaster_working()))
        return false;
    script.next += length + strspn(script.next + length, "\r\n");
    printf("script: %s, on page %s, at %s\n", line, now, ui_marked());
    fflush(stdout);
    if (!strcmp(word, "wait"))
        script.ready = SDL_GetTicks() + (Uint64)atoi(rest);
    else if (!strcmp(word, "shot"))
        ui_shot(rest);
    else if (!strcmp(word, "answer"))
        SDL_strlcpy(script_answer, rest, sizeof script_answer);
    else if (!strcmp(word, "folder"))
        browse_only(rest);
    else if (!strcmp(word, "choose"))
        ui_choose(entry_named(rest));
    else if (!strcmp(word, "motion"))
        ui_calm(false);
    else if (!strcmp(word, "quit"))
        *quit = true;
    else if (!strcmp(word, "key")) {
        SDL_Event event = { .type = SDL_EVENT_KEY_DOWN };

        event.key.key = SDL_GetKeyFromName(rest);
        event.key.scancode = SDL_GetScancodeFromKey(event.key.key, NULL);
        if (!take_new_key(&event))
            ui_event(&event);
    } else if (!strcmp(word, "controller"))
        pads_make(rest);
    else if (!strcmp(word, "pad"))
        pads_push(rest);
    else if (!strcmp(word, "click") || !strcmp(word, "point") || !strcmp(word, "stick")) {
        float x = 0, y = 0;

        sscanf(rest, "%f %f", &x, &y);
        (*word == 'c' ? ui_click : *word == 'p' ? ui_point : pads_tilt)(x, y);
    }
    return true;
}

/* What a report of a fault should say about the computer and the folders. */
static void log_facts(void)
{
    const int sdl = SDL_GetVersion();
    char build[160];

    version_build_line(NULL, build, sizeof build);
    log_line(LOG_ALWAYS, "launcher", "%s, %s", version_project, build);
    log_line(LOG_ALWAYS, "launcher", "%s, %d logical cores, %d MB memory, SDL %d.%d.%d", SDL_GetPlatform(),
             SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM(), SDL_VERSIONNUM_MAJOR(sdl), SDL_VERSIONNUM_MINOR(sdl),
             SDL_VERSIONNUM_MICRO(sdl));
    log_line(LOG_INFO, "launcher", "user folder %s", user_dir);
    if (strcmp(home_dir, user_dir))
        log_line(LOG_INFO, "launcher", "discs in %s", home_dir);
}

static void log_discs(void)
{
    for (int i = 0; i < DISCS; i++) {
        const bool unpacked = exists(path_in(folder_of(i), "default.xbe")), built = exists(library_of(i));

        log_line(LOG_INFO, "launcher", "%s: %s, %s", discs[i]->name, unpacked ? "unpacked" : "not unpacked",
                 built ? "translated" : "not translated");
    }
}

static void open_folders(const char *home, const char *user)
{
    SDL_strlcpy(home_dir, home, sizeof home_dir);
    SDL_strlcpy(user_dir, user, sizeof user_dir);
    settings_load(user_dir);
    SDL_CreateDirectory(home_dir);
    log_open(user_dir);
    log_facts();
}

/* There only while a disc is ready: the build of ours that prepared it, and which disc. */
static const char *ready_file(void)
{
    return path_in(user_dir, "prepared.txt");
}

static bool is_ready(const char *mark)
{
    char *text = SDL_LoadFile(ready_file(), NULL);
    const bool same = text && !strcmp(text, mark);

    SDL_free(text);
    return same;
}

static void print_progress(float done, const char *what)
{
    printf("progress %.3f %s\n", done, what);
    fflush(stdout);
}

/* The last line a player reads. A fault of the chosen file asks for another one. */
static int refuse(LauncherText why, bool wrong_file, const char *detail)
{
    log_line(LOG_ERROR, "launcher", "%s %s", texts[0][why], detail ? detail : "");
    printf("%s%s\n", wrong_file ? "wrong-input game " : "", texts[0][why]);
    fflush(stdout);
    return 1;
}

/* The unpacked disc that was prepared or played last, or any. */
static int unpacked_disc(void)
{
    int found = -1;

    for (int i = 0; i < DISCS; i++)
        if (exists(path_in(folder_of(i), "default.xbe")) && (found < 0 || i == setting(SETTING_DISC) - 1))
            found = i;
    return found;
}

int launcher_prepare(const char *home, const char *user, const char *image)
{
    char mark[160];
    LauncherText step = T_COUNT;
    float done = -1;

    open_folders(home, user);
    find_tools();
    if (!image[0]) {
        const int disc = unpacked_disc();

        if (disc < 0)
            return refuse(T_NO_FILE, true, "no disc is prepared yet");
        SDL_snprintf(mark, sizeof mark, "%s %s\n", version_revision(), discs[disc]->name);
        if (exists(library_of(disc)) && is_ready(mark)) {
            print_progress(1, "Already built");
            return 0;
        }
        SDL_RemovePath(ready_file());
        prepare(NULL, disc);
    } else {
        SDL_RemovePath(ready_file());
        prepare(image, -1);
    }
    if (page == PAGE_ERROR)
        return refuse(failure.text, false, failure.detail);
    while (!preparing_ended()) {
        if (progress.step != step || progress.done >= done + 0.005f) {
            step = progress.step;
            done = progress.done;
            print_progress(done, texts[0][step]);
        }
        SDL_Delay(50);
    }
    if (!strcmp(progress.error, "no-file"))
        return refuse(T_NO_FILE, true, progress.detail);
    if (!strcmp(progress.error, "not-a-disc"))
        return refuse(T_NOT_A_DISC, true, progress.detail);
    if (!strcmp(progress.error, "unknown-disc"))
        return refuse(T_UNKNOWN_DISC, true, progress.detail);
    if (!strcmp(progress.error, "no-space"))
        return refuse(T_NO_SPACE, false, NULL);
    if (!progress.finished || progress.disc < 0)
        return refuse(T_PREPARE_FAILED, false, progress.detail);
    setting_change(SETTING_DISC, progress.disc + 1);
    SDL_CreateDirectory(path_in(user_dir, "Texture packs"));
    SDL_snprintf(mark, sizeof mark, "%s %s\n", version_revision(), discs[progress.disc]->name);
    if (!SDL_SaveFile(ready_file(), mark, strlen(mark)))
        return refuse(T_PREPARE_FAILED, false, SDL_GetError());
    print_progress(1, "Ready to play");
    return 0;
}

int launcher_play(const char *home, const char *user, const char *const *more, int count)
{
    int code;

    open_folders(home, user);
    find_discs();
    log_discs();
    if (chosen < 0) {
        log_line(LOG_ERROR, "launcher", "no disc is prepared in %s", home_dir);
        return EXIT_NO_DISC;
    }
#ifdef _WIN32
    /* Only a program somebody just started may come to the front, and that is this one. */
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    if (!start_game(more, count))
        return 1;
    while (!ended(&game, take_game, &code))
        SDL_Delay(20);
    return code;
}

/* How long to wait for something to happen before the next picture, in milliseconds. With a picture that
 * moves, the screen's own pace is the pause. */
static int pause_after(bool again, bool busy)
{
    const SDL_WindowFlags flags = SDL_GetWindowFlags(ui_window());

    if (game_runs() && !diving)
        return 60;
    if (flags & SDL_WINDOW_HIDDEN)
        return again || diving ? 5 : 15;
    if (flags & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED))
        return 200;
    if (ui_moves())
        return flags & SDL_WINDOW_INPUT_FOCUS ? 0 : 33;
    return again ? 0 : busy ? 60 : 500;
}

int launcher_run(const char *home, const char *user)
{
    bool quit = false, again = true, drawn = false;
#ifdef __ANDROID__
    static char folder[1024];
    const bool known = data_folder_known(folder, sizeof folder);

    if (known)
        user = folder;
    /* A disc is prepared on while the player looks at something else, and that has to be followed. */
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
    android_watch();
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif
    open_folders(home, user);
    answer_lock = SDL_CreateMutex();
    if (!ui_open("The Found Expedition", setting(SETTING_GRAPHICS) == 1 ? "vulkan" : setting(SETTING_GRAPHICS) == 2 ? "direct3d12" : NULL)) {
        log_line(LOG_ERROR, "launcher", "cannot open the window: %s", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "The Found Expedition", SDL_GetError(), NULL);
        return 1;
    }
    choose_language();
    find_tools();
    find_discs();
    log_discs();
#ifdef __ANDROID__
    if (!known)
        ask_for_folder();
#endif
    load_script();
    update_tidy(user_dir);
    update_look(user_dir);

    while (!quit) {
        const UpdateState update = update_state();
        const bool busy = preparing.process || game_runs() || script.next || update == UPDATE_LOOKING
                          || page == PAGE_UPDATE || remaster_working() || SDL_GetAtomicInt(&all_textures.running);
        SDL_Event event;

        /* Looking for controllers takes a moment, so the table is there before. */
        pads_follow(drawn && !game_runs());
        if (SDL_WaitEventTimeout(&event, pause_after(again, busy))) {
            do {
                if ((event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                    && !game_runs())
                    quit = true;
                if (take_new_key(&event))
                    continue;
                ui_event(&event);
                pads_event(&event);
            } while (SDL_PollEvent(&event));
        }
        follow_dialog();
        follow_children();
#ifdef __ANDROID__
        show_work();
#endif
        quit |= follow_update();
        again = run_script(&quit);
#ifdef __ANDROID__
        /* There is nothing to draw on then, and an app without its pictures is the last one Android ends for memory. */
        if (android_is_away()) {
            ui_rest();
            continue;
        }
        if (!game_runs())
            ui_wake();
#endif
        if (game_runs() && !diving)
            continue;
        again |= pads_repeat();
        draw(&quit);
        again |= ui_end();
        drawn = true;
    }

    stop_preparing();
    for (int i = 0; i < 100 && preparing.process; i++) {
        int code;

        ended(&preparing, NULL, &code);
        SDL_Delay(50);
    }
    update_close();
    remaster_close();
    pack_list_close();
    ui_close();
    return 0;
}
