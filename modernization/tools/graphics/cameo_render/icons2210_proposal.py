"""icons2210_proposal -- the proposal sheets and the staging of what exists of lane icons2-2210 (wave 2200).

The owner closed the lane on 2026-12-11 ("Drop 2210 but propose what was done so far"). This tool generates, grades and
judges nothing. It reads the grader's own table rows in icons2-2210-grades.md, the newest attempt of each icon under
raw/<STEM>/, and the two job files, and then

    py -I icons2210_proposal.py state     write shots-fixes-2200/icons2-2210/proposal_state.json
    py -I icons2210_proposal.py sheets    corrections_sheet.png, special_sheet.png, vehicle_sheet.png, proposal_overview.png
    py -I icons2210_proposal.py stage     stage the icons graded "pass" (Cameos/, Cameos-first-batch/, manifest, art lines)

A state is "pass" or "fail" only when the grader's last row for the icon is for the newest attempt; a newer attempt than
the graded one is "not graded". Standard library plus Pillow; the layout is that of icons2119_contact_sheet.py."""
import argparse
import datetime
import json
import os
import re
import shutil
import subprocess
import sys
import textwrap

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import icons2119_contact_sheet as c19  # noqa: E402  (font(), fit(), paths)

DEV = 'F:/SUN-DEV'
MOD = DEV + '/modernization'
T = MOD + '/docs/_triage'
RAW = c19.RAW
INP = c19.INP
JOBDIR = MOD + '/graphics/_cameo_study/hd/full/_jobs'
GRADES = T + '/icons2-2210-grades.md'
OUTDIR = T + '/shots-fixes-2200/icons2-2210'
STATE = OUTDIR + '/proposal_state.json'
STAGE = DEV + '/dist/_build/wave-2100/icons-2119'
GAME_CAMEOS = 'C:/Westwood/SUN/Cameos'
ART_SRC = DEV + '/game-src/SUNFIRST/art.ini'

CORRECTIONS = [
    ('CAARMRICON', 'Civilian Armory', 'Armory you just need to inform the AI that the bottom is pavement I guess'),
    ('MECHBAYICON', 'Tech Mech Bay', 'Mech Bay: the vent is a gas station sign'),
    ('CAHOSPICON', 'Tech Hospital', 'Hospital: Cross needs to be changed.  (then: "Keep the X, fix it")'),
    ('CAARAYICON', 'Civilian Array', 'Civilian Array: the bottom centre-right dish is being misread'),
]
APPROVED_EARLIER = [('CTDAMICON', 'Dam'), ('CA0008ICON', 'Mutant Hovel'), ('GAOLDCC3ICON', 'Abandoned War Factory')]
NAMES = {'DEFDICON': 'Core Defender (building)', 'DEFENDERICON': 'Core Defender (vehicle)', 'MONOENGICON': 'Locomotive'}


def clean(s):
    return re.sub(r'\s+', ' ', s.replace('**', '').replace('`', '')).strip()


def newest_attempt(stem):
    nums = [int(m.group(1)) for f in os.listdir('%s/%s' % (RAW, stem)) for m in [re.fullmatch(r'attempt(\d+)\.png', f)] if m]
    return max(nums) if nums else 0


def grade_rows():
    """stem -> list of (section, attempt, verdict, reason) in file order, from the grader's tables."""
    out = {}
    section = ''
    for line in open(GRADES, encoding='utf-8'):
        if line.startswith('## '):
            section = line[3:].strip()
            continue
        if not line.startswith('| `'):
            continue
        cells = [c.strip() for c in line.strip().strip('|').split('|')]
        m = re.fullmatch(r'`(\w+)`', cells[0])
        am = re.search(r'attempt(\d+)', cells[2]) if len(cells) > 2 else None
        if not (m and am):
            continue
        vm = [c for c in cells if re.fullmatch(r'\*\*(pass|fail)\*\*', c)]
        if not vm:
            continue
        out.setdefault(m.group(1), []).append((section, int(am.group(1)), clean(vm[0]), clean(cells[-1])))
    return out


def build_state():
    jobs = json.load(open(JOBDIR + '/run2210_step3.json', encoding='utf-8'))
    chunks = json.load(open(JOBDIR + '/run2210_chunks.json', encoding='utf-8'))
    chunk_of = {s: c['chunk'] for c in chunks for s in c['stems']}
    rows = grade_rows()
    icons = []

    def entry(stem, name, batch, chunk, art):
        d = os.path.isdir('%s/%s' % (RAW, stem))
        newest = newest_attempt(stem) if d else 0
        g = rows.get(stem, [])
        e = {'stem': stem, 'name': name, 'batch': batch, 'chunk': chunk, 'art_lines': art, 'newest_attempt': newest,
             'graded': [{'section': s, 'attempt': a, 'verdict': v, 'reason': r} for s, a, v, r in g]}
        if newest == 0:
            e.update(state='not made', shown=0, reason='no picture was ever generated')
        elif g and g[-1][1] == newest:
            e.update(state=g[-1][2], shown=newest, reason=g[-1][3])
        else:
            e.update(state='not graded', shown=newest, reason='')
            if g:
                e['previous'] = {'attempt': g[-1][1], 'verdict': g[-1][2], 'reason': g[-1][3]}
        return e

    for stem, name, words in CORRECTIONS:
        e = entry(stem, name, 'corrections', 'corrections', [])
        e['owner_words'] = words
        icons.append(e)
    for j in jobs:
        stem = j['subjects'][0]['cam']
        name = NAMES.get(stem, j['subjects'][0]['label'])
        icons.append(entry(stem, name, j['batch'], chunk_of[stem], j['art_change']))
    return icons


