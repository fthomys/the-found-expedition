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

## The game's streams

The game plays the streams of `audiostr.xwb` from a table of six slots at 0x004641C0, 0x74
bytes each:

| Offset | What |
|---|---|
| +0x00 | the object that reads the file, 0 without one |
| +0x04 | DirectSound's stream |
| +0x14 | the buffer, two packets long |
| +0x40 | bytes left to read |
| +0x48 | bytes in a packet |
| +0x50 | 1 until the stream is set up; the walk passes it by |
| +0x54 | 1 when the slot is free |
| +0x58 | a byte, 1 while the beginning of the stream is being read |
| +0x59 | a byte, 1 when it begins again at its end |

| Step | Thread |
|---|---|
| 0x002F00B0 takes a free slot and asks for the beginning of the stream | the game |
| 0x00310D10 finds the read finished and calls 0x002EFF60, which makes both objects | the game |
| 0x002F0450 walks through the slots, reads the next packets and hands them to DirectSound | the scheduler |
| 0x002EF800 stops one, and 0x002EF770 gives back what it holds | the game |

No lock is involved. The scheduler has the highest [priority](program.md#threads), which is
enough on the console's one processor.

## Streams

The music plays on voice 116 of the sound chip, in the menu and in `a100` on all three
discs. A stream has two segment lists, A and B. While one plays, the other is filled with
the next packet, 0.3 to 1.4 s of sound. When a list ends, the chip goes on with the other
and interrupts; the DPC takes the finished list off, and the next packet comes 20 to 30 ms
later. When both lists are empty, DirectSound pauses the voice until there is a packet
and fills the list the voice waits on.

DirectSound's stream object:

| Offset | What |
|---|---|
| +0x88, +0x98 | list A, list B: its packets, at +8 the number of segments, at +0xC the bytes |
| +0xA8 | packets that wait for a list |
| +0x190 | the list that plays, 0 or 1 |
| +0x194 | how many lists the chip has |

A setting reaches a voice in two writes: 0xFE8202F8 selects the voice, the next ones are its
format (0xFE820304), volumes, pitch and lists (0xFE820320, 0xFE82035C). The DPC does this
for every playing voice, the game's threads for the voice they change. Only the raised
IRQL keeps the two apart, which is enough on the console's one processor.

The addresses are in [addresses.md](addresses.md#sound).
