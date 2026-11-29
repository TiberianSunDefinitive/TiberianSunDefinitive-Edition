# Compares two or more SYNC_*.LOG out-of-sync reports and names where the machines first differ.
#
# The first report is the reference. For each other report the tool prints:
#   - the first fingerprint frame (every 32 frames) where the mode clock, the random generator cursors,
#     a heap checksum or a house figure differ, and what differed;
#   - in the object tables the reports end with, the first object whose running checksum differs;
#   - the first frame in the checksum parts list (SYNCPARTS lines, newest checksum revision) where units,
#     credits, power or ore differ, which names the part that diverged first;
#   - for each recorder section, the first differing entry within 32 frames before that fingerprint.
# A report from before the fingerprint ring existed is compared on its object tables only.
#
# Usage: py -I syncdiff.py [--json] <log1> <log2> [<log3> ...]
#        py -I syncdiff.py --selftest
# Exit status: 0 no difference found, 1 a difference found, 2 unusable input.

import json
import re
import sys

FP = re.compile(r"^FP frame=(-?\d+) clock=(-?\d+) rng=(-?\d+),(-?\d+) heaps=(\d+) houses=(\d+)(?: ore=(-?\d+) strength=(-?\d+),(-?\d+),(-?\d+),(-?\d+))?")
FPH = re.compile(r"^FPH frame=(-?\d+) heap=(\S+) count=(\d+) crc=([0-9a-fA-F]+)")
FPO = re.compile(r"^FPO frame=(-?\d+) house=(\d+) credits=(-?\d+) power=(-?\d+) drain=(-?\d+) kills=(-?\d+) losses=(-?\d+)")
PARTS = re.compile(r"^SYNCPARTS frame=(-?\d+) units=([0-9a-fA-F]+) credits=([0-9a-fA-F]+) power=([0-9a-fA-F]+) ore=([0-9a-fA-F]+)")
PART_NAMES = ("units", "credits", "power", "ore")
TABLE = re.compile(r"^--- (\S+) ---$")
ROW = re.compile(r"^(\d+)\s+ID:(-?\d+)\s+([0-9a-fA-F]{8})\s*$")
SECTION = re.compile(r"^----- (.+?) -----$")
EVENT_LINE = re.compile(r"^F(\d+)\s+(.*)$")
RECORDER = ("Random draws", "Facing assignments", "Target assignments", "Mission orders", "Animation creations")


def parse(lines):
    prints = {}
    parts = {}
    tables = {}
    sections = {}
    heap = None
    section = None
    for line in lines:
        line = line.rstrip("\r\n")
        m = FP.match(line)
        if m:
            frame = int(m.group(1))
            prints[frame] = {"clock": int(m.group(2)), "rng": (int(m.group(3)), int(m.group(4))), "heaps": {}, "houses": {},
                                  "totals": m.group(7, 8, 9, 10, 11)}
            continue
        m = FPH.match(line)
        if m and int(m.group(1)) in prints:
            prints[int(m.group(1))]["heaps"][m.group(2)] = (int(m.group(3)), m.group(4).lower())
            continue
        m = FPO.match(line)
        if m and int(m.group(1)) in prints:
            prints[int(m.group(1))]["houses"][int(m.group(2))] = tuple(int(m.group(i)) for i in range(3, 8))
            continue
        m = PARTS.match(line)
        if m:
            parts[int(m.group(1))] = tuple(x.lower() for x in m.group(2, 3, 4, 5))
            continue
        m = TABLE.match(line)
        if m:
            heap = m.group(1)
            tables[heap] = []
            continue
        m = SECTION.match(line)
        if m:
            heap = None
            section = m.group(1).split(" (")[0]
            if section in RECORDER:
                sections[section] = []
            continue
        m = ROW.match(line)
        if m and heap is not None:
            tables[heap].append((int(m.group(2)), m.group(3).lower()))
            continue
        m = EVENT_LINE.match(line)
        if m and section in sections:
            sections[section].append((int(m.group(1)), line))
    return {"prints": prints, "tables": tables, "sections": sections, "parts": parts}


def first_parts_difference(a, b):
    """The earliest frame both reports hold checksum parts for where a part differs, and the names of the parts."""
    pa, pb = a.get("parts", {}), b.get("parts", {})
    for frame in sorted(set(pa) & set(pb)):
        named = [PART_NAMES[i] for i in range(4) if pa[frame][i] != pb[frame][i]]
        if named:
            return frame, named
    return None


