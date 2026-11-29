# Replays the engine's structure lamp scan (code/structlights.cpp with code/structlightrules.h, light-1202 rules) in
# Python over every structure of the Definitive ruleset (RULES + FIRESTRM + YRPARITY, ART.INI): body lamps on the normal
# and damaged frame, every animation overlay (kind, flares, glow ramp), the hand placed lamps still in
# code/structlamps_data.h, and the baked emissive pixels (MatMaps/STRUCT.MATP) of the body's first frame.
# It is a port, not a run of the engine: patch merge and ring test follow the C++ line by line but the engine was not run.
# Usage: py -I structure_light_audit.py <game dir> <graphics dir> <worktree code dir> <out.md> [--json out.json]
import os, re, sys, json, collections
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'graphics'))
sys.path.insert(0, os.path.join(HERE, '..', 'matbake'))
import gcommon

game, gfx, code, out_md = sys.argv[1:5]
out_json = sys.argv[sys.argv.index('--json') + 1] if '--json' in sys.argv else None


def merged(files):
    d = collections.OrderedDict()
    for f in files:
        p = os.path.join(game, f)
        if os.path.exists(p):
            gcommon.parse_ini(p, d)
    return d


rules = merged(['RULES.INI', 'FIRESTRM.INI', 'YRPARITY.INI'])
art = merged(['ART.INI'])
UNIT = gcommon.pal_from_bytes(open(os.path.join(gfx, 'palettes', 'UNITTEM.PAL'), 'rb').read())

# ---- glow table and hand lamps, read from the C++ data headers ----
GLOW = {}
for m in re.finditer(r'\{\s*"(\w+)"\s*,\s*(\d+)\s*\}', open(os.path.join(code, 'structoverlay_data.h')).read()):
    GLOW[m.group(1).upper()] = int(m.group(2))
HAND = collections.defaultdict(list)
for m in re.finditer(r'\{\s*"(\w+)"\s*,\s*(-?\d+)\s*,\s*(-?\d+)[^}]*?,\s*(\d+)\s*,\s*(\d+)\s*\}', open(os.path.join(code, 'structlamps_data.h')).read()):
    HAND[m.group(1).upper()].append((int(m.group(2)), int(m.group(3)), int(m.group(4)), int(m.group(5))))


sys.path.insert(0, HERE)
import lampscan
lampscan.UNIT = UNIT
from lampscan import lamp_pixel, patch_limit, scan

def classify(frames, first, last, glow):
    lit = dark = 0
    mn = 10 ** 9
    mx = 0
    cx0 = cy0 = 1e9
    cx1 = cy1 = -1e9
    for fi in range(first, last):
        ls = scan(frames[fi], True, glow)
        n = sum(max(l[5], 1) for l in ls)
        if n == 0:
            dark += 1
            continue
        lit += 1
        mn = min(mn, n)
        mx = max(mx, n)
        fx = sum(l[0] * max(l[5], 1) for l in ls) / n
        fy = sum(l[1] * max(l[5], 1) for l in ls) / n
        cx0 = min(cx0, fx); cy0 = min(cy0, fy); cx1 = max(cx1, fx); cy1 = max(cy1, fy)
    if lit == 0:
        return dict(kind='none', lit=0, dark=dark, mn=0, mx=0, move=0.0)
    move = max(cx1 - cx0, cy1 - cy0)
    pulse = mx <= 8 and mx >= 2 * mn
    if mx <= 2:
        kind = 'pulse'
    elif move > 4.0:
        kind = 'chase'
    elif pulse:
        kind = 'pulse'
    elif dark > 0:
        kind = 'blink'
    else:
        kind = 'chase'
    return dict(kind=kind, lit=lit, dark=dark, mn=mn, mx=mx, move=round(move, 1))


# ---- art lookup ----
shp_cache = {}


def load(path):
    if path not in shp_cache:
        shp_cache[path] = gcommon.read_shp(open(path, 'rb').read())
    return shp_cache[path]


def find_shp(cats, image, letter, newtheater):
    names = ([image[0] + letter + image[2:]] if newtheater and len(image) > 1 else []) + [image]
    for n in names:
        for cat in cats:
            p = os.path.join(gfx, cat, n)
            if os.path.isdir(p):
                for sub in os.listdir(p):
                    if sub.upper() == n.upper() + '.SHP':
                        for raw in os.listdir(os.path.join(p, sub)):
                            if raw.upper().endswith('.SHP') and not raw.lower().startswith('frame'):
                                return os.path.join(p, sub, raw), n
    return None, None


