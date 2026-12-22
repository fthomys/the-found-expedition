# Open problems

What was looked into and is not solved, so that the next attempt starts here and not at
the beginning. A problem that is solved leaves this page.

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
