# When it stops

| The log says | Meaning | What to do |
|---|---|---|
| `[ICALL] Failed to resolve VA` | a call to code the analysis did not find | `tools/run.py <version> --seeds` adds it to `config/<version>.seeds.json`, then `make` |
| `start routine ... not found in dispatch` | the same for a thread | the same |
| `[ICALL] target ... is not code` | a null or broken function pointer | find who should have set it: `RECOMP_WATCH=<address>` |
| `[UNIMPL]` | an instruction without translation was reached | check that it is code at all, then report it to the toolkit |
| `[CRASH]` | a bad memory access, with guest function and call chain | look the function up in `gen/<version>/analysis/disasm/asm/` |
| `the game library has no hook at` | `runtime/manual_<version>.c` has a hook the library was made without | `make` |
| nothing more | the game waits for something | `tools/run.py <version> --threads 10` shows where every thread stands |

On Linux there is no `--dump-threads` yet, `gdb` shows the stacks instead. The
toolkit answers hardware registers through `SIGSEGV`, and its memory layout
fails without ASLR, so tell it `handle SIGSEGV nostop noprint pass` and
`set disable-randomization off` before `run`.

An address belongs into a seed file only if a run called it or the
disassembly shows a function there. Data seeded as code cuts real
functions apart.