def load_state():
    return json.load(open(STATE, encoding='utf-8'))


# --------------------------------------------------------------------------------------------- sheets
COL = {'pass': (46, 140, 70), 'fail': (180, 50, 45), 'not graded': (196, 140, 30), 'approved': (60, 110, 170),
       'not made': (110, 110, 110)}
LABEL = {'pass': 'PASS', 'fail': 'FAIL', 'not graded': 'NOT GRADED', 'approved': 'APPROVED EARLIER', 'not made': 'NOT MADE'}
BG, CELL = (24, 24, 26), (36, 36, 40)


def state_text(e):
    s = e['state']
    if s in ('pass', 'fail', 'not graded'):
        return '%s - attempt %d' % (LABEL[s], e['shown'])
    return LABEL[s]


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


def draw_wrapped(d, xy, text, font, fill, width, line_h, max_lines=99):
    x, y = xy
    lines = wrap(d, text, font, width)
    for ln in lines[:max_lines]:
        d.text((x, y), ln, font=font, fill=fill)
        y += line_h
    return y, len(lines)


def reason_text(e):
    if e['state'] == 'not graded':
        t = 'Generated, not graded. '
        if 'previous' in e:
            p = e['previous']
            t += 'Attempt %d was graded %s: %s' % (p['attempt'], p['verdict'], p['reason'])
        else:
            t += 'No grader looked at it.'
        return t
    r = e['reason']
    g = e['graded']
    if e['state'] == 'pass' and len(g) > 1:
        r += '  (Earlier: attempt %d %s.)' % (g[-2]['attempt'], g[-2]['verdict'])
    if e['state'] == 'fail' and len(g) > 1:
        r += '  (Attempt %d also failed.)' % g[-2]['attempt']
    return r


