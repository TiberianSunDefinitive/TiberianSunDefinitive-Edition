"""Experiment 6: library post-processing (default: remove silences >500 ms, 100 ms fade-in/out, 100 ms pad) versus off. Same seeds, EVA, ann reference."""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_gen import Engine
from pass2_metrics import edge_info, frames, pace
E = Engine("EVA", ref="ann")
rows = []
for t in ("Hill, captured.", "Ceasefire active. Hold fire.", "Warning: enemy chemical missile ready.", "Tiberium spike, captured."):
    for seed in (41, 42, 43):
        for post in (False, True):
            y = E.gen(t, seed=seed, speed=1.0, post=post); ed = edge_info(y, 24000); e, w = frames(y, 24000, 0.005); ref = np.percentile(e, 95)
            # level of the last 100 ms relative to ref: a default 100 ms fade-out forces this to -inf even when the word is still sounding
            last100 = (e[-20:] - ref)
            rows.append(dict(text=t, seed=seed, post=post, dur=len(y) / 24000, strict_on=ed["strict_on"], tail_after=ed["tail_after"], last_frame_db=float(e[-1] - ref), mean_last100=float(last100.mean()), n=len(y)))
            print(f"{t[:26]:26} s{seed} post={post!s:5} dur {len(y)/24000:.2f} onset {ed['strict_on']:.2f} tail_after {ed['tail_after']:.3f} mean level of last 100 ms {last100.mean():.1f} dB")
json.dump(rows, open(sys.argv[1], "w"), indent=1, default=float)
