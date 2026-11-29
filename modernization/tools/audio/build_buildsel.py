"""Build the building select sounds named by BUILDSEL.INI.

Usage: py -I build_buildsel.py

Reads the Renegade sound effects under Reference\\Voices\\Renegade and writes
C:\\Westwood\\SUN\\BuildingSounds\\bs_*.wav: mono, 22050 Hz, 16-bit, at most
1.1 s, RMS -26 dBFS, peak at most -6 dBFS. The folder is outside Chatter\\
because build_chatter.py deletes every WAV there that its own mapping does
not name.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import os
import subprocess
import sys
import wave

import numpy as np

SOURCE_ROOT = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices\\Renegade')
OUT_DIR = r"C:\Westwood\SUN\BuildingSounds"
FFMPEG = r"C:\Program Files\Topaz Labs LLC\Topaz Video\ffmpeg.exe"

RATE = 22050
MAX_SECONDS = 1.1
RMS_DBFS = -26.0
PEAK_DBFS = -6.0
SILENCE = 0.01
FADE_IN = 0.004
FADE_OUT_CUT = 0.12
FADE_OUT_WHOLE = 0.03

SOUNDS = {
    "bs_power": "sfx/machinery/pplant_main.wav",
    "bs_advpower": "sfx/power_comm/high_voltage_hum_01.wav",
    "bs_turbine": "sfx/machinery/mturbine1.wav",
    "bs_refinery": "sfx/machinery/mrefine1.wav",
    "bs_silo": "sfx/machinery/mrefine3.wav",
    "bs_waste": "sfx/machinery/mrefine2.wav",
    "bs_barracks": "sfx/machinery/door_1s_heavy1.wav",
    "bs_hand": "sfx/machinery/door_2s_heavy1.wav",
    "bs_warfactory": "sfx/machinery/mgiantpist.wav",
    "bs_helipad": "sfx/vehicles_misc/c130_stop.wav",
    "bs_yard": "sfx/machinery/door_open_hydrolic.wav",
    "bs_radar": "sfx/power_comm/mradar1.wav",
    "bs_tech": "sfx/electronic_comm/comoper1.wav",
    "bs_upgrade": "sfx/machinery/rmtncomp1.wav",
    "bs_depot": "sfx/machinery/air_wrench_01.wav",
    "bs_tower": "sfx/machinery/cc_sat_dish_move_01.wav",
    "bs_vulcan": "sfx/vehicles_misc/tank_mammoth_turret.wav",
    "bs_sam": "sfx/weapons/sam_site_turn2.wav",
    "bs_laser": "sfx/scifi/obelpowr.wav",
    "bs_obelisk": "sfx/power_comm/amb_obelisk2.wav",
    "bs_fencepost": "sfx/power_comm/high_voltage_hum_02.wav",
    "bs_gate": "sfx/machinery/gateup1.wav",
    "bs_wall": "sfx/impacts/metal_thunk_01.wav",
    "bs_ominous": "sfx/power_comm/com_nuke_beep.wav",
    "bs_ion": "sfx/power_comm/com_ion_beep.wav",
    "bs_emp": "sfx/scifi/hivolt3.wav",
    "bs_temple": "sfx/scifi/hologram.wav",
    "bs_stealth": "sfx/scifi/c&c cloaking.wav",
    "bs_hospital": "sfx/power_comm/amb_medibeep1.wav",
    "bs_civil": "sfx/machinery/rmtnindust5.wav",
    "bs_firestorm": "sfx/weapons/furnace_fire.wav",
    "bs_servo": "sfx/vehicles_misc/tank_medium_turret.wav",
}


def decode(path):
    raw = subprocess.run(
        [FFMPEG, "-v", "error", "-i", path, "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"],
        check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0


def shape(x):
    loud = np.nonzero(np.abs(x) > SILENCE)[0]
    if loud.size == 0:
        raise ValueError("silent source")
    x = x[max(0, loud[0] - int(0.005 * RATE)):]
    limit = int(MAX_SECONDS * RATE)
    cut = x.size > limit
    x = x[:limit].copy()

    n = min(int(FADE_IN * RATE), x.size)
    x[:n] *= np.linspace(0.0, 1.0, n)
    n = min(int((FADE_OUT_CUT if cut else FADE_OUT_WHOLE) * RATE), x.size)
    x[-n:] *= np.linspace(1.0, 0.0, n)

    rms = np.sqrt(np.mean(x * x))
    x *= 10.0 ** (RMS_DBFS / 20.0) / rms
    peak = np.max(np.abs(x))
    ceiling = 10.0 ** (PEAK_DBFS / 20.0)
    if peak > ceiling:
        x *= ceiling / peak
    return x


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    lines = []
    for name, source in SOUNDS.items():
        x = shape(decode(os.path.join(SOURCE_ROOT, source.replace("/", os.sep))))
        with wave.open(os.path.join(OUT_DIR, name + ".wav"), "wb") as out:
            out.setnchannels(1)
            out.setsampwidth(2)
            out.setframerate(RATE)
            out.writeframes(np.round(x * 32767.0).astype("<i2").tobytes())
        rms = 20.0 * np.log10(np.sqrt(np.mean(x * x)))
        peak = 20.0 * np.log10(np.max(np.abs(x)))
        print("%-14s %.2f s  rms %.1f dBFS  peak %.1f dBFS" % (name, x.size / RATE, rms, peak))
        lines.append("%s.wav <- %s" % (name, source))
    with open(os.path.join(OUT_DIR, "source_files_used.txt"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write("Building select sounds. Source: C&C Renegade always.dat, extracted under "
                "Reference\\Voices\\Renegade\\sfx (c) Electronic Arts, used non-commercially.\n")
        f.write("Each file trimmed to <=1.1 s, mono 22050 Hz 16-bit, RMS -26 dBFS, peak <= -6 dBFS. "
                "Rebuild with modernization\\tools\\audio\\build_buildsel.py.\n\n")
        f.write("\n".join(lines) + "\n")
    print("%d files in %s" % (len(SOUNDS), OUT_DIR))
    return 0


if __name__ == "__main__":
    sys.exit(main())
