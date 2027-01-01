# Roadmap

What is planned, in order: `[x]` done, `[ ]` open. Tick a box in the
commit that finishes it and add what it leaves open. The owner decides
the order.

## 1. Translate and build: done

- [x] Unpack the German, French, European and US disc and recognise them by hash, untouched
      copies and those of the usual tools alike
- [x] Translate all of them to C, every code section included
- [x] Find functions that are reached only through a pointer (`tools/find_seeds.py`)
- [x] Build on Windows with Visual Studio 2026
- [x] One command for everything (`make`)

## 2. Boot to the menu: done

- [x] C runtime, kernel imports, the game's own threads
- [x] Direct3D device with the TV standard of the disc (50 Hz on the European ones)
- [x] The engine starts and reads its archives
- [x] The main loop runs, with the GPU's callback at the end of each frame
- [x] Legal notice, company logos and the demo film
- [x] The controller is found and the title screen comes up, at 60 frames a second
- [x] Main menu, a new game, its first scene and the first level (US version)
- [x] All versions load the title screen

## 3. Playable from start to end

- [x] Full speed: our own renderer on the graphics card (Vulkan, Direct3D 12)
- [x] 50 Hz for the European discs
- [x] Menu and first level on the German and European version
- [x] The French version: all levels load, saving and loading, our pages in French. Not played
      through
- [x] Controls, played by the owner
- [x] The keyboard without a controller
- [x] Even frames: each one waits for its own vertical blank
- [x] Shaders are kept and made before the game needs them, from the second start on
      (`tools/first_start.py` measures the first one)
