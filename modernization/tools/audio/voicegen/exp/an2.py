import sys,os,json
sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_metrics import pace
d=sys.argv[1]; js=sys.argv[2]
R=json.load(open(os.path.join(d,js)))
import collections
G=collections.defaultdict(list)
for r in R:
    y,sr=sf.read(os.path.join(d,r["file"]),dtype="float32"); m=pace(y,sr,r["base"])
    r.update(span=m["span"],wps=m["wps"],lead=m["lead"],trail=m["trail"],gap_max=m["gap_max"],gaps=m["gaps"])
    G[(r["base"],r["variant"],r["speed"])].append(r)
print("line | variant | speed | span | wps | lead | trail | gapmax(range) | asrOK")
for k,v in G.items():
    f=lambda key: np.mean([x[key] for x in v])
    gm=[x["gap_max"] for x in v]
    print(f"{k[0][:30]:30} {k[1]:5} {k[2]} span {f('span'):.2f} wps {f('wps'):.2f} lead {f('lead'):.2f} trail {f('trail'):.2f} gapmax {min(gm):.2f}-{max(gm):.2f} ok {sum(x['ok'] for x in v)}/{len(v)}")