def batch_sheet(icons, title, out, subtitle):
    CW, IW, IH, PAD = 500, 472, 354, 10
    BAR = 226
    CH = 54 + IH + 8 + 110 + 10 + BAR + PAD
    cols = 4
    rows = (len(icons) + cols - 1) // cols
    head_h = 112
    W, H = cols * CW + PAD, head_h + rows * CH + PAD
    sheet = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(sheet)
    f_t, f_b, f_s = c19.font(26, True), c19.font(17, True), c19.font(15)
    d.text((PAD + 4, 12), title, font=f_t, fill=(235, 235, 235))
    n = {k: sum(1 for e in icons if e['state'] == k) for k in COL}
    d.text((PAD + 4, 50), '%s   passed: %d   failed: %d   not graded: %d   (verdicts are the grader\'s, quoted from '
           'icons2-2210-grades.md; looks are the owner\'s call)' % (subtitle, n['pass'], n['fail'], n['not graded']),
           font=f_s, fill=(200, 200, 200))
    d.text((PAD + 4, 74), 'Each cell: the newest picture, the in-game sprite it was made from, the same picture at the 64x48 HUD size, '
           'and its state in words.', font=f_s, fill=(200, 200, 200))
    x = PAD + 4
    for key in ('pass', 'fail', 'not graded'):
        d.rectangle((x, 96, x + 14, 108), fill=COL[key])
        d.text((x + 20, 94), LABEL[key], font=f_s, fill=(200, 200, 200))
        x += 30 + int(d.textlength(LABEL[key], font=f_s)) + 20
    for i, e in enumerate(icons):
        cx = PAD + (i % cols) * CW
        cy = head_h + (i // cols) * CH
        col = COL[e['state']]
        d.rectangle((cx, cy, cx + CW - PAD, cy + CH - PAD), fill=CELL, outline=col, width=4)
        d.text((cx + 10, cy + 8), '%s  (attempt %d)' % (e['stem'], e['shown']), font=f_b, fill=(240, 240, 240))
        d.text((cx + 10, cy + 30), '%s  [%s]' % (e['name'], e['chunk']), font=f_s, fill=(190, 190, 190))
        pic = Image.open('%s/%s/attempt%d.png' % (RAW, e['stem'], e['shown']))
        im = c19.fit(pic, IW, IH)
        sheet.paste(im, (cx + 14, cy + 54))
        sp = c19.fit(Image.open('%s/%s_sprite.png' % (INP, e['stem'])), 330, 110)
        sheet.paste(sp, (cx + 10, cy + 54 + IH + 8))
        small = pic.convert('RGB').resize((64, 48), Image.Resampling.LANCZOS)
        sx = cx + 10 + 330 + 30
        sheet.paste(small, (sx, cy + 54 + IH + 8))
        d.text((sx, cy + 54 + IH + 8 + 50), '64x48 HUD', font=f_s, fill=(150, 150, 150))
        d.text((sx, cy + 54 + IH + 8 + 70), '<- sprite', font=f_s, fill=(150, 150, 150))
        by = cy + 54 + IH + 8 + 110 + 10
        d.rectangle((cx + 4, by, cx + CW - PAD - 4, cy + CH - PAD - 4), fill=col)
        d.text((cx + 12, by + 3), state_text(e), font=f_b, fill=(255, 255, 255))
        draw_wrapped(d, (cx + 12, by + 28), reason_text(e), f_s, (255, 255, 255), CW - PAD - 32, 19, 10)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    sheet.save(out, optimize=True)
    print(out, sheet.size)


def corrections_sheet(state, out):
    by = {e['stem']: e for e in state if e['batch'] == 'corrections'}
    PAD = 10
    PW, PH = 480, 360
    ROW = 440
    W = PAD * 5 + PW * 2 + 340 + 640
    head_h = 118
    mark_h = 440
    H = head_h + 4 * ROW + mark_h + PAD
    sheet = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(sheet)
    f_t, f_b, f_s = c19.font(26, True), c19.font(17, True), c19.font(15)
    d.text((PAD + 4, 12), 'icons2-2210 - the four icons the owner corrected - corrections sheet', font=f_t, fill=(235, 235, 235))
    d.text((PAD + 4, 50), 'Left: the first batch\'s picture (attempt 1). Middle: the new one (newest attempt). Then the in-game sprite, '
           'the new picture at the 64x48 HUD size, the owner\'s words and the grader\'s verdict.', font=f_s, fill=(200, 200, 200))
    d.text((PAD + 4, 72), 'Verdicts are the grader\'s, quoted from icons2-2210-grades.md ("Corrections" and "special-1"); looks are the '
           'owner\'s call. Nothing here is installed; the new icons are staged only.', font=f_s, fill=(200, 200, 200))
    d.text((PAD + 4, 94), 'Passing new icons replace the first batch\'s staged files, which are kept in Cameos-first-batch/.',
           font=f_s, fill=(200, 200, 200))
    for i, (stem, name, words) in enumerate(CORRECTIONS):
        e = by[stem]
        y = head_h + i * ROW
        col = COL[e['state']]
        d.rectangle((PAD, y, W - PAD, y + ROW - PAD), fill=CELL, outline=col, width=4)
        d.text((PAD + 10, y + 8), '%s  -  %s' % (stem, name), font=f_b, fill=(240, 240, 240))
        x1 = PAD + 10
        x2 = x1 + PW + PAD
        d.text((x1, y + 34), 'first batch (attempt 1)', font=f_s, fill=(190, 190, 190))
        d.text((x2, y + 34), 'new (attempt %d)' % e['shown'], font=f_s, fill=(190, 190, 190))
        old = Image.open('%s/%s/attempt1.png' % (RAW, stem))
        new = Image.open('%s/%s/attempt%d.png' % (RAW, stem, e['shown']))
        sheet.paste(c19.fit(old, PW, PH), (x1, y + 56))
        sheet.paste(c19.fit(new, PW, PH), (x2, y + 56))
        x3 = x2 + PW + 2 * PAD
        d.text((x3, y + 34), 'in-game sprite', font=f_s, fill=(190, 190, 190))
        sp = c19.fit(Image.open('%s/%s_sprite.png' % (INP, stem)), 330, 250)
        sheet.paste(sp, (x3, y + 56))
        small = new.convert('RGB').resize((64, 48), Image.Resampling.LANCZOS)
        sheet.paste(small, (x3, y + 56 + 262))
        d.text((x3 + 74, y + 56 + 262), 'new, at the 64x48 HUD size', font=f_s, fill=(150, 150, 150))
        x4 = x3 + 330 + 2 * PAD
        d.text((x4, y + 34), 'owner\'s words', font=f_s, fill=(190, 190, 190))
        yy, _ = draw_wrapped(d, (x4, y + 56), '"%s"' % words, f_b, (240, 240, 240), 540, 22)
        d.rectangle((x4, y + 210, W - 2 * PAD, y + ROW - 2 * PAD), fill=col)
        d.text((x4 + 8, y + 214), state_text(e), font=f_b, fill=(255, 255, 255))
        draw_wrapped(d, (x4 + 8, y + 240), e['reason'], f_s, (255, 255, 255), 524, 19, 9)
    # the hospital's mark, enlarged
    y = head_h + 4 * ROW
    d.rectangle((PAD, y, W - PAD, y + mark_h - PAD), fill=CELL, outline=(120, 120, 120), width=2)
    d.text((PAD + 10, y + 8), 'CAHOSPICON - the helipad mark enlarged: the sprite\'s X, the first batch\'s, the new one (owner: "Keep the X, fix it")',
           font=f_b, fill=(240, 240, 240))
    sp = Image.open('%s/CAHOSPICON_sprite.png' % INP).convert('RGB').crop((230, 60, 400, 130))
    sp = sp.resize((sp.width * 3, sp.height * 3), Image.Resampling.NEAREST)
    a1 = Image.open('%s/CAHOSPICON/attempt1.png' % RAW).convert('RGB').crop((1050, 330, 1650, 700))
    a1 = a1.resize((510, round(a1.height * 510 / a1.width)), Image.Resampling.LANCZOS)
    n = by['CAHOSPICON']['shown']
    a3 = Image.open('%s/CAHOSPICON/attempt%d.png' % (RAW, n)).convert('RGB').crop((1050, 330, 1650, 700))
    a3 = a3.resize((510, round(a3.height * 510 / a3.width)), Image.Resampling.LANCZOS)
    x = PAD + 20
    for lab, im in (('sprite (3x, hard pixels)', sp), ('first batch (attempt 1)', a1), ('new (attempt %d)' % n, a3)):
        d.text((x, y + 40), lab, font=f_s, fill=(190, 190, 190))
        sheet.paste(im, (x, y + 64))
        x += 510 + 30
    d.text((PAD + 20, y + mark_h - 40), 'Each crop is the helipad on the roof, cut at the same place of its picture. The sprite crop is enlarged '
           'with hard pixels, the two new pictures with a smooth filter.', font=f_s, fill=(190, 190, 190))
    sheet.save(out, optimize=True)
    print(out, sheet.size)


def overview_sheet(state, out):
    CW, IW, IH, PAD, cols = 276, 256, 192, 10, 6
    LAB = 86
    CH = IH + LAB + 12
    groups = [('PASS', 'pass'), ('NOT GRADED', 'not graded'), ('FAIL', 'fail')]
    items = []
    for title, key in groups:
        sel = [e for e in state if e['state'] == key]
        # corrections first inside the passed group, then special, vehicle, in plan order
        sel.sort(key=lambda e: 0 if e['batch'] == 'corrections' else 1)
        items.append((title, sel))
    appr = [{'stem': s, 'name': n, 'state': 'approved', 'shown': 1, 'batch': 'approved'} for s, n in APPROVED_EARLIER]
    items.append(('APPROVED BY THE OWNER EARLIER (already staged, shown for completeness)', appr))
    f_t, f_b, f_s, f_h = c19.font(26, True), c19.font(15, True), c19.font(14), c19.font(20, True)
    W = cols * CW + PAD
    head_h = 130
    total = sum((len(s) + cols - 1) // cols for _, s in items if s)
    nheads = sum(1 for _, s in items if s)
    foot_h = 110
    H = head_h + total * CH + nheads * 40 + foot_h
    sheet = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(sheet)
    exist = [e for e in state if e['state'] != 'not made']
    n = {k: sum(1 for e in exist if e['state'] == k) for k in COL}
    d.text((PAD + 4, 12), 'icons2-2210 - proposal overview - every icon that exists, at 256x192', font=f_t, fill=(235, 235, 235))
    d.text((PAD + 4, 50), '%d icons: %d passed, %d generated but not graded, %d failed. The passed ones come first. States are the grader\'s '
           '(icons2-2210-grades.md); nothing was judged for this sheet.' % (len(exist), n['pass'], n['not graded'], n['fail']),
           font=f_s, fill=(200, 200, 200))
    d.text((PAD + 4, 72), 'Only icons graded pass are staged in dist/_build/wave-2100/icons-2119/Cameos/. Nothing is installed in the game folder.',
           font=f_s, fill=(200, 200, 200))
    nm = [e['stem'] for e in state if e['state'] == 'not made']
    d.text((PAD + 4, 94), 'Never made (no picture exists): ' + ', '.join(nm) + ', and the 56 civilian-building icons.', font=f_s, fill=(200, 200, 200))
    y = head_h
    for title, sel in items:
        if not sel:
            continue
        key = sel[0]['state']
        d.rectangle((PAD, y + 4, PAD + 16, y + 28), fill=COL[key])
        d.text((PAD + 26, y + 4), '%s  (%d)' % (title, len(sel)), font=f_h, fill=(235, 235, 235))
        y += 40
        for i, e in enumerate(sel):
            cx = PAD + (i % cols) * CW
            cy = y + (i // cols) * CH
            col = COL[e['state']]
            d.rectangle((cx, cy, cx + CW - PAD, cy + CH - PAD), fill=CELL, outline=col, width=3)
            pic = Image.open('%s/%s/attempt%d.png' % (RAW, e['stem'], e['shown'])) if e['state'] != 'approved' else \
                Image.open('%s/%s/attempt1.png' % (RAW, e['stem']))
            sheet.paste(pic.convert('RGB').resize((IW, IH), Image.Resampling.LANCZOS), (cx + 5, cy + 5))
            ly = cy + 5 + IH + 4
            d.text((cx + 8, ly), e['stem'], font=f_b, fill=(240, 240, 240))
            d.text((cx + 8, ly + 19), e['name'], font=f_s, fill=(200, 200, 200))
            st = state_text(e) if e['state'] != 'approved' else 'APPROVED EARLIER'
            d.rectangle((cx + 5, ly + 40, cx + CW - PAD - 5, ly + 60), fill=col)
            d.text((cx + 9, ly + 42), st, font=f_s, fill=(255, 255, 255))
        y += ((len(sel) + cols - 1) // cols) * CH
    sheet.crop((0, 0, W, y + 10)).save(out, optimize=True)
    print(out, (W, y + 10))


# --------------------------------------------------------------------------------------------- staging
def art_check(sections_and_stems):
    """For every (section, stem): which art files define the section, and what Cameo= they give it."""
    import importlib.util
    spec = importlib.util.spec_from_file_location('inv', HERE + '/icons2119_inventory.py')
    inv = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(inv)
    parsed = [(os.path.basename(f), inv.parse(f)) for f in inv.ART_FILES]
    res = {}
    for sec, stem in sections_and_stems:
        res[sec] = [(n, p[sec].get('Cameo', None)) for n, p in parsed if sec in p]
    return res


def edit_art(lines_by_section, src_text):
    """Insert Cameo=<stem> after the section header (as the first batch did), fill an empty Cameo=, or append a new section."""
    lines = src_text.split('\n')
    added, new_sections = [], []
    for sec, stem in lines_by_section:
        idx = [i for i, l in enumerate(lines) if l.strip() == '[%s]' % sec]
        if not idx:
            new_sections.append((sec, stem))
            continue
        i = idx[0]
        j = i + 1
        done = False
        while j < len(lines) and not lines[j].lstrip().startswith('['):
            m = re.match(r'\s*Cameo\s*=\s*(.*?)\s*(;.*)?$', lines[j])
            if m:
                if m.group(1):
                    raise SystemExit('[%s] already has Cameo=%s: not touched' % (sec, m.group(1)))
                lines[j] = 'Cameo=%s' % stem
                done = True
                break
            j += 1
        if not done:
            lines.insert(i + 1, 'Cameo=%s' % stem)
        added.append((sec, stem))
    if new_sections:
        while lines and lines[-1] == '':
            lines.pop()
        lines += ['', '; Selection icons of wave 2200 lane icons2-2210: types whose art section is in ARTFS.INI, DROPSHIP.INI or absent.']
        for sec, stem in new_sections:
            lines += ['[%s]' % sec, 'Cameo=%s' % stem, '']
    return '\n'.join(lines), added, new_sections


def stage(state):
    passes = [e for e in state if e['state'] == 'pass']
    cam = STAGE + '/Cameos'
    first = STAGE + '/Cameos-first-batch'
    os.makedirs(first, exist_ok=True)
    scratch = os.environ.get('ICONS2210_SCRATCH') or (OUTDIR + '/_stage_tmp')
    shutil.rmtree(scratch, ignore_errors=True)
    os.makedirs(scratch)
    ent_path = STAGE + '/Cameos-manifest-entries.json'
    entries = json.load(open(ent_path, encoding='utf-8'))
    old_entries = {}
    for e in passes:
        stem = e['stem']
        if stem in GAME_CAMEOS_SET():
            raise SystemExit('%s exists in the game folder: not staged' % stem)
        target = '%s/%s.PNG' % (cam, stem)
        if os.path.isfile(target):
            shutil.move(target, '%s/%s.PNG' % (first, stem))
            old_entries[stem] = entries.get(stem)
        src = '%s/%s/attempt%d.png' % (RAW, stem, e['shown'])
        note = ('Wave 2200 icons2-2210; graded pass (icons2-2210-grades.md), attempt %d; staged, not installed' % e['shown'])
        if e['batch'] == 'corrections':
            note = ('Wave 2200 icons2-2210 owner correction; graded pass (icons2-2210-grades.md), attempt %d; replaces the '
                    'first-batch file (kept in Cameos-first-batch/) where one was staged; staged, not installed' % e['shown'])
        subprocess.run([sys.executable, '-I', HERE + '/install_hd_cameo.py', stem, src, '--folder', scratch, '--note', note], check=True)
        shutil.move('%s/%s.PNG' % (scratch, stem), target)
    man = json.load(open(scratch + '/manifest.json', encoding='utf-8'))
    # the first batch's entries that were replaced are kept for the record next to the moved files
    if old_entries:
        with open(first + '/Cameos-manifest-entries-first-batch.json', 'w', encoding='utf-8') as f:
            json.dump(dict(sorted(old_entries.items())), f, indent=2)
            f.write('\n')
    entries.update(man)
    with open(ent_path, 'w', encoding='utf-8') as f:
        json.dump(dict(sorted(entries.items())), f, indent=2)
        f.write('\n')
    shutil.rmtree(scratch, ignore_errors=True)
    # art lines
    lines = []
    for e in state:
        if e['state'] != 'pass':
            continue
        if e['batch'] == 'corrections':
            sec = {'CAARMRICON': ['CAARMR'], 'MECHBAYICON': ['ABAN16', 'CITY19'], 'CAHOSPICON': ['CAHOSP'], 'CAARAYICON': ['CAARAY']}[e['stem']]
            lines += [(s, e['stem']) for s in sec]
        else:
            for a in e['art_lines']:
                m = re.fullmatch(r'\[(.+?)\] Cameo=(\S+)', a)
                lines.append((m.group(1), m.group(2)))
    # the first batch's lines (the six approved/staged and the shared ones) stay
    first_lines = [('CAHOSP', 'CAHOSPICON'), ('CAARAY', 'CAARAYICON'), ('CTDAM', 'CTDAMICON'), ('ABAN16', 'MECHBAYICON'),
                   ('CA0008', 'CA0008ICON'), ('GAOLDCC3', 'GAOLDCC3ICON'), ('CITY19', 'MECHBAYICON')]
    allines = list(dict.fromkeys(first_lines + lines))
    chk = art_check(allines)
    for sec, stem in allines:
        for fn, cm in chk[sec]:
            if cm and cm != stem and not (fn == 'art.ini' and cm == ''):
                raise SystemExit('[%s] in %s already has Cameo=%s' % (sec, fn, cm))
    text = open(ART_SRC, encoding='utf-8', newline='').read()
    new_text, added, new_sections = edit_art(allines, text)
    os.makedirs(STAGE + '/SUNFIRST', exist_ok=True)
    with open(STAGE + '/SUNFIRST/art.ini', 'w', encoding='utf-8', newline='') as f:
        f.write(new_text)
    import difflib
    diff = difflib.unified_diff(text.split('\n'), new_text.split('\n'), 'a/SUNFIRST/art.ini', 'b/SUNFIRST/art.ini', lineterm='', n=3)
    with open(STAGE + '/SUNFIRST/art.ini.diff', 'w', encoding='utf-8', newline='') as f:
        f.write('\n'.join(diff) + '\n')
    print('staged', len(passes), 'icons;', len(added), 'art lines in existing sections;', len(new_sections), 'new sections:',
          [s for s, _ in new_sections])
    print('art check (section -> files that define it):')
    for sec, stem in allines:
        print('  ', sec, stem, chk[sec])


def GAME_CAMEOS_SET():
    return {f[:-4].upper() for f in os.listdir(GAME_CAMEOS) if f.upper().endswith('.PNG')}

# ----------------------------------------------------------------------------- lane icons5-2234 (wave 2200)
L2234 = 'icons5-2234'
OUT2234 = T + '/shots-fixes-2200/icons5-2234'
GRADES2234 = T + '/icons5-2234-grades.md'
RESULT2234 = T + '/queue/w2/result-icons5-2234.json'
JOBS2234 = JOBDIR + '/run2234.json'
HELD = STAGE + '/Cameos-held'
FAIL_WORDS = {  # the grader's fail reason in a few words, for the seven stems made again after the check
    'CIV3ICON': 'added toolbox, belt, holster', 'CITY01ICON': 'pixel mosaic on roof and walls',
    'CITY05ICON': 'pixel mosaic on stonework', 'CITY06ICON': 'pixel mosaic on shaded walls',
    'CITY11ICON': 'glass bands broken into facets', 'ABAN09ICON': 'roof snow airbrushed (mush)',
    'CAPYR03ICON': 'blotchy speckle, melted stone'}
REGEN2234 = tuple(FAIL_WORDS)


def state2234():
    """One record per stem of the lane: newest attempt, grade (the grader's own row), state in words."""
    jobs = json.load(open(JOBS2234, encoding='utf-8'))
    rows = {}
    for line in open(GRADES2234, encoding='utf-8'):
        c = [x.strip() for x in line.strip().strip('|').split('|')]
        if line.startswith('| ') and len(c) >= 4 and re.fullmatch(r'attempt\d+', c[1]):
            rows.setdefault(c[0], []).append((int(c[1][7:]), c[2]))
    out = []
    for j in jobs:
        sub = j['subjects'][0]
        stem = sub['cam']
        att = newest_attempt(stem)
        g = rows[stem][-1]
        if g[0] == att:
            state, grade = g[1], '%s (attempt %d)' % (g[1], att)
            word = 'pass (grader)' if g[1] == 'pass' else 'fail'
        else:
            state = 'remade, not checked'
            grade = '%s on attempt %d; attempt %d not checked' % (g[1], g[0], att)
            word = 'remade after a fail, not checked: ' + FAIL_WORDS[stem]
        out.append({'stem': stem, 'name': sub['label'], 'batch': j['batch'], 'chunk': j['chunk'], 'attempt': att,
                    'file': 'Cameos-held/%s.PNG' % stem, 'source': '%s/%s/attempt%d.png' % (RAW, stem, att),
                    'types': sub['types'], 'state': state, 'grade': grade, 'word': word,
                    'sprite': j['inputs'][1], 'art_change': j['art_change']})
    return out


def stage2234():
    from PIL import Image as _I
    st = state2234()
    mpath, apath = HELD + '/manifest-entries.json', HELD + '/art-lines.txt'
    man = json.load(open(mpath, encoding='utf-8'))      # read just before the change
    art = open(apath, encoding='utf-8').read()
    tmp = os.path.join(os.environ.get('TEMP', '.'), 'stage2234')
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    art_secs = set(m.group(1).upper() for m in re.finditer(r'^\s*\[([^\]]+)\]', open(ART_SRC, encoding='latin-1').read(), re.M))
    lines, missing = [], []
    for e in st:
        subprocess.run([sys.executable, '-I', HERE + '/install_hd_cameo.py', e['stem'], e['source'], '--scale', '4',
                        '--folder', tmp], check=True, capture_output=True)
        im = _I.open('%s/%s.PNG' % (tmp, e['stem']))
        assert im.size == (256, 192) and im.mode == 'RGB'
        shutil.copyfile('%s/%s.PNG' % (tmp, e['stem']), '%s/%s.PNG' % (HELD, e['stem']))
        tm = json.load(open(tmp + '/manifest.json', encoding='utf-8'))[e['stem']]
        tm['note'] = ('attempt %d; %s; %s; scaled to 256x192 from the master with install_hd_cameo.py --scale 4 (wave 2200 %s); '
                      'held, not approved, not installed' % (e['attempt'], e['grade'], e['word'], L2234))
        man[e['stem']] = tm
        for t in e['types']:
            lines.append('[%s] Cameo=%s' % (t, e['stem']))
            if t.upper() not in art_secs:
                missing.append(t)
    add = [x for x in lines if x not in art]
    block = '\n; ---- %s (wave 2200), %d icons, held, not approved. Types with no section in the stock art.ini (appended as a new\n' \
            '; section holding only the Cameo= line): %s\n' % (L2234, len(st), ' '.join(missing))
    if add:
        art = art.rstrip('\n') + '\n' + block + '\n'.join(add) + '\n'
        open(apath, 'w', encoding='utf-8', newline='\n').write(art)
    json.dump(dict(sorted(man.items())), open(mpath, 'w', encoding='utf-8'), indent=2)
    print('staged', len(st), 'art lines added', len(add), 'no section:', missing)


def check2234():
    st = state2234()
    man = json.load(open(HELD + '/manifest-entries.json', encoding='utf-8'))
    art = open(HELD + '/art-lines.txt', encoding='utf-8').read()
    res, ok = [], True

    def chk(name, cond):
        nonlocal ok
        ok = ok and cond
        res.append('%s %s' % ('PASS' if cond else 'FAIL', name))
    stems = {e['stem'] for e in st}
    chk('62 stems in the lane', len(stems) == 62)
    files = {f[:-4] for f in os.listdir(HELD) if f.endswith('.PNG')}
    chk('62 files of this lane in Cameos-held', stems <= files)
    chk('every lane file 256x192 RGB', all(Image.open('%s/%s.PNG' % (HELD, s)).size == (256, 192)
                                          and Image.open('%s/%s.PNG' % (HELD, s)).mode == 'RGB' for s in stems))
    chk('every lane stem has a manifest entry with its file, source and attempt',
        all(s in man and man[s]['size'] == [256, 192] and os.path.isfile(man[s]['source']) for s in stems))
    chk('every manifest key has a file', all(k in files for k in man))
    wanted = ['[%s] Cameo=%s' % (t, e['stem']) for e in st for t in e['types']]
    chk('every art line of the lane present (%d lines)' % len(wanted), all(w in art for w in wanted))
    al = re.findall(r'^\[[^\]]+\] Cameo=(\w+)$', art, re.M)
    chk('every art line names a file', all(a in files for a in al))
    chk('every lane file has an art line', all(('Cameo=' + s) in art for s in stems))
    chk('the job art_change lines are all among the generated lines (the types add more)',
        all(x in wanted for e in st for x in e['art_change']))
    for r in res:
        print(r)
    return ok, res


def sheets2234():
    st = state2234()
    os.makedirs(OUT2234, exist_ok=True)
    f_b, f_s = c19.font(17, True), c19.font(14)
    PAD, CW, CH = 10, 700, 350
    COLS = 2
    names = []

    def sheet(items, title, out):
        rows = (len(items) + COLS - 1) // COLS
        head = 70
        sh = Image.new('RGB', (COLS * CW + PAD, head + rows * CH + PAD), BG)
        d = ImageDraw.Draw(sh)
        d.text((PAD + 4, 10), title, font=c19.font(24, True), fill=(235, 235, 235))
        d.text((PAD + 4, 44), 'Each icon at 256x192 and at 64x48, beside the sprite it was made from. States: pass (grader) or '
               'remade after a fail, not checked. Nothing is approved.', font=f_s, fill=(200, 200, 200))
        for i, e in enumerate(items):
            cx, cy = PAD + (i % COLS) * CW, head + (i // COLS) * CH
            col = (46, 140, 70) if e['state'] == 'pass' else (196, 140, 30)
            d.rectangle((cx, cy, cx + CW - PAD, cy + CH - PAD), fill=CELL, outline=col, width=4)
            d.text((cx + 12, cy + 8), '%s  (attempt %d)' % (e['stem'], e['attempt']), font=f_b, fill=(240, 240, 240))
            d.text((cx + 12, cy + 32), e['name'], font=f_b, fill=(200, 200, 200))
            pic = Image.open('%s/%s.PNG' % (HELD, e['stem'])).convert('RGB')
            sh.paste(pic, (cx + 12, cy + 60))
            x2 = cx + 12 + 256 + 20
            sp = c19.fit(Image.open(e['sprite']), 380, 110)
            d.text((x2, cy + 60), 'sprite', font=f_s, fill=(150, 150, 150))
            sh.paste(sp, (x2, cy + 80))
            d.text((x2, cy + 200), '64x48', font=f_s, fill=(150, 150, 150))
            sh.paste(pic.resize((64, 48), Image.Resampling.LANCZOS), (x2, cy + 222))
            by = cy + 60 + 192 + 22
            d.rectangle((cx + 8, by, cx + CW - PAD - 8, cy + CH - PAD - 8), fill=col)
            draw_wrapped(d, (cx + 16, by + 4), e['word'], f_b, (255, 255, 255), CW - PAD - 40, 22, 3)
        sh.save(out, optimize=True)
        names.append(os.path.basename(out))
        print(out, sh.size)

    inf = [e for e in st if e['batch'] == 'infantry']
    civ = [e for e in st if e['batch'] != 'infantry']
    sheet(inf, 'icons5-2234 - infantry (6)', OUT2234 + '/infantry_sheet.png')
    n = 6
    per = (len(civ) + n - 1) // n
    for k in range(n):
        part = civ[k * per:(k + 1) * per]
        sheet(part, 'icons5-2234 - civilian sheet %d of %d (%d icons)' % (k + 1, n, len(part)),
              '%s/civilian_sheet_%d.png' % (OUT2234, k + 1))
    # overview: all 62 at 256x192
    cols, CW2, CH2 = 6, 276, 192 + 58
    rows = (len(st) + cols - 1) // cols
    sh = Image.new('RGB', (cols * CW2 + PAD, 70 + rows * CH2 + PAD), BG)
    d = ImageDraw.Draw(sh)
    d.text((PAD + 4, 10), 'icons5-2234 - proposal overview - all %d icons at 256x192' % len(st), font=c19.font(24, True), fill=(235, 235, 235))
    nrm = sum(1 for e in st if e['state'] != 'pass')
    d.text((PAD + 4, 44), 'green: pass (grader); amber: remade after a fail, not checked (%d). Nothing is approved.' % nrm,
           font=f_s, fill=(200, 200, 200))
    for i, e in enumerate(st):
        cx, cy = PAD + (i % cols) * CW2, 70 + (i // cols) * CH2
        col = (46, 140, 70) if e['state'] == 'pass' else (196, 140, 30)
        d.rectangle((cx, cy, cx + CW2 - PAD, cy + CH2 - 6), fill=CELL, outline=col, width=3)
        sh.paste(Image.open('%s/%s.PNG' % (HELD, e['stem'])).convert('RGB'), (cx + 5, cy + 5))
        d.text((cx + 8, cy + 202), e['stem'], font=f_b, fill=(240, 240, 240))
        d.text((cx + 8, cy + 224), 'attempt %d, %s' % (e['attempt'], 'pass' if e['state'] == 'pass' else 'not checked'),
               font=f_s, fill=(200, 200, 200))
    sh.save(OUT2234 + '/proposal_overview.png', optimize=True)
    names.append('proposal_overview.png')
    print('overview', sh.size)
    return names


def result2234(check, sheets):
    st = state2234()
    r = {'lane': L2234, 'step': 'staging and sheets', 'approved': False,
         'note': 'nothing is approved: approval is the owner\'s; all files held in Cameos-held/',
         'check': check, 'sheets': ['shots-fixes-2200/icons5-2234/' + s for s in sheets],
         'icons': [{k: e[k] for k in ('stem', 'name', 'state', 'attempt', 'file', 'grade', 'types')} for e in st]}
    json.dump(r, open(RESULT2234, 'w', encoding='utf-8'), indent=1)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('cmd', choices=('state', 'sheets', 'stage', 'stage2234', 'check2234', 'sheets2234', 'result2234'))
    a = ap.parse_args()
    if a.cmd == 'state':
        st = build_state()
        os.makedirs(OUTDIR, exist_ok=True)
        json.dump(st, open(STATE, 'w', encoding='utf-8'), indent=1)
        for e in st:
            print('%-14s %-9s %-26s %-10s shown=%d newest=%d' % (e['stem'], e['batch'], e['name'], e['state'], e['shown'], e['newest_attempt']))
    elif a.cmd == 'sheets':
        st = load_state()
        corrections_sheet(st, OUTDIR + '/corrections_sheet.png')
        for b in ('special', 'vehicle'):
            sel = [e for e in st if e['batch'] == b and e['state'] != 'not made']
            batch_sheet(sel, 'icons2-2210 %s batch - proposal sheet' % b, '%s/%s_sheet.png' % (OUTDIR, b),
                        '%d icons' % len(sel))
        overview_sheet(st, OUTDIR + '/proposal_overview.png')
    elif a.cmd == 'stage2234':
        stage2234()
    elif a.cmd == 'check2234':
        check2234()
    elif a.cmd == 'sheets2234':
        sheets2234()
    elif a.cmd == 'result2234':
        ok, res = check2234()
        result2234(res, ['infantry_sheet.png'] + ['civilian_sheet_%d.png' % i for i in range(1, 7)] + ['proposal_overview.png'])
    else:
        stage(load_state())


if __name__ == '__main__':
    main()
