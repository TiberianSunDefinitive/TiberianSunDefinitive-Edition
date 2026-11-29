r"""Step 2: faster-whisper transcription with word timings.

  python -I transcribe.py <model-tag> [NAME ...] [--vad off] [--prompt off] [--cpu]
model-tag: small (cached small.en), distil (Systran/faster-distil-whisper-large-v3), large (Systran/faster-whisper-large-v3)
Writes _work/draft/<tag>/<NAME>.json  (segments with words, probability, no_speech_prob).
Run with the OmniVoice venv python (faster-whisper, ctranslate2 CUDA, torch).
"""
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *  # noqa

MODELS = {
    "small": SMALL,
    "distil": "Systran/faster-distil-whisper-large-v3",
    "large": "Systran/faster-whisper-large-v3",
}


def get_model(tag, cpu=False):
    add_cuda_dlls()
    from faster_whisper import WhisperModel
    src = MODELS[tag]
    if not os.path.isdir(src):                       # hub id: use the official Systran repository
        from huggingface_hub import snapshot_download
        src = snapshot_download(src)
    if cpu:
        return WhisperModel(src, device="cpu", compute_type="int8")
    return WhisperModel(src, device="cuda", compute_type="float16")


def load_wav(path):
    import wave
    import numpy as np
    with wave.open(path) as w:
        return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768


def vad_clips(audio, thr=0.3, gap=0.8, maxlen=24.0, pad=0.2):
    from faster_whisper.vad import get_speech_timestamps, VadOptions
    sr = 16000
    ts = get_speech_timestamps(audio, VadOptions(threshold=thr, min_silence_duration_ms=300, speech_pad_ms=100,
                                                 min_speech_duration_ms=120, max_speech_duration_s=maxlen))
    regs = [[t["start"] / sr, t["end"] / sr] for t in ts]
    merged = []
    for a, b in regs:
        if merged and a - merged[-1][1] < gap and b - merged[-1][0] < maxlen:
            merged[-1][1] = b
        else:
            merged.append([a, b])
    flat = []
    dur = len(audio) / sr
    for a, b in merged:
        flat += [round(max(0, a - pad), 2), round(min(dur, b + pad), 2)]
    return flat


def run(model, wav, vad=True, prompt=True, beam=5, temperature=(0.0, 0.2, 0.4), prev=False, offset=None):
    kw = dict(language="en", word_timestamps=True, beam_size=beam, temperature=list(temperature),
              condition_on_previous_text=prev, initial_prompt=GLOSSARY if prompt else None,
              no_speech_threshold=0.6, compression_ratio_threshold=2.4, log_prob_threshold=-1.0)
    audio = load_wav(wav)
    if vad == "clips":
        # Decode each VAD speech region on its own: keeps word timings anchored and stops the model
        # from carrying a hallucination across a long music passage.
        kw["clip_timestamps"] = vad_clips(audio)
    elif vad:
        kw.update(vad_filter=True, vad_parameters=dict(min_silence_duration_ms=400, speech_pad_ms=250, threshold=0.35))
    segs, info = model.transcribe(audio, **kw)
    out = []
    for s in segs:
        out.append({
            "start": round(s.start, 3), "end": round(s.end, 3), "text": s.text.strip(),
            "avg_logprob": round(s.avg_logprob, 3), "no_speech_prob": round(s.no_speech_prob, 3),
            "words": [{"w": w.word, "s": round(w.start, 3), "e": round(w.end, 3), "p": round(w.probability, 3)}
                      for w in (s.words or [])],
        })
    return out


def main():
    args = [a for a in sys.argv[1:]]
    tag = args.pop(0)
    vad = True
    if "--vad" in args:
        v = args[args.index("--vad") + 1]
        vad = {"off": False, "clips": "clips"}.get(v, True)
    filt = "--filter" in args and args[args.index("--filter") + 1] == "speech"
    prompt = not ("--prompt" in args and args[args.index("--prompt") + 1] == "off")
    cpu = "--cpu" in args
    for flag in ("--vad", "--prompt", "--filter"):
        if flag in args:
            i = args.index(flag)
            del args[i:i + 2]
    if cpu:
        args.remove("--cpu")
    manifest = [m for m in load_manifest() if m["has_audio"]]
    names = args or [m["name"] for m in manifest]
    model = get_model(tag, cpu)
    outdir = os.path.join(DRAFT, tag + ("" if vad is True else "_" + str(vad if vad else "novad")) + ("_f" if filt else ""))
    os.makedirs(outdir, exist_ok=True)
    for m in manifest:
        if m["name"] not in names:
            continue
        t = time.time()
        wav = m["wav"].replace(".wav", "_f.wav") if filt else m["wav"]
        segs = run(model, wav, vad=vad, prompt=prompt)
        json.dump(segs, open(os.path.join(outdir, m["name"] + ".json"), "w", encoding="utf-8"), indent=0)
        print(f'{m["name"]:10s} {m["duration"]:6.1f}s -> {len(segs):3d} segs in {time.time() - t:5.1f}s', flush=True)


if __name__ == "__main__":
    main()
