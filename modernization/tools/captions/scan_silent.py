"""Scan the movies with no draft speech in short windows for stray words (shouts, one-liners).
python -I scan_silent.py NAME ...   (prints non-hallucination text only)"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
from transcribe import get_model, load_wav
HALLU = re.compile(r"watching|next video|patrons|long wait|subscribe|amara|work of fiction|resemblance|transcript|be right back|^thank you\.?$|^you$|^\W*$", re.I)
m = get_model("large")
for n in sys.argv[1:]:
    a = load_wav(os.path.join(AUDIO, n + "_f.wav"))
    out = []
    for off in range(0, len(a), 16000 * 8):
        seg = a[off:off + 16000 * 10]
        if len(seg) < 8000:
            continue
        segs, _ = m.transcribe(seg, language="en", word_timestamps=False, beam_size=5, condition_on_previous_text=False,
                               temperature=[0.0], no_speech_threshold=0.5, log_prob_threshold=-0.8, compression_ratio_threshold=2.0)
        for s in segs:
            t = s.text.strip().encode("ascii", "replace").decode()
            if t and not HALLU.search(t) and s.no_speech_prob < 0.8:
                out.append(f"{off / 16000 + s.start:6.1f} lp{s.avg_logprob:.2f} ns{s.no_speech_prob:.2f} {t}")
    print("==", n)
    print("\n".join(out))
