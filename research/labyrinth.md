# Labyrinths (Persona Q)

Marks and terms are explained in the [index](README.md). The overrides are in [`walk.c`](../overrides/persona-q/walk.c),
[`objects.c`](../overrides/persona-q/objects.c), [`ui.c`](../overrides/persona-q/ui.c) and
[`effects.c`](../overrides/persona-q/effects.c).

Tasks a labyrinth adds: `dungeon main`, `player model proc`, `dungeon DLblank`, `dungeon filter`,
`dungeon support voice`, `DgDrawCalc`, `ItemPoint Draw`, `Abtn_calc_proc`, `DgMemoProc`, `DgItfProc`,
`fldSkillIconProc`, `dg_enemy_appear`.

## 1. The walker

The walker is the part of the game that moves the party through a labyrinth. Its block is `[0x004FF928]`; the first word
of the block of `dungeon main` points to it too. Two bytes in the walker's block decide what it does:

- **State**, the byte `+2`: what the walker is busy with. `0x001A69C8` runs states 0 to 9 and `0x26` and hands all
  others to `0x001D78B4`, which runs `0xD` to `0x58`. State 6 waits for a button, `0x14` is the wait after a step,
  `0x2B` is going through a door.
- **Mode**, the byte `+4`: which movement runs. The table at `0x004FF7D0` has 8 bytes for each mode: a start function
  and an update function. `0x00305188` sets the mode, `0x0044BEC8` runs it.

| Mode | Update | What it is |
|---|---|---|
| 1 | `0x001B2188` | A step |
| 2 | `0x001AA148` | A turn |
| 5 | `0x001B14C4` | (not known) |
| 7 | `0x001B180C` | Through a door or down stairs |
| 0x14 | `0x001B9D74` | Waits for a story event to end |

The table ends with mode `0x23`. What the modes missing here do is not known.

Other values in the walker's block:

| Place | Meaning |
|---|---|
| `+0x32C`, `+0x330`, `+0x334` | Facing angle in whole degrees: now, from, to |
| `+0x3B0` | Heading of a step: its direction as seen by the party (0 forward, 1 back, 2 left, 3 right) |
| `+0x3BC` | State of a turn |
| `+0x3C0` | Count of the step or turn |
| `+0x3C8`, `+0x3E0` | Position now and at the end of the step, three floats each |
| `+0x1C3A` | 1 for the short step (section 2) |

## 2. A step

`0x001BA7F0` moves the party. A step takes 16 updates, or 6 for the short step, and covers one tile of 600 units. Each
update moves the party by `600 / (updates - 0.5)`, so the last update goes past the target by half of that, and the
position is then set to the target exactly. The direction comes from a table of signed bytes at `0x004FF96C`: 18 for
each facing, and within these 3 for each heading.

After the step, state `0x14` waits 2 updates before the next button counts.

**Three places act when the count (`+0x3C0`) has an exact value:**

| Address | Value | What happens |
|---|---|---|
| `0x001B2738` | 1 | The labyrinth's objects are told that the party moves |
| `0x001D8770` | 1 | The sound of the step starts |
| `0x001D8914`, in the same function | The byte at `0x004FF5D8`: 5, or 1 in the short step | The party is hurt on a damage floor |

The byte at `0x004FF5D8` is set as a step starts (by `0x003051E0`). The type of a tile comes from `0x003055C8` (2 is a
damage floor). `0x002480E4` does the damage.

Because of these three places, the count must not keep the same value for two updates at 60. When it did, FOEs moved
twice for each step. Instead, the overrides halve the distance of each update and let the count run to twice the number
of updates. The byte at `0x004FF5D8` is doubled with it. The word at `0x0065BFF8` says which rate the count is in. It is
needed when 60 FPS is switched on or off, or a saved state is loaded, in the middle of a step.

## 3. A turn

`0x00303128` eases the facing angle over 9 updates in whole degrees, and one more update ends the turn. The byte
`+0x338` of the walker's block counts the turns to make: 1, or 2 for a U-turn. The second half of a U-turn takes only 8
updates, because the update between the halves has already taken the count to 1 (code).

## 4. Doors and stairs

Doors and stairs both use the walker's mode 7 and the task `player model proc` (`0x001B7B8C`), which plays the motions
of the party's members. The state of this task is the first halfword of its block; 4 is the normal one. Items 1 and 2
run at the same time, and item 3 follows item 1:

