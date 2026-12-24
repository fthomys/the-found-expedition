# Harry

His fields are in [objects.md](objects.md#harry).

## States

What he does is one of 147 states, in a table at 0x00450A80. The ones looked at:

| State | Every frame | What |
|---|---|---|
| 0x08 `walkrun` | 0x0009DA20 | walking and running; 0x0009AA10 does the work |
| 0x0C `quickturn` | | never used, its function is empty |
| 0x24 `idleturn` | 0x0009C900 | turns on the spot before he starts walking |
| 0x53 `grab` | 0x000A1B90 | takes a treasure, which counts after half a second |

He does not turn at once, because two values follow the stick with a delay: the direction
with 12 a second (0x00084710) and the velocity with 4 a second. From full speed he slides on
for about a quarter of a second. `_quickTurnScale` is read from his values but used nowhere.

`KillHarry` is empty in the released game; `SetHarryCurHealth(0)` does it. Dying
takes about nine seconds, then Harry stands at the last safe place with full
health. The game has no camera in that time, so a `LoadLevel` then ends in a
null pointer. Health goes along from level to level.

## Moves he learns

| Move | Actions | State | Asked at |
|---|---|---|---|
| dash | `HEROIC_SHIFT`; he runs over glowing coals with it | 0x08 `walkrun` | 0x0008A282, 0x00087E94 |
| dive | `JUMP` during the dash | 0x1C `superjumpout` | 0x0008AF86 |
| rising strike | `STRIKE`, then `JUMP` at once | 0x2F `strikerisingkick` | 0x000A8351 |
| smash | `STRIKE` during a double jump | 0x5A `dubjumpstrike` | 0x000A78A1 |
| breakdance | `CROUCH` with `HEROIC_SHIFT`; `STRIKE` at once goes on with it | 0x29 `strikespinintro` | 0x0008A299 |
| super shot | the sling's band pulled all the way | 0x11 `slingsuper` | 0x000995E8 |

The shop sells smash, breakdance and super shot (0x000D7430). `HEROIC_SHIFT` does nothing while he has neither dash nor
breakdance. `HarryAddHeroic(r)`, `HarryRemoveHeroic(r)` and `HarryHasHeroic(r)` take the hash of a move. The fields are in
[objects.md](objects.md#harry), at the same places on all four discs.

## His things

They are named in `InventoryItemNames` of the data set `ui`: `canteen`, `emptyhands`,
`gasmask`, `grenade`, `none`, `pickaxe`, `raft`, `shield`, `sling`, `tnt` and `torch`.

| Script function | What |
|---|---|
| `HarryAddInventoryItem(r)` | gives him a thing, named by the hash of its name; 1 when it worked |
| `HarryIsInInventory(r)` | 1 when he has it |
| `HarryQueueInventoryItem(s)` | puts it into his hand, named by its name |
| `SetTorchGlowRadius(f)` | how far the torch lights |

What the right stick does with each is in [controls.md](controls.md#the-sticks). It moves his empty hands. With them he takes a treasure he reaches (0x0008F510)
while he stands or walks.

## The torch

`HarryQueueInventoryItem` with `emptyhands` puts the torch away, with `torch` takes it out
again. `a55` (Jungle Trail) has the scorpions, the bats, and a web that the torch burns
(`BWebTorchSensor01`).

A dark cave is dark because the game leaves out what the torch does not reach. With the
torch burning in `c09` (Crystal Cavern) a frame has 37 more draws: the pieces of cave around
Harry, drawn again with a vertex program that is used for nothing else. Its light is a 3D
texture of 16x16x16 in L8 on texture stage 3 (format word 0x44410039, stage program
0x00010001), whose coordinates the program makes from the world position:
`oT3 = (p * c10.w - c10.xyz) * 0.5 + 0.5`. c10 was (3.14, -5.65, -1.17, 0.0333), so the
texture covers 30 units each way around the torch.
