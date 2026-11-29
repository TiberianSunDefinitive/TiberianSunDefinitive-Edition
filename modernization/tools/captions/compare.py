"""List speech found by variant B that variant A did not cover.  python -I compare.py <tagA> <tagB> [NAME..]"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
A, B = sys.argv[1], sys.argv[2]
names = sys.argv[3:]
HALLU = ("thank you for watching", "thanks for watching", "see you in the next", "patrons", "long wait")
for it in load_manifest():
    n = it["name"]
    if names and n not in names: continue
    fa = os.path.join(DRAFT, A, n + ".json"); fb = os.path.join(DRAFT, B, n + ".json")
    if not (os.path.exists(fa) and os.path.exists(fb)): continue
    sa = json.load(open(fa, encoding="utf-8")); sb = json.load(open(fb, encoding="utf-8"))
    cover = [(w["s"], w["e"]) for s in sa for w in s["words"]]
    out = []
    for s in sb:
        if any(h in s["text"].lower() for h in HALLU): continue
        ws = [w for w in s["words"] if not any(a - 0.2 <= (w["s"] + w["e"]) / 2 <= b + 0.2 for a, b in cover)]
        if ws:
            out.append(f"  {ws[0]['s']:6.1f}-{ws[-1]['e']:6.1f} ({s['avg_logprob']:.2f}/{s['no_speech_prob']:.2f}) " + " ".join(w["w"].strip() for w in ws))
    if out:
        print("==", n); print("\n".join(out))
