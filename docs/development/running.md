# Running

```
make run GAME=germany ARGS="--window-size 3 --anti-aliasing 8"
```

Without `--game` the program opens its [launcher](../launcher/README.md). `--name=value` is
the same as `--name value`.

| Option | Meaning |
|---|---|
| `--prepare` | prepares the disc image or unpacked disc of `--game` without a window, `--play` plays it ([RecompLauncher](../launcher/recomplauncher.md)) |
| `--home DIR` | where the launcher keeps discs and translated code; default the folder of `--user-dir` |
| `--game DIR` | the unpacked disc, the folder with `default.xbe` |
| `--library FILE` | the translated code of that disc; default `gen/<version>/game.dll` (`.so`, `.dylib`) |
| `--user-dir DIR` | [saved games](../architecture/saved-games.md), settings and logs; default `%LOCALAPPDATA%\The Found Expedition`, `~/Library/Application Support/The Found Expedition` or `~/.local/share/the-found-expedition` |
| `--headless` | no window |
| `--wait` | load, then wait for a line on the input before the window opens and the game begins. The launcher uses it |
| `--mute` | no sound |
| `--shots DIR` | save the picture once a second |
| `--dump-threads N` | print the call stack of every thread every `N` seconds (Windows) |
| `--gpu NAME` | `vulkan`, `direct3d12` (Windows) or `metal` (macOS); default Vulkan where there is one |
| `--software` | draw on the CPU with the toolkit's renderer, a few frames a second (Windows) |

## Settings

What they mean to a player is in [settings.md](../user/settings.md).

The settings of the player are in `settings.ini` in the user folder
(`runtime/settings.c`) and take effect while the game runs. Each is an option as
well, which then counts for this run only:

| Setting | Default | Meaning |
|---|---|---|
| `--window-size N` | 2 | height of the window, 1 to 8 times 480 |
| `--fullscreen N` | 0 | 1 for a borderless window as large as the screen, 2 for full screen; F11 or Alt+Enter switches between the window and the one used last |
| `--original-picture N` | 0 | 1 for the picture of the Xbox, whatever the rest says; F10 switches |
| `--widescreen N` | 1 | the world fills a window that is wider than 4:3; 0 keeps 4:3 |
| `--render-scale N` | 0, on Android 3 | the picture is drawn 1 to 8 times larger than on the Xbox; 0 for as large as the window |
| `--anti-aliasing N` | 4, on Android 2 | smooth edges with 2, 4 or 8 samples a pixel, leaves and grass included; 1 is off |
| `--anisotropy N` | 16 | textures stay sharp at an angle, 2 to 16; 1 is off |
| `--quick-start N` | 1 | straight to the title screen; 0 shows the legal notice, the logos and the film first |
| `--quick-turn N` | 0 | 1 and Harry turns round at once while he walks or stands |
| `--sound-mode N` | 0 | 1 stereo, 2 surround 5.1, 3 Pro Logic II, 4 mono; 0 gives surround to a device with six channels or more and to headphones with Windows' spatial sound on (Dolby Atmos for Headphones, Windows Sonic), stereo to the rest. Surround on fewer than six channels without spatial sound plays as stereo. The console tells the game the same |
| `--texture-packs N` | 1 | 0 draws the game's own textures where a [pack](../architecture/texture-packs.md) has a picture, 1 all packs, any other number the pack with that key |
| `--write-textures N` | 0 | 1 writes every texture the game shows to `Textures of the game/` in the user folder, once each, as PNG |
| `--button-pictures N` | 0 | the buttons in the hints: 1 original, 2 Xbox (LB, RB, LT, RT), 3 PlayStation, 4 Switch, 5 GameCube; 0 follows the controller in use, or shows the keys |
| `--detail N` | 1 | detail in the distance: 1 more, 2 most (a third more draws in `a05`); 0 as on the Xbox |
| `--sharpen N` | 1 | sharpens the world, 2 more; 0 is off ([renderer.md](../architecture/renderer.md#effects-on-the-picture)) |
| `--bloom N` | 0 | bright parts of the world glow, 1 soft, 2 strong |
| `--colors N` | 0 | stronger colours, 1 richer, 2 vivid |
| `--reverb N` | 1 | reverb on the sound effects in the shape of the place, 2 stronger; 0 as on the Xbox |
| `--run-speed N`, `--jump-height N`, `--camera-distance N` | 0 | 1 and 2 scale the developers' values for running, jumping and the camera's distance |
| `--fall-damage N` | 0 | 1 less, 2 none |
| `--frame-rate N` | 0 | frames a second: 0 the disc's 50 or 60, else 60 to 1000, where 1000 is Unlimited. `tools/pace.py` checks the game's speed at each |
| `--vsync N` | 1 | 0 shows each picture at once, which can tear |
| `--cheat-outfit N` | 0 | the game's cheats: 1 Nicole, 2 native, 3 Harry of 1982 |
| `--cheat-speed N` | 0 | game speed 1 slow, 2 very slow, 3 fast |
| `--cheat-canteen N`, `--cheat-hyperpunch N`, `--cheat-stink-bombs N`, `--cheat-atari N` | 0 | 1 turns the cheat on; Atari: Pitfall! and Pitfall II in the main menu |
| `--show-frame-rate N` | 0 | 1 shows at the top left of the game the frames a second with the mean and the longest frame time, the picture, and what the renderer did in the last second; F3 switches |
| `--discord N` | 1 | 0 keeps the level off the player's Discord profile |
| `--updates N` | 0 | the launcher's [channel](../launcher/updates.md): 1 off, 2 stable, 3 nightly; 0 for the one the package came from |
| `--launcher-language N` | 0 | 1 English, 2 German, 0 the system's |
| `--disc N` | 0 | the disc the launcher chose last: 1 Germany, 2 Europe, 3 USA |
| `--log-level N` | 3 | what the [launcher's log](../launcher/log.md) keeps: 1 trace, 2 debug, 3 info, 4 warn, 5 error |
| `--graphics N` | 0 | 1 for Vulkan, 2 for Direct3D 12; 0 chooses, Vulkan first. If the chosen one does not work, the other is taken. `--gpu` wins over it |

## Environment

Any `RECOMP_*` variable of
[the toolkit](../../xboxrecomp/docs/runtime/environment-variables.md) set in
the environment wins over the program's own defaults.
Our own are in [testing.md](testing.md#environment).
