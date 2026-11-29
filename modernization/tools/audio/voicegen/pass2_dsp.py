"""Pass 2 trimming and finishing. Pure numpy/scipy.
clean24():  breath-aware start trim (to just before the first clear speech, 8 ms fade-in) and a protected tail (end of the last audible decay + tail_s, cosine fade-out).
finish2():  clean24 -> resample 22050 -> the pass-1 voice chain (dsp.eva_chain / cabal_chain, level/tone matched to the originals) -> optional gentle low-pass -> loudness + peak ceiling.
"""
import numpy as np
from scipy.signal import resample_poly, butter, sosfilt
from pass2_metrics import frames
from dsp import eva_chain, cabal_chain, limiter
from measure import lufs

def _centroid(y, sr, w=0.005, win=0.02):
    n = int(w * sr); k = len(y) // n; m = int(win * sr); f = np.fft.rfftfreq(m, 1 / sr)
    pad = np.concatenate([y, np.zeros(m, y.dtype)]); idx = np.arange(k)[:, None] * n + np.arange(m)[None, :]
    S = np.abs(np.fft.rfft(pad[idx] * np.hanning(m), axis=1)) + 1e-9
    return (S * f).sum(1) / S.sum(1)

def find_onset(y, sr, text=""):
    """time (s) of the first clear speech sample. A soft low-centroid sound before it (breath, inhale, mouth noise) is NOT speech and is cut.
    Clear speech = a 5 ms frame within 22 dB of the take's 95th-percentile level, or within 32 dB with a high centroid (>3 kHz: a fricative or plosive burst such as s, sh, t), sustained for 6 of the next 8 frames."""
    e, w = frames(y, sr, 0.005); ref = np.percentile(e, 95); lv = e - ref
    k = len(lv); cen = _centroid(y, sr)[:k]
    cand = (lv > -22) | ((lv > -32) & (cen > 3000))
    for i in range(k):
        if cand[i] and cand[i:i + 8].sum() >= min(6, k - i): break
    else: i = 0
    lead = 0.012
    if text[:1].lower() == "h": lead = 0.045      # keep a little of an initial aspirated h
    return max(0.0, i * w - lead), i * w

def find_end(y, sr, floor_db=-30):
    e, w = frames(y, sr, 0.005); ref = np.percentile(e, 95)
    idx = np.where(e > ref + floor_db)[0]
    return (idx[-1] + 1) * w if len(idx) else len(y) / sr

def clean24(y, sr, text="", tail_s=0.11, fade_in=0.008, fade_out=0.07, min_tail=0.08):
    """returns (cleaned y, info). info: cut_lead (s removed), tail (s after the last audible sample that the output keeps), truncated (the take is cut off while the word is still loud:
    the last 20 ms is within 26 dB of the take's level, or the take ends within 20 ms of the last loud sample). A take whose decay ended before the file did is NOT truncated;
    if it has less than min_tail of decay/noise after the word, silence is appended so the file always ends with min_tail of tail."""
    y = y.astype(np.float64); e, w = frames(y, sr, 0.005); ref = np.percentile(e, 95)
    last = np.where(e > ref - 24)[0]; raw_tail = len(y) / sr - (last[-1] + 1) * w
    truncated = bool((e[-4:].mean() - ref > -26) or raw_tail < 0.02)
    t0, onset = find_onset(y, sr, text); end = find_end(y, sr); t1 = min(len(y) / sr, end + tail_s)
    a, b = int(t0 * sr), int(t1 * sr); z = y[a:b].copy()
    fi = int(fade_in * sr); fo = min(int(fade_out * sr), len(z) // 3)
    z[:fi] *= np.sin(np.linspace(0, np.pi / 2, fi)) ** 2
    z[-fo:] *= np.cos(np.linspace(0, np.pi / 2, fo)) ** 2
    avail = t1 - end
    if avail < min_tail and not truncated: z = np.concatenate([z, np.zeros(int((min_tail - avail) * sr))]); avail = min_tail
    return z, dict(cut_lead=t0, onset=onset, tail=avail, truncated=truncated, raw_end_level=float(e[-4:].mean() - ref), raw_tail=raw_tail)

def lowpass(y, sr, fc, order=4):
    return sosfilt(butter(order, fc, "low", fs=sr, output="sos"), y) if fc else y

def finish2(raw24, voice, target, eq=None, params=None, lp_hz=None, text="", tail_s=0.11):
    z, info = clean24(raw24, 24000, text, tail_s=tail_s)
    y = resample_poly(z, 22050, 24000)
    y = (eva_chain if voice == "EVA" else cabal_chain)(y, 22050, eq, params)
    y = lowpass(y, 22050, lp_hz)
    for _ in range(3):
        g = target["lufs"] - lufs(y, 22050); y = y * 10 ** (g / 20)
        y = limiter(y, target["ceil"], 22050)
    return np.clip(y, -1, 1).astype(np.float32), info
