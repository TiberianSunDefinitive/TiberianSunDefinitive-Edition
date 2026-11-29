"""Experiment 2: speed x punctuation x seed for 6 representative lines (raw output). Reports pace, boundary gap, ASR."""
import sys, os, json, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_gen import Engine
from pass2_metrics import pace
import pass2_asr as A
OUT = sys.argv[1]; voice = sys.argv[2]; os.makedirs(OUT, exist_ok=True)
ref = sys.argv[3] if len(sys.argv) > 3 else "super"
E = Engine(voice, ref=ref)
LINES = [("Hill captured.", "Hill, captured."), ("Tiberium spike captured.", "Tiberium spike, captured."), ("Ceasefire active. Hold fire.", "Ceasefire active. Hold fire."),
         ("Warning: enemy chemical missile ready.", "Warning: enemy chemical missile ready."), ("Capital siege. Destroy all enemy forces.", "Capital siege. Destroy all enemy forces."),
         ("Tech structure under attack.", "Tech structure, under attack.")]
res = []; t0 = time.time()
for base, gen_text in LINES:
    for tv, t in (("plain", base), ("comma", gen_text)):
        if tv == "comma" and t == base: continue
        for speed in (0.8, 0.9, 1.0):
            for seed in (21, 22, 23, 24):
                y = E.gen(t, seed=seed, speed=speed)
                fn = os.path.join(OUT, f"{ref}_{abs(hash(base))%9999}_{tv}_{speed}_{seed}.wav"); sf.write(fn, y, 24000)
                m = pace(y, 24000, base); asr = A.transcribe(y, 24000)
                res.append(dict(base=base, variant=tv, speed=speed, seed=seed, dur=len(y) / 24000, span=m["span"], wps=m["wps"], lead=m["lead"], trail=m["trail"], gaps=m["gaps"], gap_max=m["gap_max"], asr=asr, ok=A.match(base, asr), file=os.path.basename(fn)))
                print(f"{base[:28]:28} {tv:5} sp{speed} s{seed} dur {len(y)/24000:.2f} span {m['span']:.2f} wps {m['wps']:.2f} gapmax {m['gap_max']:.3f} lead {m['lead']:.2f} trail {m['trail']:.2f} {'OK ' if res[-1]['ok'] else 'BAD'} {asr}", flush=True)
print("elapsed", time.time() - t0)
json.dump(res, open(os.path.join(OUT, f"exp2_{voice}_{ref}.json"), "w"), indent=1, default=float)
