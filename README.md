<p align="center">
  <img src="assets/launcher-256.png" alt="A worn notebook with a map and a red cross" width="150">
</p>

<h1 align="center">The Found Expedition</h1>

<p align="center">
  <b><em>Pitfall: The Lost Expedition</em> (Xbox, 2004) for Windows, Linux and macOS.
  The game's own code is translated to C and runs without an emulator.</b>
</p>

<p align="center">
  <a href="https://github.com/fthomys/the-found-expedition/releases/latest"><img alt="The latest release" src="https://img.shields.io/github/v/release/fthomys/the-found-expedition?label=release&labelColor=3b2414&color=b02816"></a>
  <a href="https://github.com/fthomys/the-found-expedition/actions/workflows/build.yml"><img alt="State of the last build" src="https://img.shields.io/github/actions/workflow/status/fthomys/the-found-expedition/build.yml?branch=main&label=build&labelColor=3b2414"></a>
  <a href="LICENSE"><img alt="License: GPL-3.0-or-later" src="https://img.shields.io/badge/license-GPL--3.0--or--later-b02816?labelColor=3b2414"></a>
  <a href="https://discord.gg/8hA4rgVzBG"><img alt="Join our Discord server" src="https://img.shields.io/badge/Discord-join-5865F2?logo=discord&logoColor=white&labelColor=3b2414"></a>
</p>

<p align="center">
  <b><a href="https://github.com/fthomys/the-found-expedition/releases/latest">Download</a></b> ·
  <a href="docs/roadmap.md">Roadmap</a> ·
  <a href="docs/README.md">Docs</a> ·
  <a href="CONTRIBUTING.md">Contributing</a> ·
  <a href="CREDITS.md">Credits</a> ·
  <a href="PRIVACY.md">Privacy</a> ·
  <a href="LEGAL.md">Legal</a> ·
  <a href="https://github.com/fthomys/the-found-expedition/issues">Issues</a>
</p>

> [!IMPORTANT]
> **No game files are included.** You need an image of your own Xbox disc,
> the German, European or US version. The launcher translates the game on
> your computer.

The game runs on Windows, Linux and Macs with Apple silicon. Every level starts
and runs, but nobody has played the game through yet. The packages for Linux on
ARM were never tried with the game.

## Features

- The graphics card draws the game at up to eight times the Xbox's resolution,
  in widescreen and with smooth edges. "Original" brings the picture of the Xbox back.
- The settings have their own pages in Harry's notebook, inside the game.
- All versions of the disc share four saved games, with backups. Saves from an
  Xbox and from the PlayStation 2 version can be imported.
- The launcher prepares your disc image once and fetches newer versions.
- Your Discord profile can show the level you are in.

## Quick start

You need a controller. Keyboard and mouse are on the [roadmap](docs/roadmap.md).

1. Download the package for your system from the
   [latest release](https://github.com/fthomys/the-found-expedition/releases/latest). The
   [nightly build](https://github.com/fthomys/the-found-expedition/releases/tag/nightly)
   has every change right away and may break things.
2. Start it and choose your disc image, an `.iso` file. Preparing it takes about
   a minute on a fast PC and 1.5 GB of space, once for each disc.
3. Press **Play**.

| System | Package | The first time |
|---|---|---|
| Windows 10 and 11 | `-windows-x86_64-setup.exe` | If SmartScreen stops it: **More info**, **Run anyway** |
| Linux | `-linux-x86_64.AppImage`, on ARM `-linux-arm64.AppImage` | Make it executable with `chmod +x` |
| Mac with Apple silicon | `-macos-arm64.dmg` | Drag the app into Applications. If macOS refuses to open it: System Settings, Privacy & Security, **Open Anyway** |

The `.zip` for Windows and the `.tar.gz` for Linux run from any folder.

## Something went wrong?

Choose **Tools**, **Open the log** in the launcher and send that file with a few
words on what happened, as an
[issue](https://github.com/fthomys/the-found-expedition/issues/new) or on
[Discord](https://discord.gg/8hA4rgVzBG). If it happens again and again, set **Log level**
to Trace before the next try. Never attach files of the game.

Where your saved games, settings and logs are:
[docs/launcher](docs/launcher/README.md#where-everything-is)

## For developers

```
git clone --recurse-submodules https://github.com/fthomys/the-found-expedition.git
cd the-found-expedition
make deps     # then put a disc image into orig/
make
make run
```

More on [building](docs/development/README.md) and on [how it works](docs/architecture/README.md).

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). Code of others keeps its own
license, see [CREDITS.md](CREDITS.md). This project is not affiliated with
Activision, Edge of Reality or Microsoft.

## AI disclosure

Most of this project was written by AI: Claude (Anthropic), working in Claude
Code. The maintainer sets the goals, plays the game and decides what goes in.
`CLAUDE.md` and `.claude/memory/` are the notes Claude works from.
