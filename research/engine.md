# The engine (Persona Q)

The parts of the game that every scene uses. Marks and terms are explained in the [index](README.md). Persona Q2's
addresses are in [persona-q2.md](persona-q2.md).

## 1. One update

The main loop's function at `0x00101354` runs these in order, once an update:

| Step | Function | What it does |
|---|---|---|
| 1 | `0x00102DC4` | Steps up to 32 loads of sound files (`0x005DF2B0`), then runs the sound update `0x00104038` (section 8) |
| 2 | `0x001037B8`, `0x00103DFC`, `0x001015CC` | Reads the buttons, then the touch screen (section 6), then lists the touches as new, held or gone (code) |
| 3 | `0x00101424` | Steps each resource being loaded (list at `0x00543E68`, one by `0x00101F80`) |
| 4 | `0x00102A10` | Eases two settings of the screen (section 5) |
| 5 | `0x001022EC` | Counts down the tasks waiting to start (section 2) |
| 6 | `0x00102208` | Runs the tasks (section 2). `drawTask`, near the end of the list, draws (section 3) |
| 7 | `0x0010234C`, `0x001021B4` | Counts down the ended tasks and frees them, then releases their memory (section 2) |
| 8 | `0x00101460` | Sends the picture, runs the frame wait (`0x001025D8`) and signals the file thread (section 7) |
| 9 | `0x0010179C` | Adds one to the update count |

**The frame wait** (`0x001025D8`) sets how long an update takes. It waits for one vblank (the signal at the end of a
refresh), then for more until enough have passed since the last update. Two words of the graphics block `[0x00589250]`
control it: `+0xC64` counts the vblanks since the last update (by the vblank callback `0x00109A1C`), and `+0xC68` holds
the number this count has to reach. The function reads the count before its first wait, so that vblank comes on top. The
game sets `+0xC68` to 1 once at start (`0x00104DC4`), which gives two vblanks an update: 30 updates a second. With 0 it
is one vblank an update.

**The update count** is the word at `+4` of the block `[0x005271C0]`. It starts again at 0 with each sequence (the title
or a loaded game, for example; `0x00234074`), so it does not only go up.

Everything that moves is timed in one of three ways:

- **In updates:** most of the game, also the motions of characters and enemies (section 5, Timer). All of this runs at
  double speed if updates come twice as often.
- **By real time:** movies and sound playback.
- **By vblanks:** `0x005FF934` and `0x005FF938` count them, one for each screen. The frame wait uses these counts
  (`0x00106390`). Nothing that is shown on the screen was found to use them.

## 2. Tasks

The game is made of tasks, each a function called once an update. The game keeps them in lists, whose first entries are
in the block at `0x0058A368`: tasks waiting to start at `+0`, ended ones at `+0xC`, running ones at `+0x18`. The task
whose function is running at the moment is at `+0x2C`.

| Place in a task | Meaning |
|---|---|
| `+0` | Name, up to 23 letters |
| `+0x1C` | Flags. The low four bits are the state (3 while it runs); `0x20` leaves the task out of the updates |
| `+0x28` | How often it has run |
| `+0x2C` | Updates to wait before it starts (halfword) |
| `+0x2E` | Updates to wait after its end before it is freed (halfword) |
| `+0x30` | Its update function |
| `+0x34` | Function called as it is freed, or 0 |
| `+0x38` | Its own block of data |
| `+0x3C` | Next task |
| `+0x4C`, `+0x50` | First and next of the tasks that belong to it |

What the update function gives back decides what follows (`0x001034AC`): 0 keeps the task, -1 ends it, and any other
value becomes its new update function (code).

**A task that has ended is still there for a while.** "Ended" and "freed" are two different moments in these notes:

- A task has **ended** when it moves to the ended list.
- It is **freed** when its count `+0x2E` reaches 0 and it leaves that list. For a count of 2, the smallest, that is at
  the end of the next update, so other tasks first find it gone two updates after it ended. As it leaves, `0x0033D1B8`
  calls the function at `+0x34`. The memory of the task itself goes later, by a fourth list at `+0x24`.

