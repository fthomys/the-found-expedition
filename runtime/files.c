/* The game opens some files for itself alone. With a second copy or a virus scanner
 * reading the same one it gets nothing, and then waits forever. */

#include "imports.h"

enum { ARG_SHARE_ACCESS = 6, SHARE_READ = 1 };

void on_nt_create_file(void)
{
    ARGUMENT(ARG_SHARE_ACCESS) |= SHARE_READ;
    recomp_lookup_kernel(IMPORT_NT_CREATE_FILE)();
}
