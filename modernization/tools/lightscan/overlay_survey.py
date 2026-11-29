# Surveys every structure's animation overlays (ActiveAnim..., SpecialAnim..., ProductionAnim..., PowerUpNAnim) for the
# Definitive ruleset (RULES + FIRESTRM + YRPARITY, ART.INI) and reports, per structure and overlay, the loop, the pixel
# counts per frame, what the engine's palette-index lamp scan finds, and the colour of the overlay's pixels.
# Usage: py -I overlay_survey.py <game dir> <graphics dir> [out.json]
import os, re, sys, json, struct, collections
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'graphics'))
import gcommon

game, gfx = sys.argv[1], sys.argv[2]
out_json = sys.argv[3] if len(sys.argv) > 3 else None

def merged(files):
    d = collections.OrderedDict()
    for f in files:
        p = os.path.join(game, f)
        if os.path.exists(p):
            gcommon.parse_ini(p, d)
    return d

rules = merged(['RULES.INI', 'FIRESTRM.INI', 'YRPARITY.INI'])
art = merged(['ART.INI'])
pal_cache = {}
def palette(name):
    if name not in pal_cache:
        d = open(os.path.join(gfx, 'palettes', name), 'rb').read()
        pal_cache[name] = gcommon.pal_from_bytes(d)
    return pal_cache[name]
UNIT = palette('UNITTEM.PAL')

def lit(rgb):
    R, G, B = rgb
    hi, lo = max(rgb), min(rgb)
    white = hi >= 235 and lo >= 200
    colour = hi >= 240 and hi - lo >= 120
    return white or colour

def find_shp(image, theater_letter, newtheater):
    names = [image]
    if newtheater and len(image) > 1:
        names = [image[0] + theater_letter + image[2:]] + names
    for n in names:
        for cat in ('anims', 'buildings'):
            p = os.path.join(gfx, cat, n)
            if os.path.isdir(p):
                for sub in os.listdir(p):
                    if sub.upper() == n.upper() + '.SHP':
                        for raw in os.listdir(os.path.join(p, sub)):
                            if raw.upper().endswith('.SHP') and not raw.lower().startswith('frame'):
                                return os.path.join(p, sub, raw)
    return None

shp_cache = {}
def load(path):
    if path not in shp_cache:
        shp_cache[path] = gcommon.read_shp(open(path, 'rb').read())
    return shp_cache[path]

KEY = re.compile(r'^(Active|Special|Production|PreProduction)Anim(Two|Three|Four)?(Damaged)?$|^PowerUp\dAnim$|^SuperAnim\w*$', re.I)
buildings = []
for f in ['RULES.INI', 'FIRESTRM.INI', 'YRPARITY.INI']:
    d = gcommon.parse_ini(os.path.join(game, f))
    for v in d.get('BuildingTypes', {}).values():
        if v not in buildings:
            buildings.append(v)
rows = []
for b in buildings:
    sec = rules.get(b, {})
    a = art.get(b, {})
    image = a.get('Image', sec.get('Image', b))
    newth = a.get('NewTheater', 'no').lower() in ('yes', 'true', '1')
    for k, v in a.items():
        if not KEY.match(k) or not v:
            continue
        an = art.get(v)
        if an is None:
            continue
        aimg = an.get('Image', v)
        anth = an.get('NewTheater', 'no').lower() in ('yes', 'true', '1')
        for letter, theater in (('T', 'temperate'), ('A', 'snow')):
            path = find_shp(aimg, letter, anth)
            if path is None:
                continue
            W, H, frames = load(path)
            n = len(frames)
            start = int(an.get('Start', 0))
            stages = int(an.get('End', n - start) or (n - start))
            ls, le = int(an.get('LoopStart', 0)), int(an.get('LoopEnd', 0))
            if le <= ls:
                lo, hi = start, start + stages
            else:
                lo, hi = start + ls, start + le
            hi = min(hi, n)
            per = []
            for fi in range(lo, hi):
                f = frames[fi]
                cnt = sum(1 for p in f['pix'] if p)
                litc = sum(1 for p in f['pix'] if p and lit(UNIT[p]))
                per.append((cnt, litc))
            allpix = collections.Counter()
            for fi in range(lo, hi):
                for p in frames[fi]['pix']:
                    if p:
                        allpix[p] += 1
            rows.append(dict(building=b, key=k, anim=v, image=aimg, theater=theater, file=os.path.relpath(path, gfx),
                             frames=[lo, hi], size=[W, H], per=per, top=allpix.most_common(6),
                             rate=an.get('Rate', ''), translucency=an.get('Translucency', ''), alt=an.get('AltPalette', '')))
            break
if out_json:
    json.dump(rows, open(out_json, 'w'), indent=1)
for r in rows:
    tot = [c for c, l in r['per']]
    lits = [l for c, l in r['per']]
    print(f"{r['building']:9s} {r['key']:22s} {r['anim']:12s} {r['theater'][:4]} fr={r['frames'][0]}..{r['frames'][1]-1} px={min(tot)}..{max(tot)} lit={min(lits)}..{max(lits)} top={[ (p,c) for p,c in r['top'][:3]]}")
