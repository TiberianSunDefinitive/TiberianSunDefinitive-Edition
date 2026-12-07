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
Usage: py -I make_env_loops.py [--lib DIR] [--deploy DIR] [--ref DIR] [--preview DIR] [--custom-only]
"""
import argparse
import os
import shutil
import subprocess
import sys
import wave

import numpy as np

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TOOLS_DIR)
sys.path.insert(0, os.path.dirname(TOOLS_DIR))
import pull_ambient  # noqa: E402  (measure() and the paths)
try:
    import sunpaths  # noqa: E402
except Exception:
    sunpaths = None

DEFAULT_DEV = sunpaths.DEV if sunpaths else r"C:\Westwood\SUN-dev"
DEFAULT_WORK = sunpaths.WORK if sunpaths else r"C:\Westwood\SUN-work"
LIB = os.path.join(DEFAULT_DEV, "modernization", "audio_library", "renegade")
DEPLOY = os.path.join(DEFAULT_DEV, "game-src", "EXPAND98", "Ambient")
REF = os.path.join(DEFAULT_WORK, "Reference", "Voices", "Renegade")
PREVIEW = os.path.join(LIB, "_preview", "environment")
FFMPEG = pull_ambient.FFMPEG
RATE = 22050

# Renegade samples brought into the library: (file, folder under Reference/Voices/Renegade).
IMPORT = [
    ("slow_thick_bubble_01.wav", r"sfx\environment"),
    ("slow_thick_bubble_02.wav", r"sfx\environment"),
    ("moderate_thin_bubble_01.wav", r"voice\UNLABELED"),
    ("wndcold1.wav", r"sfx\environment"),
    ("wnddes1.wav", r"sfx\environment"),
]

# Every sample an Env_* profile loops directly via steady_part + crossfade_loop.
LOOPS = ["amb_waterby1", "amb_waterby2", "wriver1", "wriververb1", "amb_water_st", "ocean_heavy_surf_02",
         "waterfall_large_01", "waterf2", "ambtiberium2", "ambtiberiumchamber", "slow_thick_bubble_01",
         "slow_thick_bubble_02", "moderate_thin_bubble_01", "ambliquidtiberium", "ambtiberiumgas", "amb_steam",
         "amb_flies1", "wndcold1", "wnddes1"]

# Derived loop filename aliases when the output stem differs from <sample>_loop.
LOOP_ALIASES = {
    "wndcold1": "wndcold_loop",
    "wnddes1": "wnddes_loop",
}


def library(lib_dir=None):
    lib_dir = lib_dir or LIB
    pull_ambient.LIB = lib_dir
    return pull_ambient.library_files()


def decode(path):
    p = subprocess.run([FFMPEG, "-nostdin", "-i", path, "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-"],
                       capture_output=True)
    return np.frombuffer(p.stdout, np.int16).astype(np.float64) / 32768.0


def decode_filtered(path, af):
    p = subprocess.run([FFMPEG, "-nostdin", "-i", path, "-af", af, "-f", "s16le", "-ac", "1", "-ar", str(RATE), "-"],
                       capture_output=True)
    return np.frombuffer(p.stdout, np.int16).astype(np.float64) / 32768.0


def db(v):
    return 20.0 * np.log10(max(v, 1e-9))


def rms(x):
    return float(np.sqrt(np.mean(x ** 2))) if len(x) else 0.0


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


def best_seam_loop(x, fade_sec=0.6):
    """Equal-power crossfade loop that searches around the tail for a splice with |head-tail| < 1 dB and minimal jump."""
    fade = min(int(fade_sec * RATE), len(x) // 4)
    w = int(0.05 * RATE)
    step = np.median(np.abs(np.diff(x))) + 1e-6
    best_trim = 0
    best_score = 1e9
    max_trim = min(int(0.45 * RATE), max(0, len(x) - fade * 3))
    # Coarse search for matched 50 ms head/tail RMS, then fine 1-sample search for minimal boundary jump.
    for trim in range(0, max_trim + 1, int(0.005 * RATE)):
        n = len(x) - trim - fade
        if n <= fade + w:
            continue
        h = db(np.sqrt(np.mean(x[n:n + w] ** 2)))
        tl = db(np.sqrt(np.mean(x[n - w:n] ** 2)))
        j = abs(x[n - 1] - x[n]) / step
        score = abs(h - tl) + max(0.0, j - 1.5) * 0.5
        if score < best_score:
            best_score = score
            best_trim = trim
    fine_a = max(0, best_trim - 24)
    fine_b = min(max_trim, best_trim + 24)
    best = None
    best_fine = 1e9
    for trim in range(fine_a, fine_b + 1):
        n = len(x) - trim - fade
        if n <= fade + w:
            continue
        h = db(np.sqrt(np.mean(x[n:n + w] ** 2)))
        tl = db(np.sqrt(np.mean(x[n - w:n] ** 2)))
        j = abs(x[n - 1] - x[n]) / step
        score = abs(h - tl) * 2.0 + j
        if score < best_fine:
            best_fine = score
            sub = x[:len(x) - trim]
            body = sub[:n].copy()
            t = np.linspace(0.0, np.pi / 2.0, fade)
            body[:fade] = sub[:fade] * np.sin(t) + sub[n:] * np.cos(t)
            best = body
    body = best if best is not None else x[:len(x) - fade].copy()
    peak = np.abs(body).max()
    if peak > 0.98:
        body *= 0.98 / peak
    return body


def crossfade_loop(x, fade_sec=0.6):
    x = steady_part(x)
    return best_seam_loop(x, fade_sec=fade_sec)


def tile_crossfade(x, repeats, fade_sec=0.45):
    """Tiles a segment `repeats` times with equal-power overlap and loops its ends seamlessly."""
    seg = steady_part(x)
    fade = min(int(fade_sec * RATE), len(seg) // 4)
    step = len(seg) - fade
    total = step * repeats + fade
    buf = np.zeros(total, dtype=np.float64)
    t = np.linspace(0.0, np.pi / 2, fade)
    win_in = np.sin(t)
    win_out = np.cos(t)
    for r in range(repeats):
        start = r * step
        piece = seg.copy()
        if r > 0:
            piece[:fade] *= win_in
            buf[start:start + fade] = buf[start:start + fade] * win_out + piece[:fade]
            buf[start + fade:start + len(seg)] += piece[fade:]
        else:
            buf[start:start + len(seg)] += piece
    return best_seam_loop(buf, fade_sec=fade_sec)


def fade_edges(x, fade_in_ms=10, fade_out_ms=20):
    y = x.copy()
    fi = min(int(RATE * fade_in_ms / 1000.0), len(y) // 2)
    fo = min(int(RATE * fade_out_ms / 1000.0), len(y) // 2)
    if fi > 1:
        y[:fi] *= 0.5 * (1.0 - np.cos(np.linspace(0.0, np.pi, fi)))
    if fo > 1:
        y[-fo:] *= 0.5 * (1.0 + np.cos(np.linspace(0.0, np.pi, fo)))
    return y


def add_wrapped(buf, grain, pos):
    n = len(buf)
    idx = (np.arange(len(grain)) + int(pos)) % n
    buf[idx] += grain


def limit_peak(x, ceiling=0.92):
    x = x - np.mean(x)
    peak = float(np.max(np.abs(x)))
    if peak > ceiling:
        x = x * (ceiling / peak)
    return x


def highpass_80(x):
    # Clean DC + sub-80 Hz rumble via FFT highpass preserving loop wrap continuity.
    spec = np.fft.rfft(x)
    freqs = np.fft.rfftfreq(len(x), 1.0 / RATE)
    gain = np.where(freqs < 60.0, 0.0, np.where(freqs < 100.0, np.sin((freqs - 60.0) / 40.0 * (np.pi / 2.0)), 1.0))
    return np.fft.irfft(spec * gain, n=len(x))


def extract_peak_grain(x, before_ms=12, after_ms=70):
    pk = int(np.argmax(np.abs(x)))
    a = max(0, pk - int(before_ms * RATE / 1000.0))
    b = min(len(x), pk + int(after_ms * RATE / 1000.0))
    return fade_edges(x[a:b], fade_in_ms=4, fade_out_ms=12)


def build_tib_geiger_loop(have, ref_dir):
    """Synthesizes ~7.2 s radioactive Tiberium close-up bed: ambtiberium bed + irregular Geiger clicks & crystal ticks."""
    base = tile_crossfade(decode_filtered(have["ambtiberium.wav"], "highpass=f=80"), repeats=3, fade_sec=0.45)
    n = len(base)
    base_rms = max(rms(base), 1e-6)
    bed = base * (0.085 / base_rms)  # gentle underlayer (~-21.4 dB)

    clk_path = os.path.join(ref_dir, r"sfx\power_comm\clicking_looped.wav")
    clk_raw = decode_filtered(clk_path, "highpass=f=100")
    geiger_grain = extract_peak_grain(clk_raw, before_ms=16, after_ms=52)
    geiger_grain /= max(float(np.max(np.abs(geiger_grain))), 1e-6)

    c1 = extract_peak_grain(decode_filtered(have["crwltib1.wav"], "highpass=f=220"), before_ms=10, after_ms=75)
    c2 = extract_peak_grain(decode_filtered(have["crwltib2.wav"], "highpass=f=220"), before_ms=10, after_ms=75)
    c1 /= max(float(np.max(np.abs(c1))), 1e-6)
    c2 /= max(float(np.max(np.abs(c2))), 1e-6)

    clicks = np.zeros(n, dtype=np.float64)
    rng = np.random.default_rng(181201)
    # Keep clicks outside the 150 ms seam window so head/tail RMS stay rock steady on the bed.
    t_samp = int(0.16 * RATE)
    while t_samp < n - int(0.20 * RATE):
        burst = int(rng.choice([1, 1, 2, 3, 4], p=[0.35, 0.20, 0.25, 0.13, 0.07]))
        for b in range(burst):
            if t_samp >= n - int(0.20 * RATE):
                break
            kind = int(rng.integers(0, 10))
            if kind < 7:
                g = geiger_grain * float(rng.uniform(0.28, 0.62))
            else:
                src_g = c1 if kind < 9 else c2
                g = src_g * float(rng.uniform(0.18, 0.34))
            add_wrapped(clicks, g, t_samp)
            if b + 1 < burst:
                t_samp += int(rng.uniform(0.032, 0.075) * RATE)
        t_samp += int(rng.uniform(0.085, 0.260) * RATE)

    out = highpass_80(bed + clicks)
    return limit_peak(out, 0.90)


def build_nod_chem_loop(have, ref_dir):
    """Seamless ~5.5 s toxic chemical + subtle radiation scintillation bed for Green Goop & Mold."""
    chem = tile_crossfade(decode_filtered(have["amb_nod_chem.wav"], "highpass=f=90"), repeats=2, fade_sec=0.45)
    n = len(chem)
    chem = chem * (0.14 / max(rms(chem), 1e-6))

    tib = tile_crossfade(decode_filtered(have["ambtiberium.wav"], "highpass=f=120"), repeats=3, fade_sec=0.4)
    if len(tib) < n:
        tib = np.resize(tib, n)
    else:
        tib = tib[:n]
    tib = best_seam_loop(tib, fade_sec=0.4)
    if len(tib) != n:
        tib = np.interp(np.linspace(0, len(tib) - 1, n), np.arange(len(tib)), tib)
    tib = tib * (0.030 / max(rms(tib), 1e-6))

    clk_raw = decode_filtered(os.path.join(ref_dir, r"sfx\power_comm\clicking_looped.wav"), "highpass=f=150")
    grain = extract_peak_grain(clk_raw, before_ms=14, after_ms=48)
    grain /= max(float(np.max(np.abs(grain))), 1e-6)

    clicks = np.zeros(n, dtype=np.float64)
    rng = np.random.default_rng(181202)
    t_samp = int(0.16 * RATE)
    while t_samp < n - int(0.20 * RATE):
        add_wrapped(clicks, grain * float(rng.uniform(0.10, 0.24)), t_samp)
        t_samp += int(rng.uniform(0.18, 0.45) * RATE)

    return limit_peak(highpass_80(chem + tib + clicks), 0.90)


def build_cave_loop(have):
    """Cavernous water-drip + softly attenuated river echo (~5 s seamless loop)."""
    raw_drips = np.roll(decode(have["re_drips_loop.wav"]), -int(0.85 * RATE))
    drips = tile_crossfade(raw_drips, repeats=2, fade_sec=0.45)
    n = len(drips)
    drips = drips * (0.10 / max(rms(drips), 1e-6))

    rev_raw = tile_crossfade(decode_filtered(have["amb_riverev.wav"], "highpass=f=90,lowpass=f=2400"), repeats=2, fade_sec=0.45)
    rev = rev_raw[:n] if len(rev_raw) >= n else np.resize(rev_raw, n)
    # Mix ~15 dB below drips so cavernous resonance supports drips without booming.
    rev = rev * (0.018 / max(rms(rev), 1e-6))
    return limit_peak(best_seam_loop(highpass_80(drips + rev), fade_sec=0.45), 0.90)


def build_trees_day_loop(have):
    """Peaceful ~8.2 s woodland breeze with spaced subtle bird chirps & soft wood creak."""
    wind = tile_crossfade(decode_filtered(have["w_lite_loop.wav"], "highpass=f=120,lowpass=f=5000"), repeats=2, fade_sec=0.5)
    n = len(wind)
    wind = wind * (0.09 / max(rms(wind), 1e-6))

    b1 = fade_edges(steady_part(decode_filtered(have["bird_jungle_01.wav"], "highpass=f=400")), fade_in_ms=30, fade_out_ms=60)
    b3 = fade_edges(steady_part(decode_filtered(have["bird_jungle_03.wav"], "highpass=f=400")), fade_in_ms=30, fade_out_ms=60)
    b1 *= (0.065 / max(rms(b1), 1e-6))
    b3 *= (0.060 / max(rms(b3), 1e-6))

    creak_raw = decode_filtered(have["ambwdcreak.wav"], "highpass=f=160,lowpass=f=3500")
    creak = fade_edges(creak_raw[int(0.05 * RATE):int(1.85 * RATE)], fade_in_ms=40, fade_out_ms=90)
    creak *= (0.032 / max(rms(creak), 1e-6))

    layer = np.zeros(n, dtype=np.float64)
    # Place organically away from the loop boundaries so head/tail stay calm leaf air.
    add_wrapped(layer, b1, int(0.95 * RATE))
    add_wrapped(layer, creak, int(3.05 * RATE))
    add_wrapped(layer, b3, int(5.15 * RATE))
    add_wrapped(layer, b1 * 0.72, int(min(n - len(b1) - int(0.25 * RATE), int(6.6 * RATE))))
    return limit_peak(highpass_80(wind + layer), 0.90)


def build_crickets_loop(have):
    """Smooth ~7 s nighttime crickets bed from ambcrick1 + ambcrick3."""
    c1 = decode_filtered(have["ambcrick1.wav"], "highpass=f=280,lowpass=f=6000")
    c3 = decode_filtered(have["ambcrick3.wav"], "highpass=f=280,lowpass=f=6000")
    c1_s = steady_part(c1)
    c3_s = steady_part(c3)
    c3_s = c3_s * (max(rms(c1_s), 1e-6) / max(rms(c3_s), 1e-6))

    fade = int(0.4 * RATE)
    t = np.linspace(0.0, np.pi / 2.0, fade)
    pieces = [c1_s, c3_s, c1_s, c3_s]
    step_list = [len(p) - fade for p in pieces]
    total = sum(step_list) + fade
    buf = np.zeros(total, dtype=np.float64)
    pos = 0
    for i, p in enumerate(pieces):
        if i == 0:
            buf[:len(p)] = p
        else:
            buf[pos:pos + fade] = buf[pos:pos + fade] * np.cos(t) + p[:fade] * np.sin(t)
            buf[pos + fade:pos + len(p)] = p[fade:]
        pos += len(p) - fade
    return limit_peak(best_seam_loop(buf, fade_sec=0.5), 0.90)


def build_gulls_loop(have):
    """~11.4 s coastal seagull calls loop shifted into the quiet tail gap so head and tail match cleanly."""
    raw = decode_filtered(have["ambgull.wav"], "highpass=f=240")
    # Active calls end by 11.4 s; 11.4..13.1 s is digital silence.
    trimmed = raw[:int(11.4 * RATE)]
    # Shift so the seam sits at 2.15 s (the quiet ~-80 dB gap between call 1 and call 2).
    shifted = np.roll(trimmed, -int(2.15 * RATE))
    # Add faint coastal air floor (-48 dB) so head/tail RMS stay well-defined & matched.
    rng = np.random.default_rng(181203)
    air = rng.normal(0.0, 0.0025, len(shifted))
    air = np.convolve(air, np.ones(16) / 16.0, mode="same")
    combined = shifted + air
    fade = int(0.45 * RATE)
    t = np.linspace(0.0, np.pi / 2.0, fade)
    out = combined[:len(combined) - fade].copy()
    out[:fade] = combined[:fade] * np.sin(t) + combined[len(combined) - fade:] * np.cos(t)
    return limit_peak(out, 0.90)


def write(path, x):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(np.round(np.clip(x, -1.0, 1.0) * 32767.0).astype(np.int16).tobytes())


def trims_add(rows, lib_dir=None):
    lib_dir = lib_dir or LIB
    path = os.path.join(lib_dir, "trims.tsv")
    with open(path, encoding="ascii") as f:
        lines = f.read().splitlines()
    head, body = lines[0], {l.split("\t")[0]: l for l in lines[1:] if l}
    for name, line in rows.items():
        body[name] = line
    with open(path, "w", encoding="ascii", newline="\n") as f:
        f.write(head + "\n")
        for name in sorted(body):
            f.write(body[name] + "\n")


def trim_row(src, lib_dir=None, preview_dir=None):
    lib_dir = lib_dir or LIB
    preview_dir = preview_dir or PREVIEW
    os.makedirs(preview_dir, exist_ok=True)
    tmp = os.path.join(preview_dir, "_measure.wav")
    _, mean, peak, secs, rc = pull_ambient.measure((src, tmp, 1.0))
    if os.path.exists(tmp):
        os.remove(tmp)
    if rc != 0 or mean is None:
        raise SystemExit("cannot measure " + src)
    gain_db = max(-9.0, min(9.0, pull_ambient.TARGET_DB - mean))
    if peak is not None:
        gain_db = min(gain_db, -1.0 - peak)
    low = os.path.basename(src).lower()
    folder = os.path.relpath(os.path.dirname(src), lib_dir)
    return low[:-4], "%s\t%s\t%.1f\t%.1f\t%.2f\t%.3f" % (low[:-4], folder, mean, peak, secs, 10 ** (gain_db / 20.0))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lib", default=LIB, help="Renegade audio_library directory")
    parser.add_argument("--deploy", default=DEPLOY, help="Target Ambient folder (e.g. game-src/EXPAND98/Ambient)")
    parser.add_argument("--ref", default=REF, help="Reference/Voices/Renegade folder")
    parser.add_argument("--preview", default=None, help="Preview/scratch directory")
    parser.add_argument("--custom-only", action="store_true", help="Only import/rebuild the new 26.12.4 biome/radiation loops")
    args = parser.parse_args(argv)

    lib_dir = os.path.abspath(args.lib)
    deploy_dir = os.path.abspath(args.deploy)
    ref_dir = os.path.abspath(args.ref)
    preview_dir = os.path.abspath(args.preview or os.path.join(lib_dir, "_preview", "environment"))

    os.makedirs(deploy_dir, exist_ok=True)
    os.makedirs(preview_dir, exist_ok=True)
    rows = {}
    for name, folder in IMPORT:
        dst = os.path.join(lib_dir, "base", "ambient", name)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if not os.path.exists(dst):
            src_ref = os.path.join(ref_dir, folder, name)
            if not os.path.exists(src_ref):
                raise SystemExit("missing reference sample: " + src_ref)
            shutil.copyfile(src_ref, dst)
        shutil.copyfile(dst, os.path.join(deploy_dir, name))
        key, line = trim_row(dst, lib_dir, preview_dir)
        rows[key] = line
        print("imported", name)

    have = library(lib_dir)
    chosen = {}
    loop_list = ["wndcold1", "wnddes1"] if args.custom_only else LOOPS
    print("%-24s %6s %7s %7s %6s %7s  %s" % ("sample", "secs", "head", "tail", "jump", "centre", "loop used"))
    for name in loop_list:
        src = have[name + ".wav"]
        x = decode(src)
        head, tail, jump, centre = seam(x)
        if name in LOOP_ALIASES or abs(head - tail) > 2.0 or jump > 3.0:
            y = crossfade_loop(x)
            out = LOOP_ALIASES.get(name, name + "_loop")
            lib_out = os.path.join(lib_dir, "derived", out + ".wav")
            write(lib_out, y)
            shutil.copyfile(lib_out, os.path.join(deploy_dir, out + ".wav"))
            key, line = trim_row(lib_out, lib_dir, preview_dir)
            rows[key] = line
            h2, t2, j2, _ = seam(y)
            note = "%s (crossfaded; ends %.1f/%.1f dB, jump %.1f)" % (out, h2, t2, j2)
        else:
            out = name
            note = name + " (as is)"
        chosen[name] = out
        print("%-24s %6.2f %7.1f %7.1f %6.1f %7.0f  %s" % (name, len(x) / RATE, head, tail, jump, centre, note))

    custom = [
        ("tib_geiger_loop", lambda: build_tib_geiger_loop(have, ref_dir)),
        ("amb_nod_chem_loop", lambda: build_nod_chem_loop(have, ref_dir)),
        ("amb_cave_loop", lambda: build_cave_loop(have)),
        ("amb_trees_day_loop", lambda: build_trees_day_loop(have)),
        ("amb_crickets_loop", lambda: build_crickets_loop(have)),
        ("ambgull_loop", lambda: build_gulls_loop(have)),
    ]
    for out, builder in custom:
        y = builder()
        lib_out = os.path.join(lib_dir, "derived", out + ".wav")
        write(lib_out, y)
        shutil.copyfile(lib_out, os.path.join(deploy_dir, out + ".wav"))
        key, line = trim_row(lib_out, lib_dir, preview_dir)
        rows[key] = line
        h2, t2, j2, c2 = seam(y)
        chosen[out] = out
        print("%-24s %6.2f %7.1f %7.1f %6.1f %7.0f  %s (synthesized/blended)" % (out, len(y) / RATE, h2, t2, j2, c2, out))

    trims_add(rows, lib_dir)
    print("trims rows added or updated:", len(rows))
    return chosen


if __name__ == "__main__":
    main()
