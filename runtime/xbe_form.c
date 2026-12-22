#include "xbe_form.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "sha256.h"

enum { BASE = 0x104, CERTIFICATE = 0x118, HEADERS = 0x180, MEDIA = 0x9C };

/* The two places tools change: which kinds of disc the certificate names, and the branch
 * behind this call. The values are those of the copies that config/ was made from. */
static const uint8_t media[] = { 0x02, 0x02, 0, 0 };
static const uint8_t before_branch[] = { 0xE8, 0xCA, 0xFD, 0xFF, 0xFF, 0x85, 0xC0 };
enum { BRANCH = sizeof before_branch, UNTOUCHED = 0x7D, IN_COPIES = 0xEB };

static uint32_t word(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

void xbe_known_hash(const void *xbe, size_t size, char out[65])
{
    uint8_t *data = size < HEADERS || memcmp(xbe, "XBEH", 4) ? NULL : malloc(size), *at = data;

    if (!data) {
        sha256_hex(xbe, size, out);
        return;
    }
    memcpy(data, xbe, size);
    const size_t kinds = (size_t)(word(data + CERTIFICATE) - word(data + BASE)) + MEDIA;
    if (kinds <= size - sizeof media)
        memcpy(data + kinds, media, sizeof media);
    while ((at = memchr(at, before_branch[0], (size_t)(data + size - at))) != NULL
           && (size_t)(data + size - at) > BRANCH) {
        if (at[BRANCH] == UNTOUCHED && !memcmp(at, before_branch, BRANCH))
            at[BRANCH] = IN_COPIES;
        at++;
    }
    sha256_hex(data, size, out);
    free(data);
}
