#include "update.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "../log.h"
#include "../settings.h"
#include "../sha256.h"
#include "../version.h"

/* The notes of each release end with "<!-- build sha=abc1234 time=1766248061 version=v0.1.0 -->",
 * which the CI writes. Newer is what was committed later than this program's own commit. */
#define RELEASES "https://api.github.com/repos/fthomys/the-found-expedition/releases"
#define FILES "https://github.com/fthomys/the-found-expedition/"
#define PROGRAM "the-found-expedition"

static SDL_AtomicInt state, cancelled;
static SDL_Thread *thread;
static UpdateChannel channel;
static char folder[1100];       /* for what is downloaded */
static char version[96], page[400], address[1200], file[1400], checksum[65], error[600];
static Sint64 size;

static void fail(const char *why, const char *detail)
{
    if (SDL_GetAtomicInt(&cancelled)) {
        log_line(LOG_INFO, "update", "cancelled");
        SDL_SetAtomicInt(&state, UPDATE_CANCELLED);
        return;
    }
    SDL_snprintf(error, sizeof error, "%s%s%s", why, detail && *detail ? ": " : "", detail ? detail : "");
    log_line(LOG_WARN, "update", "%s", error);
    SDL_SetAtomicInt(&state, UPDATE_FAILED);
}

static bool exists(const char *path)
{
    return SDL_GetPathInfo(path, NULL);
}

/* A stand-in for GitHub, for tests. */
static const char *stand_in(void)
{
    const char *url = SDL_getenv("FE_UPDATE_URL");

    return url && *url ? url : NULL;
}

/* This package ------------------------------------------------------------- */

/* From version.txt, which tools/package.py puts beside the program. */
static const char *package_version(void)
{
    static char found[96];
    static bool read;
    char path[1200], *text;

    if (read)
        return found;
    read = true;
    SDL_snprintf(path, sizeof path, "%sversion.txt", SDL_GetBasePath());
    text = exists(path) ? SDL_LoadFile(path, NULL) : NULL;
    if (text) {
        SDL_strlcpy(found, text, sizeof found);
        found[strcspn(found, "\r\n")] = 0;
        SDL_free(text);
    }
    return found;
}

/* A tag with a hyphen, such as v0.2.0-rc1, is not a stable version. */
static bool is_stable(const char *name)
{
    return name[0] == 'v' && !strchr(name, '-');
}

bool update_packaged(void)
{
    const char *name = package_version();

    return stand_in() || name[0] == 'v' || !strncmp(name, "nightly", 7);
}

UpdateChannel update_channel(void)
{
    const int chosen = setting(SETTING_UPDATES);

    if (!update_packaged())
        return UPDATES_OFF;
    if (chosen != UPDATES_AS_PACKAGE)
        return (UpdateChannel)chosen;
    return is_stable(package_version()) ? UPDATES_STABLE : UPDATES_NIGHTLY;
}

#if !defined(_WIN32) && !defined(__APPLE__)
static const char *appimage(void)
{
    const char *path = SDL_getenv("APPIMAGE");

    return path && *path ? path : NULL;
}

/* The folder of an unpacked tar.gz, where the new one is unpacked, and where the old one goes. */
static void package_folders(char *now, char *fresh, char *old, size_t room)
{
    const char *name;
    size_t length;

    SDL_strlcpy(now, SDL_GetBasePath(), room);
    for (length = strlen(now); length > 1 && now[length - 1] == '/'; length--)
        now[length - 1] = 0;
    name = strrchr(now, '/') ? strrchr(now, '/') : now;
    SDL_snprintf(fresh, room, "%.*s/.%s.new", (int)(name - now), now, name + 1);
    SDL_snprintf(old, room, "%s.old", now);
}
#endif

#ifdef __APPLE__
/* The app this program runs in. */
static bool bundle(char *out, size_t room)
{
    const char *base = SDL_GetBasePath(), *end = strstr(base, ".app/Contents/");

    if (end)
        SDL_snprintf(out, room, "%.*s.app", (int)(end - base), base);
    return end != NULL;
}
#endif

static const char *package_suffix(void)
{
#if defined(__aarch64__) || defined(_M_ARM64)
#define MACHINE "arm64"
#else
#define MACHINE "x86_64"
#endif
#ifdef _WIN32
    return "-windows-" MACHINE "-setup.exe";
#elif defined(__APPLE__)
    return "-macos-" MACHINE ".dmg";
#else
    return appimage() ? "-linux-" MACHINE ".AppImage" : "-linux-" MACHINE ".tar.gz";
#endif
}

