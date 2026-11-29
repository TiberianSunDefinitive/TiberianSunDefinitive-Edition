"""Categorize, move, and profile C&C Renegade's sfx/misc files into appropriate sfx/<category>/ folders.

Outputs:
- Files moved from sfx/misc/ into sfx/<subfolder>/
- sfx_misc_profiles.json, sfx_misc_profiles.csv, SFX_MISC.md
- Updated sfx_catalog.tsv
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

import concurrent.futures
import csv
import json
import os
import re
from collections import Counter

import librosa
import numpy as np
import soundfile as sf

OUT_ROOT = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices\\Renegade')
SFX_ROOT = os.path.join(OUT_ROOT, "sfx")
MISC_DIR = os.path.join(SFX_ROOT, "misc")

# (Category Display Name, target sfx/<subfolder>, regex on lowercase filename)
SEMANTIC_RULES = [
    ("Footsteps", "footsteps", r"^stp"),
    ("UI / Bonus / Alerts", "ui", r"(bonus_|capflag|cin_lev|connection_broken|correction|menu|select|confirm|error|invalid|timer|countdown|interface_|evablip|gameover|killalert|message|primary_complete|primary_fail|secondary_complete|secondary_fail|secondary_update|sysmsg|tone15|gsweep|spawn|levelchange|dropflag|myrespwn|evicted|emphasis|klax)"),
    ("Voice / Short Bark / Cutscene", "voice_barks", r"^(\d{6}_[a-z]|dedman|.*(scream|groan|grunt|death|hurt|pain|yell|cough|laugh))"),
    ("Cutscene / Midtro Audio", "cutscene_audio", r"^(l\d+[a-z]?[\s_]|lv\d+[\s_]|cin_|x\d+[a-z]?_)"),
    ("Cloak / Sci-Fi / Tiberium", "scifi", r"(cloak|stealth|ion|obel|tiber|tib|crystal|teleport|warp|shield|forcefield|plasma|beam|hivolt|hologram|enechair|healer|nuke_strike|blue_effect)"),
    ("Impact / Armor / Ricochet", "impacts", r"(imp\d|impact|ricochet|rico|clang|thud|hit|smash|crash|shatter|glass|wood|metal|concrete)"),
    ("Movement / Crawl / Foley", "movement", r"(crwl|crawl|climb|slide|skid|zip|rope|cloth|scrape|brush|foot|step|roll|parachute|body_fall)"),
    ("Vehicle / Aircraft / Engine", "vehicles_misc", r"(c130|apc|tank|heli|orca|air_brake|air_break|tire|skid|brake|horn|engine|start|stop|rev|mship)"),
    ("Weapon / Turret / Fire", "weapons", r"(turret|fire|shot|gun|rockt|rocket|cannon|ammo|clip|reload|shell|flechette|grenade|explo|expl|blast|samdestruct|sam_site|shootmix)"),
    ("Mechanical / Pneumatic / Door", "machinery", r"(wrench|air_wrench|piston|mgiantpist|hydraul|valve|latch|hatch|door|gate|sat_dish|pwr_dwn|switch|lever|gear|servo|motor|mrefine|pplant|rmtn)"),
    ("Electronic / Comm / Computer", "electronic_comm", r"(comm|comoper|comstart|comstop|comfire|radio|static|beep|buzz|hum|modem|uplink|scan|radar|sonar)"),
    ("Ambient Loops", "ambient", r"^wamb"),
    ("Environment / Wind / Hazards", "environment", r"(steam|bubble|water|splash|drip|fire|flame|burn|sizzle|wind|wnd|gust|thunder|foghorn|ice|earthquake|lava|furnace|volcano|vocano|rumble|high_heat)"),
]
COMPILED_SEM = [(cat, sub, re.compile(pat)) for cat, sub, pat in SEMANTIC_RULES]


def humanize_stem(name: str) -> str:
    stem = os.path.splitext(name)[0]
    s = stem.replace("_", " ").replace("-", " ")
    s = re.sub(r"\bcrwl([a-z]+)", r"crawl \1", s, flags=re.I)
    s = re.sub(r"\barmorimp", "armor impact", s, flags=re.I)
    s = re.sub(r"\bcomm?", "comm ", s, flags=re.I)
    s = re.sub(r"\bpwr dwn\b", "power down", s, flags=re.I)
    s = re.sub(r"\bsat dish\b", "satellite dish", s, flags=re.I)
    s = re.sub(r"\s+", " ", s).strip()
    return s


def classify_and_profile(item: tuple[str, str]) -> dict:
    fname, full_path = item
    low = fname.lower()
    sem_cat, target_sub = "General / Misc SFX", "misc"
    for cat, sub, rx in COMPILED_SEM:
        if rx.search(low):
            sem_cat, target_sub = cat, sub
            break

    try:
        info = sf.info(full_path)
        sr, ch, dur = info.samplerate, info.channels, float(info.duration)
    except Exception:
        return {"file": fname, "src_path": full_path, "target_sub": target_sub, "category": sem_cat, "duration_s": 0.0, "description": humanize_stem(fname)}

    try:
        y, _ = librosa.load(full_path, sr=16000, mono=True)
        if len(y) < 160:
            return {
                "file": fname, "src_path": full_path, "target_sub": target_sub,
                "category": sem_cat, "duration_s": round(dur, 3), "sample_rate": sr, "channels": ch,
                "description": f"{humanize_stem(fname)} (very short click, {dur:.3f}s)",
            }

        rms = float(np.sqrt(np.mean(y ** 2)) + 1e-12)
        peak = float(np.max(np.abs(y)) + 1e-12)
        rms_db = round(20.0 * np.log10(rms), 1)
        peak_db = round(20.0 * np.log10(peak), 1)
        crest_db = round(peak_db - rms_db, 1)

        cent = float(np.mean(librosa.feature.spectral_centroid(y=y, sr=16000)))
        flat = float(np.mean(librosa.feature.spectral_flatness(y=y)))
        onsets = librosa.onset.onset_detect(y=y, sr=16000, backtrack=False)
        onset_count = int(len(onsets))

        mid = len(y) // 2
        rms1 = float(np.sqrt(np.mean(y[:mid] ** 2)) + 1e-12)
        rms2 = float(np.sqrt(np.mean(y[mid:] ** 2)) + 1e-12)
        if crest_db >= 14.0 and dur < 1.2:
            env = "sharp transient / percussive"
        elif rms1 > rms2 * 2.0:
            env = "decaying / impact tail"
        elif rms2 > rms1 * 1.8:
            env = "swelling / ramp-up"
        elif onset_count >= max(4, int(dur * 3)):
            env = "pulsed / multi-hit"
        else:
            env = "sustained / steady"

        if cent < 500:
            tone = "deep bass / low rumble"
        elif cent < 1300:
            tone = "warm / low-mid"
        elif cent < 2500:
            tone = "mid-bright"
        else:
            tone = "bright / metallic / hissy"

        texture = "noisy/broadband" if flat > 0.12 else ("tonal/harmonic" if flat < 0.025 else "mixed tonal-noise")
        desc = f"{humanize_stem(fname)} — {env}, {tone}, {texture} ({dur:.2f}s, ~{cent:.0f} Hz, crest {crest_db:.1f} dB)"

        return {
            "file": fname,
            "src_path": full_path,
            "target_sub": target_sub,
            "category": sem_cat,
            "duration_s": round(dur, 3),
            "sample_rate": sr,
            "channels": ch,
            "rms_db": rms_db,
            "peak_db": peak_db,
            "crest_db": crest_db,
            "spectral_centroid_hz": round(cent, 1),
            "spectral_flatness": round(flat, 4),
            "onset_count": onset_count,
            "envelope": env,
            "tone": tone,
            "texture": texture,
            "description": desc,
        }
    except Exception:
        return {"file": fname, "src_path": full_path, "target_sub": target_sub, "category": sem_cat, "duration_s": round(dur, 3), "description": humanize_stem(fname)}


def main():
    # Gather files from sfx/misc (or from previous sfx_misc_profiles.json if already moved)
    items = []
    if os.path.isdir(MISC_DIR):
        for f in sorted(os.listdir(MISC_DIR)):
            if f.lower().endswith(".wav"):
                items.append((f, os.path.join(MISC_DIR, f)))

    if not items:
        print("No files in sfx/misc to process.")
        return

    print(f"Categorizing & profiling {len(items)} files from {MISC_DIR}...")
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        rows = list(pool.map(classify_and_profile, items))

    # Move files into sfx/<target_sub>/
    moved = Counter()
    for r in rows:
        src = r.pop("src_path")
        sub = r.pop("target_sub")
        dest_dir = os.path.join(SFX_ROOT, sub)
        os.makedirs(dest_dir, exist_ok=True)
        dest = os.path.join(dest_dir, r["file"])
        if os.path.exists(src) and src != dest:
            os.replace(src, dest)
        r["rel_path"] = f"sfx/{sub}/{r['file']}"
        moved[sub] += 1

    if os.path.isdir(MISC_DIR) and not os.listdir(MISC_DIR):
        os.rmdir(MISC_DIR)

    # Merge with existing sfx_misc_profiles.json if present so previously moved rows are preserved
    json_path = os.path.join(OUT_ROOT, "sfx_misc_profiles.json")
    if os.path.exists(json_path):
        prev = {r["file"]: r for r in json.load(open(json_path, encoding="utf-8"))}
        for r in rows:
            prev[r["file"]] = r
        rows = list(prev.values())

    rows.sort(key=lambda r: (r["rel_path"]))

    with open(os.path.join(OUT_ROOT, "sfx_misc_profiles.json"), "w", encoding="utf-8") as f:
        json.dump(rows, f, indent=2, ensure_ascii=False)

    cols = [
        "rel_path", "file", "category", "duration_s", "sample_rate", "channels",
        "rms_db", "peak_db", "crest_db", "spectral_centroid_hz",
        "spectral_flatness", "onset_count", "envelope", "tone", "texture", "description",
    ]
    with open(os.path.join(OUT_ROOT, "sfx_misc_profiles.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=cols, extrasaction="ignore")
        w.writeheader()
        w.writerows(rows)

    cat_counts = Counter(r["category"] for r in rows)
    with open(os.path.join(OUT_ROOT, "SFX_MISC.md"), "w", encoding="utf-8") as f:
        f.write("# C&C Renegade (Categorized `sfx/misc`) — Sound Profiles\n\n")
        f.write(f"- **Total files categorized & profiled:** {len(rows)}\n\n")
        f.write("## Category Breakdown\n\n")
        f.write("| Category | Folder | Count |\n| --- | --- | ---: |\n")
        for cat, cnt in cat_counts.most_common():
            sub_folder = next((r["rel_path"].rsplit("/", 1)[0] for r in rows if r["category"] == cat), "sfx/misc")
            f.write(f"| {cat} | `{sub_folder}` | {cnt} |\n")
        f.write("\n## All Categorized Sounds\n\n")
        f.write("| Folder | File | Dur (s) | Centroid (Hz) | Crest (dB) | Description |\n")
        f.write("| --- | --- | ---: | ---: | ---: | --- |\n")
        for r in rows:
            fld = r["rel_path"].rsplit("/", 1)[0]
            f.write(
                f"| `{fld}` | `{r['file']}` | {r.get('duration_s', 0):.2f} | "
                f"{r.get('spectral_centroid_hz', 0):.0f} | {r.get('crest_db', 0):.1f} | {r['description']} |\n"
            )

    # Update sfx_catalog.tsv with new rel_paths
    cat_tsv = os.path.join(OUT_ROOT, "sfx_catalog.tsv")
    if os.path.exists(cat_tsv):
        by_file = {r["file"]: r["rel_path"] for r in rows}
        lines = open(cat_tsv, encoding="utf-8").read().splitlines()
        new_lines = [lines[0]]
        for line in lines[1:]:
            parts = line.split("\t")
            if len(parts) == 4 and parts[1] in by_file:
                new_rp = by_file[parts[1]]
                parts[0] = new_rp.rsplit("/", 1)[0]
                parts[3] = new_rp
            new_lines.append("\t".join(parts))
        with open(cat_tsv, "w", encoding="utf-8") as f:
            f.write("\n".join(new_lines) + "\n")

    print("Moved into folders:", dict(moved))


if __name__ == "__main__":
    main()