- [x] Sound effects, streamed music and speech, by ear
- [x] Sound modes: stereo, surround 5.1 (on headphones through Windows' spatial sound), Pro Logic II and mono
- [ ] First level without a stop
- [x] Saving and loading, tried in the first level on every version
- [x] Every level loads and runs on every version (`tools/levels.py`), twelve
      seconds in each, except `0-jason`, a test level of the developers
- [ ] The extras: Pitfall II and the credits run, the Atari games on the device
      inside level `a70` have not been seen yet
- [ ] The whole game played through on every version

## 4. Linux and macOS

- [x] The renderer with Metal, without complaints from Metal's validation
- [x] Our own code and the toolkit are built in the CI on Linux, Windows and macOS (no
      game there)
- [x] One SDL on Linux and macOS: our SDL3 sound and controllers replace the toolkit's SDL2 ones
- [ ] `--software` on Linux and macOS: the toolkit's window for it is SDL2 and left out
- [x] The game runs on Linux and on a Mac with Apple silicon, on an M4 through the fight
      after New Game too, tried by the owner
- [ ] The packages for Linux on ARM with the game; so far only the CI has started them
- [ ] Macs with an Intel processor, later. Our patch 0009 does not compile there, and
      without it the sound would wait for ever: the decoder for trapped writes,
      `mmio_decode_x86_64.h`, knows the registers of Linux only

## Android

In the nightly and in releases once it is on `main` ([android.md](android.md)).

- [x] The launcher starts and draws with Vulkan, by touch. Seen on a Galaxy S26 Ultra with Android 17
- [x] A disc prepared on the phone, picked on the launcher's own page: all four, also behind another app, with the screen locked, and after a cancel from there on
- [ ] The same with the system's file picker
- [ ] `-O2` against `-O1`, and more compilers against the heat
- [x] The game runs: title, menus and the first fight, 50 frames a second
- [x] Sound, saving, loading, and coming back by the icon to a game that waits in its pause menu, also after half an hour with the screen locked
- [ ] The music stutters for about three seconds after a first start, 30 ms every 0.3 s from second 6 on, perhaps while the shaders are made
- [x] Saving and quitting in the pause menu by touch and by mouse, on the German, the European and the US disc (`touch_test.py`, `keys_test.py`, `--only leave`), and by hand on a phone
- [ ] The same on the French disc
- [ ] "Exit Game" leads back to the launcher, which took it for a crash (-1). Changed, not seen on a phone yet
- [ ] The game with a controller
- [ ] The other kind of question in a level (0x0006AA50), which mouse and finger cannot answer yet if it is ever asked
- [x] The CI puts the app into releases and the nightly
- [x] The first nightly with the app
- [ ] The launcher's telegram about a newer version, seen with a real release
- [x] Touch controls that carry out the game's own actions; they go when a controller is used
- [x] Touch tried without a phone (`touch_test.py`): walking, camera, combined moves, items, sling, TNT, raft, ice picks and Pitfall!
- [ ] The same by hand on a phone, with vines and Pitfall II
- [ ] A phone whose graphics card has no DXT textures (`FE_GPU_NO_BLOCKS` stands in for one)
- [ ] A device with pages of 16 KB

## 5. Launcher and packages

- [x] Packages for Windows, Linux and macOS, made by the CI: a pre-release `nightly`
      with every push, a release with every tag `v*`
- [x] One log for the launcher, the preparing and the game, offered where something
      goes wrong, with five levels to choose from

The first early build:

- [x] The translated code as a library of its own, built once per disc, and our
      code as a program, ready to run. An update then brings only the program, and
      a new hook compiles two files
- [x] A compiler and the translator in the package, so players install nothing else.
      A whole first start was only seen with the Windows package; Linux and macOS
      are checked by the CI with a library of a few lines
- [x] A launcher that takes the player's disc image, recognises the
      version and translates it on their machine, about a minute on a fast PC. It comes first at every start
      and looks like Harry's notebook, drawn by us: nothing of the game is in the
      download
- [x] Choosing between several installed versions. That is the choice of language
      too: each disc has only one
- [x] The launcher itself in English and German
- [x] The settings of the picture, window or full screen, Vulkan or DirectX 12, the
      folder of the saved games and the Discord server in the launcher
- [x] The Windows installer as a page of the notebook: the way on the map grows with
      the installation, and a stamp ends it (`tools/package_art.py`,
      `tools/installer_test.py`)
- [x] The Mac disk image as a treasure map, the app dragged onto the cross. Seen in
      Finder on the CI; nobody has installed from it yet
- [x] The game on the player's Discord profile: the level, how much is done, for how
      long, with a switch to turn it off. Seen with a stand-in on Windows
      (`tools/discord_test.py`), not yet with Discord itself
- [x] A faster translation: the disassembly and writing the C code are a program in C,
      checked against the Python toolkit. 7 seconds instead of 250, and 51 for a whole
      first start instead of 341
- [x] The rest in C too: reading and unpacking the disc, sorting the code, compiling and
      the steps around it (`recomp prepare`), so that no package needs Python. With a
      disc only tried on Windows; Linux and macOS are checked by the CI without one
- [x] The launcher says when there is a newer version and fetches it, from the channel
      the player chose: stable, nightly or off
- [x] Setting up, settings, saved games and playing from RecompLauncher (`recomplauncher.json`).
      Seen with a stand-in on Windows (`tools/recomplauncher_test.py`), not yet in
      RecompLauncher itself
- [x] The licence duties of the LGPL parts: every package has the licence's text, the
      notices and the address of its source ([CREDITS.md](../CREDITS.md))

Right after it:

- [x] Saved games in the launcher: look at them, import one, bring a backup back
- [ ] The first start recognises the monitor, its resolution and its refresh rate
      and picks a window or the whole screen to match
- [ ] The choice of the monitor when there are several, in the launcher and in the
      game's settings; a monitor that is gone falls back to the main one
- [x] Window, borderless and full screen to choose from
- [ ] Resolution and refresh rate for full screen, which takes those of the desktop so far
- [x] Icons of our own: the notebook for the launcher, a compass for the running game

## 6. Better than the original, each switchable

- [x] Keyboard and mouse: they carry out the game's own actions, the camera is on the mouse, every key can be
      changed in the launcher, and menus take the pointer. The keys of the PC version work beside ours. Tried without a
      window on all four discs (`tools/keys_test.py`)
- [ ] Keyboard and mouse played by hand: the pointer's capture and return, the mouse's speed, vines, swimming, and the
      animals Harry rides
- [ ] Changing keys in the notebook too
- [x] Buttons of a controller of one's own choice in the launcher, paddles included. Tried with controllers made by SDL
- [ ] Paddles of more controllers. Those of the Switch 2 Pro Controller arrive. An Elite Series 2 is known as an Xbox
      controller on Windows, but none of SDL's drivers there passes its paddles on. A handheld's and those on Linux were
      not tried
- [x] The Switch 2 Pro Controller on a cable on Windows, every button tried with a real one
- [ ] Rumble of the Switch 2 Pro Controller on Windows, its other controllers there, and Bluetooth
- [x] Higher render resolutions, sharper textures at an angle, smooth edges
- [x] Widescreen without stretching, the interface in place. Scenes with black
      bars fill a 16:9 screen, films and the legal notice stay 4:3
- [ ] Wider than 16:9 (21:9, 32:9), which is there but has not been looked at
- [ ] The display with everything it can show (items, amounts, bosses) on a wide
      screen; seen so far: the health and the canteen
- [ ] 60 Hz on the European versions as in 2004; with the frame rate 60 they run at 60
- [x] Frame rates of 60, 120, 144 and 240 and Unlimited (1000 at most) on the page
      "Display", each frame counted as long as it took, and VSync that can be switched off
- [x] The game's millisecond clock counts every millisecond, as on the console (patch
      0018). On the 15.6 ms steps of Windows the German disc ran 16 % too fast at 50 Hz
- [ ] Havok's objects and scenes checked above 60 frames a second; so far films
      (`tools/films.py`), Harry's running and jumping and the game's clock ([frame-time.md](game-notes/frame-time.md))
