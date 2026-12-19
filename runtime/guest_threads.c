/* Thread ids. The toolkit neither returns one from PsCreateSystemThreadEx nor
 * stores it in the thread object, so every thread reads 0 as its own. The game's
 * loader thread then takes itself for another one and waits for itself. */

#include <stdio.h>

#include "imports.h"

#ifdef _WIN32
#include <windows.h>
#define NEXT(counter) ((uint32_t)InterlockedIncrement(&(counter)))
static volatile LONG started;
#else
#define NEXT(counter) ((uint32_t)__sync_add_and_fetch(&(counter), 1))
static volatile int32_t started;
#endif

enum {
    ARG_THREAD_ID = 4,
    ARG_CONTEXT = 5,
    ARG_ROUTINE = 9,
    /* Offsets in the thread block and the thread object of the Xbox kernel. */
    FS_CURRENT_THREAD = 0x28,
    THREAD_UNIQUE_ID = 0x12C,
};

/* From creation until the thread has picked it up. */
static struct { uint32_t routine, context, id; } starting[64];

void on_ps_create_system_thread_ex(void)
{
    uint32_t count = NEXT(started);
    uint32_t slot = count % 64;
    uint32_t id_out = ARGUMENT(ARG_THREAD_ID);

    starting[slot].routine = ARGUMENT(ARG_ROUTINE);
    starting[slot].context = ARGUMENT(ARG_CONTEXT);
    starting[slot].id = 0x100 + 4 * count;
    if (id_out)
        MEM32(id_out) = starting[slot].id;
    ARGUMENT(ARG_ROUTINE) = THREAD_START;
    ARGUMENT(ARG_CONTEXT) = slot;
    recomp_lookup_kernel(IMPORT_PS_CREATE_SYSTEM_THREAD_EX)();
}

/* Runs on the new thread in place of its start routine. */
void on_thread_start(void)
{
    uint32_t slot = ARGUMENT(0);
    uint32_t routine = starting[slot].routine;
    recomp_func_t start = recomp_lookup(routine);

    ARGUMENT(0) = starting[slot].context;
    MEM32(MEM32(g_fs_base + FS_CURRENT_THREAD) + THREAD_UNIQUE_ID) = starting[slot].id;
    if (!start) {
        fprintf(stderr, "[THREAD] start routine %08X not found in dispatch\n", routine);
        g_esp += 4 + 2 * 4;
        return;
    }
    start();
}