def first_print_difference(a, b):
    for frame in sorted(set(a["prints"]) & set(b["prints"])):
        pa, pb = a["prints"][frame], b["prints"][frame]
        if pa["clock"] != pb["clock"]:
            return frame, "clock", "mode clock %d vs %d ms" % (pa["clock"], pb["clock"])
        if pa["totals"] != pb["totals"] and None not in pa["totals"] + pb["totals"]:
            return frame, "totals", "ore and strength sums (units, infantry, buildings, aircraft) %s vs %s" % (
                pa["totals"], pb["totals"])
        if pa["rng"] != pb["rng"]:
            return frame, "rng", "generator cursors %s vs %s" % (pa["rng"], pb["rng"])
        for name in sorted(set(pa["heaps"]) | set(pb["heaps"])):
            if pa["heaps"].get(name) != pb["heaps"].get(name):
                return frame, "heap " + name, "%s vs %s (count, checksum)" % (pa["heaps"].get(name), pb["heaps"].get(name))
        for house in sorted(set(pa["houses"]) | set(pb["houses"])):
            if pa["houses"].get(house) != pb["houses"].get(house):
                return frame, "house %d" % house, "credits/power/drain/kills/losses %s vs %s" % (
                    pa["houses"].get(house), pb["houses"].get(house))
    return None


def first_object_difference(a, b):
    found = []
    for heap in a["tables"]:
        if heap not in b["tables"]:
            continue
        ra, rb = a["tables"][heap], b["tables"][heap]
        for index in range(min(len(ra), len(rb))):
            if ra[index] != rb[index]:
                found.append((heap, index, ra[index], rb[index]))
                break
        else:
            if len(ra) != len(rb):
                found.append((heap, min(len(ra), len(rb)), None, None))
    return found


def first_recorder_difference(a, b, frame):
    found = {}
    low = frame - 32
    for section in RECORDER:
        la = [l for f, l in reversed(a["sections"].get(section, [])) if low <= f <= frame]
        lb = [l for f, l in reversed(b["sections"].get(section, [])) if low <= f <= frame]
        for index in range(max(len(la), len(lb))):
            x = la[index] if index < len(la) else None
            y = lb[index] if index < len(lb) else None
            if x != y:
                found[section] = (x, y)
                break
    return found


def compare(logs):
    reference_name, reference = logs[0]
    results = []
    for name, other in logs[1:]:
        entry = {"reference": reference_name, "other": name}
        diff = first_print_difference(reference, other)
        if diff:
            entry["frame"], entry["what"], entry["detail"] = diff
            entry["recorder"] = first_recorder_difference(reference, other, diff[0])
        found = first_parts_difference(reference, other)
        entry["parts"] = {"frame": found[0], "names": found[1]} if found else None
        entry["objects"] = [{"heap": h, "row": i, "reference": x, "other": y} for h, i, x, y in first_object_difference(reference, other)]
        entry["differs"] = bool(diff or entry["objects"] or found)
        results.append(entry)
    return results


def render(results):
    out = []
    for entry in results:
        out.append("%s vs %s" % (entry["reference"], entry["other"]))
        if entry.get("parts"):
            out.append("  first checksum part difference: frame %d, %s" % (entry["parts"]["frame"], ", ".join(entry["parts"]["names"])))
        if "frame" in entry:
            out.append("  first fingerprint difference: frame %d, %s: %s" % (entry["frame"], entry["what"], entry["detail"]))
            for section, (x, y) in entry.get("recorder", {}).items():
                out.append("  %s: %s | %s" % (section, x if x else "(none)", y if y else "(none)"))
        else:
            out.append("  no fingerprint difference found")
        for obj in entry["objects"]:
            if obj["reference"] is None:
                out.append("  heap %s: tables differ in length from row %d" % (obj["heap"], obj["row"]))
            else:
                out.append("  heap %s row %d: object ID %d crc %s vs object ID %d crc %s" % (
                    obj["heap"], obj["row"], obj["reference"][0], obj["reference"][1], obj["other"][0], obj["other"][1]))
        if not entry["differs"]:
            out.append("  no difference found")
    return out


