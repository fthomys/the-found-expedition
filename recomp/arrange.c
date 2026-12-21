#include "recomp.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* The translated functions sorted into files that change as little as possible: one for
 * every 16 KiB of the program, declaring only what it calls. A new function then moves
 * no other file's borders, and only what a change touches is compiled again. Our hooks
 * go in here too, as variables the program fills, so a new hook changes one file. */
enum { BYTES = 0x4000 };

typedef struct {
    char *text;
    size_t length, room;
} Buffer;

typedef struct {
    uint32_t address;
    Buffer code;
} Block;

typedef struct {
    char *name;
    Buffer text;
} Other;

static void add(Buffer *text, const char *part, size_t length)
{
    if (text->length + length + 1 > text->room) {
        text->room = 2 * (text->length + length) + 64;
        text->text = must(realloc(text->text, text->room));
    }
    memcpy(text->text + text->length, part, length);
    text->length += length;
    text->text[text->length] = 0;
}

static void add_text(Buffer *text, const char *part)
{
    add(text, part, strlen(part));
}

static void add_format(Buffer *text, const char *format, ...)
{
    va_list arguments;
    char part[512];

    va_start(arguments, format);
    vsnprintf(part, sizeof part, format, arguments);
    va_end(arguments);
    add_text(text, part);
}

/* Read as Python reads text: \r\n and \r become \n. */
static Buffer read_text(const char *path)
{
    size_t size, out = 0;
    char *data = (char *)read_whole(path, &size);

    for (size_t in = 0; in < size; in++) {
        if (data[in] == '\r') {
            data[out++] = '\n';
            in += in + 1 < size && data[in + 1] == '\n';
        } else {
            data[out++] = data[in];
        }
    }
    data[out] = 0;
    return (Buffer){ data, out, size + 1 };
}

