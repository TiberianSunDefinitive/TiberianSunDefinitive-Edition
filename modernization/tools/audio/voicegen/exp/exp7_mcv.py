import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np
from pass2_gen import Engine
import pass2_lines, pass2_run
import soundfile as sf
from common import WORK
voice = sys.argv[1]; vid = sys.argv[2]
r = [x for x in pass2_lines.load() if x["voice"] == voice and x["vox_id"] == vid][0]
E = Engine(voice, ref=json.load(open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "pass2_settings.json")))[voice]["ref"])
S = json.load(open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "pass2_settings.json")))[voice]
sp = os.path.join(WORK, "pass2", f"scores_{voice}.json"); scores = json.load(open(sp))
for text in [sys.argv[3]] + sys.argv[4:]:
    for dur in [float(x) for x in os.environ.get("DURS", "1.5,1.6,1.7,1.8").split(",")]:
        for seed in (51, 52, 53):
            y = E.gen(text, seed=seed, duration=dur, steps=64, guidance=2.0, pos_temp=5.0, denoise=S["denoise"])
            key = f"{vid}__xv9_d{dur}_{seed}_{abs(hash(text))%999}"; sf.write(os.path.join(WORK, "pass2", "raw", voice, key + ".wav"), y, 24000, subtype="PCM_16")
            s = pass2_run.score_take(y, r, text); s.update(speed=None, duration=dur, seed=seed, variant="x", ref=S["ref"]); scores[key] = s
            print(text, dur, seed, s["ok"], s["dur"], s["gap"], s["gap_err"], s["within_len"], s["truncated"], s["asr"], flush=True)
json.dump(scores, open(sp, "w"), indent=1)