def selftest():
    def report(heaps, rng=(5, 7), clock=1000, ore=50, rows=None, random_line="F96        S1  i1=  5 i2=  7  val=0000abcd  caller  x"):
        lines = ["TS Sync", "", "----- Fingerprint ring (newest first, every 32 frames) -----"]
        lines.append("FP frame=96 clock=%d rng=%d,%d heaps=%d houses=1 ore=%d strength=1,2,3,4" % ((clock,) + rng + (len(heaps), ore)))
        for name, (count, crc) in heaps.items():
            lines.append("FPH frame=96 heap=%s count=%d crc=%s" % (name, count, crc))
        lines.append("FPO frame=96 house=0 credits=100 power=10 drain=5 kills=0 losses=0")
        lines.append("")
        lines.append("----- Random draws (newest first) -----")
        lines.append(random_line)
        lines.append("")
        lines.append("----- Heap checksums -----")
        lines.append("--- Units ---")
        for index, (oid, crc) in enumerate(rows or [(10, "00000001"), (11, "00000002")]):
            lines.append("%05d  ID:%-8d  %s" % (index, oid, crc))
        return parse(lines)

    heaps = {"Units": (2, "aaaaaaaa"), "Infantry": (0, "00000000")}
    same = report(heaps)
    r = compare([("a", same), ("b", report(heaps))])
    assert not r[0]["differs"], r

    r = compare([("a", same), ("b", report({"Units": (2, "aaaaaaab"), "Infantry": (0, "00000000")}))])
    assert r[0]["frame"] == 96 and r[0]["what"] == "heap Units", r

    r = compare([("a", same), ("b", report(heaps, rng=(5, 8)))])
    assert r[0]["what"] == "rng", r

    r = compare([("a", same), ("b", report(heaps, ore=51))])
    assert r[0]["what"] == "totals", r

    r = compare([("a", same), ("b", report(heaps, clock=1001))])
    assert r[0]["what"] == "clock", r

    r = compare([("a", same), ("b", report(heaps, rows=[(10, "00000001"), (11, "00000099")]))])
    assert r[0]["differs"] and r[0]["objects"][0]["row"] == 1 and r[0]["objects"][0]["reference"][0] == 11, r

    r = compare([("a", same), ("b", report({"Units": (3, "aaaaaaaa"), "Infantry": (0, "00000000")},
                                           random_line="F96        S1  i1=  5 i2=  7  val=0000ffff  caller  x"))])
    assert "Random draws" in r[0]["recorder"], r
    assert render(r), "render must produce text"

    def with_parts(rows):
        return parse(["SYNCPARTS frame=%d units=%s credits=%s power=%s ore=%s" % ((f,) + p) for f, p in rows])

    ok_parts = ("a1", "b1", "c1", "d1")
    r = compare([("a", with_parts([(10, ok_parts), (11, ok_parts)])), ("b", with_parts([(11, ("a1", "b9", "c1", "d1")), (12, ok_parts)]))])
    assert r[0]["parts"] == {"frame": 11, "names": ["credits"]} and r[0]["differs"], r
    assert "credits" in render(r)[1], render(r)
    r = compare([("a", with_parts([(10, ok_parts)])), ("b", with_parts([(10, ok_parts)]))])
    assert r[0]["parts"] is None and not r[0]["differs"], r

    r = compare([("a", same), ("b", parse(["no fingerprints here"]))])
    assert not r[0]["differs"], "a report with nothing to compare names no difference"
    print("selftest ok")


def main(argv):
    args = argv[1:]
    if args == ["--selftest"]:
        selftest()
        return 0
    as_json = False
    if args and args[0] == "--json":
        as_json = True
        args = args[1:]
    if len(args) < 2:
        print("usage: syncdiff.py [--json] <log1> <log2> [<log3> ...] | --selftest")
        return 2
    logs = []
    for path in args:
        try:
            with open(path, "r", errors="replace") as handle:
                logs.append((path, parse(handle.read().splitlines())))
        except OSError as error:
            print("cannot read %s: %s" % (path, error))
            return 2
    results = compare(logs)
    if as_json:
        print(json.dumps(results))
    else:
        print("\n".join(render(results)))
    return 1 if any(r["differs"] for r in results) else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
