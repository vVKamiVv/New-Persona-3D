"""Find the values a game keeps by frames: run the same moment at 30 and at 60 updates a second and compare.

    python -I tools/pace_diff.py <session dir> <game file> <step> <refreshes> [<input>] [--watch N] [--every N]
    python -I tools/pace_diff.py --check

Loads <step>'s state of a play_step.py session twice, once as the game runs (an update every other refresh) and once
with an update every refresh (Persona Q's 60 FPS option, or Zakuro's ZAKURO_DOUBLE_VBLANK for Persona Q2, most of which
its option leaves at 30), presses <input> (ZAKURO_INPUT, frames relative to the step's end; press at 0 so both runs
start together) in both, and dumps the memory the game uses every 2 refreshes (--every N: every N, for long runs; each
dump is ~19 MiB).

Both runs start from the same moment, so a value the game keeps by frames goes through at 60 what it goes through at
30 in half the time: its value at 60 at time t is its value at 30 at 2t. That covers counters, animations and moves
that end sooner. A value kept in game time matches at the same t instead. The frame-kept ones are listed, the most
often changing first, with address, view (i32 or f32), how far it moved at 30 and at 60, and its first and last values
at 30. The list is also written to <session dir>/pace_diff.json.

--watch N then runs the 60 run again in the interpreter with ZAKURO_WATCH on the first N and groups them by the
instruction that writes them (with its function, from the build's functions.h, and its callers): where patches go.
--check runs the comparison on made-up values and says whether it sorts them right.
"""

import bisect
import json
import os
import re
import subprocess
import sys
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from play_step import BOOT, CLOCK, library_for, title_of  # noqa: E402

# what the game may use: its own data and its heap, probed for the 1 MiB blocks in use
# the heap's last MiB, under 0x10000000, is the main thread's stack: reused all the time, not state, so left out
SPACE = [(0x00100000, 0x01000000), (0x08000000, 0x07F00000)]
BLOCK = 1 << 20
# a value is frame-kept when matching 30 at twice the time leaves at most this share of the gap at the same time
SCALED = 0.3
# samples a value must change in at 30, so one-off changes don't count
STEADY = 3
# values watched per run, and the accesses a frame the runner lists before it stops listing
WATCH_BATCH = 150
WATCH_SHOWN = 20000


def run(session: Path, game: Path, step: int, end: int, extra: dict, dumps: list[int], ranges, folder: Path) -> str:
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob("zakuro-*"):
        old.unlink()
    env = dict(os.environ)
    env.update(
        ZAKURO_DATA=str((session / "data").resolve()),
        ZAKURO_RASTERIZER="hardware",
        ZAKURO_CLOCK=CLOCK,
        ZAKURO_LOAD=str((session / f"step{step:03}.state").resolve()),
        ZAKURO_RECOMPILED=str(library_for(game).resolve()),
        ZAKURO_DUMP_AT=",".join(map(str, dumps)),
        ZAKURO_DUMP_MEM=";".join(f"{a:#x},{n}" for a, n in ranges),
        ZAKURO_DUMP_MEM_AT="1",
        TMP=str(folder),
        TEMP=str(folder),
        RUST_LOG="warn",
    )
    env.update(extra)
    done = subprocess.run([str(BOOT), str(game.resolve()), str(end + 1)], env=env, capture_output=True, text=True, errors="replace")
    if done.returncode != 0:
        raise RuntimeError(done.stdout[-2000:] + done.stderr[-2000:])
    return done.stdout


def sample(folder: Path, ranges, at: int) -> np.ndarray:
    """the dumped ranges at a frame as one array of u32 words"""
    return np.concatenate([np.fromfile(folder / f"zakuro-dump-0x{a:08X}-{at}.bin", dtype=np.uint32) for a, _ in ranges])


def addresses(ranges) -> np.ndarray:
    return np.concatenate([np.arange(a, a + n, 4, dtype=np.uint64) for a, n in ranges])


