"""icons2119_contact_sheet -- contact sheet of an icons-2119 batch for the owner (wave 2100, item 11, step 4).

    py -I icons2119_contact_sheet.py [--out PATH]

One cell per graded picture: the picture at 480x360, its in-game sprite reference, the picture at the
64x48 HUD base size, the cameo id, the art sections it serves and the verdict. Verdict classes:
pass first time (green), pass after regeneration (amber), still fails after its one regeneration (red).
The verdict table below is the record of icons-2119-grades.md plus the attempt-2 check; edit it there first.
Standard library plus Pillow. Reads only; writes the one PNG."""
import argparse
import json
import os

from PIL import Image, ImageDraw, ImageFont

DEV = 'F:/SUN-DEV'
RAW = DEV + '/dist/_build/wave-2100/icons-2119/raw'
INP = DEV + '/modernization/graphics/_cameo_study/hd/full/_inputs/icons2119'
JOBS = DEV + '/modernization/graphics/_cameo_study/hd/full/_jobs/run2119.json'
OUT = DEV + '/modernization/docs/_triage/shots-fixes-2100/icons-2119/contact_sheet.png'
FONT_DIR = 'C:/Westwood/SUN/Fonts'

# (stem, attempt, verdict class, short reason)
CELLS = [
    ('CAHOSPICON', 1, 'first', 'pass: matches sprite part for part'),
    ('CTDAMICON', 1, 'first', 'pass: every metric in band'),
    ('MECHBAYICON', 1, 'first', 'pass: every metric in band'),
    ('CA0008ICON', 1, 'first', 'pass: matches sprite'),
    ('CAARAYICON', 1, 'first', 'pass: matches sprite (3 dishes)'),
    ('GAOLDCC3ICON', 1, 'first', 'pass: matches sprite'),
    ('CAARMRICON', 1, 'fail1', 'fail: yard floor is a pixel mosaic'),
    ('CAARMRICON', 2, 'still', 'still fails: yard mosaic remains'),
]
CLASS = {
    'first': ('PASS - FIRST TIME', (46, 140, 70)),
    'regen': ('PASS - AFTER REGENERATION', (196, 140, 30)),
    'fail1': ('FAIL - ATTEMPT 1 (REGENERATED)', (120, 120, 120)),
    'still': ('STILL FAILS AFTER REGENERATION', (180, 50, 45)),
}

CW, IW, IH = 500, 472, 354
CH = 600
PAD = 10


def font(size, bold=False):
    name = 'IBMPlexMono-SemiBold.ttf' if bold else 'IBMPlexMono-Medium.ttf'
    try:
        return ImageFont.truetype(os.path.join(FONT_DIR, name), size)
    except OSError:
        return ImageFont.load_default()


def fit(im, w, h):
    im = im.convert('RGB')
    k = min(w / im.width, h / im.height)
    return im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.Resampling.LANCZOS)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', default=OUT)
    a = ap.parse_args()

    jobs = {j['subjects'][0]['cam']: j for j in json.load(open(JOBS, encoding='utf-8'))}
    cols = 4
    rows = (len(CELLS) + cols - 1) // cols
    head_h = 96
    W, H = cols * CW + PAD, head_h + rows * CH + PAD
    sheet = Image.new('RGB', (W, H), (24, 24, 26))
    d = ImageDraw.Draw(sheet)
    f_t, f_b, f_s = font(26, True), font(17, True), font(15)
    d.text((PAD + 4, 12), 'icons-2119 tech batch - wave 2100 item 11 - contact sheet', font=f_t, fill=(235, 235, 235))
    n_first = sum(1 for c in CELLS if c[2] == 'first')
    n_regen = sum(1 for c in CELLS if c[2] == 'regen')
    n_still = sum(1 for c in CELLS if c[2] == 'still')
    d.text((PAD + 4, 50), 'passed first time: %d   passed after regeneration: %d   still fail: %d   '
           '(verdicts: icons-2119-grades.md; looks are the owner\'s call)' % (n_first, n_regen, n_still),
           font=f_s, fill=(200, 200, 200))
    x = PAD + 4
    for key in ('first', 'regen', 'still'):
        label, col = CLASS[key]
        d.rectangle((x, 74, x + 14, 88), fill=col)
        d.text((x + 20, 72), label, font=f_s, fill=(200, 200, 200))
        x += 30 + int(d.textlength(label, font=f_s)) + 20

    for n, (stem, att, cls, reason) in enumerate(CELLS):
        cx = PAD + (n % cols) * CW
        cy = head_h + (n // cols) * CH
        label, col = CLASS[cls]
        d.rectangle((cx, cy, cx + CW - PAD, cy + CH - PAD), fill=(36, 36, 40), outline=col, width=4)
        job = jobs[stem]
        types = ', '.join(job['subjects'][0]['types'])
        d.text((cx + 10, cy + 8), '%s  (attempt %d)' % (stem, att), font=f_b, fill=(240, 240, 240))
        d.text((cx + 10, cy + 30), '%s  [%s]' % (job['subjects'][0]['label'], types), font=f_s, fill=(190, 190, 190))
        pic = Image.open('%s/%s/attempt%d.png' % (RAW, stem, att))
        sheet.paste(fit(pic, IW, IH), (cx + 14, cy + 54))
        sp = fit(Image.open('%s/%s_sprite.png' % (INP, stem)), 330, 110)
        sheet.paste(sp, (cx + 10, cy + 54 + IH + 8))
        small = pic.convert('RGB').resize((64, 48), Image.Resampling.LANCZOS)
        sx = cx + 10 + 330 + 30
        sheet.paste(small, (sx, cy + 54 + IH + 8))
        d.text((sx, cy + 54 + IH + 8 + 50), '64x48 HUD', font=f_s, fill=(150, 150, 150))
        d.text((sx, cy + 54 + IH + 8 + 70), '<- sprite', font=f_s, fill=(150, 150, 150))
        by = cy + CH - PAD - 46
        d.rectangle((cx + 4, by, cx + CW - PAD - 4, cy + CH - PAD - 4), fill=col)
        d.text((cx + 12, by + 2), label, font=f_b, fill=(255, 255, 255))
        d.text((cx + 12, by + 22), reason, font=f_s, fill=(255, 255, 255))

    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    sheet.save(a.out, optimize=True)
    print(a.out, sheet.size)


if __name__ == '__main__':
    main()
