# Story events and messages (Persona Q)

Marks and terms are explained in the [index](README.md). The overrides are in
[`events.c`](../overrides/persona-q/events.c). The one for the function that runs scripts (section 2) is in
[`battle.c`](../overrides/persona-q/battle.c).

## 1. Tasks of an event

| Task | Function | What it does |
|---|---|---|
| `evtLock` | `0x001AD4F8` | Starts the event and ends it; it is there for the whole event |
| `evtMain` | `0x001AD87C` | Runs the event as a state machine. At the end of each update it queues two whole-screen fades |
| `e110_100` and the like | `0x001E6044` | Runs the event's script (section 2). The task is named after the event |
| `evtField`, `evtScene` | `0x001B5720`, `0x001B5E6C` | Set up the scene and wait on it. The town uses `evtField` too |
| `evtCmd` | `0x001A87D8` | Plays a cut scene's timeline (section 3) |
| `evtCaptureFilter` | `0x002712B8` | Shows the captured picture behind an event in a labyrinth and fades it (draw `0x003E324C`) |
| `evtKeyWindow` | `0x001FA3E8` | Shows the buttons on the bottom screen and takes touches on them (`0x002377C8`) |
| `bustup` | `0x0010D2B4` | Portraits: steps them (`0x00123994`), then draws them |
| `CalcMsgMng` | `0x0010DBB0` | Message windows (section 4) |
| `fclBank` | `0x00119498` | Characters on the field (section 5) |
| `gsManager` | `0x0021AAE4` | Scene changes |

All these tasks count their waits in updates.

**Whole-screen fades** are asked for by the script. The draw `0x00396600` fades to black, `0x003E397C` to a dim picture.
Each has a mode, a count and a total, one word each, in the block of `evtMain`: from `+0x30` for the first, from `+0x40`
for the second. The draw does the counting, and the script waits for the end of the fade.

**The black board** covers a screen while a place changes. It needs two tasks. `shdBlankBoard` (`0x0021E1A4`, draw
`0x0039EE94`) shows the board. `shdBlankBoardHandle` (`0x0039F03C`) asks for it and looks an update later whether
`shdBlankBoard` has done it, so the two have to run on the same updates.

**Movies** (`movie play`, `0x001ECBDC`) play by real time. Only their fades count updates (`+0x58`).

## 2. Scripts

A script is a list of instructions, 4 bytes each. `0x002FFB54` runs a script for one update: it calls the handler of one
instruction after the other until a handler says "wait" or "end". The handlers are in the table `0x005414F8`, one for
each of the 35 kinds of instruction.

| Place in a script's block | Meaning |
|---|---|
| `+0xD8` | The script's code |
| `+0x34` | The instruction it is at |
| `+0xF0`, `+0xEC` | Updates spent in this instruction, and in all |

Instruction 8 calls a function of the game by a number, which is the upper half of the instruction. The top four bits of
the number pick a table from the list at `0x004CF43C` (8 bytes for each table: its address and its length). The rest of
the number picks an entry in that table (8 bytes: a function and its number of arguments). The tables are:

| Table | Address | Entries |
|---|---|---|
| 0 | `0x004CDD1C` | 35 |
| 1 | `0x004CDEF4` | 256 |
| 2 | `0x004CDE34` | 24 |
| 3 | `0x004CE6F4` | 237 |
| 4, events | `0x004CEE5C` | 95 |
| 5 | `0x004CF154` | 56 |
| 6 | `0x004CF314` | 17 |
| 7 | `0x004CF39C` | 6 |
| 8 | `0x004CF3CC` | 14 |

Functions of table 4 that were read:

| Number | Function | What it does |
|---|---|---|
| `0x4000` | `0x00271850` | Starts `evtMain`, then waits until it is freed |
| `0x4002` | `0x003967C8` | Makes the task `evtCmd` for a cut scene (code) |
| `0x4003` | `0x003781D4` | Starts the timeline of `evtCmd`, then waits until the task has ended |
| `0x400E` | `0x002718FC` | Ends `evtLock`, then waits until it has ended |
| `0x400F` | `0x003AF1FC` | Starts loading the scene's files, then waits for them |