#ifndef _WIN32
static bool writable_parent(const char *path)
{
    char parent[1300], *end;

    SDL_strlcpy(parent, path, sizeof parent);
    end = strrchr(parent, '/');
    if (!end)
        return access(".", W_OK) == 0;
    *end = 0;
    return access(*parent ? parent : "/", W_OK) == 0;
}
#endif

bool update_possible(void)
{
#ifdef _WIN32
    char path[1200];

    /* The installer leaves its counterpart beside the program, a zip has none. */
    SDL_snprintf(path, sizeof path, "%sunins000.exe", SDL_GetBasePath());
    return stand_in() || exists(path);
#elif defined(__APPLE__)
    char app[1200];

    return bundle(app, sizeof app) && writable_parent(app);
#else
    char now[1200], fresh[1200], old[1200];

    if (appimage())
        return writable_parent(appimage());
    package_folders(now, fresh, old, sizeof now);
    return access(now, W_OK) == 0 && writable_parent(now);
#endif
}

/* Programs of the system --------------------------------------------------- */

static SDL_Process *launch(const char *const *arguments, bool alone)
{
    const SDL_PropertiesID properties = SDL_CreateProperties();
    SDL_Process *process;

    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
#ifdef _WIN32
    /* Without a console window. */
    alone = true;
#endif
    /* Elsewhere nobody can wait for one that runs alone. */
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, alone);
    process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    return process;
}

static bool run(const char *const *arguments)
{
    SDL_Process *process = launch(arguments, false);

    if (!process)
        return false;
    while (!SDL_WaitProcess(process, false, NULL)) {
        if (SDL_GetAtomicInt(&cancelled))
            SDL_KillProcess(process, true);
        SDL_Delay(30);
    }
    SDL_DestroyProcess(process);
    return !SDL_GetAtomicInt(&cancelled);
}

#ifndef __APPLE__
static bool start_alone(const char *const *arguments)
{
    SDL_Process *process = launch(arguments, true);

    SDL_DestroyProcess(process);
    return process != NULL;
}
#endif

/* Every system has curl, so the program needs no encryption of its own. It tells what went
 * wrong in a file, because on Windows one in the background has no exit code. */
static bool fetch(const char *from, const char *to, const char *accept)
{
    const char *curl = "curl";
    char header[96], said[1500], *text;
    SDL_PathInfo info;
#ifdef _WIN32
    char path[300];

    SDL_snprintf(path, sizeof path, "%s\\System32\\curl.exe", SDL_getenv("SystemRoot") ? SDL_getenv("SystemRoot") : "");
    if (exists(path))
        curl = path;
#endif
    SDL_snprintf(header, sizeof header, "Accept: %s", accept);
    SDL_snprintf(said, sizeof said, "%s.txt", to);
    SDL_RemovePath(to);
    if (!run((const char *const[]){ curl, "-fsSL", "--connect-timeout", "15", "--speed-time", "30", "--speed-limit", "1",
                                    "-A", PROGRAM, "-H", header, "-o", to, "--stderr", said, from, NULL })) {
        fail("The download did not start", SDL_GetError());
        return false;
    }
    text = exists(said) ? SDL_LoadFile(said, NULL) : NULL;
    SDL_RemovePath(said);
    if (text)
        text[strcspn(text, "\r\n")] = 0;
    if ((text && *text) || !SDL_GetPathInfo(to, &info) || !info.size) {
        fail("GitHub cannot be reached", text);
        SDL_free(text);
        return false;
    }
    SDL_free(text);
    return true;
}

/* GitHub's answer, read where it stands ------------------------------------ */

static const char *blanks(const char *at)
{
    return at + strspn(at, " \t\r\n");
}

/* Behind a value; NULL where the text ends before it does. */
static const char *json_end(const char *at)
{
    int depth = 0;

    do {
        at = blanks(at);
        if (*at == '"') {
            for (at++; *at != '"'; at++) {
                if (*at == '\\')
                    at++;
                if (!*at)
                    return NULL;
            }
            at++;
        } else if (*at == '{' || *at == '[') {
            depth++;
            at++;
        } else if (*at == '}' || *at == ']') {
            depth--;
            at++;
        } else if (*at == ',' || *at == ':') {
            at++;
        } else if (*at) {
            at += strcspn(at, ",:{}[]\" \t\r\n");
        } else {
            return NULL;
        }
    } while (depth > 0);
    return at;
}

