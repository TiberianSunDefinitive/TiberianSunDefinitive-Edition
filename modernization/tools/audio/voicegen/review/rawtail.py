import json, os, glob, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from audiocheck import frames
W = r"C:\Westwood\SUN\Speech\_work\pass2"
fin = json.load(open(os.path.join(W, "final.json"))); out = {}
for key, x in fin.items():
    if x.get("user_clip"): continue
    p = glob.glob(os.path.join(W, "raw", x["voice"], x["take"] + ".wav"))
    if not p: continue
    y, sr = sf.read(p[0], dtype="float64"); e, w = frames(y, sr); ref = np.percentile(e, 95); lv = e - ref
    t30 = (np.where(lv > -30)[0][-1] + 1); cut = t30 + int(0.11 / w); fz = t30 + int(0.04 / w)
    after = lv[cut:]; fade = lv[fz:cut]
    out[key] = dict(avail=round((len(lv) - t30) * w, 3), removed_max=round(float(after.max()), 1) if len(after) else None, removed_len=round(len(after) * w, 3),
                    removed_above40=round(float((after > -40).sum() * w), 3) if len(after) else 0.0, fade_max=round(float(fade.max()), 1) if len(fade) else None, floor=round(float(np.percentile(lv, 5)), 1))
json.dump(out, open("rawtail.json", "w"), indent=1)
for v in ("EVA", "CABAL"):
    xs = [a for k, a in out.items() if k.startswith(v)]
    print(v, "raw takes", len(xs), "| raw audio after the last -30 dB frame: median %.3f s min %.3f" % (np.median([a["avail"] for a in xs]), min(a["avail"] for a in xs)),
          "| takes where sound above -40 dB re speech was cut off after the kept tail:", sum(1 for a in xs if a["removed_above40"] >= 0.02),
          "| fade zone (40-110 ms after the last -30 dB frame) max level median %.1f dB" % np.median([a["fade_max"] for a in xs if a["fade_max"] is not None]), "| raw floor median %.1f" % np.median([a["floor"] for a in xs]))
    for k, a in sorted(out.items()):
        if k.startswith(v) and a["removed_above40"] >= 0.02: print("   ", k, a)
