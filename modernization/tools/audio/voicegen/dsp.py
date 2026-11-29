"""Trim + tone/level matching.  Pure numpy/scipy."""
import numpy as np
from scipy.signal import butter, sosfilt, sosfiltfilt, resample_poly, firwin2, fftconvolve
from measure import lufs, db, active_rms_db

OUT_SR = 22050

def envelope_frames(y, sr, w=0.01):
    n = int(w * sr); k = len(y) // n
    return np.sqrt((y[:k * n].reshape(k, n) ** 2).mean(1) + 1e-14), n

def trim(y, sr, thr_db=-42, lead=0.04, tail=0.08):
    e, n = envelope_frames(y, sr); pk = e.max()
    idx = np.where(e > pk * 10 ** (thr_db / 20))[0]
    if len(idx) == 0: return y
    a = max(0, idx[0] * n - int(lead * sr)); b = min(len(y), (idx[-1] + 1) * n + int(tail * sr))
    y = y[a:b].copy(); f = int(0.01 * sr)
    y[:f] *= np.linspace(0, 1, f); y[-int(0.04 * sr):] *= np.linspace(1, 0, int(0.04 * sr))
    return y

def longest_silence(y, sr, thr_db=-45):
    """longest internal run below thr (relative to loud peak frame), excluding the ends"""
    e, n = envelope_frames(y, sr); q = e < e.max() * 10 ** (thr_db / 20)
    idx = np.where(~q)[0]
    if len(idx) == 0: return 0.0
    q = q[idx[0]:idx[-1] + 1]; best = cur = 0
    for v in q:
        cur = cur + 1 if v else 0; best = max(best, cur)
    return best * n / sr

def clip_fraction(y, thr=0.999):
    return float((np.abs(y) >= thr).mean())

def compress(y, sr, ratio, thresh_db, attack=0.004, release=0.08, makeup=True):
    a = np.exp(-1 / (attack * sr)); r = np.exp(-1 / (release * sr))
    x = np.abs(y); env = np.zeros_like(x); c = 0.0
    for i in range(len(x)):
        c = a * c + (1 - a) * x[i] if x[i] > c else r * c + (1 - r) * x[i]
        env[i] = c
    lev = 20 * np.log10(env + 1e-9); over = np.maximum(lev - thresh_db, 0)
    g = 10 ** (-(over * (1 - 1 / ratio)) / 20)
    return y * g

def limiter(y, ceil_db, sr, look=0.003, rel=0.05):
    c = 10 ** (ceil_db / 20); x = np.abs(y); L = max(1, int(look * sr))
    pk = np.maximum.accumulate(x[::-1])[::-1] if False else None
    # lookahead peak hold via sliding max
    from scipy.ndimage import maximum_filter1d, uniform_filter1d
    hold = maximum_filter1d(x, size=2 * L + 1, origin=-L)  # peak over next L samples
    g = np.minimum(1.0, c / np.maximum(hold, 1e-9))
    g = uniform_filter1d(g, size=L, mode="nearest"); g = np.minimum(g, c / np.maximum(x, 1e-9)).clip(0, 1)
    return y * g

def eq_match(y, sr, curve_f, curve_db):
    """apply a linear-phase FIR whose gain follows (curve_f, curve_db)."""
    f = np.concatenate([[0], curve_f, [sr / 2]]); g = np.concatenate([[curve_db[0]], curve_db, [curve_db[-1]]])
    h = firwin2(1023, f / (sr / 2), 10 ** (g / 20))
    return fftconvolve(y, h)[511:511 + len(y)]

def hpf(y, sr, fc=100, order=2): return sosfilt(butter(order, fc, "high", fs=sr, output="sos"), y)
def lpf(y, sr, fc=9000, order=4): return sosfilt(butter(order, fc, "low", fs=sr, output="sos"), y)

def eva_chain(y, sr, eq=None, p=None):
    p = p or {}
    y = hpf(y, sr, 120)
    bp = sosfilt(butter(3, [300, 3400], "bandpass", fs=sr, output="sos"), y)
    m = p.get("radio", 0.25); y = (1 - m) * y + m * bp
    if eq is not None: y = eq_match(y, sr, *eq)
    y = lpf(y, sr, 10000, 2)
    y = compress(y, sr, 2.5, -24)
    return y

def cabal_chain(y, sr, eq=None, p=None):
    p = p or {}
    y = hpf(y, sr, 80)
    if eq is not None: y = eq_match(y, sr, *eq)
    m = p.get("robotic", 0.35)
    d1, d2 = int(0.0045 * sr), int(0.0083 * sr)
    comb = y.copy(); comb[d1:] += 0.45 * y[:-d1]; comb[d2:] += 0.30 * y[:-d2]
    t = np.arange(len(y)) / sr
    ring = comb * (0.75 + 0.25 * np.sin(2 * np.pi * 55 * t))
    y = (1 - m) * y + m * ring
    low = sosfilt(butter(2, 220, "low", fs=sr, output="sos"), y); y = y + low * (10 ** (2 / 20) - 1)
    d = p.get("drive", 1.8); y = np.tanh(y * d) / np.tanh(d)
    y = lpf(y, sr, 10000, 2)
    y = compress(y, sr, 4.0, -26)
    return y

def squeeze_pauses(y, sr, keep=0.12, thr_db=-40):
    """shorten internal pauses longer than `keep` seconds (used only when a take is over its length budget)"""
    e, n = envelope_frames(y, sr); q = e < e.max() * 10 ** (thr_db / 20)
    idx = np.where(~q)[0]
    if len(idx) == 0: return y
    out = []; i = 0; k = int(keep / 0.01)
    while i < len(q):
        if q[i] and idx[0] < i < idx[-1]:
            j = i
            while j < len(q) and q[j]: j += 1
            seg = y[i * n:j * n]
            if j - i > k:
                f = int(0.01 * sr); h = k * n // 2
                seg = np.concatenate([seg[:h], seg[-h:]]) ; seg[h - f:h] *= np.linspace(1, 0, f); seg[h:h + f] *= np.linspace(0, 1, f)
            out.append(seg); i = j
        else:
            out.append(y[i * n:(i + 1) * n]); i += 1
    return np.concatenate(out + [y[len(q) * n:]])

def finish(raw24, voice, target, eq=None, params=None, squeeze=False):
    """raw 24k -> trimmed, chain, 22.05k, loudness-matched, peak-limited. returns float32 array @22050"""
    y = trim(raw24.astype(np.float64), 24000)
    if squeeze: y = squeeze_pauses(y, 24000)
    y = resample_poly(y, 22050, 24000)
    y = (eva_chain if voice == "EVA" else cabal_chain)(y, OUT_SR, eq, params)
    y = trim(y, OUT_SR, thr_db=-48, lead=0.03, tail=0.06)
    # loudness to target LUFS, then limit to ceiling
    for _ in range(3):
        g = target["lufs"] - lufs(y, OUT_SR); y = y * 10 ** (g / 20)
        y = limiter(y, target["ceil"], OUT_SR)
    return np.clip(y, -1, 1).astype(np.float32)