Other tasks wait for one moment or the other:

- `0x0031E1D0` ("is this task there?") looks in the waiting, running and ended lists, so it finds a task until it is
  freed. More than 150 places call it, and many wait for a task to be gone, so the moment a task is freed decides when
  the next thing starts.
- `0x0033C824` looks a task up by its name, and only among the waiting and running ones, so it no longer finds a task
  that has ended.

The end of a story event is a chain of both kinds of wait ([events.md](events.md), section 6).

Tasks that are always there: `drawTaskClear`, `mainDraw`, `effect_epl`, `touch debug`, `applet`, `fadeCalc` (two of
them), `fclBank`, `fontMan`, `CalcMsgMng`, `itfBacklogDraw`, `itfMsgEffect`, `bustup`, `MsgAssist`, `map_main`,
`drawTask`, `sequence observer`. The other documents name the ones each scene adds.

`sequence observer` (`0x0010A7E0`) runs the sequence the game is in: a large part of the game, such as the logos or the
title. A change to another sequence (`0x0033DA1C`) can ask for a delay of 5 or 10 updates, which `sequence observer`
counts down before it starts the new one.

## 3. Drawing

Tasks do not draw directly. They queue their draws for later in the same update. The queues are called layers here, and
an entry in one is a node, with its draw function at `+8` and that function's block at `+0x10`:

1. A task puts nodes on a layer with `0x00338840` (r0 the layer, r1 a node or a list of them).
2. `drawTask` (`0x0010CC10`) runs the draws of all nodes through `0x00118B50` and `0x0012B4F8`. It is the last task but
   one: only `sequence observer` comes after it.
3. `drawTaskClear` empties the layers at the start of the next update.

What matters for an override:

- Nodes come from a pool at `[0x00541A60]` and are all free again an update later.
- **Many draw functions also count.** A menu's draw adds one to a count in its block and places things by it. If it runs
  twice, things move twice as far.
- Some draws start a sound when their count reaches a set value. Every such start goes through `0x0031A6E0` (r0 the
  sound bank, r1 the cue).
- Drawing calls the 3DS system often, so other threads can run in the middle of a draw.

**Short screen effects** are jobs on the same layers. A job is a function with its own data. `0x002CD528` makes one (r0
the size of its data, r1 its function). `0x0011AA48` calls the function on the data each update and drops the job once
the function gives back something other than 0. The twelve functions all keep a count in their data and draw by it. The
last column gives the count's place in the data and the value it runs to:

| Function | Size of data | Effect | Count |
|---|---|---|---|
| `0x00434C74` | 4 | A text box wiping away | `+0` to 5 |
| `0x003B577C` | 4 | A fade out | `+0` to 3 (code) |
| `0x00424B44` | 8 | A system window closing | `+0` to 5 |
| `0x00444B08`, `0x00447C08` | 0x10 | Sprite animations | `+4` to 14 (code) |
| `0x003E67A4`, `0x003CD338` | 0x14 | A help page's window closing; tells `fntMsgWindowSystem` at the end ([events.md](events.md), section 8) | `+0x10` to 3 |
| `0x003CD0EC` | 0x18 | A white flash in battles | `+0x14` to 3 |
| `0x00424ED8` | 0x20 | A choice taken | `+0x14` to 14 |
| `0x00448E50`, `0x00449EF0` | 0x2C | A press on a system window's message; a box's text wiping away | `+0x28` to 5 |
| `0x004395EC` | 0x98 | A press on a message | `+0x94` to 5 |

## 4. The heap

Each block on the heap has a header before it. The header starts with the size of header and block together, and the
word right before the block points to the header (`0x00115F78` reads it). Memory that is given back is filled with
`0xE5` (`0x0033CD58`). Some screens keep their blocks in pools of their own, without these headers: the save list and
the title, for example.

