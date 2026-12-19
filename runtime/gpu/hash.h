#ifndef FE_GPU_HASH_H
#define FE_GPU_HASH_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* A fast hash to notice changes, 32 bytes a step (the rounds of xxHash64). */
static inline uint64_t hash_round(uint64_t sum, uint64_t value)
{
    sum += value * 0xC2B2AE3D27D4EB4Full;
    sum = sum << 31 | sum >> 33;
    return sum * 0x9E3779B185EBCA87ull;
}

static inline uint64_t hash_bytes(const void *data, size_t size, uint64_t seed)
{
    const uint8_t *at = data;
    uint64_t lane[4] = { seed, seed + 1, seed + 2, seed + 3 };
    uint64_t sum = seed + size;

    for (; size >= 32; size -= 32, at += 32) {
        uint64_t value[4];

        memcpy(value, at, 32);
        lane[0] = hash_round(lane[0], value[0]);
        lane[1] = hash_round(lane[1], value[1]);
        lane[2] = hash_round(lane[2], value[2]);
        lane[3] = hash_round(lane[3], value[3]);
    }
    for (int i = 0; i < 4; i++)
        sum = hash_round(sum, lane[i]);
    while (size) {
        uint64_t value = 0;
        size_t part = size < 8 ? size : 8;

        memcpy(&value, at, part);
        sum = hash_round(sum, value);
        at += part;
        size -= part;
    }
    sum ^= sum >> 33;
    sum *= 0x165667B19E3779F9ull;
    return sum ^ sum >> 29;
}

#endif
