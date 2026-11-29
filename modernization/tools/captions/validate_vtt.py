"""Check every Captions/en/*.vtt: WEBVTT header, well-formed cues, at most 2 lines of 42 characters,
increasing non-overlapping times inside the movie, reading speed. Prints a summary and any problems."""
import glob, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
man = {m["name"]: m for m in load_manifest()}
T = re.compile(r"^(\d\d):(\d\d):(\d\d)\.(\d\d\d) --> (\d\d):(\d\d):(\d\d)\.(\d\d\d)$")
tot_cues = 0; tot_files = 0; bad = []; cps_all = []; dur_all = []
for p in sorted(glob.glob(os.path.join(OUT, "*.vtt"))):
    n = os.path.basename(p)[:-4]
    txt = open(p, encoding="utf-8").read()
    if not txt.startswith("WEBVTT\n"):
        bad.append(f"{n}: no header")
    blocks = [b for b in re.split(r"\n\n+", txt.strip()) if b.strip() and b.strip() != "WEBVTT"]
    prev_end = -1
    tot_files += 1
    for b in blocks:
        lines = b.split("\n")
        m = T.match(lines[0])
        if not m:
            bad.append(f"{n}: bad time line {lines[0]!r}"); continue
        g = list(map(int, m.groups()))
        s = g[0] * 3600 + g[1] * 60 + g[2] + g[3] / 1000
        e = g[4] * 3600 + g[5] * 60 + g[6] + g[7] / 1000
        body = lines[1:]
        plain = [re.sub(r"</?v[^>]*>|<[^>]+>", "", l) for l in body]
        tot_cues += 1
        if len(body) > 2 or len(body) < 1:
            bad.append(f"{n} {lines[0][:12]}: {len(body)} lines")
        if any(len(l) > 42 for l in plain):
            bad.append(f"{n} {lines[0][:12]}: line over 42 chars {plain}")
        if e <= s or s < prev_end - 0.001:
            bad.append(f"{n} {lines[0][:12]}: times out of order")
        if e > man[n]["duration"] + 0.05:
            bad.append(f"{n} {lines[0][:12]}: ends after the movie")
        prev_end = e
        chars = len(" ".join(plain))
        cps_all.append(chars / (e - s)); dur_all.append(e - s)
import statistics
print(f"{tot_files} files, {tot_cues} cues, median {statistics.median(cps_all):.1f} cps, max {max(cps_all):.1f} cps, cue length median {statistics.median(dur_all):.1f}s min {min(dur_all):.2f}s max {max(dur_all):.1f}s")
print("over 20 cps:", sum(1 for c in cps_all if c > 20), " over 24 cps:", sum(1 for c in cps_all if c > 24))
print("problems:", len(bad)); print("\n".join(bad[:40]))
