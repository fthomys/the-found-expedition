#include "recomp.h"
#include "../runtime/sha256.h"
#include "../runtime/xbe_form.h"
#include "recomp_key.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#endif

/* From a disc image to a game library, as the launcher has it done; the lines it prints
 * for the launcher are in docs/architecture/translating.md. */

enum { READ, UNPACK, PARSE, DISASM, RECOMP, ARRANGE, COMPILE, STEP_COUNT, STAGE_COUNT = 4 };
static const char *const STEPS[STEP_COUNT] = { "read", "unpack", "parse", "disasm", "recomp", "arrange", "compile" };
/* Seconds on the computer they were measured on, only to share out the bar; how fast
 * this one is shows after the first steps. */
static const double USUAL[STEP_COUNT] = { 1, 2, 1, 4, 3, 2, 40 };
/* The unpacked disc, the translation and the compiled code take 1.5 GB. */
static const uint64_t SPACE_NEEDED = 2ull << 30;
/* 250 functions a file: larger units can run the compiler out of memory. */
static const char *const LIFTING[] = { "--split", "250", "--game-name", "Pitfall: The Lost Expedition" };

static struct {
    SDL_Mutex *lock, *printing;
    bool runs[STEP_COUNT];
    int step;
    Uint64 started;
    double spent, expected;
    double (*part)(void);
    uint64_t done, total;           /* of the step, where that can be known */
    SDL_AtomicInt stop;
    SDL_Thread *thread;
} bar = { .step = -1 };

static void say(const char *format, ...)
{
    va_list arguments;

    SDL_LockMutex(bar.printing);
    va_start(arguments, format);
    vprintf(format, arguments);
    va_end(arguments);
    putchar('\n');
    fflush(stdout);
    SDL_UnlockMutex(bar.printing);
}

/* One line for the launcher's message: whitespace as single spaces. */
static char *one_line(const char *text, size_t longest)
{
    char *line = must(calloc(1, strlen(text) + 1));
    size_t length = 0;

    for (const char *at = text; *at && length < longest; at++) {
        const bool blank = *at == ' ' || (*at >= '\t' && *at <= '\r');

        if (!blank)
            line[length++] = *at;
        else if (length && line[length - 1] != ' ')
            line[length++] = ' ';
    }
    while (length && line[length - 1] == ' ')
        length--;
    line[length] = 0;
    return line;
}

static void stop_with(const char *kind, const char *detail)
{
    char *line = one_line(detail, 600);

    say("@error %s %s", kind, line);
    exit(1);
}

static void report_failure(const char *reason)
{
    char *line = one_line(reason, 600);

    say("@error failed %s", line);
}

static double fraction(void)
{
    return bar.total ? (double)bar.done / (double)bar.total : 0;
}

static void begin(int step, bool known_part)
{
    SDL_LockMutex(bar.lock);
    bar.step = step;
    bar.part = known_part ? fraction : NULL;
    bar.done = bar.total = 0;
    bar.started = SDL_GetTicks();
    SDL_UnlockMutex(bar.lock);
    say("@step %s", STEPS[step]);
}

static double end(void)
{
    double seconds;
    int step;

    SDL_LockMutex(bar.lock);
    step = bar.step;
    seconds = (double)(SDL_GetTicks() - bar.started) / 1000;
    bar.spent += seconds;
    bar.expected += USUAL[step];
    SDL_UnlockMutex(bar.lock);
    say("%s took %.0f s", STEPS[step], seconds);
    return seconds;
}

static void count_part(uint64_t done, uint64_t total)
{
    SDL_LockMutex(bar.lock);
    bar.done = done;
    bar.total = total;
    SDL_UnlockMutex(bar.lock);
}

