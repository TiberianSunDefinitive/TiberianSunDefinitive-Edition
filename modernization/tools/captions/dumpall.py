"""Dump drafts of one tag as readable text.  python -I dumpall.py <tag> [NAME...]"""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
tag = sys.argv[1]
names = sys.argv[2:]
for it in load_manifest():
    if names and it["name"] not in names:
        continue
    print(f"=== {it['name']} ({it['duration']:.0f}s) rms {it['rms_db']}")
    for s in json.load(open(os.path.join(DRAFT, tag, it["name"] + ".json"), encoding="utf-8")):
        print(f"{s['start']:6.1f} {s['end']:6.1f} ({s['avg_logprob']:.2f}) {s['text']}")
