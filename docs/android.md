# Android

An app for phones and tablets with a 64-bit ARM processor and Android 11 or newer, installed
by hand from the nightly. It is the same program with the same launcher; the disc is prepared
on the device, and nothing of the game is in the APK. What is open is in the
[roadmap](roadmap.md#android).

Recommended are a Snapdragon 8 Gen 2 or newer and 12 GB of memory. The first page of the
launcher says so on a device with less, which can go on all the same.

## How it differs

| Elsewhere | On Android |
|---|---|
| a program that starts itself again as the game | two activities in two processes, `LauncherActivity` and `GameActivity`, which both run `libmain.so`. The launcher hands over the same options, and the game's result comes back as the activity's |
| the launcher reads what the game prints | it sleeps meanwhile, so the game writes into the same log itself (`log_join()`) |
| `recomp`, clang and lld in the folder `translator` | programs named `lib*.so` in the app's library folder, the only one Android starts any from. SDL starts them, and runs in them without Java, after `patches/sdl/` |
| headers, addresses and hooks beside `recomp` | in the APK, unpacked to `files/translator` when they changed; `FE_TRANSLATOR` tells `recomp` where |
| a path to the disc image | an open file from Android's picker, which `recomp prepare -` reads as its standard input. It ends on SIGTERM and with the launcher |
| a user folder the system names | the [data folder](#data-folder) |
| the program goes on behind another window | in a level the game opens its pause menu, then stands still until the player is back (`controls_away()`) |
| the remaster, Discord's profile, window sizes | left out. Texture packs made on a computer work |

`runtime/android.c` calls the Java side in `android/java`, and nothing else does.

## The game library

| What | Why |
|---|---|
| lld is given `libmain.so` | Android looks for a name only in the libraries that are asked for. Without it the guest's registers are not found |
| segments at multiples of 16 KB | devices with such pages load nothing else. Tried only with 4 KB |
| read-only once it is linked | from Android 17 on `System.load()` refuses what can be written. `dlopen()`, which SDL uses, does not yet |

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
adb shell am start -n io.github.fthomys.the_found_expedition/.LauncherActivity --esa options "--show-frame-rate,1,FE_GPU_DEBUG=1"
```

The nightly brings the APK, a release does not. When its job fails, the nightly comes out
without it.
