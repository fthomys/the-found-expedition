/* Calls functions of the game's script language while it runs, for testing.
 * FE_CALLS names a file. Every line added to it is one call, made at the end of
 * the next frame: "000E3790:33752DC8", function and arguments in hex, the words
 * of a vector joined by /, a text after a '. tools/run.py --call writes them.
 * "set render-scale 3" changes one of our own settings instead, and
 * "poke 00411464 3FE38E39" a word of the game's memory. "peek 46D180 10 24" reads
 * the word at 46D180, then the one 10 bytes behind where that points, and so on. */

#include "script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "recomp_types.h"
#include "settings.h"

enum {
    MAX_ARGUMENTS = 8,
    /* The part of a script's context that its functions look at. */
    CONTEXT_TOP = 0x08,
    CONTEXT_CELLS = 0x20,
    /* A value on its stack: virtual methods, reference count, data. */
    CELL_REFERENCES = 0x04,
    CELL_DATA = 0x08,
    CELL_SIZE = 0x50,
    WORK_SIZE = CONTEXT_CELLS + (MAX_ARGUMENTS + 1) * (4 + CELL_SIZE) + 256,
};

static void store_argument(uint32_t cell, const char *text, size_t length, uint32_t *strings)
{
    const char *end = text + length;

    if (*text == '\'') {
        MEM32(cell + CELL_DATA) = *strings;
        while (++text < end)
            MEM8((*strings)++) = (uint8_t)*text;
        MEM8((*strings)++) = 0;
        return;
    }
    for (uint32_t at = cell + CELL_DATA; text < end; at += 4) {
        char *next;
        MEM32(at) = strtoul(text, &next, 16);
        text = next + 1;
    }
}

static void call(const char *line)
{
    char *arguments;
    uint32_t function = strtoul(line, &arguments, 16);
    recomp_func_t code = recomp_lookup(function);
    uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx, ebp = g_ebp, esp = g_esp;
    uint32_t context, cell, strings;
    uint32_t count = 0;

    if (!code) {
        fprintf(stderr, "[SCRIPT] no function at %08X\n", function);
        return;
    }
    g_esp -= WORK_SIZE;
    context = g_esp;
    memset((void *)XBOX_PTR(context), 0, WORK_SIZE);
    cell = context + CONTEXT_CELLS + 4 * (MAX_ARGUMENTS + 1);
    strings = cell + (MAX_ARGUMENTS + 1) * CELL_SIZE;

    /* The cell at the bottom takes the result. */
    for (;; count++, cell += CELL_SIZE) {
        MEM32(context + CONTEXT_CELLS + 4 * count) = cell;
        MEM32(cell + CELL_REFERENCES) = 0x10000;
        if (count) {
            size_t length = strcspn(arguments, ":");
            store_argument(cell, arguments, length, &strings);
            arguments += length;
        }
        if (count == MAX_ARGUMENTS || *arguments != ':')
            break;
        arguments++;
    }
    MEM32(context + CONTEXT_TOP) = count;

    PUSH32(g_esp, context);
    PUSH32(g_esp, 0);
    code();
    fprintf(stderr, "[SCRIPT] %08X with %u arguments, result %08X\n", function, count,
            MEM32(MEM32(context + CONTEXT_CELLS) + CELL_DATA));
    g_eax = eax;
    g_ecx = ecx;
    g_edx = edx;
    g_ebp = ebp;
    g_esp = esp;
}

static int poke(const char *line)
{
    uint32_t address, value;

    if (sscanf(line, "poke %x %x", &address, &value) != 2)
        return 0;
    fprintf(stderr, "[SCRIPT] %s, was %08X\n", line, MEM32(address));
    MEM32(address) = value;
    return 1;
}

static int peek(const char *line)
{
    uint32_t address = 0;
    char *next;

    if (strncmp(line, "peek ", 5))
        return 0;
    fprintf(stderr, "[SCRIPT] %s:", line);
    for (line += 5; *line; line = next) {
        float number;

        address += strtoul(line, &next, 16);
        if (next == line || address < 0x10000 || address >= 0x84000000u)
            break;
        address = MEM32(address);
        memcpy(&number, &address, sizeof number);
        fprintf(stderr, " %08X (%g)", address, number);
    }
    fprintf(stderr, "\n");
    return 1;
}

static int change_setting(const char *line)
{
    char name[64];
    int value, id;

    if (sscanf(line, "set %63s %d", name, &value) != 2)
        return 0;
    id = settings_find(name);
    fprintf(stderr, "[SCRIPT] %s%s\n", line, id < 0 ? ": there is no such setting" : "");
    if (id >= 0)
        setting_change(id, value);
    return 1;
}

void script_run_calls(void)
{
    static const char *path;
    static int started;
    static long done;
    char line[512];
    FILE *file;

    if (!started) {
        started = 1;
        path = getenv("FE_CALLS");
    }
    if (!path || !(file = fopen(path, "rb")))
        return;
    fseek(file, done, SEEK_SET);
    /* A line without its end is still being written. */
    while (fgets(line, sizeof line, file) && strchr(line, '\n')) {
        done = ftell(file);
        line[strcspn(line, "\r\n")] = 0;
        if (!change_setting(line) && !poke(line) && !peek(line))
            call(line);
    }
    fclose(file);
}
