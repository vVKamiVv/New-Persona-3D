"""Explore a Persona Q or Q2 labyrinth floor depth first until something happens.

    python -I tools/explore.py <session dir> <game file> [<max actions>]

Continues from the session's last step (see play_step.py). After every press it reads the party's tile and facing
from the game's memory, so it knows a step from a bump, remembers walls in <session dir>/map.json across runs, and
walks to the nearest tile it has not stood on. A bump is checked once with A, as doors open with it. It stops,
saying why, when a turn does not register (a dialogue, battle or menu holds the input), when the floor changes,
when the party is moved somewhere it did not walk, or when nothing is left to explore.

Both games keep the party's place in a block of floor (u8), _, x (u8), y (u8), and at +10 the facing: 0 north,
2 east, 1 south, 3 west. Persona Q (USA) has it in its data at 0x005B404C; Persona Q2 (USA) on the heap at
0x0837B79C, found in the first labyrinth of a new game (if it moves, the explorer stops on the first read that does
not follow its steps).
"""

import json
import sys
from collections import deque
from pathlib import Path

# python -I leaves the script's own folder off the path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from play_step import step, title_of  # noqa: E402

# title id -> (address, length) of the place block
PLACES = {0x0004000000123400: (0x005B404C, 12), 0x00040000001D7100: (0x0837B79C, 12)}
# frames per action: enough for a step or a turn to finish
ACTION = 45
CLOCKWISE = [0, 2, 1, 3]
AHEAD = {0: (0, -1), 2: (1, 0), 1: (0, 1), 3: (-1, 0)}


def read(memory: bytes) -> tuple[int, int, int, int]:
    """floor, x, y, facing"""
    return memory[0], memory[2], memory[3], memory[10]


class Stop(Exception):
    pass


def main() -> None:
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    session, game = Path(sys.argv[1]), Path(sys.argv[2])
    budget = int(sys.argv[3]) if len(sys.argv) > 3 else 300
    place = PLACES[title_of(game)]
    map_file = session / "map.json"
    known = json.loads(map_file.read_text()) if map_file.exists() else {}

    _, _, memory = step(session, game, "last", 1, peek=place)
    floor, x, y, facing = read(memory)
    # outside a labyrinth (a scene, a menu) the block is cleared: 255,255 and no facing
    if facing not in CLOCKWISE:
        sys.exit(f"not walking a labyrinth (floor {floor} at {x},{y} facing {facing}): look at the last step")
    level = known.setdefault(str(floor), {"visited": [], "walls": [], "links": []})
    visited = {tuple(t) for t in level["visited"]} | {(x, y)}
    walls = {tuple(w) for w in level["walls"]}
    # passages longer than a step, a door: (x, y, facing) -> where they lead
    links = {tuple(k): tuple(v) for k, v in level.get("links", [])}
    actions = 0

    def save() -> None:
        level["visited"], level["walls"] = sorted(visited), sorted(walls)
        level["links"] = sorted([list(k), list(v)] for k, v in links.items())
        map_file.write_text(json.dumps(known))

    def press(button: str) -> tuple[int, int]:
        """presses button and follows where the party went: returns how far it moved, as dx, dy"""
        nonlocal actions, x, y, facing
        actions += 1
        # a door takes a while to open and walk through
        frames = ACTION * 3 if button == "A" else ACTION
        shot, report, memory = step(session, game, "last", frames, f"0:{button}", peek=place)
        if any(line.startswith("fatal") for line in report):
            raise Stop(f"fatal error at {shot.name}: {report}")
        now_floor, nx, ny, now_facing = read(memory)
        print(f"{shot.stem} {button:<5} floor {now_floor} at {nx},{ny} facing {now_facing}", flush=True)
        if now_floor != floor:
            raise Stop(f"the floor changed to {now_floor} at {shot.name}")
        moved = (nx - x, ny - y)
        if moved != (0, 0):
            dx, dy = AHEAD[facing]
            if moved not in ((dx, dy), (2 * dx, 2 * dy)):
                x, y = nx, ny
                visited.add((x, y))
                raise Stop(f"moved to {nx},{ny}, not where it walked: an event or a warp, at {shot.name}")
            if moved == (2 * dx, 2 * dy):
                links[(x, y, facing)] = (nx, ny)
            x, y = nx, ny
            visited.add((x, y))
        if button == "UP" and now_facing != facing:
            raise Stop(f"the facing changed by itself: an event, at {shot.name}")
        facing = now_facing
        return moved

    def face(direction: int) -> None:
        while facing != direction:
            before = facing
            turns = (CLOCKWISE.index(direction) - CLOCKWISE.index(facing)) % 4
            press("RIGHT" if turns <= 2 else "LEFT")
            if facing == before:
                raise Stop("a turn did not register: something holds the input, look at the last step")

    def forward() -> bool:
        """a step ahead, or through a door; marks a wall when there is neither"""
        start = (x, y, facing)
        for button in ("UP", "A", "UP"):
            if press(button) != (0, 0) and (x, y) != start[:2]:
                return True
        walls.add(start)
        return False

    def route() -> list[int] | None:
        """directions to the nearest tile not stood on, through known open ground"""
        seen, queue = {(x, y)}, deque([((x, y), [])])
        while queue:
            (cx, cy), path = queue.popleft()
            for direction in CLOCKWISE:
                if (cx, cy, direction) in walls:
                    continue
                dx, dy = AHEAD[direction]
                tile = links.get((cx, cy, direction), (cx + dx, cy + dy))
                if tile in seen:
                    continue
                if tile not in visited:
                    return path + [direction]
                seen.add(tile)
                queue.append((tile, path + [direction]))
        return None

    try:
        while actions < budget:
            path = route()
            if path is None:
                raise Stop(f"floor {floor} explored: {len(visited)} tiles, nothing left to reach")
            for direction in path:
                face(direction)
                if not forward():
                    break
        print(f"{actions} actions, {len(visited)} tiles seen, nothing happened")
    except Stop as why:
        print(why)
    finally:
        save()


if __name__ == "__main__":
    main()
