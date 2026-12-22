# Textures

A texture, in `textures.arc` and copied into the datasets, is `TXFL`, its
name ended by a zero byte, then 20 bytes:

| After the name | Content |
|---|---|
| 0 | u8 format: 0x8E DXT1, 0x90 DXT3, 0x8D 8-bit palette, 0x8C 32 bits |
| 1 | u8 bits per pixel |
| 2, 4 | u16 width, u16 height |
| 6 | 4 bytes, `02 20 00 01` with a palette |
| 10 | u32 flags: 0x10 compressed, 0x20 with mipmaps |
| 14 | u16 levels with the mipmaps |
| 16 | u32, 0 |

The pixels follow, then the mipmaps, and a palette texture's 256 colours of 4
bytes after them: red, green, blue, alpha. In memory, where the game draws from, red
and blue have changed places. That accounts for every byte of all 1700 entries on the US
disc: 926 DXT1, 746 palette, 18 DXT3 and 10 of 32 bits, none wider or higher
than 512. The rows go from the bottom of the picture to the top, palette and
32-bit pixels swizzled as the GPU reads them, and the game copies them to
memory unchanged: the hash of a first level in memory finds 127 of the textures
of the menus and `a05` by name. 28 entries have the same first level as another.
Between the discs, 1697 of the 1700 names are on all four; the three legal screens carry the
language in theirs. Europe and USA have them the same to the byte, and so have Germany and
France, which differ from the others in two: the font `font_pitfall_harry_s24_p0` and
`water 01`.

736 textures have pixels with an alpha below 16. In 256 of them black or white is the commonest
colour there; in the others the picture goes on under the transparency, and the game shows it
where one ground goes over into another, such as `b_jj_grass` in `a03`.

## Button pictures

The hints show shaders with a texture of the same name each, 32x32 with a
palette. 80 are on every disc:

| Set | Names after the prefix |
|---|---|
| `button_xbx_` (shown) | `a`, `b`, `x`, `y`, `black`, `white`, `l`, `r` (the triggers), `start`, `dpad_` with `up`, `down`, `left`, `right`, and `analog_left_` and `analog_right_` with `none`, `up`, `down`, `left`, `right`, `updown`, `leftright` |
| `button_ps2_` | `x` (the cross), `circle`, `square`, `triangle`, `l1`, `r1`, `l2`, `r2`, `start`, and the same `dpad_` and `analog_` |
| `button_ngc_` | `a`, `b`, `x`, `y`, `z`, `l`, `r`, `start`, and the same `dpad_` and `analog_` |

All are drawn alike: a dark body whose streaks are in its transparency, a dark
line around it with a light rim inside, letters 13 rows high from row 9, two
pixels of 220 thick with a softer pixel of about 180 to the right and above and
a dim edge of about 55.
