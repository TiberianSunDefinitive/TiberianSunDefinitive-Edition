"""Pick best take per line, run the voice chain, write Speech/<VOICE>/<ID>.wav and lines.csv.
Run: OmniVoice venv python -I build_final.py [--ids A,B] [--voice EVA]   (needs scores_<VOICE>.json from select_takes.py)"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import argparse, csv, glob, json, os, shutil, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import welch, resample_poly
from common import *
from dsp import finish, longest_silence, clip_fraction, trim
from measure import lufs, db, active_rms_db, spectrum_bands, rolloff, BANDS

import re, glob
from faster_whisper import WhisperModel
_SNAP = glob.glob((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub\\models--Systran--faster-whisper-small.en\\snapshots\\*'))[0]
_WM = WhisperModel(_SNAP, device="cpu", compute_type="int8")
_ONES = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split()
_TENS = "_ _ twenty thirty forty fifty sixty seventy eighty ninety".split()
def _n2w(n): return _ONES[n] if n < 20 else _TENS[n // 10] + ("" if n % 10 == 0 else " " + _ONES[n % 10])
def _norm(s):
    s = re.sub(r"\d+", lambda m: _n2w(int(m.group())) if int(m.group()) < 100 else m.group(), s.lower().replace("-", " "))
    s = re.sub(r"[^a-z]", "", s)
    for a_, b_ in (("cloking", "cloaking"), ("capitol", "capital"), ("authorised", "authorized")): s = s.replace(a_, b_)
    return s
def final_asr(out, text):
    segs, _ = _WM.transcribe(resample_poly(out, 2, 3).astype(np.float32), language="en", beam_size=5, temperature=0.0)
    hyp = " ".join(s.text for s in segs).strip()
    return hyp, _norm(hyp) == _norm(text)

ap = argparse.ArgumentParser(); ap.add_argument("--voice", default=""); ap.add_argument("--ids", default="")
a = ap.parse_args()
prof = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "original_profile.json")))
TARGET = {"EVA": dict(lufs=prof["EVA"]["lufs"][1], ceil=-4.5), "CABAL": dict(lufs=prof["CABAL"]["lufs"][1], ceil=-0.5)}
CHAIN_PARAMS = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "chain_params.json"))) if os.path.exists(os.path.join(os.path.dirname(os.path.abspath(__file__)), "chain_params.json")) else {}

def avg_psd(files, sr_target=22050, key=None):
    ps = []
    for fn in files:
        y, sr = sf.read(fn, dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
        if sr != sr_target: y = resample_poly(y, sr_target, sr)
        f, p = welch(y, sr_target, nperseg=1024); ps.append(p / (p.sum() + 1e-18))
    return f, np.mean(ps, 0)

def make_eq(voice, raw_files):
    """smoothed ratio of original-announcer long-term spectrum to raw-take long-term spectrum"""
    orig = glob.glob(os.path.join(VOICES, voice, "*-I*.wav"))
    f, po = avg_psd(orig); _, pr = avg_psd(raw_files)
    d = 10 * np.log10(po + 1e-14) - 10 * np.log10(pr + 1e-14)
    cf = np.array([60, 100, 150, 220, 320, 450, 650, 900, 1300, 1800, 2500, 3400, 4500, 6000, 8000, 10000])
    out = []
    for c in cf:
        m = (f > c / 1.25) & (f < c * 1.25); out.append(np.mean(d[m]))
    out = np.clip(np.array(out) - np.mean(out[4:11]), -9, 9)
    out[cf < 100] = np.minimum(out[cf < 100], 0)
    return cf, out

def best_takes(voice, rows, scores):
    sel = {}
    for r in rows:
        cand = [v for k, v in scores.items() if v["id"] == r["id"]]
        def key(v): return (v["wer"], v["gap"] > 0.5, v["dur"] > r["max_length_sec"], v["clip"] > 0, abs(v["dur"] - 0.6 * r["max_length_sec"]))
        cand.sort(key=key); sel[r["id"]] = cand
    return sel

if __name__ == "__main__":
    voices = [a.voice] if a.voice else ["EVA", "CABAL"]
    for voice in voices:
        rows = [r for r in lines() if r["voice"] == voice]
        scores = json.load(open(os.path.join(WORK, f"scores_{voice}.json")))
        sel = best_takes(voice, rows, scores)
        # EQ curve from the bulk of the passing takes
        passing = [os.path.join(WORK, "raw", voice, f"{v[0]['id']}_{v[0]['take']}.wav") for v in sel.values() if v and v[0]["wer"] == 0]
        eq = make_eq(voice, passing)
        json.dump(dict(f=eq[0].tolist(), db=[round(float(x), 2) for x in eq[1]]), open(os.path.join(WORK, f"eq_{voice}.json"), "w"))
        # iterative band-balance refinement: render the best takes, compare band energies with the originals, add the difference to the EQ
        cf, db_ = eq[0].astype(float), eq[1].astype(float)
        centers = np.array([np.sqrt(max(lo, 60) * hi) for lo, hi in zip(BANDS, BANDS[1:])])
        tgt = np.array(prof[voice]["bands_db"])
        for it in range(3):
            sp = []
            for v_ in list(sel.values())[::2]:
                y_, _ = sf.read(os.path.join(WORK, "raw", voice, f"{v_[0]['id']}_{v_[0]['take']}.wav"), dtype="float32")
                sp.append(spectrum_bands(finish(y_, voice, TARGET[voice], (cf, db_), CHAIN_PARAMS.get(voice)), 22050))
            diff = np.clip(tgt - np.mean(sp, 0), -8, 8); print(voice, "eq iter", it, np.round(diff, 1))
            db_ = db_ + np.interp(np.log(cf), np.log(centers), diff) * 0.8
        eq = (cf, db_)
        json.dump(dict(f=cf.tolist(), db=[round(float(x), 2) for x in db_]), open(os.path.join(WORK, f"eq_{voice}.json"), "w"))
        os.makedirs(os.path.join(SPEECH, voice), exist_ok=True); os.makedirs(os.path.join(WORK, "best_raw", voice), exist_ok=True)
        results = {}
        for r in rows:
            if a.ids and r["id"] not in a.ids.split(","): continue
            cand = sel[r["id"]]; chosen = None; reasons = []
            for v in cand:
                src = os.path.join(WORK, "raw", voice, f"{v['id']}_{v['take']}.wav")
                y, sr = sf.read(src, dtype="float32")
                out = finish(y, voice, TARGET[voice], eq, CHAIN_PARAMS.get(voice)); sq = False
                if len(out) / 22050 > r["max_length_sec"] and v["wer"] <= 0:
                    out = finish(y, voice, TARGET[voice], eq, CHAIN_PARAMS.get(voice), squeeze=True); sq = True
                v["squeezed"] = sq
                dur = len(out) / 22050; gap = longest_silence(out.astype(np.float64), 22050)
                hyp2, asr_ok = final_asr(out, r["text"]); v["final_hyp"] = hyp2
                ok = asr_ok and v["wer"] <= 0.0 and dur <= r["max_length_sec"] and gap <= 0.5 and clip_fraction(out) == 0
                why = [] if ok else [f"take {v['take']}: " + ", ".join(x for x in [f"asr '{v['hyp']}' (wer {v['wer']})" if v["wer"] > 0 else ("final-asr '" + hyp2 + "'" if not asr_ok else ""), f"len {dur:.2f}>{r['max_length_sec']}" if dur > r["max_length_sec"] else "", f"gap {gap:.2f}s" if gap > 0.5 else "", "clip" if clip_fraction(out) else ""] if x)]
                reasons += why
                if ok: chosen = (v, out, src); break
            status = "generated"
            if chosen is None:  # best-effort: keep least-bad for the user to hear, mark redo
                v = cand[0]; src = os.path.join(WORK, "raw", voice, f"{v['id']}_{v['take']}.wav")
                y, sr = sf.read(src, dtype="float32"); chosen = (v, finish(y, voice, TARGET[voice], eq, CHAIN_PARAMS.get(voice)), src); status = "needs redo"
            v, out, src = chosen
            sf.write(os.path.join(SPEECH, voice, f"{r['id']}.wav"), out, 22050, subtype="PCM_16")
            shutil.copy2(src, os.path.join(WORK, "best_raw", voice, f"{r['id']}.wav"))
            results[r["id"]] = dict(voice=voice, text=r["text"], status=status, take=v["take"], asr=v.get("final_hyp", v["hyp"]), wer=float(v["wer"]), dur=round(float(len(out) / 22050), 2),
                                    lufs=round(float(lufs(out, 22050)), 1), peak=round(float(db(np.abs(out).max())), 1), squeezed=bool(v.get("squeezed")), notes="; ".join(reasons))
        rp = os.path.join(WORK, f"final_{voice}.json"); old = json.load(open(rp)) if os.path.exists(rp) else {}
        old.update(results); json.dump(old, open(rp, "w"), indent=1)
        print(voice, len(results), "written;", sum(1 for x in results.values() if x["status"] != "generated"), "needs redo")
