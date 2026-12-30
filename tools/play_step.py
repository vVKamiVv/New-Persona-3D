"""Play a game a step at a time, headless, on Zakuro's boot runner.

Each step loads the last saved state, presses buttons, runs some frames, saves a new state and writes both screens
to one PNG. Every step is appended to the session's log in ZAKURO_INPUT syntax with absolute frames, so a whole
session can be replayed in one run.

    python -I tools/play_step.py <session dir> <game file> new <frames> [<input>]
    python -I tools/play_step.py <session dir> <game file> <step> <frames> [<input>]

<input> is ZAKURO_INPUT with frames relative to the step's start ("0:A,40:UP,80:@45x19"); each entry is held for
6 frames. <step> is the step to continue from ("last" for the newest). Saves go to <session dir>/data, so in-game
saves carry over between steps. Needs Pillow and the boot example built in external/zakuro.
"""

import json
import os
import subprocess
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
BOOT = ROOT / "external/zakuro/target/release/examples/boot.exe"
RECOMPILED = ROOT / "build"
# fixed clock so runs repeat: 2023-08-02 21:20 in millis since 1900
CLOCK = "3900000000000"
# which saved states to keep, every so many steps
KEEP = 25


def title_of(game: Path) -> int:
    """the title id in the dump's NCSD header"""
    with open(game, "rb") as file:
        header = file.read(0x200)
    return int.from_bytes(header[0x108:0x110], "little")


def library_for(game: Path) -> Path | None:
    """the DLL 3dsrecomp built for this game, by title id, under build/"""
    found = list(RECOMPILED.glob(f"*/{title_of(game):016X}.dll"))
    return found[0] if found else None


def step(
    session: Path, game: Path, start: str, frames: int, relative: str = "", peek: tuple[int, int] | None = None
) -> tuple[Path, list[str], bytes]:
    """runs one step, returns its picture, the runner's report lines and the memory peek asks for (address, length)
    as it is at the end"""
    session.mkdir(parents=True, exist_ok=True)
    steps_file = session / "steps.json"
    steps = json.loads(steps_file.read_text()) if steps_file.exists() else []

    if start == "new":
        first, state = 0, None
    else:
        index = len(steps) - 1 if start == "last" else int(start)
        first, state = steps[index]["end"], session / f"step{index:03}.state"
    end = first + frames
    number = len(steps)

    script = []
    for entry in filter(None, (e.strip() for e in relative.split(","))):
        at, buttons = entry.split(":", 1)
        script.append(f"{first + int(at)}:{buttons}")

    env = dict(os.environ)
    env.update(
        ZAKURO_DATA=str(session / "data"),
        ZAKURO_RASTERIZER="hardware",
        ZAKURO_CLOCK=CLOCK,
        ZAKURO_INPUT=",".join(script),
        ZAKURO_DUMP_AT=str(end),
        ZAKURO_SAVE_AT=f"{end}:{session / f'step{number:03}.state'}",
        TMP=str(session),
        TEMP=str(session),
        RUST_LOG=env.get("RUST_LOG", "warn"),
    )
    library = library_for(game)
    if library:
        env["ZAKURO_RECOMPILED"] = str(library)
    if state:
        env["ZAKURO_LOAD"] = str(state)
    if peek:
        env.update(ZAKURO_DUMP_MEM=f"{peek[0]:#x},{peek[1]}", ZAKURO_DUMP_MEM_AT="1")
    # one frame past the save, as the runner saves before running a frame and stops at the frame count
    run = subprocess.run(
        [str(BOOT), str(game), str(end + 1)], env=env, capture_output=True, text=True, errors="replace"
    )
    report = [line for line in run.stdout.splitlines() if line.startswith(("outcome", "fatal", "gpu"))]
    if run.returncode != 0 or not (session / f"step{number:03}.state").exists():
        raise RuntimeError(f"step failed ({run.returncode}):\n{run.stdout[-2000:]}\n{run.stderr[-2000:]}")

    # the screens after frame end - 1, which is what the state saved at end holds
    top = Image.open(session / f"zakuro-top-{end}.ppm")
    bottom = Image.open(session / f"zakuro-bottom-{end}.ppm")
    shot = Image.new("RGB", (400, 480))
    shot.paste(top, (0, 0))
    shot.paste(bottom, (40, 240))
    shot.save(session / f"step{number:03}.png")
    memory = b""
    if peek:
        dump = session / f"zakuro-dump-0x{peek[0]:08X}-{end}.bin"
        memory = dump.read_bytes()
        dump.unlink()
    for leftover in session.glob("zakuro-*.ppm"):
        leftover.unlink()

    steps.append({"from": start, "start": first, "end": end, "input": ",".join(script)})
    steps_file.write_text(json.dumps(steps, indent=1))
    # states are 16 MB each: keep every KEEP-th and the newest, the log replays the rest
    previous = session / f"step{number - 1:03}.state"
    if number > 0 and (number - 1) % KEEP and previous.exists():
        previous.unlink()
    return session / f"step{number:03}.png", report, memory


def main() -> None:
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    session, game, start, frames = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], int(sys.argv[4])
    shot, report, _ = step(session, game, start, frames, sys.argv[5] if len(sys.argv) > 5 else "")
    print(f"{shot.stem}: shot {shot}")
    print("\n".join(report))


if __name__ == "__main__":
    main()
