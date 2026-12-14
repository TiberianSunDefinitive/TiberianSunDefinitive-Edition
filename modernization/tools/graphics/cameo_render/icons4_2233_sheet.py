"""icons4_2233_sheet -- the owner's sheet of lane icons4-2233 part 3 (the loaded Truck and the two ICBM icons made again).

    py -I icons4_2233_sheet.py     writes docs/_triage/shots-fixes-2200/icons4-2233/owner_sheet.png

Makes no picture and judges nothing: verdicts are the checker's (docs/_triage/icons4-2233-rework-check.md), the looks are the
owner's. Standard library plus Pillow; helpers and layout style are those of icons3_2232_finish.py."""
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2119_contact_sheet as c19  # noqa: E402

DEV = 'F:/SUN-DEV'
T = DEV + '/modernization/docs/_triage'
STAGE = DEV + '/dist/_build/wave-2100/icons-2119'
RAW = STAGE + '/raw'
HELD = STAGE + '/Cameos-held'
OUT = T + '/shots-fixes-2200/icons4-2233'
REFS = OUT + '/refs'
BG, CELL = (24, 24, 26), (36, 36, 40)
GREEN, PURPLE, GREY, AMBER = (46, 140, 70), (130, 90, 160), (110, 110, 110), (196, 140, 30)

f_t, f_h, f_b, f_s = c19.font(30, True), c19.font(22, True), c19.font(18, True), c19.font(16)
W_ = 2100
PAD = 14


def wrap(d, text, font, width):
    lines = []
    for para in text.split('\n'):
        cur = ''
        for word in para.split(' '):
            t = (cur + ' ' + word).strip()
            if d.textlength(t, font=font) <= width or not cur:
                cur = t
            else:
                lines.append(cur)
                cur = word
        lines.append(cur)
    return lines


def text_block(d, xy, text, font, fill, width, lh):
    x, y = xy
    for ln in wrap(d, text, font, width):
        d.text((x, y), ln, font=font, fill=fill)
        y += lh
    return y


def height_of(text, font, width, lh):
    return len(wrap(ImageDraw.Draw(Image.new('RGB', (10, 10))), text, font, width)) * lh


