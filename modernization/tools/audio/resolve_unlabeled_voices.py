"""Second-pass resolver for C&C Renegade voice/UNLABELED files.

Ties unlabeled files to matching character/speaker folders via:
1. Extended Westwood filename patterns (_XXXX_snd, i/rXXXX_snd, lXX_NN_char, 00-/01- EVA, named prefixes)
2. Acoustic similarity (MFCC + F0) against known speaker centroids for remaining files.
Moves resolved files into their matching voice/<CODE> - <Character>/ folders and regenerates
transcripts.{json,csv,txt}, voice_profiles.{json,csv}, and CHARACTERS.md.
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
from collections import Counter, defaultdict

import librosa
import numpy as np

OUT_ROOT = (_SUN_WORK.replace("/", "\\") + '\\Reference\\Voices\\Renegade')
VOICE_ROOT = os.path.join(OUT_ROOT, "voice")

EXTRA_SPEAKERS = {
    "SYDN": "Sydney",
    "RAVE": "Raveshaw",
    "LCKE": "General Locke",
    "AI_BARKS": "Generic Soldier AI Barks",
}


def safe_dirname(s: str) -> str:
    return re.sub(r'[<>:"/\\|?*]', "_", s).strip()


def load_speaker_map() -> dict[str, str]:
    src_path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "process_renegade_always.py")
    txt = open(src_path, encoding="utf-8").read()
    m = re.search(r"SPEAKER_MAP = (\{.*?\n\})", txt, re.S)
    smap = eval(m.group(1))
    smap.update(EXTRA_SPEAKERS)
    return smap


def resolve_by_filename(name: str, smap: dict[str, str]) -> tuple[str, str, str] | None:
    low = name.lower()
    stem = low.rsplit(".", 1)[0]

    # 1. ..._XXXX_snd(_altN)?.wav
    m = re.search(r"_([a-z0-9]{4})_snd(?:_alt\d+)?$", stem)
    if m and m.group(1).upper() in smap:
        c = m.group(1).upper()
        return c, smap[c], "filename_code"

    # 2. ...[a-z]\dXXXX_snd(_altN)? or ...\d\dXXXX_snd(_altN)? or ...[ir]XXXX_snd(_altN)?
    m = re.search(r"(?:[a-z]\d|\d{2}|[ir])([a-z0-9]{4})_snd(?:_alt\d+)?$", stem)
    if m and m.group(1).upper() in smap:
        c = m.group(1).upper()
        return c, smap[c], "filename_code"

    # 3. Cutscene lines: l06b_01_hav01.wav
    m = re.match(r"^l\d+[a-z]?_\d+_([a-z]+?)\d*$", stem)
    if m:
        tag = m.group(1)
        lmap = {
            "hav": "GBMG", "mob": "GCIM", "pet": "NCXP", "syd": "SYDN",
            "sak": "NCXS", "rav": "RAVE", "loc": "LCKE", "log": "GCLS",
            "eva": "EVAG", "kan": "NCXK",
        }
        if tag in lmap:
            c = lmap[tag]
            return c, smap.get(c, c), "filename_cutscene"

    # 4. Named character prefix: raveshaw_die_1.wav
    m = re.match(r"^(raveshaw|havoc|sakura|mobius|petrova|sydney|kane|mendoza|locke|logan|eva)_", stem)
    if m:
        cmap = {
            "raveshaw": "RAVE", "havoc": "GBMG", "sakura": "NCXS", "mobius": "GCIM",
            "petrova": "NCXP", "sydney": "SYDN", "kane": "NCXK", "locke": "LCKE",
            "logan": "GCLS", "eva": "EVAG",
        }
        if m.group(1) in cmap:
            c = cmap[m.group(1)]
            return c, smap.get(c, c), "filename_prefix"

    # 5. EVA / Announcer 00-/01- lines
    if re.match(r"^(00|01)-[cein]\d+", stem):
        return "00-N", "Announcer / EVA (00-N)", "filename_eva"

    return None


def compute_emb(full_path: str) -> np.ndarray | None:
    try:
        y, _ = librosa.load(full_path, sr=16000, mono=True)
        if len(y) < 320:
            return None
        mfcc = librosa.feature.mfcc(y=y, sr=16000, n_mfcc=13)
        return np.concatenate([np.mean(mfcc, axis=1), np.std(mfcc, axis=1)])
    except Exception:
        return None


def main():
    smap = load_speaker_map()
    t_path = os.path.join(OUT_ROOT, "transcripts.json")
    records = json.load(open(t_path, encoding="utf-8"))

    # Pass 1: Filename resolution on UNLABELED
    moved_counts = Counter()
    remaining_unlab = []
    for r in records:
        if r["speaker_code"] != "UNLABELED":
            continue
        res = resolve_by_filename(r["original_file"], smap)
        if res:
            code, char, method = res
            old_path = os.path.join(OUT_ROOT, r["rel_path"].replace("/", os.sep))
            folder_name = safe_dirname(f"{code} - {char}")
            new_dir = os.path.join(VOICE_ROOT, folder_name)
            os.makedirs(new_dir, exist_ok=True)
            new_path = os.path.join(new_dir, r["original_file"])
            if os.path.exists(old_path) and old_path != new_path:
                os.replace(old_path, new_path)
            r["speaker_code"] = code
            r["character"] = char
            r["speaker_cluster"] = code
            r["rel_path"] = f"voice/{folder_name}/{r['original_file']}"
            r["match_method"] = method
            moved_counts[method] += 1
        else:
            remaining_unlab.append(r)

    print(f"Pass 1 (filename): resolved {sum(moved_counts.values())} files -> {dict(moved_counts)}")
    print(f"Remaining UNLABELED for Pass 2 (acoustic): {len(remaining_unlab)}")

    # Pass 2: Build speaker centroids from known speakers (up to 40 samples per speaker for speed)
    if remaining_unlab:
        by_code = defaultdict(list)
        for r in records:
            c = r["speaker_code"]
            if c not in ("UNLABELED", "DSGN"):
                by_code[c].append(os.path.join(OUT_ROOT, r["rel_path"].replace("/", os.sep)))

        centroid_tasks = []
        for c, paths in by_code.items():
            if len(paths) >= 5:
                for p in paths[:40]:
                    centroid_tasks.append((c, p))

        emb_by_code = defaultdict(list)
        with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
            for (c, _), emb in zip(centroid_tasks, pool.map(compute_emb, [p for _, p in centroid_tasks])):
                if emb is not None:
                    emb_by_code[c].append(emb)

        centroids = {}
        for c, embs in emb_by_code.items():
            if len(embs) >= 5:
                m = np.mean(embs, axis=0)
                n = np.linalg.norm(m)
                if n > 0:
                    centroids[c] = m / n

        unlab_paths = [os.path.join(OUT_ROOT, r["rel_path"].replace("/", os.sep)) for r in remaining_unlab]
        with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
            unlab_embs = list(pool.map(compute_emb, unlab_paths))

        acoustic_moved = 0
        barks_moved = 0
        still_unlab = 0
        for r, old_path, emb in zip(remaining_unlab, unlab_paths, unlab_embs):
            matched_code = None
            best_sim = 0.0
            if emb is not None and centroids:
                en = np.linalg.norm(emb)
                if en > 0:
                    eu = emb / en
                    best_c = max(centroids.keys(), key=lambda c: float(np.dot(eu, centroids[c])))
                    best_sim = float(np.dot(eu, centroids[best_c]))
                    if best_sim >= 0.90:
                        matched_code = best_c

            if matched_code:
                char = smap.get(matched_code, matched_code)
                folder_name = safe_dirname(f"{matched_code} - {char}")
                new_dir = os.path.join(VOICE_ROOT, folder_name)
                os.makedirs(new_dir, exist_ok=True)
                new_path = os.path.join(new_dir, r["original_file"])
                if os.path.exists(old_path) and old_path != new_path:
                    os.replace(old_path, new_path)
                r["matched_speaker_code"] = matched_code
                r["matched_character"] = char
                r["matched_similarity"] = round(best_sim, 3)
                r["speaker_code"] = matched_code
                r["character"] = char
                r["speaker_cluster"] = matched_code
                r["rel_path"] = f"voice/{folder_name}/{r['original_file']}"
                r["match_method"] = "acoustic_match"
                acoustic_moved += 1
            elif re.match(r"^\d{6}_[a-z]\.wav$", r["original_file"].lower()):
                folder_name = safe_dirname("AI_BARKS - Generic Soldier AI Barks")
                new_dir = os.path.join(VOICE_ROOT, folder_name)
                os.makedirs(new_dir, exist_ok=True)
                new_path = os.path.join(new_dir, r["original_file"])
                if os.path.exists(old_path) and old_path != new_path:
                    os.replace(old_path, new_path)
                r["speaker_code"] = "AI_BARKS"
                r["character"] = "Generic Soldier AI Barks"
                r["speaker_cluster"] = "AI_BARKS"
                r["rel_path"] = f"voice/{folder_name}/{r['original_file']}"
                r["match_method"] = "filename_ai_bark"
                barks_moved += 1
            else:
                still_unlab += 1

        print(f"Pass 2: acoustic_match={acoustic_moved}, ai_barks={barks_moved}, still_unlabeled={still_unlab}")

    # Remove UNLABELED dir if empty
    unlab_dir = os.path.join(VOICE_ROOT, "UNLABELED")
    if os.path.isdir(unlab_dir) and not os.listdir(unlab_dir):
        os.rmdir(unlab_dir)

    # Sort & rewrite outputs
    records.sort(key=lambda x: (x["speaker_code"], x["original_file"]))
    with open(t_path, "w", encoding="utf-8") as f:
        json.dump(records, f, indent=2, ensure_ascii=False)

    csv_cols = [
        "rel_path", "original_file", "speaker_code", "character", "duration_s",
        "f0_hz", "f0_std_hz", "spectral_centroid_hz", "speaking_rate_wps",
        "voice_desc", "transcript_source", "text",
        "match_method", "matched_speaker_code", "matched_character", "matched_similarity",
    ]
    with open(os.path.join(OUT_ROOT, "transcripts.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=csv_cols, extrasaction="ignore")
        w.writeheader()
        w.writerows(records)

    with open(os.path.join(OUT_ROOT, "transcripts.txt"), "w", encoding="utf-8") as f:
        for r in records:
            f.write(f"[{r['speaker_code']} | {r['character']}] {r['original_file']}: {r['text']}\n")

    # Rebuild voice_profiles & CHARACTERS.md
    by_speaker = defaultdict(list)
    for r in records:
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
        f.write(f"- **Voice lines:** {len(records)}\n")
        f.write(f"- **Distinct speaker codes / groups:** {len(profiles)}\n\n")
        f.write("| Speaker Code | Character / Role | Lines | Duration (s) | Median F0 (Hz) | F0 Range (Hz) | Centroid (Hz) | Rate (w/s) |\n")
        f.write("| --- | --- | ---: | ---: | ---: | --- | ---: | ---: |\n")
        for p in profiles:
            f.write(
                f"| `{p['speaker_code']}` | {p['character']} | {p['line_count']} | {p['total_duration_s']} | "
                f"{p['f0_median_hz']} | {p['f0_p10_hz']}–{p['f0_p90_hz']} | {p['spectral_centroid_mean_hz']} | {p['speaking_rate_wps']} |\n"
            )

    print("Updated transcripts & voice profiles cleanly!")


if __name__ == "__main__":
    main()
