#include "disc.h"

#include <string.h>

const Disc *const discs[DISCS] = { &disc_germany, &disc_europe, &disc_usa, &disc_france };
const Disc *disc;

const Disc *disc_by_sha256(const char *digest)
{
    for (int i = 0; i < DISCS; i++)
        if (!strcmp(discs[i]->xbe_sha256, digest) || !strcmp(discs[i]->also_sha256, digest))
            return discs[i];
    return NULL;
}
