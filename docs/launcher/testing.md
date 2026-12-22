# Testing the launcher

`FE_LAUNCHER_SCRIPT` names a file with one step a line:

```
answer D:/discs/usa.iso
key Tab
key Return
until main
shot build/runs/main.bmp
quit
```

| Step | Does |
|---|---|
| `wait 500` | waits that many milliseconds |
| `until main` | waits for a page: `welcome`, `main`, `tools`, `textures`, `remaster`, `packs`, `pack`, `delete`, `settings`, `saves`, `pick` (which one), `prepare`, `update`, `error`, or `game` while it runs. `looked` waits for GitHub's answer about updates, `rested` until the remaster has nothing left to do |
| `click X Y` | a click at design pixels |
| `key Tab` | a key, by SDL's name for it |
| `answer FILE` | what the next file dialog answers |
| `shot FILE` | saves the next frame as a BMP |
| `quit` | closes the window |

`tools/launcher_pictures.py` takes pictures of Welcome, Discs and Tools with a newer version
on offer, in both languages.