## 5. Timers, eases and fades

**Timer** (stepped by `0x0047CF5C`): time `+0x38`, the time before that `+0x3C`, rate `+0x40`, limits `+0x44` and
`+0x48`, all floats. Each update adds the rate to the time, then a callback (`+0x4C`, its argument `+0x50`) wraps the
time round or stops it at the limit. The byte `+0x58` is set with every new time. The motions of models are timed by
such timers.

**Eases by a count.** These functions give back how far a move is, from 0 to 1. The result depends only on the ratio of
the numbers:

| Function | Arguments | Kinds |
|---|---|---|
| `0x0032BCD0` | r0 count, r1 start, r2 end, r3 kind (whole numbers) | 0 straight, 1 fast then slow (sine), 2 slow then fast (cosine), 3 slow at both ends |
| `0x002F66FC` | s0 count, s1 start, s2 end, r0 kind (floats) | 0 straight, 1 fast then slow (square), 2 slow then fast (square), 3 slow at both ends (cosine). By far the most used: over 680 calls |
| `0x0028D590` | r0 count, r1 start, r2 end, r3 kind (whole numbers) | 0 straight, 1 fast then slow (sine), 2 slow then fast (cosine). Used by the persona windows |

Because only the ratio matters, whole numbers can also give a point half a step further: `2 * count + 1` with start and
end doubled, or `2 * count - 1` when the count goes down.

**Eases between two values:** `0x00323788` (a value, r1 of r0 steps from s0 to s1), `0x002EF174` (the same for an angle,
the shorter way round), `0x002DAE24` (cameras).

**Ease toward a target** (`0x00102A10`, step 4 of an update): a count `+0`, a length `+4`, a target `+0xC`. Each update
moves the value by `(count + 1) / length` of what is left to the target. A second ease of the same form follows at
`+0x10`. The value of the first is read by `0x0033CDB8` and written by `0x0033CDAC`, that of the second is read by
`0x0033CDA0` and written by `0x0033CD94`. Both values are floats in the block `[0x00589268]`: the first is at `+0x194`
and is kept above 0 (0 or less becomes 0.1), the second is at `+0x198` and is kept between 0 and 1. What they do on the
screen is not known.

**Screen fade** (task `fadeCalc`, `0x001106C0`; one task for each screen (code)). Its block:

| Place | Meaning |
|---|---|
| `+4` | State: 1 start going out, 2 going out, 3 held, 4 start coming back, 5 coming back, 0 off |
| `+8` | Look: 1 shades by count / length, 2 is a bar that slides across, 3 is a ring that closes on the middle, 4 and 5 are wipes made of shapes |
| `+0xC`, `+0x10` | Length and count |
| `+0x14` | 1 while the fade is on |

The draw is `0x0012131C`. The functions of looks 1 to 5 are `0x00135928`, `0x001354F8`, `0x00137F44`, `0x00136EF0` and
`0x00134DA0`. Look 4 moves its parts by offsets inside the length, so doubling count and length does not give a point
half a step further there.

**Screen shake** (task `effect_epl`, `0x001092A4`): `0x0010E874` counts the word `[0x005895A0 + 4]` up to the length
`[0x00613EA8]`; a length of 0 means a shake without an end. `0x0010D624` moves the camera by a random step, kept at
`0x005895D4`. `0x001C06C8` can start a shake with its own count (code).

## 6. Buttons and touch

**Buttons** (read by `0x001037B8`). The values of the first pad are at `0x006146A0`: held `+0x28`, newly pressed
`+0x24`, pressed or repeating `+0x2C`, released `+0x30`. A press is new when the button was not held at the last read
(`+0x38`).

**Touch** (read by `0x00103DFC`). The block is at `0x00614AD0`: position `+0` and `+2`, touched now `+0x10`, touched at
the last read `+0x11`. `+0x12` is 1 on the first read of a touch and again each time the touch repeats: first when the
count of reads `+0x14` reaches `+0x18`, then every `+0x1C` reads.

