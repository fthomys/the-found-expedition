# Texture packs

[Deutsch](texture-packs.de.md)

A texture pack is a folder of pictures that the game draws in place of its own
textures, at any size up to 4096 pixels. The Found Expedition comes without packs. You
make your own from the game's textures.

## Where they go

Packs live in the user folder:

| System | User folder |
|---|---|
| Windows | `%LOCALAPPDATA%\The Found Expedition` |
| Linux | `~/.local/share/the-found-expedition` |
| macOS | `~/Library/Application Support/The Found Expedition` |

Each pack is a folder in `Texture packs`, with a PNG file for each texture it changes:

```
Texture packs/
    My pack/
        a_kg_vistaa.png
        jungle/
            a_jj_rock.png
```

The file name is the texture's name.

## Choosing one

F9 switches while you play: each pack by itself, with several also all of them together,
and off. The name of the pack shows at the top. The same choice is in the notebook,
"Texture packs" on the page "Graphics", and in the launcher on the page "Picture". With
"All", the first pack by name counts where several change the same texture. The picture of
2004 (F10) has no packs.

Switching to a pack reads its pictures again, so you see a changed picture without a
restart. A new pack folder shows in the list after one.

## Letting the launcher make one

"Remaster the textures" in the launcher, under Tools and then Textures, makes a pack with
every texture of your disc four times as large. An AI does it on your graphics card.

1. Choose a model. With several packs, F9 shows the difference while you play.

   | Model | What it is like |
   |---|---|
   | UltraSharp | sharp and clear, invents little |
   | HDCube 3 | made for the textures of GameCube games, takes the pattern of the compression out |
   | Remacri | the sharpest, invents the most |
   | Nomos8kSC | soft and clean, closest to the original |

2. "Download and test" fetches the model and the program Real-ESRGAN, 76 to 108 MB, and tries
   both on your graphics card. It then says whether they work and how long it will take.
3. "Start". You can cancel at any time; the next time goes on from there.

An update of the program never changes your packs. When a pack from an older version can be made
better, the launcher says so under Play and on the pack's page: "Bring it up to date" makes
only the textures again that are made differently now. Keep pictures you changed yourself in a
pack of your own, or they may be replaced then.

You need a graphics card with Vulkan and 2 GB of free space. On an RTX 4080 a pack takes about
five minutes, on small cards it can take an hour and more. UltraSharp, HDCube 3 and
Remacri are not for commercial use (CC BY-NC-SA 4.0); Nomos8kSC is free for any (CC BY 4.0).

## Managing packs

"Manage texture packs", under Tools and then Textures, lists your packs with their size. Choose
one to switch it on or off, go on with one that is not finished, open its folder or delete it.
A deleted pack is gone for good; the game's own textures stay.

## Making a pack yourself

1. In the launcher, choose "Save all textures" under Tools and then Textures: every texture of the disc
   lands in the folder `Textures of the game`, named as the pack needs it and with the
   top of the picture at the top. Files that are there already stay. Or turn on "Save
   textures" on the page "System" and play through the places you want to change:
   then only what the game shows lands there.
2. Change the pictures in any image editor, or make them larger with an upscaler on your
   computer. Keep the file name and the shape: a picture of 128 by 64 can become 512 by
   256, not 512 by 512.
3. Put the changed pictures into a folder of your own in `Texture packs`. Folders inside
   it are fine, four levels deep.
4. Start the game.

Transparent parts of a PNG stay transparent. The same names hold on the German, European
and US disc, so a pack works with all three. The buttons that The Found Expedition makes
for newer controllers can be changed too: `found_button_lb`, `found_button_rb`,
`found_button_lt` and `found_button_rt`.

## When two packs have the same picture

Loose files directly in `Texture packs` come first, then the packs in the order of their
folder names. The first picture with a name is the one drawn. To put a pack first, give
its folder a name that sorts before the others, such as `1 My pack`.

## Graphics memory

A pack's pictures sit on the graphics card as they are, without compression. A picture
of 2048 by 2048 takes about 22 MB there with its smaller levels, one of 4096 by 4096 about
90 MB. A picture the game has not drawn for about 20 seconds leaves the card again.

## Sharing

The pictures in `Textures of the game` are the game's own, and so is a pack made from
them, also when it is made larger. Keep them on your computer and do not pass them on.