static int SDLCALL show_progress(void *unused)
{
    (void)unused;
    while (!SDL_GetAtomicInt(&bar.stop)) {
        double before = 0, total = 0, done = 0, left = 0, pace, usual = 0, seconds;
        bool shown;

        for (int i = 0; i < 10 && !SDL_GetAtomicInt(&bar.stop); i++)
            SDL_Delay(50);
        SDL_LockMutex(bar.lock);
        shown = bar.step >= 0 && !SDL_GetAtomicInt(&bar.stop);
        if (shown) {
            for (int i = 0; i < STEP_COUNT; i++) {
                total += bar.runs[i] ? USUAL[i] : 0;
                before += bar.runs[i] && i < bar.step ? USUAL[i] : 0;
            }
            usual = USUAL[bar.step];
            /* Short steps say little about the speed of this computer. */
            pace = bar.expected > 30 ? bar.spent / bar.expected : 1.0;
            seconds = (double)(SDL_GetTicks() - bar.started) / 1000;
            /* A step that takes longer than expected comes closer to its end and never gets there. */
            done = bar.part ? bar.part() : 1 - pow(2, -1.6 * seconds / (usual * pace));
            done = done < 0 ? 0 : done > 0.99 ? 0.99 : done;
            left = (total - before - usual * done) * pace;
        }
        SDL_UnlockMutex(bar.lock);
        if (shown)
            say("@progress %.3f %d", (before + usual * done) / total, (int)(left + 0.5));
    }
    return 0;
}

static void end_everything(void)
{
#ifdef _WIN32
    /* The job ends with this program, and with it everything this one started. */
    TerminateProcess(GetCurrentProcess(), 1);
#else
    kill(0, SIGKILL);
#endif
}

#ifndef _WIN32
static void on_end(int signal_number)
{
    (void)signal_number;
    end_everything();
}

static int SDLCALL watch_parent(void *unused)
{
    const pid_t parent = getppid();

    (void)unused;
    while (getppid() == parent)
        SDL_Delay(250);
    end_everything();
    return 0;
}
#endif

static int SDLCALL watch_input(void *unused)
{
    (void)unused;
#ifdef _WIN32
    while (fgetc(stdin) != EOF)
        continue;
#else
    /* fgetc() would hold the lock of stdin, for which exit() may wait: on Linux it stayed. */
    for (ssize_t size = 1; size > 0 || (size < 0 && errno == EINTR);) {
        char part[64];

        size = read(STDIN_FILENO, part, sizeof part);
    }
#endif
    end_everything();
    return 0;
}

/* Ends, and all it started, once its standard input closes: so nothing goes on when the
 * launcher is closed or crashes. Where the input is the image, SIGTERM and the launcher's end count. */
static void watch(bool input_is_image)
{
#ifdef _WIN32
    HANDLE job = CreateJobObjectW(NULL, NULL);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;

    memset(&limits, 0, sizeof limits);
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)
        || !AssignProcessToJobObject(job, GetCurrentProcess()))
        say("the programs it starts are not tied to it (%lu): they may go on after it", GetLastError());
#else
    if (getpgrp() != getpid())
        setpgid(0, 0);
    if (input_is_image) {
        signal(SIGTERM, on_end);
        SDL_DetachThread(SDL_CreateThread(watch_parent, "watch", NULL));
        return;
    }
#endif
    (void)input_is_image;
    SDL_DetachThread(SDL_CreateThread(watch_input, "watch", NULL));
}

static char *last_lines(const char *path, int count)
{
    size_t size;
    char *text = (char *)read_whole(path, &size);
    size_t start = size;

    while (start && text[start - 1] == '\n')
        start--;
    for (int lines = 0; start && lines < count; start--)
        if (text[start - 1] == '\n' && ++lines == count)
            break;
    memmove(text, text + start, size - start + 1);
    return text;
}

