#ifndef FE_GPU_GUEST_H
#define FE_GPU_GUEST_H

#include <stddef.h>
#include <stdint.h>

/* The game's memory as the graphics chip sees it: 64 MB from 0, and the same
 * again from 0x80000000. NULL when the range is not inside. */
static inline const uint8_t *guest_memory(uint32_t address, uint64_t size)
{
    extern ptrdiff_t g_xbox_mem_offset;
    const uint64_t ram = 64u << 20;

    if ((address & 0x7FFFFFFFu) + size > ram)
        return NULL;
    return (const uint8_t *)((uintptr_t)address + g_xbox_mem_offset);
}

#endif
