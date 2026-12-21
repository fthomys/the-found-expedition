# Sound

## Files

`audiostr.xwb` is a wave bank (`WBND`, version 2) with 68 streams, the
`AudioStreams` of the index; `audiostr.xsb` (`SDBK`) is its sound bank.
`dsstdfx.bin` is the standard effects image for the sound chip's DSP.

## The console's setting

The console's sound setting is `XC_AUDIO`, setting 9 of
`ExQueryNonVolatileSetting`: in the low word 0 stereo, 1 mono, 2 surround;
the bits 0x30000 allow the encoded outputs. The game never asks for it.
DirectSound reads it once, when it starts. Told surround instead of stereo,
it puts the sounds on the same mix bins.

Who reads it is in [addresses.md](addresses.md#sound).

## Mix bins

DirectSound's nine default sets are 6, 8, 7, 9, 2, 10, 3; the same without 3; without 10 and 3;
6, 8, 7, 9, 10; 6, 8, 7, 9; 0 to 5; 0, 1, 4, 5; and 0, 1 twice. Of the 32
mix bins, these carry sound:

| Bin | What | Why |
|---|---|---|
| 0, 1 | front left, front right | the six-speaker set is 0 to 5; the menus play their music here |
| 2 | centre | in the six-speaker set, not in the four-speaker one |
| 3 | low frequencies | in the six-speaker set, not in the four-speaker one |
| 4, 5 | back left, back right | the four-speaker set is 0, 1, 4, 5 |
| 6, 7 | front left, front right of positioned sounds | the music, a stereo stream, plays on them in a level |
| 8, 9 | back left, back right of positioned sounds | paired with 6 and 7 in every positioned set |
| 10 | a send to an effect of the sound chip | in the positioned sets only; silent in every run so far, as the game sets no reverb |

The sound effects are mono. DirectSound spreads each over 2, 6, 7, 8 and 9
by where it is; the game uses no voice below 64, so none of the chip's
own 3D filters.
