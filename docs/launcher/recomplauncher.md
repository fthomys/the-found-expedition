# RecompLauncher

[RecompLauncher](https://recomplauncher.com) installs and starts recompiled games. It reads
`recomplauncher.json`, which `tools/package.py` puts at the top of every zip, tar.gz and
AppImage ([its guide](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md)).
The game has [its page there](https://recomplauncher.com/game/the-found-expedition).
It does by hand what our launcher does, without our window:

| Step | Command |
|---|---|
| Set up | `the-found-expedition --prepare --game=IMAGE --user-dir DATA` |
| Play | `the-found-expedition --play --user-dir DATA` |

`DATA` is the folder it keeps for the game, `recompdata`. Everything is written there: the
prepared disc, saved games, settings, texture packs and the log.

## Setting up

`--prepare` runs `recomp prepare` ([preparing.md](preparing.md)) and prints a line
`progress 0.412 Building it for this computer` whenever something changes.

- `prepared.txt` in the user folder says that a disc is ready. It names our commit and the
  disc, goes away before the work starts and comes back when all of it is done.
- Without `--game` the disc that is unpacked is used. When `prepared.txt` is of this commit,
  that is over at once with `progress 1.000 Already built`; else only what changed is made
  again. RecompLauncher asks for this after every new release.
- A file that is no disc of ours ends it with `wrong-input game` and the reason, so that the
  player is asked for another one.

## Playing

`--play` starts the game as the launcher's Play does, in a process of its own whose output goes
into the [log](log.md), and ends with its exit code. Options of the game that stand behind it are
handed on.

| Exit code | Means |
|---|---|
| 3 | the library does not fit this version: set up again |
| 4 | no disc is ready |

## Environment

| Variable | What we do with it |
|---|---|
| `RECOMPLAUNCHER=1` | our launcher does not look for updates, and Tools says who does |
| `RECOMPLAUNCHER_DATA` | the user folder, unless `--user-dir` names one |

## The settings in it

The rows are those of `settings.ini` ([running.md](../development/running.md#settings)) with
their names in the notebook. A new setting, or another default, goes into the file as well;
`python tools/recomplauncher_test.py file` compares both, and the CI runs it.

`python tools/recomplauncher_test.py` goes through setting up, Cancel, an update and playing
as RecompLauncher does it. The file fits their
[schema](https://recomplauncher.com/schema/recomplauncher.json).
