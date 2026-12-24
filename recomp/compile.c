#include "recomp.h"
#include "../runtime/sha256.h"

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <sys/stat.h>
#endif

/* Compiles a disc's code into its game library with clang and lld alone: runtime/library/ has what the
 * code uses, and the program supplies the rest when it loads the library (runtime/game_library.h). */

#ifdef _WIN32
#define EXE ".exe"
#define SUFFIX ".dll"
#define TARGET "--target=x86_64-w64-windows-gnu"
#elif defined(__APPLE__)
#define EXE ""
#define SUFFIX ".dylib"
#if defined(__aarch64__)
#define TARGET "--target=arm64-apple-macos11.0"
#else
#define TARGET "--target=x86_64-apple-macos11.0"
#endif
#elif defined(__ANDROID__)
#define EXE ""
#define SUFFIX ".so"
/* From Android 10 on the registers are found as on Linux (thread-local variables of the system's loader). */
#define TARGET "--target=aarch64-linux-android30"
#else
#define EXE ""
#define SUFFIX ".so"
#if defined(__aarch64__)
#define TARGET "--target=aarch64-linux-gnu"
#else
#define TARGET "--target=x86_64-linux-gnu"
#endif
#endif

/* The clang in a package compiles for Windows unless it is told, so the target is named always.
 * Without the unwind tables a crash report cannot follow the calls. */
static const char *const FLAGS[] = {
    "-w", "-ffreestanding", "-nostdlibinc", "-fno-strict-aliasing", "-ffp-contract=off", "-fno-math-errno",
    "-fno-stack-protector", "-fvisibility=hidden", "-fasynchronous-unwind-tables", TARGET,
#ifndef _WIN32
    "-fPIC",
#endif
#ifdef __ANDROID__
    /* Else it calls functions of its runtime library for atomic operations, which is not linked. */
    "-mno-outline-atomics",
#endif
};
enum { FLAG_COUNT = sizeof FLAGS / sizeof *FLAGS };

char *library_path(const char *home, const char *version)
{
    return text_format("%s/gen/%s/game" SUFFIX, home, version);
}

#ifndef __ANDROID__
static char *search_path(const char *name)
{
    const char *path = SDL_getenv("PATH");
#ifdef _WIN32
    const char separator = ';';
#else
    const char separator = ':';
#endif

    for (const char *part = path; part && *part;) {
        const char *end = strchr(part, separator);
        const size_t length = end ? (size_t)(end - part) : strlen(part);
        char *folder = text_format("%.*s", (int)length, part), *found = path_join(folder, name);

        free(folder);
        if (length && is_file(found))
            return found;
        free(found);
        part += length + (end != NULL);
    }
    return NULL;
}
#endif

#ifdef __ANDROID__
/* clang and lld are one program there, whose first argument says which (tools/android_clang.py). */
#define CLANG(clang) clang, "clang"

char *find_clang(void)
{
    char *folder = text_copy(program_path()), *found;

    *strrchr(folder, '/') = 0;
    found = path_join(folder, "libllvm.so");
    free(folder);
    if (!is_file(found))
        fail("The app has no compiler at %s.", found);
    return found;
}
#else
#define CLANG(clang) clang

char *find_clang(void)
{
    const char *named = SDL_getenv("FE_CLANG");
    char *bundled = text_format("%s/clang/bin/clang" EXE, recomp_root()), *found;

    if (named && *named) {
        free(bundled);
        return path_join(named, "clang" EXE);
    }
    if (is_file(bundled))
        return bundled;
    free(bundled);
    if ((found = search_path("clang" EXE)))
        return found;
#ifdef _WIN32
    {
        const char *programs = SDL_getenv("ProgramFiles(x86)");
        char *vswhere = text_format("%s/Microsoft Visual Studio/Installer/vswhere.exe", programs ? programs : "C:/Program Files (x86)");
        const char *arguments[] = { vswhere, "-latest", "-products", "*", "-find", "VC\\Tools\\Llvm\\x64\\bin\\clang.exe", NULL };
        int code = 1;
        char *output = is_file(vswhere) ? run_program(arguments, &code) : NULL;

        free(vswhere);
        if (output && !code && strcspn(output, "\r\n")) {
            output[strcspn(output, "\r\n")] = 0;
            if (is_file(output))
                return output;
        }
        free(output);
        fail("No clang found. Add \"C++ Clang tools for Windows\" in the Visual Studio installer, or name the folder "
             "of another clang in FE_CLANG.");
    }
#else
    fail("No clang found. Install clang and lld, or name the folder of clang in FE_CLANG.");
#endif
}
#endif

