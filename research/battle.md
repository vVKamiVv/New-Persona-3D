# Battles (Persona Q)

Marks and terms are explained in the [index](README.md). The overrides are in
[`battle.c`](../overrides/persona-q/battle.c), [`swirl.c`](../overrides/persona-q/swirl.c),
[`effects.c`](../overrides/persona-q/effects.c) and [`results.c`](../overrides/persona-q/results.c).

Tasks of a battle: `BATTLE_MAIN_PROC`, `BTL_PANEL_PROCESS`, `btlPanelEffect`, `BTL_SCRIPT_EVENT`, `BTL_SCRIPT_CAMERA`,
`BTL_CALC_PANEL`, `BTL_SELECT_PANEL` and `BTL_TARGET_PANEL` (five each), `btl player motion voice`,
`btl party member voice`, `btl damage se`, `btlEnemyInfo`, `member voice request`, `BTL_MENU_PROCESS`, `btlList`,
`BossCameraSetup`, `enemy target camera`.

A battle keeps its state in one block, `[0x004FA228]`, called the battle's block here. The pointer is 0 outside a
battle.

## 1. The swirl

The swirl is the animation that covers the screen as a battle starts. Its task `shdEncountFade` (`0x002447A0`) only
queues the draw `0x002447D8`. That draw does all the counting:

- the state `+4` (0 to 8);
- the shapes, a list from `[[+0x28] + 0x10]`. Each has a count `+0x30`, and `0x002B73E4` reads its size and angle for
  that count from curves;
- the seven corners of the wipe that opens on the battle, in `[+0x2C]`, `0x24` bytes each: delay `+0x18`, count `+0x1C`,
  length `+0x20`.

In state 6 the screen is all black and the swirl waits for the battle to be loaded, so the length of this state depends
on loading.

## 2. Phases

`BATTLE_MAIN_PROC` (`0x001A5D6C`) runs, in this order, the state machine, the command timelines (section 3) and the
model fades (section 6).

The state machine (`0x00247288`) steps a gauge (`0x00432238`), which goes from 0 to 500 and fills up once for each 100
(code). Then it runs the current phase, whose number is at `+0x134` of the battle's block. The table at `0x004F8FD8` has
8 bytes a phase: a start function and an update function that gives back 1 when the phase is over. The number of the
next phase is at `+0x136`, and `0x002D4FD0` starts it. Phases 0 to `0x1C` run the battle, and going to `0x1D` ends it.

| Phase | Update | What it is |
|---|---|---|
| 0 to 5 | | The opening |
| 8 | `0x003D739C` | The command menu (`0x002043A4`) |
| 9 | `0x0042A9A8` | Waits until the tasks `BossCameraSetup` and `houjin draw` have ended |
| 10 to 13 | | An action |

The other phases are not known.

Rush, in which the party attacks by itself, can be stopped by a button. The state machine looks for that press before
the phase runs (flag `0x800` of `+0x12C`).

## 3. Command timelines

An action is played by command timelines, one for each thing that takes part in it. `0x001E6A04` runs one timeline for
one update; r1 points to the timeline's block. The timelines decide the order of the action: one starts another or waits
for another's packets. A packet is a condition that is tested every update, such as a number of updates that must have
passed or another timeline that must be there (code).

| Place in the block | Meaning |
|---|---|
| `+0x45` | State: 0 waits for its start packets, 1 waits `+0x48` updates, 2 runs, 3 waits for its end packets, 4 waits `+0x4A` updates |
| `+0x46`, `+0x47` | The timeline is held (it does not run) while `+0x46` is set or bit 3 of `+0x47` is clear |
| `+0x4C`, `+0x50` | Updates in all, updates in state 2 |
| `+0x84`, `+0x88` | Start and update callbacks |
| `+0x94` | The block both callbacks work on |

The code has dozens of update callbacks; about twenty ran in the battle measured (seen). Each keeps its own time in
updates. Most of those that ran only decide the order; three of them also draw:

| Update callback | What it draws |
|---|---|
| `0x003D4200` | The marker on a target; its brightness goes by an angle, 12 degrees an update |
| `0x00436B48` | A damage number: moves by an angle that grows 2 or 3 whole degrees an update, fades by one that grows 12 or 19 |
| `0x0020AA18` | A sprite animation, one picture an update |

Four more update callbacks draw, `0x0025EB08`, `0x0034D86C`, `0x003F02A4` and `0x00429990` (code).

Two other update callbacks wait for something to end. `0x003F1010` ends when its model has faded out fully, or after a
set time (`+0x3C`) (code). `0x001C605C` starts a sound effect or a voice line and waits for it to end.

## 4. Scripts and decisions

Battle scripts are run by the same function as the scripts of story events ([events.md](events.md), section 2). A
battle's main script waits on a flag for the whole battle; the flags are a bit array at `[0x005415B0]`.

In the battles measured, the random number generator `0x003387E0` ([engine.md](engine.md), section 9) was only used when
a script decided an action (seen): instruction 8 of the script leads to `0x001D4E38`, `0x0020372C` and `0x0045040C`.
With the same buttons the generator gave the same numbers. The updates on which it is asked for a number are therefore
an exact clock for comparing two runs of a battle. The camera move `0x002286DC` and one state of a panel's draw
(`0x003D5820`) use this generator too (code).

## 5. Cameras

