"""icons3_2232_finish -- the finisher of lane icons3-2232 (wave 2200): the checker's staging corrections, the one further
attempt of the two reworks the checker failed (UFOICON, CKODIAKICON), their staging into Cameos-held/, and the owner's sheet.

The checker's report is docs/_triage/icons3-2232-check.md. This tool grades nothing.

    py -I icons3_2232_finish.py fix_ntpyra   Cameos-held/NTPYRAICON.PNG from attempt 2 (checker pass); attempt 1 to superseded/
    py -I icons3_2232_finish.py rename_ref   refs/kodiak_cutscene_INTRO_128s_landed_intact.png -> intro_128s_soldiers_not_kodiak.png
    py -I icons3_2232_finish.py inputs       the smoothed copy of the owner's Scrin ship picture (UFO Image 5)
    py -I icons3_2232_finish.py jobs         _jobs/run2232_finish.json and raw/<STEM>/attempt4_prompt.txt (the checker's changes)
    py -I icons3_2232_finish.py stage STEM   stage the newest attempt of STEM into Cameos-held/ (128x96), entry, art line
    py -I icons3_2232_finish.py sheet        docs/_triage/shots-fixes-2200/icons3-2232/verdicts_sheet.png
"""
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2210_prep as P  # noqa: E402
import icons3_2232_rework as W  # noqa: E402
import icons2119_contact_sheet as c19  # noqa: E402

DEV = 'F:/SUN-DEV'
T = DEV + '/modernization/docs/_triage'
STAGE = DEV + '/dist/_build/wave-2100/icons-2119'
HELD = STAGE + '/Cameos-held'
SUP = HELD + '/superseded'
RAW = STAGE + '/raw'
OUT = T + '/shots-fixes-2200/icons3-2232'
REFS = W.REFS
JOBS4 = P.STUDY + '/_jobs/run2232_finish.json'
SCALE = 2                                         # 128x96, the install size the staging agent chose (checker confirmed)
SCRATCH = os.environ.get('ICONS3_SCRATCH') or (OUT + '/_stage_tmp')


# ------------------------------------------------------------------------------------------------ staging helpers
def scaled(stem, n, note):
    """install_hd_cameo.py --scale 2 into a scratch folder; returns (png path in scratch, manifest entry)."""
    shutil.rmtree(SCRATCH, ignore_errors=True)
    os.makedirs(SCRATCH)
    src = '%s/%s/attempt%d.png' % (RAW, stem, n)
    subprocess.run([sys.executable, '-I', HERE + '/install_hd_cameo.py', stem, src, '--scale', str(SCALE),
                    '--folder', SCRATCH, '--attempt', str(n), '--note', note], check=True)
    man = json.load(open(SCRATCH + '/manifest.json', encoding='utf-8'))
    return '%s/%s.PNG' % (SCRATCH, stem), man[stem]


def load(p):
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else {}


def save(p, d):
    with open(p, 'w', encoding='utf-8') as f:
        json.dump(dict(sorted(d.items())), f, indent=2)
        f.write('\n')


def stage_held(stem, n, note, sup_note):
    """Stage attempt n of stem as Cameos-held/<stem>.PNG; an earlier held file and its entry move to superseded/."""
    held_m, sup_m = load(HELD + '/manifest-entries.json'), load(SUP + '/manifest-entries.json')
    old = '%s/%s.PNG' % (HELD, stem)
    if os.path.exists(old):
        if os.path.exists('%s/%s.PNG' % (SUP, stem)):
            sys.exit('%s: superseded/ already holds a file of this stem; not overwritten' % stem)
        shutil.move(old, '%s/%s.PNG' % (SUP, stem))
        e = held_m.pop(stem)
        e['note'] = 'attempt %s; superseded: %s; kept for the record; never installed' % (e['attempt'], sup_note)
        sup_m[stem] = e
    png, entry = scaled(stem, n, note)
    shutil.move(png, old)
    held_m[stem] = entry
    save(HELD + '/manifest-entries.json', held_m)
    save(SUP + '/manifest-entries.json', sup_m)
    shutil.rmtree(SCRATCH, ignore_errors=True)
    im = Image.open(old)
    print(stem, 'attempt', n, '->', old, im.size, im.mode)


