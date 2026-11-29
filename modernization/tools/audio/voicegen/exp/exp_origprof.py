"""Delivery features of the original EVA/CABAL announcer lines (I-lines), CABAL calm N-lines and CABAL hostile (99-N, firestorm) lines."""
import sys, os, json, csv
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_feat import features, ltas
from measure import VOICES
rows = list(csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")))
groups = {"EVA_I": [r for r in rows if r["folder"] == "EVA" and "-I" in r["id"]], "CABAL_I": [r for r in rows if r["folder"] == "CABAL" and "-I" in r["id"]],
          "CABAL_Ncalm": [r for r in rows if r["folder"] == "CABAL" and r["id"].startswith("01-N") and float(r["duration_s"]) < 4.0],
          "CABAL_hostile99": [r for r in rows if r["folder"] == "CABAL" and r["id"].startswith("99-N")]}
out = {}
for g, rs in groups.items():
    F = []; L = []
    for r in rs:
        y, sr = sf.read(os.path.join(VOICES, r["folder"], r["file"]), dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
        F.append(features(y, sr)); L.append(ltas(y, sr))
    agg = {k: [float(np.nanpercentile([f[k] for f in F], p)) for p in (10, 50, 90)] for k in F[0]}
    out[g] = dict(n=len(rs), feats=agg, ltas=[float(x) for x in np.mean(L, 0)])
    print(g, len(rs), {k: [round(x, 2) for x in v] for k, v in agg.items()})
json.dump(out, open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "pass2_original_delivery.json"), "w"), indent=1)
