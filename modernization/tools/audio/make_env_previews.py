"""Renders previews of the environment beds of the ambient layer as heard at the default levels, from the
profiles in <game>/SPATIAL.INI, into audio_library/_preview/environment (8 seconds each, the loop repeated so its
seam can be heard).

Level chain: the profile's Volume (sample loudness trim times its scale), the Environment slider's default 0.5, a
typical source level of 0.7 and the listener's level for a sound at the middle of the view (0.746). The overall
Ambient level and the Effects volume are the player's own and are left out. rain_bed_reference.wav is the existing
rain bed through the same chain (Weather and events at its default 1.0, at full rain) for comparison.
Usage: py -I make_env_previews.py
"""
import configparser
import os
import subprocess

GAME = r"C:\Westwood\SUN"
OUT = os.path.join(GAME, "modernization", "audio_library", "_preview", "environment")
FFMPEG = r"C:\Program Files\ShareX\ffmpeg.exe"
SECONDS = 8.0
CHAIN = 0.5 * 0.7 * 0.746

# (file, profile, intensity, extra level, note)
PREVIEWS = [
    ("water_shore", "Env_Shore", 1.0, 1.0, "shoreline lapping"),
    ("water_river", "Env_River", 1.0, 1.0, "river or narrow channel"),
    ("water_sea", "Env_Sea", 1.0, 1.0, "open water bed"),
    ("water_surf_layer", "Env_Surf", 1.0, 0.5, "surf added along a long coast (EnvSurfLevel 0.5)"),
    ("waterfall", "Env_Fall", 1.0, 1.0, "waterfall"),
    ("tiberium_green_young", "Env_Tiberium", 0.2, 1.0, "green field, young"),
    ("tiberium_green_ripe", "Env_Tiberium", 1.0, 1.0, "green field, ripe (fuller, lower)"),
    ("tiberium_blue_ripe", "Env_TiberiumBlue", 1.0, 1.0, "blue field, ripe"),
    ("veins", "Env_Vein", 1.0, 1.0, "veins"),
    ("veinhole", "Env_Veinhole", 1.0, 1.0, "veinhole"),
    ("flies_layer", "Env_Flies", 1.0, 0.35, "flies over a large vein field (EnvFliesLevel 0.35)"),
    ("flora", "Env_Flora", 1.0, 1.0, "blossom trees and Tiberium flora"),
    ("poisoned_ground", "Env_Mold", 1.0, 1.0, "crystal and blue mold ground"),
]


def profiles():
    ini = configparser.ConfigParser(strict=False, interpolation=None, inline_comment_prefixes=(";",))
    ini.optionxform = str
    ini.read(os.path.join(GAME, "SPATIAL.INI"), encoding="ascii")
    return ini


def render(name, sec, intensity, extra, flat=False):
    samples = [s.strip() for s in sec.get("Sample").split(",")]
    vmin = float(sec.get("VolumeMin", "0.4"))
    pmin = float(sec.get("PitchMin", "1.0"))
    pmax = float(sec.get("PitchMax", "1.0"))
    level = float(sec.get("Volume", "1.0")) * (vmin + (1.0 - vmin) * intensity) * extra * (1.0 if flat else CHAIN)
    pitch = pmin + (pmax - pmin) * intensity
    each = SECONDS / len(samples)
    parts = []
    for i, s in enumerate(samples):
        part = os.path.join(OUT, "_part%d.wav" % i)
        af = ["asetrate=22050*%.4f" % pitch, "aresample=22050"]
        if float(sec.get("HighPass", "0")) > 0:
            af.append("highpass=f=%s" % sec.get("HighPass"))
        if float(sec.get("Cutoff", "0")) > 0:
            af.append("lowpass=f=%s" % sec.get("Cutoff"))
        if float(sec.get("Bass", "0")) != 0:
            af.append("bass=g=%s:f=160" % sec.get("Bass"))
        af.append("volume=%.5f" % level)
        subprocess.run([FFMPEG, "-nostdin", "-y", "-stream_loop", "-1", "-i", os.path.join(GAME, "Ambient", s + ".wav"),
                        "-t", "%.3f" % each, "-af", ",".join(af), "-ac", "1", "-ar", "22050", "-c:a", "pcm_s16le", part],
                       check=True, capture_output=True)
        parts.append(part)
    dst = os.path.join(OUT, name + ".wav")
    if len(parts) == 1:
        os.replace(parts[0], dst)
    else:
        lst = os.path.join(OUT, "_list.txt")
        with open(lst, "w") as f:
            for p in parts:
                f.write("file '%s'\n" % p.replace("\\", "/"))
        subprocess.run([FFMPEG, "-nostdin", "-y", "-f", "concat", "-safe", "0", "-i", lst, "-c", "copy", dst],
                       check=True, capture_output=True)
        os.remove(lst)
        for p in parts:
            os.remove(p)
    return level, pitch, samples


def main():
    os.makedirs(OUT, exist_ok=True)
    ini = profiles()
    for name, prof, intensity, extra, note in PREVIEWS:
        level, pitch, samples = render(name, ini[prof], intensity, extra)
        print("%-24s %-17s level %.3f pitch %.2f  %s  (%s)" % (name + ".wav", prof, level, pitch, ",".join(samples), note))
    level, pitch, samples = render("rain_bed_reference", ini["Rain_Bed"], 1.0, 1.0, flat=True)
    print("%-24s %-17s level %.3f  %s" % ("rain_bed_reference.wav", "Rain_Bed", level, ",".join(samples)))


if __name__ == "__main__":
    main()
