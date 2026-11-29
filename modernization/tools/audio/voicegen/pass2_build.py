"""Pass 2: pick the best take per line, finish it, check the FINAL file, write Speech/<VOICE>/<ID>.wav and Speech/lines.csv.
Run with the OmniVoice venv python:  python -I pass2_build.py [--voice EVA] [--ids A,B] [--no-write] [--retune]
 - the first-pass file of an overwritten line is moved to Speech/_work/pass1/<VOICE>/ first (never deleted)
 - tone: linear-phase EQ fitted to the original announcer long-term spectrum, then a gentle low-pass chosen so the 99 % roll-off matches the originals' median (cached in _work/pass2/eq_<VOICE>.json)
 - the user's own clips are only level-matched and start-trimmed (their originals are never touched)."""
import argparse, csv, glob, json, os, shutil, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import welch, resample_poly
from common import WORK, SPEECH, VOICES, OMNI, PRESETS, SUPER_REF_IDS
import pass2_lines, pass2_asr as A
from pass2_dsp import finish2, clean24, find_onset
from pass2_metrics import pace, edge_info, lead_breath
from pass2_run import rank, good, P2
from measure import lufs, db, rolloff, spectrum_bands, BANDS
from dsp import longest_silence, clip_fraction, limiter

HERE = os.path.dirname(os.path.abspath(__file__))
prof = json.load(open(os.path.join(HERE, "original_profile.json")))
TARGET = {"EVA": dict(lufs=prof["EVA"]["lufs"][1], ceil=-4.5), "CABAL": dict(lufs=prof["CABAL"]["lufs"][1], ceil=-0.5)}
ROLL = {v: prof[v]["rolloff99"][1] for v in ("EVA", "CABAL")}
MAX_BYTES = 126000   # engine SPEECH_BUFFER_SIZE (Read_Loose_Speech): 2.857 s at 22050 Hz 16-bit mono
USER_CLIPS = {  # (voice, id) -> source file (the user's own clips; originals untouched)
    ("EVA", "VOX_STRUCTURE_GARRISONED"): os.path.join(OMNI, "exp", "studio_tmp", "20261115_001423_EVA_Structure_Garrisoned.wav"),
    ("CABAL", "VOX_STRUCTURE_GARRISONED"): os.path.join(VOICES, "NEW", "20261114_232447_CABAL_Structure_garrisoned.wav"),
    ("CABAL", "VOX_STRUCTURE_ABANDONED"): os.path.join(VOICES, "NEW", "20261114_234414_CABAL_Structure_abandoned.wav"),
    ("EVA", "VOX_KOTH_KING_OF_THE_HILL"): os.path.join(VOICES, "NEW", "20261115_001244_EVA_King_of_the_hill.wav"),
}

PASS1_IDS = {v: set(json.load(open(os.path.join(WORK, f"final_{v}.json"))).keys()) for v in ("EVA", "CABAL")}   # the ids pass 1 wrote (its results file)

