"""Step 4: build WebVTT files from the proofread cue sources.

  python -I build_vtt.py [--force] [NAME ...]

The caption files have been edited in the review tool since they were built, and the proof sources do not hold
those edits. So a file whose content differs from the rebuild is kept, and so is a file the sources say has no
speech; the run lists them. --force overwrites or deletes them, losing the review edits.

Reads src/<NAME>.txt (format: see make_source.py), splits each utterance into cues of at most two
lines of 42 characters, spreads the time over the pieces by length, raises short cues up to a
reading speed of 17 characters per second where there is silence to use, and writes
Captions/en/<NAME>.vtt. A source with no cue lines writes no file (nothing is said in that movie).
Collects the "##" review notes into _work/review.json for REVIEW.md, and prints checks.
"""
import glob
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *

PROOF = os.path.join(TOOLS, "proof")     # proofread cue sources: bundles of "@@ NAME" sections
MAXLINE = 42
MAXCUE = 76
CPS = 17.0
MINDUR = 0.9
MAXDUR = 7.0
GAP = 0.04
TAIL = 0.30           # hold a cue this long after the voice stops if the next cue is later
ABBREV = r"\b(Dr|Mr|Mrs|Ms|Lt|St|Gen)\.$"   # a title: never end a cue, clause or line on it


def ts(t):
    t = max(0.0, t)
    ms = int(round(t * 1000))
    h, ms = divmod(ms, 3600000)
    m, ms = divmod(ms, 60000)
    s, ms = divmod(ms, 1000)
    return f"{h:02d}:{m:02d}:{s:02d}.{ms:03d}"


def load_bundles():
    """{NAME: [(path, lineno, text)]} from every proof/*.txt; a line '@@ NAME' starts a movie."""
    out = {}
    for path in sorted(glob.glob(os.path.join(PROOF, "*.txt"))):
        cur = None
        for n, raw in enumerate(open(path, encoding="utf-8"), 1):
            line = raw.rstrip("\n")
            if line.startswith("@@"):
                cur = line[2:].split()[0]
                out.setdefault(cur, [])
            elif cur:
                out[cur].append((path, n, line))
    return out


def parse(lines):
    utts = []
    for path, n, line in lines:
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        note = None
        if "##" in line:
            line, note = line.split("##", 1)
            note = note.strip()
        parts = [p.strip() for p in line.split("|", 2)]
        if len(parts) != 3:
            raise ValueError(f"{path}:{n}: expected 'start end | speaker | text'")
        se = parts[0].split()
        utts.append(dict(start=float(se[0]), end=float(se[1]), speaker=parts[1], text=parts[2], note=note, line=n))
    utts.sort(key=lambda u: u["start"])
    return utts


def sentences(text):
    out = []
    for s in re.split(r"(?<=[.?!\u2026])\s+(?=[\"'(\[]?[A-Z0-9\[])", text.strip()):
        if not s:
            continue
        # "Dr. Boudreau" is one name, not a sentence end.
        if out and re.search(ABBREV, out[-1]):
            out[-1] += " " + s
        else:
            out.append(s)
    return out


def clauses(s):
    """Split an over-long sentence into pieces of at most MAXCUE characters, at punctuation first,
    then before a conjunction, then at the space nearest the middle."""
    if len(s) <= MAXCUE:
        return [s]
    best = None
    for m in re.finditer(r"\s+", s):
        a, b = s[:m.start()], s[m.end():]
        if len(a) < 10 or len(b) < 10 or re.search(ABBREV, a):
            continue
        score = abs(len(a) - len(b))
        if a.endswith((",", ";", ":", "\u2014", "-", ".", "?", "!")):
            score -= 25
        elif re.match(r"(and|but|or|that|which|because|so)\b", b, re.I):
            score -= 10
        if best is None or score < best[0]:
            best = (score, a, b)
    if best is None:
        return [s]
    return clauses(best[1].strip()) + clauses(best[2].strip())


def wrap(text):
    """One or two lines, each at most MAXLINE characters, balanced, broken after punctuation if possible."""
    if len(text) <= MAXLINE:
        return text
    best = None
    for m in re.finditer(r"\s+", text):
        a, b = text[:m.start()], text[m.end():]
        if len(a) > MAXLINE or len(b) > MAXLINE or re.search(ABBREV, a):
            continue
        score = abs(len(a) - len(b))
        if a.endswith((",", ";", ":", ".", "?", "!", "\u2014", "-")):
            score -= 8
        if re.match(r"(a|an|the|of|to|in|on|and|or|at|by|for|with|is|are)\b", b, re.I):
            score += 6
        if best is None or score < best[0]:
            best = (score, a, b)
    if best is None:
        return None
    return best[1] + "\n" + best[2]


def pieces(text):
    out = []
    for s in sentences(text):
        out += clauses(s)
    # merge neighbours that fit one cue and are short
    merged = []
    for p in out:
        if merged and len(merged[-1]) + 1 + len(p) <= 74 and len(merged[-1]) < 40:
            merged[-1] += " " + p
        else:
            merged.append(p)
    return merged


