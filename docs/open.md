# Open problems

What was looked into and is not solved, so that the next attempt starts here and not at
the beginning. A problem that is solved leaves this page.

## The game ends when the music changes

Rare, and in v1.0.1 as well. The log ends with `[ICALL] target 0x00000000 is not code`; the
call comes from 0x002EFB00, which reads the next packet of a stream.

### The cause

Nothing locks the game's own streams ([sound.md](game-notes/sound.md#the-games-streams)). The
scheduler looks after them, and the game's thread stops one and starts the next in the same
slot. On the console the scheduler has the highest priority, which keeps the game's thread out
while it works. Here both run at the same time, and two things hold the scheduler up in the
middle of a stream: a computer without a free processor, and a slow drive, as the toolkit
reads the file within the call that on the console only starts the read. It then goes on with
a file object that was given back meanwhile.

| Test | Ended this way |
|---|---|
| nine games on 12 threads | 1 of 45 starts |
| eight levels one after the other, each read of the music 60 ms late | 1 of 6 runs, in a build from before patches 0019 and 0020 |
| all 90 levels of each disc, six games at once | none |

### Next

1. A lock of our own around the four functions that touch a slot: the walk (0x002F0450), the
   start (0x002F00B0), the answer to the read (0x002EFF60) and the stop (0x002EF800). They are
   hooks that take it and call the original. DirectSound's own lock is taken inside them, so
   ours always comes first. New hooks mean that a player's disc is
   [prepared again](architecture/game-library.md#when-a-disc-is-prepared-again) with that update.
2. Reads that go on in the background, as on the console, need no new library. They help with a
   slow drive and not with a busy computer.

To provoke it: 60 ms of waiting in `bridge_NtReadFile` for reads of 18,432 bytes, which are the
music's, and a new level every few seconds.

## A packet of the music entered twice

DirectSound protects itself by raising the IRQL, which on one processor keeps everyone else
out ([sound.md](game-notes/sound.md#streams)). The toolkit runs the game's threads and DPCs
side by side, and there the level is only a number. Settings for the wrong voice came from
this and are repaired ([runtime.md](architecture/runtime.md#hardware)). What is left is
DirectSound's own data: 0x003B5A39, which takes finished lists off and fills empty ones, is
called by the DPC and by the game's thread, and nothing keeps the two apart.

| | |
|---|---|
| Heard | 2 s of silence, then the music goes on |
| Seen | once, with DPCs made up to 30 ms late on purpose; never in 12 runs with about 2,600 packets and more time between the writes to the sound chip |
| Why so rare | the game's packet comes about 20 ms after the DPC, so the DPC has to hang that long |

Not tried: a lock only for DirectSound, where it raises the IRQL (0x003AB62C, let go at
0x003AB64E) and around its DPC (0x003B45DB). The DPC can wait for the sound chip's thread,
so that thread must never wait for the lock.

### Making it visible

- DPCs up to 30 ms late (a wait in `kernel_drain_dpcs`). After 20 to 40 s in a level the
  picture stands still from it as well; why was not looked into.
- `RECOMP_APU_VOICE_DUMP=116` with `RECOMP_APU_VOICE_DUMP_FILE` records only the music, which
  is what `tools/music.py` looks at.

### Dead ends

- `RECOMP_DISPATCH_GATE=1`, the toolkit's lock for everything at raised IRQL, keeps the two
  apart but changes when every interrupt runs. With nine games on 12 threads 3 of 27 starts
  had a dead controller or crashed in the USB driver at 7FFFFF1E: the emulated USB chip goes
  on while its interrupt still waits.
- `RECOMP_APU_SSL_ADVANCE` is for a stream that hangs on an empty list. Ours does not: this
  DirectSound fills the list the voice waits on.
- `RECOMP_APU_TRACE` writes so much that it causes faults of its own.

## A dead controller after the start

Seen once, with nine games on 12 threads and without the gate above. Not seen again in 18
starts under the same load.
