"""Builds buggygun_loop.wav, the sustained-fire loop for the Definitive Nod Attack Buggy ([WorldLoop] in SPATIAL.INI).

The buggy's heard report is Renegade's humveegun1 (a burst of 5 rounds about 52.5 ms apart, from 22.8 ms to 285.2 ms).
The Definitive buggy fires every 4 game frames, 66.7 ms at 60 frames/s, the cadence of its own CHAINGN1.AUD
(4 rounds about 67 ms apart). This stretches the 5-round body to 5 x 66.7 ms without changing pitch, gives it the
80 Hz high-pass and 6.5 kHz low-pass of the treated reports in Ambient, and crossfades its tail into its head so
it loops without a seam. Writes the library copy (audio_library/renegade/derived) and the Ambient copy.
Usage: py -I make_buggy_loop.py
"""
import os
import subprocess
import wave

import numpy as np

GAME = r"C:\Westwood\SUN"
SRC = os.path.join(GAME, r"modernization\audio_library\renegade\base\power_comm\humveegun1.wav")
LIB_OUT = os.path.join(GAME, r"modernization\audio_library\renegade\derived\buggygun_loop.wav")
AMBIENT_OUT = os.path.join(GAME, r"Ambient\buggygun_loop.wav")
FFMPEG = r"C:\Program Files\ShareX\ffmpeg.exe"

RATE = 22050
ROUNDS = 5
BODY_START = 0.0228          # first round's onset in humveegun1 (s)
BODY_END = 0.2852            # where the sixth round would start: the burst ends here
TARGET_ROUND = 4 / 60.0      # 4 game frames at 60 frames/s
PRE_ROLL = 0.004             # keep the first round's attack whole
FADE = 0.012                 # seam crossfade (s)


def main():
    tempo = ((BODY_END - BODY_START) / ROUNDS) / TARGET_ROUND
    start = BODY_START - PRE_ROLL
    length = BODY_END - BODY_START + PRE_ROLL + FADE / tempo + 0.01
    tmp = LIB_OUT + ".tmp.wav"
    os.makedirs(os.path.dirname(LIB_OUT), exist_ok=True)
    af = "atrim=start=%.4f:duration=%.4f,asetpts=PTS-STARTPTS,atempo=%.5f,highpass=f=80,lowpass=f=6500" % (start, length, tempo)
    p = subprocess.run([FFMPEG, "-nostdin", "-y", "-i", SRC, "-af", af, "-ac", "1", "-ar", str(RATE), "-c:a", "pcm_s16le", tmp],
                       capture_output=True, text=True, errors="replace")
    if p.returncode != 0:
        raise SystemExit(p.stderr[-2000:])
    with wave.open(tmp, "rb") as w:
        y = np.frombuffer(w.readframes(w.getnframes()), np.int16).astype(np.float64)
    os.remove(tmp)

    loop_len = int(round(ROUNDS * TARGET_ROUND * RATE))
    fade = int(round(FADE * RATE))
    if len(y) < loop_len + fade:
        raise SystemExit("stretched body too short: %d < %d" % (len(y), loop_len + fade))
    out = y[:loop_len].copy()
    t = np.linspace(0.0, np.pi / 2, fade)
    out[:fade] = y[:fade] * np.sin(t) + y[loop_len:loop_len + fade] * np.cos(t)
    peak = np.abs(out).max()
    if peak > 32000:
        out *= 32000 / peak
    data = np.round(out).astype(np.int16).tobytes()
    for path in (LIB_OUT, AMBIENT_OUT):
        with wave.open(path, "wb") as w:
            w.setnchannels(1)
            w.setsampwidth(2)
            w.setframerate(RATE)
            w.writeframes(data)
    print("tempo %.4f, loop %d samples (%.1f ms, %d rounds of %.1f ms)" % (tempo, loop_len, loop_len * 1000.0 / RATE, ROUNDS, TARGET_ROUND * 1000))
    print("wrote", LIB_OUT, "and", AMBIENT_OUT)


if __name__ == "__main__":
    main()
