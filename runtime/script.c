/* Calls functions of the game's script language at given times, for testing.
 * FE_CALLS="47000:000E5160,60000:000E3790:33752DC8": milliseconds, function and
 * its arguments in hex, the words of a vector joined by /, a text after a '.
 * tools/run.py --call writes this from names. */

#include "script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "recomp_types.h"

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

static void call(uint32_t function, const char *arguments, const char *end)
{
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
            size_t length = strcspn(arguments, ":,");
            store_argument(cell, arguments, length, &strings);
            arguments += length;
        }
        if (count == MAX_ARGUMENTS || arguments >= end || *arguments != ':')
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

void script_run_due(void)
{
    static const char *next;
    static int started;

    if (!started) {
        started = 1;
        next = getenv("FE_CALLS");
    }
    while (next && *next) {
        const char *end = next + strcspn(next, ",");
        char *at;

        if (SDL_GetTicks() < strtoul(next, &at, 10))
            return;
        if (*at == ':') {
            uint32_t function = strtoul(at + 1, &at, 16);
            next = *end ? end + 1 : end;
            call(function, at, end);
        } else {
            fprintf(stderr, "[SCRIPT] cannot read %s\n", next);
            next = NULL;
        }
    }
}
