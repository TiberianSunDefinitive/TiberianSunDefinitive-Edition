"""Prepares the samples of the environment sounds of the ambient layer (SPATIAL.INI Env_* profiles).

1. Brings the Renegade samples that are not yet in the library in from Reference/Voices/Renegade, byte for byte,
   into audio_library/renegade/base/ambient, and copies them to <game>/Ambient.
2. Measures every chosen loop: length, loudness at its head and tail, the jump across the seam against the
   sample's ordinary step, and its spectral centroid. A loop whose ends differ by more than 2 dB, or whose seam
   jump is more than three ordinary steps, is rebuilt as <name>_loop.wav: its last part is crossfaded (equal
   power) into its head, so it repeats without a seam. The rebuilt loops go to audio_library/renegade/derived and
   to Ambient; the library originals are untouched.
3. Adds the trims.tsv rows of the new files, measured the way pull_ambient.py measures.
4. Renders previews of each profile as heard at the default levels into audio_library/_preview/environment.
Usage: py -I make_env_loops.py
"""
import os
import shutil
import subprocess
import sys
import wave

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pull_ambient  # noqa: E402  (measure() and the paths)

GAME = r"C:\Westwood\SUN"
LIB = os.path.join(GAME, "modernization", "audio_library", "renegade")
DEPLOY = os.path.join(GAME, "Ambient")
REF = os.path.join(GAME, "Reference", "Voices", "Renegade")
PREVIEW = os.path.join(GAME, "modernization", "audio_library", "_preview", "environment")
FFMPEG = pull_ambient.FFMPEG
RATE = 22050

# Renegade samples brought into the library: (file, folder under Reference/Voices/Renegade).
IMPORT = [
    ("slow_thick_bubble_01.wav", r"sfx\environment"),
    ("slow_thick_bubble_02.wav", r"sfx\environment"),
    ("moderate_thin_bubble_01.wav", r"voice\UNLABELED"),
]

# Every sample an Env_* profile loops.
LOOPS = ["amb_waterby1", "amb_waterby2", "wriver1", "wriververb1", "amb_water_st", "ocean_heavy_surf_02",
         "waterfall_large_01", "waterf2", "ambtiberium2", "ambtiberiumchamber", "slow_thick_bubble_01",
         "slow_thick_bubble_02", "moderate_thin_bubble_01", "ambliquidtiberium", "ambtiberiumgas", "amb_steam",
         "amb_flies1"]


def library():
    return pull_ambient.library_files()


def decode(path):
    p = subprocess.run([FFMPEG, "-nostdin", "-i", path, "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-"],
                       capture_output=True)
    return np.frombuffer(p.stdout, np.int16).astype(np.float64) / 32768.0


def db(v):
    return 20.0 * np.log10(max(v, 1e-9))


def seam(x):
    w = int(0.05 * RATE)
    head = db(np.sqrt(np.mean(x[:w] ** 2)))
    tail = db(np.sqrt(np.mean(x[-w:] ** 2)))
    step = np.median(np.abs(np.diff(x))) + 1e-6
    jump = abs(x[-1] - x[0]) / step
    spec = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    f = np.fft.rfftfreq(len(x), 1.0 / RATE)
    return head, tail, jump, float((spec * f).sum() / spec.sum())


def steady_part(x):
    """Cuts a fade-in or decay off either end: 100 ms windows more than 6 dB under the median level."""
    k = int(0.1 * RATE)
    env = np.array([np.sqrt(np.mean(x[i:i + k] ** 2)) for i in range(0, len(x) - k + 1, k)])
    floor = np.median(env) * 10 ** (-6.0 / 20.0)
    loud = np.nonzero(env >= floor)[0]
    if len(loud) == 0:
        return x
    return x[loud[0] * k:(loud[-1] + 1) * k]


def crossfade_loop(x):
    x = steady_part(x)
    fade = min(int(0.6 * RATE), len(x) // 4)
    body = x[:len(x) - fade].copy()
    t = np.linspace(0.0, np.pi / 2, fade)
    body[:fade] = x[:fade] * np.sin(t) + x[len(x) - fade:] * np.cos(t)
    peak = np.abs(body).max()
    if peak > 0.98:
        body *= 0.98 / peak
    return body


def write(path, x):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(np.round(x * 32767.0).astype(np.int16).tobytes())


def trims_add(rows):
    path = os.path.join(LIB, "trims.tsv")
    with open(path, encoding="ascii") as f:
        lines = f.read().splitlines()
    head, body = lines[0], {l.split("\t")[0]: l for l in lines[1:] if l}
    for name, line in rows.items():
        body[name] = line
    with open(path, "w", encoding="ascii", newline="\n") as f:
        f.write(head + "\n")
        for name in sorted(body):
            f.write(body[name] + "\n")


def trim_row(src):
    tmp = os.path.join(PREVIEW, "_measure.wav")
    _, mean, peak, secs, rc = pull_ambient.measure((src, tmp, 1.0))
    if os.path.exists(tmp):
        os.remove(tmp)
    if rc != 0 or mean is None:
        raise SystemExit("cannot measure " + src)
    gain_db = max(-9.0, min(9.0, pull_ambient.TARGET_DB - mean))
    if peak is not None:
        gain_db = min(gain_db, -1.0 - peak)
    low = os.path.basename(src).lower()
    folder = os.path.relpath(os.path.dirname(src), LIB)
    return low[:-4], "%s\t%s\t%.1f\t%.1f\t%.2f\t%.3f" % (low[:-4], folder, mean, peak, secs, 10 ** (gain_db / 20.0))


def main():
    os.makedirs(PREVIEW, exist_ok=True)
    rows = {}
    for name, folder in IMPORT:
        dst = os.path.join(LIB, "base", "ambient", name)
        if not os.path.exists(dst):
            shutil.copyfile(os.path.join(REF, folder, name), dst)
        shutil.copyfile(dst, os.path.join(DEPLOY, name))
        key, line = trim_row(dst)
        rows[key] = line
        print("imported", name)

    have = library()
    chosen = {}
    print("%-24s %6s %7s %7s %6s %7s  %s" % ("sample", "secs", "head", "tail", "jump", "centre", "loop used"))
    for name in LOOPS:
        src = have[name + ".wav"]
        x = decode(src)
        head, tail, jump, centre = seam(x)
        if abs(head - tail) > 2.0 or jump > 3.0:
            y = crossfade_loop(x)
            out = name + "_loop"
            lib_out = os.path.join(LIB, "derived", out + ".wav")
            write(lib_out, y)
            shutil.copyfile(lib_out, os.path.join(DEPLOY, out + ".wav"))
            key, line = trim_row(lib_out)
            rows[key] = line
            h2, t2, j2, _ = seam(y)
            note = "%s (crossfaded; ends %.1f/%.1f dB, jump %.1f)" % (out, h2, t2, j2)
        else:
            out = name
            note = name + " (as is)"
        chosen[name] = out
        print("%-24s %6.2f %7.1f %7.1f %6.1f %7.0f  %s" % (name, len(x) / RATE, head, tail, jump, centre, note))
    trims_add(rows)
    print("trims rows added or updated:", len(rows))
    return chosen


if __name__ == "__main__":
    main()
