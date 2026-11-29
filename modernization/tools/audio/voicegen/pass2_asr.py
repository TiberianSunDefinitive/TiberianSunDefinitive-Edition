"""ASR check (faster-whisper small.en, cached, CPU) with the text normalisation used in pass 1."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import glob, os, re
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"   # Hugging Face models live in the project (see cabal_cutscenes/README.md), never in the user cache
import numpy as np
from scipy.signal import resample_poly
from faster_whisper import WhisperModel
_SNAP = glob.glob((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub\\models--Systran--faster-whisper-small.en\\snapshots\\*'))[0]
_WM = None
_ONES = "zero one two three four five six seven eight nine ten eleven twelve thirteen fourteen fifteen sixteen seventeen eighteen nineteen".split()
_TENS = "_ _ twenty thirty forty fifty sixty seventy eighty ninety".split()
_ALIAS = (("mecbay", "mechbay"), ("mecbae", "mechbay"), ("cloking", "cloaking"), ("capitol", "capital"), ("authorised", "authorized"), ("dropzone", "dropzone"), ("emp", "emp"))
def _n2w(n): return _ONES[n] if n < 20 else _TENS[n // 10] + ("" if n % 10 == 0 else " " + _ONES[n % 10])
def norm(s):
    s = s.lower().replace("&", " and ").replace("e.m.p.", "emp").replace("e. m. p.", "emp").replace("e m p", "emp").replace("m.c.v.", "mcv").replace("m. c. v.", "mcv").replace("m c v", "mcv").replace("g.d.i.", "gdi").replace("g. d. i.", "gdi")
    s = re.sub(r"\d+", lambda m: _n2w(int(m.group())) if int(m.group()) < 100 else m.group(), s.replace("-", " "))
    s = re.sub(r"[^a-z]", "", s)
    for a, b in _ALIAS: s = s.replace(a, b)
    return s
def transcribe(y, sr):
    global _WM
    if _WM is None: _WM = WhisperModel(_SNAP, device="cpu", compute_type="int8")
    y = np.asarray(y, np.float32)
    if sr != 16000: y = resample_poly(y, 16000, sr).astype(np.float32)
    y = np.concatenate([np.zeros(3200, np.float32), y, np.zeros(3200, np.float32)])   # 0.2 s of silence either side so edge words are not clipped by the recogniser
    segs, _ = _WM.transcribe(y, language="en", beam_size=5, vad_filter=False, temperature=0.0)
    return " ".join(s.text for s in segs).strip()
def match(text, hyp): return norm(text) == norm(hyp)
def transcribe_unpadded(y, sr):
    """as in pass 1: no silence added around the file (a stricter test of clipped first/last words)."""
    global _WM
    if _WM is None: _WM = WhisperModel(_SNAP, device="cpu", compute_type="int8")
    y = np.asarray(y, np.float32)
    if sr != 16000: y = resample_poly(y, 16000, sr).astype(np.float32)
    segs, _ = _WM.transcribe(y, language="en", beam_size=5, vad_filter=False, temperature=0.0)
    return " ".join(s.text for s in segs).strip()
