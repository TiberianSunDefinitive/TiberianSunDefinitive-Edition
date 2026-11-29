"""Pass 2: generate and score takes (inference only; the user's fine-tuned checkpoints and reference clips, never training).
Run with the OmniVoice venv:  python -I pass2_run.py --voice EVA [--ids A,B] [--speeds 0.9,0.95] [--seeds 4] [--stop 3] [--tag a] [--settings pass2_settings.json]
For every row of voice-lines-pass2.csv with action retake/reword/new: generate raw takes (library silence removal/fade/pad OFF), clean them (breath-aware start trim,
protected tail) and score them: exact transcription, not truncated, length within max_seconds, no internal silence over 0.5 s, boundary gap inside the target window at the
expected position (see pass2_lines.py).  Raw takes: Speech/_work/pass2/raw/<voice>/, scores: Speech/_work/pass2/scores_<voice>.json (resumable)."""
import argparse, json, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from common import WORK
import pass2_lines, pass2_asr as A
from pass2_gen import Engine
from pass2_metrics import pace
from pass2_dsp import clean24
from dsp import longest_silence, clip_fraction

HERE = os.path.dirname(os.path.abspath(__file__))
P2 = os.path.join(WORK, "pass2"); os.makedirs(P2, exist_ok=True)

def score_take(y24, row, text_variant):
    """returns dict of checks for one raw take (24 kHz)."""
    z, info = clean24(y24, 24000, row["text"])
    asr = A.transcribe(z, 24000); ok = A.match(row["text"], asr)
    m = pace(z, 24000, row["text"]); dur = len(z) / 24000
    kind, (lo, hi), frac = row["kind"], row["win"], row["frac"]
    gap = None; gap_err = 0.0
    if kind == "none":
        gap_err = max(0.0, m["gap_max"] - hi)
    else:
        cand = []
        for (t, g) in m["gaps"]:
            c = (t + g / 2 - 0.0) / max(m["span"], 1e-6)       # position inside the cleaned take (cleaned starts at the onset)
            if abs(c - frac) <= 0.22: cand.append((t, g))
        if cand:
            t, g = max(cand, key=lambda x: x[1]); gap = g
            gap_err = 0.0 if lo <= g <= hi else (lo - g if g < lo else g - hi)
        else: gap_err = lo + 0.2
    ls = longest_silence(z.astype(np.float64), 24000, thr_db=-45)
    return dict(asr=asr, ok=bool(ok), truncated=info["truncated"], dur=round(dur, 3), wps=round(m["wps"], 3), gap=gap, gap_err=round(gap_err, 3), gap_max=round(m["gap_max"], 3),
                gaps=[[round(a, 3), round(b, 3)] for a, b in m["gaps"]], silence=round(ls, 3), clip=round(clip_fraction(z), 5), cut_lead=round(info["cut_lead"], 3), tail=round(info["tail"], 3),
                raw_dur=round(len(y24) / 24000, 3), within_len=bool(dur <= row["max_seconds"]), text_used=text_variant)

GAP_SIL = {"short": 0.10, "beat": 0.13, "period": 0.24, "warning": 0.26}   # silence inserted between the two pieces of a stitched take (the pieces keep ~0.1 s of their own decay/attack)