# ---- baked emissive (STRUCT.MATP) ----
baked = {}
try:
    import matbake
    pack = matbake.read_pack(os.path.join(game, 'MatMaps', 'STRUCT.MATP'))
    for name, e in pack.items():
        f0 = e['frames'][0] if e['frames'] else None
        baked[name.upper()] = int(((f0[2][..., 3] & 31) >= 8).sum()) if f0 is not None else 0
except Exception as ex:
    print('no baked emissive:', ex)

KEY = re.compile(r'^(Active|Special|Production|PreProduction)Anim(Two|Three|Four)?(Damaged)?$|^PowerUp\dAnim$|^SuperAnim\w*$', re.I)
buildings = []
for f in ['RULES.INI', 'FIRESTRM.INI', 'YRPARITY.INI']:
    d = gcommon.parse_ini(os.path.join(game, f))
    for v in d.get('BuildingTypes', {}).values():
        if v not in buildings:
            buildings.append(v)


def side(b, sec):
    own = [o.strip().upper() for o in sec.get('Owner', '').split(',') if o.strip()]
    u = b.upper()
    if u.startswith('NA') or u.startswith('NT') or (own and all(o in ('NOD', 'BLACKHAND', 'MARBLEMADNESS', 'CABAL', 'SLAVES') for o in own)):
        return 'Nod'
    if u.startswith('GA') or u.startswith('GT') or any(o in ('GDI', 'TALON', 'ZOCOM', 'EAGLE') for o in own):
        return 'GDI'
    return 'Neutral / tech'


rows = []
for b in buildings:
    sec = rules.get(b, {})
    a = art.get(b, {})
    image = a.get('Image', sec.get('Image', b))
    newth = a.get('NewTheater', 'no').lower() in ('yes', 'true', '1')
    row = dict(id=b, name=sec.get('Name', ''), image=image, side=side(b, sec), body=None, dmg=None, overlays=[], hand=HAND.get(image.upper(), []), emissive=None)
    for letter in ('T', 'A'):
        path, nm = find_shp(['buildings'], image, letter, newth)
        if path:
            W, H, fr = load(path)
            if fr:
                row['body'] = len(scan(fr[0], False, 0))
                row['dmg'] = len(scan(fr[1], False, 0)) if len(fr) > 2 else None
                row['emissive'] = baked.get(nm.upper() + '.SHP')
            break
    for k, v in a.items():
        if not KEY.match(k) or not v:
            continue
        an = art.get(v)
        if an is None or any(o['anim'] == v for o in row['overlays']):
            continue
        aimg = an.get('Image', v)
        anth = an.get('NewTheater', 'no').lower() in ('yes', 'true', '1')
        for letter in ('T', 'A'):
            path, nm = find_shp(['anims', 'buildings'], aimg, letter, anth)
            if not path:
                continue
            W, H, frames = load(path)
            n = len(frames)
            start = int(an.get('Start', 0))
            stages = int(an.get('End', n - start) or (n - start))
            ls, le = int(an.get('LoopStart', 0)), int(an.get('LoopEnd', 0))
            lo, hi = (start, start + stages) if le <= ls else (start + ls, start + le)
            hi = min(hi, n)
            glow = GLOW.get(v.upper(), 0)
            c = classify(frames, lo, hi, glow)
            row['overlays'].append(dict(key=k, anim=v, image=aimg, frames=[lo, hi - 1], glow=glow, **c))
            break
    rows.append(row)


def desc_overlay(o):
    if o['kind'] == 'none':
        return f"{o['anim']}: no light pixels"
    gl = f", glow ramp <= {o['glow']}" if o['glow'] else ''
    emit = 'status dot, no lamp light' if o['kind'] == 'pulse' else 'light + flares'
    return f"{o['anim']}: {o['kind']} ({emit}), {o['lit']} lit / {o['dark']} dark frames, {o['mn']}..{o['mx']} px{gl}"


