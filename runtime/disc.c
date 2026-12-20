#include "disc.h"

#include <string.h>

const Disc *const discs[3] = { &disc_germany, &disc_europe, &disc_usa };
const Disc *disc;

const Disc *disc_by_sha256(const char *digest)
{
    for (int i = 0; i < 3; i++)
        if (!strcmp(discs[i]->xbe_sha256, digest))
            return discs[i];
    return NULL;
}
