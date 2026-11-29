"""Aggregate experiment 3 per variant: ASR pass, pace, gap, truncation, spectrum distance to the originals (LTAS rms diff, dB), roll-off, F0 spread (EVA)."""
import sys, os, json, collections
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_dsp import clean24
from pass2_feat import ltas, features
from measure import rolloff
d, voice = sys.argv[1], sys.argv[2]
orig = json.load(open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "pass2_original_delivery.json")))
ol = np.array(orig["EVA_I" if voice == "EVA" else "CABAL_I"]["ltas"]); orow = orig["EVA_I" if voice == "EVA" else "CABAL_I"]["feats"]
R = json.load(open(os.path.join(d, f"exp3_{voice}{os.environ.get('EXP_SUFFIX','')}.json"))); G = collections.OrderedDict()
for r in R: G.setdefault(r["variant"], []).append(r)
print(f"original {voice}: wps ~1.76, rolloff {orow['roll'][1]:.0f}, f0_std {orow['f0_std_st'][1]:.2f}, dyn {orow['dyn_p90_p10'][1]:.1f}")
print("variant       ok    wps  gapmax  trunc  pre_dur  ltasdist  rolloff  f0std  dyn")
for v, L in G.items():
    ld = []; ro = []; f0 = []; dy = []
    for r in L:
        y, sr = sf.read(os.path.join(d, r["file"]), dtype="float32"); z, info = clean24(y, sr, r["base"]); r["_tr"] = info["truncated"]
        l = ltas(z, sr); m = (np.arange(len(l)) >= 3) & (np.arange(len(l)) <= 18)
        ld.append(np.sqrt(np.mean((l[m] - l[m].mean() - (ol[m] - ol[m].mean())) ** 2))); ro.append(rolloff(z.astype(np.float32), sr))
        if voice == "EVA":
            ft = features(z.astype(np.float32), sr); f0.append(ft["f0_std_st"]); dy.append(ft["dyn_p90_p10"])
    print(f"{v:13} {sum(x['ok'] for x in L):2}/{len(L)} {np.mean([x['wps'] for x in L]):5.2f} {np.mean([x['gap_max'] for x in L]):6.2f} {sum(x['_tr'] for x in L):5d} {np.mean([x['pre_dur'] for x in L]):8.3f} {np.mean(ld):8.2f} {np.mean(ro):8.0f} {np.nanmean(f0) if f0 else 0:6.2f} {np.mean(dy) if dy else 0:5.1f}")
