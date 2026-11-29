"""Phase 0 of the ambient audio plan.

1. Pulls the footstep, crawl, surface, start/stop and substitute families out of Renegade's
   always.dat into modernization/audio_library/renegade (originals, byte for byte).
2. Copies every library sample flat into <game>/Ambient, where the spatial audio looks first.
3. Measures each sample's loudness and writes trims.tsv (a playback gain; files are not changed).
4. Writes 16-bit PCM preview copies (browsers cannot play ADPCM WAV) and audition.html.
"""
import html
import os
import re
import shutil
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

ALWAYS_DAT = r"C:\Westwood\Renegade\Data\always.dat"
GAME = r"C:\Westwood\SUN"
LIB = os.path.join(GAME, "modernization", "audio_library", "renegade")
DEPLOY = os.path.join(GAME, "Ambient")
PREVIEW = os.path.join(LIB, "_preview")
FFMPEG = r"C:\Program Files\ShareX\ffmpeg.exe"
TARGET_DB = -24.0

# (regex on the lower-case file name, library sub-folder)
FAMILIES = [
    (r"^stp[a-z]+\d*\.wav$", r"infantry\steps"),
    (r"^crwl[a-z]+\d*\.wav$", r"infantry\crawl"),
    (r"^amb_metalsteps\.wav$|^metal_thunk_0[1-3]\.wav$", r"infantry\heavy_steps"),
    (r"^(concrete|dirt|glass|grass|ice|metal|mud|sand|snow|tiberium|water|wood)(roll|skid|tireskid)\.wav$|^rokroll1\.wav$", r"vehicle\surface"),
    (r"^tank_(light|medium|mammoth|stealth|flame)_(start|stop)\.wav$", r"vehicle\startstop"),
    (r"^(gdi|nod)_apc_(start|stop)\.wav$|^recon_bike_(start|stop)\.wav$|^apcstart1\.wav$", r"vehicle\startstop"),
    (r"^(tank_mammoth|tank_medium|gdi_apc|nod_apc)_turret\.wav$|^sam_site_turn2?\.wav$", r"vehicle\turret"),
    (r"^air_brake_release_1b\.wav$|^air_break_release_2\.wav$|^door_open_hydrolic\.wav$", r"vehicle\accents"),
    (r"^gunboat_(run|start|stop)\.wav$", r"vehicle\water"),
    (r"^c130_(loop|start|stop|open)\.wav$", r"vehicle\air"),
    (r"^flamethrower_pilot\.wav$|^fire_steam_01\.wav$", r"infantry\jumpjet"),
    (r"^earthquake_large_01\.wav$|^exterior_rumble_01\.wav$|^wndrumble[12]\.wav$|^x5a_bcollapse\.wav$|^explodetiberium\.wav$", r"environment\events"),
    (r"^monitor_static[1-3]\.wav$", r"environment\events"),
    (r"^(tank_medium|big_gun|minigun|rifle|rocket_launcher|sam_site|grenade_launcher|tank_flame|chemweapon)_fire\.wav$", r"world\weapons"),
    (r"^comfire2\.wav$|^gdi_apc_fire\.wav$|^tailgun_fire\.wav$", r"world\weapons"),
    (r"^ricoflsh[1-3]\.wav$|^mutant_death0[1-4]\.wav$", r"world\creatures"),
    (r"^explode(small[1269]|medium[3457]\w*|large(2|7subbass|9|10|13))\.wav$", r"world\explosions"),
    (r"^pplant_fan\.wav$|^door_2s_garage[12]\.wav$|^gateup1\.wav$|^gatedwn1\.wav$", r"base\activity"),
]

SECTIONS = [
    ("Infantry steps (walk / run by surface)", r"infantry\steps"),
    ("Infantry crawl", r"infantry\crawl"),
    ("Heavy steps (cyborgs, mechs)", r"infantry\heavy_steps"),
    ("Jumpjet", r"infantry\jumpjet"),
    ("Troop run loops and old footsteps folder", r"infantry\footsteps"),
    ("Tracked engines", r"vehicle\tracked"),
    ("Wheeled engines", r"vehicle\wheeled"),
    ("Other engines", r"vehicle\engine"),
    ("Start and stop", r"vehicle\startstop"),
    ("Surface: roll and skid", r"vehicle\surface"),
    ("Turrets", r"vehicle\turret"),
    ("Accents (air brake, hydraulics)", r"vehicle\accents"),
    ("Hover", r"vehicle\hover"),
    ("On water", r"vehicle\water"),
    ("Aircraft", r"vehicle\air"),
    ("Environmental events", r"environment\events"),
    ("Wind, water, rain, thunder", r"environment\wind_water"),
    ("Weapons (in place of the game's own)", r"world\weapons"),
    ("Explosions (in place of the game's own)", r"world\explosions"),
    ("Creatures (veinhole monster)", r"world\creatures"),
    ("Base activity", r"base\activity"),
    ("Base machinery", r"base\machinery"),
    ("Base power and comms", r"base\power_comm"),
    ("Base ambient", r"base\ambient"),
]

