"""Which FSNODM01 caption segments share the voice of the briefing monologue (81.9 to 124.8 s)? Median F0 (librosa pyin) and mean MFCC distance of
each segment of the separated vocals to the monologue's centroid. Analysis only, nothing played."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, re, numpy as np, soundfile as sf, librosa
W = (_SUN_DEV.replace("/", "\\") + '\\modernization\\audio\\_work\\slavik')
y, sr = sf.read(os.path.join(W, "FSNODM01_vocals.wav"), dtype="float32")
segs = []
for ln in open((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\captions\\src_draft\\FSNODM01.txt'), encoding="utf-8"):
    m = re.match(r"(\d+\.\d+) (\d+\.\d+) \| \| (.*?)(\s+##.*)?$", ln.rstrip())
    if m and float(m.group(2)) - float(m.group(1)) > 1.0: segs.append((float(m.group(1)), float(m.group(2)), m.group(3)))
def feat(a, b):
    x = y[int(a * sr):int(b * sr)]
    f0, vf, _ = librosa.pyin(x, fmin=60, fmax=300, sr=sr)
    f0 = f0[vf & ~np.isnan(f0)]
    mf = librosa.feature.mfcc(y=x, sr=sr, n_mfcc=20)[1:].mean(1)
    return (float(np.median(f0)) if len(f0) else float("nan")), mf
F = [feat(a, b) for a, b, _ in segs]
mono = [i for i, (a, b, t) in enumerate(segs) if a >= 81.5]
cen = np.mean([F[i][1] for i in mono], 0); f0m = np.nanmedian([F[i][0] for i in mono])
print("monologue median F0", round(f0m, 1))
for (a, b, t), (f0, mf) in zip(segs, F):
    print(f"{a:7.2f} {b:7.2f} f0={f0:6.1f} mfccdist={np.linalg.norm(mf - cen):6.1f}  {t[:60]}")
