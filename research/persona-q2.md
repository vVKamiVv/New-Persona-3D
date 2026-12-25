# Persona Q2

Marks and terms are explained in the [index](README.md). The overrides are in
[`overrides/persona-q2/`](../overrides/persona-q2).

## 1. The same engine, compiled again

- Persona Q2 is built from Persona Q's source with changes, but with other compiler settings. It has fewer and larger
  functions than Persona Q (16,777 in ARM code against 20,106), as small ones are copied into their callers. Registers
  and some places in blocks differ.
- Only 14 % of Persona Q's instructions are in functions that are the same in both games once addresses are left out.
- Of the 251 task names that Persona Q gives to a task with a function, 203 exist in Persona Q2.
- So the design carries over, but no address does.

What [engine.md](engine.md) says about the update, tasks, drawing, eases, fades and the file thread holds for Persona Q2
too, with these addresses:

| Part | Persona Q | Persona Q2 |
|---|---|---|
| Frame wait | `0x001025D8`, `+0xC64` and `+0xC68` of `[0x00589250]` | `0x00103450`, `+0xC5C` and `+0xC60` of `[0x005D35F0]` |
| Task lists | `0x0058A368`, run by `0x00102208` | `0x005D4660`, run by `0x00102160` |
| Ended tasks | `0x0010234C`, freed by `0x0033D1B8`, their memory by `0x001021B4` | Inside `0x00102160`, freed by `0x0012F8D0`, their memory by `0x00102F24` |
| Update count | `[0x005271C0] + 4`, by `0x0010179C` | `[0x00572444] + 4`, by `0x00102AC4` |
| Queue a draw | `0x00338840` | `0x0016E8A8` |
| `drawTask` | `0x0010CC10` | `0x0010E444` |
| File thread's signal | `0x001089F0` | `0x00105E58` |
| Timer | `0x0047CF5C` | `0x004A0D34` |
| Ease toward a target | `0x00102A10` | `0x001035FC` |
| Ease of an angle | `0x002EF174` | `0x00341A00` |
| Ease of a value | `0x00323788` | `0x00164CFC` |
| Message windows | `0x005FDC74` | `0x006853F4` |
| States of the walker (section 3) | `0x001D78B4`, 0x4C of them | `0x00276A00`, 0x5C of them |
| Moving objects such as FOEs | `0x00223A90`, asks whether one is in use by `0x0032B744` | `0x002CD2BC`, asks by `0x0014C814` |
| End of the variables | `0x0065B7A8` | `0x007164DC` (the page ends at `0x00717000`) |

One update of Persona Q2 (from `0x00101944`) runs, in this order:

1. sound and files (`0x00102368`), buttons and touch (`0x00102E08`);
2. the list of touches, each new, held or gone (`0x001024E8`), then the resources being loaded (`0x00101994`) (code);
3. a set of objects in seven lists, each with a function that is called once an update until the object is removed
   (`0x00102C40`) (code);
4. the current sequence ([engine.md](engine.md), section 2), which is started, updated or ended (`0x001017E4`) (code);
5. the ease of two settings of the screen, then the tasks (`0x00102160`);
6. two more functions of the current sequence (called by `0x00101BC0` and `0x00102318`) (code);
7. the frame wait and the update count (`0x00102AC4`).

Without overrides, the game also runs with one update per refresh (`ZAKURO_DOUBLE_VBLANK=1`,
[sixty-fps.md](sixty-fps.md), section 6), at double speed, in all recorded scenes (seen).

The party's place is a block like Persona Q's ([engine.md](engine.md), section 10), but on the heap: `0x0837B79C` (seen
once, may move). Copies are at fixed addresses: facing `0x005F710C` (a byte), x `0x005F7118` and y `0x005F711C` (words).

## 2. What was replaced

This table compares the parts of the two games. An empty cell means that none were found.

| Part | Shared with Persona Q | Persona Q2's own |
|---|---|---|
| Labyrinth | The walker, with more states | `dg_objective`, `dg_scr_check`, `dg env se proc`, effects of FOEs, the film filter over the labyrinth (picture `filmFilter2`) (code) |
| Story events | `evtMain`, `evtField`, `evtScene`, `evtKeyWindow`, `evtLock`, `evtCaptureFilter`, `evtCmd`, message windows, movies | |
| Battle | Panels, the script camera, damage | The command menu, `BTL_ANIM_CAMERA`, `BtlGaugeUI`, `BtlFinishUI`, `BtlCheckUI`, `PersonaCutIn` |
| Swirl | | `encount fade proc` |
| Results | The shared eases | `ResultProcess`, `ResultGaugeProcess`, `ResultItemProcess`, `ResultLvUpProcess` |
| Help pages | | `TutorialMenu`, `TutorialScript` |
| Town | Shops, combining, festival | The party screens (`fclTeamEditMgr`, `fcl_party`) |
| Labyrinth's menu | Some `cmp_` tasks | `CMP_DRAW_...`, `cmpSystemMain` |

