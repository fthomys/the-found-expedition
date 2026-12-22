# Preparing a disc

The launcher runs `recomp prepare` with `--watch` and reads the lines it prints
([translating.md](../architecture/translating.md)). It finds `recomp` in the folder
`translator/bin` beside the program or in a Mac app's `Resources`, with a compiler of
its own ([packages.md](../development/packages.md)), or beside the program in the
checkout it was built in.

- Cancel and closing the window close its input, and it ends with
  everything it started. What it had finished is kept, so that the next time
  goes on from there.
- When it has printed `@done` and does not end within three seconds, the launcher closes
  its input and goes on: everything is finished by then.
- A disc counts as ready when its library and its `default.xbe` are there.
  Both get their names only once they are complete.
- When the game ends with code 3, its library does not fit the program any
  more, such as after an update. The launcher then makes it again by itself,
  says why, and starts the game after that. If it still does not fit, that is an
  error and not another round.
