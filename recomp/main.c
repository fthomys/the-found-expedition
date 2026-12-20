#include "lift.h"

#include <string.h>

int main(int argc, char **argv)
{
    /* The launcher and tools/progress.py read along. */
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 2 && !strcmp(argv[1], "disasm"))
        return disasm_main(argc - 2, argv + 2);
    if (argc > 2 && !strcmp(argv[1], "lift"))
        return lift_main(argc - 2, argv + 2);
    fail("recomp disasm XBE ...\nrecomp lift XBE ...\nEach takes a stage of tools/recompile.py over from the Python toolkit.");
    return 1;
}
