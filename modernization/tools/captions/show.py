"""Print a draft JSON as timed text.  python -I show.py <tag> <NAME> [words]"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
tag, name = sys.argv[1], sys.argv[2]
for s in json.load(open(os.path.join(DRAFT, tag, name + ".json"), encoding="utf-8")):
    print(f"{s['start']:7.1f}-{s['end']:6.1f} [{s['avg_logprob']:.2f}/{s['no_speech_prob']:.2f}] {s['text']}")
    if len(sys.argv) > 3:
        print("          " + " ".join(f"{w['w'].strip()}({w['p']:.1f})" for w in s["words"]))