def fit(im, w, h, bg=CELL):
    im = im.convert('RGB')
    k = min(w / im.width, h / im.height)
    r = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.Resampling.LANCZOS)
    out = Image.new('RGB', (w, h), bg)
    out.paste(r, ((w - r.width) // 2, (h - r.height) // 2))
    return out


def small_pair(sheet, d, im, x, y, label):
    """The picture at the 128x96 the sidebar draws at 3840x2160 (1:1) and the same at 2x (nearest)."""
    s = im.convert('RGB').resize((128, 96), Image.LANCZOS)
    sheet.paste(s, (x, y))
    sheet.paste(s.resize((256, 192), Image.NEAREST), (x + 142, y))
    d.text((x, y + 198), label, font=f_s, fill=(190, 190, 190))
    d.text((x, y + 218), '128x96 as drawn at 3840x2160 (left), 2x (right)', font=f_s, fill=(150, 150, 150))


def raw(stem, n):
    return Image.open('%s/%s/attempt%d.png' % (RAW, stem, n))


HEADER = [
    'For the owner. The three icons you sent back on 2026-12-11 at 22:54 were made again, one attempt each, and checked by a second agent '
    'who wrote no prompt (docs/_triage/icons4-2233-rework-check.md). The verdicts on this sheet are the checker\'s; how the pictures look is your call.',
    'Nothing here is installed. The three are staged at 256x192 in <STAGE>/Cameos-held/ (not in Cameos/) with their held entries and art lines, '
    'until you approve each. <STAGE> = SUN-dev/dist/_build/wave-2100/icons-2119.',
    'Each picture is shown large, then at 128x96, the size the sidebar draws at 3840x2160 (left, 1:1), and 2x of that (right, hard pixels) so that it can be read.',
]

TRUCK_WORDS = '"Loaded and Empty truck need the same cab design"'
ICBM_WORDS = '"ICBM is a Nod unit, deployed or otherwise."'

TRUCK_CHECK = (
    'CHECKER: PASS (TRUCKBICON attempt 3). The new picture is the approved empty Truck with a crate added. Diffed pixel by pixel against the '
    'empty Truck: the plate, camera and zoom are unchanged (no background pixel differs by more than 60); the cab, front wheel, rear wheels and near side '
    'rail differ only by regeneration noise on their edges; everything that changed lies inside the bed, where the crate stands, and in the far rail and '
    'front bulkhead that the crate now hides. The same tall pale grey raised roof over a black lower cab, the same wide lavender-tinted windscreen with '
    'two wipers, door, mirrors, two square headlights, grille, bumper, curved black exhaust stack, fuel tank, steps and frame, and the same three axles. '
    'The only difference is the load: a large ochre crate with darker battens and metal corner brackets, taller than the cab roof, as the sprite\'s crate is. '
    'What the owner saw (attempt 2) had a lower, rounder cab, a straight exhaust and a thin plain bed; all of that is gone. At 128x96 the two icons read as '
    'one truck, empty and loaded.')
TRUCK_REMARK = (
    'Checker\'s remark, not a fault: at full size the top of the crate shows some square lighter and darker patches (the voxel render\'s blocks, carried '
    'over although the prompt forbade it) and there are a few faint pink specks on the right-end band and the cab-end band. Neither shows at 128x96.')

ICBM_CHECK = (
    'CHECKER: PASS (ICBMICON attempt 2 and GAICBMICON attempt 2). Both stand on the Nod plate (the dark wall with the red glow band, the dark floor with faint '
    'red cell lines), the plate of the staged NAMNTKICON. No GDI gold or blue is left. Share of the frame that is gold or yellow: ICBMICON attempt 1 (the one '
    'you rejected) 10.9%, new 0.15%; GAICBMICON attempt 1 1.5%, new 0.13%; the approved Nod icon NAMNTK 0.15%. Blue or teal: 0.7% and 0%, now 0 on both. '
    'The old gold rail was hue 40, saturation 0.55; the new rail is deep crimson (hue 2, saturation 0.65). Hulls are charcoal and slate gunmetal with '
    'crimson hubs, rail, cradle, gantry and stabiliser joints; the glass is dark and red-tinted. One carrier in both: the same low angle-fronted armoured cab '
    'with two windscreen panes, door and tow hooks, the same tracked chassis (7 road wheels with crimson hubs, a sprocket and an idler), the same hydraulic '
    'cylinders and round stabiliser pads, the same charcoal missile with saddle bands and tail fins. Mobile form: the missile lies along the whole top, nose '
    'above the cab, tail in the crimson erector cradle, stabilisers stowed. Deployed form: four stabiliser legs out on steel foot pads, the missile upright '
    'at the rear beside a crimson lattice gantry, the empty deck in front. The deployed carrier faces the other way (rear upper left, cab lower right); '
    'that is how the game\'s own deployed sprite shows it, so it is the same vehicle. Both forms read at 128x96. Framing and style are the batch\'s: the mobile '
    'form fills about 8 to 94 percent of the width like NAMNTK, nothing is cut off (the raised nose stops about 40 px of 1752 below the top edge: tight, not cut).')
ICBM_REMARK = (
    'Checker\'s remark, not a fault: both icons carry a few dull olive-khaki strap plates (three bands on the mobile hull behind the cab, six or seven small '
    'plates on the deployed deck near the cab; hue 44 to 45, saturation 0.25 to 0.30). That is not the old GDI gold (saturation 0.55) and not blue, but it lies '
    'in the style guide\'s GDI olive-sand band. They come from the fixed tan patches of the game\'s own model, drawn as grime. If you read them as GDI paint, '
    'the fix is a local recolour of those plates to slate gunmetal with image tools, not a new generation.')

OWNER_Q = [
    ('1', 'The loaded Truck (TRUCKBICON attempt 3): approve, or one more try? Your words were "Loaded and Empty truck need the same cab design". '
          'The crate top shows square patches at full size only (see the remark); say if that matters.'),
    ('2', 'The Missile Launcher (ICBMICON attempt 2) and the Deployed ICBM (GAICBMICON attempt 2): approve each, or one more try? '
          'The olive-khaki strap plates: leave them, or recolour them to gunmetal (a local recolour, no new generation)?'),
    ('3', 'Not decided by anyone: the rules still list the Missile Launcher as Owner=GDI and cut (TechLevel=-1). This lane made pictures only and touched no '
          'rules. Whether the rules should say Nod is a separate decision for you.'),
]

STATE_ROWS = [
    ('TRUCKBICON', 'Truck (loaded)', 'held, checker PASS, owner has not seen it', 'attempt 3', 'Cameos-held/TRUCKBICON.PNG (256x192)', '[TRUCKB] Cameo=TRUCKBICON', PURPLE),
    ('ICBMICON', 'Missile Launcher (mobile)', 'held, checker PASS, owner has not seen it', 'attempt 2', 'Cameos-held/ICBMICON.PNG (256x192)', '[ICBM] Cameo=ICBMICON', PURPLE),
    ('GAICBMICON', 'Deployed ICBM', 'held, checker PASS, owner has not seen it', 'attempt 2', 'Cameos-held/GAICBMICON.PNG (256x192)', '[GAICBM] Cameo=GAICBMICON', PURPLE),
    ('TRUCKAICON', 'Truck (empty)', 'approved by the owner; only a reference here', 'attempt 2', 'Cameos/TRUCKAICON.PNG', '(already staged)', GREEN),
]


def build():
    PW, PH = 640, 480
    sheet_parts = []

    # measure
    tmp = ImageDraw.Draw(Image.new('RGB', (10, 10)))
    head_h = 12 + 44 + sum(height_of(l, f_s, W_ - 2 * PAD, 22) for l in HEADER) + 14
    TW = W_ - 2 * PAD - 24

    def block_h(words, check, remark):
        return (46 + 24 + PH + 14 + 250 + 12 + 26 + height_of('owner\'s words: ' + words, f_b, TW, 24) + 10 + height_of(check, f_s, TW - 16, 22) + 12
                + height_of(remark, f_s, TW - 16, 22) + 24)

    truck_h = block_h(TRUCK_WORDS, TRUCK_CHECK, TRUCK_REMARK)
    IW, IH = 500, 375
    icbm_h = (46 + 24 + IH + 14 + 250 + 12 + 26 + height_of('owner\'s words: ' + ICBM_WORDS, f_b, TW, 24) + 10
              + height_of(ICBM_CHECK, f_s, TW - 16, 22) + 12 + height_of(ICBM_REMARK, f_s, TW - 16, 22) + 24 + 24 + 200 + 20)
    q_h = 60 + sum(height_of(q, f_s, TW - 60, 22) + 10 for _, q in OWNER_Q) + 20
    tab_h = 60 + 30 * (len(STATE_ROWS) + 1) + 30
    H = head_h + truck_h + icbm_h + q_h + tab_h + PAD

    sheet = Image.new('RGB', (W_, H), BG)
    d = ImageDraw.Draw(sheet)
    d.text((PAD, 12), 'icons4-2233 - the loaded Truck and the ICBM icons made again - selection icons', font=f_t, fill=(240, 240, 240))
    y = 56
    for l in HEADER:
        y = text_block(d, (PAD, y), l, f_s, (205, 205, 205), W_ - 2 * PAD, 22)
    y += 14

    # ------------------------------------------------------------------ the trucks
    h = truck_h
    d.rectangle((PAD, y, W_ - PAD, y + h - 10), fill=CELL, outline=PURPLE, width=4)
    d.text((PAD + 12, y + 10), 'TRUCKBICON  -  Truck (loaded): the same truck as the approved empty one, carrying its load', font=f_h, fill=(245, 245, 245))
    cols = [('TRUCKAICON attempt 2: the approved empty Truck (the reference)', raw('TRUCKAICON', 2), 'empty Truck, approved'),
            ('TRUCKBICON attempt 2: the loaded Truck you saw and sent back', raw('TRUCKBICON', 2), 'old loaded Truck'),
            ('TRUCKBICON attempt 3: the new loaded Truck', raw('TRUCKBICON', 3), 'new loaded Truck')]
    cw = (W_ - 2 * PAD - 24) // 3
    for i, (lab, im, sm) in enumerate(cols):
        x = PAD + 12 + i * cw
        yy = y + 46
        d.text((x, yy), lab, font=f_s, fill=(200, 200, 200))
        sheet.paste(fit(im, PW, PH), (x, yy + 24))
        small_pair(sheet, d, im, x, yy + 24 + PH + 14, sm)
    yy = y + 46 + 24 + PH + 14 + 250 + 12
    d.text((PAD + 12, yy), 'owner\'s words: ' + TRUCK_WORDS, font=f_b, fill=(245, 245, 245))
    yy += 30
    bh = height_of(TRUCK_CHECK, f_s, TW - 16, 22) + 12
    d.rectangle((PAD + 12, yy, W_ - PAD - 12, yy + bh), fill=GREEN)
    yy = text_block(d, (PAD + 20, yy + 6), TRUCK_CHECK, f_s, (255, 255, 255), TW - 16, 22) + 12
    text_block(d, (PAD + 12, yy), TRUCK_REMARK, f_s, (225, 225, 225), TW, 22)
    y += h

    # ------------------------------------------------------------------ the ICBMs
    h = icbm_h
    d.rectangle((PAD, y, W_ - PAD, y + h - 10), fill=CELL, outline=PURPLE, width=4)
    d.text((PAD + 12, y + 10), 'ICBMICON and GAICBMICON  -  Missile Launcher, mobile and deployed: one Nod vehicle in two states', font=f_h, fill=(245, 245, 245))
    cols = [('ICBMICON attempt 1: rejected (GDI plate)', raw('ICBMICON', 1), 'old mobile'),
            ('ICBMICON attempt 2: new, mobile form (Nod)', raw('ICBMICON', 2), 'new mobile'),
            ('GAICBMICON attempt 1: held (neutral plate)', raw('GAICBMICON', 1), 'old deployed'),
            ('GAICBMICON attempt 2: new, deployed form (Nod)', raw('GAICBMICON', 2), 'new deployed')]
    cw = (W_ - 2 * PAD - 24) // 4
    for i, (lab, im, sm) in enumerate(cols):
        x = PAD + 12 + i * cw
        yy = y + 46
        text_block(d, (x, yy), lab, f_s, (200, 200, 200), cw - 20, 20)
        sheet.paste(fit(im, IW, IH), (x, yy + 24))
        small_pair(sheet, d, im, x, yy + 24 + IH + 14, sm)
    yy = y + 46 + 24 + IH + 14 + 250 + 12
    d.text((PAD + 12, yy), 'owner\'s words: ' + ICBM_WORDS, font=f_b, fill=(245, 245, 245))
    yy += 30
    bh = height_of(ICBM_CHECK, f_s, TW - 16, 22) + 12
    d.rectangle((PAD + 12, yy, W_ - PAD - 12, yy + bh), fill=GREEN)
    yy = text_block(d, (PAD + 20, yy + 6), ICBM_CHECK, f_s, (255, 255, 255), TW - 16, 22) + 12
    yy = text_block(d, (PAD + 12, yy), ICBM_REMARK, f_s, (225, 225, 225), TW, 22) + 14
    # references used
    d.text((PAD + 12, yy), 'References the new pictures were made with (sprites in the Nod house colour):', font=f_s, fill=(200, 200, 200))
    refs = [('ICBM voxel render, Nod remap', REFS + '/ICBM_mobile_voxel_render_nod_remap.png'),
            ('GAICBM deployed sprite, Nod remap', REFS + '/GAICBM_deployed_sprite_nod_remap_temperate_snow.png'),
            ('the Nod plate', REFS + '/plate_nod_bg_nod_ground.png'),
            ('NAMNTKICON, the finish example', REFS + '/NAMNTK_staged_nod_vehicle_finish_example_1024.png'),
            ('loaded Truck sprite (the crate)', REFS + '/TRUCKB_loaded_truck_voxel_render_load_reference.png')]
    rw = (W_ - 2 * PAD - 24) // len(refs)
    for i, (lab, p) in enumerate(refs):
        x = PAD + 12 + i * rw
        sheet.paste(fit(Image.open(p), 300, 150, (16, 16, 18)), (x, yy + 24))
        d.text((x, yy + 24 + 154), lab, font=f_s, fill=(170, 170, 170))
    y += h

    # ------------------------------------------------------------------ the owner's questions
    h = q_h
    d.rectangle((PAD, y, W_ - PAD, y + h - 10), fill=CELL, outline=AMBER, width=4)
    d.text((PAD + 12, y + 10), 'For you to decide', font=f_h, fill=(245, 245, 245))
    yy = y + 50
    for n, q in OWNER_Q:
        d.text((PAD + 12, yy), n + '.', font=f_b, fill=(255, 220, 140))
        yy = text_block(d, (PAD + 48, yy), q, f_s, (235, 235, 235), TW - 60, 22) + 10
    y += h

    # ------------------------------------------------------------------ one line per icon
    d.rectangle((PAD, y, W_ - PAD, y + tab_h - 10), fill=CELL, outline=(120, 120, 120), width=2)
    d.text((PAD + 12, y + 10), 'State and where each file is (<STAGE> = dist/_build/wave-2100/icons-2119)', font=f_h, fill=(245, 245, 245))
    yy = y + 48
    cx = [PAD + 12, PAD + 380, PAD + 970, PAD + 1075, PAD + 1440]
    for k, hd in enumerate(('icon', 'state', 'attempt', 'file under <STAGE>/', 'art line')):
        d.text((cx[k], yy), hd, font=f_b, fill=(200, 200, 200))
    yy += 30
    for stem, name, state, att, fil, art, col in STATE_ROWS:
        d.rectangle((cx[0] - 8, yy + 4, cx[0] - 3, yy + 26), fill=col)
        d.text((cx[0], yy + 3), '%s  %s' % (stem, name), font=f_s, fill=(235, 235, 235))
        d.text((cx[1], yy + 3), state, font=f_s, fill=(235, 235, 235))
        d.text((cx[2], yy + 3), att, font=f_s, fill=(235, 235, 235))
        d.text((cx[3], yy + 3), fil, font=f_s, fill=(235, 235, 235))
        d.text((cx[4], yy + 3), art, font=f_s, fill=(235, 235, 235))
        yy += 30
    os.makedirs(OUT, exist_ok=True)
    sheet.save(OUT + '/owner_sheet.png', optimize=True)
    print(OUT + '/owner_sheet.png', sheet.size)


if __name__ == '__main__':
    build()
