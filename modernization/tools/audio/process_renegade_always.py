"""Extract and process all audio from C&C Renegade's always.dat into Reference/Voices/Renegade.

Produces:
- Extracted audio organized under voice/<character_or_code>/, sfx/<category>/, music/
- transcripts.json, transcripts.csv, transcripts.txt
- voice_profiles.json, voice_profiles.csv, CHARACTERS.md
- sfx_catalog.tsv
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
import struct
import sys
import warnings
from collections import Counter, defaultdict

import librosa
import numpy as np
import soundfile as sf
import torch

# Ensure CUDA/cuBLAS DLLs from torch/nvidia site-packages are on PATH for ctranslate2
_sp_dir = os.path.dirname(os.path.dirname(torch.__file__))
for _sub in (os.path.join(os.path.dirname(torch.__file__), "lib"), os.path.join(_sp_dir, "nvidia")):
    if os.path.isdir(_sub):
        for _root, _, _files in os.walk(_sub):
            if any(f.endswith(".dll") for f in _files):
                os.add_dll_directory(_root)
                os.environ["PATH"] = _root + os.pathsep + os.environ["PATH"]

from faster_whisper import WhisperModel

warnings.filterwarnings("ignore")

ALWAYS_DAT = r"C:\Westwood\Renegade\Data\always.dat"
OUT_ROOT = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices\\Renegade')

# Known C&C Renegade 4-char speaker codes from *_snd.wav
SPEAKER_MAP = {
    "GBMG": "Havoc (Nick Parker)",
    "EVAG": "EVA (GDI)",
    "EVAN": "EVA (Nod)",
    "EVAL": "EVA (Tutorial / Briefing)",
    "EVAC": "EVA (System Alert)",
    "GCIM": "Dr. Ignatio Mobius",
    "GCBB": "Babushka (Resistance)",
    "GCLS": "Logan Sheppard",
    "NCXK": "Kane",
    "NCXP": "Dr. Elena Petrova",
    "NCXS": "Sakura",
    "NCXT": "Nod Commander / Raveshaw",
    "MBPT": "Mutant / Bio-Petrova",
    "MBRS": "Mutant Brute",
    "MEIN": "Mutant Initiate",
    "MOAC": "Mutant Acolyte",
    "MSTM": "Mutant Templar",
    "VGCH": "GDI Chinook Pilot",
    "VGGB": "GDI Gunboat Tango",
    "VNCH": "Nod Helicopter (Megaphone)",
    "RNS1": "Radio Air Control 1",
    "RNS2": "Radio Air Control 2",
    "RNS3": "Radio Pilot (Bronco 9)",
    "GOMG": "GDI Officer (MG)",
    "GORS": "GDI Officer (Rocket)",
    "GOLS": "GDI Officer (Laser)",
    "GSMG": "GDI Soldier (MG)",
    "GSRS": "GDI Soldier (Rocket)",
    "GSEN": "GDI Engineer",
    "GSGR": "GDI Grenadier",
    "GEMG": "GDI Elite (MG)",
    "GERS": "GDI Elite (Rocket)",
    "GEEN": "GDI Elite Engineer",
    "GEGR": "GDI Elite Grenadier",
    "GBRS": "GDI Commando / Officer (Rocket)",
    "GCTK": "GDI Tank Crew",
    "GCFL": "GDI Officer / Flier",
    "NBMG": "Nod Black Hand (MG)",
    "NBRS": "Nod Black Hand (Rocket)",
    "NBFT": "Nod Black Hand (Flamethrower)",
    "NOMG": "Nod Officer (MG)",
    "NORS": "Nod Officer (Rocket)",
    "NSMG": "Nod Soldier (MG)",
    "NSRS": "Nod Soldier (Rocket)",
    "NSSS": "Nod Stealth Soldier",
    "NSCW": "Nod Chem Warrior",
    "NCTK": "Nod Tank / Artillery Crew",
    "NEMG": "Nod Elite (MG)",
    "NERS": "Nod Elite (Rocket)",
    "NEEN": "Nod Elite Engineer",
    "NEFT": "Nod Elite Flamethrower",
    "NOCP": "Nod Captain",
    "GCC1": "Civilian 1",
    "GCC2": "Civilian 2",
    "GCC3": "Civilian 3",
    "GCC4": "Civilian 4",
    "GCC5": "Civilian 5",
    "GCC6": "Civilian 6",
    "GCF1": "Civilian Female 1",
    "GCM1": "Civilian Male 1",
    "GCM2": "Civilian Male 2",
    "GCP1": "Civilian Prisoner 1",
    "GCP2": "Civilian Prisoner 2",
    "GCP3": "Civilian Prisoner 3",
    "GCXN": "Civilian (Nod-occupied)",
    "GCXP": "Civilian Priest",
    "CCFM": "Civilian Female (Generic)",
    "CCSF": "Civilian Scientist (Female)",
    "CCSM": "Civilian Scientist (Male)",
    "CCNC": "Nod Newscaster",
    "DSGN": "Designer / Unassigned Mission Voice",
}

SFX_RULES = [
    ("sfx/footsteps", r"(tread|footstep|foot\d|_step|step\d|run(snow|metal|dirt|grass|sand)|walk(snow|metal|dirt)|trooprun|gravel\d?\.wav$)"),
    ("sfx/movement", r"(rustle|gear|jump|land\d|crouch|prone|breath|cough)"),
    ("sfx/vehicles_hover", r"hover"),
    ("sfx/vehicles_tracked", r"(tank.*(loop|move|idle|engine)|tread.*loop|(loop|move|engine).*tank|apc.*(loop|move|idle|engine)|artillery.*(move|engine))"),
    ("sfx/vehicles_wheeled", r"(hum-?vee.*(loop|move|idle|engine)|buggy|truck|jeep|(loop|move|engine).*(hum|buggy|truck))"),
    ("sfx/vehicles_air", r"(chinook|orca|apache|heli|rotor|a10|aircraft|jet).*|.*(rotor|prop)"),
    ("sfx/vehicles_engine", r"(engine|motor|idle|rev\d|accel|decel|vehicle|veh_)"),
    ("sfx/weapons", r"(gun|rifle|pistol|shot|fire\d|laser|cannon|rocket|missile|grenade|c4|mine|sniper|flam|tiberium|chem|reload|shell|ricochet|impact|hit\d|explo|boom|blast)"),
    ("sfx/machinery", r"(elev|elec|generator|reactor|refiner|harvest|conveyor|crane|factory|pump|fan\d|vent|servo|hydraulic|machin|turbine|door|gate|lock|alarm|siren)"),
    ("sfx/power_comm", r"(comloop|radar|radio|computer|beacon|console|terminal|hum\d|^hum|_hum|humm|buzz|obelisk|tesla|powerplant|power|beep|click|ui_|menu)"),
    ("sfx/ambient", r"(^amb|^ambient|ambient|_amb|amb_|ambbtl|ambexplo|loop\d*\.wav$)"),
    ("sfx/environment", r"(wind|water|wave|rain|storm|thunder|river|surf|swamp|bird|gull|rat\d|insect|bug|frog|dog|wolf)"),
]
COMPILED_SFX = [(cat, re.compile(pat)) for cat, pat in SFX_RULES]
VOICE_HINT_RE = re.compile(r"^(m\d\d|mx\d|mz_|e\d\d|s\d\d)|_snd\.wav$|^(female|male)_|^(npc|char)_|^v_|^00-n")


def read_mix(path: str):
    with open(path, "rb") as f:
        head = f.read(16)
        if head[:4] != b"MIX1":
            raise RuntimeError(f"Not a MIX1 archive: {path}")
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


def parse_strings_tdb(blob: bytes) -> dict[str, str]:
    tdb = {}
    for m in re.finditer(rb"IDS_([A-Z0-9_]+?)_TXT\x00.{1,16}?\n\x11\x14\x06(.{4})", blob, re.S):
        key = m.group(1).decode("ascii")
        ln = int.from_bytes(m.group(2), "little")
        txt = blob[m.end():m.end() + ln].rstrip(b"\x00\n\r").decode("latin-1", errors="replace")
        if txt.startswith("//"):
            txt = txt[2:]
        txt = re.sub(r"\s+", " ", txt).strip()
        if txt:
            tdb[key] = txt
    return tdb


def safe_dirname(s: str) -> str:
    return re.sub(r'[<>:"/\\|?*]', "_", s).strip()


def infer_speaker_from_name(name: str) -> tuple[str, str]:
    """Return (speaker_code, character_name)."""
    low = name.lower()
    stem = low.rsplit(".", 1)[0]
    if stem.endswith("_snd"):
        base = stem[:-4].upper()
        m = re.search(r"(?:[A-Z]\d|\d{2})([A-Z0-9]{4})$", base)
        if m:
            code = m.group(1)
            return code, SPEAKER_MAP.get(code, f"Speaker_{code}")
    if low.startswith("mx0_"):
        # e.g. mx0_engineer2_alt08.wav, mx0_nodsoldier1_102.wav, mx0_havoc_01.wav
        parts = stem.split("_")
        if len(parts) >= 2:
            role = re.sub(r"\d+$", "", parts[1]).upper()
            return f"MX0_{parts[1].upper()}", f"MX0 {role.title()}"
    if low.startswith("00-n"):
        return "00-N", "Announcer / EVA (00-N)"
    return "UNLABELED", "Unlabeled Voice"


def profile_audio(args: tuple[str, str, str]) -> dict:
    """Compute acoustic voice profile features for a single wav file."""
    rel_path, full_path, text = args
    try:
        info = sf.info(full_path)
        sr = info.samplerate
        ch = info.channels
        dur = float(info.duration)
    except Exception:
        return {"file": rel_path, "duration_s": 0.0, "sample_rate": 0, "channels": 0}

    try:
        y, _ = librosa.load(full_path, sr=16000, mono=True)
        if len(y) < 160:
            return {"file": rel_path, "duration_s": round(dur, 3), "sample_rate": sr, "channels": ch}
        rms = float(np.sqrt(np.mean(y ** 2)) + 1e-12)
        rms_db = round(20.0 * np.log10(rms), 2)

        # Fundamental frequency (F0) on voiced frames
        f0 = librosa.yin(y, fmin=55, fmax=500, sr=16000, frame_length=1024, hop_length=256)
        rms_frames = librosa.feature.rms(y=y, frame_length=1024, hop_length=256)[0]
        thresh = max(np.max(rms_frames) * 0.15, 1e-4)
        n = min(len(f0), len(rms_frames))
        voiced = f0[:n][(rms_frames[:n] > thresh) & (f0[:n] > 60) & (f0[:n] < 480)]
        if len(voiced) >= 3:
            f0_med = float(np.median(voiced))
            f0_std = float(np.std(voiced))
            f0_p10 = float(np.percentile(voiced, 10))
            f0_p90 = float(np.percentile(voiced, 90))
        else:
            f0_med = f0_std = f0_p10 = f0_p90 = 0.0

        cent = float(np.mean(librosa.feature.spectral_centroid(y=y, sr=16000)))
        flat = float(np.mean(librosa.feature.spectral_flatness(y=y)))
        zcr = float(np.mean(librosa.feature.zero_crossing_rate(y=y)))
        mfcc = librosa.feature.mfcc(y=y, sr=16000, n_mfcc=13)
        emb = np.concatenate([np.mean(mfcc, axis=1), np.std(mfcc, axis=1)])

        words = len(text.split()) if text else 0
        wps = round(words / dur, 2) if dur > 0.1 and words > 0 else 0.0

        # Human-readable voice description
        tags = []
        if f0_med > 0:
            if f0_med < 110:
                tags.append(f"very deep male (~{f0_med:.0f} Hz)")
            elif f0_med < 155:
                tags.append(f"deep male (~{f0_med:.0f} Hz)")
            elif f0_med < 195:
                tags.append(f"midrange male / low female (~{f0_med:.0f} Hz)")
            elif f0_med < 255:
                tags.append(f"female (~{f0_med:.0f} Hz)")
            else:
                tags.append(f"high female (~{f0_med:.0f} Hz)")
        if f0_std > 35:
            tags.append("expressive")
        elif 0 < f0_std < 16:
            tags.append("monotone/flat")
        if cent > 2300:
            tags.append("bright/crisp")
        elif cent > 1400:
            tags.append("warm/midrange")
        elif cent > 0:
            tags.append("dark/muffled")
        if flat > 0.08 or zcr > 0.16:
            tags.append("raspy/radio-filtered")
        if wps > 3.5:
            tags.append("fast/urgent")
        elif 0 < wps < 1.8:
            tags.append("slow/deliberate")

        return {
            "file": rel_path,
            "duration_s": round(dur, 3),
            "sample_rate": sr,
            "channels": ch,
            "rms_db": rms_db,
            "f0_hz": round(f0_med, 1),
            "f0_std_hz": round(f0_std, 1),
            "f0_p10_hz": round(f0_p10, 1),
            "f0_p90_hz": round(f0_p90, 1),
            "spectral_centroid_hz": round(cent, 1),
            "spectral_flatness": round(flat, 4),
            "speaking_rate_wps": wps,
            "voice_desc": ", ".join(tags),
            "emb": emb,
        }
    except Exception:
        return {"file": rel_path, "duration_s": round(dur, 3), "sample_rate": sr, "channels": ch}


def main():
    os.makedirs(OUT_ROOT, exist_ok=True)
    print(f"Reading archive: {ALWAYS_DAT}")
    entries, names = read_mix(ALWAYS_DAT)
    print(f"Total archive entries: {len(entries)}")

    tdb = {}
    audio_items = []
    with open(ALWAYS_DAT, "rb") as f:
        for i, (crc, off, size) in enumerate(entries):
            name = names[i] if i < len(names) else f"{crc:08X}"
            low = name.lower()
            if low == "strings.tdb":
                f.seek(off)
                tdb = parse_strings_tdb(f.read(size))
                print(f"Parsed strings.tdb: {len(tdb)} entries")
            elif low.endswith((".wav", ".mp3", ".ogg", ".aud")):
                audio_items.append((name, off, size))

    print(f"Audio entries found: {len(audio_items)}")

    # Classify initial bucket & extract all audio to temporary/final locations
    temp_dir = os.path.join(OUT_ROOT, "_staging")
    os.makedirs(temp_dir, exist_ok=True)
    os.makedirs(os.path.join(OUT_ROOT, "music"), exist_ok=True)

    records = []
    whisper_queue = []

    with open(ALWAYS_DAT, "rb") as f:
        for name, off, size in audio_items:
            f.seek(off)
            blob = f.read(size)
            low = name.lower()
            stem = low.rsplit(".", 1)[0]

            if low.endswith(".mp3"):
                out_p = os.path.join(OUT_ROOT, "music", name)
                with open(out_p, "wb") as w:
                    w.write(blob)
                records.append({
                    "original_file": name,
                    "kind": "music",
                    "category": "music",
                    "rel_path": f"music/{name}",
                    "bytes": size,
                    "text": "",
                    "transcript_source": "none",
                    "speaker_code": "",
                    "character": "",
                })
                continue

            # Check strings.tdb match
            tdb_key = stem[:-4].upper() if stem.endswith("_snd") else stem.upper()
            tdb_text = tdb.get(tdb_key, "")

            # Determine if voice or SFX
            is_voice_hint = bool(tdb_text or VOICE_HINT_RE.search(low))
            sfx_cat = None
            if not is_voice_hint:
                for cat, rx in COMPILED_SFX:
                    if rx.search(low):
                        sfx_cat = cat
                        break

            if sfx_cat:
                cat_dir = os.path.join(OUT_ROOT, sfx_cat.replace("/", os.sep))
                os.makedirs(cat_dir, exist_ok=True)
                with open(os.path.join(cat_dir, name), "wb") as w:
                    w.write(blob)
                records.append({
                    "original_file": name,
                    "kind": "sfx",
                    "category": sfx_cat,
                    "rel_path": f"{sfx_cat}/{name}",
                    "bytes": size,
                    "text": "",
                    "transcript_source": "none",
                    "speaker_code": "",
                    "character": "",
                })
                continue

            # Either known voice or unsorted wav -> stage for Whisper if no tdb_text
            stg_p = os.path.join(temp_dir, name)
            with open(stg_p, "wb") as w:
                w.write(blob)

            code, char = infer_speaker_from_name(name)
            rec = {
                "original_file": name,
                "kind": "voice" if is_voice_hint else "unsorted",
                "category": "voice" if is_voice_hint else "unsorted",
                "stg_path": stg_p,
                "bytes": size,
                "text": tdb_text,
                "transcript_source": "strings.tdb" if tdb_text else "pending_whisper",
                "speaker_code": code,
                "character": char,
            }
            records.append(rec)
            if not tdb_text:
                whisper_queue.append(rec)

    print(f"Queued {len(whisper_queue)} files for Whisper transcription on CUDA...")
    if whisper_queue:
        model = WhisperModel("Systran/faster-whisper-small.en", device="cuda", compute_type="float16", local_files_only=True)
        for idx, rec in enumerate(whisper_queue, 1):
            try:
                y, _ = librosa.load(rec["stg_path"], sr=16000, mono=True)
                segs, _ = model.transcribe(
                    y,
                    beam_size=5,
                    vad_filter=True,
                    vad_parameters={"min_silence_duration_ms": 300},
                )
                txt = " ".join(s.text.strip() for s in segs).strip()
            except Exception as e:
                if idx <= 3:
                    print(f"  Whisper error on {rec['original_file']}: {e}", file=sys.stderr)
                txt = ""
            rec["text"] = txt
            rec["transcript_source"] = "whisper-small.en" if txt else "none"
            if rec["kind"] == "unsorted":
                if txt:
                    rec["kind"] = "voice"
                    rec["category"] = "voice"
                else:
                    rec["kind"] = "sfx"
                    rec["category"] = "sfx/misc"
            if idx % 500 == 0:
                print(f"  Transcribed {idx}/{len(whisper_queue)}...")

    # Move staged files to final voice/<speaker>/ or sfx/misc/
    voice_recs = []
    for rec in records:
        if "stg_path" not in rec:
            continue
        stg_p = rec.pop("stg_path")
        name = rec["original_file"]
        if rec["kind"] == "voice":
            folder_name = safe_dirname(f"{rec['speaker_code']} - {rec['character']}") if rec["speaker_code"] != "UNLABELED" else "UNLABELED"
            dest_dir = os.path.join(OUT_ROOT, "voice", folder_name)
            os.makedirs(dest_dir, exist_ok=True)
            dest_p = os.path.join(dest_dir, name)
            os.replace(stg_p, dest_p)
            rec["rel_path"] = f"voice/{folder_name}/{name}"
            rec["full_path"] = dest_p
            voice_recs.append(rec)
        else:
            dest_dir = os.path.join(OUT_ROOT, "sfx", "misc")
            os.makedirs(dest_dir, exist_ok=True)
            dest_p = os.path.join(dest_dir, name)
            os.replace(stg_p, dest_p)
            rec["rel_path"] = f"sfx/misc/{name}"

    try:
        os.rmdir(temp_dir)
    except OSError:
        pass

    print(f"Voice files: {len(voice_recs)}. Computing acoustic voice profiles...")
    prof_inputs = [(r["rel_path"], r["full_path"], r["text"]) for r in voice_recs]
    prof_map = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        for res in pool.map(profile_audio, prof_inputs):
            prof_map[res["file"]] = res

    # Build speaker centroids from labeled speakers (>= 5 samples) to match UNLABELED/DSGN
    speaker_embs = defaultdict(list)
    for r in voice_recs:
        p = prof_map.get(r["rel_path"], {})
        emb = p.get("emb")
        if emb is not None and r["speaker_code"] not in ("UNLABELED", "DSGN"):
            speaker_embs[r["speaker_code"]].append(emb)

    centroids = {}
    for code, embs in speaker_embs.items():
        if len(embs) >= 5:
            c = np.mean(embs, axis=0)
            norm = np.linalg.norm(c)
            if norm > 0:
                centroids[code] = c / norm

    # Attach profiles and nearest-speaker match for unlabeled/DSGN
    for r in voice_recs:
        r.pop("full_path", None)
        p = prof_map.get(r["rel_path"], {})
        emb = p.pop("emb", None)
        for k, v in p.items():
            if k != "file":
                r[k] = v
        r["speaker_cluster"] = r["speaker_code"]
        if emb is not None and centroids and r["speaker_code"] in ("UNLABELED", "DSGN"):
            enorm = np.linalg.norm(emb)
            if enorm > 0:
                eunit = emb / enorm
                best_code = max(centroids.keys(), key=lambda c: float(np.dot(eunit, centroids[c])))
                best_sim = float(np.dot(eunit, centroids[best_code]))
                if best_sim >= 0.85:
                    r["matched_speaker_code"] = best_code
                    r["matched_character"] = SPEAKER_MAP.get(best_code, best_code)
                    r["matched_similarity"] = round(best_sim, 3)

    # Sort voice records
    voice_recs.sort(key=lambda x: (x["speaker_code"], x["original_file"]))

    # Write transcripts.json, transcripts.csv, transcripts.txt
    json_out = [{k: v for k, v in r.items()} for r in voice_recs]
    with open(os.path.join(OUT_ROOT, "transcripts.json"), "w", encoding="utf-8") as f:
        json.dump(json_out, f, indent=2, ensure_ascii=False)

    csv_cols = [
        "rel_path", "original_file", "speaker_code", "character", "duration_s",
        "f0_hz", "f0_std_hz", "spectral_centroid_hz", "speaking_rate_wps",
        "voice_desc", "transcript_source", "text",
        "matched_speaker_code", "matched_character", "matched_similarity",
    ]
    with open(os.path.join(OUT_ROOT, "transcripts.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=csv_cols, extrasaction="ignore")
        w.writeheader()
        w.writerows(voice_recs)

    with open(os.path.join(OUT_ROOT, "transcripts.txt"), "w", encoding="utf-8") as f:
        for r in voice_recs:
            f.write(f"[{r['speaker_code']} | {r['character']}] {r['original_file']}: {r['text']}\n")

    # Build per-character / per-speaker voice profiles
    by_speaker = defaultdict(list)
    for r in voice_recs:
        by_speaker[(r["speaker_code"], r["character"])].append(r)

    profiles = []
    for (code, char), items in sorted(by_speaker.items(), key=lambda kv: -len(kv[1])):
        f0s = [x["f0_hz"] for x in items if x.get("f0_hz", 0) > 0]
        cents = [x["spectral_centroid_hz"] for x in items if x.get("spectral_centroid_hz", 0) > 0]
        wps_list = [x["speaking_rate_wps"] for x in items if x.get("speaking_rate_wps", 0) > 0]
        tot_dur = sum(x.get("duration_s", 0) for x in items)
        transcribed = [x for x in items if x.get("text")]
        samples = [f"{x['original_file']}: \"{x['text']}\"" for x in transcribed[:5]]
        profiles.append({
            "speaker_code": code,
            "character": char,
            "line_count": len(items),
            "transcribed_count": len(transcribed),
            "total_duration_s": round(tot_dur, 1),
            "f0_median_hz": round(float(np.median(f0s)), 1) if f0s else 0.0,
            "f0_p10_hz": round(float(np.percentile(f0s, 10)), 1) if f0s else 0.0,
            "f0_p90_hz": round(float(np.percentile(f0s, 90)), 1) if f0s else 0.0,
            "spectral_centroid_mean_hz": round(float(np.mean(cents)), 1) if cents else 0.0,
            "speaking_rate_wps": round(float(np.mean(wps_list)), 2) if wps_list else 0.0,
            "sample_lines": samples,
        })

    with open(os.path.join(OUT_ROOT, "voice_profiles.json"), "w", encoding="utf-8") as f:
        json.dump(profiles, f, indent=2, ensure_ascii=False)

    with open(os.path.join(OUT_ROOT, "voice_profiles.csv"), "w", encoding="utf-8", newline="") as f:
        pcols = [k for k in profiles[0].keys() if k != "sample_lines"]
        w = csv.DictWriter(f, fieldnames=pcols, extrasaction="ignore")
        w.writeheader()
        w.writerows(profiles)

    with open(os.path.join(OUT_ROOT, "CHARACTERS.md"), "w", encoding="utf-8") as f:
        f.write("# C&C Renegade (`always.dat`) — Voice Profiles & Character Index\n\n")
        f.write(f"- **Total audio files extracted:** {len(records)}\n")
        f.write(f"- **Voice lines:** {len(voice_recs)}\n")
        f.write(f"- **SFX files:** {sum(1 for r in records if r['kind'] == 'sfx')}\n")
        f.write(f"- **Music files:** {sum(1 for r in records if r['kind'] == 'music')}\n")
        f.write(f"- **Distinct speaker codes / groups:** {len(profiles)}\n\n")
        f.write("| Speaker Code | Character / Role | Lines | Duration (s) | Median F0 (Hz) | F0 Range (Hz) | Centroid (Hz) | Rate (w/s) |\n")
        f.write("| --- | --- | ---: | ---: | ---: | --- | ---: | ---: |\n")
        for p in profiles:
            f.write(
                f"| `{p['speaker_code']}` | {p['character']} | {p['line_count']} | {p['total_duration_s']} | "
                f"{p['f0_median_hz']} | {p['f0_p10_hz']}–{p['f0_p90_hz']} | {p['spectral_centroid_mean_hz']} | {p['speaking_rate_wps']} |\n"
            )

    with open(os.path.join(OUT_ROOT, "sfx_catalog.tsv"), "w", encoding="utf-8") as f:
        f.write("category\tfile\tbytes\trel_path\n")
        for r in sorted((x for x in records if x["kind"] in ("sfx", "music")), key=lambda x: (x["category"], x["original_file"])):
            f.write(f"{r['category']}\t{r['original_file']}\t{r['bytes']}\t{r['rel_path']}\n")

    print("ALL DONE!")
    print(f"Voice: {len(voice_recs)}, SFX: {sum(1 for r in records if r['kind']=='sfx')}, Music: {sum(1 for r in records if r['kind']=='music')}")


if __name__ == "__main__":
    main()
