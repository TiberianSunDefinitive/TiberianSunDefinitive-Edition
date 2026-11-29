# Compares the per-frame checksums two instances of a soak run wrote to their debug logs.
#
# Each instance runs with [Benchmark] FrameChecksum=1 in its SPAWN.INI, which logs two kinds of line.
# SIMCRC is written from the lockstep queue once per simulated frame, right after the frame's checksum is
# stored, so it is taken at the same point of the frame on every machine, drawn or not:
#   SIMCRC frame=<n> game=<the checksum the sync check compares> sim=<objects> objs=<n> rng=<next draw>
#           units=<h> credits=<h> power=<h> ore=<h>
# The last four are the part digests the game checksum is folded from (syncparts.h, checksum revision 2),
# and a difference in game is reported with the first part that differs. Older logs have no parts.
# FCRC is written when the window draws the frame, so a copy that is not drawn (no focus) writes none, and
# the draw lands at a different point of the frame than the queue does:
#   FCRC frame=<n> crc=<rendered image> sim=<objects and generator> objs=<n> game=<GameCRC>
# When a log has SIMCRC lines they are compared (game, sim and rng). Logs from older builds only have FCRC,
# and compare on its sim and game values; the rendered-image value is never compared. Two machines in step
# log the same values on every shared frame, and neither log reports an out-of-sync line.
#
# Usage: py -I compare_fcrc.py <log1> <log2> [<log3> ...]
#        py -I compare_fcrc.py --selftest
# Exit status: 0 in step, 1 divergence or out-of-sync report, 2 unusable input.

import re
import sys

FCRC = re.compile(r"FCRC frame=(\d+) crc=([0-9a-fA-F]+) sim=([0-9a-fA-F]+) objs=(\d+) game=([0-9a-fA-F]+)")
SIMCRC = re.compile(r"SIMCRC frame=(\d+) game=([0-9a-fA-F]+) sim=([0-9a-fA-F]+) objs=(\d+) rng=([0-9a-fA-F]+)"
                    r"(?: units=([0-9a-fA-F]+) credits=([0-9a-fA-F]+) power=([0-9a-fA-F]+) ore=([0-9a-fA-F]+))?")
PART_NAMES = ("units", "credits", "power", "ore")
OUT_OF_SYNC = re.compile(r"has gone out of sync on frame (\d+)")


def read_log(lines):
    frames = {}
    simframes = {}
    desyncs = []
    for line in lines:
        m = SIMCRC.search(line)
        if m:
            # The game checksum already covers the generator; the next draw is kept as a second witness.
            parts = tuple(g.lower() for g in m.group(6, 7, 8, 9)) if m.group(6) else None
            simframes[int(m.group(1))] = (m.group(3).lower() + "/" + m.group(5).lower(), m.group(2).lower(), int(m.group(4)), parts)
            continue
        m = FCRC.search(line)
        if m:
            frames[int(m.group(1))] = (m.group(3).lower(), m.group(5).lower(), int(m.group(4)), None)
            continue
        m = OUT_OF_SYNC.search(line)
        if m:
            desyncs.append(int(m.group(1)))
    return (simframes if simframes else frames), desyncs