def gen_stitched(E, r, S, seed, speed):
    """fallback for a line whose single generation never lands the pause (or the length): generate the two phrases separately and join them with a fixed silence.
    Returns a raw-like 24 kHz array (0.15 s of silence before, 0.2 s after) so that the normal cleaning/scoring path applies."""
    a, b = pass2_lines.split_pieces(r["text"], r["k"])
    pieces = []
    for t in (a, b):
        y = E.gen(t, seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"], t_shift=S.get("t_shift", 0.1), pos_temp=S["pos_temp"], class_temp=S.get("class_temp", 0.0), denoise=S.get("denoise"))
        z, info = clean24(y, 24000, t, tail_s=0.06, fade_out=0.04)
        if info["truncated"]: return None, (a, b)
        pieces.append(z)
    sil = lambda d: np.zeros(int(d * 24000))
    return np.concatenate([sil(0.15), pieces[0], sil(GAP_SIL[r["kind"]]), pieces[1], sil(0.25)]).astype(np.float32), (a, b)

def good(s):
    return s["ok"] and not s["truncated"] and s["within_len"] and s["silence"] <= 0.5 and s["clip"] == 0 and s["gap_err"] <= 0.03

def rank(s):
    return (not s["ok"], s["truncated"], not s["within_len"], s["silence"] > 0.5, s["clip"] > 0, s["gap_err"] > 0.03, round(s["gap_err"], 2), abs(s["wps"] - 1.76))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--voice", required=True); ap.add_argument("--ids", default=""); ap.add_argument("--speeds", default=""); ap.add_argument("--seeds", type=int, default=4)
    ap.add_argument("--seed0", type=int, default=2000); ap.add_argument("--stop", type=int, default=3); ap.add_argument("--tag", default="a")
    ap.add_argument("--settings", default=os.path.join(HERE, "pass2_settings.json")); ap.add_argument("--max-takes", type=int, default=40); ap.add_argument("--force-alt", action="store_true", help="also try the CMU-phone / spelled-out variants even though plain takes passed (for lines whose finished file fails the transcription check)")
    ap.add_argument("--stitch", action="store_true", help="only lines with no good take: stitched two-phrase fallback")
    ap.add_argument("--alt-refs", default="", help="only lines with no good take: try these other reference clips (e.g. ann,calm,super); recorded per take")
    a = ap.parse_args()
    S = json.load(open(a.settings))[a.voice]
    speeds = [float(x) for x in a.speeds.split(",")] if a.speeds else S["speeds"]
    rows = [r for r in pass2_lines.load() if r["voice"] == a.voice and (not a.ids or r["vox_id"] in a.ids.split(","))]
    rows = [r for r in rows if "user-clip" not in r.get("reason", "").lower()]
    sp = os.path.join(P2, f"scores_{a.voice}.json"); scores = json.load(open(sp)) if os.path.exists(sp) else {}
    rawdir = os.path.join(P2, "raw", a.voice); os.makedirs(rawdir, exist_ok=True)
    E = Engine(a.voice, ref=S["ref"])
    t0 = time.time()
    for ri, r in enumerate(rows):
        vid = r["vox_id"]; made = 0
        if a.alt_refs:
            if sum(1 for k, s_ in scores.items() if k.startswith(vid + "__") and good(s_)): continue
            for rf in a.alt_refs.split(","):
                for seed_i in range(4):
                    for vi, tv in enumerate(r["variants"][:2]):
                        for speed in speeds:
                            seed = a.seed0 + 9000 + 131 * ri + 17 * seed_i; key = f"{vid}__r{rf}v{vi}_s{speed}_{seed}"
                            if key in scores: continue
                            y = E.gen(tv, seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"], t_shift=S.get("t_shift", 0.1), pos_temp=S["pos_temp"], class_temp=S.get("class_temp", 0.0), denoise=S.get("denoise"), ref=rf)
                            sf.write(os.path.join(rawdir, key + ".wav"), y, 24000, subtype="PCM_16")
                            s_ = score_take(y, r, tv); s_.update(speed=speed, duration=None, seed=seed, variant=vi, ref=rf); scores[key] = s_
                    if sum(1 for k, s_ in scores.items() if k.startswith(vid + "__") and good(s_)) >= a.stop: break
                if sum(1 for k, s_ in scores.items() if k.startswith(vid + "__") and good(s_)) >= a.stop: break
            json.dump(scores, open(sp, "w"), indent=1); print(f"[{ri+1}/{len(rows)}] {a.voice} {vid} alt refs: {sum(1 for k, s_ in scores.items() if k.startswith(vid + '__') and good(s_))} good", flush=True); continue
        if a.stitch:
            if sum(1 for k, s_ in scores.items() if k.startswith(vid + "__") and good(s_)) or not r["k"] or r["kind"] == "none": continue
            for seed_i in range(6):
                for speed in (1.0, 1.1):
                    seed = a.seed0 + 7000 + 131 * ri + 17 * seed_i; key = f"{vid}__stv0_s{speed}_{seed}"
                    if key in scores: continue
                    y, (pa, pb) = gen_stitched(E, r, S, seed, speed)
                    if y is None: continue
                    sf.write(os.path.join(rawdir, key + ".wav"), y, 24000, subtype="PCM_16")
                    s_ = score_take(y, r, pa + " | " + pb); s_.update(speed=speed, duration=None, seed=seed, variant="stitch", ref=S["ref"]); scores[key] = s_
                    if good(s_): made += 1
                if sum(1 for k, s_ in scores.items() if k.startswith(vid + "__") and good(s_)) >= a.stop: break
            json.dump(scores, open(sp, "w"), indent=1); print(f"[{ri+1}/{len(rows)}] {a.voice} {vid} stitched: {made} good", flush=True); continue
        have_good = lambda: sum(1 for k, s in scores.items() if k.startswith(vid + "__") and good(s))
        for seed_i in range(a.seeds):
            mine = [sc for k2, sc in scores.items() if k2.startswith(vid + "__")]
            row_speeds = list(speeds)
            if len(mine) >= 4 and sum(1 for sc in mine if not sc["within_len"]) >= 0.7 * len(mine): row_speeds += [1.15, 1.2, 1.25, 1.3]   # line too long for its budget at normal speeds
            use_alt = a.force_alt or (seed_i >= 1 and have_good() == 0)          # CMU-phone / spelled-out variants only once the plain spelling has produced no good take
            for vi, tv in enumerate(r["variants"] + (r["alt"] if use_alt else [])):
                modes = [("s", sp_) for sp_ in row_speeds]
                if len(mine) >= 4 and have_good() == 0:      # nothing good yet: fixed total duration (documented `duration`, overrides speed). It gives the model room for a pause and bounds the length
                    modes += [("d", round(r["max_seconds"] + dd, 2)) for dd in (0.3, 0.15, 0.45, 0.0)]
                for mode, val in modes:
                    if have_good() >= a.stop or made >= a.max_takes: break
                    seed = a.seed0 + 131 * ri + 17 * seed_i
                    key = f"{vid}__{a.tag}v{vi}_{mode}{val}_{seed}"
                    fn = os.path.join(rawdir, key + ".wav")
                    if key in scores: continue
                    y = E.gen(tv, seed=seed, speed=val if mode == "s" else 1.0, duration=val if mode == "d" else None, steps=S["steps"], guidance=S["guidance"], t_shift=S.get("t_shift", 0.1),
                              pos_temp=S["pos_temp"], class_temp=S.get("class_temp", 0.0), denoise=S.get("denoise"))
                    sf.write(fn, y, 24000, subtype="PCM_16"); made += 1
                    s = score_take(y, r, tv); s.update(speed=val if mode == "s" else None, duration=val if mode == "d" else None, seed=seed, variant=vi, ref=S["ref"]); scores[key] = s
        json.dump(scores, open(sp, "w"), indent=1)
        n_ok = have_good()
        print(f"[{ri+1}/{len(rows)}] {a.voice} {vid}: {made} new takes, {n_ok} good ({time.time()-t0:.0f}s)", flush=True)
if __name__ == "__main__": main()