/* One stage as a program of its own, with everything it prints in the log. */
static void run_stage(const char *log, const char *const *arguments)
{
    SDL_IOStream *out = SDL_IOFromFile(log, "ab");
    SDL_PropertiesID properties;
    SDL_Process *process;
    int code = 1;

    if (!out)
        fail("Cannot write %s.", log);
    SDL_IOprintf(out, "$ recomp");
    for (int i = 1; arguments[i]; i++)
        SDL_IOprintf(out, " %s", arguments[i]);
    SDL_IOprintf(out, "\n");
    SDL_FlushIO(out);
    properties = SDL_CreateProperties();
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)arguments);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_REDIRECT);
    SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_POINTER, out);
    SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    process = SDL_CreateProcessWithProperties(properties);
    SDL_DestroyProperties(properties);
    if (!process)
        fail("Cannot start %s: %s", arguments[0], SDL_GetError());
    SDL_WaitProcess(process, true, &code);
    SDL_DestroyProcess(process);
    SDL_CloseIO(out);
    if (code) {
        char *tail = last_lines(log, 15);

        fail("recomp %s failed, see %s\n%s", arguments[1], log, tail);
    }
}

static char *hash_text(const char *text)
{
    char hex[65];

    sha256_hex(text, strlen(text), hex);
    return text_copy(hex);
}

static char *seed_file(const char *name)
{
    char *path = text_format("%s/config/%s", recomp_root(), name);

    if (is_file(path))
        return path;
    free(path);
    return NULL;
}

/* What each stage's result depends on: the seeds, the sources of recomp, and our hooks for
 * the last one. */
static void stage_keys(const char *version, char *keys[STAGE_COUNT])
{
    char *seeds[2] = { seed_file("common.seeds.json"), NULL }, *name = text_format("%s.seeds.json", version);
    char *inputs = text_copy(version), *hooks = hook_summary(version), *joined;

    seeds[1] = seed_file(name);
    for (int i = 0; i < 2; i++) {
        if (seeds[i]) {
            char *text = (char *)read_whole(seeds[i], NULL), *out = text;

            /* As Python read them, without the line ends of Windows. */
            for (const char *in = text; *in; in++)
                if (*in != '\r')
                    *out++ = *in;
            *out = 0;
            joined = text_format("%s%s", inputs, text);
            free(inputs);
            free(text);
            inputs = joined;
        }
        free(seeds[i]);
    }
    joined = text_format("%s%s", inputs, RECOMP_KEY);
    keys[0] = keys[1] = hash_text(joined);
    free(joined);
    joined = text_format("%s without hooks", keys[0]);
    keys[2] = hash_text(joined);
    free(joined);
    joined = text_format("%s %s", keys[0], hooks);
    keys[3] = hash_text(joined);
    free(joined);
    free(hooks);
    free(inputs);
    free(name);
}

static void write_stamp(const char *path, char *const *keys, const bool *have)
{
    FILE *file = fopen(path, "wb");
    bool any = false;

    if (!file)
        fail("Cannot write %s.", path);
    fputs("{", file);
    for (int i = 0; i < STAGE_COUNT; i++) {
        if (have[i]) {
            fprintf(file, "%s\n  \"%s\": \"%s\"", any ? "," : "", STEPS[PARSE + i], keys[i]);
            any = true;
        }
    }
    fputs(any ? "\n}" : "}", file);
    if (ferror(file) | fclose(file))
        fail("Cannot write %s.", path);
}

/* How long each stage took last time, for the lines of tools/recompile.py. */
static void write_times(const char *path, const long *times)
{
    FILE *file = fopen(path, "wb");
    bool any = false;

    if (!file)
        fail("Cannot write %s.", path);
    fputs("{", file);
    for (int i = 0; i < STAGE_COUNT; i++) {
        if (times[i] >= 0) {
            fprintf(file, "%s\n  \"%s\": %ld", any ? "," : "", STEPS[PARSE + i], times[i]);
            any = true;
        }
    }
    fputs(any ? "\n}" : "}", file);
    if (ferror(file) | fclose(file))
        fail("Cannot write %s.", path);
}

