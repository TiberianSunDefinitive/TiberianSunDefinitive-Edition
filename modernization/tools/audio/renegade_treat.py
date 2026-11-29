"""The radio treatment chain of the older Renegade chatter, applied to one extracted Renegade voice line.

It runs build_chatter.process_one unchanged (resample to 22050 Hz mono, DC removal, onset-aware trim with 30 ms pre-roll and 80 ms hold,
a gentle 2nd-order low-pass only if the line is brighter than the class's original TS responses, radio_treat = 3rd-order 600 Hz
high-pass + 2nd-order 6 kHz low-pass + hiss bed at -40 dB under the speech, DC removal, one gain to the class median loudness
(idle events 3 dB lower), look-ahead limiter at the class peak ceiling, 3 ms fade in, 25 ms fade out). Classes differ only in the
loudness target, the peak ceiling and the brightness limit (chatter_original_levels.json): infantry, vehicle crew, civilian.
The hiss noise is seeded from the install path of the file, so a line treated here is bit-identical to the one a build would write.

Use with the OmniVoice venv python (numpy, scipy, soundfile):  C:/Westwood/SUN/Reference/OmniVoice/.venv/Scripts/python.exe -I
"""
import os, sys, zlib, csv, collections

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_chatter as bc

SUN = bc.ROOT
REF = bc.RENEGADE
LEVELS = bc.measure_originals()


def set_class(set_name, manifest_csv=bc.MANIFEST):
    """Class of a voice set as the chatter build levelled it: the most common class of its existing files."""
    global _SETCLS
    try:
        _SETCLS
    except NameError:
        _SETCLS = collections.defaultdict(collections.Counter)
        for r in csv.DictReader(open(manifest_csv, encoding="utf-8")):
            _SETCLS[r["output_file"].split("/")[1]][r["class"]] += 1
    if set_name in _SETCLS:
        return _SETCLS[set_name].most_common(1)[0][0]
    return None


def install_path(set_name, name):
    return os.path.join(SUN, "Chatter", set_name, name + ".wav")


def treat(src, set_name, name, cls, idle, out):
    """Treats `src` and writes `out`. Returns the process_one record (gain_db, lufs_before, limited, lp_hz ...)."""
    lv = LEVELS[cls]
    job = dict(src=src, dst=out, cat="Renegade", target_lufs=lv["lufs_median"] + (bc.IDLE_OFFSET_DB if idle else 0.0),
               ceil_db=min(lv["peak_median"], bc.CEIL_CAP_DB), hf_limit_db=lv["hf5k_share_db_median"] + 3.0)
    seed = zlib.crc32(install_path(set_name, name).encode("utf-8"))
    orig = bc.radio_treat
    bc.radio_treat = lambda seg, _seed: orig(seg, seed)
    try:
        _, rec = bc.process_one(job)
    finally:
        bc.radio_treat = orig
    rec["target"] = job["target_lufs"]; rec["ceil"] = job["ceil_db"]; rec["cls"] = cls
    return rec
