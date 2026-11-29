"""Slavik reference extraction (read-only on the game's files). Source: the game's own cutscene FSNODM01 (Firestorm Nod intro, Slavik's briefing
to the Commander, 81.9 s to 124.8 s by Captions/en and tools/captions/src_draft/FSNODM01.txt). The decoded track (cc_extract cache) is separated
with the project's Hybrid Demucs (cc_separate.separate) and the vocals are cut into the caption segments under
modernization/audio/_work/slavik/. Nothing is played. Run with the OmniVoice venv and -I."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, json
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\audio\\cabal_cutscenes'))
import numpy as np, soundfile as sf
import cc_extract as X, cc_separate as S
W = (_SUN_DEV.replace("/", "\\") + '\\modernization\\audio\\_work\\slavik'); os.makedirs(W, exist_ok=True)
name = "FSNODM01"; src = X.movie_sources()
voc = S.sep_movie(name, src)                                   # (n, 2) 22050 vocals stem
raw = X.decode(name, src[name])
sf.write(os.path.join(W, name + "_vocals.wav"), voc.mean(1), X.SR, subtype="PCM_16")
sf.write(os.path.join(W, name + "_mix_81-125.wav"), raw[int(81.5 * X.SR):int(125 * X.SR)].mean(1), X.SR, subtype="PCM_16")
print("vocals", len(voc) / X.SR, "s")