typedef struct {
    char *data;
    size_t length, room;
} Bytes;

static void append(Bytes *bytes, const void *part, size_t length)
{
    if (bytes->length + length + 1 > bytes->room) {
        bytes->room = 2 * (bytes->length + length) + 256;
        bytes->data = must(realloc(bytes->data, bytes->room));
    }
    memcpy(bytes->data + bytes->length, part, length);
    bytes->length += length;
    bytes->data[bytes->length] = 0;
}

static void append_file(Bytes *bytes, const char *path)
{
    size_t size;
    uint8_t *data = read_whole(path, &size);

    append(bytes, data, size);
    free(data);
}

static void headers_below(const char *folder, const char *inside, char ***paths, size_t *count)
{
    size_t name_count;
    char **names = folder_names(folder, &name_count);

    for (size_t i = 0; i < name_count; i++) {
        char *path = path_join(folder, names[i]), *relative = inside[0] ? path_join(inside, names[i]) : text_copy(names[i]);
        const size_t length = strlen(names[i]);

        if (is_folder(path)) {
            headers_below(path, relative, paths, count);
            free(relative);
        } else if (length > 2 && !strcmp(names[i] + length - 2, ".h")) {
            *paths = must(realloc((void *)*paths, (*count + 1) * sizeof **paths));
            (*paths)[(*count)++] = relative;
        } else {
            free(relative);
        }
        free(path);
    }
    free_names(names);
}

