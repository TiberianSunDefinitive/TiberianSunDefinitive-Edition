"""icons2210_prep -- inputs, jobs and the backdrop study sheet of wave 2200 lane icons2-2210 (steps 1 and 2).

    py -I icons2210_prep.py inputs     paved Armory reference + its layout guide (step 1)
    py -I icons2210_prep.py jobs       _jobs/run2210.json: four corrections and three civilian plate jobs
    py -I icons2210_prep.py plates     cut the generated plates (raw/BGCIV<X>/attempt1.png) to 512x384 inputs
    py -I icons2210_prep.py study      layout guides of the two garrison buildings on every candidate plate, and
                                       the eight garrison study jobs appended to run2210.json
    py -I icons2210_prep.py sheet      shots-fixes-2200/icons2-2210/civilian_backdrop_study.png
    py -I icons2210_prep.py civ2234    (lane icons5-2234, step 1) layout guides of the 56 civilian icons rebuilt on the
                                       mixed plate bg_civilian_bc, _jobs/run2234.json (infantry-1 + the 56 civilian
                                       jobs, field `chunk`) and _jobs/run2234_chunks.json; `civ2234 --check` only
                                       validates the layout function against the run2119 guides, writes nothing

Reads the run2119 jobs and inputs (icons2119_refs.py, icons2119_prompts.py); writes only into _inputs/icons2210/,
_jobs/run2210.json and the lane's shots folder. No generative step.
"""
import json
import os
import re
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

MOD = 'F:/SUN-DEV/modernization'
STUDY = MOD + '/graphics/_cameo_study/hd/full'
IN19 = STUDY + '/_inputs/icons2119'
IN = STUDY + '/_inputs/icons2210'
BG = STUDY + '/_inputs'
JOBS19 = STUDY + '/_jobs/run2119.json'
JOBS = STUDY + '/_jobs/run2210.json'
RAW = 'F:/SUN-DEV/dist/_build/wave-2100/icons-2119/raw'
SHOTS = MOD + '/docs/_triage/shots-fixes-2200/icons2-2210'
GREY = (96, 96, 100)

PLATES = {
    'A': ('BGCIVA', 'bg_civilian_a', 'civic concrete',
          'a civilian town plate of plain civic concrete: the back wall is made of large warm light-grey poured-concrete '
          'panels with faint formwork tie holes and thin vertical seams, lit by a soft warm amber street-lamp glow along '
          'the top edge of the wall that fades downward; the floor is pale grey concrete sidewalk paving: large square '
          'slabs in a regular grid with thin joints, a little weathering and faint water stains'),
    'B': ('BGCIVB', 'bg_civilian_b', 'old brick at dusk',
          'a civilian town plate of old brick at dusk: the back wall is made of muted brown-red brick panels framed by '
          'plain concrete pilasters at the panel seams, lit from above by a cool blue-violet evening glow that fades '
          'downward; the floor is dark grey stone paving flags in a regular grid with thin joints, slightly worn'),
    'C': ('BGCIVC', 'bg_civilian_c', 'overcast tile and asphalt',
          'a civilian town plate of overcast daylight: the back wall is made of pale cream-grey ceramic-tiled panels '
          'with thin vertical seams, lit from above by cool, neutral, overcast daylight that fades downward; the floor '
          'is dark weathered asphalt with faint worn patches and fine aggregate, and no road markings of any kind'),
}
GARRISON = ('CITY10ICON', 'CITY16ICON')  # Urban Storefront (low shop), Highrise Hotel (tall block); both CanBeOccupied


def style_paragraph():
    txt = open(STUDY + '/_jobs/STYLE_GUIDE.md', encoding='utf-8').read()
    return re.search(r'## 2\. Standard Style Paragraph.*?\n> (.+?)\n', txt, re.S).group(1).strip()


def jobs19():
    return {j['subjects'][0]['cam']: j for j in json.load(open(JOBS19, encoding='utf-8'))}


