# Texture packs

How to make and use one is in [texture-packs.md](../user/texture-packs.md).

The game copies a texture's pixels from `textures.arc` to memory as they are
([textures.md](../game-notes/textures.md)). At the start a thread of its own reads the
names from the disc with a hash of each first level; the renderer hashes the first
level it is given once per upload, and so knows the name of everything it draws.

| In the user folder | What |
|---|---|
| `Texture packs/<pack>/<name>.png` | drawn in place of the texture `<name>`, at any size up to 4096, with its mipmaps made on the card. Loose files in `Texture packs/` come first, then the packs by name, and folders in a pack are searched to four levels. The first picture of a name counts |
| `Textures of the game/<name>.png` | what the game draws, once a name, while `write-textures` is on, or every texture of the disc from "Save all textures" in the launcher's Tools; files there stay: the place to start a pack from |

The pictures are read and decoded on that thread; until one is ready, the game's own
texture is drawn. One the game has not drawn for 1200 frames goes off the card.
`texture-packs` 0, and the picture of 2004, draw the game's own textures; 1 draws all
packs, and any other value one of them: `texture_pack_key()` of its folder's name, so that
it stays the same pack when others come or go. Another choice lets go of the pictures on
the card and reads the files again. The same works for a texture of the disc shown in
place of another.
