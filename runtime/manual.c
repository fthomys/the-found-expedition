#include "manual.h"

#include <stdio.h>
#include <stdlib.h>

#include "crash.h"

/* Counts repeats per address and says when to print: at 1, 10, 100 and so on.
 * A bad pointer usually sits in a loop, and the growing count shows that. */
static uint64_t seen(uint32_t va)
{
    static struct { uint32_t va; uint64_t hits; } slots[64];

    for (int i = 0; i < 64; i++) {
        if (slots[i].hits && slots[i].va != va)
            continue;
        slots[i].va = va;
        uint64_t hits = ++slots[i].hits;
        uint64_t n = hits;
        while (n >= 10 && n % 10 == 0)
            n /= 10;
        return n == 1 ? hits : 0;
    }
    return 0;
}

void recomp_icall_fail_log(uint32_t va)
{
    uint64_t hits = seen(va);

    if (!hits)
        return;
    /* tools.seed_from_log reads this wording. */
    fprintf(stderr, "[ICALL] Failed to resolve VA 0x%08X (%llu times), before it:", va,
            (unsigned long long)hits);
    for (uint32_t i = 12; i < 16; i++)
        fprintf(stderr, " %08X", g_icall_trace[(g_icall_trace_idx + i) & 15]);
    fprintf(stderr, "\n");
    if (hits == 1)
        crash_print_calls();
}

void recomp_icall_not_code_log(uint32_t va)
{
    uint64_t hits = seen(va);

    if (hits)
        fprintf(stderr, "[ICALL] target 0x%08X is not code, skipped %llu times\n", va,
                (unsigned long long)hits);
    if (hits == 1)
        crash_print_calls();
}

/* A direct call to an address where the analysis found no function. */
void manual_unresolved(uint32_t va)
{
    uint64_t hits = seen(va);

    if (hits)
        fprintf(stderr, "[STUB] unresolved 0x%08X reached %llu times\n", va, (unsigned long long)hits);
}

void recomp_unimpl(const char *text, uint32_t va)
{
    const char *trap = getenv("RECOMP_UNIMPL_TRAP");
    uint64_t hits = seen(va);

    if (hits)
        fprintf(stderr, "[UNIMPL] untranslated `%s` at 0x%08X reached %llu times\n", text, va,
                (unsigned long long)hits);
    if (trap && *trap && *trap != '0')
        abort();
}