static const char *json_member(const char *object, const char *name)
{
    const size_t length = strlen(name);

    object = object ? blanks(object) : "";
    while (*object == '{' || *object == ',') {
        const char *key = blanks(object + 1), *end = *key == '"' ? json_end(key) : NULL, *value;

        if (!end)
            return NULL;
        value = blanks(end);
        if (*value != ':')
            return NULL;
        value = blanks(value + 1);
        if ((size_t)(end - key) == length + 2 && !strncmp(key + 1, name, length))
            return value;
        end = json_end(value);
        object = end ? blanks(end) : "";
    }
    return NULL;
}

/* A text without escapes, as names, addresses and checksums are. */
static bool json_text(const char *value, char *out, size_t room)
{
    const size_t length = value && *value == '"' ? strcspn(value + 1, "\"\\") : 0;

    if (!length || value[1 + length] != '"' || length >= room)
        return false;
    SDL_strlcpy(out, value + 1, length + 1);
    return true;
}

static bool read_asset(const char *asset)
{
    const char *suffix = package_suffix();
    char name[200], digest[80];
    const char *bytes = json_member(asset, "size");

    /* The name becomes a file in our folder. */
    if (!json_text(json_member(asset, "name"), name, sizeof name) || strlen(name) < strlen(suffix)
        || strcmp(name + strlen(name) - strlen(suffix), suffix) || strpbrk(name, "/\\:"))
        return false;
    if (!json_text(json_member(asset, "browser_download_url"), address, sizeof address)
        || (!stand_in() && strncmp(address, FILES, strlen(FILES)))
        || !json_text(json_member(asset, "digest"), digest, sizeof digest) || strncmp(digest, "sha256:", 7) || !bytes) {
        address[0] = 0;
        return false;
    }
    SDL_strlcpy(checksum, digest + 7, sizeof checksum);
    size = SDL_strtoll(bytes, NULL, 10);
    SDL_snprintf(file, sizeof file, "%s%s", folder, name);
    return true;
}

static bool read_release(const char *release)
{
    const char *notes = json_member(release, "body"), *end = notes ? json_end(notes) : NULL, *mark = NULL;
    const char *assets = json_member(release, "assets");
    char commit[48] = "";
    long long when = 0;

    version[0] = address[0] = page[0] = 0;
    for (const char *at = notes; end && (at = strstr(at, "build sha=")) && at < end; at++)
        mark = at;
    if (!mark || sscanf(mark, "build sha=%47s time=%lld version=%95s", commit, &when, version) != 3) {
        fail("The release does not say which build it is", NULL);
        return false;
    }
    json_text(json_member(release, "html_url"), page, sizeof page);
    while (assets && (*assets == '[' || *assets == ',')) {
        assets = blanks(assets + 1);
        if (*assets != '{' || read_asset(assets))
            break;
        assets = json_end(assets);
        assets = assets ? blanks(assets) : NULL;
    }
    log_line(LOG_INFO, "update", "%s offers %s (%s), this is %s", channel == UPDATES_NIGHTLY ? "nightly" : "stable", version,
             commit, version_revision());
    SDL_SetAtomicInt(&state, address[0] && when > version_committed() ? UPDATE_OFFERED : UPDATE_NONE);
    return true;
}

static int SDLCALL look(void *unused)
{
    char url[500], answer[1200], *text;

    (void)unused;
    SDL_snprintf(url, sizeof url, "%s/%s", stand_in() ? stand_in() : RELEASES,
                 channel == UPDATES_NIGHTLY ? "tags/nightly" : "latest");
    SDL_snprintf(answer, sizeof answer, "%srelease.json", folder);
    if (!fetch(url, answer, "application/vnd.github+json"))
        return 0;
    text = SDL_LoadFile(answer, NULL);
    SDL_RemovePath(answer);
    if (text)
        read_release(text);
    else
        fail("GitHub's answer cannot be read", SDL_GetError());
    SDL_free(text);
    return 0;
}

/* Putting it in place ------------------------------------------------------ */

static void remove_tree(const char *path);

static SDL_EnumerationResult SDLCALL remove_one(void *unused, const char *in, const char *name)
{
    char path[1600];

    (void)unused;
    SDL_snprintf(path, sizeof path, "%s%s", in, name);
    remove_tree(path);
    return SDL_ENUM_CONTINUE;
}

