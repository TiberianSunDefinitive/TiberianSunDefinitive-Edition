"""Pass 2 metrics shared by profiling, experiments and the final checks. numpy/scipy/soundfile only.
pace(): lead/trail silence, speech span, words/s, inter-word dips (envelope dips 20 dB below the 95th-percentile 5 ms frame, >= 40 ms)."""
import re
import numpy as np
from measure import lufs, db, rolloff

def frames(y, sr, w=0.005):
    n = int(w * sr); k = len(y) // n
    return 20 * np.log10(np.sqrt((y[:k * n].reshape(k, n) ** 2).mean(1)) + 1e-9), n / sr

def words(txt): return re.findall(r"[A-Za-z0-9']+", txt.replace("-", " "))

def pace(y, sr, text, thr=-20, min_gap=0.04):
    e, w = frames(y, sr)
    ref = np.percentile(e, 95)
    act = e > ref + thr
    idx = np.where(act)[0]
    if len(idx) == 0: return None
    a, b = idx[0], idx[-1]
    # speech onset/offset at a lower threshold (-40 dB) so decay tails count as speech
    on = np.where(e > ref - 30)[0][0] * w; off = (np.where(e > ref - 35)[0][-1] + 1) * w   # onset -30 dB, offset -35 dB re the 95th-percentile frame
    gaps = []; i = a
    while i <= b:
        if not act[i]:
            j = i
            while j <= b and not act[j]: j += 1
            if (j - i) * w >= min_gap: gaps.append((round(i * w, 3), round((j - i) * w, 3)))
            i = j
        else: i += 1
    nw = len(words(text)); span = off - on
    return dict(lead=on, trail=len(y) / sr - off, span=span, wps=nw / span if span > 0 else 0, nwords=nw, gaps=gaps,
                gap_total=sum(g[1] for g in gaps), gap_max=max([g[1] for g in gaps], default=0.0), ngaps=len(gaps), dur=len(y) / sr,
                floor=float(np.percentile(e, 5)))

def leading_noise(y, sr, onset_db=-40):
    """level (dB re peak) of the loudest 10 ms frame in the region before the speech onset (-30 dB re peak) - a breath/inhale shows here."""
    e, w = frames(y, sr, 0.01); pk = e.max(); i = np.where(e > pk - 30)[0][0]
    pre = e[:max(i - 1, 0)]
    return float(pre.max() - pk) if len(pre) else -90.0, i * w

def edge_info(y, sr):
    """edge diagnostics (works on raw takes and finished files). strict = first 5 ms frame within 22 dB of the 95th-percentile level (clear speech); soft = within 40 dB.
    lead_noise = loudest frame (dB re ref) before the clear onset, ignoring the last 15 ms; a breath/inhale shows as > -30 dB. tail_after = time after the last frame within 24 dB of ref
    (a word running to the end of the file has ~0); end_level = last 20 ms re ref."""
    e, w = frames(y, sr, 0.005); ref = np.percentile(e, 95)
    strict = np.where(e > ref - 22)[0]; soft = np.where(e > ref - 40)[0]
    last = np.where(e > ref - 24)[0]; si = strict[0]
    pre = e[:max(si - 3, 0)] - ref
    return dict(strict_on=si * w, soft_on=soft[0] * w, pre_dur=(si - soft[0]) * w, end_level=float(e[-4:].mean() - ref),
                tail_after=len(y) / sr - (last[-1] + 1) * w, lead_noise=float(pre.max()) if len(pre) else -90.0)

def lead_breath(y, sr):
    """(duration s, centroid Hz) of sound above ref-30 dB that sits before the clear speech onset (first frame within 22 dB of ref), ignoring the last 10 ms before the onset.
    A breath/inhale is low-centroid (< 3 kHz) and lasts tens of ms; an s/f/sh start is high-centroid; a vowel start is only the 5-15 ms attack ramp."""
    e, w = frames(y, sr, 0.005); ref = np.percentile(e, 95); si = int(np.where(e > ref - 22)[0][0])
    pre = e[:max(si - 2, 0)] - ref; m = pre > -30
    if m.sum() == 0: return 0.0, 0.0
    n = int(0.005 * sr); seg = np.concatenate([y[i * n:(i + 1) * n] for i in np.where(m)[0]]); f = np.fft.rfftfreq(len(seg), 1 / sr); S = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) + 1e-9
    return float(m.sum() * w), float((S * f).sum() / S.sum())