# Pitched previews of the substitutes (rate multiplier), rendered for listening only.
TREATED = [
    ("metal_thunk_01.wav", 1.25, "Wolverine step"),
    ("metal_thunk_01.wav", 0.80, "Titan step"),
    ("metal_thunk_02.wav", 0.65, "Juggernaut step"),
    ("metal_thunk_03.wav", 0.50, "Mammoth Mk.II / Core Defender step"),
    ("amb_metalsteps.wav", 0.85, "Cyborg steps"),
    ("truck_idle.wav", 0.75, "MCV / mobile factory engine"),
    ("harvester_idle_01.wav", 0.85, "Weed Eater engine"),
    ("orca_loop.wav", 0.85, "Orca Bomber"),
    ("hover_loop.wav", 1.40, "Limpet Drone / Hunter-Seeker"),
]


# Close-miked weapon reports that end abruptly. Only the copies in Ambient get an outdoor tail
# (air roll-off and a short slap-back); the library originals stay untouched and set the trims.
DRY_WEAPONS = ["minigun_fire.wav", "rifle_fire.wav", "grenade_launcher_fire.wav",
               "rocket_launcher_fire.wav", "chemweapon_fire.wav", "pistol_fire_silenced.wav",
               "wpistfire.wav", "ceiling_turret_fire.wav", "tibautorifle_fire.wav", "comfire.wav",
               "humveegun1.wav", "comfire2.wav", "gdi_apc_fire.wav", "tailgun_fire.wav"]
TAIL_FILTER = ("apad=pad_dur=0.6,highpass=f=80,lowpass=f=6500,"
               "aecho=0.9:0.8:32|78|140:0.20|0.12|0.07,volume=-1.5dB")


def apply_tail(src, dst):
    tmp = dst + ".tail.wav"
    p = subprocess.run([FFMPEG, "-nostdin", "-y", "-i", src, "-af", TAIL_FILTER, "-c:a", "pcm_s16le", tmp],
                       capture_output=True, text=True, errors="replace")
    if p.returncode != 0 or not os.path.exists(tmp):
        return False
    os.replace(tmp, dst)
    return True


def read_mix(path):
    with open(path, "rb") as f:
        head = f.read(16)
        table_off, names_off = struct.unpack_from("<II", head, 4)
        f.seek(table_off)
        (count,) = struct.unpack("<I", f.read(4))
        entries = [struct.unpack("<III", f.read(12)) for _ in range(count)]
        f.seek(names_off)
        (ncount,) = struct.unpack("<I", f.read(4))
        names = []
        for _ in range(ncount):
            ln = f.read(1)[0]
            names.append(f.read(ln).rstrip(b"\0").decode("latin-1"))
    return entries, names


def library_files():
    out = {}
    for root, dirs, files in os.walk(LIB):
        rel = os.path.relpath(root, LIB).lower()
        if "_preview" in root or rel == "chatter" or rel.startswith("chatter" + os.sep):
            continue  # unit voices kept here for build_chatter.py are not world sounds
        for n in files:
            if n.lower().endswith(".wav") and os.path.getsize(os.path.join(root, n)) > 64:
                out[n.lower()] = os.path.join(root, n)
    return out


def measure(job):
    src, dst, rate = job
    af = "volumedetect" if rate == 1.0 else "asetrate=22050*%.3f,aresample=22050,volumedetect" % rate
    p = subprocess.run([FFMPEG, "-nostdin", "-y", "-i", src, "-af", af, "-ac", "1", "-c:a", "pcm_s16le", dst],
                       capture_output=True, text=True, errors="replace")
    mean = re.search(r"mean_volume:\s*(-?[\d.]+) dB", p.stderr)
    peak = re.search(r"max_volume:\s*(-?[\d.]+) dB", p.stderr)
    dur = re.search(r"Duration:\s*(\d+):(\d+):([\d.]+)", p.stderr)
    secs = (int(dur.group(1)) * 3600 + int(dur.group(2)) * 60 + float(dur.group(3))) if dur else 0.0
    return (src, float(mean.group(1)) if mean else None, float(peak.group(1)) if peak else None, secs, p.returncode)


