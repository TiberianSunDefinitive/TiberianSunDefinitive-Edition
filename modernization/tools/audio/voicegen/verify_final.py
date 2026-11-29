"""Re-check finished files: format, loudness, peak, bandwidth, spectral balance vs originals, and a second ASR pass on the final WAVs.
Run with OmniVoice venv python -I verify_final.py"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import csv, glob, json, os, sys, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from common import *
from measure import lufs, db, spectrum_bands, rolloff, BANDS
from dsp import longest_silence, clip_fraction
from scipy.signal import resample_poly
from faster_whisper import WhisperModel
import importlib.util
SNAP = glob.glob((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub\\models--Systran--faster-whisper-small.en\\snapshots\\*'))[0]
wm = WhisperModel(SNAP, device="cpu", compute_type="int8")
prof = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "original_profile.json")))
rows = {(r["id"], r["voice"]): r for r in lines()}
report = {}
for v in ("EVA", "CABAL"):
    L = []; sp = []; bad = []
    for r in [r for r in lines() if r["voice"] == v]:
        fn = os.path.join(SPEECH, v, r["id"] + ".wav"); y, sr = sf.read(fn, dtype="float32"); info = sf.info(fn)
        assert sr == 22050 and y.ndim == 1 and info.subtype == "PCM_16", fn
        segs, _ = wm.transcribe(resample_poly(y, 2, 3).astype(np.float32), language="en", beam_size=5, temperature=0.0)
        hyp = " ".join(s.text for s in segs)
        L.append((lufs(y, sr), db(np.abs(y).max()), rolloff(y, sr), len(y) / sr)); sp.append(spectrum_bands(y, sr))
        bad.append((r["id"], hyp)) 
    a = np.array(L)
    report[v] = dict(lufs_med=float(np.median(a[:, 0])), lufs_range=[float(a[:, 0].min()), float(a[:, 0].max())], peak_med=float(np.median(a[:, 1])), peak_max=float(a[:, 1].max()),
                     rolloff99_med=float(np.median(a[:, 2])), bands=[round(float(x), 1) for x in np.mean(sp, 0)], orig_bands=prof[v]["bands_db"],
                     orig_lufs_med=prof[v]["lufs"][1], orig_rolloff_med=prof[v]["rolloff99"][1], final_asr={i: h for i, h in bad})
    print(v, {k: x for k, x in report[v].items() if k != "final_asr"})
json.dump(report, open(os.path.join(WORK, "verify.json"), "w"), indent=1)