static void read_times(const char *path, long *times)
{
    char *text = is_file(path) ? (char *)read_whole(path, NULL) : NULL;

    for (int i = 0; i < STAGE_COUNT; i++) {
        char *quoted = text_format("\"%s\": ", STEPS[PARSE + i]);
        const char *at = text ? strstr(text, quoted) : NULL;

        times[i] = at ? strtol(at + strlen(quoted), NULL, 10) : -1;
        free(quoted);
    }
    free(text);
}

static void translate(const char *home, const char *version, int from)
{
    const char *self = program_path();
    char *game = text_format("%s/gen/%s", home, version), *xbe = text_format("%s/orig/%s/default.xbe", home, version);
    char *work = path_join(game, "analysis"), *log = path_join(game, "recompile.log");
    char *stamp_path = path_join(game, "stamp.json"), *times_path = path_join(game, "times.json");
    char *analysis = path_join(work, "default_analysis.json"), *disasm = path_join(work, "disasm");
    char *code = path_join(work, "code"), *source = path_join(game, "src"), *keys[STAGE_COUNT], *stamp;
    bool have[STAGE_COUNT];
    long times[STAGE_COUNT];
    int first = STAGE_COUNT;

    if (!make_folders(work))
        fail("Cannot make the folder %s.", work);
    stage_keys(version, keys);
    stamp = is_file(stamp_path) ? (char *)read_whole(stamp_path, NULL) : NULL;
    for (int i = STAGE_COUNT - 1; i >= 0; i--)
        if (!(have[i] = stored_key(stamp, STEPS[PARSE + i], keys[i])))
            first = i;
    first = from >= 0 && from < first ? from : first;
    if (first < STAGE_COUNT) {
        FILE *empty = fopen(log, "wb");

        if (!empty || fclose(empty))
            fail("Cannot write %s.", log);
    }
    read_times(times_path, times);
    for (int i = first; i < STAGE_COUNT; i++) {
        begin(PARSE + i, false);
        have[i] = false;
        write_stamp(stamp_path, keys, have);
        if (PARSE + i == PARSE) {
            const char *arguments[] = { self, "parse", xbe, "--json", analysis, NULL };

            run_stage(log, arguments);
        } else if (PARSE + i == DISASM) {
            char *listings = path_join(disasm, "asm"), *cache = path_join(disasm, ".disasm_cache.json");
            char *toolkit = path_join(recomp_root(), "xboxrecomp"), *name = text_format("%s.seeds.json", version);
            char *seeds[2] = { seed_file("common.seeds.json"), seed_file(name) };
            const char *arguments[16] = { self, "disasm", xbe, "--analysis-json", analysis, "-o", disasm };
            int count = 7;

            make_folders(listings);
            /* With it the toolkit would take our files for its own, whatever the seeds were. */
            SDL_RemovePath(cache);
            for (int j = 0; j < 2; j++) {
                if (seeds[j]) {
                    arguments[count++] = "--seed-functions";
                    arguments[count++] = seeds[j];
                }
            }
            /* 140 MB to read in, which only our tools for development do. */
            if (is_folder(toolkit))
                arguments[count++] = "--listing";
            arguments[count] = NULL;
            run_stage(log, arguments);
            for (int j = 0; j < 2; j++)
                free(seeds[j]);
            free(name);
            free(toolkit);
            free(cache);
            free(listings);
        } else if (PARSE + i == RECOMP) {
            char *found = path_join(disasm, "functions.json");
            const char *arguments[] = { self, "lift", xbe, "--analysis-json", analysis, "--functions", found,
                                        "--gen-dir", code, LIFTING[0], LIFTING[1], LIFTING[2], LIFTING[3], NULL };

            if (!remove_tree(code) || !make_folders(code))
                fail("Cannot empty the folder %s.", code);
            run_stage(log, arguments);
            free(found);
        } else {
            const char *arguments[] = { self, "arrange", code, source, version, NULL };

            run_stage(log, arguments);
        }
        have[i] = true;
        write_stamp(stamp_path, keys, have);
        times[i] = (long)(end() + 0.5);
        write_times(times_path, times);
    }
    for (int i = 0; i < STAGE_COUNT; i++)
        if (i != 1)
            free(keys[i]);
    free(stamp);
    free(source);
    free(code);
    free(disasm);
    free(analysis);
    free(times_path);
    free(stamp_path);
    free(log);
    free(work);
    free(xbe);
    free(game);
}

