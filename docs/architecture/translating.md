# Translating

`recomp prepare` unpacks a disc image into `orig/<version>/`, or copies a folder with an
unpacked disc there, recognises the version by its hash, runs these stages and compiles the
library. `tools/recompile.py` has it do the stages for all versions side by side:

| Stage | Made by | Result in `gen/<version>/analysis/` |
|---|---|---|
| parse | `recomp/` | sections, libraries and kernel imports of the XBE |
| disasm | `recomp/` | functions, jump targets and references, from every code section |
| recomp | `recomp/` | the C code |
| arrange | `recomp/` | sorted into `gen/<version>/src/`: one file for every 16 KiB of the program, with declarations of its own, so that a small change compiles only the files it touches. Our hooks go in here |

`recomp/` is a program of its own with Capstone and SDL3 built in, SDL3 for files,
processes and threads on every system. Where it does what a stage of the toolkit did,
it reads and writes the same files and has to write the same to the last byte, which
`tools/compare_stages.py` checks; only there does the toolkit's Python still run. It is
fast because it decodes every instruction once and keeps it by its address.

## What the code looks like

Every guest function becomes one C function named after its address, such
as `sub_0016173B`. The x86 registers are thread-local variables, guest
memory is one block reached through an offset, and an indirect call looks
its target up in a table of all functions.

## Commands of recomp

| Command | Files | What they do |
|---|---|---|
| `recomp prepare` | `prepare.c` | all of it for one disc image, which may be the standard input (`-`), or `--again` for a disc in `orig/`, with the lines below |
| `recomp disc` | `disc.c`, `system.c` | recognises the version in a disc image by the sha256 of its `default.xbe`, in which [changes of the usual tools](../game-notes/discs.md#copies) do not count, and unpacks the image, as the toolkit's `xiso` does |
| `recomp parse` | `xbe.c`, `kernel_names.c` | the header of the XBE, as the toolkit's `xbe_parser` writes it. The names of the kernel's exports are the toolkit's, written to C by `tools/kernel_names.py` |
| `recomp disasm` | `decode.c`, `functions.c`, `disasm.c` | the instructions, the passes of the toolkit's `functions.py` in the same order, the files |
| `recomp lift` | `code.c`, `lift.c`, `translate.c` | the operands, each instruction as lines of C, then whole functions: blocks, flags from block to block and from caller to callee, the files |
| `recomp arrange` | `arrange.c` | the C code in files of 16 KiB of the program each, with our hooks |
| `recomp compile` | `compile.c` | the game library with clang and lld: only the files whose code, headers, flags or compiler changed (`gen/<version>/objects/state.json`), as many at once as three quarters of the cores |

`image.c` holds the program's sections for all of them, `util.c` lists, maps, JSON and hashes.

`recomp lift` knows what the four discs need and ends with an error at anything else.
The toolkit also searches the code for further functions, which takes it a minute and
finds none on our discs; that search is left out. So are its stages `func_id` and
`abi_analysis`: what they find only goes into comments, and which functions have a frame
is known from the disassembly. The comparison leaves those comments out.

## Lines for the launcher

`recomp prepare` prints a line whenever something changes, which the launcher reads.
With `--watch` it ends, and everything it started, once its standard input closes.

| Line | Means |
|---|---|
| `@disc usa` | which disc it is |
| `@step disasm` | read, unpack, parse, disasm, recomp, arrange or compile |
| `@progress 0.412 95` | how much of everything is done, and the seconds left |
| `@done usa` | the library is ready |
| `@error unknown-disc ...` | no-file, not-a-disc, unknown-disc, no-space or failed, and the details |

## When a stage runs again

A stage runs again only when its inputs changed: the seeds, the sources of `recomp/`,
whose sha256 is built into the program (`cmake/RecompKey.cmake`), or the list of hooks
for the last stage (`gen/<version>/stamp.json`).

On Android `FE_TRANSLATOR` names the folder of what `recomp` reads. `FE_HOME` names another folder for `orig/` and `gen/`, `FE_CLANG` the folder of another
clang.
