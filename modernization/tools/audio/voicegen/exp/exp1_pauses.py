"""Experiment 1: which text conventions create a pause, and how long (raw output, library post-processing off). Run with the OmniVoice venv python -I."""
import sys, os, json, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_gen import Engine
from pass2_metrics import pace
import pass2_asr as A
OUT = sys.argv[1]; os.makedirs(OUT, exist_ok=True)
voice = sys.argv[2]
E = Engine(voice)
VARS = {
 "Tiberium spike captured.": ["Tiberium spike captured.", "Tiberium spike, captured.", "Tiberium spike... captured.", "Tiberium spike, , captured.", "Tiberium spike \u2014 captured.", "Tiberium spike. Captured.", "Tiberium spike; captured.", "Tiberium spike\u2026 captured.", "Tiberium spike - captured."],
 "Ceasefire active. Hold fire.": ["Ceasefire active. Hold fire.", "Ceasefire active... Hold fire.", "Ceasefire active. . Hold fire.", "Ceasefire active.\n\nHold fire.", "Ceasefire active, Hold fire.", "Ceasefire active \u2014 Hold fire.", "Ceasefire active. , Hold fire."],
}
res = []
for base, vs in VARS.items():
    for vi, t in enumerate(vs):
        for seed in (11, 12, 13):
            t0 = time.time(); y = E.gen(t, seed=seed, speed=1.0)
            fn = os.path.join(OUT, f"{voice}_{abs(hash(base))%9999}_{vi}_{seed}.wav"); sf.write(fn, y, 24000)
            m = pace(y, 24000, base, thr=-20, min_gap=0.04)
            res.append(dict(base=base, text=t, seed=seed, dur=len(y) / 24000, lead=m["lead"], trail=m["trail"], span=m["span"], gaps=m["gaps"], asr=A.transcribe(y, 24000)))
            print(f"{t!r:46} s{seed} dur {len(y)/24000:.2f} span {m['span']:.2f} lead {m['lead']:.2f} gaps {[g[1] for g in m['gaps']]} | {res[-1]['asr']}", flush=True)
json.dump(res, open(os.path.join(OUT, f"exp1_{voice}.json"), "w"), indent=1, default=float)
