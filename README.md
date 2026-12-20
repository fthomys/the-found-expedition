# The Found Expedition

A static recompilation of *Pitfall: The Lost Expedition* for the original
Xbox. The game's own code is translated to C and runs as a native program,
without an emulator.

> [!IMPORTANT]
> **No game files are included.** You need your own Xbox disc of the game
> as an image: the German, European or US version. It is translated on
> your computer.

## State

In development. The game runs from the logos through the menu into the
first level at full speed, saves and loads, and every level has been started
and run for a few seconds. It plays well so far, but nobody has played it through yet.
What works and what comes next is in the [roadmap](docs/roadmap.md).

| Disc | Seen working |
|---|---|
| USA | logos, films, title screen, menu, new game, saving and loading, every level |
| Germany | the same |
| Europe | the same |

It is developed on Windows and runs on Linux and on Macs with Apple silicon,
where it has been played less so far.

## Trying it

[What has to be there first](docs/development.md#setup) depends on the system;
`make deps` installs the rest.

```
git clone --recurse-submodules git@github.com:fthomys/the-found-expedition.git
cd the-found-expedition
make deps
# put your disc image into orig/
make
make run
```

Several versions can lie side by side in `orig/`; `make run GAME=usa`
picks one. `make launcher` opens the launcher instead, which takes a disc image
from anywhere and does the rest by itself.

## Documentation

| Page | For |
|---|---|
| [docs/development.md](docs/development.md) | setup, building, running, finding faults |
| [docs/architecture.md](docs/architecture.md) | how it works |
| [docs/coverage.md](docs/coverage.md) | how much of the game is translated |
| [docs/game-notes.md](docs/game-notes.md) | what is known about the game |
| [CONTRIBUTING.md](CONTRIBUTING.md) | the rules for changes |

[Credits](CREDITS.md), [Privacy](PRIVACY.md), [Legal](LEGAL.md). Our own
code is licensed under GPL-3.0-or-later. This project is not affiliated
with Activision, Edge of Reality or Microsoft.