/* A link goes first as the link it is, so nothing behind it is touched. */
static void remove_tree(const char *path)
{
    if (SDL_RemovePath(path))
        return;
    SDL_EnumerateDirectory(path, remove_one, NULL);
    SDL_RemovePath(path);
}

void update_tidy(const char *user_dir)
{
    SDL_snprintf(folder, sizeof folder, "%s/update/", user_dir);
#if !defined(_WIN32) && !defined(__APPLE__)
    if (update_packaged()) {
        char now[1200], fresh[1200], old[1200], path[1300];

        if (appimage()) {
            SDL_snprintf(path, sizeof path, "%s.old", appimage());
            SDL_RemovePath(path);
        } else {
            package_folders(now, fresh, old, sizeof now);
            SDL_snprintf(path, sizeof path, "%s/version.txt", old);
            if (exists(path))
                remove_tree(old);
            remove_tree(fresh);
        }
    }
#endif
    if (update_packaged() && exists(folder))
        remove_tree(folder);
}

#ifdef _WIN32
static bool install(void)
{
    char into[1200];
    const char *const arguments[] = { file, "/SILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/SP-", "/CLOSEAPPLICATIONS",
                                      into, "/RELAUNCH=1", NULL };

    SDL_snprintf(into, sizeof into, "/DIR=%s", SDL_GetBasePath());
    into[strlen(into) - 1] = 0;
    if (!start_alone(arguments))
        fail("The installer does not start", SDL_GetError());
    return SDL_GetAtomicInt(&state) == UPDATE_INSTALLING;
}
#elif defined(__APPLE__)
static SDL_EnumerationResult SDLCALL find_app(void *found, const char *in, const char *name)
{
    const size_t length = strlen(name);

    if (length < 5 || strcmp(name + length - 4, ".app"))
        return SDL_ENUM_CONTINUE;
    SDL_snprintf(found, 1400, "%s%s", in, name);
    return SDL_ENUM_SUCCESS;
}

static bool install(void)
{
    char now[1200], volume[1200], app[1400] = "", fresh[1300], old[1300], inside[1500];
    bool copied;

    if (!bundle(now, sizeof now)) {
        fail("This program is not inside an app", NULL);
        return false;
    }
    SDL_snprintf(volume, sizeof volume, "%svolume", folder);
    SDL_snprintf(fresh, sizeof fresh, "%s.new", now);
    SDL_snprintf(old, sizeof old, "%s.old", now);
    SDL_CreateDirectory(volume);
    remove_tree(fresh);
    remove_tree(old);
    run((const char *const[]){ "hdiutil", "attach", "-quiet", "-nobrowse", "-readonly", "-noautoopen", "-mountpoint",
                               volume, file, NULL });
    SDL_EnumerateDirectory(volume, find_app, app);
    copied = app[0] && run((const char *const[]){ "ditto", app, fresh, NULL });
    run((const char *const[]){ "hdiutil", "detach", "-quiet", volume, NULL });
    SDL_snprintf(inside, sizeof inside, "%s/Contents/MacOS/" PROGRAM, fresh);
    if (!copied || !exists(inside)) {
        fail("The download cannot be opened", NULL);
        return false;
    }
    if (rename(now, old) || rename(fresh, now)) {
        /* Back to the old one, or the player would be left with none. */
        rename(old, now);
        fail("The app cannot be replaced", now);
        return false;
    }
    remove_tree(old);
    /* Nothing of the environment reaches what `open` starts. */
    return run((const char *const[]){ "open", "-n", now, "--args", "--user-dir", SDL_getenv("FE_USER_DIR"), "--home",
                                      SDL_getenv("FE_LAUNCHER_HOME"), NULL });
}
#else
static bool replace(const char *now, const char *fresh, const char *old, const char *program)
{
    if (rename(now, old) || rename(fresh, now)) {
        rename(old, now);
        fail("The program cannot be replaced", now);
        return false;
    }
    /* Should this fail, the new one is in its place all the same. */
    start_alone((const char *const[]){ program, NULL });
    return true;
}

