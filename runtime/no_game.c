/* In place of the generated code when no disc has been translated, so that our own
 * code can be compiled, linked and started without a game (CMakeLists.txt). */

#include <stdio.h>

#include "recomp_types.h"

int recomp_dispatch_init(void)
{
    return 0;
}

recomp_func_t recomp_lookup(uint32_t va)
{
    (void)va;
    return NULL;
}

void xbe_entry_point(void)
{
    fprintf(stderr, "This program was built without the game. Run tools/recompile.py first.\n");
}