| Task | What it does |
|---|---|
| `BTL_SCRIPT_CAMERA` (`0x0024DF48`) | Runs a list of moves, each with its data, a function and the next. Most ease from one place to another by the count `+0xA0` of their data |
| `BossCameraSetup` (`0x002095C4`) | One move of 14 updates by a quarter sine, count `+4`, kind `+8`. Phase 9 waits until it has ended |
| `enemy target camera` (`0x00255318`) | Swings to the picked target over 8 updates, counts `+2` and `+4` |

Three update callbacks of command timelines (section 3) also move the camera, each by a count of its own: `0x003696A8`,
`0x003A48F4` and `0x003D7A18` (code).

All of these set the camera by calling `0x002E8D50`, and the camera stays as it is until the next call. The camera's
positions are in the battle's block, from `+0x148`.

These moves of `BTL_SCRIPT_CAMERA` ease by the count `+0xA0`: `0x00354C4C`, `0x0037161C`, `0x003719A4` (two of its
states), `0x003AB2F4`, `0x0026683C`. Only the first was seen running; the rest, and moves that do not use the count,
such as `0x002286DC`, are (code).

## 6. Models and effects

**Model fades** (`0x001B3240`) are a list from `+0x80` of the battle's block, next at `+0x1C`. Each has flags `+0`
(`0x100` out, `0x80` in, `0x40` off), a step `+2`, a colour `+4` whose top byte is the alpha, an age `+8` and the model
`+0xC`. The same function plays the effects on those models (`0x001BD874`) and draws the effects (`0x001BDB34`), so an
update that leaves this function out does not show them.

**Effects** are hits, bursts and sparks. `0x00304568` moves one effect on by one frame (its count is `+0x84`) and runs
its parts, a list from `+0x8C`. Each part runs by the update function of its type (table `0x00589878`, 64 bytes a type,
the function at `+8`). Parts work in whole frames. The draw is separate (`0x002F90D4`).

**Motions** of models are timers that add a set rate each update ([engine.md](engine.md), section 5).

## 7. Panels and hits

- **HP gauge** (`BTL_CALC_PANEL`, `0x003529E4`): in state 2 (`+0x11E`) an angle `+0x120` goes 7 degrees an update to
  180. A cosine of that angle pulls the gauge shown, `+0x122`, toward the value `+0x114`.
- **BOOST banner** (counted in the panel's draw, `0x003D4C94`): 21 slots of 20 bytes from `[0x004FE4F0] + 0xD0`, one for
  each character. The count `+0` runs for 25 draws: the alpha rises over the first 5, and from 18 on the banner fades
  and grows.
- **WEAK and CRITICAL stamp**, shown by a target that was hit (draw `0x004455AC`): the state `+0x3A` is 0 start, 1
  shrink, 2 grow, 3 shrink, 4 wait 6 draws, 5 none. The CRITICAL stamp was not seen running.

## 8. Menus

- **Command menu** (`BTL_MENU_PROCESS`, `0x001C8B3C`): state `+0x48`; it takes a press in state 3. `+0x10` counts to
  `0x78` and moves the items.
- **Lists of skills and items** (`btlList`, `0x001AB004`): state `+4`; a list sweeps in by the count `+0x2E0`.
- **Party page** (`btlPartyInfo`, `0x001EDCA4`, the R button): state `+0` is 1 opening, 2 waiting, 3 switching its two
  views, 4 to 6 a member's page, 7 closing. A member's page is the task `cmp_simple_status`, the same screen as in the
  labyrinth's menu.

## 9. The results screen

By the time this screen runs, `BATTLE_MAIN_PROC` has ended and `[0x004FA228]` is 0.

| Task | What it does |
|---|---|
| `BTL_RESULT_PROCESS` (`0x001BE05C`) | Runs the screen by its own phase, `+0` of its block, and takes the presses |
| `result_bg` (`0x001A98EC`, block `[0x004FC370]`) | The background: four shapes (`0x001B81E0`), eight dots that drop and bounce (`0x001D4A10`), seven pieces (`0x001D4C68`) |
| `rslt_gauge` (`0x001C33F4`, one for each member) | Slides in, fills the EXP bars, shows a level up |
| `result_spr`, `result_voice` | Wait for loads, pick the voice line |

Phases of `BTL_RESULT_PROCESS`:

| Phase | What it is |
|---|---|
| 6 | Gives the EXP |
| 8, 12 | The members' models slide in and out over 5 updates |
| 9 | Waits for the gauges to slide in, then lets them fill |
| 10, 11 | The EXP bars fill, then it waits for a press; sparkles run if `+0x1D10` is set |
| 0x14 | The list of what was won slides in |
| 0x15 | Waits for a press; with a full bag it starts `itemExcess` (`0x001D218C`), which asks what to leave (code) |
| 0x16 | Waits for `itemExcess` (code) |

The shapes, the pieces and the slide of the gauges ease by counts. The EXP bars and the dots move by adding to their
place each update.

**A level up or a new skill** opens a persona's window (`shdPersonaLvUpSeq` and other `shdPersona...` tasks) over the
screen. After every battle these tasks are there for a moment, also when no window opens. The persona's picture
(`0x003C5318`) slides in over 10 draws by a sine. Choosing a skill to forget is `shdPersonaSkSelSeq` (`0x0040D9A4`)
(code).

## Not known

- What the battle phases 6, 7 and 14 to `0x1C` are (section 2).
- Skill cut-ins, All-out Attacks, navigator support, ambushes, an escape that succeeds, game over and boss battles that
  a story event starts were not measured.
