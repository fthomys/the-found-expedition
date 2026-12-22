# The remaster

"Remaster the textures" makes a texture pack from the chosen disc, four times as large, with
an upscaler on the graphics card. Nothing of it comes with the program; the player downloads
it here:

| What | From | License |
|---|---|---|
| Real-ESRGAN's program `realesrgan-ncnn-vulkan` | its release v0.2.5.0 on GitHub, for Windows, Linux on x86-64 and macOS | MIT |
| UltraSharp by Kim2091 | the author's page on Hugging Face | CC BY-NC-SA 4.0 |
| HDCube 3 by Venomalia | the author's repository on GitHub | CC BY-NC-SA 4.0 |
| Remacri by FoolhardyVEVO | Upscayl's repository on GitHub | CC BY-NC-SA 4.0 |
| Nomos8kSC by Philip Hofmann | Upscayl's repository of further models on GitHub | CC BY 4.0 |

Each address names one fixed version, and each file is checked against a sha256 in
`runtime/launcher/remaster.c`. HDCube 3 exists only for PyTorch: `checkpoint.c` copies its
numbers into the form the program reads, and does not look at the instructions in that file.

| Step | What |
|---|---|
| Test | six pictures of our own go through the card. It has to answer within three minutes, and its pictures made small again must look like what went in, which a driver that computes wrong does not manage. The speed gives the time the work will take and the size of the tiles |
| Tiles | the card computes a picture in tiles. Windows and AMD's driver on Linux stop a card that is busy with one for two seconds, and an AMD Z1 Extreme on Linux was stopped with tiles of 200. So the test uses tiles of 64 pixels, and of 32 when that fails. The work takes 200 or 100 where two of them need less than half a second, as larger ones are faster |
| Before the upscaler (`upscale.c`) | a texture gets a margin, from its other side when its edges fit each other, else mirrored, so that no seam comes in. Where only black or white lies under what is transparent, the colour beside it grows three pixels into it, or it would come in as a dark edge. Any other colour there stays: the game draws it where one ground goes over into another |
| After it | the margin goes, and the transparency comes back, made larger apart from the colours. Cut out stays cut out |
| Without the upscaler | lightmaps, which have no detail to find, and textures of 16 pixels and less, in which it only invents; both are made larger smoothly |
| Left out | fonts and the legal notices, whose writing it makes unreadable |

The pack is `Texture packs/Remaster <model>`. A texture goes there when it is done, so after
Cancel the next time goes on from there, and at the end the pack is switched on. An upscaler
that ends early is started again for what is left, as long as that brings something.

## An older pack

`remaster.txt` in a pack says by which method it was made and since when. In a pack without it, or
from an older method, the textures with transparency are to be made again. That never happens by
itself: the launcher names it under Play and on the pack's page, and the player decides.
`pack_list.c` compares each pack of the remaster with the textures of the chosen disc, so the page
says how many are older or missing, also after Cancel in the middle.

## Testing

`tools/remaster_test.py` goes through all of it without showing a window: every model, no net,
a wrong file and going on after Cancel. `FE_UPSCALER_URL` names a stand-in for the net.
`tools/packs_test.py` does the same for the pages about texture packs.