def avg_psd(files, sr_target=22050):
    ps = []
    for fn in files:
        y, sr = sf.read(fn, dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
        if sr != sr_target: y = resample_poly(y, sr_target, sr)
        f, p = welch(y, sr_target, nperseg=1024); ps.append(p / (p.sum() + 1e-18))
    return f, np.mean(ps, 0)

def make_eq(voice, raw_files):
    orig = glob.glob(os.path.join(VOICES, voice, "*-I*.wav"))
    f, po = avg_psd(orig); _, pr = avg_psd(raw_files)
    d = 10 * np.log10(po + 1e-14) - 10 * np.log10(pr + 1e-14)
    cf = np.array([60, 100, 150, 220, 320, 450, 650, 900, 1300, 1800, 2500, 3400, 4500, 6000, 8000, 10000]); out = []
    for c in cf:
        m = (f > c / 1.25) & (f < c * 1.25); out.append(np.mean(d[m]))
    out = np.clip(np.array(out) - np.mean(out[4:11]), -9, 9); out[cf < 100] = np.minimum(out[cf < 100], 0)
    return cf, out

def tune(voice, sel, rows_by_id, S, retune=False):
    """EQ + low-pass for a voice from the chosen takes. cached."""
    cp = os.path.join(P2, f"eq_{voice}.json")
    if os.path.exists(cp) and not retune:
        c = json.load(open(cp)); return (np.array(c["f"]), np.array(c["db"])), c["lp_hz"]
    raws = [os.path.join(P2, "raw", voice, k + ".wav") for k in sel.values()]
    cf, e0 = make_eq(voice, raws); cf = cf.astype(float); db_ = e0.astype(float)
    centers = np.array([np.sqrt(max(lo, 60) * hi) for lo, hi in zip(BANDS, BANDS[1:])]); tgt = np.array(prof[voice]["bands_db"])
    sub = list(sel.items())[::2]
    for it in range(3):
        sp = []
        for vid, k in sub:
            y, _ = sf.read(os.path.join(P2, "raw", voice, k + ".wav"), dtype="float32")
            o, _ = finish2(y, voice, TARGET[voice], (cf, db_), None, None, rows_by_id[vid]["text"]); sp.append(spectrum_bands(o, 22050))
        diff = np.clip(tgt - np.mean(sp, 0), -8, 8); print(voice, "eq iter", it, np.round(diff, 1), flush=True)
        db_ = db_ + np.interp(np.log(cf), np.log(centers), diff) * 0.8
    best = None
    for lp in (None, 10000, 9000, 8500, 8000, 7500, 7000, 6200):
        ro = []
        for vid, k in sub:
            y, _ = sf.read(os.path.join(P2, "raw", voice, k + ".wav"), dtype="float32")
            o, _ = finish2(y, voice, TARGET[voice], (cf, db_), None, lp, rows_by_id[vid]["text"]); ro.append(rolloff(o, 22050))
        m = float(np.median(ro)); print(voice, "lp", lp, "median roll-off", round(m), "(original", round(ROLL[voice]), ")", flush=True)
        if best is None or abs(m - ROLL[voice]) < abs(best[1] - ROLL[voice]): best = (lp, m)
    json.dump(dict(f=cf.tolist(), db=[round(float(x), 2) for x in db_], lp_hz=best[0], rolloff=best[1]), open(cp, "w"))
    return (cf, db_), best[0]

def check_final(out, row, voice, info=None, relax=False):
    """checks on the finished 22.05 kHz file; returns (ok, dict, reasons)"""
    y = np.clip(out, -1, 1).astype(np.float32); y = np.round(y * 32767).astype(np.int16).astype(np.float32) / 32767; dur = len(y) / 22050     # as stored on disk (16-bit)
    hyp = A.transcribe(y, 22050); asr_ok = A.match(row["text"], hyp)
    hyp_u = A.transcribe_unpadded(y, 22050) if asr_ok else ""; asr_ok = asr_ok and A.match(row["text"], hyp_u)     # both with and without silence around the file
    m = pace(y, 22050, row["text"], thr=-16); ed = edge_info(y, 22050); bdur, bcen = lead_breath(y, 22050); ls = longest_silence(y.astype(np.float64), 22050, thr_db=-45)
    kind, (lo, hi), frac = row["kind"], row["win"], row["frac"]; gap = None; gerr = 0.0
    if relax: lo = 0.0 if kind == "short" else max(0.04, lo - 0.08)
    if kind == "none": gerr = max(0.0, m["gap_max"] - hi)
    else:
        cand = [(t, g) for t, g in m["gaps"] if abs((t + g / 2) / max(m["span"], 1e-6) - frac) <= 0.22]
        if cand: t, g = max(cand, key=lambda x: x[1]); gap = g; gerr = 0.0 if lo <= g <= hi else (lo - g if g < lo else g - hi)
        else: gerr = 0.0 if (relax and kind == "short") else lo + 0.2
    L = lufs(y, 22050); pk = db(np.abs(y).max())
    d = dict(tail_kept=round(info["tail"], 3) if info else None, asr=hyp, dur=round(dur, 3), gap=gap, gap_err=round(gerr, 3), wps=round(m["wps"], 2), silence=round(ls, 3), lufs=round(L, 1), peak=round(pk, 1),
             pre_dur=round(ed["pre_dur"], 3), breath_ms=round(bdur * 1000), breath_hz=round(bcen), soft_on=round(ed["soft_on"], 3), tail_after=round(ed["tail_after"], 3), end_level=round(ed["end_level"], 1),
             roll=round(rolloff(y, 22050)), bytes=len(y) * 2)
    why = []
    if not asr_ok: why.append(f"asr '{hyp}' / unpadded '{hyp_u}'")
    if dur > row["max_seconds"]: why.append(f"len {dur:.2f}>{row['max_seconds']}")
    if len(y) * 2 > MAX_BYTES: why.append("over engine buffer")
    if ls > 0.5: why.append(f"silence {ls:.2f}")
    if clip_fraction(y) > 0: why.append("clip")
    if abs(L - TARGET[voice]["lufs"]) > 0.7: why.append(f"lufs {L:.1f}")
    if (bdur > 0.03 and bcen < 3000) or ed["soft_on"] > 0.08: why.append(f"lead (breath-like {bdur*1000:.0f} ms at {bcen:.0f} Hz, audible from {ed['soft_on']:.3f} s)")
    tail = info["tail"] if info else 1.0
    if info and (info["truncated"] or tail < 0.08): why.append(f"tail {tail:.3f} s kept, truncated={info['truncated']}")
    if np.abs(y[-int(0.003 * 22050):]).max() > 0.002: why.append("no fade-out")
    if gerr > 0.04: why.append(f"gap {gap} not in {lo}-{hi}")
    return (not why), d, why

def user_clip(src, voice):
    y, sr = sf.read(src, dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
    t0, _ = find_onset(y, sr, "")
    z = y[int(t0 * sr):].astype(np.float64); f = int(0.008 * sr); z[:f] *= np.sin(np.linspace(0, np.pi / 2, f)) ** 2
    e = np.sqrt(np.convolve(z ** 2, np.ones(int(0.01 * sr)) / int(0.01 * sr), "same")); idx = np.where(e > e.max() * 10 ** (-42 / 20))[0]
    z = z[:min(len(z), idx[-1] + int(0.15 * sr))]               # at most 150 ms of tail after the last audible sample; their own fade is kept
    o = resample_poly(z, 22050, sr)
    for _ in range(3):
        o = o * 10 ** ((TARGET[voice]["lufs"] - lufs(o, 22050)) / 20); o = limiter(o, TARGET[voice]["ceil"], 22050)
    return np.clip(o, -1, 1).astype(np.float32)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--voice", default=""); ap.add_argument("--ids", default=""); ap.add_argument("--no-write", action="store_true"); ap.add_argument("--retune", action="store_true")
    ap.add_argument("--try", type=int, default=8, dest="ntry")
    a = ap.parse_args()
    S = json.load(open(os.path.join(HERE, "pass2_settings.json")))
    allrows = pass2_lines.load(("retake", "reword", "new", "keep"))
    results_path = os.path.join(P2, "final.json"); results = json.load(open(results_path)) if os.path.exists(results_path) else {}
    for voice in ([a.voice] if a.voice else ["EVA", "CABAL"]):
        gen_rows = [r for r in allrows if r["voice"] == voice and r["action"] in ("retake", "reword", "new")]
        by_id = {r["vox_id"]: r for r in gen_rows}
        scores = json.load(open(os.path.join(P2, f"scores_{voice}.json")))
        cands = {}
        for k, s in scores.items():
            cands.setdefault(k.split("__")[0], []).append((rank(s), k))
        sel = {vid: sorted(c)[0][1] for vid, c in cands.items() if vid in by_id and sorted(c)[0][0][0] is False}
        eq, lp = tune(voice, sel, by_id, S[voice], a.retune); print(voice, "low-pass", lp, flush=True)
        os.makedirs(os.path.join(SPEECH, voice), exist_ok=True); os.makedirs(os.path.join(WORK, "pass1", voice), exist_ok=True)
        for r in gen_rows:
            vid = r["vox_id"]
            if a.ids and vid not in a.ids.split(","): continue
            order = [k for _, k in sorted(cands.get(vid, []))][:a.ntry]; chosen = None; reasons = []
            for k in order:
                y, _ = sf.read(os.path.join(P2, "raw", voice, k + ".wav"), dtype="float32")
                out, info = finish2(y, voice, TARGET[voice], eq, None, lp, r["text"]); ok, d, why = check_final(out, r, voice, info)
                if ok: chosen = (k, out, d, info); break
                reasons.append(f"{k.split('__')[1]}: " + ", ".join(why))
                if len(reasons) == 1: best_effort = (k, out, d, info)
            status = "generated"; relaxed = False
            if chosen is None and r["kind"] != "none":      # tight line: accept the best take whose pause is only a little short of the window (the length limit is the binding constraint)
                for k in order:
                    y, _ = sf.read(os.path.join(P2, "raw", voice, k + ".wav"), dtype="float32")
                    out, info = finish2(y, voice, TARGET[voice], eq, None, lp, r["text"]); ok, d, why = check_final(out, r, voice, info, relax=True)
                    if ok: chosen = (k, out, d, info); relaxed = True; reasons.append(f"pause shorter than target to fit the {r['max_seconds']} s limit (gap {d['gap']} s, wanted {r['win'][0]}+ s)"); break
            if chosen is None:
                if not order: print("NO TAKES", voice, vid); continue
                chosen = best_effort; status = "needs redo"
            if relaxed: status = "needs redo"       # every other check passed but the pause is shorter than the target: say so rather than call it done
            k, out, d, info = chosen; s = scores[k]
            results[f"{voice}/{vid}"] = dict(voice=voice, id=vid, text=r["text"], status=status, take=k, takes_scored=len(cands.get(vid, [])), takes_good=sum(1 for _, kk in cands.get(vid, []) if good(scores[kk])),
                                           raw_asr=s["asr"], checks=d, gen_text=s["text_used"], speed=s["speed"], duration=s.get("duration"), seed=s["seed"], ref=s["ref"], lp_hz=lp, relaxed=relaxed,
                                           notes=(reasons[-1] if relaxed else ("" if status == "generated" else "; ".join(reasons[:4]))), rejected="; ".join(reasons[:6]))
            if not a.no_write:
                dst = os.path.join(SPEECH, voice, vid + ".wav"); p1 = os.path.join(WORK, "pass1", voice, vid + ".wav")
                if os.path.exists(dst) and not os.path.exists(p1) and vid in PASS1_IDS[voice]: shutil.move(dst, p1)    # only a genuine pass-1 file is moved
                sf.write(dst, out, 22050, subtype="PCM_16")
            print(f"{voice} {vid:34} {status:10} {d['dur']:.2f}s gap {d['gap']} wps {d['wps']} asr '{d['asr']}' {'; '.join(reasons[:1])}", flush=True)
        # the user's own clips
        for (v, vid), src in USER_CLIPS.items():
            if v != voice or (a.ids and vid not in a.ids.split(",")): continue
            o = user_clip(src, voice); dst = os.path.join(SPEECH, voice, vid + ".wav"); p1 = os.path.join(WORK, "pass1", voice, vid + ".wav")
            hyp = A.transcribe(o, 22050); m = pace(o, 22050, ""); ed = edge_info(o, 22050); bdur, bcen = lead_breath(o, 22050)
            results[f"{voice}/{vid}"] = dict(voice=voice, id=vid, status="generated", user_clip=True, source=os.path.relpath(src, r"C:\Westwood\SUN").replace("\\", "/"),
                                           checks=dict(asr=hyp, dur=round(len(o) / 22050, 3), lufs=round(lufs(o, 22050), 1), peak=round(db(np.abs(o).max()), 1), roll=round(rolloff(o, 22050)), pre_dur=round(ed["pre_dur"], 3), breath_ms=round(bdur * 1000), breath_hz=round(bcen), soft_on=round(ed["soft_on"], 3), tail_after=round(ed["tail_after"], 3)))
            if not a.no_write:
                if os.path.exists(dst) and not os.path.exists(p1) and (voice, vid) in USER_CLIPS: shutil.move(dst, p1)
                sf.write(dst, o, 22050, subtype="PCM_16")
            print(voice, vid, "user clip level-matched", results[f"{voice}/{vid}"]["checks"], flush=True)
        json.dump(results, open(results_path, "w"), indent=1, default=float)
if __name__ == "__main__": main()