1. The update function of mode 7, `0x001B180C`, counts `+0x10` of the walker. It stops at 12 less than the length of the
   door's or stairs' motion, which was a count of 48 in the ones measured.
2. `player model proc` goes to state 5. It counts `+8` of its block to 31, then walks the party 10 units an update along
   its facing (signed bytes at `0x00500E68`).
3. Mode 7 fades the screen out. Once it is dark, `0x00363564` puts `player model proc` in state 6. States 7 and 3
   follow, then 4 again.

Mode 7 ends when the screen has faded back in, about 12 updates later (seen). Until then the walker stays in state
`0x2B` and buttons do not count.

The members' motions are timers that add a set rate each update ([engine.md](engine.md), section 5).

## 5. FOEs and other moving objects

`0x00223A90` updates them once an update. Its block (in r0) has the number of objects at `+4` and a pointer to the first
one at `+0xD0`. Each object is `0x144` bytes long.

| Place in an object | Meaning |
|---|---|
| `+0x18` | Flags: 1 in use (tested by `0x0032B744`), `0x10` moving |
| `+0x39` | A count to 40 (signed byte) |
| `+0x40` | Count of the move |

A move (`0x0024B168`) turns the object over the first 4 counts and slides it one tile over the next ones. At a count of
exactly 4, unless flag `0x20` is set, it starts the motion that goes with the slide. If the count is 4 for two updates,
the motion starts twice.

## 6. Prompt, gauge, hints and floor name

**"A Check!" prompt** (`Abtn_calc_proc`, `0x001C5C7C`), the prompt to press A. Its block is at `+0x1C` of the walker:
state `+0` (2 popping in, 1 up, 3 going away, 0 off), count `+4`, size `+8`. The byte `+3` is set when A was pressed.
The prompt then grows as it goes away, and its draw (`0x002464F4`) lights it up at a count of 3 by another way of mixing
colours (`0x0033CCB4`).

**Encounter gauge** (`dg_enemy_appear`, `0x00206A1C`), the orb at the bottom right of the top screen that shows the
danger level. State `+0` is 0 off, 1 opening, 3 up, 2 and 4 changing level, 5 closing. `0x0036CBD4` compares the danger
level with the one shown, `0x0036CC6C` steps the animation. The gauge's bubbles take a random number at the end of each
cycle, so the update they are stepped on decides what every later number is used for ([engine.md](engine.md), section
9). In states 2 to 4 the gauge's draw (`0x003BF870`) also blinks a marker, on and off every 16 updates.

**Button hints** (`DgItfProc`, `0x0044D1F4`): `+0x14` counts updates without a button, which brings the hints up. Their
panel (`0x0036D5A8`) slides from x -110 toward -5 by a count to 5, then sits at 0.

**Name of the floor** (task `shdDungeonTitleCall`): its draw (`0x003FB764`) counts. The name fades and slides in up to a
count of 15, stays until `0x40` and is gone at `0x50`. At `0x40` it waits until bit 2 of its flags is set (code).

## 7. Floating cards and sparks

The labyrinth's floating cards and the sparks around objects are short moves in lists. A list has slots of `0x44` bytes,
one for each move: count `+0x2C`, duration `+0x30`, delay `+0x34`, all in updates. `0x002AB7E0` starts a move in a free
slot, and `0x003FB610` steps a list once an update through `0x00430310`. `0x0039F340` starts new moves at set times:
every 12 updates, 6 updates after those, every 20 and every 40. `0x002AB86C` takes the random numbers for them.

A move keeps the duration it was started with. If the rate changes while a move is in flight, its count, duration and
delay have to be converted too.

## 8. Coming in and going out

- `dungeon create` (`0x0044E540`) waits 6 updates before a labyrinth is made.
- `dungeon parts free proc` (`0x002360F8`) releases one part of the labyrinth an update as an event starts. The event's
  scene opens when all parts are released.
- `dungeon_exit`, then `fclFestival` and `gsManager`, run as the party leaves for the town.
- `gsManager` (`0x0021AAE4`) changes scenes. It is there from the start of a battle or event to its end and while a
  place loads, never while the party walks.

## Not known

- What walker mode 5 does, and the modes missing from the table in section 1.
- Whether locked doors, one-way doors and shortcuts work in the same way: only one door and one staircase were measured.
- What uses the states of `player model proc` other than 3 to 7.
