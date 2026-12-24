# Runtime

The renderer in `runtime/gpu/` is in [renderer.md](renderer.md), the launcher in
[a folder of its own](../launcher/README.md).

## Files

### Start and disc

| File | Does |
|---|---|
| `main.c` | finds the disc and its library, maps guest memory, starts kernel and sound, calls the game's entry point |
| `options.c` | command line, the save folder, the toolkit's switches |
| `settings.c` | what the player can change, kept in `settings.ini`; read and changed on any thread |
| `disc.c` | what differs from disc to disc, and which one it is |
| `sha256.c` | the hash that recognises a disc, also used by `recomp` and the launcher |
| `xbe_form.c` | hashes a `default.xbe` without the places that [copying tools change](../game-notes/discs.md#copies), so that an untouched one has the same hash; also used by `recomp` |
| `library_host.c` | loads the game library, hands it our functions and sets the hooks |
| `manual_<version>.c` | the hooks of a disc with their addresses |
| `manual.c` | reports calls to unknown addresses and untranslated instructions |
| `launcher/` | the window that comes first ([launcher](../launcher/README.md)) |
| `android.c` | what the program asks of [Android](../android.md) |
| `version.c` | the project's name and the build line (system, disc, graphics, revision, time of the build), from `cmake/WriteVersion.cmake` at every build |
| `icon.c` | the icons of the launcher's and the game's window |

### Console

| File | Does |
|---|---|
| `console.c` | the console's TV standard, and its sound setting, which follows the sound mode |
| `imports.c` | the kernel functions we answer instead of the toolkit |
| `guest_threads.c` | ids of the game's threads |
| `files.c` | lets other programs read a file the game opened for itself alone |
| `d3d.c` | tells the GPU where to report its progress |
| `streams.c` | a lock around the game's [music streams](../game-notes/sound.md#the-games-streams), which have none: two of its threads work on them, and here both run at the same time |
| `saves.c` | the saved games as files ([saved-games.md](saved-games.md)), and reading those of an Xbox and a PlayStation 2 |

### Window, controllers, screen

| File | Does |
|---|---|
| `window.c` | the window and the keys that are not for playing (F3 the frame rate, F9 the next texture pack, F10 the picture of 2004, F11 the full screen); shows the renderer's pictures, with VSync or, when `vsync` is off, without waiting where the system can |
| `controls.c` | [keyboard and mouse](#keyboard-and-mouse) in the game |
| `touch.c` | the fingers on a phone's screen: which button or stick each one is on, what `controls.c` gets of it, and the drawing of the buttons ([android.md](../android.md#touch)) |
| `keys.c` | which keys an action has, the two sets to choose from, and what they are called; the launcher uses it too |
| `pad_buttons.c` | which button of a controller does what in a level. `controls.c` changes the buttons with it before the actions are made, once a frame and not in menus, where it only changes A and B of a Switch controller; the launcher uses it too |
| `gamepads.c` | controllers through SDL3, in place of the toolkit's XInput and SDL2; off without a window, so that tests do not follow someone else's controller. Of several, the one that is used goes to port 1, the only one the game listens to. Tells `button_pictures.c` which signs that one has. Hands over the paddles, which the console did not have, past the USB model. Without one there is a controller at rest, as the game stops when there is none |
| `switch2.c` | the Pro Controller of the Switch 2 on a cable, on Windows: tells SDL which of its buttons is which, starts its reports through WinUSB and centres its sticks. SDL's own way goes through libusb, and with that built in looking for controllers took 3.5 to 4.7 s instead of 0.1 s on a computer with many USB devices |
| `widescreen.c` | answers the game's question for the shape of the screen, and keeps its cameras up to date when the window changes |
| `detail.c` | detail in the distance: makes a camera's level-of-detail scale smaller, after the game worked it out ([graphics.md](../game-notes/graphics.md#camera-and-shape-of-the-screen)) |
| `frame_pace.c` | at the rate `frame-rate` names, 60 to 1000: the blank at that rate through patch 0017, and each frame measured to the nanosecond in place of the game's whole milliseconds, with the shortest frame time set to it, while films keep a clock at the disc's rate ([frame-time.md](../game-notes/frame-time.md)) |

### Menus and writing in the game

| File | Does |
|---|---|
| `menu.c` | "Found Expedition" first on the game's options page, whose two choices move down to make room: the pages Picture (with Display, Graphics and Effects below it), Sound, Controls, Gameplay, Cheats and System in the notebook, which change our settings, in parts of five rows and a row "More" where a page has more than six; "Exit Game"; the menus' ink, solid unless the picture is "Original" |
| `startup.c` | the quick start, past the legal notice, the logos and the film before the title |
| `game_text.c` | lines written by the game's own font code, in the light colour of its title screen, for the two below |
| `credit.c` | the project's name and the build line under the title and the main menu |
| `notice.c` | a line at the top of the screen for two seconds in the game's font, such as the pack F9 chose |
| `frame_rate.c` | lines at the top left while `show-frame-rate` is on: the frames a second with the mean and the longest frame time, the picture (interface, size, smooth edges, sharp textures, the game's and the screen's rate), and the renderer's draws, time, waiting, memory on the card and new shaders, pipelines and textures of the last second; only in frames that go to the screen ([graphics.md](../game-notes/graphics.md#drawing-a-frame)) |
| `button_pictures.c` | the buttons in the hints for the controller in use, through `texture_packs.c`: the PlayStation 2's pictures from the disc for a PlayStation controller, the GameCube's for one of those, signs of our own for one of the Switch, and LB, RB, LT and RT for black, white, L and R on the rest; the player's keys while the keyboard or the mouse is in use, with others in menus, where a button means something else. A button the player gave to another action shows in its hint |
| `key_art.c` | makes those keys, the mouse, the paddles and the signs of the Switch at the start from the marble of the disc's black button |
| `button_art.c` | makes LB, RB, LT and RT at the start from the disc's L1, R1, L and R: their letters go, two of ours come in the game's style ([textures.md](../game-notes/textures.md#button-pictures)) |
| `packs.c` | which texture packs there are and which is chosen, for F9, the notebook and the launcher |

### How it plays

| File | Does |
|---|---|
| `fixes.c` | fixes to how the game plays ([below](#fixes)) |
| `tweaks.c` | notes each of the developers' values when the game registers it, and scales running, jumping, falling damage and the camera's distance as the settings say ([tuning.md](../game-notes/tuning.md#tuning-values)) |
| `cheats.c` | the game's cheats as settings on the page "Cheats": a setting at 0 leaves its byte to the game, so the codes on the title screen still work; any other sets its byte every frame, as the game clears them all ([tuning.md](../game-notes/tuning.md#cheats)) |

### Sound

| File | Does |
|---|---|
| `sound_device.c` | the sound device through SDL3 on every system, in place of the toolkit's SDL2 and XAudio2 (patches 0006, 0016) |
| `sound_mix.c` | the sound chip's last stage: DirectSound's mix bins become stereo, surround 5.1, Pro Logic II or mono, as `sound_device.c` chooses from the sound mode and the device ([sound.md](../game-notes/sound.md)); handed over by the toolkit (patch 0015); plain C without the system |
| `sound_reverb.c` | a reverb for the positioned effects (mix bins 2, 8 and 9, where the music never plays), in the shape of the level: open, jungle, stone, cave or valley, by the hash of the level's name; eight comb filters and four allpasses a side |
| `sound_spatial.c` | Windows' spatial sound for headphones: surround as six objects around the listener, as Windows opens such headphones with two channels; nothing on other systems |

### Log, reports, tests

| File | Does |
|---|---|
| `log.c` | the launcher's log and the level of each line ([log.md](../launcher/log.md)) |
| `crash.c` | passes trapped sound and USB registers on; names the guest function and call chain of a crash |
| `activity.c`, `discord.c` | the level and the percent on the player's Discord profile: the first asks the game every two seconds, the second passes it to the Discord app on a thread of its own |
| `script.c` | calls functions of the game's scripts at given times (`FE_CALLS`), for testing |
| `screenshots.c`, `threads.c` | pictures and call stacks for testing |

## Hardware

The game brings Microsoft's Direct3D, DirectSound, XMV and XAPI inside its
XBE. They are translated like the rest and talk to the hardware, so the
toolkit answers at register level:

| Hardware | Answered by |
|---|---|
| GPU (NV2A) | the pushbuffer executor, which reads the game's commands (`RECOMP_PB_EXEC`), and our renderer behind it; the 2D blitter, which shows the films, is our patch. A method that the game handles itself holds the GPU until it has; the toolkit gave up after 100 ms, on a busy computer too early, and the picture stood still for good. Patch 0020 gives it 5 s |
| sound chip (APU) | xemu's voice processor (`RECOMP_AC97_READY`); the DSP stage after the mix bins is ours (`sound_mix.c`). The chip remembers one selected voice, which was enough with one processor ([sound.md](../game-notes/sound.md#streams)); patch 0019 remembers one for each thread, as DirectSound's DPC runs beside the game |
| controllers | an emulated USB host with one Xbox controller, fed by a gamepad (`RECOMP_USB`). The keyboard and the mouse do not go this way |
| screen timing | vertical blanks at 50 or 60 Hz, as the disc wants; the rate (`RECOMP_VBLANK_HZ`) is our patch, and patch 0017 lets the program change it while the game runs. The game times its frames on `KeTickCount`, which patch 0018 counts every millisecond, as the console does. The GPU waits behind every frame for the next blank (`RECOMP_FLIP_PACING`), also when the game has sent two at once (patches 0012 and 0013) |

`options.c` sets these switches unless the environment already has them.
All of them are described in
[the toolkit's list](../../xboxrecomp/docs/runtime/environment-variables.md).

## Keyboard and mouse

`controls.c` does not press the buttons of a controller. The game asks for [actions](../game-notes/controls.md#actions),
so once a frame each key marks the actions it stands for as held, pressed or let go. Escape is `PAUSE` and `CANCEL`, and
which of the two counts is up to the place that asks. An Atari game asks for `PAUSE` and `EXIT_EMULATOR` at once, so
there Enter pauses.

| What | How |
|---|---|
| walking, the hands | the four axes the actions are made with. For the raft, the ice picks and vines, where each stick has a part of its own, the keys are spread over both |
| the camera | the mouse changes the follow camera's angle and height, and the ones it wants, before its frame. The game goes on looking after walls. After `camera-return` seconds without the mouse only the game decides |
| aiming | the mouse changes the direction Harry shall face and the height of his aim |
| menus | the pointer's place is compared with those of the page's items, and the nearest is chosen |
| the pointer | belongs to the game while Harry can be moved, which is when it reads his controls, and is free otherwise |

The window's thread notes what is down and counts presses, so that one shorter than a frame is not lost; the game's
thread takes both when it reads the controllers.

## Threads

The program's main thread belongs to the window, as macOS demands. The
game starts on a thread of its own with a stack of 64 MB, and every further
guest thread is a thread of the system.

## Hooks

A hook runs our code before a function of the game or in its place; what it replaces can
still be called (`library_original()`). `runtime/manual_<version>.c` holds the hooks of a
disc with their addresses. 19 of them replace a function, 15 of those only to do
something around the original:

| Replaced | By |
|---|---|
| level-of-detail scale of a camera, two functions | the original, then `detail.c` |
| the title screen's draw function | the original, then `credit.c` |
| Direct3D's count of vertical blanks | the original, then `frame_pace.c` |
| the end of a frame | `frame_rate.c` and `notice.c`, then the original |
| writing `save.dat` | the original, then `saves.c` |
| the seven functions that touch a music stream | the original, with the lock of `streams.c` around it |
| whether an explorer goes on in a frame | the original, then `fixes.c` |
| the shape of the screen | `widescreen.c` |
| making the actions from a controller's state | `controls.c`, before and after the original |
| finding a menu record, reading and writing a menu's value | `menu.c`, which passes on what is not ours |

## Fixes

A fix changes how the game plays. It is a hook in `runtime/fixes.c`, the same for every
disc, and does nothing while its setting is 0, so that the game's own code runs alone. One
that only acts where the game would hang needs no setting. The addresses are in
`manual_<version>.c`, what is known about the place is in the
[game notes](../game-notes/README.md).

| Fix | Setting | Hooks on |
|---|---|---|
| Harry turns round at once while he walks or stands: from 60 degrees on, his direction and his velocity follow the stick without the delay of the original | `quick-turn` | the states `walkrun` and `idleturn` ([harry.md](../game-notes/harry.md#states)) |
| An explorer who gave Harry his idol always gets to leave, and Harry his controls back. The original stops him where the camera does not reach, and then waits for good | | the function that says whether he goes on in a frame ([explorers.md](../game-notes/explorers.md#leaving)) |

A new one with a setting also needs a row in `settings.c`, in `controls_options()` of the
launcher with its texts, and in `choices[]` of `menu.c` on the page Controls or Gameplay. Each
new hook makes players prepare their disc again once.
