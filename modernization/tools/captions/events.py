"""List loud non-speech onsets (candidate sound captions) per movie.  python -I events.py [NAME ...]"""
import os, sys, wave
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
from build_vtt import load_bundles, parse
b = load_bundles()
for n in (sys.argv[1:] or sorted(b)):
    p = os.path.join(AUDIO, n + ".wav")
    if n not in b or not os.path.exists(p):
        continue
    with wave.open(p) as w:
        a = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768
    sr = 16000
    hop = sr // 10
    rms = np.array([np.sqrt(np.mean(a[i:i + hop] ** 2) + 1e-12) for i in range(0, len(a) - hop, hop)])
    db = 20 * np.log10(rms + 1e-9)
    utts = [u for u in parse(b[n]) if u["text"]]
    def speech(t):
        return any(u["start"] - 0.3 <= t <= u["end"] + 0.5 for u in utts)
    ev = []
    for i in range(15, len(db) - 10):
        if db[i] > -14 and db[i] - np.median(db[i - 15:i - 2]) > 14 and not speech(i / 10) and not speech(i / 10 + 1):
            seg = a[i * hop:i * hop + sr]
            spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
            cen = (np.arange(len(spec)) * (sr / len(seg)) * spec).sum() / (spec.sum() + 1e-9)
            ev.append((i / 10, db[i], cen))
    # merge events within 3 s
    out = []
    for t, d, c in ev:
        if not out or t - out[-1][0] > 3:
            out.append((t, d, c))
    if out:
        print(n, " ".join(f"{t:.1f}s({d:.0f}dB,{c:.0f}Hz)" for t, d, c in out[:6]))
