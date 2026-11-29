"""Second opinion on the finished pass-2 files with a larger recogniser (faster-whisper large-v3 from the local cache, GPU), padded and unpadded.
Run: OmniVoice venv python -I pass2_verify2.py   -> Speech/_work/pass2/verify_large.json ; prints files where large-v3 does not hear the exact text."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import glob, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
from faster_whisper import WhisperModel
from common import WORK, SPEECH
import pass2_lines, pass2_asr as A
snap = glob.glob((_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models\\hub\\models--Systran--faster-whisper-large-v3\\snapshots\\*'))[0]
wm = WhisperModel(snap, device="cpu", compute_type="int8", cpu_threads=16)
def tr(y, pad):
    y = resample_poly(y, 16000, 22050).astype(np.float32)
    if pad: y = np.concatenate([np.zeros(3200, np.float32), y, np.zeros(3200, np.float32)])
    segs, _ = wm.transcribe(y, language="en", beam_size=5, vad_filter=False, temperature=0.0, condition_on_previous_text=False)
    return " ".join(s.text for s in segs).strip()
out = {}; bad = []
for r in pass2_lines.load(("retake", "reword", "new")):
    fn = os.path.join(SPEECH, r["voice"], r["vox_id"] + ".wav"); y, sr = sf.read(fn, dtype="float32")
    a, b = tr(y, True), tr(y, False); ok = A.match(r["text"], a) and A.match(r["text"], b)
    out[f"{r['voice']}/{r['vox_id']}"] = dict(text=r["text"], padded=a, unpadded=b, ok=bool(ok))
    if not ok: bad.append((r["voice"], r["vox_id"], r["text"], a, b))
json.dump(out, open(os.path.join(WORK, "pass2", "verify_large.json"), "w"), indent=1)
print(len(out), "files;", len(bad), "not heard exactly by large-v3")
for b in bad: print(" ", *b)
