"""Check multiplayer weather and existing gas clouds across wind changes."""

import argparse
import re
from pathlib import Path

WIND = ((0, -2), (2, -2), (2, 0), (2, 2), (0, 2), (-2, 2), (-2, 0), (-2, -2))


def read_trace(path):
    weather, gas = {}, {}
    for line in path.read_text(errors="replace").splitlines():
        if "[WXTRACE]" in line:
            row = line.split("[WXTRACE] ")[1]
            fields = dict(item.split("=") for item in row.split())
            frame = int(fields.pop("frame"))
            if frame in weather:
                raise ValueError(f"Repeated weather frame {frame}")
            weather[frame] = {k: int(v) for k, v in fields.items()}
        elif "[GASTRACE]" in line:
            frame, pid, *state = map(int, re.findall(r"-?\d+", line.split("[GASTRACE]")[1]))
            if pid in gas.setdefault(frame, {}):
                raise ValueError(f"Repeated cloud {pid} on frame {frame}")
            gas[frame][pid] = tuple(state)
    return weather, gas


def check(paths, frames):
    weather, gas = read_trace(paths[0])
    if set(weather) != set(range(1, frames + 1)):
        raise ValueError(f"Expected frames 1..{frames}, got {len(weather)} weather records")
    for path in paths[1:]:
        other, clouds = read_trace(path)
        for frame in sorted(weather.keys() | other.keys() | gas.keys() | clouds.keys()):
            if weather.get(frame) != other.get(frame) or gas.get(frame) != clouds.get(frame):
                raise ValueError(f"{path} differs at frame {frame}")

    moves = turns = stopped = 0
    for frame in range(2, frames + 1):
        # Viewdiag runs after Frame increments. The preceding heading drove this step.
        heading = weather[frame - 1]["wind"]
        half = weather[frame - 1].get("gashalf", 2)
        wx, wy = WIND[heading]
        for pid, state in gas.get(frame, {}).items():
            previous = gas.get(frame - 1, {}).get(pid)
            if previous is None:
                continue
            x, y, z, dx, dy, effect, damage = state
            actual = x - previous[0] - dx, y - previous[1] - dy
            if actual != ((wx * effect * half) // 2, (wy * effect * half) // 2):
                # A bridge or map boundary can reject a step before deletion on the next tick.
                if frame < frames and state[:3] == previous[:3] and pid not in gas.get(frame + 1, {}):
                    stopped += 1
                    continue
                raise ValueError(f"Cloud {pid} frame {frame} wind contribution {actual}, heading {heading}")
            moves += 1
            if (damage and effect and pid in gas.get(frame - 2, {})
                    and weather[frame - 2]["wind"] != heading):
                print(f"frame {frame - 1} cloud {pid} wind {WIND[weather[frame - 2]['wind']]} -> {actual}")
                turns += 1
    if not turns:
        raise ValueError("No damaging cloud survived a wind change")
    print(f"{len(paths)} peers matched on {frames} frames, {moves} gas steps, {turns} cloud turns, {stopped} stationary final samples")
    print("Peak weather levels", {k: max(w[k] for w in weather.values()) for k in weather[1] if k != "wind"})


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--frames", type=int, required=True)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    if len(args.logs) < 2:
        parser.error("Provide at least two peer logs")
    check(args.logs, args.frames)
