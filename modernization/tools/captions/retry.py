r"""Re-transcribe one stretch of a movie with other settings, to check doubtful words.

  python -I retry.py NAME START END [--model large|small|distil] [--prompt on|off] [--vad on|off|clips]
                     [--filter none|speech|mid] [--gain dB] [--beam N] [--temp 0|fallback]
Prints words with absolute times and probabilities.
"""
import argparse
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
from transcribe import get_model, load_wav, vad_clips

ap = argparse.ArgumentParser()
ap.add_argument("name"); ap.add_argument("start", type=float); ap.add_argument("end", type=float)
ap.add_argument("--model", default="large"); ap.add_argument("--prompt", default="on")
ap.add_argument("--vad", default="off"); ap.add_argument("--filter", default="none")
ap.add_argument("--gain", type=float, default=0.0); ap.add_argument("--beam", type=int, default=5)
ap.add_argument("--temp", default="fallback"); ap.add_argument("--hint", default="")
a = ap.parse_args()

audio = load_wav(os.path.join(AUDIO, a.name + ".wav"))
sr = 16000
x = audio[int(a.start * sr):int(a.end * sr)].copy()
if a.filter == "speech":
    from scipy.signal import butter, sosfilt
    x = sosfilt(butter(4, [120, 5500], btype="band", fs=sr, output="sos"), x).astype(np.float32)
if a.gain:
    x = np.clip(x * 10 ** (a.gain / 20), -1, 1)
elif a.filter != "none":
    x = x / (np.abs(x).max() + 1e-6) * 0.9
model = get_model(a.model)
kw = dict(language="en", word_timestamps=True, beam_size=a.beam, condition_on_previous_text=False,
          temperature=[0.0] if a.temp == "0" else [0.0, 0.2, 0.4, 0.6],
          initial_prompt=(GLOSSARY + " " + a.hint) if a.prompt == "on" else (a.hint or None),
          no_speech_threshold=None if a.vad == "off" else 0.6)
if a.vad == "on":
    kw.update(vad_filter=True, vad_parameters=dict(min_silence_duration_ms=300, speech_pad_ms=200, threshold=0.25))
elif a.vad == "clips":
    kw["clip_timestamps"] = vad_clips(x, thr=0.2)
segs, info = model.transcribe(x, **kw)
for s in segs:
    print(f"[{a.start + s.start:7.2f}-{a.start + s.end:7.2f}] lp {s.avg_logprob:.2f} ns {s.no_speech_prob:.2f}: {s.text.strip()}")
    print("      " + " ".join(f"{w.word.strip()}@{a.start + w.start:.1f}({w.probability:.1f})" for w in s.words))
