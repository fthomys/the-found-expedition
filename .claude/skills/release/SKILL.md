---
name: release
description: Makes a release of The Found Expedition - writes the version's section of CHANGELOG.md from the commits since the last tag, pushes it, and tags it after the owner's yes, so that the CI publishes it. Use when the owner asks for a release, a new version, a tag or the changelog, in English or German, such as "create a release", "tag 1.0.0", "write the changelog", "erstelle ein Release", "mach ein Release", "neue Version", "neu taggen" or "Changelog schreiben". Not for the nightly, which every push to main makes by itself.
---

# Release

Changelog, push, green CI, the owner's yes, tag. In this order: the CI makes the release's
notes from `CHANGELOG.md` and stops a tag whose version has no section there.

A pushed tag publishes: packages for every system, the stable channel of every launcher, and
a message to all players on Discord. It cannot be taken back quietly. So the tag is only
pushed after the owner has said yes to this version with its changelog in front of them. A
request to "make a release" starts the work and is not that yet.

## 1. Where things stand

```
git fetch --tags
git status -sb
git describe --tags --match 'v*' --abbrev=0
gh run list --branch main --limit 1
```

- The branch is `main`, clean and not behind `origin/main`.
- No `v*` tag yet means that this is the first release.
- The CI of the last commit is green. If it still runs, wait for it.
- Search `docs/roadmap.md` for what has to be done "before a release". Name what is open
  there; the owner decides whether it holds the release up.

## 2. The version

Suggest one with the reason in a sentence. The owner decides.

| Change since the last release | Example |
|---|---|
| something new for players | v1.1.0 |
| only repairs | v1.0.1 |
| saved games or settings of an older version no longer work | v2.0.0 |
| to be tried first, reaches nobody through the launcher | v1.1.0-rc1, a pre-release without a section |

## 3. The changelog

The messages of the commits are two to five words, so read what each one changed:

```
git log --reverse --stat v1.0.0..HEAD
git show COMMIT -- docs
```

Write the section above all others in `CHANGELOG.md`:

```
## v1.0.1 (2026-12-31)

- Harry no longer stutters when the camera turns.
- **Improvements** in the settings has a page of its own.
```

- For players: what they see, can do now, or no longer run into. Name buttons and pages as
  they are called on the screen.
- Leave out what players do not notice: tests, tools, the CI, docs, rearranged code, and a
  fault that was never in a release.
- New things first, then repairs. Several commits about one thing are one item.
- Say what has to be done by hand or takes time, such as a disc that is prepared again
  ([when that happens](../../../docs/architecture/game-library.md#when-a-disc-is-prepared-again)).
- Only what is true and was tested. If something was not tried on a system, say so or leave
  it out. No numbers that nobody measured.
- For the first release describe what the program does, from `README.md` and the ticked
  items of `docs/roadmap.md`, not how it came about.
- Plain sentences, no praise, no dashes but the hyphen.

## 4. Check and show

```
python tools/release_notes.py v1.0.1
python tools/check.py
```

Show the owner the section and the version, and wait for corrections.

## 5. Push the changelog

```
git add CHANGELOG.md
git commit -m "Add changelog v1.0.1"
git fetch && git push origin main
gh run watch
```

The commit holds nothing else, and the tag goes onto it. The CI has to be green on every
system first: a tag on a broken commit makes a release without packages.

## 6. Tag

Ask for the yes now, unless it was given for exactly this version and text. Then:

```
git tag v1.0.1
git push origin v1.0.1
```

## 7. Look at the result

```
gh run list --limit 1
gh release view v1.0.1
```

- Every job is green, and the release has the Windows installer and zip, the two Linux
  packages for PC and for ARM, and the Mac's disk image and zip.
- The notes begin with the changelog.
- Tell the owner the address of the release and what was not checked.

If the CI fails before there is a release, find the cause and tell the owner. Deleting or
moving a tag needs their yes as well. Once a release is out, its tag stays: the repair
becomes the next version.
