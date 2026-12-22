# Known issues

What is broken and known. A tick means repaired, with the version that has it. If you run
into something that is not here, please
[tell us](README.md#something-went-wrong).

## In the game

- [ ] **The music or a background sound stops** now and then, for a moment or until the next
      level. The game goes on as usual. The cause is found
      ([details](docs/open.md#the-music-stops)).
- [ ] **The controller does nothing after the start.** Seen once, in a test on a computer at
      full load. If it happens to you, start the game again.
- [ ] **The picture stutters when the jaguar jumps at you** in the first fight, on handhelds.
      Much better in the nightly builds, tried on a ROG Ally: a short drop is left when its
      glow covers the whole screen. Anti-aliasing at 2x helps.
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