static void count_bytes(uint64_t bytes, void *total)
{
    SDL_LockMutex(bar.lock);
    bar.done += bytes;
    bar.total = *(uint64_t *)total;
    SDL_UnlockMutex(bar.lock);
}

/* Unpacks the image into orig/<version>/, which is there only when it is complete. */
static const char *unpack(const char *home, const char *disc_image)
{
    char *orig = path_join(home, "orig"), *gen = path_join(home, "gen"), **names, *installed, *partial, *xbe;
    const char *version;
    uint64_t size;
    size_t count;
    DiscError error;
    Disc *disc;

    begin(READ, false);
    if (!make_folders(orig) || !make_folders(gen))
        fail("Cannot make the folders in %s.", home);
    /* What is left when the last time was cut short. */
    names = folder_names(orig, &count);
    for (size_t i = 0; i < count; i++) {
        if (names[i][0] == '.' && strchr(names[i], '-')) {
            char *left = path_join(orig, names[i]);

            remove_tree(left);
            free(left);
        }
    }
    free_names(names);
    if (!(disc = disc_open(disc_image, &error)))
        stop_with(error == DISC_NO_FILE ? "no-file" : "not-a-disc", disc_problem);
    if (!(version = disc_version(disc)))
        stop_with(!disc_readable(disc_image) ? "no-file" : disc_unknown ? "unknown-disc" : "not-a-disc", disc_problem);
    end();
    say("@disc %s", version);
    installed = text_format("%s/%s", orig, version);
    partial = text_format("%s/.unpacking-%s", orig, version);
    xbe = path_join(installed, "default.xbe");
    if (!is_file(xbe)) {
        if (free_space(orig) < SPACE_NEEDED) {
            char gigabytes[16];

            snprintf(gigabytes, sizeof gigabytes, "%llu", (unsigned long long)(SPACE_NEEDED >> 30));
            stop_with("no-space", gigabytes);
        }
        size = disc_size(disc);
        remove_tree(partial);
        begin(UNPACK, true);
        if (!disc_unpack(disc, partial, count_bytes, &size))
            stop_with(disc_readable(disc_image) ? "failed" : "no-file", disc_problem);
        if (!remove_tree(installed) || !rename_path(partial, installed))
            fail("Cannot move %s to %s: %s", partial, installed, SDL_GetError());
        end();
    }
    disc_close(disc);
    free(xbe);
    free(partial);
    free(installed);
    free(gen);
    free(orig);
    return version;
}

/* Three quarters of the cores; on a phone half of them, as more make it hot sooner than done. Its memory is mostly
 * taken, and Android ends apps when it runs out, so 1 GB of what is free stays so (docs/android.md). */
static int most_compilers(void)
{
#ifdef __ANDROID__
    enum { STAYS_FREE = 1024, EACH = 200 /* MB */ };
    const int cores = SDL_max(1, SDL_GetNumLogicalCPUCores() / 2);
    FILE *file = fopen("/proc/meminfo", "r");
    long available = 0;
    char line[128];

    while (file && fgets(line, sizeof line, file) && sscanf(line, "MemAvailable: %ld kB", &available) != 1)
        continue;
    if (file)
        fclose(file);
    say("%ld MB of memory are free", available >> 10);
    return SDL_clamp((int)((available >> 10) - STAYS_FREE) / EACH, 1, cores);
#else
    return SDL_max(1, SDL_GetNumLogicalCPUCores() * 3 / 4);
#endif
}

