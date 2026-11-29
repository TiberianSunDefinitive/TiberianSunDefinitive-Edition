"""Re-checks the 98 installed h22 files as they are on disk: format, size against the engine buffer, transcription (padded and unpadded), loudness and peak
against the medians of the other files in the same folder, clipping. Writes Speech/_work/h22_eva/verify.json."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, json, wave
VG = (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio\\voicegen'); HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); sys.path.insert(0, VG)
import numpy as np, soundfile as sf
from lines_h22 import ROWS
import pass2_asr as A
from measure import lufs
A._ALIAS = A._ALIAS + (("soulsurvivor", "solesurvivor"),)
SP = r"C:\Westwood\SUN\Speech"; ids = {r[1] for r in ROWS}; out = {}; bad = []
for voice in ("CABAL", "EVA"):
    others = [f for f in os.listdir(os.path.join(SP, voice)) if f.endswith(".wav") and f[:-4] not in ids]
    ref = np.median([lufs(sf.read(os.path.join(SP, voice, f), dtype="float64")[0], 22050) for f in others])
    for take, vid, text, stem in ROWS:
        p = os.path.join(SP, voice, vid + ".wav"); w = wave.open(p); fmt = (w.getnchannels(), w.getsampwidth(), w.getframerate()); w.close()
        y, sr = sf.read(p, dtype="float32"); L = lufs(y.astype(np.float64), sr); pk = 20 * np.log10(np.abs(y).max() + 1e-12)
        h1 = A.transcribe(y, sr); h2 = A.transcribe_unpadded(y, sr); why = []
        if fmt != (1, 2, 22050): why.append(f"format {fmt}")
        if os.path.getsize(p) > 126000: why.append("over engine buffer")
        if not A.match(text, h1): why.append(f"asr '{h1}'")
        if not A.match(text, h2): why.append(f"unpadded asr '{h2}'")
        if np.abs(y).max() >= 0.999: why.append("clipped")
        out[f"{voice}/{vid}"] = dict(sec=round(len(y) / sr, 3), bytes=os.path.getsize(p), lufs=round(float(L), 1), peak=round(float(pk), 1), asr=h1, asr_unpadded=h2, why=why)
        if why: bad.append((voice, vid, why))
    v = [out[f"{voice}/{r[1]}"]["lufs"] for r in ROWS]
    print(f"{voice}: other {len(others)} files median {ref:.1f} LUFS; new 49 median {np.median(v):.1f}, range {min(v)} to {max(v)}; longest {max(out[f'{voice}/{r[1]}']['sec'] for r in ROWS)} s")
json.dump(out, open(os.path.join(SP, "_work", "h22_eva", "verify.json"), "w"), indent=1)
print(len(bad), "with findings"); [print(" ", *b) for b in bad]
