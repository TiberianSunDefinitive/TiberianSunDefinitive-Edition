"""Step 1: list every speech-capable cutscene in the install and extract 16 kHz mono audio.

Source is the extracted VQA set (cutscenes/vqa, made by modernization/tools/extract_vqa_lossless.py
from MOVIES01/02/03.MIX). Byte-identical movies shared between MIX files are one entry.
Writes _work/manifest.json: name, sources, duration, mean/peak level.
"""
import json
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *  # noqa

INTRO_NAMES = {"MOVIES01": "INTR0", "MOVIES02": "INTR1"}   # intro.cpp Side_Intro
os.makedirs(WORK, exist_ok=True)
os.makedirs(AUDIO, exist_ok=True)


def probe(path):
    r = subprocess.run([FFPROBE, "-v", "error", "-show_entries", "format=duration:stream=codec_name,sample_rate,channels",
                        "-of", "json", path], capture_output=True, text=True)
    j = json.loads(r.stdout)
    return float(j["format"]["duration"]), bool(j.get("streams"))


def main():
    by_hash = {}
    for mix in ("MOVIES01", "MOVIES02", "MOVIES03"):
        for p in sorted(glob.glob(os.path.join(VQA_ROOT, mix, "*.VQA"))):
            stem = os.path.splitext(os.path.basename(p))[0]
            name = INTRO_NAMES.get(mix) if stem == "INTRO" else stem
            h = md5(p)
            if h in by_hash:
                by_hash[h]["sources"].append(f"{mix}/{stem}.VQA")
                continue
            by_hash[h] = {"name": name, "sources": [f"{mix}/{stem}.VQA"], "path": p, "md5": h}
    items = sorted(by_hash.values(), key=lambda d: d["name"])
    for it in items:
        dur, has_audio = probe(it["path"])
        it["duration"] = round(dur, 3)
        it["has_audio"] = has_audio
        wav = os.path.join(AUDIO, it["name"] + ".wav")
        it["wav"] = wav
        if has_audio and not os.path.exists(wav):
            subprocess.run([FFMPEG, "-hide_banner", "-loglevel", "error", "-y", "-i", it["path"], "-vn", "-ac", "1",
                            "-ar", "16000", "-c:a", "pcm_s16le", wav], check=True)
        wavf = os.path.join(AUDIO, it["name"] + "_f.wav")     # speech-enhanced copy: band-pass + dynamic normalisation
        if has_audio and not os.path.exists(wavf):
            subprocess.run([FFMPEG, "-hide_banner", "-loglevel", "error", "-y", "-i", wav, "-af",
                            "highpass=f=120,lowpass=f=5500,dynaudnorm=f=300:g=15:p=0.9:m=20", "-c:a", "pcm_s16le", wavf], check=True)
        if has_audio:
            import wave
            with wave.open(wav) as w:
                a = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32) / 32768
            it["rms_db"] = round(float(20 * np.log10(np.sqrt(np.mean(a ** 2)) + 1e-9)), 1)
            it["peak_db"] = round(float(20 * np.log10(np.abs(a).max() + 1e-9)), 1)
    json.dump(items, open(os.path.join(WORK, "manifest.json"), "w", encoding="utf-8"), indent=1)
    tot = sum(i["duration"] for i in items)
    print(len(items), "distinct movies,", round(tot / 60, 1), "minutes")
    for i in items:
        print(f'{i["name"]:10s} {i["duration"]:7.1f}s rms {i.get("rms_db")} peak {i.get("peak_db")}  {",".join(i["sources"])}')


if __name__ == "__main__":
    main()
