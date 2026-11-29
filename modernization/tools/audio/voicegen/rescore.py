"""Re-evaluate the stored takes' gap check against the current windows in pass2_lines.WIN without regenerating (recomputes gap/gap_err from the raw files)."""
import json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from common import WORK
import pass2_lines
from pass2_dsp import clean24
from pass2_metrics import pace
P2 = os.path.join(WORK, "pass2")
for voice in (sys.argv[1:] or ["EVA", "CABAL"]):
    rows = {r["vox_id"]: r for r in pass2_lines.load() if r["voice"] == voice}; sp = os.path.join(P2, f"scores_{voice}.json"); S = json.load(open(sp)); n = 0
    for k, s in S.items():
        r = rows.get(k.split("__")[0])
        if r is None: continue
        y, _ = sf.read(os.path.join(P2, "raw", voice, k + ".wav"), dtype="float32"); z, info = clean24(y, 24000, r["text"]); m = pace(z, 24000, r["text"])
        kind, (lo, hi), frac = r["kind"], r["win"], r["frac"]; gap = None
        if kind == "none": ge = max(0.0, m["gap_max"] - hi)
        else:
            cand = [(t, g) for t, g in m["gaps"] if abs((t + g / 2) / max(m["span"], 1e-6) - frac) <= 0.22]
            if cand: t, g = max(cand, key=lambda x: x[1]); gap = g; ge = 0.0 if lo <= g <= hi else (lo - g if g < lo else g - hi)
            else: ge = lo + 0.2
        s["within_len"] = bool(len(z) / 24000 <= r["max_seconds"]); s["truncated"] = bool(info["truncated"]); s["dur"] = round(len(z) / 24000, 3)
        if (round(ge, 3), gap) != (s["gap_err"], s["gap"]): n += 1
        s["gap"], s["gap_err"] = gap, round(ge, 3)
    json.dump(S, open(sp, "w"), indent=1); print(voice, "rescored", len(S), "takes;", n, "changed")