static bool word_letter(char letter)
{
    return (letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z') || (letter >= '0' && letter <= '9')
           || letter == '_';
}

static bool upper_hex(const char *at, int count)
{
    for (int i = 0; i < count; i++)
        if (!((at[i] >= '0' && at[i] <= '9') || (at[i] >= 'A' && at[i] <= 'F')))
            return false;
    return true;
}

static bool python_space(char letter)
{
    return letter == ' ' || (letter >= '\t' && letter <= '\r') || (letter >= 0x1C && letter <= 0x1F);
}

/* "/ **", " * name", " * Original: 0x0001ABCD" at the start of a line opens a function. */
static bool block_at(const char *text, size_t at, size_t length, uint32_t *address)
{
    const char *line = text + at, *end = text + length;

    if ((at && text[at - 1] != '\n') || end - line < 8 || memcmp(line, "/**\n * ", 7))
        return false;
    line += 7;
    if (!word_letter(*line))
        return false;
    while (line < end && word_letter(*line))
        line++;
    if (end - line < 24 || memcmp(line, "\n * Original: 0x", 16) || !upper_hex(line + 16, 8))
        return false;
    *address = (uint32_t)strtoul((char[9]){ line[16], line[17], line[18], line[19], line[20], line[21], line[22],
                                            line[23], 0 }, NULL, 16);
    return true;
}

static void take_blocks(const char *path, const Buffer *text, Block **blocks, size_t *count)
{
    const char *stated = strstr(text->text, "Functions: ");
    size_t found = 0, start = 0;
    uint32_t address = 0;
    bool open = false;

    for (size_t at = 0; at <= text->length; at++) {
        uint32_t next = 0;
        const bool ends = at == text->length || block_at(text->text, at, text->length, &next);

        if (!ends)
            continue;
        if (open) {
            size_t length = at - start;

            while (length && python_space(text->text[start + length - 1]))
                length--;
            *blocks = must(realloc(*blocks, (*count + 1) * sizeof **blocks));
            (*blocks)[*count] = (Block){ address, { 0 } };
            add(&(*blocks)[*count].code, text->text + start, length);
            add_text(&(*blocks)[(*count)++].code, "\n\n");
            found++;
        }
        open = at < text->length;
        start = at;
        address = next;
    }
    if (!stated || strtoul(stated + 11, NULL, 10) != found)
        fail("%s has %s functions, %zu were recognised", path, stated ? stated + 11 : "no count of", found);
}

typedef struct {
    uint32_t address;
    bool replaces;
} Hook;

static int by_hook(const void *a, const void *b)
{
    const uint32_t x = ((const Hook *)a)->address, y = ((const Hook *)b)->address;

    return (x > y) - (x < y);
}

/* The rows HOOK_ENTER(0x...) and HOOK_REPLACE(0x...) of runtime/manual_<version>.c. */
static Hook *read_hooks(const char *version, size_t *count)
{
    char *name = text_format("runtime/manual_%s.c", version), *path = path_join(recomp_root(), name);
    const Buffer text = read_text(path);
    Hook *hooks = NULL;
    size_t kept = 0;

    *count = 0;
    for (const char *at = text.text; (at = strstr(at, "HOOK_")); at++) {
        const bool replaces = !strncmp(at + 5, "REPLACE(0x", 10), enters = !strncmp(at + 5, "ENTER(0x", 8);
        const char *digits = at + (replaces ? 15 : 13), *before = at;
        bool line_start = false;

        if (!replaces && !enters)
            continue;
        while (before > text.text && python_space(before[-1]))
            line_start |= *--before == '\n';
        if ((!line_start && before != text.text) || !upper_hex(digits, 8) || digits[8] != ',')
            continue;
        hooks = must(realloc(hooks, (*count + 1) * sizeof *hooks));
        hooks[(*count)++] = (Hook){ (uint32_t)strtoul(digits, NULL, 16), replaces };
    }
    /* The last row for an address counts. */
    for (size_t i = 0; i < *count; i++) {
        size_t j = 0;

        while (j < kept && hooks[j].address != hooks[i].address)
            j++;
        hooks[j] = hooks[i];
        kept += j == kept;
    }
    *count = kept;
    if (kept)
        qsort(hooks, kept, sizeof *hooks, by_hook);
    free(text.text);
    free(path);
    free(name);
    return hooks;
}

static size_t occurrences(const char *text, const char *part)
{
    size_t count = 0;

    for (const char *at = text; (at = strstr(at, part)); at += strlen(part))
        count++;
    return count;
}

static void add_hook(Block *block, bool replaces)
{
    char head[64], call[160];
    Buffer code = { 0 };
    const char *at;

    snprintf(head, sizeof head, "void sub_%08X(void)\n{\n", block->address);
    snprintf(call, sizeof call, "    extern void (*library_hook_%08X)(void);\n    library_hook_%08X();\n", block->address,
             block->address);
    if (occurrences(block->code.text, head) != 1)
        fail("no function to hook at %08X", block->address);
    at = strstr(block->code.text, head);
    add(&code, block->code.text, (size_t)(at - block->code.text));
    if (replaces) {
        add_format(&code, "void sub_%08X_original(void)\n{\n", block->address);
        add_text(&code, at + strlen(head));
        add_text(&code, head);
        add_text(&code, call);
        add_text(&code, "}\n\n");
    } else {
        add_text(&code, head);
        add_text(&code, call);
        add_text(&code, at + strlen(head));
    }
    free(block->code.text);
    block->code = code;
}

static Buffer hook_table(const Hook *hooks, size_t count)
{
    Buffer text = { 0 }, rows = { 0 };

    add_text(&text, "/* Our hooks, made by recomp arrange. Until the program fills them, the game\n"
                    " * runs as it is. */\n#include \"game_library.h\"\n\nstatic void nothing(void) {}\n\n");
    for (size_t i = 0; i < count; i++) {
        char original[64];

        snprintf(original, sizeof original, hooks[i].replaces ? "sub_%08X_original" : "nothing", hooks[i].address);
        if (hooks[i].replaces)
            add_format(&text, "extern void sub_%08X_original(void);\n", hooks[i].address);
        add_format(&text, "GuestFunction library_hook_%08X = %s;\n", hooks[i].address, original);
        add_format(&rows, "    { 0x%08Xu, %d, &library_hook_%08X, %s },\n", hooks[i].address, hooks[i].replaces,
                   hooks[i].address, original);
    }
    /* An array of nothing is not C: the last row ends the table. */
    add_text(&text, "\nconst GameLibraryHook library_hooks[] = {\n");
    if (rows.text)
        add_text(&text, rows.text);
    add_text(&text, "    { 0 }\n};\n");
    free(rows.text);
    return text;
}

/* The report of a call to nowhere uses stdio, which a library does not have. */
static void replace_stub_report(Buffer *text, const char *name)
{
    static const char start[] = "#include <stdio.h>", end[] = "fflush(stderr); } } while (0)\n";
    const char *from = strstr(text->text, start), *to = from ? strstr(from, end) : NULL;
    Buffer changed = { 0 };

    if (!to || (strstr(to, start) && strstr(strstr(to, start), end)))
        fail("%s does not look as expected", name);
    add(&changed, text->text, (size_t)(from - text->text));
    add_text(&changed, "void library_unresolved(uint32_t va);\n#define RECOMP_STUB_HIT(va) library_unresolved(va)\n");
    add_text(&changed, to + strlen(end));
    free(text->text);
    *text = changed;
}

/* The number of functions in a banner would change the file with every new one. */
static void drop_function_count(Buffer *text)
{
    size_t out = 0;

    for (size_t in = 0; in < text->length;) {
        if ((!in || text->text[in - 1] == '\n') && !strncmp(text->text + in, " * ", 3)
            && text->text[in + 3] >= '0' && text->text[in + 3] <= '9') {
            size_t digits = in + 3;

            while (text->text[digits] >= '0' && text->text[digits] <= '9')
                digits++;
            if (!strncmp(text->text + digits, " functions, ", 12)) {
                memmove(text->text + out, " * ", 3);
                out += 3;
                in = digits + 12;
                continue;
            }
        }
        text->text[out++] = text->text[in++];
    }
    text->length = out;
    text->text[out] = 0;
}

/* Written only when it changed, so that the compiler leaves the file alone. */
static void write_if_changed(const char *folder, const char *name, const Buffer *text)
{
    char *path = path_join(folder, name);
    FILE *file;

    if (file_length(path) == (int64_t)text->length) {
        uint8_t *old = read_whole(path, NULL);
        const bool same = !memcmp(old, text->text, text->length);

        free(old);
        if (same) {
            free(path);
            return;
        }
    }
    if (!(file = fopen(path, "wb")) || fwrite(text->text, 1, text->length, file) != text->length
        || ferror(file) | fclose(file))
        fail("Cannot write %s.", path);
    free(path);
}

static int by_block(const void *a, const void *b)
{
    const uint32_t x = ((const Block *)a)->address, y = ((const Block *)b)->address;

    return (x > y) - (x < y);
}

static int by_name(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

/* Each name once, sorted, of the functions a file's code mentions. */
static char **called_names(const Buffer *body, size_t *count)
{
    char **names = NULL;
    size_t room = 0, kept = 0;

    *count = 0;
    for (size_t at = 0; at < body->length; at++) {
        const char *here = body->text + at;
        size_t length = 0;

        if ((at && word_letter(here[-1])) || (here[0] != 's' && here[0] != 'x'))
            continue;
        if (!strncmp(here, "sub_", 4) && upper_hex(here + 4, 8))
            length = 12;
        else if (!strncmp(here, "xbe_entry_point", 15))
            length = 15;
        if (!length || word_letter(here[length]))
            continue;
        if (*count == room)
            names = must(realloc((void *)names, (room = 2 * room + 64) * sizeof *names));
        names[*count] = must(calloc(1, length + 1));
        memcpy(names[(*count)++], here, length);
        at += length - 1;
    }
    if (*count)
        qsort((void *)names, *count, sizeof *names, by_name);
    for (size_t i = 0; i < *count; i++) {
        if (kept && !strcmp(names[kept - 1], names[i]))
            free(names[i]);
        else
            names[kept++] = names[i];
    }
    *count = kept;
    return names;
}

static bool chunk_name(const char *name)
{
    const size_t length = strlen(name);

    if (length < 10 || strncmp(name, "recomp_", 7) || strcmp(name + length - 2, ".c"))
        return false;
    for (size_t i = 7; i < length - 2; i++)
        if (name[i] < '0' || name[i] > '9')
            return false;
    return true;
}

char *hook_summary(const char *version)
{
    size_t count;
    Hook *hooks = read_hooks(version, &count);
    Buffer text = { 0 };

    add_text(&text, "");
    for (size_t i = 0; i < count; i++)
        add_format(&text, "%s%08X %s", i ? ", " : "", hooks[i].address, hooks[i].replaces ? "replaces" : "enters");
    free(hooks);
    return text.text;
}

void arrange(const char *source, const char *target, const char *version)
{
    char *config_name = text_format("config/%s.json", version), *config_path = path_join(recomp_root(), config_name);
    Json *config = json_read(config_path);
    const char *sha256 = json_text(config, "xbe_sha256");
    size_t name_count, hook_count, block_count = 0, other_count = 0, wanted_count = 0;
    char **names = folder_names(source, &name_count), **wanted, **present;
    Hook *hooks = read_hooks(version, &hook_count);
    Block *blocks = NULL;
    Other *others = must(calloc(name_count + 2, sizeof *others));

    if (!names)
        fail("Cannot read the folder %s.", source);
    if (!sha256)
        fail("%s has no xbe_sha256.", config_path);
    for (size_t i = 0; i < name_count; i++) {
        char *path;

        if (!strcmp(names[i], "recomp_types.h"))
            continue;
        path = path_join(source, names[i]);
        if (chunk_name(names[i])) {
            Buffer text = read_text(path);

            take_blocks(path, &text, &blocks, &block_count);
            free(text.text);
        } else {
            others[other_count++] = (Other){ text_copy(names[i]), read_text(path) };
        }
        free(path);
    }
    if (block_count)
        qsort(blocks, block_count, sizeof *blocks, by_block);
    for (size_t i = 1; i < block_count; i++)
        if (blocks[i].address == blocks[i - 1].address)
            fail("%s has two functions at %08X", source, blocks[i].address);
    for (size_t i = 0; i < hook_count; i++) {
        const Block key = { hooks[i].address, { 0 } };
        Block *block = bsearch(&key, blocks, block_count, sizeof *blocks, by_block);

        if (!block)
            fail("runtime/manual_%s.c hooks %08X, where no function starts", version, hooks[i].address);
        add_hook(block, hooks[i].replaces);
    }
    for (size_t i = 0; i < other_count; i++)
        if (!strcmp(others[i].name, "recomp_stubs_unresolved.c"))
            replace_stub_report(&others[i].text, others[i].name);
    others[other_count++] = (Other){ text_copy("library_hooks.c"), hook_table(hooks, hook_count) };
    others[other_count].name = text_copy("library_info.h");
    add_text(&others[other_count].text, "#define LIBRARY_XBE_SHA256 \"");
    add_text(&others[other_count].text, sha256);
    add_text(&others[other_count++].text, "\"\n");

    if (!make_folders(target))
        fail("Cannot make the folder %s.", target);
    wanted = must(calloc(other_count + block_count + 1, sizeof *wanted));
    for (size_t i = 0; i < other_count; i++) {
        drop_function_count(&others[i].text);
        write_if_changed(target, others[i].name, &others[i].text);
        wanted[wanted_count++] = others[i].name;
    }
    for (size_t first = 0, last; first < block_count; first = last) {
        const uint32_t start = blocks[first].address / BYTES * BYTES;
        Buffer body = { 0 }, file = { 0 };
        size_t called_count;
        char **called;

        for (last = first; last < block_count && blocks[last].address / BYTES * BYTES == start; last++)
            add(&body, blocks[last].code.text, blocks[last].code.length);
        called = called_names(&body, &called_count);
        add_format(&file, "/* The game's code from 0x%08X on, made by tools/recompile.py. */\n", start);
        add_text(&file, "#define RECOMP_GENERATED_CODE\n#include \"recomp_types.h\"\n#include <math.h>\n\n");
        for (size_t i = 0; i < called_count; i++) {
            add_format(&file, "void %s(void);\n", called[i]);
            free(called[i]);
        }
        free((void *)called);
        add_text(&file, "\n");
        add(&file, body.text, body.length);
        wanted[wanted_count] = text_format("code_%08X.c", start);
        write_if_changed(target, wanted[wanted_count++], &file);
        free(body.text);
        free(file.text);
    }
    qsort((void *)wanted, wanted_count, sizeof *wanted, by_name);
    present = folder_names(target, &name_count);
    for (size_t i = 0; i < name_count; i++) {
        if (!bsearch(&present[i], wanted, wanted_count, sizeof *wanted, by_name)) {
            char *path = path_join(target, present[i]);

            if (!remove_tree(path))
                fail("Cannot remove %s.", path);
            free(path);
        }
    }
    free_names(present);
    free_names(names);
    json_free(config);
    free(config_path);
    free(config_name);
}

int arrange_main(int argc, char **argv)
{
    if (argc != 3)
        fail("recomp arrange FROM TO VERSION");
    arrange(argv[0], argv[1], argv[2]);
    return 0;
}