def main():
    entries, names = read_mix(ALWAYS_DAT)
    have = library_files()
    pulled = 0
    with open(ALWAYS_DAT, "rb") as f:
        for i, (crc, off, size) in enumerate(entries):
            if i >= len(names):
                continue
            low = names[i].lower()
            if low in have or size <= 64:
                continue
            for pattern, sub in FAMILIES:
                if re.match(pattern, low):
                    dest_dir = os.path.join(LIB, sub)
                    os.makedirs(dest_dir, exist_ok=True)
                    f.seek(off)
                    with open(os.path.join(dest_dir, low), "wb") as o:
                        o.write(f.read(size))
                    pulled += 1
                    break
    print("pulled from always.dat:", pulled)

    have = library_files()
    os.makedirs(DEPLOY, exist_ok=True)
    os.makedirs(PREVIEW, exist_ok=True)
    for low, path in have.items():
        shutil.copyfile(path, os.path.join(DEPLOY, low))
    print("deployed to Ambient:", len(have))
    tailed = 0
    for low in DRY_WEAPONS:
        if low in have and apply_tail(have[low], os.path.join(DEPLOY, low)):
            tailed += 1
    print("outdoor tail applied to Ambient copies:", tailed)

    jobs = [(path, os.path.join(PREVIEW, low), 1.0) for low, path in have.items()]
    with ThreadPoolExecutor(max_workers=8) as pool:
        results = list(pool.map(measure, jobs))
    stats = {}
    failed = 0
    for src, mean, peak, secs, rc in results:
        low = os.path.basename(src).lower()
        if rc != 0 or mean is None:
            failed += 1
            continue
        gain_db = max(-9.0, min(9.0, TARGET_DB - mean))
        if peak is not None:
            gain_db = min(gain_db, -1.0 - peak)      # never push a peak past -1 dB
        stats[low] = (mean, peak, secs, 10 ** (gain_db / 20.0))
    print("measured:", len(stats), "failed:", failed)

    with open(os.path.join(LIB, "trims.tsv"), "w", encoding="ascii") as t:
        t.write("name\tfolder\tmean_db\tpeak_db\tseconds\tgain\n")
        for low in sorted(stats):
            mean, peak, secs, gain = stats[low]
            folder = os.path.relpath(os.path.dirname(have[low]), LIB)
            t.write("%s\t%s\t%.1f\t%.1f\t%.2f\t%.3f\n" % (low[:-4], folder, mean, peak, secs, gain))

    treated_rows = []
    for name, rate, label in TREATED:
        if name not in have:
            continue
        out = "treated_%s_x%03d.wav" % (name[:-4], int(rate * 100))
        measure((have[name], os.path.join(PREVIEW, out), rate))
        treated_rows.append((label, name, rate, out))

    by_folder = {}
    for low, path in have.items():
        by_folder.setdefault(os.path.relpath(os.path.dirname(path), LIB), []).append(low)

    def row(label, file, note):
        return ("<tr><td>%s</td><td><audio controls preload='none' src='_preview/%s'></audio></td><td>%s</td></tr>"
                % (html.escape(label), html.escape(file), html.escape(note)))

    parts = ["<!doctype html><meta charset='utf-8'><title>Ambient audio audition</title>",
             "<style>body{font:14px system-ui;margin:24px;background:#111;color:#ddd}h2{margin-top:32px}"
             "table{border-collapse:collapse}td{padding:3px 12px 3px 0;vertical-align:middle}"
             "audio{height:28px;width:320px}small{color:#888}</style>",
             "<h1>Ambient audio audition</h1><p>Preview copies only; the originals are untouched. "
             "Mark decisions in the associations sheet.</p>",
             "<h2>Treated previews (pitch by size)</h2><table>"]
    for label, name, rate, out in treated_rows:
        parts.append(row(label, out, "%s at %.2fx pitch" % (name[:-4], rate)))
    parts.append("</table>")
    for title, folder in SECTIONS:
        files = sorted(by_folder.get(folder, []))
        if not files:
            continue
        parts.append("<h2>%s <small>(%d)</small></h2><table>" % (html.escape(title), len(files)))
        for low in files:
            s = stats.get(low)
            note = ("%.1fs, level %.0f dB, trim x%.2f" % (s[2], s[0], s[3])) if s else "could not be decoded"
            parts.append(row(low[:-4], low, note))
        parts.append("</table>")
    with open(os.path.join(LIB, "audition.html"), "w", encoding="utf-8") as h:
        h.write("\n".join(parts))
    print("audition page written; sections:", sum(1 for t, f in SECTIONS if by_folder.get(f)))
    for folder in sorted(by_folder):
        print("  %-28s %d" % (folder, len(by_folder[folder])))


if __name__ == "__main__":
    sys.exit(main())