/* A disc that is unpacked already has to be the version it is named after. */
static const char *installed_version(const char *home, const char *version)
{
    char *path = text_format("%s/orig/%s/default.xbe", home, version), hash[65];
    size_t size;
    uint8_t *data;
    const char *found;

    if (!is_file(path))
        fail("No disc of %s in %s/orig.", version, home);
    data = read_whole(path, &size);
    xbe_known_hash(data, size, hash);
    free(data);
    found = version_by_hash(hash);
    if (!found || strcmp(found, version))
        fail("%s holds %s.", path, found ? found : "no known version");
    free(path);
    return version;
}

static void count_compiled(size_t done, size_t total, void *unused)
{
    (void)unused;
    count_part(done, total);
}

int prepare_main(int argc, char **argv)
{
    static const char usage[] = "recomp prepare IMAGE [--home FOLDER] [--watch] [--no-compile]\n"
                                "recomp prepare --again VERSION [--home FOLDER] [--watch] [--no-compile] [--from STAGE]";
    const char *disc_image = NULL, *again = NULL, *given = NULL, *home, *version;
    bool watching = false, compiling = true;
    int from = -1;

    for (int i = 0; i < argc; i++) {
        if (!strcmp(argv[i], "--again") && i + 1 < argc)
            again = argv[++i];
        else if (!strcmp(argv[i], "--home") && i + 1 < argc)
            given = argv[++i];
        else if (!strcmp(argv[i], "--watch"))
            watching = true;
        else if (!strcmp(argv[i], "--no-compile"))
            compiling = false;
        else if (!strcmp(argv[i], "--from") && i + 1 < argc) {
            for (from = 0; from < STAGE_COUNT && strcmp(STEPS[PARSE + from], argv[i + 1]); from++)
                continue;
            if (from == STAGE_COUNT)
                fail("recomp prepare: no stage %s, only parse, disasm, recomp and arrange", argv[i + 1]);
            i++;
        } else if (!disc_image && (argv[i][0] != '-' || !argv[i][1]))
            disc_image = argv[i];
        else
            fail("recomp prepare: what is %s?\n%s", argv[i], usage);
    }
    if (!disc_image == !again)
        fail("%s", usage);
    bar.lock = SDL_CreateMutex();
    bar.printing = SDL_CreateMutex();
    fail_report = report_failure;
    if (watching)
        watch(disc_image && !strcmp(disc_image, "-"));
    home = home_folder(given);
    if (!make_folders(home))
        fail("Cannot make the folder %s.", home);
    for (int i = 0; i < STEP_COUNT; i++)
        bar.runs[i] = !(again && (i == READ || i == UNPACK)) && !(!compiling && i == COMPILE);
    bar.thread = SDL_CreateThread(show_progress, "progress", NULL);

    say("recomp %.12s on %s", RECOMP_KEY, SDL_GetPlatform());
    say("translator %s, discs in %s, %llu GB free", recomp_root(), home, (unsigned long long)(free_space(home) >> 30));
    if (compiling) {
        /* Looked for now, not after a minute of translating. */
        char *clang = find_clang();

        say("compiler %s", clang);
        free(clang);
    }
    version = again ? installed_version(home, again) : unpack(home, disc_image);
    if (again && compiling) {
        /* Asked for because it does not work: not even a library that looks up to date stays. */
        char *library = library_path(home, version);

        SDL_RemovePath(library);
        free(library);
    }
    translate(home, version, from);
    if (compiling) {
        begin(COMPILE, true);
        compile_library(home, version, most_compilers(), "-O1", count_compiled, NULL);
        end();
    }
    SDL_SetAtomicInt(&bar.stop, 1);
    SDL_WaitThread(bar.thread, NULL);
    say("@done %s", version);
    return 0;
}
