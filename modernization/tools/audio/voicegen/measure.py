"""Measure loudness/spectrum helpers + original-announcer profile.  Run: py -I measure.py  (needs numpy, scipy, soundfile; use the OmniVoice venv python)."""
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
import numpy as np, soundfile as sf
from scipy.signal import lfilter, butter, sosfilt, resample_poly

VOICES = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices')
BANDS = [0, 150, 300, 1000, 2000, 3400, 5000, 7000, 9000, 11025]

def mono(y):
    return y if y.ndim == 1 else y.mean(axis=1)

def k_weight(y, sr):
    # BS.1770 K-weighting via bilinear-transformed 48k biquads, re-derived for sr
    def shelf(fs):
        f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196
        K = np.tan(np.pi * f0 / fs); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416
        a0 = 1 + K / Q + K * K
        b = [(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0]
        a = [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0]
        return b, a
    def hp(fs):
        f0, Q = 38.13547087602444, 0.5003270373238773
        K = np.tan(np.pi * f0 / fs)
        a = [1, 2 * (K * K - 1) / (1 + K / Q + K * K), (1 - K / Q + K * K) / (1 + K / Q + K * K)]
        return [1, -2, 1], a
    b, a = shelf(sr); y = lfilter(b, a, y)
    b, a = hp(sr); return lfilter(b, a, y)

def lufs(y, sr):
    z = k_weight(y, sr); n = int(0.4 * sr); hop = int(0.1 * sr)
    if len(z) < n: return -70.0
    ms = np.array([np.mean(z[i:i + n] ** 2) for i in range(0, len(z) - n + 1, hop)])
    l = -0.691 + 10 * np.log10(ms + 1e-12)
    g = ms[l > -70]
    if len(g) == 0: return -70.0
    rel = -0.691 + 10 * np.log10(g.mean()) - 10
    g = ms[l > rel]
    return float(-0.691 + 10 * np.log10(g.mean() + 1e-12)) if len(g) else -70.0

def db(x): return 20 * np.log10(max(x, 1e-9))

def active_rms_db(y, sr, thr_db=-45):
    w = int(0.02 * sr); n = len(y) // w
    fr = y[:n * w].reshape(n, w); e = np.sqrt((fr ** 2).mean(1)); m = e > 10 ** (thr_db / 20)
    return db(np.sqrt((fr[m] ** 2).mean())) if m.any() else -90.0

def spectrum_bands(y, sr):
    S = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2; f = np.fft.rfftfreq(len(y), 1 / sr)
    e = [S[(f >= a) & (f < b)].sum() for a, b in zip(BANDS, BANDS[1:])]
    e = np.array(e) + 1e-12
    return 10 * np.log10(e / e.sum())

def welch_db(y, sr, nper=2048):
    from scipy.signal import welch
    f, p = welch(y, sr, nperseg=nper); return f, 10 * np.log10(p + 1e-14)

def rolloff(y, sr, pct=0.99):
    f, p = welch_db(y, sr); lin = 10 ** (p / 10); c = np.cumsum(lin) / lin.sum()
    return float(f[np.searchsorted(c, pct)])

def profile(voice):
    files = sorted(glob.glob(os.path.join(VOICES, voice, "*-I*.wav")))
    rows = []; specs = []
    for p in files:
        y, sr = sf.read(p, dtype="float32"); y = mono(y)
        rows.append(dict(f=os.path.basename(p), sr=sr, dur=len(y) / sr, peak=db(np.abs(y).max()),
                         rms=active_rms_db(y, sr), lufs=lufs(y, sr), roll=rolloff(y, sr)))
        specs.append(spectrum_bands(y, sr))
    return rows, np.mean(specs, 0)

if __name__ == "__main__":
    out = {}
    for v in ("EVA", "CABAL"):
        rows, sp = profile(v)
        pc = lambda k, q: float(np.percentile([r[k] for r in rows], q))
        out[v] = dict(n=len(rows), sr=sorted(set(r["sr"] for r in rows)),
                      dur=[pc("dur", 10), pc("dur", 50), pc("dur", 90)],
                      peak=[pc("peak", 10), pc("peak", 50), pc("peak", 90)],
                      rms=[pc("rms", 10), pc("rms", 50), pc("rms", 90)],
                      lufs=[pc("lufs", 10), pc("lufs", 50), pc("lufs", 90)],
                      rolloff99=[pc("roll", 10), pc("roll", 50), pc("roll", 90)],
                      band_edges=BANDS, bands_db=[round(float(x), 1) for x in sp])
        print(v, json.dumps(out[v]))
    json.dump(out, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "original_profile.json"), "w"), indent=1)
