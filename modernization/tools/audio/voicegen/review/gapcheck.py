"""Pause at a named word boundary, located by splitting the file at each energy gap and transcribing both halves.
A gap = frames more than THR dB under the 95th-percentile 5 ms frame, 30 ms or longer, runs separated by 10 ms or less merged.
Run: OmniVoice venv python -I gapcheck.py"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV, WORK as _SUN_WORK
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import csv, difflib, glob, json, os, re, sys
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from audiocheck import frames, norm, words_of, SPEECH, VOICES
tl = (_SUN_WORK + '/Reference/OmniVoice/.venv/Lib/site-packages/torch/lib').replace("/", os.sep)
os.environ["PATH"] = tl + os.pathsep + os.environ.get("PATH", ""); os.add_dll_directory(tl)
from faster_whisper import WhisperModel
snap = lambda n: glob.glob(os.path.join((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub'), n, "snapshots", "*"))[0]
try:
    WM = WhisperModel(snap("models--Systran--faster-whisper-large-v3"), device="cuda", compute_type="float16"); list(WM.transcribe(np.zeros(16000, np.float32), language="en")[0]); DEV = "cuda"
except Exception as ex:
    print("cuda failed", ex); WM = WhisperModel(snap("models--Systran--faster-whisper-large-v3"), device="cpu", compute_type="int8"); DEV = "cpu"
SM = WhisperModel(snap("models--Systran--faster-whisper-small.en"), device="cpu", compute_type="int8")

def asr(model, y, sr):
    z = resample_poly(y, 16000, sr).astype(np.float32); pad = np.zeros(4800, np.float32); z = np.concatenate([pad, z, pad])
    segs, _ = model.transcribe(z, language="en", beam_size=5, vad_filter=False, temperature=0.0, condition_on_previous_text=False)
    return " ".join(s.text.strip() for s in segs).strip()

def gaps_at(y, sr, thr):
    e, w = frames(y, sr); ref = np.percentile(e, 95); act = e > ref + thr; idx = np.where(act)[0]; a, b = idx[0], idx[-1]
    runs = []; i = a
    while i <= b:
        if not act[i]:
            j = i
            while j <= b and not act[j]: j += 1
            runs.append([i, j]); i = j
        else: i += 1
    merged = []
    for r in runs:
        if merged and r[0] - merged[-1][1] <= 2: merged[-1][1] = r[1]
        else: merged.append(r)
    return [(round(i * w, 3), round(j * w, 3)) for i, j in merged if (j - i) * w >= 0.03]

def boundary_gaps(y, sr, text, thr=-20):
    """returns {k: (gap seconds, start, end, hyp1, hyp2, score)} for every gap that falls between word k and word k+1."""
    W = words_of(text); out = {}
    if len(W) < 2: return out
    for g0, g1 in gaps_at(y, sr, thr):
        c = int((g0 + g1) / 2 * sr); a, b = y[:c], y[c:]
        if len(a) < 0.08 * sr or len(b) < 0.08 * sr: continue
        best = None
        for model in (WM, SM):
            h1, h2 = asr(model, a, sr), asr(model, b, sr); n1, n2 = norm(h1), norm(h2)
            for k in range(1, len(W)):
                p, s = norm(" ".join(W[:k])), norm(" ".join(W[k:]))
                r1 = difflib.SequenceMatcher(None, n1, p).ratio(); r2 = difflib.SequenceMatcher(None, n2, s).ratio()
                if min(r1, r2) >= 0.6 and (best is None or r1 + r2 > best[0]): best = (r1 + r2, k, h1, h2)
            if best and best[0] >= 1.7: break
        if best:
            k = best[1]
            if k not in out or g1 - g0 > out[k][0]: out[k] = (round(g1 - g0, 3), g0, g1, best[2], best[3], round(best[0], 2))
    return out

def main():
    A = json.load(open(os.path.join(HERE, "audiocheck.json"))); outp = os.path.join(HERE, "gapcheck.json")
    res = json.load(open(outp)) if os.path.exists(outp) else {"files": {}, "orig": {}, "pass1": {}, "dev": DEV}
    MIN = {"period": 0.14, "warning": 0.14, "beat": 0.09, "short": 0.07}; n = 0
    def save(): json.dump(res, open(outp, "w"), indent=1)
    for key, a in A["files"].items():
        if "dur" not in a or key in res["files"]: continue
        y, sr = sf.read(a["path"], dtype="float64"); bg = boundary_gaps(y, sr, a["text"]); kind = a.get("kind"); bg16 = {}
        if kind in MIN and bg.get(a["k"], (0,))[0] < MIN[kind]: bg16 = boundary_gaps(y, sr, a["text"], -16)
        res["files"][key] = dict(text=a["text"], kind=kind, k=a.get("k"), all20=gaps_at(y, sr, -20), bg={str(k): v for k, v in bg.items()}, bg16={str(k): v for k, v in bg16.items()})
        print(key, kind, a.get("k"), {k: float(v[0]) for k, v in bg.items()}, {k: float(v[0]) for k, v in bg16.items()}, flush=True); n += 1
        if n % 8 == 0: save()
    save()
    P = {(r["voice"], r["vox_id"]): r for r in csv.DictReader(open((_SUN_DEV.replace("/", "\\") + '\\modernization\\docs\\_triage\\voice-lines-pass2.csv'), encoding="utf-8-sig"))}
    for p in sorted(glob.glob(os.path.join(SPEECH, "_work", "pass1", "*", "*.wav"))):
        v = os.path.basename(os.path.dirname(p)); vid = os.path.splitext(os.path.basename(p))[0]; row = P.get((v, vid)); key = f"{v}/{vid}"
        if not row or row["action"] != "retake" or key in res["pass1"]: continue          # same text in both passes: a like-for-like pause comparison
        y, sr = sf.read(p, dtype="float64"); bg = boundary_gaps(y, sr, row["text"])
        res["pass1"][key] = dict(text=row["text"], all20=gaps_at(y, sr, -20), bg={str(k): v_ for k, v_ in bg.items()}); print("pass1", key, {k: float(v_[0]) for k, v_ in bg.items()}, flush=True)
    save()
    T = list(csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")))
    for r in T:
        key = f"{r['folder']}/{r['id']}"
        if key not in A["orig"] or key in res["orig"]: continue
        W = words_of(r["text"])
        if not (2 <= len(W) <= 7): continue
        y, sr = sf.read(os.path.join(VOICES, r["folder"], r["file"]), dtype="float64"); y = y if y.ndim == 1 else y.mean(1)
        bg = boundary_gaps(y, sr, r["text"]); punct = [len(words_of(r["text"][:m.end()])) for m in re.finditer(r"[A-Za-z0-9][.,:;](?=\s+[A-Za-z0-9])", r["text"])]
        res["orig"][key] = dict(text=r["text"], nwords=len(W), punct=punct, all20=gaps_at(y, sr, -20), bg={str(k): v for k, v in bg.items()})
        print(key, r["text"], {k: float(v[0]) for k, v in bg.items()}, flush=True); n += 1
        if n % 8 == 0: save()
    save(); print("done")
if __name__ == "__main__": main()
