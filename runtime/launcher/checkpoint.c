#include "checkpoint.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>

enum { MOST = 1024, ENTRY = 46, LOCAL = 30, END = 22 };

typedef struct {
    size_t at, size;
} Tensor;

static uint32_t number(const uint8_t *at, int bytes)
{
    uint32_t value = 0;

    for (int i = 0; i < bytes; i++)
        value |= (uint32_t)at[i] << 8 * i;
    return value;
}

/* The files "<name>/data/<number>" of the zip. How many, 0 for a file that is not as expected. */
static int find_tensors(const uint8_t *zip, size_t size, Tensor *tensors)
{
    size_t end = size < END ? 0 : size - END, at;
    int count = 0, entries;

    while (end && number(zip + end, 4) != 0x06054B50)
        end--;
    if (!end)
        return 0;
    entries = (int)number(zip + end + 10, 2);
    at = number(zip + end + 16, 4);
    memset(tensors, 0, sizeof *tensors * MOST);
    for (int i = 0; i < entries; i++) {
        const uint8_t *entry = zip + at;
        char name[256], *data;
        size_t length, local;
        int which;

        if (at + ENTRY > size || number(entry, 4) != 0x02014B50)
            return 0;
        length = number(entry + 28, 2);
        local = number(entry + 42, 4);
        if (at + ENTRY + length > size || length >= sizeof name || local + LOCAL > size)
            return 0;
        memcpy(name, entry + ENTRY, length);
        name[length] = 0;
        at += ENTRY + length + number(entry + 30, 2) + number(entry + 32, 2);
        data = strstr(name, "/data/");
        if (!data || sscanf(data, "/data/%d", &which) != 1)
            continue;
        if (which < 0 || which >= MOST || number(entry + 10, 2))
            return 0;
        tensors[which].size = number(entry + 24, 4);
        tensors[which].at = local + LOCAL + number(zip + local + 26, 2) + number(zip + local + 28, 2);
        if (tensors[which].at + tensors[which].size > size)
            return 0;
        count = SDL_max(count, which + 1);
    }
    return count;
}

bool checkpoint_convert(const char *from, const char *to)
{
    static const uint8_t plain[4] = { 0 };      /* the mark of 32-bit numbers */
    size_t size;
    uint8_t *zip = SDL_LoadFile(from, &size);
    Tensor *tensors = SDL_malloc(sizeof *tensors * MOST);
    const int count = zip && tensors ? find_tensors(zip, size, tensors) : 0;
    SDL_IOStream *file = count && count % 2 == 0 ? SDL_IOFromFile(to, "wb") : NULL;
    bool good = file != NULL;

    for (int i = 0; good && i < count; i++)
        good = tensors[i].size && (i % 2 || SDL_WriteIO(file, plain, sizeof plain) == sizeof plain)
               && SDL_WriteIO(file, zip + tensors[i].at, tensors[i].size) == tensors[i].size;
    if (file)
        good = SDL_CloseIO(file) && good;
    SDL_free(tensors);
    SDL_free(zip);
    return good;
}
