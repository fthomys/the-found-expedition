# Packages and releases

The program is the same with and without a disc. The CI (`.github/workflows/build.yml`)
builds it with `build.py --program` with every push, through ccache, which keeps per
system what the run before compiled; starts it with `--help`, checks the sound mixes
with `sound-check`, and packs it with `tools/package.py`:

| System | Packages |
|---|---|
| Windows x86_64 | installer from Inno Setup (`packaging/windows/installer.iss`) and a zip |
| Linux x86_64 and arm64 | AppImage and tar.gz, built on Ubuntu 22.04 for an old glibc |
| macOS arm64 | the app in a DMG and a zip for macOS 11 or newer, signed only ad hoc. `dmgbuild` makes the DMG |

A job of its own builds the [app for Android](../android.md), an APK. A nightly comes out
without it when that fails, a release does not come out then.

In `packaging/linux/` are the AppImage's desktop entry and its description for software
centers. `appstreamcli` checks both on the CI, where a warning stops the package. Their name,
the id in them and the one `runtime/main.c` gives the window have to be the same, or Linux
shows the window without its icon.

Beside the packages lies the source of the build in one file, `-source.tar.xz`, with the
toolkit, which GitHub's own source archives leave out. `packaging/licenses.txt` lists what is
in a package; `package.py` stops when the list and the license texts it copies differ.

At the top of the zips, the tar.gz and the AppImage lies `recomplauncher.json`
([recomplauncher.md](../launcher/recomplauncher.md)).

Beside the program lies the folder `translator` with everything that prepares a disc,
so that a player installs nothing. `tools/translator.py` puts it together: `recomp`, the
toolkit's headers the libraries are compiled with, `config/`, `runtime/library/`, the
hooks in `runtime/manual_*.c`, and clang with lld from llvm-mingw, by address and
checksum in that file; a new version of it is a change there. Nothing is written into
the folder later.

There is no disc on the CI. Instead `translator.py --check` has `recomp` take a program of
five bytes apart and translate it, compiles a library of a few lines with
`recomp compile` and the packed clang, and has the packed program run it
(`--test-library`). To try a package here without a download:

```
python tools/package.py test --clang DIR --out build/package
```

`tools/install_compare.py` unpacks zips that `package.py` made and has each prepare every
disc in `orig/` as the launcher does, one after the other, on a desktop nobody sees. It
compares their size, the time of each step, the C code, the objects, and whether the game
runs with each library:

```
python tools/install_compare.py build/old/the-found-expedition-test-windows-x86_64.zip dist/the-found-expedition-test-windows-x86_64.zip
```

On Linux and macOS OpenSSL is built in (`-D FE_STATIC_OPENSSL=ON`).
No game file ever goes there. The icons in `assets/` are drawn by `tools/icons.py`, the
pictures for the installer and the disk image by `tools/package_art.py`. Both need Pillow
and numpy; the build only reads the files.

`tools/installer_test.py` tries the Windows installer. It builds harmless copies, goes
through every page in English and German on a desktop nobody sees, takes pictures of them
in `build/installer-test`, and measures the installation with and without the window. A
message box or a missing file is an error.

## Nightly and release

Every push to `main` replaces the pre-release `nightly`; a tag `v*`
makes a release and posts it in `#tfe-releases` on Discord, through the webhook in the
secret `DISCORD_RELEASES`; a pre-release, with a hyphen such as `v1.1.0-rc1`, is not posted.

The notes of a release are the version's section of [CHANGELOG.md](../../CHANGELOG.md) and
then `packaging/release-notes.md`. A tag whose version has no section stops the CI before it
builds; only a pre-release needs none. `python tools/release_notes.py v1.0.0` prints them
before the tag. For Claude Code the whole way is the skill `release`
(`.claude/skills/release/SKILL.md`).
