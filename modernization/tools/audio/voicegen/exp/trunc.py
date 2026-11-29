import sys,os,json,collections
sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_dsp import clean24
from pass2_metrics import edge_info
d,voice=sys.argv[1],sys.argv[2]
R=json.load(open(os.path.join(d,f"exp3_{voice}{os.environ.get('EXP_SUFFIX','')}.json"))); V=collections.OrderedDict()
for r in R: V.setdefault(r["variant"],[]).append(r)
for v,L in V.items():
    tr=0; ta=[]; per=collections.Counter()
    for r in L:
        y,sr=sf.read(os.path.join(d,r["file"]),dtype="float32"); z,info=clean24(y,sr,r["base"]); tr+=info["truncated"]; ed=edge_info(y,sr); ta.append(ed["tail_after"]); per[r["base"][:12]]+=info["truncated"]
    print(f"{v:13} truncated {tr:2}/{len(L)}  raw tail_after median {np.median(ta):.3f} p10 {np.percentile(ta,10):.3f}  by line {dict(per)}")
