# Coverage

How much of the game's machine code is translated to C. This is
recompilation, not decompilation: the output does what the machine code
does, register by register, and is not readable source.

## Translated code

The German version. Europe and USA differ by 11 KiB in `.text` and reach
the same shares.

| Section | Code | Functions | Claimed | Padding | Rest | Coverage |
|---|---|---|---|---|---|---|
| `.text` | 3404 KiB | 34016 | 3122 KiB | 246 KiB | 36.0 KiB | 98.9% |
| `D3D` | 127 KiB | 718 | 80 KiB | 5 KiB | 41.2 KiB | 66.1% |
| `XGRPH` | 141 KiB | 778 | 127 KiB | 0 KiB | 14.1 KiB | 90.0% |
| `DSOUND` | 152 KiB | 790 | 68 KiB | 0 KiB | 83.7 KiB | 44.9% |
| `XMV` | 161 KiB | 80 | 133 KiB | 0 KiB | 27.5 KiB | 82.9% |
| `XPP` | 32 KiB | 249 | 31 KiB | 0 KiB | 0.8 KiB | 97.4% |
| **all** | 4017 KiB | 36631 | 3562 KiB | 252 KiB | 203.3 KiB | 94.6% |

| Column | Meaning |
|---|---|
| Claimed | bytes that belong to a function found by the analysis |
| Padding | `int3` and `nop` between functions |
| Rest | everything else: tables, constants, and code no pass has found |
| Coverage | claimed / (claimed + rest) |

The rest is mostly data. The libraries keep their tables inside their
code sections: 83,628 of the bytes in `DSOUND` are one block of tables at
0x003BCFF0, and the gaps in `D3D`, `XGRPH` and `XMV` that were looked at
hold state tables, shader assembler tables and Huffman tables.

`python tools/coverage.py --gaps 20` lists the largest stretches.

## Instructions without translation

1,544,092 instructions, 64 of them without a translation:

| Instructions | Where | What |
|---|---|---|
| 8: `cli`, `sti`, `sgdt`, `ljmp` | 0x00163A20, 0x00168CC8, 0x0040074C | privileged code of the XDK libraries |
| 56: `outs`, `ins`, `bound`, `arpl`, `das` | around 0x003A9000 in `XGRPH` | text the analysis takes for code |

Reached so far: only the `cli` and `sti` in `XPP`, all the time. They keep
the USB interrupt out of a few instructions, and nothing does that here:
the interrupt runs on another thread. No fault has been traced to it yet.
The log names every such instruction that is reached (`[UNIMPL]`).

## Functions the analysis cannot see

Reached only through a pointer, found by `tools/find_seeds.py` or by a
run, and listed in `config/<version>.seeds.json`:

| Germany | Europe, USA | What |
|---|---|---|
| 0x0002D5A0 | 0x0002D5A0 | method, named in a static initialiser |
| 0x000B83E0 | 0x000B8380 | callback of the swinging vines, behind a `throw` |
| 0x00141230 | 0x00143940 | constructor callback |
| 0x00141250 | 0x00143960 | destructor callback |
| 0x00340100 | 0x003427D0 | a case of the C runtime's `fmod` table |
| 0x0034601C | 0x003486EC | the C runtime's thread notification |
| 0x003F9DBC | 0x003FC95C | start of the memory unit driver |

## What stands in for the console

| Part | Where |
|---|---|
| 160 kernel functions and variables the game imports | `xboxrecomp/src/kernel/` |
| five of them answered by us: TV standard, console settings, new threads, opening files, halting the console | `runtime/console.c`, `runtime/guest_threads.c`, `runtime/files.c`, `runtime/imports.c` |
| GPU, sound chip, USB controllers | `xboxrecomp/src/` (see [architecture.md](architecture.md#runtime)) |

No game function is replaced. Two have a hook at their start:

| Germany | Europe, USA | What |
|---|---|---|
| 0x0036B930 | 0x0036E4D0 | Direct3D, tells the runtime where the GPU has to report its progress |
| 0x00277300 | 0x00279A00 | end of a frame, where `runtime/script.c` makes its calls |

Everything here is what the analysis reached, not what a run has
exercised: how far the game gets is in the [roadmap](roadmap.md).