def build(utts):
    cues = []
    for k, u in enumerate(utts):
        ps = pieces(u["text"])
        total = sum(len(p) for p in ps) or 1
        span = max(u["end"] - u["start"], 0.2)
        # a fast speaker: if the whole utterance would read faster than CPS, borrow silence after it
        nxt_start = utts[k + 1]["start"] if k + 1 < len(utts) else u["end"] + 3.0
        want = total / CPS
        if span < want:
            span = min(want, max(span, nxt_start - GAP - u["start"]), span + 2.0)
            u["end"] = max(u["end"], u["start"] + span)
        t = u["start"]
        for i, p in enumerate(ps):
            d = span * len(p) / total
            cues.append(dict(start=t, end=t + d, text=p, speaker=u["speaker"], note=u["note"] if i == 0 else None,
                             first=(i == 0), line=u["line"], uend=u["end"], last=(i == len(ps) - 1)))
            t += d
    # timing: reading speed, tail, no overlaps
    for i, c in enumerate(cues):
        nxt = cues[i + 1]["start"] if i + 1 < len(cues) else 1e9
        need = max(MINDUR, len(c["text"].replace("\n", " ")) / CPS)
        if c["last"]:
            c["end"] = max(c["end"], c["uend"])
        want = max(c["end"] + (TAIL if c["last"] else 0), c["start"] + need)
        c["end"] = min(want, nxt - GAP) if nxt - GAP > c["start"] + 0.3 else c["end"]
        c["end"] = max(c["end"], c["start"] + 0.3)
    for i in range(len(cues) - 1):
        if cues[i]["end"] > cues[i + 1]["start"] - GAP:
            cues[i]["end"] = max(cues[i]["start"] + 0.3, cues[i + 1]["start"] - GAP)
    return cues


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def write(name, cues, dur, force=False):
    """Writes Captions/en/<NAME>.vtt; returns False and leaves the file alone when it exists, differs and not force."""
    out = ["WEBVTT", ""]
    for c in cues:
        w = wrap(c["text"])
        text = esc(w if w else c["text"])
        if c["speaker"]:
            text = f"<v {c['speaker']}>" + text
        out += [f"{ts(c['start'])} --> {ts(min(c['end'], dur))}", text, ""]
    path = os.path.join(OUT, name + ".vtt")
    data = "\n".join(out).encode("utf-8")
    if os.path.exists(path) and not force and open(path, "rb").read() != data:
        return False
    open(path, "wb").write(data)
    return True


def main():
    os.makedirs(OUT, exist_ok=True)
    manifest = {m["name"]: m for m in load_manifest()}
    bundles = load_bundles()
    force = "--force" in sys.argv[1:]
    names = [a for a in sys.argv[1:] if a != "--force"] or sorted(manifest)
    review, report, kept = [], [], []
    nospeech = []
    for name in names:
        if name not in bundles:
            print("MISSING SOURCE", name)
            continue
        allu = parse(bundles[name])
        utts = [u for u in allu if u['text']]
        for u in allu:
            if not u['text'] and u['note']:
                review.append(dict(movie=name, time=ts(u['start']), text='(not captioned)', note=u['note'], speaker=''))
        if not utts:
            nospeech.append(name)
            p = os.path.join(OUT, name + ".vtt")
            if os.path.exists(p):
                if force:
                    os.remove(p)
                else:
                    kept.append(name + " (no speech in the source)")
            continue
        dur = manifest[name]["duration"]
        cues = build(utts)
        problems = []
        for c in cues:
            w = wrap(c["text"])
            if w is None:
                problems.append(f"{ts(c['start'])} cannot wrap to 2x{MAXLINE}: {c['text']}")
            cps = len(c["text"]) / max(c["end"] - c["start"], 0.01)
            if cps > 24:
                problems.append(f"{ts(c['start'])} reading speed {cps:.0f} cps: {c['text'][:50]}")
            if c["start"] > dur:
                problems.append(f"{ts(c['start'])} past end of movie")
        if not write(name, cues, dur, force):
            kept.append(name)
        for c in cues:
            if c["note"]:
                review.append(dict(movie=name, time=ts(c["start"]), text=c["text"].replace("\n", " "), note=c["note"],
                                   speaker=c["speaker"]))
        report.append((name, len(cues), problems))
    json.dump(review, open(os.path.join(WORK, "review.json"), "w", encoding="utf-8"), indent=1)
    json.dump(nospeech, open(os.path.join(WORK, "nospeech.json"), "w", encoding="utf-8"))
    for name, n, pr in report:
        print(f"{name:10s} {n:3d} cues", ("; ".join(pr[:4]) if pr else ""))
    print("flagged cues:", len(review), " no-speech movies:", len(nospeech))
    if kept:
        print("KEPT %d caption files that differ from the rebuild (review edits); --force overwrites them:" % len(kept))
        print("  " + ", ".join(kept))


if __name__ == "__main__":
    main()
