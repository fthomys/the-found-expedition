# One program, a library per disc

The program holds nothing of the game. It recognises the disc by the sha256 of
`default.xbe` (`runtime/disc.c`) and loads the library with its translated code.
The generated names are addresses, so every version has a library of its own.

| In between (`runtime/game_library.h`) | How |
|---|---|
| what the translated code needs: kernel imports, reports, mathematics, copying memory | a table of functions the program hands over. The library uses no C library, so a player needs a compiler and nothing else |
| the guest's registers | one thread-local block in the program (patch 0011). Windows does not let a library name it, so `runtime/library/library.h` finds it through the thread's own table; elsewhere the library takes it from the program by name. On a Mac without Xcode that needs a stand-in for the program at linking, `runtime/library/program.c` |
| our hooks | a variable for each, which the program sets when it loads the library. A hook runs before a function or in its place |

## When a disc is prepared again

An update of the program works with the library that is there. A player's disc is
prepared again only in these cases, and then only the files that changed are compiled:

| Change | What makes the library too old |
|---|---|
| the table of functions, or the registers | `GAME_LIBRARY_INTERFACE`, raised by hand, and the size of the registers |
| a new hook, or one that now replaces its function | the program misses it in the library |
| a fix in `recomp/`, a seed, a patch to the toolkit | nothing by itself: raise `GAME_LIBRARY_INTERFACE` when players need it |

Everything else in `runtime/` is in the program and needs nothing, and neither does a
hook that is gone.
