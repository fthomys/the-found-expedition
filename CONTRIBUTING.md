# Contributing

How to set up, build and test: [docs/development](docs/development/README.md).

## Rules

- Never commit the game or anything made from it: `orig/`, `gen/`,
  `build/`, no extracted assets, screenshots or recordings. `make check`
  looks for them.
- The game's code is recompiled, not rewritten and not emulated. Fixes
  and features are small additions on top, switchable, with the original
  behaviour kept.
- A change works on the German, European and US version, or says which
  ones it was tested on.
- Never guess an address or a structure. Find it in the binary, write it
  into the [game notes](docs/game-notes/README.md), then use it. What belongs
  to one version goes into `config/` or `runtime/manual_<version>.c`.
- `xboxrecomp/` is not edited here. A fix to the toolkit is a patch in
  `patches/xboxrecomp/`, one fault each, with the reason at its top, so it
  can go to [its own repository](https://github.com/sp00nznet/xboxrecomp).
- Missing code is reported, not hidden: a stub that only lets the game go
  on needs a comment that says what it stands in for.
- Never commit untested code. Always test it with your copy

## Before a commit

1. `make` builds without warnings in `runtime/`.
2. `make test` gets at least as far as before on every version you have.
3. `make check` finds nothing.
4. The docs say what the change did, in the same commit.

## Style

- C11 and Python 3.10. Comments say why, not what, in a line or two.
- Plain, factual prose in docs and comments. No em or en dashes.
- Commit messages are two to five words on one line.
