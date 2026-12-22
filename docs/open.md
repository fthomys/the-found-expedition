# Open problems

What was looked into and is not solved, so that the next attempt starts here and not at
the beginning. A problem that is solved leaves this page.

## The music stops

Now and then the music or a background sound stops, for a moment or until the game starts
the music again, such as with the next level. The game goes on as usual.

### The cause

The game is not at fault. DirectSound protects itself by raising the IRQL, which on one
processor keeps everyone else out ([sound.md](game-notes/sound.md#streams)). The toolkit
runs the game's threads and DPCs side by side, and there the level is only a number. A DPC
selects the music's voice, a game thread selects the voice of a sound effect right after
it, and the settings land on the wrong one:

| What hits voice 116 | What is heard |
|---|---|
| 0x304, the format of a sound effect | the voice is no stream any more: silent until the game starts the music again |
| 0x360 to 0x368, volumes | not listened to: probably a wrong volume until the game sets it again |
| its own segment list goes to another voice | mostly nothing, as the right one follows |

| Seen in `a100` | As it is | `RECOMP_DISPATCH_GATE=1` |
|---|---|---|
| commands for the wrong voice, ordinary runs | 41 of 2.1 million | 0 of 0.9 million |
| runs in which the music stopped, DPCs made late on purpose | 2 of 3, for 26 and 28 s | 0 of 3 |

Both stops began in the moment 0x304 reached voice 116. With late DPCs a packet was also
entered twice once, by the DPC and the game's thread at the same time (0x003B5A39): 2 s of
silence.

### Next

1. The smallest repair, not tried: the sound chip keeps the selected voice for each thread
   instead of one for all, in `mcpx_apu_vp_write` of the toolkit's `apu_vp.c`. Commands that
   wait in its queue need their voice with them. It takes the cause in the first table away
   and changes no timing. It does not help against the packet that is entered twice.
   Five more selections there are shared by all threads in the same way, read in the code and
   not seen to fail: the list and the voice before a new one (`NV_PAPU_FEAV`), the page of the
   segment lists (`ssl_base_page`), the entries of the input and output buffers
   (`inbuf_sge_handle`, `outbuf_sge_handle`) and the HRTF entry (`hrtf.current_entry`).
2. If that is not enough: a lock only for DirectSound, where it raises the IRQL
   (0x003AB62C) and around its DPC (0x003B45DB). Not tried. The DPC can wait for the sound
   chip's thread, so that thread must never wait for the lock.
3. `RECOMP_DISPATCH_GATE=1` only as the last way, see below.

### The gate, and why it is not on

The toolkit's lock for everything at raised IRQL cures the music, but it changes when every
interrupt runs. On a busy computer that broke other things:

| Fault | Why | State |
|---|---|---|
| the picture stands still for good | the GPU's interrupt waits for the thread with the lock, and the toolkit drops it after 100 ms | waiting 5 s cured it: 2 of 3 runs hung before, 0 of 3 after |
| a dead controller, or a crash in the USB driver at 7FFFFF1E | the emulated USB chip goes on while its interrupt still waits | half cured, 3 of 27 starts still failed; the last change was never tested |

These faults show only with more to do than processors: nine games on 12 threads. With four
at once everything looked fine, so a quiet test proves nothing here. A dead controller was
seen once without the gate too.

### Making it visible

- A copy of `apu_vp.c` that remembers the voice each thread selected, compares it with the one
  that counts and prints the difference found the fault in each of four runs of two
  minutes.
- To stop the music within a minute: DPCs up to 30 ms late (`kernel_drain_dpcs`) and 10 ms
  of waiting after command 0x190. The waiting alone did nothing.
- `RECOMP_APU_VOICE_DUMP=116` with `RECOMP_APU_VOICE_DUMP_FILE` records only the music. When
  nothing new comes, or one value over and over, the music has stopped.

### Dead ends

- `RECOMP_APU_SSL_ADVANCE` is for a stream that hangs on an empty list. Ours does not: this
  DirectSound fills the list the voice waits on.
- Stretching the time at raised IRQL shows nothing, as the toolkit holds new interrupts back
  meanwhile.
- `RECOMP_APU_TRACE` writes so much that it causes faults of its own.
- `a04` crashes when a test jumps there out of the scene `a02b` on a busy computer, with and
  without the gate. It has nothing to do with the sound.
