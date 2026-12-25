# How the games work

Notes on how the code of Persona Q and Persona Q2 (Nintendo 3DS) works: which function runs which part of a game, and
how each part counts its time. They were written while making the games run at 60 FPS. The C code that does this is in
[`overrides/`](../overrides).

Read [engine.md](engine.md) first: the other documents build on it.

| Document | What it covers |
|---|---|
| [engine.md](engine.md) | One update from start to end, tasks, drawing, timers and eases, buttons, files, sound, random numbers |
| [labyrinth.md](labyrinth.md) | The party's steps, turns and doors, FOEs, prompts, the encounter gauge, floating cards |
| [battle.md](battle.md) | The swirl that opens a battle, battle phases, command timelines, cameras, panels, effects, the results screen |
| [events.md](events.md) | Story events, scripts, cut scenes, message windows, characters on the field, help pages |
| [menus.md](menus.md) | Town, shops, save screen, the labyrinth's menu, start screens |
| [persona-q2.md](persona-q2.md) | What Persona Q2 shares with Persona Q, its addresses, walking |
| [sixty-fps.md](sixty-fps.md) | How 60 FPS is made, how to find and check a value that runs too fast, what is open |

| Tool | What it does |
|---|---|
| [`tools/play_step.py`](../tools/play_step.py) | Plays a game a step at a time without a window, with a saved state and a screenshot for every step |
| [`tools/explore.py`](../tools/explore.py) | Walks a labyrinth floor by itself until something happens |
| [`tools/pace_diff.py`](../tools/pace_diff.py) | Runs the same moment at 30 and at 60 updates a second and lists the values that run too fast |

## Terms

| Term | Meaning |
|---|---|
| Update | One pass of the game's main loop. The original makes one update every two refreshes |
| Refresh | One picture of the screen, 60 a second |
| At 30, at 60 | With 30 updates a second, as in the original, or with 60 |
| 30 Hz update, extra update | At 60, every second update is one that the original has too: a 30 Hz update. The ones between are extra updates |
| Override | A C function of this project that runs in place of a function of the game |
| Task | A function that the game calls once an update until the task ends ([engine.md](engine.md), section 2) |
| Block | A piece of memory in which a task or another part of the game keeps its values |
| Count | A number in a block that changes by one each update |
| To step something | To move it on by one update. "A step" of the party is something else: a move by one tile |
| A draw | A function that draws one thing. Tasks queue it, and it runs later in the update ([engine.md](engine.md), section 3) |
| Ease | A move between two values that can start or end slowly, or the function that works out how far the move is |
| Motion | An animation of a 3D model |
| FOE | A strong enemy that can be seen moving about in a labyrinth |
| Zakuro | The emulator that stands in for the 3DS system when the games run on a PC |
| 3dsrecomp | The recompiler that turns the games' code into C code for a PC |

## Reading the notes

- All addresses are for the US versions, with the title IDs `0004000000123400` (Persona Q) and `00040000001D7100`
  (Persona Q2). They are addresses in the running game, whose code starts at `0x00100000`.
- `+0x38` is a place inside a block. `[0x004FF928]` is the word stored at that address, mostly a pointer.
- Names in code style, such as `evtMain`, are the names the game itself gives its tasks.
- Most facts were read in the game's code and then seen in the running game. Three marks show less than that: **(code)**
  was read in the code but not seen running, **(seen)** was measured but the code behind it was not read, and **(not
  known)** is open.
- The notes are from December 2026.

## What is deliberately not here

- Game code, decompiled or disassembled, and the C code 3dsrecomp makes from it. The notes describe what the code does
  and where it is.
- Game data: files, text, pictures, sound, saved games, memory dumps and saved states.
- Screenshots and recordings used for measuring.