# ---------------------------------------------------------------------------------------------------------------- inputs
def sprite_rgba(path):
    """the 4x hard-pixel reference back to a 1x RGBA cut-out (grey background keyed out)."""
    im = np.asarray(Image.open(path).convert('RGB'))
    small = im[2::4, 2::4]
    a = (np.abs(small.astype(int) - np.array(GREY)).sum(2) > 6).astype(np.uint8) * 255
    return np.concatenate([small, a[..., None]], 2)


def layout(rgba, backdrop_png, fill_w=0.92, fill_h=0.84, base=0.93, blur=6):
    """the icons2119_refs.layout() framing, on any 512x384 plate."""
    bg = Image.open(backdrop_png).convert('RGB')
    W, H = bg.size
    ys, xs = np.nonzero(rgba[..., 3] > 0)
    sub = rgba[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    h, w = sub.shape[:2]
    f = min(fill_w * W / w, fill_h * H / h)
    im = Image.fromarray(sub, 'RGBA').resize((max(1, int(w * f)), max(1, int(h * f))), Image.BILINEAR)
    layer = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    layer.paste(im, (int((W - im.width) / 2), int(base * H - im.height)))
    return Image.alpha_composite(bg.convert('RGBA'), layer).convert('RGB').filter(ImageFilter.GaussianBlur(blur))


def paved_armory():
    """CAARMR sprite with the yard ground smoothed to flat grey, so the generator has no pixel pattern to copy."""
    im = np.asarray(Image.open(IN19 + '/CAARMRICON_sprite.png').convert('RGB')).astype(np.float32)
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    L = im.mean(2)
    sat = (im.max(2) - im.min(2)) / np.maximum(im.max(2), 1)
    bg = np.abs(im - im[2, 2]).sum(2) < 6
    build = (b > r + 5) & (L > 36)
    bm = Image.fromarray((build * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(17)).filter(ImageFilter.MinFilter(13))
    build = np.asarray(bm) > 127
    ground = (~bg) & (~build) & ((L < 88) | ((r > g) & (g >= b) & (sat > 0.2) & (L < 120)))
    wgt = ground.astype(np.float32)
    wb = np.asarray(Image.fromarray((wgt * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(16)), np.float32) / 255
    fill = np.zeros_like(im)
    for c in range(3):
        ch = Image.fromarray(np.clip(im[..., c] * wgt, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(16))
        fill[..., c] = np.asarray(ch, np.float32) / np.maximum(wb, 1e-3)
    fill = 0.3 * fill + 0.7 * np.array([112, 110, 104], np.float32)
    out = im.copy()
    out[ground] = fill[ground]
    out = np.clip(out, 0, 255).astype(np.uint8)
    os.makedirs(IN, exist_ok=True)
    Image.fromarray(out).save(IN + '/CAARMRICON_sprite_paved.png')
    layout(sprite_rgba(IN + '/CAARMRICON_sprite_paved.png'), BG + '/bg_forgotten_ground.png').save(
        IN + '/CAARMRICON_layout_paved.png')
    print('paved armory: %.1f%% of the sprite smoothed' % (100 * ground.mean()))


# ------------------------------------------------------------------------------------------------------------------ jobs
SUBJECT_RE = re.compile(r'Subject: .*?(?= Nothing else in the picture:)', re.S)

SUBJECT = {
    'CAARMRICON': (
        'Subject: the Civilian Armory, a neutral military compound: a square yard inside a chain-link fence on posts. '
        'THE YARD FLOOR IS PAVEMENT: poured concrete paving, medium warm-grey concrete slabs laid in a large regular grid '
        'whose straight expansion joints run parallel to the fence lines, with light oil stains and faint tyre scuffs, '
        'rendered as one continuous smooth concrete surface in the same rendered style as the buildings. In Image 2 the '
        'yard has been smoothed to plain grey on purpose: read it as concrete pavement. The yard floor is NOT square '
        'pixel blocks, NOT a mosaic, NOT gravel, NOT dirt or earth, and has no brown patches; copy no pixel pattern from '
        'Image 2. On the pavement: three slate-grey concrete bunkers with sloped sides and dark slot windows and door '
        'openings (a long one on the right, two smaller ones at the back and left), their flat roofs plain concrete with '
        'no markings; a small guard hut at the front corner with a striped yellow-and-black barrier arm; a tall flagpole '
        'with a pale plain flag in the middle of the yard; two rows of pale weathered grey steel tank traps (crossed '
        'girders) between the bunkers, as in Image 2. Slightly warm neutral concrete throughout. No national markings, '
        'no lettering, no roof crosses.'),
    'MECHBAYICON': (
        'Subject: the Tech Mech Bay, a neutral roadside vehicle repair garage that belongs to a gas station: a low '
        'single-storey industrial shed with an L-shaped plan and a broad, gently pitched roof of weathered sand-and-rust '
        'metal sheeting, a row of blue-glazed windows and one open dark service bay in the front wall, a few pipes and '
        'small crates on the ground in front. THE ROUND OBJECT on the front of the roof, directly above the open service '
        'bay (dark ring with a white centre in Image 2), IS A GAS STATION SIGN: an upright, flat, round sign disc standing '
        'on its edge at the front edge of the roof on a short stub mount, its flat face turned toward the viewer and '
        'leaning back only slightly; a thick dark charcoal rim around a plain white face; about one sixth as wide as the '
        'whole building; its lower edge sits on the roof edge right over the service bay door, and it stands up above the '
        'roof line. It is the same kind of sign as the game\'s own gas station sign in Image 4 (a round disc sign with a '
        'heavy dark rim), but mounted directly on the garage roof with no tall pole, and with a white face. The sign face '
        'is blank: no letters, no logo, no numbers. It is NOT a roof vent, NOT a fan or turbine, NOT a ventilator ring, '
        'NOT a dome, NOT a hatch: nothing round lies flat in the roof.'),
    'CAHOSPICON': (
        'Subject: the Tech Hospital, a large neutral civilian hospital: a stepped block of pale lilac-grey concrete '
        'wings with flat roofs and dark horizontal window bands, laid out as a cross; small rooftop plant boxes and one '
        'short vent stack; a narrow sunken courtyard in the lower front wing. The highest wing carries a cross-shaped '
        'roof with a round helipad, drawn exactly as in Image 2: the pad is a clean, solid white painted disc lying flat '
        'on the roof, seen in the isometric view as a flat ellipse about 2.4 times as wide as it is tall; no roof joints, '
        'tile lines or grid lines cross the pad, and the paint is clean, not speckled. On the pad, the mark is a yellow X '
        'painted flat: two straight arms of equal length crossing at their middles, each arm parallel to one of the two '
        'roof edges (both arms slope like the roof edges, one unit down for two across, one falling to the right and one '
        'to the left). The X is small and slim: its full width is about 45 percent of the pad\'s width and its full '
        'height half of the pad\'s height, so a broad white margin surrounds it on every side and no arm comes near the '
        'rim; each arm is slim, its thickness measured across the picture about one eighth of the pad\'s width; the X '
        'sits on the pad\'s centre, very slightly below it. Colour: flat bright safety-yellow paint, the same pure yellow '
        'as in Image 2, the only strong colour in the icon. The X has no outline, no shadow, no stencil gaps, no seams. '
        'No red cross, no lettering, no signs.'),
    'CAARAYICON': (
        'Subject: the Civilian Array, a neutral satellite and sensor station on a grey concrete slab: a tall lattice '
        'antenna mast with crossed antenna arms at its top; an olive-khaki equipment box with a pale sloped front panel '
        'in the middle; a low grey control building at the front; yellow-and-black hazard rails along the left front; '
        'pipes and small dark cabinets. It has FOUR round satellite dishes, each a smooth concave bowl with feed struts, '
        'as in Image 2: (1) a medium white dish high up just left of the top of the mast, its bowl turned up and to the '
        'upper left, with a thin feed rod sticking out to the upper left; (2) the large white dish mounted on the front '
        'of the mast at mid height, above the olive box, its bowl facing the viewer and a little to the left, with '
        'crossed feed struts in front of it; (3) a white dish of about the same size on a short post at the left end of '
        'the slab, behind the hazard rails, tilted back so its bowl faces the sky and the front-left, with crossed feed '
        'struts; (4) at the front right of the slab, low down, to the right of the control building (the bottom centre-'
        'right of Image 2): a large grey satellite dish, the widest of the four (about a quarter of the station\'s '
        'width), standing on a short pedestal close to the ground, its bowl tilted back toward the sky and turned toward '
        'the viewer and the right, so it is seen as a tilted ellipse; dark feed struts converge from its rim to a small '
        'feed horn in front of its centre, and a thin upright support pole stands at its left. Dish 4 is a dish: NOT a '
        'fan, NOT a propeller, NOT a turbine, NOT a machine, NOT an angular housing, NOT a cable junction.'),
}

EXTRA_INPUTS = {
    'CAARMRICON': ([IN + '/CAARMRICON_layout_paved.png', IN + '/CAARMRICON_sprite_paved.png'], None),
    'MECHBAYICON': (None, [IN19 + '/CITY21ICON_sprite.png']),
}
IMAGE4 = {
    'MECHBAYICON': (' Image 4 is the game\'s own Gas Station Sign at four times its size on grey: '
                    'it shows what kind of object the round thing on the roof is; do not add this pole sign to the '
                    'picture.'),
}


def next_attempt(stem):
    d = RAW + '/' + stem
    n = 1
    while os.path.exists('%s/attempt%d.png' % (d, n)) or os.path.exists('%s/attempt%d_orig.jpg' % (d, n)):
        n += 1
    return n


def correction_jobs():
    j19 = jobs19()
    out = []
    order = 0
    for stem in ('CAARMRICON', 'MECHBAYICON', 'CAHOSPICON', 'CAARAYICON'):
        j = json.loads(json.dumps(j19[stem]))
        p = j['prompt']
        assert SUBJECT_RE.search(p), stem
        p = SUBJECT_RE.sub(lambda m: SUBJECT[stem], p, count=1)
        repl, extra = EXTRA_INPUTS.get(stem, (None, None))
        if repl:
            j['inputs'][0:2] = repl
        if extra:
            j['inputs'] += extra
            k = p.find(' Camera:')
            p = p[:k] + IMAGE4[stem] + p[k:]
        if stem == 'MECHBAYICON':
            assert 'no text, no numbers, no signs, no logos.' in p
            p = p.replace('no text, no numbers, no signs, no logos.',
                          'no text, no numbers, no other signs, no logos.')
        if stem == 'CAARMRICON':
            p = p.replace('Image 2 is the same in-game sprite at four times its size with hard pixels',
                          'Image 2 is the same in-game sprite at four times its size with hard pixels, its yard ground '
                          'smoothed to plain grey')
        order += 1
        n = next_attempt(stem)
        j.update(id='r2210_' + stem, order=order, batch='corrections', prompt=p,
                 inputs_exist=all(os.path.exists(x) for x in j['inputs']),
                 output='%s/%s/attempt%d.png' % (RAW, stem, n))
        out.append(j)
    return out


def plate_jobs():
    out = []
    for i, (key, (stem, name, short, theme)) in enumerate(PLATES.items()):
        prompt = (
            'Create ONE image, 4:3 landscape: an EMPTY studio backdrop plate for Tiberian Sun selection icons (sidebar '
            'cameos) of civilian buildings. Images 1, 2 and 3 are the three existing backdrop plates of the set (the GDI '
            'plate, the Nod plate and the neutral plate). Make a fourth plate in exactly their manner: the same straight-on '
            'camera and the same composition and proportions: a studio bay seen head-on, a back wall filling the upper '
            'half with large panels and vertical seams and a soft glow, the floor line horizontal and a little above the '
            'middle of the frame (about 53 percent from the top), a floor plane receding to it filling the lower part, '
            'dim low-key lighting with a soft vignette, quiet enough that a building placed in the middle stands out. '
            'The plate is empty: no building, no object, no furniture, no people, no vehicles, no street, no lamp posts, '
            'no text, no logos, no frame. Theme of this plate: ' + theme + '. Keep it about as dark and as calm as Images '
            '1 to 3 and clearly different from all three: no green Tiberium glow or crystals, no red glow, no blue-and-'
            'gold GDI look, no yellow floor lines. Render as late-1990s pre-rendered 3D CG like the existing plates, '
            'softly lit, with fine surface texture, slightly soft focus, no ink lines.')
        out.append({
            'id': 'r2210_' + stem, 'order': 10 + i, 'batch': 'civilian-backdrop-study', 'kind': 'plate',
            'new_cameo': False, 'plate': key, 'plate_name': name, 'theme': short, 'aspect': '4:3',
            'inputs': [BG + '/bg_gdi_ground.png', BG + '/bg_nod_ground.png', BG + '/bg_forgotten_ground.png'],
            'inputs_exist': True, 'prompt': prompt,
            'output': '%s/%s/attempt%d.png' % (RAW, stem, next_attempt(stem)),
            'install': 'none (study only; the owner chooses a plate first)'})
    return out


def write_jobs(jobs):
    json.dump(jobs, open(JOBS, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    print('wrote', JOBS, len(jobs), 'jobs')


# -------------------------------------------------------------------------------------------------------------- plates
def cut_plates():
    for key, (stem, name, _, _) in PLATES.items():
        src = RAW + '/' + stem + '/attempt1.png'
        if not os.path.exists(src):
            print('missing', src)
            continue
        im = Image.open(src).convert('RGB')
        W, H = im.size
        if abs(W / H - 4 / 3) > 0.01:
            h = int(W * 3 / 4)
            if h <= H:
                im = im.crop((0, (H - h) // 2, W, (H - h) // 2 + h))
            else:
                w = int(H * 4 / 3)
                im = im.crop(((W - w) // 2, 0, (W - w) // 2 + w, H))
        im.resize((512, 384), Image.LANCZOS).save(IN + '/' + name + '.png')
        print('plate', name)


BACKDROP_TEXT = {
    'A': 'the civilian studio backdrop (a warm light-grey concrete wall with a soft amber glow along its top and a pale '
         'grey concrete paving floor)',
    'B': 'the civilian studio backdrop (a muted brown-red brick wall between concrete pilasters with a cool blue-violet '
         'glow from above and a dark grey stone paving floor)',
    'C': 'the civilian studio backdrop (a pale cream-grey tiled wall in cool overcast light and a dark weathered '
         'asphalt floor)',
}
FORGOTTEN_TEXT = ('the dark neutral studio backdrop used for neutral, civilian and shared subjects (a dark wall with a '
                  'soft green glow and a dark floor)')


def study_jobs():
    j19 = jobs19()
    jobs = json.load(open(JOBS, encoding='utf-8'))
    jobs = [j for j in jobs if j.get('batch') != 'civilian-backdrop-garrison']
    order = 20
    for stem in GARRISON:
        rgba = sprite_rgba(IN19 + '/' + stem + '_sprite.png')
        base = j19[stem]
        n = next_attempt(stem)
        for key in ('F', 'A', 'B', 'C'):
            j = json.loads(json.dumps(base))
            if key == 'F':
                plate_png = BG + '/bg_forgotten_ground.png'
            else:
                plate_png = IN + '/' + PLATES[key][1] + '.png'
                lay = IN + '/%s_layout_%s.png' % (stem, PLATES[key][1])
                layout(rgba, plate_png).save(lay)
                j['inputs'] = [lay, j['inputs'][1], plate_png]
                assert FORGOTTEN_TEXT in j['prompt'], stem
                j['prompt'] = j['prompt'].replace(FORGOTTEN_TEXT, BACKDROP_TEXT[key])
            j.update(id='r2210_study_%s_%s' % (stem, key), order=order, batch='civilian-backdrop-garrison',
                     plate=key, inputs_exist=all(os.path.exists(x) for x in j['inputs']),
                     output='%s/%s/attempt%d.png' % (RAW, stem, n), install='none (study only)')
            j.pop('art_change', None)
            jobs.append(j)
            order += 1
            n += 1
    write_jobs(jobs)


# --------------------------------------------------------------------------------------------------------------- sheet
def font(sz):
    for f in ('C:/Windows/Fonts/segoeui.ttf', 'C:/Windows/Fonts/arial.ttf'):
        if os.path.exists(f):
            return ImageFont.truetype(f, sz)
    return ImageFont.load_default()


def sheet():
    jobs = [j for j in json.load(open(JOBS, encoding='utf-8')) if j.get('batch') == 'civilian-backdrop-garrison']
    cols = [('F', 'Forgotten plate (today)', BG + '/bg_forgotten_ground.png')] + \
           [(k, 'Candidate %s: %s' % (k, PLATES[k][2]), IN + '/' + PLATES[k][1] + '.png') for k in PLATES]
    cw, ch, pad, top, left = 512, 384, 16, 96, 170
    W = left + len(cols) * (cw + pad) + pad
    H = top + 3 * (ch + pad) + 60
    out = Image.new('RGB', (W, H), (28, 28, 30))
    d = ImageDraw.Draw(out)
    d.text((pad, 14), 'Civilian backdrop study (icons2-2210, step 2): which plate for the civilian batch? '
                      'Generated, not graded; not installed.', fill=(230, 230, 230), font=font(26))
    rows = [('plate', None), ('CITY10ICON', 'Urban Storefront\n(low shop,\ngarrison 5)'),
            ('CITY16ICON', 'Highrise Hotel\n(tall block,\ngarrison 10)')]
    for c, (key, label, plate) in enumerate(cols):
        x = left + pad + c * (cw + pad)
        d.text((x, top - 34), label, fill=(240, 220, 160), font=font(24))
        for r, (stem, rlabel) in enumerate(rows):
            y = top + r * (ch + pad)
            if stem == 'plate':
                src = plate
            else:
                jj = [j for j in jobs if j['subjects'][0]['cam'] == stem and j['plate'] == key]
                src = jj[0]['output'] if jj else None
            if src and os.path.exists(src):
                im = Image.open(src).convert('RGB')
                im.thumbnail((cw, ch), Image.LANCZOS)
                out.paste(im, (x + (cw - im.width) // 2, y + (ch - im.height) // 2))
            else:
                d.rectangle((x, y, x + cw, y + ch), outline=(120, 60, 60), width=2)
                d.text((x + 20, y + ch // 2), 'not generated', fill=(220, 120, 120), font=font(24))
            if c == 0:
                d.multiline_text((pad, y + 20), rlabel or 'empty plate\n(512x384 input)', fill=(220, 220, 220),
                                 font=font(22))
    d.text((pad, H - 44), 'Each building is the same job and sprite on every plate; only the plate (Image 3 and the '
                          'layout guide) changes. Raw images: dist/_build/wave-2100/icons-2119/raw/<STEM>/attempt<n>.png '
                          '(see _jobs/run2210.json).', fill=(180, 180, 180), font=font(18))
    os.makedirs(SHOTS, exist_ok=True)
    out.save(SHOTS + '/civilian_backdrop_study.png')
    print('wrote', SHOTS + '/civilian_backdrop_study.png', out.size)


# ------------------------------------------------------------------------------------------------ icons5-2234 (civilian)
PLATE_BC = 'bg_civilian_bc'
BC_TEXT = ('the civilian studio backdrop (a pale grey-cream panelled wall with thin vertical seams in cool neutral '
           'overcast light fading downward, above a dark grey stone paving floor of square flags in a regular grid)')
JOBS2234 = STUDY + '/_jobs/run2234.json'
CHUNKS2234 = STUDY + '/_jobs/run2234_chunks.json'
STEP3 = STUDY + '/_jobs/run2210_step3.json'
# similar buildings together, at most eight per chunk (56 stems: 7 x 8)
CIV_CHUNKS = [
    ('civilian-1', 'city towers and blocks', ['CITY01ICON', 'CITY02ICON', 'CITY03ICON', 'CITY04ICON', 'CITY05ICON',
                                              'CITY06ICON', 'CITY12ICON', 'CITY16ICON']),
    ('civilian-2', 'city offices, housing, civic and commercial', ['CITY07ICON', 'CITY14ICON', 'CITY15ICON',
                                                                   'CITY17ICON', 'CITY18ICON', 'CITY22ICON',
                                                                   'ABAN04ICON', 'CA0002ICON']),
    ('civilian-3', 'low shops, gas station, small street items', ['CITY08ICON', 'CITY10ICON', 'CITY11ICON', 'CITY13ICON',
                                                                  'ABAN14ICON', 'CITY20ICON', 'CITY21ICON',
                                                                  'CA0016ICON']),
    ('civilian-4', 'warehouses, factories and utilities', ['CITY09ICON', 'ABAN03ICON', 'ABAN08ICON', 'ABAN01ICON',
                                                           'CA0007ICON', 'CA0011ICON', 'CA0013ICON', 'CA0017ICON']),
    ('civilian-5', 'houses, lodges and inns', ['ABAN02ICON', 'ABAN05ICON', 'ABAN06ICON', 'ABAN09ICON', 'ABAN10ICON',
                                               'ABAN11ICON', 'ABAN12ICON', 'ABAN13ICON']),
    ('civilian-6', 'wasteland dwellings and stops', ['ABAN15ICON', 'CA0001ICON', 'CA0003ICON', 'CA0004ICON',
                                                     'CA0005ICON', 'CA0006ICON', 'CA0009ICON', 'CA0010ICON']),
    ('civilian-7', 'pyramids, solar, tower and greenhouse', ['CTVEGAICON', 'CAPYR01ICON', 'CAPYR02ICON', 'CAPYR03ICON',
                                                             'SOLARICON', 'CA0012ICON', 'CA0014ICON', 'CA0015ICON']),
]


def first_view(rgba):
    """two-view sprites (temperate left, snow right, joined by icons2119_refs.hstack: 6 px gap plus the 2 px crop pad of each view = 10 empty columns):
    keep the left view, as icons2119_refs does (its layout uses the temperate view). A sprite is taken as two-view only
    when one empty column run of exactly 10 splits it into two parts of similar width (ratio >= 0.7)."""
    cols = (rgba[..., 3] > 0).any(0)
    xs = np.nonzero(cols)[0]
    x0, x1 = xs.min(), xs.max()
    runs, x = [], x0
    while x <= x1:
        if not cols[x]:
            y = x
            while not cols[y]:
                y += 1
            runs.append((x, y - x))
            x = y
        else:
            x += 1
    for st, ln in runs:
        wl, wr = st - x0, x1 + 1 - (st + ln)
        if ln == 10 and min(wl, wr) >= 0.7 * max(wl, wr):
            out = rgba.copy()
            out[:, st:, 3] = 0
            return out
    return rgba


def civ2234(check=False):
    import hashlib
    inv = json.load(open(MOD + '/docs/_triage/icons-2119-inventory.json', encoding='utf-8'))['icons']
    stems = [e['stem'] for e in inv if e['batch'] == 'civilian']
    chunk_stems = [s for _, _, c in CIV_CHUNKS for s in c]
    assert sorted(chunk_stems) == sorted(stems) and len(set(chunk_stems)) == 56, 'chunk plan != inventory civilian batch'
    assert all(len(c) <= 8 for _, _, c in CIV_CHUNKS)
    j19 = jobs19()
    plate_png = IN + '/' + PLATE_BC + '.png'
    if check:  # the same function on the Forgotten plate must reproduce the run2119 guides
        worst = 0
        for stem in stems:
            a = np.asarray(layout(first_view(sprite_rgba(IN19 + '/%s_sprite.png' % stem)), BG + '/bg_forgotten_ground.png'), float)
            b = np.asarray(Image.open(IN19 + '/%s_layout.png' % stem).convert('RGB'), float)
            d = np.abs(a - b).mean() if a.shape == b.shape else 999
            worst = max(worst, d)
            if d > 1.0:
                print('layout differs', stem, round(d, 2))
        print('layout check: worst mean abs diff', round(worst, 2))
        return
    style = style_paragraph()
    jobs, order, missing = [], 0, []
    step3 = {j['subjects'][0]['cam']: j for j in json.load(open(STEP3, encoding='utf-8'))}
    for name, stems_ in [('infantry-1', ['CIV1ICON', 'CIV2ICON', 'CIV3ICON', 'DOGGIEICON', 'OXANNAICON', 'TRATOSICON'])]:
        for st in stems_:
            j = json.loads(json.dumps(step3[st]))
            assert j['chunk'] == name and j['prompt'].endswith(style)
            order += 1
            j.update(id='r2234_' + st, order=order, chunk=name, plate='as in run2210_step3.json')
            jobs.append(j)
    for name, _, cs in CIV_CHUNKS:
        for stem in cs:
            j = json.loads(json.dumps(j19[stem]))
            lay = IN + '/%s_layout_%s.png' % (stem, PLATE_BC)
            layout(first_view(sprite_rgba(IN19 + '/%s_sprite.png' % stem)), plate_png).save(lay)
            assert FORGOTTEN_TEXT in j['prompt'] and j['prompt'].endswith(style), stem
            assert j['inputs'][2].endswith('/bg_forgotten_ground.png')
            j['prompt'] = j['prompt'].replace(FORGOTTEN_TEXT, BC_TEXT)
            assert 'forgotten' not in j['prompt'].lower().replace('forgotten mutants', ''), stem
            j['inputs'] = [lay, j['inputs'][1], plate_png]
            order += 1
            n = next_attempt(stem)
            j.update(id='r2234_' + stem, order=order, batch='civilian', chunk=name, faction='civilian',
                     backdrop=PLATE_BC, plate=PLATE_BC, inputs_exist=all(os.path.exists(x) for x in j['inputs']),
                     output='%s/%s/attempt%d.png' % (RAW, stem, n))
            jobs.append(j)
    for j in jobs:
        j['prompt_sha256'] = hashlib.sha256(j['prompt'].encode('utf-8')).hexdigest()
        j['inputs_exist'] = all(os.path.exists(x) for x in j['inputs'])
        if not j['inputs_exist']:
            missing.append(j['id'])
    if os.path.exists(JOBS2234) and '--force' not in sys.argv:
        sys.exit(JOBS2234 + ' exists (attempt numbers are fixed once sent); pass --force to rebuild')
    json.dump(jobs, open(JOBS2234, 'w', encoding='utf-8'), indent=1)
    chunks = [{'chunk': 'infantry-1', 'batch': 'infantry', 'stems': [j['subjects'][0]['cam'] for j in jobs
                                                                       if j['chunk'] == 'infantry-1']}]
    chunks += [{'chunk': n, 'batch': 'civilian', 'stems': c} for n, _, c in CIV_CHUNKS]
    json.dump(chunks, open(CHUNKS2234, 'w', encoding='utf-8'), indent=1)
    print('wrote', JOBS2234, len(jobs), 'jobs; missing inputs', missing)
    print('wrote', CHUNKS2234, len(chunks), 'chunks')


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'inputs':
        paved_armory()
    elif cmd == 'jobs':
        if os.path.exists(JOBS) and '--force' not in sys.argv:
            sys.exit('run2210.json exists (attempt numbers are fixed once sent); pass --force to rebuild')
        write_jobs(correction_jobs() + plate_jobs())
    elif cmd == 'plates':
        cut_plates()
    elif cmd == 'study':
        study_jobs()
    elif cmd == 'sheet':
        sheet()
    elif cmd == 'civ2234':
        civ2234(check='--check' in sys.argv)
    else:
        print(__doc__)
