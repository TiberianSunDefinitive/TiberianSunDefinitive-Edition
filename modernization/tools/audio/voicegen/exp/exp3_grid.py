"""Experiment 3: one-at-a-time parameter grid on 5 lines x 4 seeds. usage: exp3_grid.py OUTDIR VOICE [variant names...]"""
import sys, os, json, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import numpy as np, soundfile as sf
from pass2_gen import Engine
from pass2_metrics import pace, edge_info
import pass2_asr as A
OUT, voice = sys.argv[1], sys.argv[2]; only = sys.argv[3:]
os.makedirs(OUT, exist_ok=True)
LINES = [("Tiberium spike captured.", "Tiberium spike, captured."), ("Ceasefire active. Hold fire.", "Ceasefire active. Hold fire."),
         ("Warning: enemy chemical missile ready.", "Warning: enemy chemical missile ready."), ("Hill captured.", "Hill, captured."),
         ("Enemy hunter-seeker deployed.", "Enemy hunter-seeker, deployed.")]
BASE = dict(speed=0.9, steps=64, guidance=2.0, t_shift=0.1, pos_temp=5.0, class_temp=0.0, denoise=None, ref="super")
VARIANTS = {"base": {}, "steps32": dict(steps=32), "steps128": dict(steps=128), "g1.5": dict(guidance=1.5), "g3": dict(guidance=3.0),
            "denoise_flip": dict(denoise="flip"), "pos0": dict(pos_temp=0.0), "pos2": dict(pos_temp=2.0), "cls0.3": dict(class_temp=0.3),
            "tshift0.5": dict(t_shift=0.5), "ref_ann": dict(ref="ann"), "ref_calm": dict(ref="calm"), "speed0.85": dict(speed=0.85), "speed0.8": dict(speed=0.8),
            "ann_s1.0": dict(ref="ann", speed=1.0), "ann_s0.95": dict(ref="ann", speed=0.95), "ann_s1.1": dict(ref="ann", speed=1.1), "ann2_s1.0": dict(ref="ann2", speed=1.0), "ann3_s1.0": dict(ref="ann3", speed=1.0),
            "ann_s1.0_g2.5": dict(ref="ann", speed=1.0, guidance=2.5), "ann_s1.0_dn": dict(ref="ann", speed=1.0, denoise="flip"), "calm_s1.0": dict(ref="calm", speed=1.0), "ann_s1.0_pos2": dict(ref="ann", speed=1.0, pos_temp=2.0)}
E = Engine(voice)
res = []
for vn, ov in VARIANTS.items():
    if only and vn not in only: continue
    if ov.get("ref") == "calm" and voice == "EVA": continue
    if not only and (vn.startswith("ann") or vn.startswith("calm_")): continue
    p = dict(BASE); p.update(ov)
    if p["denoise"] == "flip": p["denoise"] = not E.P["denoise"]
    t0 = time.time()
    for base, gt in LINES:
        for seed in (31, 32, 33, 34):
            y = E.gen(gt, seed=seed, speed=p["speed"], steps=p["steps"], guidance=p["guidance"], t_shift=p["t_shift"], pos_temp=p["pos_temp"], class_temp=p["class_temp"], denoise=p["denoise"], ref=p["ref"])
            fn = f"{vn}_{abs(hash(base))%9999}_{seed}.wav"; sf.write(os.path.join(OUT, fn), y, 24000)
            m = pace(y, 24000, base); ed = edge_info(y, 24000); asr = A.transcribe(y, 24000)
            res.append(dict(variant=vn, base=base, seed=seed, file=fn, dur=len(y) / 24000, span=m["span"], wps=m["wps"], gap_max=m["gap_max"], gaps=m["gaps"], asr=asr, ok=A.match(base, asr), **ed))
    r = [x for x in res if x["variant"] == vn]
    print(f"{vn:13} {time.time()-t0:5.0f}s ok {sum(x['ok'] for x in r)}/{len(r)} wps {np.mean([x['wps'] for x in r]):.2f} gapmax {np.mean([x['gap_max'] for x in r]):.2f} pre_dur {np.mean([x['pre_dur'] for x in r]):.3f} end_level {np.mean([x['end_level'] for x in r]):.1f}", flush=True)
    json.dump(res, open(os.path.join(OUT, f"exp3_{voice}{os.environ.get('EXP_SUFFIX', '')}.json"), "w"), indent=1, default=float)