- [x] A folder for texture packs, and the game's textures written out by name to make
      them from ([texture-packs.md](architecture/texture-packs.md)). Seen with a test pack
      in `a05` on the US disc. Open: packs compressed on the card. The PC version has no
      larger textures ([other-versions.md](game-notes/other-versions.md#the-pc-version))
- [x] One of several texture packs, all or none: F9 while playing with its name at the top,
      the notebook and the launcher. Seen in `a05` on the German disc
- [x] A remaster from the player's own disc in the launcher, with a choice of models that are
      downloaded, a test of the graphics card and the model before it, and going on after
      Cancel ([remaster.md](launcher/remaster.md)). Tried on Windows with an RTX 4080 only
- [x] Texture packs managed in the launcher: size, on and off, deleting, and bringing one from an
      older remaster up to date
- [ ] Sharp shadows: the shadow texture, 64x64, drawn larger than the rest
- [x] Full detail in the distance, "Distant Detail" on the page "Graphics"; "Good"
      takes "More", "Best" "Most". Measured in `a05` on the US disc as more draws
- [x] Settings explained for players, `docs/user/settings.md` and `settings.de.md`, and
      texture packs in `docs/user/texture-packs.md` and `texture-packs.de.md`
- [x] Effects on the picture before the display: sharpening, bloom, stronger colours,
      on a page "Effects"; "Good" sharpens, "Best" adds bloom. Seen in `a05` on the US
      disc. With strong bloom and the most detail as well, a frame at four times the
      resolution is done 1.3 ms later after the blank (median, `tools/slow_frames.py`,
      RTX 4080 with Vulkan); still a frame every blank
- [ ] More effects: ambient occlusion and depth of field in scenes, which need the depth
      buffer without several samples a pixel, and colours per level
- [x] Reverb that fits the place, on the page "Sound": heard in a recording of `c09`
      on the US disc, where the quiet seconds get 1.5 to 2 dB louder with "Strong"
- [x] The music no longer stops now and then. A rare gap of 2 s is left, seen only when
      provoked: [open.md](open.md#a-packet-of-the-music-entered-twice)
- [x] The game no longer ends when the music changes on a busy computer or a slow drive.
      Provoked with slow reads: 3 of 3 runs of eight levels had the fault before, 0 of 3 after
- [x] The cheats as switches on a page "Cheats", and the developers' values for running,
      jumping, falling damage and the camera on "Gameplay". Nicole seen in `a05`;
      the values are written, how they play has not been seen yet
- [ ] The ambush in the Native Jungle (`a50`) ends as it should, as in the Wii version
- [x] Saved games as on a PC: one file per place with date, level and playing time
      in its name, backups, and the same places for all versions of the disc
- [x] Importing saved games from an Xbox and from the PlayStation 2 version
- [ ] Importing with files from real consoles: a `save.dat` off an Xbox and a
      `.psu`. So far they came from our own runs, PCSX2 and a `.psu` made from a card
- [x] A quick start, straight to the title screen: no legal notice, no logos, no
      film before the title. The way of 2004 is a choice on the page "System"
- [x] The frame rate and the renderer's work at the top left in the game's font,
      from the title screen on, switched on the page "Display" and with F3; on Windows
      with the memory it has on the graphics card
- [x] Button pictures that match the controller in use: LB, RB, LT and RT made from
      the disc's pictures, the PlayStation 2's for a PlayStation controller, the GameCube's for a GameCube one,
      signs of our own for one of the Switch, and a choice on the page "Controls". Seen by
      the owner in the game. The keyboard and the mouse have pictures of their own
- [x] A page "Tools" in the launcher above the settings, for what a player can do that
      is not a setting: preparing a disc again, adding one, opening the folders and the
      log, looking for a new version (`tools/launcher_pictures.py` shows it)
- [x] A launcher that feels like a game: a camp table at night on which every page is a
      thing, lit by the graphics card in every frame, with the way down to the cross
      while the game starts ([table.md](launcher/table.md)). Tried on Windows with an
      RTX 4080, with Vulkan, Direct3D 12 and without a graphics card. Open: Linux, macOS
      and a handheld
- [x] Settings, tools and saved games of the launcher as boards on ropes in the jungle behind
      the table, with every setting of the game's own menu ([boards.md](launcher/boards.md))
- [x] The launcher with a controller ([pages.md](launcher/pages.md)). Tried on Windows with
      controllers made by SDL (`tools/launcher_pad.py`), not yet with a real one
- [x] A page of its own for choosing a disc image or a saved game, also with a controller.
      Tried on Windows only
- [x] Settings in one place, kept for the next start, that take effect while the
      game runs. The first start has the good picture, not the Xbox's
- [x] "Found Expedition" first on the game's options page, drawn by the game in
      Harry's notebook, with the pages "Picture" (and below it "Display", "Graphics" and
      "Effects"), "Sound", "Controls", "Gameplay", "Cheats" and "System"
- [x] "Exit Game" in the main menu, which ends the program after a question
- [x] Menu text in solid ink; "Original" keeps the game's lighter ink
- [ ] More there: the monitor on "Display", keys and buttons of one's own on "Controls"
- [x] F10 switches between the picture of 2004 and ours while playing
- [ ] A photo mode: stop the game, move the camera, hide the display, save a
      picture at full size
- [ ] An extras page: start Pitfall and Pitfall II, choose a level, full health
- [ ] Go on with the last saved game right after the start
- [x] Harry turns round at once, the first of the fixes on the page "Controls"
- [ ] More fixes to how the game plays, each with a switch of its own