def used_ranges(session, game, step, start, folder) -> list[tuple[int, int]]:
    """the 1 MiB blocks of SPACE holding anything at the start, merged"""
    run(session, game, step, start + 1, {}, [start + 1], SPACE, folder)
    blocks = []
    for address, _ in SPACE:
        dump = folder / f"zakuro-dump-0x{address:08X}-{start + 1}.bin"
        data = np.fromfile(dump, dtype=np.uint8).reshape(-1, BLOCK)
        dump.unlink()
        for index in np.nonzero(data.any(axis=1))[0]:
            block = address + int(index) * BLOCK
            if blocks and blocks[-1][0] + blocks[-1][1] == block:
                blocks[-1] = (blocks[-1][0], blocks[-1][1] + BLOCK)
            else:
                blocks.append((block, BLOCK))
    return blocks


def frame_kept(v30: np.ndarray, v60: np.ndarray, where: np.ndarray) -> list[dict]:
    """the frame-kept values among words sampled at the same times in both runs (samples x words, u32), sample j
    taken 2j + 2 refreshes in: v60 at sample k (time 2k + 2) against v30 at time 4k + 4, sample 2k + 1"""
    both = np.concatenate([v30, v60])
    with np.errstate(invalid="ignore", over="ignore"):
        magnitude = np.abs(both.view(np.float32).astype(np.float64))
    floaty = (np.isfinite(magnitude) & ((magnitude == 0) | ((magnitude > 1e-6) & (magnitude < 1e7)))).all(axis=0)
    # pointers into the game's data, its heap, the linear heap (GPU command lists, buffers) and VRAM
    pointer = (
        ((both >= 0x00100000) & (both < 0x00700000))
        | ((both >= 0x08000000) & (both < 0x10000000))
        | ((both >= 0x14000000) & (both < 0x1C000000))
        | ((both >= 0x1F000000) & (both < 0x1F600000))
    ).any(axis=0)

    def numbers(words):
        with np.errstate(invalid="ignore", over="ignore"):
            return np.where(floaty, np.nan_to_num(words.view(np.float32).astype(np.float64)), words.view(np.int32).astype(np.float64))

    n30, n60 = numbers(v30), numbers(v60)
    k = np.arange((len(v30) - 1) // 2)
    same = np.abs(n60[k] - n30[k]).mean(axis=0)
    scaled = np.abs(n60[k] - n30[2 * k + 1]).mean(axis=0)
    changes = (np.diff(n30, axis=0) != 0).sum(axis=0)
    path30, path60 = np.abs(np.diff(n30, axis=0)).sum(axis=0), np.abs(np.diff(n60, axis=0)).sum(axis=0)
    keep = (same > 0) & (scaled <= SCALED * same) & (changes >= STEADY) & ~pointer
    found = []
    for i in sorted(np.nonzero(keep)[0], key=lambda i: (-changes[i], int(where[i]))):
        number = float if floaty[i] else int
        found.append({
            "address": f"0x{int(where[i]):08X}", "view": "f32" if floaty[i] else "i32", "changes": int(changes[i]),
            "path30": round(float(path30[i]), 4), "path60": round(float(path60[i]), 4),
            "first": number(n30[0, i]), "last": number(n30[-1, i]),
        })
    return found


def check() -> None:
    """made-up runs: a counter and a step that ends sooner are frame-kept, a clock-kept value and noise aren't"""
    samples = 40
    t30 = np.arange(samples) * 2 + 2  # refreshes in, an update every other one at 30, every one at 60
    counter30, counter60 = 100 + t30 // 2, 100 + t30
    step30 = np.minimum(t30 / 32, 1).astype(np.float32)  # a move of 16 updates
    step60 = np.minimum(t30 / 16, 1).astype(np.float32)
    clock = (t30 * 0.25).astype(np.float32)
    noise30, noise60 = np.random.default_rng(1).integers(0, 1 << 30, (2, samples))
    v30 = np.stack([counter30.astype(np.uint32), step30.view(np.uint32), clock.view(np.uint32), noise30.astype(np.uint32)], axis=1)
    v60 = np.stack([counter60.astype(np.uint32), step60.view(np.uint32), clock.view(np.uint32), noise60.astype(np.uint32)], axis=1)
    found = [f["address"] for f in frame_kept(v30, v60, np.arange(4, dtype=np.uint64) * 4)]
    assert found == ["0x00000000", "0x00000004"], found
    # a counter at 0x10 read then written each update, a matrix entry at 0x20 set then added to in the same update
    line = "watch frame {}: 0x{:08X} 4 {} by pc 0x{:08X} lr 0x0 thread 1"
    report = []
    for refresh in (1, 2, 3):
        report += [line.format(refresh, 0x10, "read 0x1", 0x1004), line.format(refresh, 0x10, "0x1 -> 0x2", 0x1008),
                   line.format(refresh, 0x20, "0x1 -> 0x2", 0x2004), line.format(refresh, 0x20, "read 0x2", 0x2008),
                   line.format(refresh, 0x20, "0x2 -> 0x3", 0x200C)]
    _, updates = parse_watch(report, [0x1000, 0x2000])
    assert updates["0x00000010"] == [3, 3] and updates["0x00000020"] == [0, 6], dict(updates)
    print("check passed: counter and step found, clock and noise left out, a counter is a root, a rebuilt value isn't")


def watch(session, game, step, end, script, found, folder, starts) -> dict:
    """the instructions writing each found value in the 60 run, from the interpreter, and per value how many of its
    writes came from a function that read the value it had from an earlier update (a value updated from itself: a
    root). A value rebuilt each update in place (set, then added to) reads only this update's value: not a root"""
    report = []
    batches = [found[at:at + WATCH_BATCH] for at in range(0, len(found), WATCH_BATCH)]
    while batches:
        batch = batches.pop()
        ranges = ";".join(f"{f['address'][2:]},4" for f in batch)
        # the interpreter runs no overrides, so vblanks are doubled here for every game
        extra = {"ZAKURO_DOUBLE_VBLANK": "1", "ZAKURO_WATCH": ranges, "ZAKURO_WATCH_READS": "1",
                 "ZAKURO_WATCH_SHOWN": str(WATCH_SHOWN), "ZAKURO_INPUT": script}
        lines = run(session, game, step, end, extra, [end], [(0x00100000, 4)], folder).splitlines()
        if not any("more accesses not shown" in line for line in lines):
            report += lines
        elif len(batch) > 1:
            # values used many times an update filled a frame's list: watch them in halves
            batches += [batch[: len(batch) // 2], batch[len(batch) // 2 :]]
        else:
            # one value used more than the runner lists a frame: the accesses it lists still name its writers
            batch[0]["hot"] = True
            report += lines
    for leftover in folder.glob("zakuro-*"):
        leftover.unlink()
    return parse_watch(report, starts)


def parse_watch(report: list[str], starts: list[int]) -> tuple[dict, dict]:
    """per value the instructions writing it, and how many of its writes were updates from itself, of all"""
    writers = defaultdict(Counter)
    # per value: the functions that read it while it held an earlier update's value, the refresh of its last write,
    # and its writes (from such a function, all)
    readers = defaultdict(set)
    written = {}
    updates = defaultdict(lambda: [0, 0])
    for line in report:
        # watch frame F: 0xADDR LEN 0xOLD -> 0xNEW by pc 0xPC lr 0xLR thread T
        # watch frame F: 0xADDR LEN read 0xVALUE by pc 0xPC lr 0xLR thread T
        words = line.split()
        if not line.startswith("watch frame") or "pc" not in words:
            continue
        at = words.index("pc")
        address, pc = f"0x{int(words[3], 16) & ~3:08X}", int(words[at + 1], 16)
        function, refresh = function_of(starts, pc), int(words[2].rstrip(":"))
        if words[5] == "read":
            # at 60 Hz the game updates once a refresh
            if written.get(address, -1) < refresh:
                readers[address].add(function)
            continue
        writers[address][f"pc {words[at + 1]} lr {words[at + 3]}"] += 1
        updates[address][0] += function in readers[address]
        updates[address][1] += 1
        readers[address].clear()
        written[address] = refresh
    return writers, updates


def function_starts(game: Path) -> list[int]:
    """where each function 3dsrecomp found starts, from functions.h beside the game's library, empty without it"""
    listing = library_for(game).parent / "functions.h"
    if not listing.exists():
        return []
    return sorted({int(start, 16) for start in re.findall(r"\b[ft]_([0-9A-F]{8})\(", listing.read_text())})


def function_of(starts: list[int], pc: int) -> str:
    at = bisect.bisect_right(starts, pc) - 1
    return f"0x{starts[at]:08X}" if at >= 0 else "?"


def main() -> None:
    if "--check" in sys.argv:
        check()
        return
    options, args, words = {"--watch": 0, "--every": 2}, [], iter(sys.argv[1:])
    for word in words:
        if word in options:
            options[word] = int(next(words))
        else:
            args.append(word)
    shown, every = options["--watch"], options["--every"]
    if len(args) < 4:
        sys.exit(__doc__)
    session, game, step, refreshes = Path(args[0]), Path(args[1]), int(args[2]), int(args[3])
    relative = args[4] if len(args) > 4 else ""
    start = json.loads((session / "steps.json").read_text())[step]["end"]
    script = ",".join(f"{start + int(at)}:{buttons}" for at, buttons in (e.split(":", 1) for e in relative.split(",") if e))
    folder = session / "pace"
    ranges = used_ranges(session, game, step, start, folder)
    print(f"{sum(n for _, n in ranges) >> 20} MiB in use: " + ", ".join(f"{a:#010x}+{n >> 20}M" for a, n in ranges))
    # the test pairs sample k at 60 with sample 2k + 1 at 30, which holds for any spacing
    dumps = list(range(start + every, start + refreshes + 1, every))
    runs = {"30": folder / "30", "60": folder / "60"}
    # with vblanks doubled too, the option would give two updates a refresh
    sixty = {"ZAKURO_ENHANCE": "60 FPS"} if title_of(game) == 0x0004000000123400 else {"ZAKURO_DOUBLE_VBLANK": "1"}
    for name, extra in (("30", {}), ("60", sixty)):
        run(session, game, step, dumps[-1], dict(extra, ZAKURO_INPUT=script), dumps, ranges, runs[name])
    # only the words that change in either run, the rest can't be frame-kept and would need gigabytes
    changing = None
    for name in runs:
        first = sample(runs[name], ranges, dumps[0])
        mask = first != sample(runs[name], ranges, dumps[1])
        for at in dumps[2:]:
            mask |= first != sample(runs[name], ranges, at)
        changing = mask if changing is None else changing | mask
    series = {name: np.stack([sample(runs[name], ranges, at)[changing] for at in dumps]) for name in runs}
    for name in runs:
        for dump in runs[name].glob("zakuro-*"):
            dump.unlink()
    found = frame_kept(series["30"], series["60"], addresses(ranges)[changing])
    print(f"{int(changing.sum())} values change, {len(found)} of them run on frames "
          f"({len(dumps)} samples over {refreshes} refreshes)")
    for f in found[:40]:
        print(f"{f['address']} {f['view']} changed {f['changes']:>3} times, moved {f['path30']} at 30 and "
              f"{f['path60']} at 60, {f['first']} -> {f['last']}")
    if shown:
        starts = function_starts(game)
        writers, updates = watch(session, game, step, dumps[-1], script, found[:shown], folder, starts)
        # roots: values most of whose writes come from a function that read them first, by that function
        roots, derived = defaultdict(list), Counter()
        for f in found[:shown]:
            f["writers"] = dict(writers.get(f["address"], {}))
            from_itself, writes = updates.get(f["address"], (0, 0))
            f["root"] = writes > 0 and from_itself * 2 >= writes
            for writer in f["writers"]:
                function = function_of(starts, int(writer.split()[1], 16))
                (roots[function].append((writer, f)) if f["root"] else derived.update([function]))
        print(f"{sum(f['root'] for f in found[:shown])} of {min(shown, len(found))} values are roots, updated from "
              f"themselves, in {len(roots)} functions (where patches go):")
        for function, values in sorted(roots.items(), key=lambda item: -len(item[1])):
            instructions = Counter(writer.split(" lr ")[0] for writer, _ in values)
            callers = Counter(writer.split(" lr ")[1] for writer, _ in values)
            examples = "; ".join(f"{f['address']} {f['view']} {f['first']} -> {f['last']}" for _, f in values[:2])
            print(f"{function}: {len({f['address'] for _, f in values})} values by "
                  f"{', '.join(pc.split()[1] for pc, _ in instructions.most_common(3))}, called from "
                  f"{', '.join(lr for lr, _ in callers.most_common(2))}; e.g. {examples}")
        print(f"the other values are recomputed from those, written in {len(derived)} functions, most by: "
              + ", ".join(f"{function} ({count})" for function, count in derived.most_common(6)))
    (session / "pace_diff.json").write_text(json.dumps(found, indent=1))


if __name__ == "__main__":
    main()
