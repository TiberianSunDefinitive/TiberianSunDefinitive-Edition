"""Confirm the E1 port on this machine.

usage: py -I port_check.py [--keep]
  1. complete_e1_frames.py (ported) from the 56 delivered key frames -> compare all 772 frames (1x and 4x)
     with assets/gdi_light_infantry/integrated/truecolour_complete and E1GDI.SHP with the parked copy.
  2. build_nod_e1.py (ported) from those frames -> compare with assets/nod_light_infantry/frames*.
  3. tc32_write.py on the re-derived GDI and Nod frames -> compare bytes with _parked/e1_custom/E1GDI.TC32
     and E1NOD.TC32.
  Work goes to out/_e1_port and is deleted afterwards unless --keep. Writes out/_e1_port_check.txt.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV, MEDIA as _SUN_MEDIA
except ImportError:
    _SUN_MEDIA = _sun_os.environ.get("SUN_MEDIA_DIR", "C:/Westwood/SUN-work")
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import hashlib
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.dirname(HERE)
sys.path.insert(0, TOOL)
import tc32_write  # noqa: E402

MOD = (_SUN_DEV + '/modernization')
PARKED = _SUN_MEDIA + "/source/_parked/e1_custom"
WORK = TOOL + "/out/_e1_port"
GDI_REF = MOD + "/assets/gdi_light_infantry/integrated/truecolour_complete"
NOD_REF = MOD + "/assets/nod_light_infantry"


def md5(p):
    return hashlib.md5(open(p, "rb").read()).hexdigest()


def compare(a_root, b_root, n=772):
    res = []
    for sub, suf in (("frames4x", "_4x"), ("frames", "")):
        frames = pixels = 0
        for s in range(n):
            a = np.array(Image.open("%s/%s/E1_%03d%s.png" % (a_root, sub, s, suf)).convert("RGBA"))
            b = np.array(Image.open("%s/%s/E1_%03d%s.png" % (b_root, sub, s, suf)).convert("RGBA"))
            d = int((a != b).any(2).sum()) if a.shape == b.shape else a.shape[0] * a.shape[1]
            pixels += d
            frames += d > 0
        res.append("%s: %d of %d frames differ, %d pixels" % (sub, frames, n, pixels))
    return res


def main():
    lines = []
    if os.path.exists(WORK):
        shutil.rmtree(WORK)
    py = [sys.executable, "-I"]
    subprocess.run(py + [HERE + "/complete_e1_frames.py", "--out", WORK + "/gdi"], check=True, stdout=subprocess.DEVNULL)
    lines.append("1. GDI completion from %s/integrated/truecolour/unzipped (56 keys)" % (MOD + "/assets/gdi_light_infantry"))
    lines += ["   " + r for r in compare(WORK + "/gdi", GDI_REF)]
    lines.append("   E1GDI.SHP md5 %s, parked %s" % (md5(WORK + "/gdi/E1GDI.SHP"), md5(PARKED + "/E1GDI.SHP")))
    subprocess.run(py + [HERE + "/build_nod_e1.py", "--gdi", WORK + "/gdi", "--gdi-shp", WORK + "/gdi/E1GDI.SHP",
                         "--out", WORK + "/nod"], check=True, stdout=subprocess.DEVNULL)
    lines.append("2. Nod derivation from the re-derived GDI frames")
    lines += ["   " + r for r in compare(WORK + "/nod", NOD_REF)]
    lines.append("3. TC32 from the re-derived frames (tc32_write.py, the tc32tool import rules)")
    for side, root, shp, parked in (("GDI", WORK + "/gdi", WORK + "/gdi/E1GDI.SHP", PARKED + "/E1GDI.TC32"),
                                    ("Nod", WORK + "/nod", WORK + "/nod/E1NOD.SHP", PARKED + "/E1NOD.TC32")):
        res = tc32_write.write_all(root, "E1", shp, root + "/tc32")
        lines.append("   %s 4x: md5 %s, parked %s: %s" % (side, md5(res[4][0]), md5(parked),
                                                         "identical" if md5(res[4][0]) == md5(parked) else "DIFFERENT"))
    if "--keep" not in sys.argv:
        shutil.rmtree(WORK)
    open(TOOL + "/out/_e1_port_check.txt", "w", newline="\n").write("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