lines = []
lines.append('# Structure light audit (light-1202, redone)\n')
lines.append('Replaces the light-1130 audit. One row per structure of the Definitive ruleset (BuildingTypes of RULES, FIRESTRM and YRPARITY), for GDI, Nod and neutral / tech structures alike. '
             'Generated by `modernization/tools/lightscan/structure_light_audit.py`, a Python port of the engine scan (`code/structlights.cpp` with the rules in `code/structlightrules.h` and the glow table `code/structoverlay_data.h`) run over the exported art. '
             'It is a replay, not the engine: nothing was run in game.\n')
lines.append('What a structure gets: (a) a rules light source (`LightIntensity`), (b) lamps found in the body art, (c) lamps found in each animation overlay, per frame, so the light and flare blink in step with the animation, '
             '(d) baked emissive window and sign pixels (STRUCT.MATP), (e) a hand placed lamp for art with no lit pixels at all. All of (b) to (e) go through the one lamp path in tactical.cpp with the same night level, power, EMP, damage, option and shroud gating.\n')
lines.append('Overlay kinds: **pulse** = a status dot of 2 px or fewer, or 8 px or fewer swelling and shrinking: a flare, no lamp light. **blink** = lit in some frames, dark in others: flare and lamp light blink with it. **chase** = lit lamps that move or stay lit: flares follow the frames, steady lamp light. "glow" marks overlays drawn in the owner colour ramp, read by the glow table.\n')
for sd in ('GDI', 'Nod', 'Neutral / tech'):
    sel = [r for r in rows if r['side'] == sd]
    lines.append(f'\n## {sd} ({len(sel)} structures)\n')
    lines.append('| Structure | Image | Body lamps (normal / damaged) | Baked emissive px (frame 0) | Overlay lights (each animation) | Hand lamps | Result |')
    lines.append('|---|---|---|---|---|---|---|')
    for r in sel:
        ov = '<br>'.join(desc_overlay(o) for o in r['overlays']) or 'none'
        body = '-' if r['body'] is None else f"{r['body']} / {'-' if r['dmg'] is None else r['dmg']}"
        em = '-' if r['emissive'] is None else str(r['emissive'])
        hand = f"{len(r['hand'])}" if r['hand'] else '0'
        lit_ov = [o for o in r['overlays'] if o['kind'] in ('blink', 'chase')]
        pul_ov = [o for o in r['overlays'] if o['kind'] == 'pulse']
        if lit_ov:
            res = 'overlay light emits'
        elif pul_ov:
            res = 'status flare only'
        elif r['body']:
            res = 'body lamps'
        elif r['emissive']:
            res = 'baked emissive only'
        elif r['hand']:
            res = 'hand lamps'
        else:
            res = 'no light data in the art'
        lines.append(f"| {r['id']} {r['name']} | {r['image']} | {body} | {em} | {ov} | {hand} | {res} |")
with_ov = [r for r in rows if r['overlays']]
emit = [r for r in rows if any(o['kind'] in ('blink', 'chase') for o in r['overlays'])]
pulse_only = [r for r in with_ov if r not in emit and any(o['kind'] == 'pulse' for o in r['overlays'])]
dark_ov = [r for r in with_ov if r not in emit and r not in pulse_only]
nodata = [r for r in rows if not r['overlays'] and not r['body'] and not r['emissive'] and not r['hand']]
lines.append("")
lines.append("## Summary")
lines.append("")
lines.append(f"{len(rows)} structures. {len(with_ov)} have animation overlays; {len(emit)} of them have an overlay that emits light and a flare (blink or chase); {len(pulse_only)} have only status dots (a flare, no lamp light); {len(dark_ov)} have overlays with no light pixels (smoke, doors, machinery, construction art).")
lines.append("")
lines.append("Overlays with no light pixels: " + ", ".join(r["id"] for r in dark_ov) + ".")
lines.append("")
lines.append("Status dots only: " + ", ".join(r["id"] for r in pulse_only) + ".")
lines.append("")
lines.append("No light data at all in the art (no body lamp, overlay lamp, baked emissive pixel or hand lamp): " + ", ".join(r["id"] for r in nodata) + ".")
open(out_md, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
if out_json:
    json.dump(rows, open(out_json, 'w'), indent=1)
print(len(rows), 'structures;', sum(1 for r in rows if any(o['kind'] in ('blink', 'chase') for o in r['overlays'])), 'with emitting overlay lights')
