"""EVA versions of the 49 h22 lines, made the way the 64 pass 2 EVA lines were (inference only, local files only):
OmniVoice exp/eva_full_v2/checkpoint-200, reference 'ann', pass2_settings.json EVA settings; takes scored with pass2_run.score_take;
finished with pass2_dsp.finish2 (eva_chain + the cached eq_EVA.json + low-pass 8500 Hz, -20.9 LUFS, -4.5 dBFS ceiling) and checked with pass2_build.check_final.
Run: Reference/OmniVoice/.venv/Scripts/python.exe -I eva_h22.py gen|build   (HF_HUB_OFFLINE=1 is forced here). Work files: Speech/_work/h22_eva/."""
import os, sys, json, time
os.environ["HF_HUB_OFFLINE"] = "1"; os.environ["TRANSFORMERS_OFFLINE"] = "1"; os.environ["HF_DATASETS_OFFLINE"] = "1"
HERE = os.path.dirname(os.path.abspath(__file__)); VG = os.path.join(os.path.dirname(HERE), "voicegen")
sys.path.insert(0, HERE); sys.path.insert(0, VG)
import numpy as np, soundfile as sf
from lines_h22 import ROWS
import pass2_lines
from common import WORK
W = os.path.join(WORK, "h22_eva"); RAW = os.path.join(W, "raw"); FIN = os.path.join(W, "final"); os.makedirs(RAW, exist_ok=True); os.makedirs(FIN, exist_ok=True)
SP = os.path.join(W, "scores.json")
MAX_S = 2.85

def rows():
    out = []
    for take, vid, text, stem in ROWS:
        r = dict(vox_id=vid, voice="EVA", text=text, max_seconds=MAX_S, pause_notes="", take=take, stem=stem); r.update(pass2_lines.parse_row(r)); out.append(r)
    return out

def gen(stop=3, max_takes=24, ids=None):
    from pass2_gen import Engine
    from pass2_run import score_take, good
    S = json.load(open(os.path.join(VG, "pass2_settings.json")))["EVA"]
    scores = json.load(open(SP)) if os.path.exists(SP) else {}
    E = Engine("EVA", ref=S["ref"]); t0 = time.time()
    R = [r for r in rows() if not ids or r["vox_id"] in ids]
    for ri, r in enumerate(R):
        vid = r["vox_id"]; ngood = lambda: sum(1 for k, s in scores.items() if k.startswith(vid + "__") and good(s))
        made = sum(1 for k in scores if k.startswith(vid + "__"))
        for seed_i in range(8):
            for vi, tv in enumerate(r["variants"]):
                for speed in S["speeds"]:
                    if ngood() >= stop or made >= max_takes: break
                    seed = 31000 + 131 * ri + 17 * seed_i; key = f"{vid}__v{vi}_s{speed}_{seed}"
                    if key in scores: continue
                    y = E.gen(tv, seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"], pos_temp=S["pos_temp"], class_temp=S["class_temp"], denoise=S["denoise"])
                    sf.write(os.path.join(RAW, key + ".wav"), y, 24000, subtype="PCM_16"); made += 1
                    s = score_take(y, r, tv); s.update(speed=speed, seed=seed, variant=vi, ref=S["ref"]); scores[key] = s
        json.dump(scores, open(SP, "w"), indent=1)
        print(f"[{ri+1}/{len(R)}] {vid}: {made} takes, {ngood()} good ({time.time()-t0:.0f}s)", flush=True)

def stitch(ids):
    """pass2_run's documented fallback for a line whose takes never leave the sentence pause: the two sentences generated apart and joined with fixed silence."""
    from pass2_gen import Engine
    from pass2_run import score_take, good, gen_stitched
    S = json.load(open(os.path.join(VG, "pass2_settings.json")))["EVA"]; scores = json.load(open(SP)); E = Engine("EVA", ref=S["ref"])
    for ri, r in enumerate(r for r in rows() if r["vox_id"] in ids):
        vid = r["vox_id"]; n = 0
        for seed_i in range(6):
            for speed in (1.0, 1.1):
                seed = 47000 + 131 * ri + 17 * seed_i; key = f"{vid}__st_s{speed}_{seed}"
                if key in scores: continue
                y, (pa, pb) = gen_stitched(E, r, S, seed, speed)
                if y is None: continue
                sf.write(os.path.join(RAW, key + ".wav"), y, 24000, subtype="PCM_16")
                s = score_take(y, r, pa + " | " + pb); s.update(speed=speed, seed=seed, variant="stitch", ref=S["ref"]); scores[key] = s; n += good(s)
            if n >= 3: break
        json.dump(scores, open(SP, "w"), indent=1); print(vid, "stitched:", n, "good", flush=True)

def build(ntry=10):
    from pass2_run import rank, good
    from pass2_build import TARGET, check_final, MAX_BYTES
    from pass2_dsp import finish2
    import pass2_asr as A
    A._ALIAS = A._ALIAS + (("soulsurvivor", "solesurvivor"),)     # same sound; f22 (cc_raw _HOMOPHONES) accepts it the same way
    c = json.load(open(os.path.join(WORK, "pass2", "eq_EVA.json"))); eq = (np.array(c["f"]), np.array(c["db"])); lp = c["lp_hz"]
    scores = json.load(open(SP)); res = {}
    for r in rows():
        vid = r["vox_id"]; order = sorted((rank(s), k) for k, s in scores.items() if k.startswith(vid + "__")); order = [k for _, k in order][:ntry]
        tried = []; chosen = None; status = "passed"
        for relax in (False, True):
            for k in order:
                y, _ = sf.read(os.path.join(RAW, k + ".wav"), dtype="float32")
                out, info = finish2(y, "EVA", TARGET["EVA"], eq, None, lp, r["text"]); ok, d, why = check_final(out, r, "EVA", info, relax=relax)
                if 44 + 2 * len(out) > MAX_BYTES: ok = False; why.append("over engine buffer with header")
                if not relax: tried.append(dict(take=k, why=why))
                if ok: chosen = (k, out, d); break
                if chosen is None and not relax and k == order[0]: best = (k, out, d, why)
            if chosen: 
                if relax: status = "passed, pause relaxed"
                break
        if chosen is None:
            k, out, d, why = best; chosen = (k, out, d); status = "FAILED: " + "; ".join(why)
        k, out, d = chosen; s = scores[k]
        sf.write(os.path.join(FIN, vid + ".wav"), out, 22050, subtype="PCM_16")
        res[vid] = dict(text=r["text"], stem=r["stem"], status=status, take=k, speed=s["speed"], seed=s["seed"], gen_text=s["text_used"],
                        takes=sum(1 for kk in scores if kk.startswith(vid + "__")), takes_good=sum(1 for kk, ss in scores.items() if kk.startswith(vid + "__") and good(ss)),
                        checks=d, rejected=[t for t in tried if t["why"]][:4])
        print(f"{vid:32} {status:22} {d['dur']:.2f}s {d['lufs']} LUFS pk {d['peak']} asr '{d['asr']}'", flush=True)
    json.dump(res, open(os.path.join(W, "final.json"), "w"), indent=1, default=float)

if __name__ == "__main__":
    if sys.argv[1] == "gen": gen(ids=sys.argv[2].split(",") if len(sys.argv) > 2 else None)
    elif sys.argv[1] == "stitch": stitch(sys.argv[2].split(","))
    elif sys.argv[1] == "build": build()
