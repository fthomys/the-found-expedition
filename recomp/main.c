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
    if (argc > 2 && !strcmp(argv[1], "disc"))
        return disc_main(argc - 2, argv + 2);
    if (argc > 2 && !strcmp(argv[1], "parse"))
        return parse_main(argc - 2, argv + 2);
    if (argc > 2 && !strcmp(argv[1], "arrange"))
        return arrange_main(argc - 2, argv + 2);
    if (argc > 2 && !strcmp(argv[1], "compile"))
        return compile_main(argc - 2, argv + 2);
    fail("recomp disc version|list|get|unpack IMAGE ...\nrecomp parse XBE ...\nrecomp disasm XBE ...\nrecomp lift XBE ...\n"
         "recomp arrange FROM TO VERSION\nrecomp compile VERSION ...\n"
         "Each takes a step of tools/recompile.py over from the Python toolkit.");
    return 1;
}
