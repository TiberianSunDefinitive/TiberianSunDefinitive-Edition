# Joins the hudshot cameo card renders into one labelled sheet: the 1080p cards enlarged 2x with
# nearest-neighbour so they can be judged on screen (they are 1:1 pixels in the game), then the 4K cards.
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys
from PIL import Image, ImageDraw

folder = sys.argv[1] if len(sys.argv) > 1 else (_SUN_DEV.replace("/", "\\") + '\\modernization\\docs\\_triage\\evidence\\b49-hd-cameos')
a = Image.open(os.path.join(folder, "cameo_cards_1080p.png")).convert("RGB")
a = a.resize((a.width * 2, a.height * 2), Image.NEAREST)
b = Image.open(os.path.join(folder, "cameo_cards_4k.png")).convert("RGB")
W = max(a.width, b.width) + 24
sheet = Image.new("RGB", (W, a.height + b.height + 120), (16, 17, 20))
d = ImageDraw.Draw(sheet)
note = "Each pair: HD picture (left), original cameo (right). Rows: normal, locked (greyed), building 45%. Last pair (Barracks) has no HD file: both sides are the original."
d.text((12, 8), "1080p cards (cameo 64 x 48 px), enlarged 2x. " + note, fill=(220, 220, 220))
sheet.paste(a, (12, 28))
d.text((12, 28 + a.height + 12), "4K cards (cameo 128 x 96 px), 1:1.", fill=(220, 220, 220))
sheet.paste(b, (12, 28 + a.height + 32))
sheet.save(os.path.join(folder, "hd_cameo_cards.png"))
print(sheet.size)
