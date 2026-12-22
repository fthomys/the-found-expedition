# Known issues

What is broken and known. A tick means repaired, with the version that has it. If you run
into something that is not here, please
[tell us](README.md#something-went-wrong).

## In the game

- [x] The music or a background sound stops now and then, for a moment or until the next
      level. Repaired after v1.0.1.
- [x] The picture stands still for good, mostly at the start, on a computer that is very
      busy. Repaired after v1.0.1; until then start the game again.
- [ ] **The game can end when the music changes**, such as on the way into the next level.
      Seen only in tests so far, on a computer at full load and with a very slow drive. The
      cause is found ([details](docs/open.md#the-game-ends-when-the-music-changes)).
- [ ] **The controller does nothing after the start.** Seen once, in a test on a computer at
      full load. If it happens to you, start the game again.
- [x] Films stutter at frame rates such as 120. Repaired in v1.0.1.
- [x] Hard triangles where one ground goes over into another, with a pack from "Remaster the
      textures". Repaired in v1.0.1: run the remaster once more with the same model.

## In the launcher

- [x] It stays on the page that prepares the disc although it is done, on newer Linux
      systems. Repaired after v1.0.1; until then press Cancel, the disc is ready.
- [ ] **"Remaster the textures" fails with "difference 127"** on a handheld with Linux. The
      nightly builds have a repair that nobody tried on one yet.

## In the original too

- [ ] The ambush in the Native Jungle does not end as it should. The Wii version does it right.

What is planned or was never tried, such as keyboard and mouse or the packages for Linux on
ARM, is on the [roadmap](docs/roadmap.md).
