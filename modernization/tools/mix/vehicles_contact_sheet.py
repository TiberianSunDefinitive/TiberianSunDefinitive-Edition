"""Build one contact sheet of the abandoned-vehicle previews.

Reads modernization/assets/abandoned/vehicles/<ITEM>/<ITEM>_facings.png (8 facings
in 256x192 cells, 4 per row), takes facing 0 (the top-left cell), crops it to the
model, scales it to fit a tile and labels it with the item name and its status.
Writes modernization/assets/abandoned/vehicles_sheet.png. Reads nothing from the game.

    py -I vehicles_contact_sheet.py
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "assets", "abandoned"))
VEH = os.path.join(ROOT, "vehicles")
OUT = os.path.join(ROOT, "vehicles_sheet.png")

# order and status line (status taken from vehicles/CATALOGUE.md)
ITEMS = [
    ("1TNK", "light tank - B4"),
    ("2TNK", "medium tank - B4"),
    ("3TNK", "heavy tank - B4"),
    ("ARTY", "SP artillery - B4"),
    ("M113", "tracked APC - B4"),
    ("MNLY", "mine-layer (M113 copy) - B4"),
    ("MLRS", "rocket launcher - B4"),
    ("MRJ", "radar jammer - B4"),
    ("JEEP", "jeep - B4"),
    ("UTNK", "early Devil's Tongue - B4"),
    ("HELI", "Longbow - B4/B10"),
    ("HIND", "Hind - B4/B10"),
    ("TRAN", "Chinook - B4/B10"),
    ("PROBE", "voxel hunter-seeker - B3"),
    ("TRUK", "cargo truck - NEW"),
    ("TRUCK2", "pickup - NEW"),
    ("AXLE", "debris axle - NEW"),
    ("MTRT", "tiny meteor? - NEW"),
    ("MISL", "missile - NEW"),
    ("MISLORCA", "Orca missile - NEW"),
    ("MISLSAM", "SAM missile - NEW"),
    ("4TNK", "Mammoth, in play - A6"),
    ("FTNK", "Flame Tank, in play - A8"),
    ("ICBM", "ICBM truck, in play - A7"),
    ("DSHP", "Dropship, in play - A1"),
]

CELL_W, CELL_H = 256, 192      # cell size in the source facings sheets
LABEL_SKIP = 16                # source label strip at the top of each cell
TILE_W, TILE_H = 280, 230      # output tile
IMG_H = 180                    # area for the model inside the tile
COLS = 5
BG = (96, 96, 96)


def font(size, bold=False):
    names = ["arialbd.ttf", "segoeuib.ttf"] if bold else ["arial.ttf", "segoeui.ttf"]
    for n in names:
        p = os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Fonts", n)
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def model_crop(path):
    sheet = Image.open(path).convert("RGB")
    cell = sheet.crop((0, LABEL_SKIP, CELL_W, CELL_H))
    bg = cell.getpixel((cell.width - 2, cell.height - 2))
    w, h = cell.size
    px = cell.load()
    xs, ys = [], []
    for y in range(h):
        for x in range(w):
            p = px[x, y]
            if max(abs(p[i] - bg[i]) for i in range(3)) > 12:
                xs.append(x)
                ys.append(y)
    if not xs:
        return cell, bg
    pad = 3
    box = (max(min(xs) - pad, 0), max(min(ys) - pad, 0),
           min(max(xs) + pad + 1, w), min(max(ys) + pad + 1, h))
    return cell.crop(box), bg


def main():
    rows = (len(ITEMS) + COLS - 1) // COLS
    title_h = 44
    sheet = Image.new("RGB", (COLS * TILE_W, title_h + rows * TILE_H), BG)
    d = ImageDraw.Draw(sheet)
    d.text((10, 8), "Abandoned and leftover vehicle voxels (facing 0, UNITTEM.PAL, GDI remap; xN = enlargement, sizes not to scale)",
           fill=(255, 255, 255), font=font(20, True))
    f_name, f_sub = font(18, True), font(14)
    missing = []
    for i, (name, status) in enumerate(ITEMS):
        src = os.path.join(VEH, name, f"{name}_facings.png")
        if not os.path.exists(src):
            missing.append(name)
            continue
        img, bg = model_crop(src)
        scale = min((TILE_W - 20) / img.width, (IMG_H - 10) / img.height, 4.0)
        scale = max(1, int(scale)) if scale >= 1 else scale
        img = img.resize((max(1, int(img.width * scale)), max(1, int(img.height * scale))),
                         Image.NEAREST)
        cx, cy = (i % COLS) * TILE_W, title_h + (i // COLS) * TILE_H
        tile = Image.new("RGB", (TILE_W - 4, TILE_H - 4), bg)
        tile.paste(img, ((tile.width - img.width) // 2, (IMG_H - img.height) // 2 + 2))
        sheet.paste(tile, (cx + 2, cy + 2))
        d.text((cx + 10, cy + IMG_H + 2), f"{name}  x{scale:g}", fill=(255, 255, 255), font=f_name)
        d.text((cx + 10, cy + IMG_H + 24), status, fill=(255, 230, 140), font=f_sub)
    sheet.save(OUT)
    print("wrote", OUT, sheet.size)
    if missing:
        print("missing previews:", ", ".join(missing))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
