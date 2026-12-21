# Frame time

The game aims at 60 frames a second, 50 on the European discs, and scales its movement by
the time a frame took: 746 instructions read it from 0x00462190. The end of each frame
(0x00277300) works it out, in this order:

1. It measures with a timer that runs on `KeTickCount`, so in whole milliseconds, and keeps
   the result at esp+0xC and in edi.
2. It passes it to 0x00277190, which counts the pictures of the screen in the frame.
3. It limits it by the shortest frame time at 0x004751E0. Shorter ones count as this, longer
   ones as 15 times this at most.
4. It takes the mean of the last three, and writes 1 / time + 0.5 to 0x00462194.

Above 50 or 60 frames a second the game runs too fast unless the shortest
frame time is lowered. Set to each frame's own time, measured to the nanosecond,
its clock, Harry's running and his jump keep their speed; checked up to 130
frames a second, the most a run without a window reached. Whole milliseconds are
too coarse for that: a frame of 4.2 ms measures 4 or 5, and one shorter than a
millisecond often 0. Whether Havok takes the same time or steps on its own is not known.
