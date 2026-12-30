# True 60 FPS

How the overrides make Persona Q update 60 times a second at its normal speed, and which mistakes to avoid when adding
an override. Marks and terms are explained in the [index](README.md). The overrides are in
[`overrides/persona-q/`](../overrides/persona-q). Walking in Persona Q2 works in another way:
[persona-q2.md](persona-q2.md), section 5.

## 1. The idea

The game makes 30 updates a second and counts most of its time in updates. The overrides let it update on every refresh,
which alone would double its speed, and then pace each system so that it takes as long as before. No picture is blended
from two others.

- Every second update is one the original has too, called a **30 Hz update** here. The ones between are **extra
  updates**. `pace_extra()` in [`pace.h`](../overrides/persona-q/pace.h) tells them apart by the update count: odd is
  extra.
- A system does its real work on the 30 Hz updates. On an extra update it sits out (its function does not run) or moves
  half a step.
- So decisions, random numbers and waits happen when they do in the original, and movement is drawn at 60.

## 2. The option

Zakuro's enhancement "60 FPS" writes 1 to `0x0065BFFC`, a word the game never uses.
[`frame.c`](../overrides/persona-q/frame.c) reads it at the end of each update and sets the number that the frame wait's
count has to reach ([engine.md](engine.md), section 1): 0 for 60 updates a second, 1 for 30. The option can be switched
while the game runs. A build without the overrides ignores it.

Some counts and durations are kept in updates of the current rate. They need care when the rate changes while something
moves:

- The count of a step ([labyrinth.md](labyrinth.md), section 2) is converted once, and a word says which rate it is in.
- Floating cards in flight ([labyrinth.md](labyrinth.md), section 7) are converted when their list is next used.
- If a state saved at one rate is loaded at the other in a new run, cards and fades that were in flight finish at the
  wrong speed, once.

## 3. What still runs at 30

`frame.c` holds the game at 30 updates a second where a system is not paced yet. It never does so in a battle, its swirl
or its results screen. Elsewhere it holds the game:

- while the party leaves a labyrinth (`dungeon_exit`);
- while a scene changes (`gsManager`), except in a story event;
- while the tasks of the town and of the labyrinth just left are both there, except in a story event;
- while `player model proc` is in a state other than 4 or the walker is in state `0x2B`, unless the party is going
  through a door or down stairs (walker mode 7, [labyrinth.md](labyrinth.md), section 4);
- while tasks named `BTL_...` or `btl...` are there without a battle's main task (code).

For testing, the environment variable `PQ_HOLD=1` holds battles at 30 too, and `PQ_HOLD=0` holds nothing.

## 4. Ways to pace a system

| How the game times it | What to do | Example |
|---|---|---|
| It only counts, loads or decides | Sit out the extra updates | Scripts, the battle's state machine |
| It counts, then queues its draw | On an extra update, jump to the place in the function where it queues the draw | Portraits, the command menu |
| It moves or draws and counts in one place | Take one off the count first, so its own +1 changes nothing | The encounter gauge's blinking marker, moving objects |
| It eases by a count | Give the ease half a count more, or less if the count goes down: `count + 0.5`, or `2 * count + 1` with start and end doubled where it takes whole numbers | `BTL_SCRIPT_CAMERA`, menus |
| It moves a fixed amount each update | Half the amount, twice the updates | A step |
| It is given a duration at the start | Double the duration and the delay | Floating cards |
| It adds a rate | Half the rate | Timers |
| It moves a part of what is left to the target | `1 - sqrt(1 - part)`, so that two such moves make one of the original's | The ease toward a target |
| Its counting cannot be split from the rest | On an extra update, save its state, let all of it run, and put the state back at the next update | Message windows |

If the function that sits out is a task's update function, it must give back 0. Anything else ends the task or changes
its update function ([engine.md](engine.md), section 2).

## 5. Traps

**Exact values.** If an override holds a count on the extra updates, two updates see each value. Code that acts when a
count is *exactly* 4 then acts twice. Before holding a count, list everything that reads it.

**Code after a call into the game may never run.** The host is the program that runs the recompiled code: Zakuro. It can
take over in the middle of a call, for a thread switch, for example. The game then goes on in its own code, not in the
override. Do everything before the call, or have the game's function return into the game's own code. During rendering
the host takes over on nearly every update.

**An override can be entered twice for one call**, when the host takes over right before the original's first
instruction. Whatever the override changes must be safe to do twice, or marked as done for this update.

**A task that asks and a task that answers must sit out together.** Otherwise a question asked on an extra update is
answered before anything was drawn.

**Many waits end when a task is freed.** The countdown from a task's end to that moment must therefore keep its pace too
([engine.md](engine.md), section 2).

**A read and its reader belong on the same update.** Where screens take buttons on 30 Hz updates only, the buttons and
the touch screen must be read on those only, or a press is lost.

**A draw that runs twice may also start a sound twice**, or make a closing effect twice. Pictures do not show that.
Compare the sounds that were started and the short screen effects ([engine.md](engine.md), section 3) that were made.

