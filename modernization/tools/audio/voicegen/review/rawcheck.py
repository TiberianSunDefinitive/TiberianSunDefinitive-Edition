import json, os, glob, sys
import numpy as np, soundfile as sf
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from audiocheck import frames, centroid
W = r"C:\Westwood\SUN\Speech\_work\pass2"
fin = json.load(open(os.path.join(W, "final.json")))
out = {}
for key, x in fin.items():
    if x.get("user_clip"): continue
    v = x["voice"]; cands = glob.glob(os.path.join(W, "raw", v, x["take"] + ".wav")) + glob.glob(os.path.join(W, "**", x["take"] + ".wav"), recursive=True)
    if not cands: out[key] = {"error": "raw take not found: " + x["take"]}; continue
    y, sr = sf.read(cands[0], dtype="float64"); e, w = frames(y, sr); ref = np.percentile(e, 95); n = len(e)
    last24 = np.where(e > ref - 24)[0][-1]; last30 = np.where(e > ref - 30)[0][-1]; last40 = np.where(e > ref - 40)[0][-1]
    act = e > ref - 22; on = 0
    for i in range(n):
        if act[i] and act[i:i + 8].sum() >= min(6, n - i): on = i; break
    pre = e[:max(on - 2, 0)] - ref; nn = int(round(w * sr)); m = np.where(pre > -40)[0]
    # longest contiguous run of pre-onset frames above -40 dB (a breath is a run of tens of ms)
    run = best = 0; 
    for i in range(len(pre)):
        run = run + 1 if pre[i] > -40 else 0; best = max(best, run)
    out[key] = dict(take=x["take"], raw_dur=round(len(y) / sr, 3), tail24=round(len(y) / sr - (last24 + 1) * w, 3), tail30=round(len(y) / sr - (last30 + 1) * w, 3), tail40=round(len(y) / sr - (last40 + 1) * w, 3),
                    end20=round(float(e[-4:].mean() - ref), 1), onset=round(on * w, 3), pre_max=round(float(pre.max()) if len(pre) else -120, 1), pre_run40=round(best * w, 3),
                    pre_cent=round(centroid(np.concatenate([y[i * nn:(i + 1) * nn] for i in m]), sr)) if len(m) else 0, ref=x.get("ref"))
json.dump(out, open("rawcheck.json", "w"), indent=1)
bad = {k: a for k, a in out.items() if "error" in a or a["tail24"] < 0.03 or a["end20"] > -30}
print(len(out), "raw takes;", len(bad), "with the last loud frame within 30 ms of the end or the last 20 ms above -30 dB:")
for k, a in bad.items(): print(" ", k, a)
t = np.array([a["tail24"] for a in out.values() if "tail24" in a]); print("raw tail24: min %.3f p10 %.3f med %.3f" % (t.min(), np.percentile(t, 10), np.median(t)))
br = {k: a for k, a in out.items() if "pre_run40" in a and a["pre_run40"] >= 0.04}
print(len(br), "raw takes had a pre-onset sound of 40 ms or more above -40 dB (breath candidates in the raw model output)")