Code that looks at "newly pressed" has to run on the same update as the read. If it does not, the press is lost.

## 7. Loading files

A thread of its own (`0x0010CC80`) loads files. It waits for a signal (`0x00589078`), takes every load one state further
(`0x00115E70`, one load by `0x00123204`), clears the signal, sleeps 30 ms and waits again. `0x001089F0` gives the
signal. It is called from two places:

- once an update, in the frame wait, right after its last vblank (`0x00102648`);
- in the loop at `0x0033AAA4`, where the game stands still until a file is there.

So in the original the thread makes one pass at the start of every update, and a load needs a set number of updates plus
the time for reading the card and unpacking. If the signal comes more often than every 30 ms, it has always come by the
time the thread wakes. The thread then goes by its own sleep instead of the updates, and loads end at any moment.

Much of the game waits for loads before it goes on: the start of a scene, the pictures of a message window, a help page.

## 8. Sound

The sound update (`0x00104038`) steps 256 slots, one for each sound, `0x58` bytes each from `0x005E35B0`:

| Place | Meaning |
|---|---|
| `+0`, `+8`, `+0xC` | In use, and the two words that name the sound |
| `+0x10` | Kind: 2 and 5 are voice lines; 0, 1 and 4 get quieter for them |
| `+0x24`, `+0x28`, `+0x2C` | Fade: state, length, count |
| `+0x30`, `+0x34`, `+0x38` | Dimming of the music: state, length, count |
| `+0x4C` | Set when the start of the sound was put off |

**A voice line waits for the music.** Before a line starts, the music dims (gets quieter) over 10 updates
(`0x0010A03C`). `0x002441C4` puts the line off until that is done, about 12 updates in all. After the line, the music
stays dim for 10 updates and comes back over 10 more. A battle waits for its last line before it ends, so the pace of
the dimming moves the end of the battle.

Playback itself runs on a thread by real time. Sounds start through `0x0031A6E0`, which finds a slot for them
(`0x0033C030`).

## 9. Random numbers

| Generator | Kind | State | Used for |
|---|---|---|---|
| `0x003387E0` | Additive lagged Fibonacci, like BSD's `random()` | `0x005FECE4` | Battle decisions (through `0x0045040C`), some battle cameras and panels (code), the results screen (code), floating cards (through `0x002AB86C`), the encounter gauge's bubbles |
| `0x0032C198` | Shift register of 128 bits | `0x006457FC` unless given another | Effects made of particles, screen shake |
| `0x001A8B64` | SFMT19937, 624 words made at a time (`0x001B7158`) | `0x005FECF4`; the place in it is at `0x00541AA4` | Rolls of battles and labyrinths, such as damage, through `0x002D5014`, `0x002EF850` and `0x003025B0` (code) |

All users of a generator share one sequence of numbers. If one of them takes a number earlier or later than before,
every number after it goes to another use. So two runs with the same buttons only stay the same if every part that takes
numbers does so on the same update as before.

## 10. Places in memory

| What | Persona Q |
|---|---|
| The party's place: floor (byte), unused, x (byte), y (byte); facing at `+0xA` | `0x005B404C` |
| Copies of facing, x and y, as words | `0x005B1810`, `0x005B181C`, `0x005B1820` |
| End of the game's variables | `0x0065B7A8` |
| Unused words after them, up to the end of the page | `0x0065B7A8` to `0x0065BFFF` |

Facing is 0 north, 1 south, 2 east, 3 west. A step north takes one off y. Outside a labyrinth x, y and facing read 255.

The overrides use the last two unused words: `0x0065BFFC` for the 60 FPS option ([sixty-fps.md](sixty-fps.md), section
2) and `0x0065BFF8` for the rate that a step's count is in ([labyrinth.md](labyrinth.md), section 2).
