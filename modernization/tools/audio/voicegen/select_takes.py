"""Score raw takes (faster-whisper small.en on CPU + signal checks) and write scores.json
Run: OmniVoice venv python -I select_takes.py --voice EVA [--tag-glob '*']"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import argparse, glob, json, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from common import *
from dsp import trim, longest_silence, clip_fraction
from faster_whisper import WhisperModel

ap = argparse.ArgumentParser(); ap.add_argument("--voice", required=True); ap.add_argument("--ids", default="")
a = ap.parse_args()
SNAP = glob.glob((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub\\models--Systran--faster-whisper-small.en\\snapshots\\*'))[0]
wm = WhisperModel(SNAP, device="cpu", compute_type="int8")
ONES = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split()
TENS = "_ _ twenty thirty forty fifty sixty seventy eighty ninety".split()
def n2w(n):
    if n < 20: return ONES[n]
    return TENS[n // 10] + ("" if n % 10 == 0 else " " + ONES[n % 10])
def norm(s):
    s = s.lower().replace("-", " ").replace("hunter seeker", "hunter seeker")
    s = re.sub(r"\d+", lambda m: n2w(int(m.group())) if int(m.group()) < 100 else m.group(), s)
    s = s.replace("e.m.p.", "emp").replace("e m p", "emp").replace("e. m. p.", "emp")
    s = re.sub(r"[^a-z ]", " ", s); return s.split()
def wer(ref, hyp):
    d = list(range(len(hyp) + 1))
    for i, r in enumerate(ref, 1):
        p, d[0] = d[0], i
        for j, h in enumerate(hyp, 1):
            p, d[j] = d[j], min(d[j] + 1, d[j - 1] + 1, p + (r != h))
    return d[-1] / max(1, len(ref))
rows = {r["id"]: r for r in lines() if r["voice"] == a.voice}
res = {}
sp = os.path.join(WORK, f"scores_{a.voice}.json")
if os.path.exists(sp): res = json.load(open(sp))
for fn in sorted(glob.glob(os.path.join(WORK, "raw", a.voice, "*.wav"))):
    base = os.path.basename(fn)[:-4]; vid, tk = base.rsplit("_", 1)
    if vid not in rows or (a.ids and vid not in a.ids.split(",")): continue
    if base in res: continue
    y, sr = sf.read(fn, dtype="float32"); yt = trim(y.astype(np.float64), sr)
    from scipy.signal import resample_poly as _rp
    y16 = _rp(y.astype(np.float32), 2, 3).astype(np.float32)
    segs, _ = wm.transcribe(y16, language="en", beam_size=5, vad_filter=False, temperature=0.0)
    hyp = " ".join(s.text for s in segs).strip()
    rn, hn = norm(rows[vid]["text"]), norm(hyp)
    w = 0.0 if "".join(rn) == "".join(hn) else wer(rn, hn)   # 'drop zone' == 'dropzone'
    res[base] = dict(id=vid, take=tk, hyp=hyp, wer=round(w, 3), dur=round(len(yt) / sr, 3), peak=round(float(np.abs(y).max()), 3),
                     clip=round(clip_fraction(y), 5), gap=round(longest_silence(yt, sr), 3), maxlen=rows[vid]["max_length_sec"])
    print(base, res[base]["wer"], res[base]["dur"], res[base]["gap"], "|", hyp, flush=True)
json.dump(res, open(sp, "w"), indent=1)
