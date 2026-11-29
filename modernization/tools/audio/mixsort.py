"""Sort the audio in a Renegade MIX1 archive into categorized folders and build a catalog.

Usage: python -I mixsort.py <archive> <out_dir> [--dry-run]

Only .wav entries are considered. Each is assigned a category and subcategory from its
file name (first matching rule wins), written unchanged to <out_dir>/<category>/<sub>/,
and listed in catalog.tsv and catalog.html (with players). Voice lines and anything that
matches no rule are left in the archive and listed under 'unsorted' in the catalog only.
"""
import html
import os
import re
import struct
import sys
from collections import Counter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mixlist import read_mix  # noqa: E402

# (category, subcategory, regex on lower-case name). First match wins.
RULES = [
    ("voice", "skip", r"^(m\d\d|mx\d|mz_|e\d\d|s\d\d)|_snd\.wav$|^(female|male)_|^(npc|char)_|^v_"),
    ("infantry", "footsteps", r"(tread|footstep|foot\d|_step|step\d|run(snow|metal|dirt|grass|sand)|walk(snow|metal|dirt)|trooprun|gravel\d?\.wav$)"),
    ("infantry", "movement", r"(rustle|gear|jump|land\d|crouch|prone|breath|cough)"),
    ("vehicle", "hover", r"hover"),
    ("vehicle", "tracked", r"(tank.*(loop|move|idle|engine)|tread.*loop|(loop|move|engine).*tank|apc.*(loop|move|idle|engine)|artillery.*(move|engine))"),
    ("vehicle", "wheeled", r"(hum-?vee.*(loop|move|idle|engine)|buggy|truck|jeep|(loop|move|engine).*(hum|buggy|truck))"),
    ("vehicle", "air", r"(chinook|orca|apache|heli|rotor|a10|aircraft|jet).*|.*(rotor|prop)"),
    ("vehicle", "engine", r"(engine|motor|idle|rev\d|accel|decel|vehicle|veh_)"),
    ("base", "machinery", r"(elev|elec|generator|reactor|refiner|harvest|conveyor|crane|factory|pump|fan\d|vent|servo|hydraulic|machin|turbine)"),
    ("base", "power_comm", r"(comloop|radar|radio|computer|beacon|console|terminal|hum\d|^hum|_hum|humm|buzz|obelisk|tesla|powerplant|power)"),
    ("base", "ambient", r"(^amb|^ambient|ambient|_amb|amb_|ambbtl|ambexplo|loop\d*\.wav$)"),
    ("environment", "wind_water", r"(wind|water|wave|rain|storm|thunder|river|surf|swamp)"),
    ("environment", "creatures", r"(bird|gull|rat\d|insect|bug|frog|dog|wolf|scream\d)"),
]
COMPILED = [(c, s, re.compile(p)) for c, s, p in RULES]


def classify(name):
    n = name.lower()
    if not n.endswith(".wav"):
        return None
    for cat, sub, rx in COMPILED:
        if rx.search(n):
            return cat, sub
    return "unsorted", "unsorted"


def wav_info(blob):
    """Return (format_tag, channels, rate, seconds) from a RIFF/WAVE blob."""
    try:
        if blob[:4] != b"RIFF" or blob[8:12] != b"WAVE":
            return 0, 0, 0, 0.0
        pos = 12
        tag = ch = rate = avg = 0
        frames = None
        data = 0
        while pos + 8 <= len(blob):
            cid = blob[pos:pos + 4]
            (sz,) = struct.unpack_from("<I", blob, pos + 4)
            if cid == b"fmt ":
                tag, ch, rate, avg = struct.unpack_from("<HHII", blob, pos + 8)
            elif cid == b"fact":
                (frames,) = struct.unpack_from("<I", blob, pos + 8)
            elif cid == b"data":
                data = sz
            pos += 8 + sz + (sz & 1)
        if frames is not None and rate:
            secs = frames / rate
        elif avg:
            secs = data / avg
        else:
            secs = 0.0
        return tag, ch, rate, secs
    except Exception:
        return 0, 0, 0, 0.0


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    dry = "--dry-run" in sys.argv
    archive, out = args[0], args[1]
    entries, names = read_mix(archive)
    rows = []
    counts = Counter()
    with open(archive, "rb") as f:
        for i, (crc, off, size) in enumerate(entries):
            name = names[i]
            cls = classify(name)
            if cls is None:
                continue
            cat, sub = cls
            counts[(cat, sub)] += 1
            if cat == "voice" or cat == "unsorted":
                rows.append((cat, sub, name, off, size, 0, 0, 0, 0.0))
                continue
            f.seek(off)
            blob = f.read(size)
            tag, ch, rate, secs = wav_info(blob)
            rows.append((cat, sub, name, off, size, tag, ch, rate, secs))
            if not dry:
                d = os.path.join(out, cat, sub)
                os.makedirs(d, exist_ok=True)
                with open(os.path.join(d, name), "wb") as w:
                    w.write(blob)
    for (cat, sub), n in sorted(counts.items()):
        print("%-12s %-12s %5d" % (cat, sub, n))
    if dry:
        return
    os.makedirs(out, exist_ok=True)
    rows.sort()
    with open(os.path.join(out, "catalog.tsv"), "w", encoding="utf-8") as t:
        t.write("category\tsub\tname\tbytes\tformat\tch\trate\tseconds\n")
        for r in rows:
            t.write("%s\t%s\t%s\t%d\t%d\t%d\t%d\t%.2f\n" % (r[0], r[1], r[2], r[4], r[5], r[6], r[7], r[8]))
    with open(os.path.join(out, "catalog.html"), "w", encoding="utf-8") as h:
        h.write("<!doctype html><meta charset=utf-8><title>Renegade audio catalog</title>"
                "<style>body{font:14px sans-serif;margin:1em}td,th{padding:2px 8px;text-align:left}"
                "tr:nth-child(even){background:#eee}</style>"
                "<input id=q placeholder=filter oninput=\"for(const r of document.querySelectorAll('tbody tr'))"
                "r.hidden=!r.textContent.toLowerCase().includes(this.value.toLowerCase())\">"
                "<table><thead><tr><th>cat<th>sub<th>name<th>sec<th>play</tr></thead><tbody>")
        for r in rows:
            if r[0] in ("voice", "unsorted"):
                continue
            p = "%s/%s/%s" % (r[0], r[1], r[2])
            h.write("<tr><td>%s<td>%s<td>%s<td>%.1f<td><audio controls preload=none src=\"%s\"></audio></tr>"
                    % (r[0], r[1], html.escape(r[2]), r[8], html.escape(p)))
        h.write("</tbody></table>")
    print("wrote", len(rows), "catalog rows to", out)


if __name__ == "__main__":
    main()
