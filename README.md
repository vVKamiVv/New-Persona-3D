# Persona Q and Persona Q2 for PC

*Persona Q: Shadow of the Labyrinth* and *Persona Q2: New Cinema Labyrinth* (Nintendo 3DS, US) running natively on
PC. The game's code is recompiled to native code on your computer by [3dsrecomp](https://github.com/fearkov/3dsrecomp),
and [Zakuro](https://github.com/fearkov/zakuro) does the rest: the 3DS system, graphics, sound and input. Both are
submodules tracking forks ([vVKamiVv/zakuro](https://github.com/vVKamiVv/zakuro),
[vVKamiVv/3dsrecomp](https://github.com/vVKamiVv/3dsrecomp), branch `persona-q`) with fixes found with these games.

> **Work in progress.** There is no release or launcher yet. Both games run from the title screen into their story,
> but labyrinths, battles and saving have not been tested. See [Status](#status).

**No game data is in this repository.** You need your own decrypted dump of the game (`.3ds` or `.cia`). There are no
game files, keys or code generated from the game here: the code is generated on your computer from your own copy.

## Status

| Area | Persona Q | Persona Q2 |
|---|---|---|
| Boot, title, new game | Runs | Runs |
| Name entry (touch keyboard) | Runs | Runs |
| Story scenes | Run into the first labyrinth | Run into the first movie world |
| Labyrinths, battles | Not tested yet | Not tested yet |
| Saving and loading | Not tested yet | Not tested yet |
| Recompiled code | 99.8 % of instructions | 99.9 % of instructions |

Details and timings: [docs/bring-up.md](docs/bring-up.md). Why it is built this way: [docs/feasibility.md](docs/feasibility.md).

## Building

Windows, with Rust 1.95 or newer and LLVM (`clang` and `llvm-ar`):

```powershell
git clone --recurse-submodules https://github.com/vVKamiVv/PersonaQXPC
cd PersonaQXPC\external\3dsrecomp; cargo build --release
$env:CC = "clang"; $env:AR = "llvm-ar"
.\target\release\3dsrecomp.exe port "<your game>.3ds" ..\..\build\personaq --name personaq --zakuro ..\zakuro
cd ..\..\build\personaq; cargo build --release
.\target\release\personaq.exe "<your game>.3ds"
```

The first step takes about 5 to 10 minutes per game. Don't share what it makes: it is built from your copy of the
game.

## Credits

- [Zakuro](https://github.com/fearkov/zakuro) and [3dsrecomp](https://github.com/fearkov/3dsrecomp) by fearkov, MIT.
- [pq-android](https://github.com/Brandon04Gonzalez/pq-android) and
  [pq2-android](https://github.com/Brandon04Gonzalez/pq2-android) by Brandon04Gonzalez, MIT, used as a reference.

## License

The code in this repository is MIT-licensed; see [LICENSE](LICENSE). The license does not cover the games, their data
or any code generated from them. Zakuro and 3dsrecomp are MIT-licensed under their own notices.

Persona Q and Persona Q2 are © ATLUS / © SEGA. This is an unofficial fan project, not affiliated with or endorsed by
ATLUS, SEGA or Nintendo.
