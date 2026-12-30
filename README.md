# Persona Q and Persona Q2 for PC

**True 60 FPS progress (approximate).** Both games have an option for 60 FPS at their normal speed. There is no download
yet: you have to [build the game yourself](#building). The option is off by default, so a game runs at 30 FPS as on the
3DS until you [turn it on](#turning-on-60-fps).

- **Persona Q:** the game itself updates 60 times a second.
- **Persona Q2:** only walking in labyrinths runs at 60 so far. The game itself still updates 30 times a second there.
  Between two updates, its own code moves the camera, the party and the map halfway to their next place and draws them
  once more.

Neither game uses frame interpolation, which makes up a picture between two finished ones without the game's own code.

```mermaid
xychart-beta
    title "Persona Q at true 60 FPS (% done, approx.)"
    x-axis ["Labyrinth walking", "Doors and stairs", "Battles", "Story scenes", "Town and menus", "60 FPS option"]
    y-axis "% done" 0 --> 100
    bar [95, 95, 87, 85, 85, 90]
```

```mermaid
xychart-beta
    title "Persona Q2 at 60 FPS (% done, approx.)"
    x-axis ["Labyrinth walking", "Doors and stairs", "Battles", "Story scenes", "Town and menus", "60 FPS option"]
    y-axis "% done" 0 --> 100
    bar [95, 0, 0, 0, 0, 90]
```

The first row of this table is about Persona Q2. All the other rows are about Persona Q.

| Area | State |
|---|---|
| Persona Q2 (all areas) | Walking in a labyrinth runs at 60 at the right speed: steps, turns, looking around, the camera, moving parts of the map, FOEs (the strong enemies you can see in the labyrinth) and the characters' motions. In the tested section, 1,389 of 1,390 refreshes (a refresh is 1/60 of a second) show a new picture with the option on, and 695 with it off. Everything else still runs at 30 FPS as on the 3DS: doors and stairs, bumping into walls, text windows, screen effects, story scenes, menus, town and battles. The game goes to 30 there by itself, and back to 60 when you walk on. The game reads the buttons and works out what happens 30 times a second, as in the original; the extra pictures at 60 only show the movement in between. 19 recorded sections of play and 12 random walks were compared at 30 and 60: the speed and what happens in the game are the same. The sound was compared in four of the sections and is identical. One small difference is known: at 60, a moving decoration that has just come into view can be one step ahead in its motion. This changes only how it looks. Not tested yet: playing in the game's window (all tests ran in a test program without one) |
| Start screens | The screens between starting the game and the first story scene run at 60 with the timing they have at 30: the message about the SD card (the 3DS's memory card), the logos, the title, choosing whose story to play, name entry, difficulty and the disclaimer. In older builds with 60 FPS on, some or all of these screens run at double speed; [build the game again](#building) to fix that. Each screen lasts as long as at 30, apart from loading. Loading takes real time and ends sooner at 60, so the logos come about 15 refreshes sooner and the title up to about 20 (a refresh is 1/60 of a second). In the pictures compared, the screens look the same as at 30. Nearly every refresh shows a new picture while things move, and no flicker was found. Also tested at 60: a new game from starting the game to the first labyrinth, without a crash, and loading a save from the title. Not compared picture by picture: the logo and intro movies, which play by time |
| Labyrinth walking | Runs at 60 at the right speed. In the tested section, the "A Check!" prompt and the encounter gauge (the danger orb at the bottom right of the top screen) keep the timing they have at 30, give or take a refresh (1/60 of a second): the prompt moves every refresh, and the gauge moves in 30 FPS steps. The floor's name, which slides in when you enter a floor, and the panel with the button hints keep that timing too. Both move every refresh, without flicker (checked in the recorded sessions). In older builds with 60 FPS on, both go by twice as fast; [build the game again](#building) to fix that. The floating cards (the cards drifting in the air) keep their speed after a battle; which way they drift is random, so it can differ from 30. Floors that hurt the party do so once a step, at the same moment as at 30 (tested with a normal floor changed to a hurting one, not yet on a real one) |
| Doors and stairs | Runs at 60 with the timing it has at 30, within 2 refreshes (a refresh is 1/60 of a second; measured on one door and one staircase): the wait, the walk through and the screen fade move every refresh |
| Battles | Run at 60 from start to end. The game never switches to 30 FPS in a battle, but a few things named below still move in 30 FPS steps, with the right timing. The swirl that opens a battle and the camera move behind it keep the timing they have at 30, but the black part of the swirl is shorter, because the battle loads sooner at 60: the first message after it comes 8 to 11 refreshes sooner (a refresh is 1/60 of a second). This was checked in the tutorial battle and one Rush battle (Rush, the X button, makes the party attack by itself). Actions, the camera (the target camera too), damage numbers, the "WEAK" mark by a hit enemy, banners (BOOST too), hit effects (in 30 FPS steps), the screen shake, a short white flash, fades and the HP gauge keep the right timing. So do music fades and voice lines, in labyrinths and story scenes too (checked only on voice lines in battles and in one voiced cut scene). Remarks (a party member or the navigator speaks in a strip at the top of the screen, with their face and voice) slide in over 6 refreshes, as at 30, in battles and in labyrinths (checked on 11 remarks). Compared with the sounds around it, the first remark in the tested Rush battle comes about 2 refreshes sooner than at 30; later ones come within 5 refreshes of when they do at 30. The remark in the labyrinth after that battle comes 4 refreshes early, about 2 of them because the labyrinth itself comes back sooner. The command menu and the list a command opens (skills, items) open and animate in 30 FPS steps with the timing they have at 30 (the Skill list within a refresh), without flicker. The Analyze page (L at the command menu) and the help line (D-pad left or right) also keep the timing they have at 30, checked on the top screen only. The party page (R at the command menu) and a party member's status page (A on the party page) run at 60 with the timing they have at 30. They were tested in one Rush battle, not counting its shorter swirl: each move ends within 2 refreshes of when it does at 30 (3 when the skills list closes), and the screens look the same afterwards. Things move every refresh, except the end of a persona's white shadow fading in (30 FPS steps). Sounds play once each, within a refresh of when they do at 30, and no flicker was found that 30 doesn't have. Turning 60 FPS off while the party page was open, or at ten moments of one remark, caused no crash. In older builds with 60 FPS on, the party and status pages and the "WEAK" mark run at double speed, and remarks come up to 10 refreshes early and slide in faster; [build the game again](#building) to fix that. The tutorial's help pages (the windows that explain how battles work) run at 60 too. Each step of a page (opening, showing its text, closing) comes 1 refresh sooner than at 30, and button presses land as at 30. The page itself fades in and out in 30 FPS steps, while the battle behind it moves every refresh. The pictures look the same as at 30, without flicker. The message box that follows a page opens 2 refreshes sooner than at 30, the same lead the battle itself has there. This was tested on two pages without a picture. With a picture forced in for a test, the page looked right and finished opening 3 refreshes sooner than at 30, most likely because loading takes real time. The results screen after a battle (EXP bars, level-up marks, the list of items won) also runs at 60: things move every refresh, each part lasts as long as at 30, and button presses land as at 30. So does the window on that screen that shows a persona levelling up and the skills it learns. It opens and closes on the same refresh as at 30, and slides in with a new picture on nearly every refresh. Its sounds play once each, within about a refresh of when they do at 30. The pulse on a new skill's bar and the glow of the stat bars move in 30 FPS steps. The window was tested only by forcing level-ups with learned skills after one Rush battle, three windows in a row: the pictures match 30 within about 2 refreshes, the results screen ends within 2 refreshes of when it does at 30, and no flicker was found that 30 doesn't have. The tutorial battle ends 3 refreshes sooner than at 30. The Rush battle ends, and its results screen starts, on the same refresh as at 30. Compared with 30 refresh by refresh in a recorded session: the tutorial battle and two Rush battles, with one Rush battle's results screen, and the tutorial battle's from its filled EXP bars on. Apart from the differences above, everything matches 30 except two moments in the tutorial battle. Its opening story line types a few letters ahead. A press made right as the command menu opened came a moment too early at 60, so the next press counted instead (at 30, a press a few milliseconds earlier does the same). Not tested yet: the "CRITICAL" mark (it works like the "WEAK" mark), remarks in other battles and labyrinths than the recorded ones, turning 60 FPS on during a remark, a help page with a picture in normal play, two such pages in a row, a help page in a labyrinth outside battle, a persona levelling up without being forced to, other camera moves a battle can open with, probably in boss battles (they may move in 30 FPS steps), a full item bag, choosing a skill to forget, a persona change, a sub-persona's EXP bar or a sub-persona levelling up on the results screen, Persona skills and cut-ins, All-out attacks, navigator support, boss battles started from events, ambushes, escaping, game over, and the party page in other battles, such as boss battles |
| Story scenes | Run at 60 with the timing they have at 30: in labyrinths, in town, and in the game's opening scene (at the school festival, before the first labyrinth). One fault is known: the mouths of speaking characters move twice as fast as at 30 (measured in one scene). Text types out letter by letter as at 30. Message boxes, choices and the page mark (the small arrow at the end of a message) finish opening and closing within a few refreshes (a refresh is 1/60 of a second) of when they do at 30. Boxes such as "Obtained ..." take 14 refreshes to open, as at 30 (12 in older builds). About one in five speech bubbles take slightly longer or shorter to open than at 30 (three in ten in older builds), mostly by 2 refreshes and at most by 4. A bubble waits for the characters' pictures to load, and at 60 a picture is sometimes ready a little sooner or later; no fix is planned. A choice in a message ignores buttons for its first 12 refreshes, as at 30 (6 in older builds). Fades of the whole screen (to black, or to a dimmed picture), the cover that fades in and out as a place changes, and a story movie's fades last as long as at 30 (half as long in older builds; [build the game again](#building) to fix that). The whole-screen fades were tested in the opening scene and by forcing each kind in one other scene, a movie's fade-out by starting a new game. The small effect each press on a message plays and a narration text box wiping away move in 30 FPS steps, as at 30. Scene wipes (one kind of screen change) hold each step, without flicker. In labyrinths: text is at most 2 refreshes early; portraits, the screen behind, the bottom-screen buttons and the opening fade keep their timing; 3D models move every refresh. No button press or tap on the bottom-screen buttons is missed, and a press does not skip a page of text. One exception was seen: a press made right as a message box opened counted at 30 but not at 60 (made 2 refreshes later, it counts at both). In the tested scene, each scene change comes within 6 refreshes of when it comes at 30. After the last line, the characters and the scene's screen filter fade out as at 30, and you get control back at the same moment, give or take a refresh. In the tested cut scene with voice and subtitles, each subtitle and voice line comes 2 to 4 refreshes later than at 30. In town: tested on the town scenes of one recorded session. Each message lasts as long as at 30, within about 4 refreshes. A button press right as a text finishes can count differently than at 30. Loading takes real time, so a scene can start up to 10 refreshes earlier. In the three scenes checked refresh by refresh, the picture changes on nearly every refresh, without flicker. In the opening scene, scene changes come within 2 refreshes of when they do at 30. Not tested yet: town scenes later in the game |
| Town and menus | The town's loading, menus, party formation, shop and save screen run at 60 with the timing they have at 30. So does the menu you open with X inside a labyrinth. Moves in the town's menus finish within about 5 refreshes of when they do at 30 (a refresh is 1/60 of a second), and in the labyrinth menu within 2. Loading takes real time and ends sooner at 60, so a town screen that has to load mostly opens 2 to 5 refreshes sooner (in one case 10), and the labyrinth menu 6. After each move, the screen looks the same as at 30, except for the paint strokes drifting behind the labyrinth menu, which are random. No flicker was found that 30 doesn't have. In town, most moves show a new picture on nearly every refresh; the save list, its message box and the small pop of a party member's icon when you pick it move in 30 FPS steps, with the right timing. A button press right as a screen opens can count at 60 but not at 30, because the screen opens a little sooner. Still held at 30: the moments when the game changes from one place to another outside a story scene, for example when you leave a labyrinth and the town starts. Compared with 30 refresh by refresh in town, in two recorded sessions: the town menu and its help page, party formation, the Workshop (the shop: going in, its menu, leaving), saving, and the labyrinth entrance menu with its party screen. Compared the same way in one labyrinth: the menu's Skill, Item (using a healing item too), Equip, Status (switching between team and reserve with L and R too), Formation and System screens, the suspend save question (START) answered with No, and closing the menu. Not tested yet in the labyrinth menu: making a suspend save, using a healing skill, changing equipment or the formation, leaving the labyrinth with an item or skill, and the sub-persona screens. Not tested yet in town: the nurse's office, the Velvet Room, selling, sorting items, the shop's Ask option and any other town screen not named here |
| 60 FPS option | Works in Persona Q if you build the game yourself; there is no download yet. You can [turn it on](#turning-on-60-fps) and off while playing, and the game remembers your choice. While walking in a labyrinth, 59 of 60 refreshes (a refresh is 1/60 of a second) show a new picture with it on, and 29 with it off. Tested on 137 recorded sections of play, once at 60 and once with the option switched off halfway through each: no crash. The sounds in all 137 were also compared between 30 and 60. The same sounds play, on average less than 2 refreshes from their time at 30; about 1 in 20 is more than 4 refreshes off. A saved state made at 60 loads fine with the option off. On a PC with an RTX 3060 Ti, a labyrinth at 60 FPS and 3x resolution ran at about 170 refreshes a second in a test without a game window (60 are needed). Not tested yet: slower PCs |

*Persona Q: Shadow of the Labyrinth* and *Persona Q2: New Cinema Labyrinth* (Nintendo 3DS, US) running natively on
PC. The game's code is recompiled to native code on your computer by [3dsrecomp](https://github.com/fearkov/3dsrecomp),
and [Zakuro](https://github.com/fearkov/zakuro) does the rest: the 3DS system, graphics, sound and input. Both are
submodules tracking forks ([vVKamiVv/zakuro](https://github.com/vVKamiVv/zakuro),
[vVKamiVv/3dsrecomp](https://github.com/vVKamiVv/3dsrecomp), branch `persona-q`) with fixes found with these games.

> **Work in progress.** There is no release or launcher yet. Both games play from a new game through their first
> labyrinth, battles, saving and loading, tested in short runs. See [Status](#status).

**No game data is in this repository.** You need your own decrypted dump of the game (`.3ds` or `.cia`). There are no
game files, keys or code generated from the game here: the code is generated on your computer from your own copy.

## Status

| Area | Persona Q | Persona Q2 |
|---|---|---|
| Boot, title, new game | Runs | Runs |
| Name entry (touch keyboard) | Runs | Runs |
| Story scenes and movies | Run | Run |
| Labyrinths: walking, map | Runs | Runs |
| Battles | Run | Run |
| Town: shop, menus, items | Runs | Runs |
| Saving and loading | Runs | Runs |
| Recompiled code | 99.8 % of instructions | 99.9 % of instructions |

## Building

You need Windows, Git, Rust 1.95 or newer and LLVM (`clang` and `llvm-ar`). In LLVM's installer, choose to add LLVM to
the system PATH, or the commands below won't find it. Type these commands in PowerShell. They build Persona Q with the
60 FPS option, and the last one starts the game. Where they say `<your game>.3ds`, type the full path of your game file,
for example `D:\Games\My game.3ds`.

```powershell
git clone --recurse-submodules https://github.com/vVKamiVv/New-Persona-3D
cd New-Persona-3D\external\3dsrecomp; cargo build --release
$env:CC = "clang"; $env:AR = "llvm-ar"
.\target\release\3dsrecomp.exe port "<your game>.3ds" ..\..\build\personaq --name personaq --zakuro ..\zakuro --overrides ..\..\overrides\persona-q
cd ..\..\build\personaq; cargo build --release
.\target\release\personaq.exe "<your game>.3ds"
```

For **Persona Q2**, type the first three lines above, then these instead of the last three:

```powershell
.\target\release\3dsrecomp.exe port "<your game>.3ds" ..\..\build\personaq2 --name personaq2 --zakuro ..\zakuro --overrides ..\..\overrides\persona-q2
cd ..\..\build\personaq2; cargo build --release
.\target\release\personaq2.exe "<your game>.3ds"
```

The `port` command turns your copy of the game into code for your PC. For Persona Q it took about 2 and a half minutes
on the test PC; allow up to 10 minutes. For Persona Q2, `port` and the `cargo build` after it took about 4 minutes
together. Don't share what these commands make: it is built from your copy of the game.

- **`--overrides`** adds this project's timing code, which 60 FPS needs. Each game has its own folder, only for its US
  version: `persona-q` for Persona Q and `persona-q2` for Persona Q2. Don't use one game's folder for the other game.
- **If you already built one of the games**, build it again to get the newest 60 FPS changes. A build you made earlier
  does not update itself, and an earlier build of Persona Q2 has no 60 FPS at all. Open PowerShell in the folder that
  holds `New-Persona-3D`. Run `git -C New-Persona-3D pull --recurse-submodules` instead of the `git clone` line, then the
  other commands as above.

### Turning on 60 FPS

1. Start Persona Q or Persona Q2 and press Esc. A menu opens over the game.
2. Click **Cheats**.
3. Under **Enhancements**, tick **60 FPS**. It takes effect at once.
4. Press Esc again to go back to the game.

You do this once for each game: the choice is saved for the next time you play. Untick the box to go back to 30 FPS. Some
parts of Persona Q stay at 30 FPS for now; the table at the top lists them. In Persona Q2, everything except walking in
labyrinths stays at 30 FPS for now.

- If the game was built without `--overrides`, ticking the box does nothing.
- If Persona Q2 has no **60 FPS** box, it was probably built before the option was added. [Build it again](#building).
- The FPS counter shows 60 with the option on or off, because it counts screen refreshes, not the game's own updates.
- "Frame interpolation" in the settings is something else: it draws made-up in-between pictures. You don't need it for
  60 FPS.

## How the games work

If you want to know how the games work inside, mod them or help with 60 FPS, read the
[research notes](research/README.md). They explain which part of the games' code does what, how it keeps time, how
60 FPS works and what is still open. They cover Persona Q in detail, but of Persona Q2 mostly walking in labyrinths. The
notes are technical, and you don't need them to build or play the games.

## Credits

- [Zakuro](https://github.com/fearkov/zakuro) and [3dsrecomp](https://github.com/fearkov/3dsrecomp) by fearkov, MIT.
- [pq-android](https://github.com/Brandon04Gonzalez/pq-android) and
  [pq2-android](https://github.com/Brandon04Gonzalez/pq2-android) by Brandon04Gonzalez, MIT, used as a reference.

## License

The code in this repository is MIT-licensed; see [LICENSE](LICENSE). The license does not cover the games, their data
or any code generated from them. Zakuro and 3dsrecomp are MIT-licensed under their own notices.

Persona Q and Persona Q2 are © ATLUS / © SEGA. This is an unofficial fan project, not affiliated with or endorsed by
ATLUS, SEGA or Nintendo.