The names come from the games' task lists. Of the parts in this table, only walking has been looked into closely.

## 3. The walker

The walker is the part of the game that moves the party through a labyrinth ([labyrinth.md](labyrinth.md), section 1).
Its block is `[0x00567278]`. While the byte `+1` is 2, the walker moves itself once an update by the mode at `+4`; 1
means it waits for the player.

| Mode | Function | What it is |
|---|---|---|
| 1 | `0x0045ACFC` | A step: 16 updates, 6 for the short one, 3 for the shortest. Position `+0xAB0`, from `+0xABC` to `+0xAC8`; the last update moves half as far |
| 2 | `0x00458E80` | A turn: 9 updates in whole degrees. Angle `+0xA10`, from `+0xA14` to `+0xA18` |

`+0xAA4` says which part of the move the walker is in, `+0xAA8` is the count. The flag `0x10000000` of `+0x3E4`, set by
`0x00293244`, tells the camera that the party moved.

A U-turn is two turns in one. The update between them moves nothing, and the one after it moves two steps (code). No
combination of buttons that was tried starts a U-turn, so scripts probably do (not known).

**Looking around** with B and the Circle Pad (`0x002AE324`) moves the look, two floats at `+0x9D0`, toward the pad by at
most a set amount each update. The camera (`0x0025F314`) reads them.

## 4. What `DgDrawCalc` moves

`DgDrawCalc` (`0x002662F0`, its work is `0x0027DDC0`) moves the camera and the labyrinth, and draws them:

- **The camera** (`0x00238C14`).
- **Parts of the map**: `0x30` bytes each; the list is in the walker's block, `+0x22114` (parts at `+4`, how many at
  `+8`). Each counts the frame of its motion at `+0x2C`. `0x002F1140` fades the parts in and out over 18 updates and
  starts the motion that is queued after a part's last one (code).
- **FOEs and the like** (`0x002CD2BC`): `0x17C` bytes each from `[+0x7C]`, flags `+0x18`, a count `+0x41`, the count of
  the move `+0x48`, the motion `+0x150`. They move as in Persona Q ([labyrinth.md](labyrinth.md), section 5): a turn
  over 4 counts, then a slide. The motion that goes with the slide starts at a count of exactly 4.
- **Models**: the timer of a motion only runs while its model is drawn. A model that comes into view an update sooner
  keeps a lead of one frame from then on.

## 5. Walking at 60

The overrides for Persona Q2 work in another way than those for Persona Q ([sixty-fps.md](sixty-fps.md)). While the
party walks, one extra update runs after each 30 Hz update:

- The 30 Hz updates stay two refreshes apart and do all they do at 30. Game logic, random numbers, files and buttons
  keep their timing.
- An extra update runs no game logic. The walker is put half a step on, only the tasks `DgDrawCalc` and `drawTask` run,
  and the draws queued by the last update run again. The motions' timers and the look (section 3) go half a step on too.
- At the end of the extra update, everything it moved is put back.

So the game itself draws the pictures in between; they are not blended from two others. The game's logic still updates
30 times a second here.

Extra updates run only while nothing else is going on: every task is one of 31 known ones, the walker waits, steps or
turns, no message window is open, and no short screen effect ([engine.md](engine.md), section 3) runs. In any other
scene the game stays at 30.

The overrides keep what they have to remember in the unused words `0x00716500` to `0x00716FFB`, so a saved state holds
it too. The word `0x00716FFC` is the 60 FPS option.

Traps:

- A short screen effect clears its own function when it ends. If its draw runs again on an extra update, the game calls
  address 0 and stops.
- An override that lets some FOEs sit out an extra update must pick them before it holds their counts. When they were
  picked again later in the same update, one FOE got stuck.
- The fade of the map's parts runs in the middle of `DgDrawCalc`. None of the recorded play sessions shows this fade; it
  was found by reading the code.

## Not known

- Everything but walking. For doors, stairs, bumps, message windows, story events, menus and battles, only the tasks
  were compared with Persona Q's. All of these run at 30.
