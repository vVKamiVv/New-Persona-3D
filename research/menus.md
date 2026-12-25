# Town, menus and start screens (Persona Q)

Marks and terms are explained in the [index](README.md). The overrides are in
[`menus.c`](../overrides/persona-q/menus.c); [`frame.c`](../overrides/persona-q/frame.c) picks the screens they cover.

## 1. How every menu is built

All of these screens work the same way:

1. **A task** moves a state on once an update, takes the buttons and queues its draws ([engine.md](engine.md), section
   3).
2. **The draws** do the moving. Each adds one to counts in its block and eases by them, mostly with `0x002F66FC` and
   `0x0032BCD0`.

So one solution paces all of them at 60 FPS. On each extra update ([sixty-fps.md](sixty-fps.md), section 1):

1. The tasks sit out: their update functions do not run.
2. The draws they queued last run again, from the blocks as they were before those draws. The eases get half a step
   more.
3. The blocks are put back as they were before the extra update.

What this has to handle:

- **A draw may work on a block that is not its own.** The draw of the labyrinth's menu is given no block and works on
  the one of `cmp_main`; the party member beside a list belongs to `cmpMiscPlayerPanelDraw`, but the list draws it.
- **A draw may load something and store a pointer to it.** That pointer must stay when the blocks are put back, or an
  old picture shows for a refresh.
- **A draw may start a sound** at a set count. Run again, it would start the sound twice.
- **Blocks from a pool have no header** ([engine.md](engine.md), section 4), so their size cannot be read from memory.
  The save list (`mcUI`) and the title have such blocks.

## 2. Town

| Tasks | Screen |
|---|---|
| `fclFestival` (`0x001DF194`) | The town itself. State `+0` of its block: `0xC` the town menu, `0x14` a story event |
| `fcl_shop...`, `fclParty` and others starting with `fcl`, but not `fclBank` ([events.md](events.md), section 5) | Shops, party formation |
| `mcUI`, `saveMemcard` | The save screen |
| `cmp...`, `shd...` | Shared parts: panels, a persona's status, the black board over a screen ([events.md](events.md), section 1) |

Story events in town use the event tasks of [events.md](events.md).

## 3. The labyrinth's menu (X button)

The menu runs in front of the labyrinth, whose own tasks all stay in the task list. The menu's tasks are `cmp_main`
(loads the menu), `cmp_BG`, `cmp_help_window`, `cmpPartyPanelDraw`, `cmpMiscPlayerPanelDraw`, `cmpIntroMain` and
`shdPersona...`.

The draw of `cmp_main` is `0x001AC530`. The block of `cmp_main`, also at `[0x004FE968 + 4]`:

| Place | Meaning |
|---|---|
| `+0` | State |
| `+0xC` | Which of the 7 screens to draw (bits 1 to 7) |
| `+0x14` | The block of a part that is drawn before the 7 screens (by `0x001AC654`), while bit 0 of `+0xC` is set (code) |
| `+0x6DA4` | Pointers to the 7 screens, each with four functions in the table at `0x004FE980` |

## 4. Moves that do not use the shared eases

- **Party icons** (`0x003C4114`): an icon moves from the place at `+0` to the one at `+8`, by the count `+0x18` up to
  the length `+0x1A`.
- **A persona's picture** (`0x003C5318`): slides in over 10 draws by a sine.
- **The save list** (`0x001D2DF4`) and its message box (`0x0021EB44`) count in their blocks without the shared eases.
- **The icon of a picked party member** and a persona's **shadow, skill bar and stat gauges** do not follow the shared
  eases either (seen).

## 5. Start screens

| Task | What it is |
|---|---|
| `initDataRead` | The box about the SD card |
| `logoDrawProc` | The logos |
| `GameSequenceProc` | The title and a new game's questions |
| `fiction` | The disclaimer after the questions |
| `nameEntryHero` | The names |

The title's draws are `0x003EB160` (logo), `0x001E6D94` (picture) and `0x0021F158` (choices). The save list and the
title keep their entries in a linked list: `[[[block]] + 4]` is the first link, a link's next is at `+8`, its node at
`+0xC`, and the node's `+4` is the entry.

The update count starts again at 0 between these screens ([engine.md](engine.md), section 1). An override that remembers
the update it last ran on has to expect that.

## Not known

These screens were not seen running at 60: the nurse's office, the Velvet Room, selling, sorting, the shop's requests,
the sub-persona screens, changing equipment or the formation in the labyrinth's menu, a suspend save.
