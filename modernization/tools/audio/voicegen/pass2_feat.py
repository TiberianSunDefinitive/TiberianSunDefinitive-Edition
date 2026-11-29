"""Delivery / tone features used to compare generated lines with the original announcer recordings (F0 statistics, level dynamics, spectrum)."""
import numpy as np
import librosa
from pass2_metrics import frames
from measure import rolloff

THIRD_OCT = np.array([100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000], float)

def f0_stats(y, sr):
    y = np.asarray(y, np.float32)
    f0, vf, vp = librosa.pyin(y, fmin=70, fmax=420, sr=sr, frame_length=1024, hop_length=256)
    f = f0[vf & ~np.isnan(f0)]
    if len(f) < 5: return dict(f0_med=float("nan"), f0_std_st=float("nan"), f0_range_st=float("nan"))
    st = 12 * np.log2(f / np.median(f))
    return dict(f0_med=float(np.median(f)), f0_std_st=float(np.std(st)), f0_range_st=float(np.percentile(st, 95) - np.percentile(st, 5)))

def ltas(y, sr):
    """long-term average spectrum in 1/3-octave bands (dB re total), speech frames only"""
    e, w = frames(y, sr, 0.01); n = int(0.01 * sr); k = len(y) // n
    fr = y[:k * n].reshape(k, n); act = e[:k] > np.percentile(e, 95) - 30
    if act.sum() < 3: return np.full(len(THIRD_OCT), -90.0)
    seg = fr[act] * np.hanning(n); S = (np.abs(np.fft.rfft(seg, 2048, axis=1)) ** 2).mean(0); f = np.fft.rfftfreq(2048, 1 / sr)
    out = [S[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() for c in THIRD_OCT]
    out = 10 * np.log10(np.array(out) + 1e-12); return out - 10 * np.log10(10 ** (out / 10)).sum() if False else out - out.max()

def dynamics(y, sr):
    e, w = frames(y, sr, 0.02); ref = np.percentile(e, 95); a = e[e > ref - 30]
    return dict(dyn_p90_p10=float(np.percentile(a, 90) - np.percentile(a, 10)), dyn_std=float(np.std(a)))

def features(y, sr):
    d = dict(roll=rolloff(y, sr)); d.update(f0_stats(y, sr)); d.update(dynamics(y, sr)); return d