static bool install(void)
{
    char now[1200], fresh[1200], old[1300], program[1400], inside[1300];

    if (appimage()) {
        SDL_snprintf(old, sizeof old, "%s.old", appimage());
        if (chmod(file, 0755)) {
            fail("The download cannot be made a program", NULL);
            return false;
        }
        return replace(appimage(), file, old, appimage());
    }
    package_folders(now, fresh, old, sizeof now);
    remove_tree(fresh);
    SDL_CreateDirectory(fresh);
    SDL_snprintf(inside, sizeof inside, "%s/" PROGRAM, fresh);
    SDL_snprintf(program, sizeof program, "%s/" PROGRAM, inside);
    if (!run((const char *const[]){ "tar", "-xzf", file, "-C", fresh, NULL }) || !exists(program)) {
        fail("The download cannot be unpacked", NULL);
        return false;
    }
    SDL_snprintf(program, sizeof program, "%s/" PROGRAM, now);
    return replace(now, inside, old, program);
}
#endif

static int SDLCALL load_and_install(void *unused)
{
    char found[65] = "";
    size_t length = 0;
    void *data;

    (void)unused;
    if (!fetch(address, file, "application/octet-stream"))
        return 0;
    data = SDL_LoadFile(file, &length);
    if (data)
        sha256_hex(data, length, found);
    SDL_free(data);
    if (strcmp(found, checksum)) {
        SDL_RemovePath(file);
        fail("The download is damaged", NULL);
        return 0;
    }
    SDL_SetAtomicInt(&state, UPDATE_INSTALLING);
    log_line(LOG_INFO, "update", "putting %s in place", version);
    if (install())
        SDL_SetAtomicInt(&state, UPDATE_RESTART);
    return 0;
}

/* From the launcher's side -------------------------------------------------- */

static void in_background(SDL_ThreadFunction work, UpdateState now)
{
    SDL_CreateDirectory(folder);
    SDL_SetAtomicInt(&cancelled, 0);
    SDL_SetAtomicInt(&state, now);
    thread = SDL_CreateThread(work, "update", NULL);
    if (!thread)
        fail("No thread", SDL_GetError());
}

static bool works(UpdateState now)
{
    return now == UPDATE_LOOKING || now == UPDATE_LOADING || now == UPDATE_INSTALLING;
}

UpdateState update_state(void)
{
    const UpdateState now = (UpdateState)SDL_GetAtomicInt(&state);

    if (thread && !works(now)) {
        SDL_WaitThread(thread, NULL);
        thread = NULL;
    }
    return now;
}

static void stop(void)
{
    if (!thread)
        return;
    if (SDL_GetAtomicInt(&state) != UPDATE_INSTALLING)
        SDL_SetAtomicInt(&cancelled, 1);
    SDL_WaitThread(thread, NULL);
    thread = NULL;
}

void update_look(const char *user_dir)
{
    if (works(update_state())) {
        if (SDL_GetAtomicInt(&state) != UPDATE_LOOKING)
            return;
        stop();
    }
    SDL_SetAtomicInt(&state, UPDATE_NONE);
    channel = update_channel();
    if (channel == UPDATES_OFF)
        return;
    SDL_snprintf(folder, sizeof folder, "%s/update/", user_dir);
    in_background(look, UPDATE_LOOKING);
}

void update_start(const char *home_dir, const char *user_dir)
{
    if (update_state() != UPDATE_OFFERED)
        return;
    if (!update_possible()) {
        if (!SDL_OpenURL(page))
            log_line(LOG_WARN, "update", "cannot open %s: %s", page, SDL_GetError());
        return;
    }
#if !defined(_WIN32) && !defined(__APPLE__)
    /* On the same disk, so that it only has to be renamed. */
    if (appimage())
        SDL_snprintf(file, sizeof file, "%s.new", appimage());
#endif
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "FE_USER_DIR", user_dir, true);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "FE_LAUNCHER_HOME", home_dir, true);
    in_background(load_and_install, UPDATE_LOADING);
}

void update_cancel(void)
{
    if (SDL_GetAtomicInt(&state) == UPDATE_LOADING)
        SDL_SetAtomicInt(&cancelled, 1);
}

void update_close(void)
{
    stop();
    /* Once more: right after an update its installer was still in use. */
    if (folder[0] && update_packaged() && SDL_GetAtomicInt(&state) != UPDATE_RESTART)
        remove_tree(folder);
}

const char *update_version(void)
{
    return version;
}

const char *update_error(void)
{
    return error;
}

float update_progress(int *done, int *all)
{
    SDL_PathInfo info;
    const Uint64 loaded = SDL_GetPathInfo(file, &info) ? info.size : 0;

    *done = (int)(loaded >> 20);
    *all = (int)(size >> 20);
    return size > 0 ? SDL_min((float)loaded / (float)size, 1.0f) : 0;
}
