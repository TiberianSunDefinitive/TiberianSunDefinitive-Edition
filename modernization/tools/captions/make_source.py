"""Step 3: turn the whisper drafts into an editable cue-source file (src/<NAME>.txt).

  python -I make_source.py [NAME ...]

The primary draft is large-v3 decoded per VAD speech region (large_clips). Speech that only the
other large-v3 variants heard (band-passed and normalised audio, with or without VAD) is added as
extra lines marked "only heard by", and where the variants read the same stretch differently the
other reading is written as a '#     alt' comment line under it, for the proofreader.

Source line format (one utterance per line, seconds from the start of the movie):
  start end | Speaker | text   ## optional review note
A blank speaker means unknown or none. Lines starting with # are comments. The proofreader edits
text, speakers and times by hand; build_vtt.py turns the result into WebVTT.
"""
import difflib
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *

SRC = os.path.join(TOOLS, "src_draft")      # machine drafts; the proofread files live in src/
HALLU = re.compile(r"thank(s| you)? for watching|see you in the next video|support of our patrons|"
                   r"sorry for the long wait|subscribe|made possible in part|amara\.org|transcript emily|"
                   r"be right back|resemblance to actual", re.I)


def utterances(words, gap=0.9):
    out, cur = [], []
    for i, w in enumerate(words):
        cur.append(w)
        nxt = words[i + 1] if i + 1 < len(words) else None
        txt = w["w"].strip()
        end_sent = txt.endswith((".", "?", "!", "..."))
        pause = nxt is not None and nxt["s"] - w["e"] > gap
        long_ = len(" ".join(x["w"] for x in cur)) > 60
        if nxt is None or pause or (end_sent and nxt["s"] - w["e"] > 0.35) or (end_sent and len(cur) >= 5 and long_):
            out.append(cur)
            cur = []
    return out


def norm(t):
    return re.sub(r"[^a-z0-9' ]", "", t.lower().replace("-", " ")).split()


def load_words(tag, name):
    p = os.path.join(DRAFT, tag, name + ".json")
    if not os.path.exists(p):
        return []
    return [w for s in json.load(open(p, encoding="utf-8")) for w in s["words"]]


def merged(name, primary="large_clips", others=("large_clips_f", "large_novad_f")):
    base = load_words(primary, name)
    out = [dict(words=u, alts=[], extra=False) for u in utterances(base)]
    covered = [(w["s"] - 0.15, w["e"] + 0.15) for w in base]
    for tag in others:
        ws = load_words(tag, name)
        new = [w for w in ws if not any(a <= (w["s"] + w["e"]) / 2 <= b for a, b in covered)]
        grp = []
        for w in new:
            if grp and w["s"] - grp[-1]["e"] > 0.8:
                out.append(dict(words=grp, alts=[], extra=tag))
                covered += [(x["s"] - 0.15, x["e"] + 0.15) for x in grp]
                grp = []
            grp.append(w)
        if grp:
            out.append(dict(words=grp, alts=[], extra=tag))
            covered += [(x["s"] - 0.15, x["e"] + 0.15) for x in grp]
        for o in out:
            if o["extra"]:
                continue
            a, b = o["words"][0]["s"] - 0.3, o["words"][-1]["e"] + 0.3
            alt = [w for w in ws if a <= (w["s"] + w["e"]) / 2 <= b]
            ta = norm(" ".join(w["w"] for w in o["words"]))
            tb = norm(" ".join(w["w"] for w in alt))
            if tb and difflib.SequenceMatcher(None, ta, tb).ratio() < 0.85:
                o["alts"].append((tag, " ".join(w["w"].strip() for w in alt)))
    out.sort(key=lambda o: o["words"][0]["s"])
    return out


def main():
    names = sys.argv[1:]
    os.makedirs(SRC, exist_ok=True)
    for it in load_manifest():
        if names and it["name"] not in names:
            continue
        lines = [f"# {it['name']}  ({it['duration']:.1f}s)  sources: {', '.join(it['sources'])}"]
        for o in merged(it["name"]):
            u = o["words"]
            text = " ".join(w["w"].strip() for w in u).strip()
            if HALLU.search(text):
                lines.append(f"# dropped (hallucination): {u[0]['s']:.2f} {u[-1]['e']:.2f} {text}")
                continue
            p = min(w["p"] for w in u)
            note = f"  ## low-confidence {p:.2f}" if p < 0.35 else ""
            if o["extra"]:
                note = note or f"  ## only heard by {o['extra']}"
            lines.append(f"{u[0]['s']:.2f} {u[-1]['e']:.2f} | | {text}{note}")
            for tag, alt in o["alts"]:
                lines.append(f"#     alt {tag}: {alt}")
        open(os.path.join(SRC, it["name"] + ".txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
