"""Copies the 49 raw CABAL takes (cabal_raw_v3/new, made by cc_raw.deliver) to Speech/CABAL/<final id>.wav.
A file already there is moved to Speech/CABAL_backup_<date>_h22/ first; the owner-made clips are never written."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, shutil, sys, wave, json, datetime
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lines_h22 import ROWS
SRC = (_SUN_DEV.replace("/", "\\") + '\\modernization\\audio_library\\cabal_raw_v3\\new'); DST = r"C:\Westwood\SUN\Speech\CABAL"
BACKUP = os.path.join(r"C:\Westwood\SUN\Speech", "CABAL_backup_%s_h22" % datetime.date.today().isoformat())
OWNER = {"VOX_STRUCTURE_GARRISONED", "VOX_STRUCTURE_ABANDONED"}
done = []
for take, vid, text, stem in ROWS:
    assert vid not in OWNER
    s = os.path.join(SRC, take + ".wav"); d = os.path.join(DST, vid + ".wav")
    w = wave.open(s); fmt = (w.getnchannels(), w.getsampwidth(), w.getframerate()); n = w.getnframes(); w.close()
    assert fmt == (1, 2, 22050), (take, fmt); assert os.path.getsize(s) <= 126000, take
    if os.path.exists(d):
        os.makedirs(BACKUP, exist_ok=True); shutil.move(d, os.path.join(BACKUP, vid + ".wav"))
    shutil.copy2(s, d); done.append(dict(id=vid, take=take, seconds=round(n / 22050, 3), bytes=os.path.getsize(d)))
json.dump(done, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "install_cabal.json"), "w"), indent=1)
print(len(done), "installed; backup folder used:", os.path.isdir(BACKUP))