**The update count starts again at 0** with each sequence. Do not use 0 for "none", and do not use the count to find the
oldest of several entries.

**A saved state can be made at any moment.** It has to hold everything the overrides remember, or the overrides must be
safe without it.

**Loads end by time, not by update.** Even with the file thread in step with the 30 Hz updates, about one load in four
ends one 30 Hz update off at 60 (seen). The emulated processor has twice the updates to do and less time left for
unpacking.

## 6. Finding what runs too fast

[`tools/pace_diff.py`](../tools/pace_diff.py) runs a saved state at 30 and at 60 with the same buttons and compares
memory. A value is counted in updates if what it is at 60 at the time t is what it is at 30 at the time 2t. `--watch`
then finds the code that writes such a value. It separates the values that are worked out from their own last value
(counts and timers) from those worked out from other values. Only the first kind needs a patch.

- Make the first press at refresh 0 of the run. The comparison assumes that everything begins with the run.
- In one step in a labyrinth, about 750 values ran at the wrong speed. Of these, 144 in 45 functions were counts and
  timers.
- In a battle, compare only up to the first difference in random numbers. After that they are two different battles.

Zakuro's test runner, the example program `boot`, runs a game without a window. Environment variables tell it what to
do. A frame is one refresh here. The ones used most:

| Variable | What it does |
|---|---|
| `ZAKURO_RECOMPILED` | The game's recompiled code (`.dll`) |
| `ZAKURO_ENHANCE="60 FPS"` | Turns the option on |
| `ZAKURO_DOUBLE_VBLANK=1` | Twice the vblanks: without the overrides, the game makes an update every refresh and runs at double speed. Not to be used together with the option |
| `ZAKURO_INPUT` | Buttons and touches by frame: `120:A,160:@45x19` presses A at frame 120 and touches the bottom screen at x 45, y 19 at frame 160 |
| `ZAKURO_CLOCK` | A fixed clock, so runs repeat |
| `ZAKURO_LOAD`, `ZAKURO_SAVE_AT` | Loads a state; saves one at a frame |
| `ZAKURO_DUMP_AT`, `ZAKURO_DUMP_MEM`, `ZAKURO_DUMP_MEM_AT` | Writes the screens and memory at set frames |
| `ZAKURO_WATCH`, `ZAKURO_WATCH_READS`, `ZAKURO_WATCH_STACK` | Lists each write to an address; the second adds the reads, the third the callers |

A run with `ZAKURO_WATCH` uses Zakuro's interpreter instead of the recompiled code, so the overrides do not run. Never
judge a patch by a watched run.

## 7. Checking a patch

- Compare **when things happen** first: when tasks start and end, windows open, sounds start. Then compare the pictures,
  with one run moved by the time shift between the two.
- A press is read a little sooner at 60, so a run can be a few refreshes ahead with nothing wrong. When recorded presses
  are played back, such a press can also turn a page earlier, and everything after it differs. To tell this from a real
  fault, move the presses of one run by a refresh or two.
- Compare the lower part of the top screen and the bottom screen on their own. A text box that differs gets lost in a
  comparison of the whole screen.
- Look for flicker: something drawn on every second refresh only.
- Look at what a system *can* do, not only at what the recording shows. Several faults were found only by reading the
  code.
- A comparison of two logs must reach the end of both. A run that froze matched perfectly up to the freeze.

## 8. Open

Not at 60 yet, or moving in 30 Hz steps with the right timing:

- the moves listed in [menus.md](menus.md), section 4, except the party icons and the persona's picture;
- the encounter gauge, whose random numbers have to stay on the 30 Hz updates;
- effects made of particles, which show each frame twice;
- a character on the field that slides while it fades;
- moves of `BTL_SCRIPT_CAMERA` that do not ease by the count `+0xA0` ([battle.md](battle.md), section 5) (code);
- the three update callbacks of command timelines that move the camera ([battle.md](battle.md), section 5), and the one
  that fades a model, `0x00221A80` (code);
- the four update callbacks of command timelines that draw and were not seen running ([battle.md](battle.md), section
  3). They sit out the extra updates, so what they draw may flicker (code).

Differences from 30 that remain:

- The mouths of speaking characters move twice as fast ([events.md](events.md), section 4). This is a fault that no
  override paces yet.
- Loads can end a little sooner or later, so a scene can start a few refreshes off.
- As `gsManager` ends after an event in a labyrinth, one update is held at 30. This shifts the 30 Hz updates by one
  refresh.
- At 60, the numbers that effects take from the generator `0x0032C198` are split differently over the updates, so sparks
  and shakes go in other directions. Their number and pace are the same.
- After a press on A, the "A Check!" prompt lights up for one refresh instead of two (code).
- In one state of its draw (`0x003D5820`), a battle panel takes a random number from the generator `0x003387E0`. At 60
  it takes twice as many there, so later decisions can differ from 30 (code).
- As a menu opens, the black board ([events.md](events.md), section 1) or the name of a floor can take one whole step on
  an extra update.

Not measured at 60: the scenes listed under "Not known" in the other documents, and doors or stairs that start a story
event.
