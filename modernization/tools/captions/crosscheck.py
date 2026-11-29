"""Compare each proofread line with what the drafts heard in the same time window.
Lists lines where fewer than 70% of the words appear in any draft variant (a typo, a time slip, or a deliberate fix to review).
python -I crosscheck.py [NAME ...]"""
import json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
from build_vtt import load_bundles, parse

TAGS = ["large_clips", "large_clips_f", "large_novad_f", "large", "small_clips"]


def norm(t):
    return re.sub(r"[^a-z0-9' ]", "", t.lower().replace("-", " ").replace("\u2014", " ")).split()


def main():
    b = load_bundles()
    names = sys.argv[1:] or sorted(b)
    for n in names:
        if n not in b:
            continue
        words = []
        for t in TAGS:
            p = os.path.join(DRAFT, t, n + ".json")
            if os.path.exists(p):
                for s in json.load(open(p, encoding="utf-8")):
                    words += [(w["s"], w["e"], norm(w["w"])) for w in s["words"]]
        for u in parse(b[n]):
            if not u["text"]:
                continue
            mine = norm(u["text"])
            win = [w for w in words if w[0] >= u["start"] - 0.8 and w[1] <= u["end"] + 0.8]
            heard = set(x for w in win for x in w[2])
            if not mine:
                continue
            hit = sum(1 for x in mine if x in heard) / len(mine)
            if hit < 0.7:
                print(f"{n:9s} {u['start']:7.2f} {hit:.2f} | {u['text']}")


main()