def fix_ntpyra():
    stage_held('NTPYRAICON', 2,
               'rework: game\'s Nod emblem in place of the triangles; checker pass; owner has not seen it; scaled to 128x96 '
               'from the master with install_hd_cameo.py --scale 2 (wave 2200 icons3-2232); staged, not installed',
               'the picture the owner sent back ("Nod pyramid needs Nod logo"); attempt 2 replaces it')


def rename_ref():
    a = REFS + '/kodiak_cutscene_INTRO_128s_landed_intact.png'
    b = REFS + '/intro_128s_soldiers_not_kodiak.png'
    if os.path.exists(a):
        os.replace(a, b)
    print('renamed ->', b, os.path.exists(b))


# ------------------------------------------------------------------------------------------------ attempt 4
SMOOTH_UFO = W.IN + '/UFOICON_owner_scene_smooth.png'


def inputs():
    im = Image.open(W.OWNER_UFO).convert('RGB')
    w, h = im.size
    s = im.resize((w // 2, h // 2), Image.LANCZOS).filter(ImageFilter.GaussianBlur(1.2)).resize((w, h), Image.LANCZOS)
    s.save(SMOOTH_UFO)
    print(SMOOTH_UFO, s.size)


KODIAK_SENTENCE = ('Every armour surface is clean rendered paint with continuous shading; there are no square pixels, no '
                   'coloured pixel blocks and no mosaic anywhere, on the deck, the grille, the hatch blocks or the debris.')
UFO_LOWRES = ('Image 1 is a small low-resolution game screenshot: use it only for the layout, the shapes and the colours. '
              'Do NOT copy, trace or enlarge its pixels, dither, grain or noise; draw the ship, the trench and the crater '
              'new as a clean high-definition render with smooth continuous surfaces.')
UFO_OBJECTS = ('The two small dark objects lying on the ground just right of the raised prow, and the crates and girders '
               'further right, belong to the mission and must NOT appear.')
UFO_FRAMING = ('The trench and crater are a patch of dark earth lying flat on the studio floor in the floor\'s own '
               'perspective; the earth stays below the line where the floor meets the wall; the wall is clear; the ship '
               'with its spine fills nearly the whole width.')
UFO_IMAGE5 = (' Image 5 is the same game picture as Image 1, smoothed on purpose: it shows the same layout without the '
              'screenshot\'s hard pixel texture; like Image 1 it is only for the layout, the shapes and the colours.')


def prompt_kodiak4():
    p = W.prompt_kodiak_owner()
    old3 = ('Image 3 is the game\'s own sprite of the main hull section at four times its size with hard pixels: use it '
            'only to see the main hull\'s panels, its grille and its hatch blocks more clearly; its blocky pixels, its '
            'straight cut edges and its grey background are not the design. Image 4 is a still from the game\'s intro '
            'movie')
    assert old3 in p
    # the hard-pixel sprite is not uploaded any more (the checker: it is where the squares came from); Image 4 -> Image 3
    p = p.replace(old3, 'Image 3 is a still from the game\'s intro movie')
    tail = ' No straight cut edges, no loose coloured specks or pixel squares.'
    assert tail in p
    return p.replace(tail, tail + ' ' + KODIAK_SENTENCE)


def prompt_ufo4():
    p = W.prompt_ufo_owner()
    a = 'their shapes, parts, colours and how they lie, and the camera. '
    assert a in p
    p = p.replace(a, a + UFO_LOWRES + ' ')
    b = 'no blue Tiberium crystals, no rock cliffs. '
    assert b in p
    p = p.replace(b, b + UFO_OBJECTS + ' ')
    c = 'the dark churned earth of trench and crater ends in a ragged edge on the studio floor inside the frame. '
    assert c in p
    p = p.replace(c, c + UFO_FRAMING + ' ')
    d = 'Use Image 4 only for the material, its gloss and the kind of light; the icon shows the ship from outside.'
    assert d in p
    return p.replace(d, d + UFO_IMAGE5)


def jobs():
    base = {j['id']: j for j in json.load(open(W.JOBS_OWNER, encoding='utf-8'))}
    spec = [
        ('UFOICON', prompt_ufo4(), [W.OWNER_UFO, P.BG + '/bg_forgotten_ground.png', W.IN + '/UFOICON_sprite_tone.png',
                                    W.IN + '/UFOICON_scene.png', SMOOTH_UFO],
         'checker (icons3-2232-check.md): no screenshot noise, the two objects right of the prow named and excluded, '
         'framing on the studio floor; smoothed owner picture as Image 5'),
        ('CKODIAKICON', prompt_kodiak4(), [W.OWNER_KODIAK, P.BG + '/bg_forgotten_ground.png',
                                           REFS + '/kodiak_cutscene_INTRO_131s_liftoff_intact.png'],
         'checker (icons3-2232-check.md): hard-pixel sprite not uploaded; clean-paint sentence added'),
    ]
    out = []
    for order, (stem, p, ins, why) in enumerate(spec, 1):
        j = json.loads(json.dumps(base['r2232o_' + stem]))
        n = 4
        d = '%s/%s' % (RAW, stem)
        assert all(os.path.exists(x) for x in ins), ins
        assert not os.path.exists('%s/attempt%d.png' % (d, n))
        j.update(id='r2232f_' + stem, order=order, prompt=p, inputs=ins, inputs_exist=True,
                 output='%s/attempt%d.png' % (d, n), change=why, owner_picture_first=True, supersedes=j['id'],
                 rework_of=sorted(f for f in os.listdir(d) if re.fullmatch(r'attempt\d+\.png', f)),
                 prompt_sha256=hashlib.sha256(p.encode('utf-8')).hexdigest())
        with open('%s/attempt%d_prompt.txt' % (d, n), 'w', encoding='utf-8') as f:
            f.write(p + '\n\n# attempt 4 (finisher, 2026-12-11): the checker\'s changes to attempt 3; the owner\'s picture is Image 1'
                    '\n# inputs, in upload order:\n' + '\n'.join('# Image %d: %s' % (i + 1, x) for i, x in enumerate(ins)) + '\n')
        out.append(j)
    json.dump(out, open(JOBS4, 'w', encoding='utf-8'), indent=1, ensure_ascii=True)
    for j in out:
        print(j['id'], j['output'], 'sha', j['prompt_sha256'][:16], 'len', len(j['prompt']), 'inputs', len(j['inputs']))


def stage(stem):
    n = max(int(m.group(1)) for f in os.listdir('%s/%s' % (RAW, stem)) for m in [re.fullmatch(r'attempt(\d+)\.png', f)] if m)
    words = {'UFOICON': 'Scrin ship', 'CKODIAKICON': 'Kodiak crash'}[stem]
    stage_held(stem, n,
               'rework: %s with the owner\'s scene picture as the first reference; made after the check, not checked; owner '
               'has not seen it; scaled to 128x96 from the master with install_hd_cameo.py --scale 2 (wave 2200 icons3-2232); '
               'staged, not installed' % words,
               'the picture the owner did not accept ("need greater context (scene reference)")')


# ------------------------------------------------------------------------------------------------ the sheet's content
INP19 = P.IN19
APPROVED22 = ['CAARMRICON', 'MECHBAYICON', 'GACNSTICON', 'GAOLDCC1ICON', 'GAOLDCC2ICON', 'GAOLDCC4ICON', 'GAOLDCC5ICON',
              'GAOLDCC6ICON', 'GAKODKICON', 'NAMNTKICON', 'DEFDICON', 'OBL2ICON', 'COREICON', 'OBL1ICON', 'GADROPICON',
              'CARICON', 'BUSICON', 'WINIICON', 'PICKICON', 'HORVICON', 'MONOENGICON', 'MONOCARICON']
EARLIER = ['CTDAMICON', 'CA0008ICON', 'GAOLDCC3ICON']
UNGRADED_OK = ['FLOATERICON', 'VISLRGICON', 'TRUCKAICON']
HELD_ICONS = ['CARGOCARICON', 'TRUCKBICON', 'GAICBMICON']
REWORK = ['NTPYRAICON', 'CAHOSPICON', 'UFOICON', 'CKODIAKICON']
REJECTED = ['VISSMLICON', 'ICBMICON', 'FTNKICON', 'DEFENDERICON', 'JEEPICON']
EXTRA_NAMES = {'CTDAMICON': 'Dam', 'CA0008ICON': 'Mutant Hovel', 'GAOLDCC3ICON': 'Abandoned War Factory'}
CHECK = {   # the checker's verdicts, icons3-2232-check.md, in short
    'CAHOSPICON': ('pass', 4, 'CHECKER: PASS (attempt 4)',
                   'Only the X changed: 15,468 pixels inside the X\'s box, every other pixel byte-identical. The paint keeps '
                   'its light and dark (value unchanged), its hue turned from yellow to red; shape, place, size and edge are '
                   'those of attempt 3. The checker\'s remark, not a fault: the red is pure red at its brightest, so the '
                   'anti-aliased edge shows as a thin pink rim on the white pad.'),
    'NTPYRAICON': ('pass', 2, 'CHECKER: PASS (attempt 2)',
                   'Both red triangles became the game\'s Nod emblem (the hexagon frame with the scorpion tail), the game\'s '
                   'way round, inlaid in each face\'s perspective and light (the one on the shaded face darker), centred '
                   'where the triangles were, on the upper tier. Nothing else changed: the difference lies only inside the '
                   'two emblems.'),
    'CKODIAKICON': ('unchecked', 4, 'MADE AFTER THE CHECK, NOT CHECKED (attempt 4)',
                    'Attempt 3 (made with the owner\'s picture) FAILED the check: square pixel blocks copied from the '
                    'hard-pixel sprite on the deck, the grille and the hatch blocks. Its pieces, cliff foot, scorched ground '
                    'and smoke agreed with the owner\'s picture. Attempt 4, the last allowed: the owner\'s picture first, the '
                    'hard-pixel sprite not uploaded, a sentence asking for clean paint with no pixel blocks. Nobody has '
                    'checked attempt 4.'),
    'UFOICON': ('unchecked', 4, 'MADE AFTER THE CHECK, NOT CHECKED (attempt 4)',
                'Attempt 3 (made with the owner\'s picture) FAILED the check: the hull showed the screenshot\'s noise, not '
                'dark glossy plating; two mission objects right of the prow were kept; the earth patch climbed the wall '
                'instead of lying on the studio floor. Attempt 4, the last allowed: the owner\'s picture first, those three '
                'corrections written into the prompt, a smoothed copy of the owner\'s picture added. Nobody has checked '
                'attempt 4.'),
}


def hosp_crop():
    box = (1172, 388, 1542, 608)            # the X's box (checker: x 1232-1481, y 433-562) with a margin
    a = Image.open('%s/CAHOSPICON/attempt3.png' % RAW).convert('RGB').crop(box)
    b = Image.open('%s/CAHOSPICON/attempt4.png' % RAW).convert('RGB').crop(box)
    out = Image.new('RGB', (a.width * 2 + 12, a.height), (16, 16, 18))
    out.paste(a, (0, 0))
    out.paste(b, (a.width + 12, 0))
    p = OUT + '/hospital_mark_a3_a4_sheetcrop.png'
    out.save(p)
    return p


def names():
    st = json.load(open(T + '/shots-fixes-2200/icons2-2210/proposal_state.json', encoding='utf-8'))
    n = {e['stem']: e['name'] for e in st}
    n.update(EXTRA_NAMES)
    return n


def newest(stem):
    return max(int(m.group(1)) for f in os.listdir('%s/%s' % (RAW, stem)) for m in [re.fullmatch(r'attempt(\d+)\.png', f)] if m)


def build_spec():
    nm = names()
    cam = load(STAGE + '/Cameos-manifest-entries.json')
    held = load(HELD + '/manifest-entries.json')
    R = lambda s, n: '%s/%s/attempt%d.png' % (RAW, s, n)
    rel = lambda p: p.replace(STAGE, '<STAGE>')
    ref = lambda n: REFS + '/' + n
    rows = [
        dict(stem='CAHOSPICON', old=R('CAHOSPICON', 3), old_n=3, words='"Hospital cross needs to be red lol."  (earlier: '
             '"Keep the X, fix it")',
             refs=[['the X enlarged: attempt 3 (left), attempt 4 (right); the same crop of each', hosp_crop(), 2],
                   ['in-game sprite', INP19 + '/CAHOSPICON_sprite.png', 1],
                   ['made with image tools: a local recolour of attempt 3, no generation', None, 1]]),
        dict(stem='NTPYRAICON', old=R('NTPYRAICON', 1), old_n=1, words='"Nod pyramid needs Nod logo."',
             refs=[['in-game sprite', INP19 + '/NTPYRAICON_sprite.png', 1],
                   ['the game\'s Nod emblem (Shell/NOD.PNG)', W.IN + '/NTPYRAICON_nod_emblem.png', 1]]),
        dict(stem='UFOICON', old=R('UFOICON', 2), old_n=2,
             words='"Scrin ship and Kodiak crash need greater context (scene reference)."  Then, with the in-game picture '
                   'of the crash site below: "Scrin ship comment: [picture] wrong"',
             refs=[['owner\'s picture (Image 1, binding)', W.OWNER_UFO, 1],
                   ['in-game sprite', INP19 + '/UFOICON_sprite.png', 1],
                   ['cutscene GDI_M05 2 s: inside the ship', ref('scrin_cutscene_GDI_M05_02s_inside_crashed_ship_hall.png'), 1],
                   ['cutscene GDI_M05 24 s: hull ribs', ref('scrin_cutscene_GDI_M05_24s_inside_crashed_ship_ribs.png'), 1]]),
        dict(stem='CKODIAKICON', old=R('CKODIAKICON', 2), old_n=2,
             words='"Scrin ship and Kodiak crash need greater context (scene reference)."  Then, with the in-game picture '
                   'of the crash below: "2232 needs this reference for the kodiak"',
             refs=[['owner\'s picture (Image 1, binding)', W.OWNER_KODIAK, 1],
                   ['in-game sprite (not uploaded for attempt 4)', INP19 + '/CKODIAKICON_sprite.png', 1],
                   ['intro movie 131 s: the intact Kodiak', ref('kodiak_cutscene_INTRO_131s_liftoff_intact.png'), 1]]),
    ]
    for r in rows:
        color, n, state, verdict = CHECK[r['stem']]
        assert n == newest(r['stem']) and held[r['stem']]['attempt'] == str(n), r['stem']
        r.update(name=nm[r['stem']], new=R(r['stem'], n), color=color, state=state, verdict=verdict,
                 old_label='the picture the owner saw (attempt %d)' % r['old_n'],
                 new_label='new: attempt %d (staged in Cameos-held/ only)' % n)
    table = []

    def add(stem, state, color, where, src):
        table.append(dict(stem=stem, name=nm[stem], state=state, color=color, file=where, src=src))
    for s in APPROVED22:
        add(s, 'approved as staged', 'approved', '<STAGE>/Cameos/%s.PNG' % s, 'attempt %s' % cam[s]['attempt'])
    for s in EARLIER:
        add(s, 'approved earlier ("Install all three")', 'approved', '<STAGE>/Cameos/%s.PNG' % s, 'attempt %s' % cam[s]['attempt'])
    add('CAARAYICON', 'approved: attempt 1 ("Array 1 is better")', 'approved', '<STAGE>/Cameos/CAARAYICON.PNG',
        'attempt 1; attempt 3 in Cameos-held/superseded/')
    for s in UNGRADED_OK:
        add(s, 'approved from the ungraded', 'approved', '<STAGE>/Cameos/%s.PNG' % s, 'attempt %s' % cam[s]['attempt'])
    why = {'CARGOCARICON': 'held: "Train" = the Cargo Car?', 'TRUCKBICON': 'held: "truck" = this one too?',
           'GAICBMICON': 'held: does the ICBM belong to anyone?'}
    for s in HELD_ICONS:
        add(s, why[s], 'held', '<STAGE>/Cameos-held/%s.PNG' % s, 'attempt %s' % held[s]['attempt'])
    for s in REWORK:
        color, n, state, _ = CHECK[s]
        add(s, 'rework: ' + ('checker pass' if color == 'pass' else 'not checked'), color,
            '<STAGE>/Cameos-held/%s.PNG' % s, 'attempt %d; the owner\'s picture in Cameos-held/superseded/' % n
            if s != 'UFOICON' else 'attempt 4; the owner saw attempt 2 (raw/ only)')
    for s in REJECTED:
        add(s, 'rejected' + (' ("already existed")' if s == 'JEEPICON' else ' ("rest rejected")'), 'rejected',
            'in neither folder', '<STAGE>/raw/%s/ (%s)' % (s, 'attempt 1' if newest(s) == 1 else 'attempts 1-%d' % newest(s)))
    for t in table:
        t['stem'] = t['stem']
    header = [
        'For the owner. The verdicts on this sheet are the checker\'s (docs/_triage/icons3-2232-check.md). A picture made '
        'after the check is marked "not checked": nobody graded it. How the pictures look is the owner\'s call.',
        'Nothing is installed. The approved icons are staged in <STAGE>/Cameos/ (29 files); the reworks and the held icons are '
        'only in <STAGE>/Cameos-held/ until the owner approves them. Every staged file is 128x96 (2 x 64x48), the largest '
        'size the HUD draws a cameo at 3840x2160. <STAGE> = SUN-dev/dist/_build/wave-2100/icons-2119.',
        'Each rework row: the picture the owner saw, the new one, both at the 64x48 HUD size, the in-game sprite and the '
        'references the new picture was made with, the owner\'s words, the state.',
    ]
    array = dict(title='CAARAYICON - Civilian Array - approved: attempt 1, as staged ("Array 1 is better")',
                 master=R('CAARAYICON', 1), staged=STAGE + '/Cameos/CAARAYICON.PNG',
                 text='Left: attempt 1, the first batch\'s picture, the master of the staged file. Right: the staged file '
                      '<STAGE>/Cameos/CAARAYICON.PNG at 128x96, and the same enlarged twice. Attempt 3 (the corrections '
                      'picture) is kept in Cameos-held/superseded/ and is not installed.')
    spec = dict(header=header, reworks=rows, array=array, table=table)
    json.dump(spec, open(OUT + '/sheet_spec.json', 'w', encoding='utf-8'), indent=1)
    return spec


# ------------------------------------------------------------------------------------------------ the sheet
BG, CELL = (24, 24, 26), (36, 36, 40)
COLS = {'pass': (46, 140, 70), 'fail': (180, 50, 45), 'unchecked': (196, 140, 30), 'approved': (60, 110, 170),
        'held': (130, 90, 160), 'rejected': (90, 90, 90), 'rework': (196, 140, 30)}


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


def fit(im, w, h, bg=CELL):
    im = im.convert('RGB')
    k = min(w / im.width, h / im.height)
    r = im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
    out = Image.new('RGB', (w, h), bg)
    out.paste(r, ((w - r.width) // 2, (h - r.height) // 2))
    return out


def sheet():
    S = json.load(open(OUT + '/sheet_spec.json', encoding='utf-8'))
    f_t, f_h, f_b, f_s = c19.font(30, True), c19.font(22, True), c19.font(18, True), c19.font(16)
    PAD = 14
    PW, PH = 440, 330           # the owner's picture and the new one
    SW, SH = 300, 225           # sprite and references
    W_ = 2100
    blocks = []                 # (height, painter)

    def header(d, y):
        d.text((PAD, y), 'icons3-2232 - the owner\'s verdicts carried out - selection icons', font=f_t, fill=(240, 240, 240))
        y += 44
        for ln in S['header']:
            y = text_block(d, (PAD, y), ln, f_s, (205, 205, 205), W_ - 2 * PAD, 22)
        return y

    # measure the header
    tmp = Image.new('RGB', (W_, 2000))
    hh = header(ImageDraw.Draw(tmp), 12) + 12
    rows = S['reworks']
    ROWH = 70 + 2 * (SH + 52) + 20
    vw_ = W_ - PAD - 14 - (PAD + 12 + 2 * PW + 40 + 2 * (SW + 12) + 14)
    dt = ImageDraw.Draw(tmp)
    for r in rows:
        need = 70 + 24 * len(wrap(dt, r['words'], f_b, vw_)) + 10 + 24 * len(wrap(dt, r['state'], f_b, vw_ - 6)) + 18 + 22 * len(wrap(dt, r['verdict'], f_s, vw_ - 6)) + 30
        r['_h'] = max(ROWH, need)
    arr_h = 60 + PH + 40
    table = S['table']
    TL = 26
    tab_h = 60 + TL * (len(table) + 1) + 30
    H = hh + sum(r['_h'] for r in rows) + arr_h + tab_h + PAD * 2
    sheet = Image.new('RGB', (W_, H), BG)
    d = ImageDraw.Draw(sheet)
    header(d, 12)
    y = hh
    for r in rows:
        col = COLS[r['color']]
        h = r['_h']
        d.rectangle((PAD, y, W_ - PAD, y + h - 10), fill=CELL, outline=col, width=4)
        d.text((PAD + 12, y + 10), '%s  -  %s' % (r['stem'], r['name']), font=f_h, fill=(245, 245, 245))
        x = PAD + 12
        yy = y + 46
        d.text((x, yy), r['old_label'], font=f_s, fill=(200, 200, 200))
        d.text((x + PW + 16, yy), r['new_label'], font=f_s, fill=(200, 200, 200))
        old = Image.open(r['old'])
        new = Image.open(r['new'])
        sheet.paste(fit(old, PW, PH), (x, yy + 24))
        sheet.paste(fit(new, PW, PH), (x + PW + 16, yy + 24))
        # the same at 64x48 (and 2x of that, nearest, so the 64x48 picture can be seen)
        sy = yy + 24 + PH + 10
        for k, (lab, im) in enumerate((('owner saw, 64x48', old), ('new, 64x48', new))):
            sx = x + k * (PW + 16)
            small = im.convert('RGB').resize((64, 48), Image.LANCZOS)
            sheet.paste(small, (sx, sy))
            sheet.paste(small.resize((128, 96), Image.NEAREST), (sx + 76, sy))
            d.text((sx + 214, sy + 4), lab, font=f_s, fill=(170, 170, 170))
            d.text((sx + 214, sy + 26), '(left: 64x48 as drawn;', font=f_s, fill=(150, 150, 150))
            d.text((sx + 214, sy + 48), ' right: the same, 2x)', font=f_s, fill=(150, 150, 150))
        # sprite and references
        rx = x + 2 * PW + 40
        d.text((rx, yy), 'in-game sprite / scene references used', font=f_s, fill=(200, 200, 200))
        slot = 0
        for lab, p, span in r['refs']:
            if span == 2 and slot % 2:
                slot += 1
            cx = rx + (slot % 2) * (SW + 12)
            cy = yy + 24 + (slot // 2) * (SH + 52)
            w = SW * span + 12 * (span - 1)
            if p:
                sheet.paste(fit(Image.open(p), w, SH, (16, 16, 18)), (cx, cy))
                text_block(d, (cx, cy + SH + 3), lab, f_s, (170, 170, 170), w, 20)
            else:
                text_block(d, (cx + 8, cy + 8), lab, f_s, (200, 200, 200), w - 16, 22)
            slot += span
        # owner's words and verdict
        vx = rx + 2 * (SW + 12) + 14
        vw = W_ - PAD - 14 - vx
        d.text((vx, yy), 'owner\'s words', font=f_s, fill=(200, 200, 200))
        ty = text_block(d, (vx, yy + 24), r['words'], f_b, (245, 245, 245), vw, 24)
        ty += 10
        d.rectangle((vx - 6, ty, W_ - PAD - 10, y + h - 22), fill=col)
        sy2 = text_block(d, (vx, ty + 6), r['state'], f_b, (255, 255, 255), vw - 6, 24)
        text_block(d, (vx, sy2 + 6), r['verdict'], f_s, (255, 255, 255), vw - 6, 22)
        y += h
    # the Array, as staged
    a = S['array']
    d.rectangle((PAD, y, W_ - PAD, y + arr_h - 10), fill=CELL, outline=COLS['approved'], width=4)
    d.text((PAD + 12, y + 10), a['title'], font=f_h, fill=(245, 245, 245))
    sheet.paste(fit(Image.open(a['master']), PW, PH), (PAD + 12, y + 46))
    st = Image.open(a['staged']).convert('RGB')
    sheet.paste(st, (PAD + 12 + PW + 20, y + 46))
    sheet.paste(st.resize((st.width * 2, st.height * 2), Image.NEAREST), (PAD + 12 + PW + 20, y + 46 + st.height + 30))
    d.text((PAD + 12 + PW + 20, y + 46 + st.height + 4), 'staged file, 128x96', font=f_s, fill=(170, 170, 170))
    d.text((PAD + 12 + PW + 20, y + 46 + 3 * st.height + 34), 'the same, 2x', font=f_s, fill=(170, 170, 170))
    text_block(d, (PAD + 12 + PW + 300, y + 46), a['text'], f_s, (230, 230, 230), W_ - 2 * PAD - PW - 330, 22)
    y += arr_h
    # one line per icon
    d.rectangle((PAD, y, W_ - PAD, y + tab_h - 10), fill=CELL, outline=(120, 120, 120), width=2)
    d.text((PAD + 12, y + 10), 'Every icon of the owner\'s verdicts: state and where its file is (<STAGE> = dist/_build/wave-2100/icons-2119)',
           font=f_h, fill=(245, 245, 245))
    yy = y + 48
    cx = [PAD + 12, PAD + 430, PAD + 880, PAD + 1420]
    for k, hd in enumerate(('icon', 'state', 'staged file (128x96)', 'source master / note')):
        d.text((cx[k], yy), hd, font=f_b, fill=(200, 200, 200))
    yy += TL
    for row in table:
        col = COLS[row['color']]
        d.rectangle((cx[0] - 6, yy + 4, cx[0] - 2, yy + TL - 4), fill=col)
        for k, v in enumerate(('%s  %s' % (row['stem'], row['name']), row['state'], row['file'], row['src'])):
            d.text((cx[k], yy + 3), v, font=f_s, fill=(235, 235, 235))
        yy += TL
    os.makedirs(OUT, exist_ok=True)
    sheet.save(OUT + '/verdicts_sheet.png', optimize=True)
    print(OUT + '/verdicts_sheet.png', sheet.size)


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else ''
    if cmd == 'fix_ntpyra':
        fix_ntpyra()
    elif cmd == 'rename_ref':
        rename_ref()
    elif cmd == 'inputs':
        inputs()
    elif cmd == 'jobs':
        jobs()
    elif cmd == 'stage':
        stage(sys.argv[2])
    elif cmd == 'sheet':
        build_spec()
        sheet()
    else:
        print(__doc__)
