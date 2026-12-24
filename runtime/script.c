/* For testing: each line added to the file FE_CALLS names is carried out at the end of the next
 * frame. tools/run.py --call writes them. */

#include "script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "controls.h"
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

/* Words in hex: a vector's are joined by /, and a ' begins a text. */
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

/* "000E3790:33752DC8": the function's address, then its arguments. */
static void call(const char *line)
{
    char *arguments;
    uint32_t function = strtoul(line, &arguments, 16);
    recomp_func_t code = recomp_lookup(function);
    uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx, ebp = g_ebp, esp = g_esp;
    uint32_t context, cells, strings;
    uint32_t count = 0;

    if (!code) {
        fprintf(stderr, "[SCRIPT] no function at %08X\n", function);
        return;
    }
    for (const char *at = arguments; *at; at++)
        count += *at == ':';
    if (count > MAX_ARGUMENTS) {
        fprintf(stderr, "[SCRIPT] %08X: more than %d arguments\n", function, MAX_ARGUMENTS);
        return;
    }
    g_esp -= WORK_SIZE;
    context = g_esp;
    memset((void *)XBOX_PTR(context), 0, WORK_SIZE);
    cells = context + CONTEXT_CELLS + 4 * (MAX_ARGUMENTS + 1);
    strings = cells + (MAX_ARGUMENTS + 1) * CELL_SIZE;
    for (uint32_t i = 0; i <= count; i++) {
        MEM32(context + CONTEXT_CELLS + 4 * i) = cells + i * CELL_SIZE;
        MEM32(cells + i * CELL_SIZE + CELL_REFERENCES) = 0x10000;
    }
    /* The first argument is on top, and the cell at the bottom takes the result. */
    for (uint32_t i = count; i; i--) {
        const size_t length = strcspn(++arguments, ":");

        store_argument(cells + i * CELL_SIZE, arguments, length, &strings);
        arguments += length;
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

/* "poke 00411464 3FE38E39" changes a word of the game's memory. */
static int poke(const char *line)
{
    uint32_t address, value;

    if (sscanf(line, "poke %x %x", &address, &value) != 2)
        return 0;
    fprintf(stderr, "[SCRIPT] %s, was %08X\n", line, MEM32(address));
    MEM32(address) = value;
    return 1;
}

/* "peek 46D180 10 24" reads that word, then the one 10 bytes behind where it points, and so on. */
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

/* "set render-scale 3" changes one of our own settings. */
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

/* "key w+space 1500" holds keys for so many milliseconds, "mouse 200 0" moves the mouse and "point 0.5 0.3" puts its
 * pointer somewhere in a menu. "finger 1 down 0.9 0.8", then "move" and "up", is one on a phone. */
static int use_keys(const char *line)
{
    char names[128];
    float across, down;
    int x, y, time;

    /* "controller 3" makes it one of that ButtonStyle. */
    if (sscanf(line, "controller %d", &x) == 1) {
        controller_test_style((ButtonStyle)x);
        return 1;
    }
    if (sscanf(line, "finger %d %7s %f %f", &x, names, &across, &down) == 4) {
        if (!controls_test_finger(x, names, across, down))
            fprintf(stderr, "[SCRIPT] %s: fingers go down, move and up\n", line);
        return 1;
    }
    if (sscanf(line, "point %f %f", &across, &down) == 2) {
        controls_test_point(across, down);
        return 1;
    }
    if (sscanf(line, "mouse %d %d", &x, &y) == 2) {
        controls_test_mouse(x, y);
        return 1;
    }
    if (sscanf(line, "key %127s %d", names, &time) != 2)
        return 0;
    if (!controls_test_keys(names, time))
        fprintf(stderr, "[SCRIPT] %s: there is no such key\n", line);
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
        if (!change_setting(line) && !poke(line) && !peek(line) && !use_keys(line))
            call(line);
    }
    fclose(file);
}
