"""Dry-run check: compare cut key frames with the base frames they were cut from.

Cells whose pose comes from the original sprite (anchored to its foot) are listed, not compared.

usage: py -I dry_compare.py <UNIT>
"""
import json, os, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import infantry_lib as L

info = L.unit_info(sys.argv[1])
grid = json.load(open(L.TOOL + "/inputs/%s/grid.json" % info["image"]))
W, H = grid["canvas"]
kj = json.load(open(L.OUT + "/%s/keys/keys.json" % info["image"]))
ious, drifts, cdiff = [], [], []
skipped = []
for p in grid["parts"]:
    for c in p["cells"]:
        if kj.get(str(c["slot"]), {}).get("anchor") != "base":
            skipped.append(c["row"])
            continue
        kp = L.OUT + "/%s/keys/%03d_4x.png" % (info["image"], c["slot"])
        if not os.path.exists(kp):
            print("missing", c["slot"]); continue
        k = np.array(Image.open(kp).convert("RGBA"))
        b = L.load_base4x(grid["side"], c["e1_slot"], W, H)
        ious.append(L.silhouette_iou(k, b))
        fk, fb = L.foot_anchor(k, 4), L.foot_anchor(b, 4)
        drifts.append((max(abs(fk[0] - fb[0]), abs(fk[1] - fb[1])) / 4.0, c["slot"]))
        both = (k[..., 3] > 0) & (b[..., 3] > 0)
        cdiff.append(float(np.abs(k[both, :3].astype(int) - b[both, :3].astype(int)).mean()) if both.any() else 0)
print("%s: %d base-anchored keys; silhouette IoU vs base min %.3f mean %.3f; foot drift median %.2f, max %.2f game px (slot %d); mean colour error %.1f/255" %
      (info["image"], len(ious), min(ious), float(np.mean(ious)), float(np.median([d for d, _ in drifts])), max(drifts)[0], max(drifts)[1], float(np.mean(cdiff))))
if skipped:
    print("  not compared (pose and anchor taken from the original sprite): %d cells in rows %s" %
          (len(skipped), ", ".join(sorted(set(skipped)))))
