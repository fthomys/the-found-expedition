#include "library_host.h"

#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "disc.h"
#include "imports.h"
#include "manual.h"

static GameLibraryOpen open_library;
static const GameLibrary *library;

static void *jump_slot(uint32_t va)
{
    return recomp_setjmp_slot(va);
}

#ifdef _WIN32
extern unsigned long _tls_index;
/* What setjmp() compiles to. The library passes no frame, so longjmp unwinds nothing. */
extern int __intrinsic_setjmp(void *buffer, void *frame);
#define SET_JUMP __intrinsic_setjmp

static uint32_t registers_offset(void)
{
    char **blocks = (char **)__readgsqword(0x58);

    return (uint32_t)((char *)&g_recomp_regs - blocks[_tls_index]);
}
#else
#define SET_JUMP _setjmp
#endif

recomp_func_t recomp_lookup(uint32_t va)
{
    return library ? library->lookup(va) : NULL;
}

/* The toolkit asks here too, before it looks for an interrupt routine in the game. */
recomp_func_t recomp_lookup_manual(uint32_t va)
{
    return imports_lookup(va);
}

int library_load(const char *path)
{
    SDL_SharedObject *object = SDL_LoadObject(path);

    if (object)
        open_library = (GameLibraryOpen)SDL_LoadFunction(object, GAME_LIBRARY_OPEN);
    if (!open_library)
        fprintf(stderr, "Cannot load %s: %s\nMake it with tools/library.py %s.\n", path,
                SDL_GetError(), disc->name);
    return open_library != NULL;
}

static const GameLibraryHook *find_hook(uint32_t address)
{
    for (const GameLibraryHook *hook = library->hooks; hook->address; hook++)
        if (hook->address == address)
            return hook;
    return NULL;
}

/* A hook the library has and the program does not keeps the game's own code. */
static int set_hooks(void)
{
    for (size_t i = 0; i < disc->hook_count; i++) {
        const DiscHook *ours = &disc->hooks[i];
        const GameLibraryHook *hook = find_hook(ours->address);

        if (!hook || (int)hook->replaces != ours->replaces) {
            fprintf(stderr, "[BOOT] the game library has no hook at %08X: run tools/recompile.py "
                            "and tools/library.py again\n", ours->address);
            return 0;
        }
        *hook->function = ours->function;
    }
    return 1;
}

/* Gives the library our functions and takes its own. */
static int hand_over(void)
{
    const GameHost host = {
        .interface_number = GAME_LIBRARY_INTERFACE,
        .registers_size = sizeof(RecompRegs),
        .memory_offset = g_xbox_mem_offset,
        .code_low = g_xbox_code_lo,
        .code_high = g_xbox_code_hi,
#ifdef _WIN32
        .tls_index = _tls_index,
        .tls_offset = registers_offset(),
#endif
        .calls = g_icall_trace,
        .calls_next = &g_icall_trace_idx,
        .calls_count = &g_icall_count,
        .lookup_import = recomp_lookup_manual,
        .lookup_kernel = recomp_lookup_kernel,
        .call_failed = recomp_icall_fail_log,
        .call_not_code = recomp_icall_not_code_log,
        .untranslated = recomp_unimpl,
        .unresolved = manual_unresolved,
        .debug_service = recomp_debug_service,
        .cpuid = xbox_Cpuid,
        .time_stamp = xbox_ReadTimeStampCounter,
        .port_in = xbox_PortIn,
        .port_out = xbox_PortOut,
        .jump_slot = jump_slot,
        .jump_back = recomp_guest_longjmp,
        .set_jump = (void *)SET_JUMP,
        .calloc = calloc, .memcpy = memcpy, .memmove = memmove, .memset = memset, .memcmp = memcmp,
        .sin = sin, .cos = cos, .tan = tan, .atan2 = atan2,
        .log2 = log2, .log1p = log1p, .exp2 = exp2, .expm1 = expm1,
        .floor = floor, .ceil = ceil, .trunc = trunc, .rint = rint, .nearbyint = nearbyint,
        .fmod = fmod, .remquo = remquo, .frexp = frexp, .ldexp = ldexp, .scalbn = scalbn,
    };

    library = open_library(&host);
    if (!library || library->interface_number != GAME_LIBRARY_INTERFACE) {
        fprintf(stderr, "[BOOT] the game library was made for another version of this program\n");
        library = NULL;
        return 0;
    }
    return 1;
}

int library_start(void)
{
    if (!hand_over())
        return 0;
    if (strcmp(library->xbe_sha256, disc->xbe_sha256)) {
        fprintf(stderr, "[BOOT] the game library belongs to another disc than %s\n", disc->title);
        library = NULL;
        return 0;
    }
    return set_hooks();
}

int library_test(const char *path)
{
    disc = discs[0];
    if (!library_load(path) || !hand_over())
        return 1;
    g_eax = 20;
    library->entry();
    printf("the library answers %u\n", g_eax);
    return g_eax != 42;
}

void library_run(void)
{
    library->entry();
}

void library_original(uint32_t address)
{
    find_hook(address)->original();
}
