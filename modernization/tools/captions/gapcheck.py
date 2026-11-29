"""Look for speech in the gaps between proofread cues (anything the drafts missed).
python -I gapcheck.py [NAME ...]  -> prints candidate text per gap, hallucination phrases removed."""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
from build_vtt import load_bundles, parse
from transcribe import get_model, load_wav
HALLU = re.compile(r"watching|next video|patrons|long wait|subscribe|amara|work of fiction|resemblance|transcript|be right back|^thank you\.?$|^you$|^\W*$|to be continued", re.I)
b = load_bundles()
m = get_model("large")
man = {x["name"]: x for x in load_manifest()}
names = sys.argv[1:] or sorted(b)
for n in names:
    if n not in b or not os.path.exists(os.path.join(AUDIO, n + "_f.wav")):
        continue
    a = load_wav(os.path.join(AUDIO, n + "_f.wav"))
    utts = [u for u in parse(b[n]) if u["text"]]
    marks = [0.0] + [t for u in utts for t in (u["start"], u["end"])] + [man[n]["duration"]]
    gaps = [(marks[i], marks[i + 1]) for i in range(0, len(marks), 2) if i + 1 < len(marks)]
    out = []
    for g0, g1 in gaps:
        if g1 - g0 < 2.5:
            continue
        s0, s1 = max(0, g0 - 0.3), min(man[n]["duration"], g1 + 0.3)
        # run in windows of at most 20 s
        t = s0
        while t < s1:
            seg = a[int(t * 16000):int(min(t + 20, s1) * 16000)]
            if len(seg) > 8000:
                segs, _ = m.transcribe(seg, language="en", beam_size=5, condition_on_previous_text=False, temperature=[0.0],
                                       no_speech_threshold=0.5, log_prob_threshold=-0.9, compression_ratio_threshold=2.0)
                for s in segs:
                    tx = s.text.strip().encode("ascii", "replace").decode()
                    if tx and not HALLU.search(tx) and s.no_speech_prob < 0.85:
                        out.append(f"   {t + s.start:7.1f} lp{s.avg_logprob:.2f} ns{s.no_speech_prob:.2f} {tx}")
            t += 20
    if out:
        print("==", n); print("\n".join(out))