A script waits by calling the same function again on each update until that function says that the wait is over. A wait
that ends an update early moves everything after it.

## 3. A cut scene's timeline

A cut scene is a timeline: a list of commands, such as camera cuts, subtitles and voice lines, each with the time it
runs at. The task `evtCmd` plays it.

| Place in the block of `evtCmd` | Meaning |
|---|---|
| `+0` | Flags |
| `+4` | The commands |
| `+0xC` | The time. It goes up by one each update once the loads are done, but not while a command waits |
| `+0x14` | Lasting commands |
| `+0x18` | Loads |

A command has its time at `+8` and its type at `+0xC`. When the time comes, `0x0044F554` runs it.

Lasting commands are those that run on every update (`0x001CAF8C`) once the loads are done. Two types of them queue a
callback on a layer ([engine.md](engine.md), section 3) for each picture: `0x11` sets a light's direction
(`0x00377A58`), `0x12` the 3D focus (`0x00271280`). A picture without that callback misses the setting, so these two
have to run for every picture.

## 4. Message windows

The windows are in a linked list, whose first link is `[0x005FDC74 + 0xC]`. A link has the next one at `+4` and its
window at `+0xC`. `CalcMsgMng` steps each window (`0x00115E48`), then queues their draw (`0x00119320`).

| Place in a window | Meaning |
|---|---|
| `+0`, bits 0 to 2 | State of the text: 2 waiting, 3 typing, 4 all shown |
| `+0`, bits 3 to 5 | The same for a choice's text |
| `+0`, bits 8 and 9 | State of the box: 1 opening, 2 open, 3 closing. Bits 10 and 11 are the same for the choices |
| `+0`, bit 24 | New: a message was put in the window and has not taken its first step (`0x0032F464` sets the bit) |
| `+0x14`, `+0x20`, `+0x48` | Its texts |
| `+0x1C` | The message |
| `+0x31` | Wait before a page's text shows |
| `+0x34`, `+0x3A` | Updates since all of the page's text is up; the wait before the page turns by itself |
| `+0x1A0` | The function that takes commands for the window, `0x003B4D04` |
| `+0x1B8` | Pointer to its layout |

**The layout** gives a window its look:

| Place in a layout | Meaning |
|---|---|
| `+0`, `+4` | Flags; the size of its data |
| `+8`, `+0xC`, `+0x10` | Its functions for the box, for the choices, and for the page mark, which shows that a page can be turned |
| `+0x14` | Pointer to its data |

The window's function takes the commands below and hands them to the layout's function for the box, the choices or the
page mark. That function gets them as 3, 4 or 5:

| Box | Choices | Page mark | To the layout | Meaning |
|---|---|---|---|---|
| 4 | 0xC | 0x11 | 3 | Step and draw while opening; gives back whether it is open |
| 5 | 0xD | 0x12 | 4 | Step and draw while open |
| 6 | 0xE | 0x13 | 5 | Close; gives back whether it is closed |

In most layouts the command to close makes a short screen effect ([engine.md](engine.md), section 3), so giving it twice
makes two.

Layouts are told apart by their function for the box: `0x00219A78` is the speech bubble, `0x0025C684` the banner of a
remark (section 7), `0x0025C8A0` the help pages (section 8), `0x0025C874` other system windows.

**Typing is part of drawing.** A page is laid out once (`0x00132F34`), with a small block for each letter. The draw adds
one to the age of every letter (`+2` of its block), which is how the text appears, and sets the state of the text to 4
once the last letter is up. A press while the text types shows the rest of it. A press after that turns the page, or
ends the message on the last page.

**A speech bubble also waits for the characters.** It does not open until the queue of `fclBank` (section 5) is empty
and no character is loading (`0x002B76D0`). The same goes for every layout with bit 0 of its flags set. Banners, help
pages and system windows do not have that bit.

