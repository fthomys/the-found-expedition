# Building

```
make                      # translate every disc in orig/ and build
make GAME=usa             # one version
make launcher             # only the program, and open its launcher on this checkout
make JOBS=6               # fewer compilers at once, when memory runs short
make PRESET=abi-check     # checks stack and registers at every guest call, slow
make translate            # the translator, then only the C code, in gen/
make report               # the numbers for coverage.md
make check                # dashes, dead links, files of the game
make clean                # build/, and clean-gen for gen/
```

At the end of its configuration CMake says what the build is made of. After the program the tests run
that need no disc (`ctest --preset release`): `sound-check` and `controls-check`. After each library stands
what it came from, such as

```
germany: read 1,544,092 x86 instructions in 36,631 functions
germany: emitted C code, 244 files, 113 MB
germany: emitted x86-64 machine code, game.dll, 29.8 MB
```

| `tools/build.py` | |
|---|---|
| `--fresh` | CMake looks at the compiler anew and shows each of its checks, which it otherwise remembers. Builds everything again, SDL and the rest included |
| `--verbose` | every call of the compiler |
| `--no-test` | without the tests |

The first build downloads SDL3, glslang and SPIRV-Cross
(`cmake/Dependencies.cmake`).

While it translates, each version has a line with the step, the time and what
recomp is doing; from the second time on it also says how long the step
took last time. The full log is `gen/<version>/recompile.log`.

`make` calls `tools/recompile.py` and `tools/build.py`, which work without
it as well; `recompile.py` needs `recomp`, which `build.py --program` builds. `build.py`
finds Visual Studio by itself, so any shell will do. It
makes the program, `build/<preset>/bin/the-found-expedition`, with the system's
compiler, and with `recomp compile` a library with the code of each disc,
`gen/<version>/game.dll` (`.so`, `.dylib`), with clang. Three quarters of the cores
are used unless `JOBS` says otherwise.

On a 16-thread machine, translating three versions takes about 10 seconds once the discs
are unpacked. The generated code is 110 MB of C per version, and compiling it takes 40
seconds. After a new hook in `runtime/manual_<version>.c` only the sorting runs again, a
second or two, and the file with the hooked function is compiled. A change elsewhere in
`runtime/` takes seconds.

`recomp prepare` does all of it for one disc image and prints how far it is, for the
launcher ([translating.md](../architecture/translating.md)). With `--home DIR` the disc
and the code go into another folder:

```
build/release/bin/recomp prepare "path/to/disc.iso" --home build/runs/home
```
