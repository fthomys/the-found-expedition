# Privacy

The Found Expedition collects nothing. By itself it goes online only to look
for a newer version of itself, and that can be turned off. Building it downloads four libraries from GitHub the
first time: SDL3, glslang, SPIRV-Cross and Capstone.

Saved games, your settings and the game's cache go to one folder on your computer
([where](docs/launcher/README.md#where-everything-is)). When you report a problem, you
choose what to attach; a log contains the folder paths you started the
program with.

On Android the file picker gives the app only the disc image or saved game you choose. The access to
all files, if you allow it, is used for the [data folder](docs/android.md#data-folder) alone. The app
goes online only for the question below, and Android's cloud backup is off for it.

## Updates

A downloaded package asks GitHub at every start of the launcher whether there is
a newer version, with the `curl` of your system or Android's own connection. GitHub sees your internet address,
as with every visit to a web page, and the name of the program. Nothing about you,
your computer or your discs is sent. A new version is downloaded only when you
choose it, on Android by your browser. "Updates: Off" in the launcher's settings stops the question. A program
you built yourself never asks, and neither does one that RecompLauncher started: that
launcher looks for new versions itself.

## Remaster

"Remaster the textures" in the launcher downloads a program and a model from GitHub and
Hugging Face with the same `curl`, once, when you press "Download and test". They see your
internet address and the name of this program. Your textures stay on your computer: the
upscaler runs there and sends nothing.

## Discord

If the Discord app runs on your computer, the game tells it what your profile
shows: the name of the game, the level, how much is done, since when you play,
the version of your disc and your system. It hands this to
the app on the same computer and to nobody else; what Discord does with it is up
to Discord and your settings there. "Discord Presence" in the launcher's settings
turns it off. Without the app nothing happens.

This page changes together with the next feature that goes online.