**Mouths.** The draw of a speech bubble also moves the speaker's mouth: `0x00449FE0` calls `0x00271FB8`, which steps a
count at `+0x38` of the character's entry. The count goes by draws, so at 60 the mouth moves twice as fast (seen).

**A choice** takes no button for its first 6 updates (`0x00131ED8`, count `+0x5C`).

Letters and lines take their memory from a pool that hands out the slot given back last first (`0x0017CD6C`), so a new
message can sit in the memory of the one before it. A slot starts with 8 bytes that belong to the pool.

## 5. Characters on the field

`fclBank` keeps the characters of a scene in a block, called the bank here, at `[0x00539A18]`. It has places for 10
characters, `0x40` bytes each, from `[[0x00539A18] + 0x10] + 4`:

| Place in a character | Meaning |
|---|---|
| `+0` | Flags: 1 in use, `0x100000` and `0x200000` ask for a fade in or out |
| `+8` | State: 1 starts fading in, 2 fading in, 3 there, 4 starts fading out, 5 fading out |
| `+0xC` | Number of its model in the table `0x005E8F7C`, `0x1B4` bytes for each model. The byte `+0x40` there is the model's alpha, `+0x18` its load state (stepped by `0x00135270`) |
| `+0x14` | Count of the fade |

`0x00127E50` steps the characters. `fclBank` also takes commands from a queue (`+4` of the bank, `0x00125DE0`): load,
change or remove a character. It takes several commands in one update, but stops for that update after a removal or when
none of the 10 places is free.

## 6. The end of an event

An event in a labyrinth ends as a chain of waits. Some of them are over when a task has *ended*, others only when it is
*freed*, which is later ([engine.md](engine.md), section 2). Two scripts take part: the event's own, and the script of
the labyrinth that started the event with the function `0x4000` (section 2), called the field's script here.

1. The task of the event's script ends. `evtMain` waits until that task is freed.
2. `evtMain` tells `fclBank` to fade the characters out (`0x00300624`), waits until they are gone, and ends.
3. The field's script waits in `0x4000` until `evtMain` is freed. It then tells `evtLock` to end with `0x400E`
   (`0x001C0820`) and waits until `evtLock` has ended.
4. `evtLock` starts the fade of `evtCaptureFilter` (`0x00300748`). When the fade is done, `evtCaptureFilter` ends. Then
   `evtLock` ends, and then the field's script.
5. The walker, in mode `0x14` ([labyrinth.md](labyrinth.md), section 1), waits until the task of the field's script is
   freed (`+0x1C64` of the walker), then reads the buttons again.

If tasks are freed one update early, the three waits for a freed task (steps 1, 3 and 5) end early. Everything after
them moves too, and the player gets control back early.

## 7. Remarks

A remark is a short line from a party member or the navigator: a banner with a voice.

- In a labyrinth, the task `field chara report` (`0x001B38EC`) starts a script that queues the message.
- The task `MsgAssist` (`0x00108CDC`) works through that queue one step an update: it loads the face, makes the window
  and waits for the window to close.
- In a battle the voice comes from the task `member voice request` (`0x003E7024`).

The first step of a new banner makes an object that its layout keeps. Putting back the values the window had before does
not undo that step.

## 8. Help pages

The tutorial's pages are message windows with the layout `0x0025C8A0`. Two tasks load what they show:

- `fntMsgWindowSystem` (`0x00439004`, block `0x005A939C`) loads the frame drawn around the page, which takes 3 or 4
  updates. State `+0`: 0 starts the load, 1 loading, 2 ready, 3 closing, which takes 5 updates.
- `fntMsgTutorial` (`0x00440C38`, made by `0x004345D0`) loads the picture of a page, if it has one.

## Not known

- The types of `evtCmd` commands that section 3 does not name. There are `0x21` types.
- One line in a labyrinth event does not react to the A button for a long time but takes a tap on "A Button" on the
  bottom screen (seen). Whether the original does the same was not checked.
