# Explorers

People in cages whom Harry sets free, one in each of 16 levels; the first is in `a03`
(Crash Site). `tools/level_info.py --with EIExplorer` lists them, together with three test
rooms. Their fields are in [objects.md](objects.md#beasts), the addresses of Europe and USA in
[addresses.md](addresses.md#explorers).

## States

An explorer is a beast, and a beast is a machine of states. The data set `explorer` of
`quickdat.arc` holds his:

| State | Goes on to | When |
|---|---|---|
| `caged` | `caged out to offer` | his cage breaks, or he was free before |
| `caged out to offer` | `offer` | the animation is over |
| `offer` | `goodbye` | Harry has the idol |
| `offer` | `offer hit`, then back | something hits him |
| `goodbye` | `do i have a spline?*` | the animation is over |
| `do i have a spline?*` | `jump to face spline`, else `just jump` | there is a line for him to run along |
| `jump to face spline` | `run on spline intro`, `run on spline` | the animation is over |
| `run on spline` | `jump at end` | the line ends |
| `jump at end`, `just jump` | `fall` | the animation is over |
| `fall` | `dead` | after one second |

## Leaving

With `goodbye` (0x00068B90) the game takes Harry's controls and shows the farewell in the wide
picture of `CameraStartWideScreen`. 0x00069A70 gives both back when `dead` begins, or at the
end of `run on spline` if the level says so (+0x6F0). Until then the player can do nothing.

A beast that nobody sees costs no time: 0x00024BD0, which does its frame, first asks the
virtual method +0x19C. The one of the explorer (0x00069700) says no when he was not drawn in
the last frame and is 100 units or more from the camera. The time in his state stands still
then, and in `fall` that means for good: the camera does not follow him.

`fall` takes along the speed he has when it begins, which 0x00011670 works out as the way he
made in the frame before, divided by the [frame time](frame-time.md) of this one. With even
frames that is about 61 units a second, and in `a03` the second is over just before he is 100
units away. A frame time only 4 % shorter than the one before makes him too fast for that.
