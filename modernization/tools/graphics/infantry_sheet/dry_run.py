"""Run the whole chain without drawn art: the base sheets stand in for the generated images.

usage: py -I dry_run.py <UNIT> [--distort]
  Output goes to out/_dryrun/<IMAGE> so it never mixes with real keys. Steps: make_inputs, cut_sheet on
  every base_partN.png (with --distort first resized to 1200 wide, shifted 7 px right and 5 px up, given
  noise and a background tint, saved as JPEG), dry_compare, complete_frames, preview, then
  tc32_read.py on both TC32 files against the new SHP and against the game's original SHP.
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import infantry_lib as L  # noqa: E402

if len(sys.argv) < 2:
    raise SystemExit(__doc__.strip().splitlines()[2])
unit = sys.argv[1]
distort = "--distort" in sys.argv
env = dict(os.environ, INFANTRY_SHEET_OUT=HERE.replace("\\", "/") + "/out/_dryrun" + ("_distorted" if distort else ""))
py = [sys.executable, "-I"]


def run(*a):
    r = subprocess.run(py + [HERE + "/" + a[0]] + list(a[1:]), env=env, capture_output=True, text=True)
    sys.stdout.write(r.stdout)
    if r.returncode:
        sys.stdout.write(r.stderr)
        raise SystemExit("FAILED: %s" % " ".join(a))


info = L.unit_info(unit)
img = info["image"]
out = env["INFANTRY_SHEET_OUT"] + "/" + img
if os.path.exists(out):
    import shutil
    shutil.rmtree(out)
run("make_inputs.py", unit)
parts = sorted(f for f in os.listdir(HERE + "/inputs/" + img) if f.startswith("base_part"))
rng = np.random.default_rng(1)
for f in parts:
    src = HERE + "/inputs/%s/%s" % (img, f)
    if distort:
        im = Image.open(src).convert("RGB")
        im = im.resize((1200, int(round(im.height * 1200 / im.width))), Image.LANCZOS)
        a = np.roll(np.array(im).astype(float), (-5, 7), (0, 1))
        a[:, :7] = a[:, 7:8]
        a[-5:] = a[-6:-5]
        a += rng.normal(0, 3, a.shape) + np.array([4, -3, 5])
        os.makedirs(out + "/distorted", exist_ok=True)
        src = out + "/distorted/" + f.replace(".png", ".jpg")
        Image.fromarray(a.clip(0, 255).astype(np.uint8)).save(src, quality=85)
    run("cut_sheet.py", unit, src, f.split("part")[1].split(".")[0])
run("dry_compare.py", unit)
run("complete_frames.py", unit)
run("preview.py", unit)
for S in (4, 1):
    run("tc32_read.py", "%s/%s_%dx.TC32" % (out, img, S), "%s/%s.SHP" % (out, img))
run("tc32_read.py", "%s/%s_4x.TC32" % (out, img), info["sprite"], "--png", out + "/preview/tc32_read_frame0.png", "--frame", "0")
