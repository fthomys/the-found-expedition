# The Found Expedition

Static recompilation of *Pitfall: The Lost Expedition* for the original
Xbox (`default.xbe`, x86, XDK 5659): the game's machine code is translated
to C on the player's machine and loaded by a native program. Start with
`docs/README.md`; the rules for changes are in `CONTRIBUTING.md`.

@.claude/memory/MEMORY.md

The files linked there are the project memory carried between machines and
contributors (`.claude/memory/`). Claude Code's own memory for this
checkout lives under `~/.claude/projects/<path>/memory/`; on a new
machine, copy `.claude/memory/*` there, and copy back what changed before
committing. Personal preferences and paths of one machine stay out of it.

## Rules

- The game's code is recompiled, not rewritten and not emulated. The Xbox
  kernel and the hardware (GPU, sound, USB) are native C in the runtime.
  An emulator such as xemu is fine for comparing.
- All four discs have to work: Germany, France, Europe and USA. A change made
  for one is applied to the others, with their own addresses. France has
  Germany's code; its variables are 0x20 later.
- Never commit the game or anything made from it: `orig/`, `gen/`,
  `build/`, no extracted assets, no screenshots, no recordings. Check
  `git status` before every commit.
- The original behaviour comes first and stays available. Improvements are
  switchable on top.
- Never guess an address or a structure: find it in the binary, write it
  into `docs/game-notes/`, then use it. Addresses in docs and comments
  are the German version's unless a line says otherwise.
- What depends on a version goes into `config/<version>.json`,
  `config/<version>.seeds.json` or `runtime/manual_<version>.c`, never into
  the shared runtime.
- Do not edit `xboxrecomp/`: it is a submodule of someone else's project.
  A toolkit bug gets a patch in `patches/xboxrecomp/` with the reason at
  its top, ready to be sent there. Only the owner sends it.
- Missing code must be loud. A stub that only makes a wait return hides
  the fault; find out what the game was waiting for.
- Keep the code portable: Windows first, Linux and macOS must stay
  possible.
- Development tools belong in `tools/`, with a docstring that shows how
  to call them.
- Tests use a scratch folder for saves (`--user-dir`), never a player's.
  The runtime only reads the game folder.
- Say what was tested and what was not.
- Keep the docs uptodate, hard rule!

## Commits

- One short line of two to five words, such as `Add translation
  pipeline`. No body, no trailers of any kind.
- Commit often, one related change at a time, straight onto `main`.
- The docs change in the same commit as what they describe.

## Language and style

- Everything in the repository is in English. Answer the owner in the
  language they write in (German or English).
- Comments say why, not what, in one line, two at most. No comment where
  the code is obvious.
- Plain, factual prose. No em dashes or en dashes anywhere: use commas,
  periods, colons, parentheses or a plain hyphen.

## Docs

- A page describes how things are now. When something changes, replace the
  text where it stands; history is in git.
- Every fact lives on one page; other pages link to it.
- Facts go into tables and lists, prose stays at a few sentences per
  section.
- `docs/game-notes/` holds what is known about the game and needed
  again: addresses in `addresses.md`, structures in `objects.md`, formats
  and how its systems work on a page each. Not test runs and not what our
  code does.
- `docs/coverage.md` is updated from `tools/coverage.py` whenever the
  analysis or a seed file changes.
- `docs/roadmap.md` is the checklist: `[ ]` open, `[x]` done in one line,
  ticked in the commit that finishes it.
- `LEGAL.md`, `CREDITS.md` and `PRIVACY.md` change together with the code
  they describe.
- `CHANGELOG.md` gets a section in the commit before each release tag, and
  only then: what changed for players. The skill `release` does that.

## Commands

```
python tools/recompile.py                    # unpack the discs in orig/ and translate all versions
python tools/recompile.py germany --from disasm   # again after a new seed
python tools/build.py germany                # build/release/bin/the-found-expedition and gen/germany/game.dll
python tools/run.py germany --seconds 60     # a run with log, frame dumps and a summary
python tools/coverage.py                     # the tables of docs/coverage.md
```

More in `docs/development/`.
