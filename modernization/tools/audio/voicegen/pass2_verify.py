"""Independent re-check of the FINISHED pass-2 files as they are on disk (format, transcription with and without edge padding, length, loudness, clipping, leading breath,
tail, internal silence, pause position/length, bandwidth) plus the pass-2 report numbers. Run: OmniVoice venv python -I pass2_verify.py [--voice EVA]
Writes Speech/_work/pass2/verify.json and prints failures."""
import argparse, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
from common import WORK, SPEECH
import pass2_lines, pass2_asr as A
from pass2_build import check_final, TARGET, MAX_BYTES
from pass2_asr import transcribe, match

ap = argparse.ArgumentParser(); ap.add_argument("--voice", default=""); a = ap.parse_args()
fin = json.load(open(os.path.join(WORK, "pass2", "final.json")))
rows = {(r["voice"], r["vox_id"]): r for r in pass2_lines.load(("retake", "reword", "new"))}
out = {}; bad = []
for (v, vid), r in rows.items():
    if a.voice and v != a.voice: continue
    fn = os.path.join(SPEECH, v, vid + ".wav")
    if not os.path.exists(fn): bad.append((v, vid, "file missing")); continue
    info = sf.info(fn); y, sr = sf.read(fn, dtype="float32")
    why = []
    if sr != 22050 or y.ndim != 1 or info.subtype != "PCM_16": why.append(f"format {sr} Hz ch={info.channels} {info.subtype}")
    relaxed = bool(fin.get(f"{v}/{vid}", {}).get("relaxed"))
    ok, d, w2 = check_final(y, r, v, None, relax=relaxed); why += w2
    un = A.transcribe_unpadded(y, 22050); d["asr_unpadded"] = un
    if not match(r["text"], un): why.append(f"unpadded asr '{un}'")
    out[f"{v}/{vid}"] = dict(ok=not why, why=why, relaxed=relaxed, **d)
    if why: bad.append((v, vid, "; ".join(why)))
json.dump(out, open(os.path.join(WORK, "pass2", "verify.json"), "w"), indent=1, default=float)
print(len(out), "files checked;", len(bad), "with findings")
for b in bad: print(" ", *b)
