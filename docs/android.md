# Android

An app for phones and tablets with a 64-bit ARM processor and Android 11 or newer, installed
by hand from a release or the nightly. It is the same program with the same launcher; the disc is prepared
on the device, and nothing of the game is in the APK. What is open is in the
[roadmap](roadmap.md#android).

Recommended are a Snapdragon 8 Gen 2 or newer and 12 GB of memory. The first page of the
launcher says so on a device with less, which can go on all the same.

## How it differs

| Elsewhere | On Android |
|---|---|
| a program that starts itself again as the game | two activities in two processes, `LauncherActivity` and `GameActivity`, which both run `libmain.so`. The launcher hands over the same options, and the game's result comes back as the activity's |
| | the icon opens `StartActivity`, which starts the launcher or, where the app is open already, makes way for what is there. Opening the launcher itself would end a running game |
| the launcher reads what the game prints | it sleeps meanwhile, so the game writes into the same log itself (`log_join()`) |
| `recomp`, clang and lld in the folder `translator` | programs named `lib*.so` in the app's library folder, the only one Android starts any from. SDL starts them, and runs in them without Java, after `patches/sdl/` |
| headers, addresses and hooks beside `recomp` | in the APK, unpacked to `files/translator` when they changed; `FE_TRANSLATOR` tells `recomp` where |
| a path to the disc image | an open file from Android's picker, which `recomp prepare -` reads as its standard input. It ends on SIGTERM and with the launcher |
| a user folder the system names | the [data folder](#data-folder) |
| the program goes on behind another window | in a level the game opens its pause menu, then stands still until the player is back (`controls_away()`) |
| the remaster, Discord's profile, window sizes | left out. Texture packs made on a computer work |
| a pass of its own makes the picture of the samples when it is needed | the pass that draws makes it as it ends (`surface_resolved()` in `runtime/gpu/surfaces.c`), as a phone's card would have to load and store all samples once more for the other |
| | after a clear alone the pass of its own is left, with a draw without colour (`draw_nothing()`): Adreno's driver leaves out a pass without a draw, and the picture with it |

`runtime/android.c` calls the Java side in `android/java`, and nothing else does.

## The game library

| What | Why |
|---|---|
| lld is given `libmain.so` | Android looks for a name only in the libraries that are asked for. Without it the guest's registers are not found |
| segments at multiples of 16 KB | devices with such pages load nothing else. Tried only with 4 KB |
| read-only once it is linked | from Android 17 on `System.load()` refuses what can be written. `dlopen()`, which SDL uses, does not yet |

## Touch

`runtime/touch.c` hands `controls.c` what the fingers want beside the keys, as acts and sticks;
no mouse and no controller is imitated. The launcher takes fingers itself (`take_finger()` in
`ui.c`).

| Where | What the fingers do |
|---|---|
| level | the left thumb has a stick wherever it lands; swiping on the right turns the camera |
| buttons there | jump, strike, crouch, hands, sneak and look around (both stay on until the next tap), pause; run once Harry has learned a move that needs it, items once he has another one to take |
| moves of several buttons | the thumb slides from one button to the next, such as strike to jump for the rising strike. The button it came from is held 0.15 s longer |
| items | a tap takes the next one, holding shows the four places |
| sling, TNT, stink bombs | the button draws back or aims while it is held, for 0.25 s at least, moving the thumb aims, and letting go shoots or throws |
| vines | up and down climb, the stick swings |
| raft | a stick for each thumb, one for each of Harry's arms |
| ice picks | the stick held in a direction strikes in time |
| Atari games | the stick, jump, pause, which also begins the game, begin anew and back to the menu |
| the game's menus | an entry is chosen where the finger is and taken when it lets go |
| films and dialogs | a tap goes on and shows the way past a film |

- The buttons appear with the first finger on the screen and go with the first press on a
  controller; with a controller there from the start they do not come by themselves. The
  hints in the game show the signs of whichever is in use.
- Their pictures are made on the device from the marble of a button on the player's disc
  (`key_art_touch()`); the signs are lines from `tools/touch_icons.py`.
- Size, opacity, how far a swipe turns, and the side are on the launcher's page "Controls".

## Measured

Galaxy S26 Ultra (Snapdragon 8 Elite Gen 5, 12 GB, Android 17), the German disc:

| | |
|---|---|
| preparing | 104 s: 1 s copying, 11 s finding and translating the code, 92 s compiling with `-O1`; 78 s of it behind another app |
| memory | 4 compilers together at most 379 MB, the largest 181 MB |
| heat | 45 °C on the outside from 39 °C before, thermal status 3 of 6 |
| the game | 50 frames a second in the first fight at 3200x2400 with 4 samples a pixel, 3.2 ms a frame in the renderer, 1.5 GB of memory |

Half of the cores compile, and fewer when little memory is free: Android 17 allows the app
8 GB here in front and 4 GB behind another one, and ends apps when the device runs short.

## Data folder

Saved games, settings, texture packs and the log go into a folder the player chooses at the
first start, so that a file manager and a computer reach them. `Documents/The Found Expedition`
is offered. The discs in `orig/` and what is made from them in `gen/` stay in the app: shared
storage is mounted so that nothing in it can be run.

- Android asks once for the access to all files (`MANAGE_EXTERNAL_STORAGE`), as plain paths
  need it there. Whoever refuses can keep everything in the app, after a warning that no file
  manager reaches it and that removing the app deletes it.
- An empty folder is taken, or one with files of ours. What the old place holds moves along;
  a file the new one has already stays, and so does its namesake.
- The choice is in `files/data-folder.txt`. When the folder can no longer be written, the
  launcher asks again. "Data folder" under Tools changes it.

## Preparing goes on in the background

`PrepareService` is a foreground service of the type `dataSync`, with the progress as its
notification, and holds a wake lock. In front, the screen stays on.

## Building

```
python tools/android_clang.py build/android/clang --ndk DIR    # once: clang and lld for the phone
python tools/android.py --install                              # build/android/the-found-expedition.apk
```

- Needs the Android SDK with the platform, the build tools and the NDK that `tools/android.py`
  names, and a JDK from 17 on. There is no Gradle.
- `tools/android_clang.py` builds LLVM's release for AArch64 alone, both programs in one file,
  about 2,700 files to compile. The CI keeps the result until that script changes.
- `tools/android.py` checks its APK: every file is there, nothing of a game, and each library
  loads with pages of 16 KB.
- Android installs an update only with the key of the version before. The CI has it in the
  secrets `ANDROID_KEYSTORE` (base64) and `ANDROID_KEYSTORE_PASSWORD`; here `FE_KEYSTORE` names it.
- `adb logcat -s FoundExpedition` shows the log while it is written.
- Without `--release` the launcher takes options and variables for the next game, with which the
  tests of [testing.md](development/testing.md) work here too:

```
adb shell am start -n io.github.fthomys.the_found_expedition/.StartActivity --esa options "--show-frame-rate,1,FE_GPU_DEBUG=1"
```

Releases and the nightly bring the APK. When its job fails, a release does not come out, and
the nightly comes out without it.
