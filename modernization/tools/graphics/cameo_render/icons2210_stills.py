"""icons2210_stills -- cutscene stills of the two story characters of the selection icons (wave 2200 lane icons2-2210).

Takes single frames from the game's own cutscenes, as extracted losslessly by tools/extract_vqa_lossless.py into
<WORK>/cutscenes/lossless/<MOVIESxx>/<NAME>.mkv (FFV1, the VQA frames unchanged), and writes for each character:
  graphics/_cameo_study/hd/full/_inputs/icons2119/<STEM>_stills.png   three crops side by side (face, hair, costume)
  graphics/_cameo_study/hd/full/_inputs/icons2119/stills/<STEM>_<MOVIE>_<sec>.png   the full frames used
The speaker and time of each frame come from the game's captions (Captions/en/<MOVIE>.vtt cues "<v Oxanna>",
"<v Tratos>"); each frame was checked by eye to show that character. No generative step.

    py -I icons2210_stills.py
"""
import os
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', '..')))
from sunpaths import MEDIA, DEV  # noqa: E402

FFMPEG = 'C:/Program Files/ShareX/ffmpeg.exe'
LOSSLESS = MEDIA + '/cutscenes/lossless'
OUT = DEV + '/modernization/graphics/_cameo_study/hd/full/_inputs/icons2119'
H = 384

# stem -> [(movie, second, crop box on the 640x400 frame (l, t, r, b), what it shows)]
STILLS = {
    'OXANNAICON': [
        ('NOD_M02', 124, (150, 0, 520, 400), 'face close-up: black beret with the red Nod emblem, blonde hair tied back'),
        ('NOD_M02', 118, (60, 40, 380, 400), 'seated at the command console: black high-collared uniform, beret'),
        ('NOD_M03', 36, (180, 40, 500, 400), 'news studio: blonde hair worn loose, black high-collared uniform'),
    ],
    'TRATOSICON': [
        ('FSGDIINT', 25, (150, 40, 480, 330), 'on a monitor: brown hooded robe, grey hair, green Tiberium crystals on the face'),
        ('FSGDIINT', 31, (60, 60, 400, 380), 'profile in the hood: crystal growths along the cheek and jaw'),
        ('GDI_M10A', 15, (120, 0, 560, 400), 'face close-up: grey hair, weathered skin set with small green crystals'),
    ],
}


def movie(name):
    for d in sorted(os.listdir(LOSSLESS)):
        p = '%s/%s/%s.mkv' % (LOSSLESS, d, name)
        if os.path.exists(p):
            return p
    raise FileNotFoundError(name)


def frame(name, sec, dst):
    subprocess.run([FFMPEG, '-v', 'error', '-y', '-ss', str(sec), '-i', movie(name), '-frames:v', '1', dst], check=True)
    return Image.open(dst).convert('RGB')


def main():
    os.makedirs(OUT + '/stills', exist_ok=True)
    for stem, rows in STILLS.items():
        crops = []
        for name, sec, box, _ in rows:
            im = frame(name, sec, '%s/stills/%s_%s_%d.png' % (OUT, stem, name, sec))
            c = im.crop(box)
            crops.append(c.resize((round(c.width * H / c.height), H), Image.LANCZOS))
        gap = 12
        sheet = Image.new('RGB', (sum(c.width for c in crops) + gap * (len(crops) - 1), H), (0, 0, 0))
        x = 0
        for c in crops:
            sheet.paste(c, (x, 0))
            x += c.width + gap
        sheet.save('%s/%s_stills.png' % (OUT, stem))
        print(stem, sheet.size, [r[:2] for r in rows])


if __name__ == '__main__':
    main()