def compare(logs):
    """logs: list of (name, lines). Returns (ok, report lines)."""
    report = []
    parsed = [(name,) + read_log(lines) for name, lines in logs]
    ok = True
    for name, frames, desyncs in parsed:
        if not frames:
            report.append("%s: no FCRC lines (is [Benchmark] FrameChecksum=1 set?)" % name)
            return False, report
        if desyncs:
            ok = False
            report.append("%s: reports out of sync on frame %d" % (name, desyncs[0]))

    pairs = [(parsed[i], parsed[j]) for i in range(len(parsed)) for j in range(i + 1, len(parsed))]
    for (first_name, first_frames, _), (name, frames, _) in pairs:
        common = sorted(set(first_frames) & set(frames))
        if not common:
            ok = False
            report.append("%s and %s share no frames" % (first_name, name))
            continue
        differing = [f for f in common if first_frames[f][:2] != frames[f][:2]]
        coverage = "%d shared of %d and %d logged" % (len(common), len(first_frames), len(frames))
        if differing:
            ok = False
            frame = differing[0]
            a, b = first_frames[frame], frames[frame]
            what = "game" if a[1] != b[1] else "sim"
            if a[3] and b[3]:
                named = [PART_NAMES[i] for i in range(4) if a[3][i] != b[3][i]]
                if named:
                    what += " (" + ", ".join(named) + ")"
            report.append("%s and %s differ on %d frames (%s); first in %s on frame %d (%s/%s vs %s/%s, objects %d vs %d)" % (
                first_name, name, len(differing), coverage, what, frame, a[0], a[1], b[0], b[1], a[2], b[2]))
        else:
            report.append("%s and %s agree on %d frames (%d to %d; %s)" % (first_name, name, len(common), common[0], common[-1], coverage))
    return ok, report


def selftest():
    def log(rows, extra=()):
        return ["12:00:00 FCRC frame=%d crc=aaaa sim=%s objs=3 game=%s" % (f, s, g) for f, s, g in rows] + list(extra)

    same = [(1, "10", "20"), (2, "11", "21"), (3, "12", "22")]
    ok, _ = compare([("a", log(same)), ("b", log(same))])
    assert ok, "identical logs must agree"

    other = [(1, "10", "20"), (2, "11", "FF"), (3, "12", "22")]
    ok, rep = compare([("a", log(same)), ("b", log(other))])
    assert not ok and "frame 2" in rep[0] and "game" in rep[0], rep

    def parted(rows):
        return ["SIMCRC frame=%d game=%s sim=10 objs=3 rng=1 units=%s credits=%s power=%s ore=%s" % ((f, g) + p) for f, g, p in rows]

    p_same = ("a1", "b1", "c1", "d1")
    ok, rep = compare([("a", parted([(1, "20", p_same), (2, "21", p_same)])), ("b", parted([(1, "20", p_same), (2, "99", ("a1", "b2", "c1", "d2"))]))])
    assert not ok and "game (credits, ore)" in rep[0] and "frame 2" in rep[0], rep
    ok, _ = compare([("a", parted([(1, "20", p_same)])), ("b", parted([(1, "20", p_same)]))])
    assert ok, "logs with parts that match agree"
    ok, rep = compare([("a", parted([(1, "20", p_same)])), ("b", log([(1, "10", "FF")]))])
    assert not ok, "a log without parts still compares on game"

    other = [(1, "10", "20"), (2, "99", "21"), (3, "12", "22")]
    ok, rep = compare([("a", log(same)), ("b", log(other))])
    assert not ok and "sim" in rep[0], rep

    ok, rep = compare([("a", log(same)), ("b", log(same, ["Player X (house 2) has gone out of sync on frame 3"]))])
    assert not ok and "out of sync" in rep[0], rep

    ok, rep = compare([("a", log(same)), ("b", ["nothing"])])
    assert not ok and "no FCRC" in rep[0], rep

    ok, rep = compare([("a", log(same[:2])), ("b", log(same[1:]))])
    assert ok, "logs that overlap on some frames compare on those"

    ok, _ = compare([("a", log(same[:1])), ("b", log(same[2:]))])
    assert not ok, "logs with no frame in common cannot be called in step"
    print("selftest ok")


def main(argv):
    if len(argv) == 2 and argv[1] == "--selftest":
        selftest()
        return 0
    if len(argv) < 3:
        print(__doc__ if __doc__ else "usage: compare_fcrc.py log1 log2 [log3 ...]")
        print("usage: compare_fcrc.py <log1> <log2> [<log3> ...] | --selftest")
        return 2
    logs = []
    for path in argv[1:]:
        try:
            with open(path, "r", errors="replace") as handle:
                logs.append((path, handle.read().splitlines()))
        except OSError as error:
            print("cannot read %s: %s" % (path, error))
            return 2
    ok, report = compare(logs)
    for line in report:
        print(line)
    print("IN STEP" if ok else "DIVERGED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