static int by_text(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* What every object depends on, without the folders, which change at each start of an AppImage.
 * Another input here, or another order, compiles every player's library again. */
static void shared_digest(const char *clang, const char *optimisation, const char *source, uint8_t digest[32])
{
    const char *version_arguments[] = { CLANG(clang), "--version", NULL };
    const char *root = recomp_root();
    char *ours = path_join(root, "runtime/library"), **headers = NULL, hex[65], **names;
    size_t count = 0, name_count;
    int code;
    char *version = run_program(version_arguments, &code);
    Bytes all = { 0 };

    if (!version || code)
        fail("%s does not run: %s", clang, version ? version : SDL_GetError());
    append(&all, version, strcspn(version, "\r\n"));
    for (int i = 0; i < FLAG_COUNT; i++) {
        append(&all, FLAGS[i], strlen(FLAGS[i]));
        append(&all, " ", 1);
    }
    append(&all, optimisation, strlen(optimisation));
    headers_below(ours, "", &headers, &count);
    qsort((void *)headers, count, sizeof *headers, by_text);
    for (size_t i = 0; i < count; i++) {
        char *path = path_join(ours, headers[i]);

        append_file(&all, path);
        free(path);
        free(headers[i]);
    }
    free((void *)headers);
    for (int i = 0; i < 3; i++) {
        static const char *const fixed[] = { "runtime/game_library.h", "build/toolkit/templates/runtime/recomp_types.h",
                                             "build/toolkit/src/kernel/recomp_regs.h" };
        char *path = path_join(root, fixed[i]);

        append_file(&all, path);
        free(path);
    }
    names = folder_names(source, &name_count);
    for (size_t i = 0; i < name_count; i++) {
        const size_t length = strlen(names[i]);

        if (length > 2 && !strcmp(names[i] + length - 2, ".h")) {
            char *path = path_join(source, names[i]);

            append_file(&all, path);
            free(path);
        }
    }
    free_names(names);
    sha256_hex(all.data, all.length, hex);
    for (int i = 0; i < 32; i++)
        digest[i] = (uint8_t)strtoul((char[3]){ hex[2 * i], hex[2 * i + 1], 0 }, NULL, 16);
    free(all.data);
    free(version);
    free(ours);
}

typedef struct {
    char *name, *path, key[65];
    int64_t size;
    bool compiled;
} Unit;

static int largest_first(const void *a, const void *b)
{
    const int64_t x = (*(const Unit *const *)a)->size, y = (*(const Unit *const *)b)->size;

    return (x < y) - (x > y);
}

bool stored_key(const char *state, const char *name, const char *key)
{
    char *quoted = text_format("\"%s\": \"", name);
    const char *at = state ? strstr(state, quoted) : NULL;
    const bool same = at && !strncmp(at + strlen(quoted), key, 64) && at[strlen(quoted) + 64] == '"';

    free(quoted);
    return same;
}

static size_t stored_count(const char *state)
{
    size_t count = 0;

    for (const char *at = state; at && (at = strstr(at, "\": \"")); at += 4)
        count++;
    return count;
}

/* Next to the old one first, as this program can be ended at any time. */
static void write_state(const char *path, Unit *units, size_t count)
{
    char *draft = text_format("%s.new", path);
    FILE *file = fopen(draft, "wb");
    bool first = true;

    if (!file)
        fail("Cannot write %s.", draft);
    fputs("{", file);
    for (size_t i = 0; i < count; i++) {
        if (units[i].compiled) {
            fprintf(file, "%s\n \"%s\": \"%s\"", first ? "" : ",", units[i].name, units[i].key);
            first = false;
        }
    }
    fputs(first ? "}" : "\n}", file);
    if (ferror(file) | fclose(file) || !rename_path(draft, path))
        fail("Cannot write %s.", path);
    free(draft);
}

/* What clang had begun when it was ended. */
static void remove_drafts(const char *objects)
{
    size_t count;
    char **names = folder_names(objects, &count);

    for (size_t i = 0; names && i < count; i++) {
        const size_t length = strlen(names[i]);

        if (length > 6 && !strcmp(names[i] + length - 6, ".o.tmp")) {
            char *path = path_join(objects, names[i]);

            SDL_RemovePath(path);
            free(path);
        }
    }
    free_names(names);
}

typedef struct {
    SDL_Process *process;
    Unit *unit;
    char *command;
    Bytes output;
} Job;

static char *shown_command(const char *const *arguments)
{
    Bytes text = { 0 };

    for (int i = 0; arguments[i]; i++) {
        if (i)
            append(&text, " ", 1);
        append(&text, arguments[i], strlen(arguments[i]));
    }
    return text.data;
}

static void read_job(Job *job)
{
    SDL_IOStream *output = SDL_GetProcessOutput(job->process);
    char part[4096];
    size_t size;

    while (output && (size = SDL_ReadIO(output, part, sizeof part)) > 0)
        append(&job->output, part, size);
}

static void run_link(const char *const *arguments)
{
    int code;
    char *output = run_program(arguments, &code);

    if (!output || code) {
        char *command = shown_command(arguments);

        fail("%s\n%s", command, output ? output : SDL_GetError());
    }
    free(output);
}

#ifdef __ANDROID__
/* Without naming the program the library would not find its registers: Android looks for a name only in the libraries
 * that are asked for. */
static void link_library(const char *clang, const char *objects, const char *target)
{
    char *at_list = text_format("@%s/files.txt", objects), *folder = text_copy(clang), *program;

    *strrchr(folder, '/') = 0;
    program = path_join(folder, "libmain.so");
    {
        const char *arguments[] = { clang, "ld.lld", "-shared", "-z", "max-page-size=16384", "--eh-frame-hdr", "--hash-style=gnu",
                                    at_list, program, "-o", target, NULL };

        run_link(arguments);
    }
    /* Nobody has to write there again, and Android refuses to load what can still be changed in more and more places. */
    chmod(target, 0444);
    free(program);
    free(folder);
    free(at_list);
}
#else
static void link_library(const char *clang, const char *objects, const char *target)
{
    const char *root = recomp_root();
    char *list = path_join(objects, "files.txt"), *at_list = text_format("@%s", list);
    char *bundled_folder = path_join(root, "clang/bin"), *clang_folder = text_copy(clang);
    char *slash = strrchr(clang_folder, '/'), *backslash = strrchr(clang_folder, '\\');

    if (backslash > slash)
        slash = backslash;
    if (slash)
        *slash = 0;
#ifdef __APPLE__
    if (!strcmp(clang_folder, bundled_folder)) {
        /* Without Xcode, which a player does not have: with lld, against a stand-in for the program. */
        char *program = path_join(objects, "program"), *stand_in = path_join(root, "runtime/library/program.c");
        char *loader = text_format("-Wl,-bundle_loader,%s", program);
        const char *first[] = { clang, TARGET, "-nostdlib", "-fuse-ld=lld", "-ffreestanding",
                                "-Wl,-undefined,dynamic_lookup", stand_in, "-o", program, NULL };
        const char *second[] = { clang, TARGET, "-nostdlib", "-fuse-ld=lld", "-bundle", loader, at_list, "-o", target, NULL };

        run_link(first);
        run_link(second);
        free(loader);
        free(stand_in);
        free(program);
    } else {
        const char *arguments[] = { clang, TARGET, "-shared", "-nostdlib", at_list, "-o", target,
                                    "-Wl,-undefined,dynamic_lookup", "-lSystem", NULL };

        run_link(arguments);
    }
#elif defined(_WIN32)
    {
        /* The .pdb gives a crash report the names of the game's functions. */
        char *pdb = text_format("-Wl,--pdb=%.*s.pdb", (int)(strlen(target) - strlen(SUFFIX)), target);
        const char *arguments[] = { clang, TARGET, "-shared", "-nostdlib", at_list, "-o", target, "-fuse-ld=lld",
                                    "-Wl,--entry,DllMainCRTStartup", pdb, NULL };

        run_link(arguments);
        free(pdb);
    }
#else
    {
        const char *arguments[] = { clang, TARGET, "-shared", "-nostdlib", at_list, "-o", target, "-fuse-ld=lld", NULL };

        run_link(arguments);
    }
#endif
    free(clang_folder);
    free(bundled_folder);
    free(at_list);
    free(list);
}
#endif

static char *with_suffix(const char *path, const char *suffix)
{
    return text_format("%.*s%s", (int)(strlen(path) - strlen(SUFFIX)), path, suffix);
}

static void replace_file(const char *from, const char *to)
{
    if (is_file(from) && !rename_path(from, to))
        fail("Cannot replace %s: %s", to, SDL_GetError());
}

size_t compile_library(const char *home, const char *version, int jobs, const char *optimisation,
                       CompileProgress progress, void *data)
{
    const char *root = recomp_root();
    char *game = text_format("%s/gen/%s", home, version), *source = path_join(game, "src");
    char *objects = path_join(game, "objects"), *target = library_path(home, version), *clang = find_clang();
    char *state_path = path_join(objects, "state.json"), *state = NULL, **names, *flags[FLAG_COUNT + 8];
    char *includes[5] = { source, path_join(root, "runtime/library/include"), path_join(root, "build/toolkit/templates/runtime"),
                          path_join(root, "build/toolkit/src/kernel"), path_join(root, "runtime") };
    char *prelude = path_join(root, "runtime/library/library.h");
    size_t name_count, unit_count = 0, todo_count = 0, done = 0;
    Unit *units, **todo;
    Job *running;
    uint8_t digest[32];
    Bytes list = { 0 };
    int flag_count = 0, failed = -1;
    Uint64 written = 0;

    if (!(names = folder_names(source, &name_count)))
        fail("Nothing to compile in %s.", source);
    if (!make_folders(objects))
        fail("Cannot make the folder %s.", objects);
    remove_drafts(objects);
    shared_digest(clang, optimisation, source, digest);
    for (int i = 0; i < FLAG_COUNT; i++)
        flags[flag_count++] = text_copy(FLAGS[i]);
    flags[flag_count++] = text_copy(optimisation);
    for (int i = 0; i < 5; i++)
        flags[flag_count++] = text_format("-I%s", includes[i]);
#ifdef __ANDROID__
    flags[flag_count++] = text_format("-resource-dir=%s/clang", root);
#endif
    if (is_file(state_path))
        state = (char *)read_whole(state_path, NULL);

    units = must(calloc(name_count + 1, sizeof *units));
    todo = must(calloc(name_count + 1, sizeof *todo));
    units[unit_count++] = (Unit){ text_copy("library.c"), path_join(root, "runtime/library/library.c"), "", 0, false };
    for (size_t i = 0; i < name_count; i++) {
        const size_t length = strlen(names[i]);

        if (length > 2 && !strcmp(names[i] + length - 2, ".c"))
            units[unit_count++] = (Unit){ text_copy(names[i]), path_join(source, names[i]), "", 0, false };
    }
    free_names(names);
    for (size_t i = 0; i < unit_count; i++) {
        char *object = text_format("%s/%.*s.o", objects, (int)(strlen(units[i].name) - 2), units[i].name);
        Bytes keyed = { 0 };

        append(&keyed, digest, sizeof digest);
        append_file(&keyed, units[i].path);
        sha256_hex(keyed.data, keyed.length, units[i].key);
        units[i].size = (int64_t)keyed.length;
        units[i].compiled = stored_key(state, units[i].name, units[i].key) && is_file(object);
        if (!units[i].compiled)
            todo[todo_count++] = &units[i];
        free(keyed.data);
        free(object);
    }
    if (!todo_count && is_file(target) && stored_count(state) == unit_count) {
        free(state);
        return 0;
    }
    /* The largest first, so that no long one is left over at the end. */
    qsort((void *)todo, todo_count, sizeof *todo, largest_first);

    jobs = jobs < 1 ? 1 : jobs;
    running = must(calloc((size_t)jobs, sizeof *running));
    for (size_t next = 0; (next < todo_count && failed < 0) || done < next;) {
        bool busy = false;

        for (int slot = 0; slot < jobs && next < todo_count && failed < 0; slot++) {
            const char *arguments[FLAG_COUNT + 16];
            char *object;
            int count = 0;
            const bool own_prelude = !strcmp(todo[next]->name, "library.c") || !strcmp(todo[next]->name, "library_hooks.c");

            if (running[slot].process)
                continue;
            object = text_format("%s/%.*s.o", objects, (int)(strlen(todo[next]->name) - 2), todo[next]->name);
            arguments[count++] = clang;
#ifdef __ANDROID__
            arguments[count++] = "clang";
#endif
            for (int i = 0; i < flag_count; i++)
                arguments[count++] = flags[i];
            if (!own_prelude) {
                arguments[count++] = "-include";
                arguments[count++] = prelude;
            }
            arguments[count++] = "-c";
            arguments[count++] = todo[next]->path;
            arguments[count++] = "-o";
            arguments[count++] = object;
            arguments[count] = NULL;
            running[slot] = (Job){ start_program(arguments), todo[next], shown_command(arguments), { 0 } };
            free(object);
            if (!running[slot].process)
                fail("Cannot start %s: %s", clang, SDL_GetError());
            next++;
            busy = true;
        }
        for (int slot = 0; slot < jobs; slot++) {
            Job *job = &running[slot];
            int code;

            if (!job->process)
                continue;
            read_job(job);
            if (!SDL_WaitProcess(job->process, false, &code))
                continue;
            read_job(job);
            SDL_DestroyProcess(job->process);
            job->process = NULL;
            busy = true;
            done++;
            if (code && failed < 0) {
                failed = slot;
                continue;
            }
            job->unit->compiled = !code;
            /* Whoever cancels ends this program, and what was finished until then shall count. */
            if (SDL_GetTicks() - written >= 1000) {
                write_state(state_path, units, unit_count);
                written = SDL_GetTicks();
            }
            if (progress)
                progress(done, todo_count, data);
            free(job->command);
            free(job->output.data);
        }
        if (failed >= 0) {
            /* What is finished stays finished; the rest is stopped. */
            for (int slot = 0; slot < jobs; slot++) {
                if (running[slot].process && slot != failed) {
                    SDL_KillProcess(running[slot].process, true);
                    SDL_WaitProcess(running[slot].process, true, NULL);
                    SDL_DestroyProcess(running[slot].process);
                    running[slot].process = NULL;
                    done++;
                }
            }
            write_state(state_path, units, unit_count);
            fail("%s\n%s", running[failed].command, running[failed].output.data ? running[failed].output.data : "");
        }
        if (!busy)
            SDL_Delay(2);
    }
    write_state(state_path, units, unit_count);

    for (size_t i = 0; i < unit_count; i++) {
        char *object = text_format("\"%s/%.*s.o\"", objects, (int)(strlen(units[i].name) - 2), units[i].name);

        for (char *at = object; *at; at++)
            if (*at == '\\')
                *at = '/';
        if (i)
            append(&list, "\n", 1);
        append(&list, object, strlen(object));
        free(object);
    }
    {
        char *list_path = path_join(objects, "files.txt"), *slash = strrchr(target, '/');
        char *new_target = text_format("%.*snew-%s", (int)(slash + 1 - target), target, slash + 1);
        char *new_pdb = with_suffix(new_target, ".pdb"), *pdb = with_suffix(target, ".pdb");
        char *new_lib = with_suffix(new_target, ".lib");
        FILE *file = fopen(list_path, "wb");

        if (!file || fwrite(list.data, 1, list.length, file) != list.length || ferror(file) | fclose(file))
            fail("Cannot write %s.", list_path);
        link_library(clang, objects, new_target);
        replace_file(new_target, target);
        replace_file(new_pdb, pdb);
        SDL_RemovePath(new_lib);
        free(new_lib);
        free(pdb);
        free(new_pdb);
        free(new_target);
        free(list_path);
    }
    free(list.data);
    free(state);
    return todo_count;
}

static void show_progress(size_t done, size_t total, void *data)
{
    printf("\r%s: compiled %zu of %zu", (const char *)data, done, total);
}

int compile_main(int argc, char **argv)
{
    const char *home = NULL, *version = NULL, *level = "1";
    int jobs = SDL_GetNumLogicalCPUCores() * 3 / 4;
    char optimisation[16], *target;
    const Uint64 start = SDL_GetTicks();
    size_t count;

    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "-j") && i + 1 < argc)
            jobs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-O") && i + 1 < argc)
            level = argv[++i];
        else if (!strcmp(argv[i], "--home") && i + 1 < argc)
            home = argv[++i];
        else if (!version && argv[i][0] != '-')
            version = argv[i];
        else
            fail("recomp compile: what is %s?", argv[i]);
    }
    if (!version)
        fail("recomp compile VERSION [-j JOBS] [-O LEVEL] [--home FOLDER]");
    home = home_folder(home);
    snprintf(optimisation, sizeof optimisation, "-O%s", level);
    count = compile_library(home, version, jobs, optimisation, show_progress, (void *)version);
    target = library_path(home, version);
    printf("%s%s: %zu files in %.0f s\n", count ? "\n" : "", target, count, (double)(SDL_GetTicks() - start) / 1000);
    free(target);
    return 0;
}
