# Turns structure_light_survey.py's json into the audit table (lights-1243): one row per light of every structure.
# Usage: py -I survey_to_md.py <survey.json> <worktree code dir> <out.md>
import sys, json, re, collections

src, code, out = sys.argv[1:4]
rows = json.load(open(src))
HAND = collections.defaultdict(list)
for m in re.finditer(r'\{\s*"(\w+)"\s*,\s*(-?\d+)\s*,\s*(-?\d+)', open(code + '/structlamps_data.h').read()):
    HAND[m.group(1).upper()].append((int(m.group(2)), int(m.group(3))))
CRASH = {'CACRSH01', 'CACRSH02', 'CACRSH03', 'CACRSH04', 'CACRSH05', 'UFO', 'C_KODIAK', 'GAKODK'}

KIND_TXT = {'none': 'no light', 'pulse': 'status dot', 'blink': 'blink', 'chase': 'chase'}


def ov_cells(o, crash):
    new, old = o['new'], o['old']
    if old['kind'] == 'none' and new['kind'] == 'none':
        return None
    emissive = 'whole sprite (frames of %d px or fewer)' % o['opaque_max'] if o['opaque_max'] <= 400 else 'pixels baked in STRUCT.MATP only (largest frame %d px)' % o['opaque_max']
    k = new['kind']
    if crash:
        return ('%s: %s' % (o['anim'], KIND_TXT[k]), 'yes', emissive, 'no (crash asset)', 'no (crash asset)', 'drawn, no light')
    casts = 'yes, small coloured light' if k in ('blink', 'chase') else 'no (status dot)'
    if k == 'blink':
        step = 'yes: light and flare follow the lit and dark frames'
    elif k == 'chase':
        step = 'yes: flares follow the frames, light eases with the lit pixel share'
    else:
        step = 'flare follows the frames'
    return ('%s: %s, %d lit / %d dark frames' % (o['anim'], KIND_TXT[k], new['lit'], new['dark']), 'yes', emissive, casts, 'yes', step)


def before_text(o):
    old, new = o['old'], o['new']
    if old['kind'] == new['kind'] and old['lit'] == new['lit']:
        return 'same before'
    if old['kind'] == 'none':
        return 'NOT found before'
    return 'found before only in %d of %d lit frames (%s)' % (old['lit'], new['lit'], KIND_TXT[old['kind']])


lines = []
lines.append('| Structure | Light | (a) detected | (b) emissive | (c) casts light | (d) flare | (e) blinks with the art | Before this task, and why |')
lines.append('|---|---|---|---|---|---|---|---|')
summary = collections.Counter()
missed = []
for r in rows:
    name = '%s %s (%s)' % (r['id'], r['name'], r['image'])
    crash = r['id'].upper() in CRASH
    n0 = len(lines)
    if r['body']:
        if crash:
            lines.append('| %s | body lamps: %d normal / %s damaged | yes | baked pixels %s | no (crash asset) | no (crash asset) | n/a | emissive stays, flare removed by this task |' % (name, r['body'], r['dmg'] if r['dmg'] is not None else '-', r['emissive'] or 0))
        else:
            lines.append('| %s | body lamps: %d normal / %s damaged | yes | %s | yes (up to 4 lamp lights per building) | yes | steady; wavers when damaged | same before |' % (name, r['body'], r['dmg'] if r['dmg'] is not None else '-', 'baked pixels %d (frame 0)' % (r['emissive'] or 0)))
    elif r['emissive']:
        if crash:
            lines.append('| %s | baked glow pixels only (%d) | n/a | yes | no (crash asset) | no (crash asset) | n/a | emissive stays |' % (name, r['emissive']))
        else:
            lines.append('| %s | baked glow pixels only (%d) | via emissive map clusters | yes | faint halo lamp | faint | n/a | same before |' % (name, r['emissive']))
    if r['id'].upper() in HAND or r['image'].upper() in HAND:
        lines.append('| %s | hand placed lamp (no lit pixels in the art) | by data | no | yes | yes | steady | same before (hand list: a true exception) |' % name)
    for c in r['cycle']:
        lines.append('| %s | body frame cycling %s=%d,%d,%d | frames scanned one by one | per frame | by the lamps of the current frame | yes | yes, by the body frame | same before; house colour flash in these frames: %d px, %d lamps |' % (name, c['key'], c['start'], c['count'], c['rate'], r['body_flash'], r['body_flash_lamps']))
    for o in r['overlays']:
        if not o['declared']:
            lines.append('| %s | %s=%s: art present (%s) | n/a | n/a | n/a | n/a | n/a | **not an animation type** (missing from [Animations] of RULES, FIRESTRM, YRPARITY and without an ART.INI section), so the game never creates it. The art flashes a lamp: %s lit frames of %d (new rules) |' % (name, o['key'], o['anim'], o.get('shp', 'no art'), o['new']['lit'] if 'new' in o else '?', o['frames'][1] - o['frames'][0] + 1 if 'frames' in o else 0))
            missed.append((r['id'], o['anim'], 'animation type does not exist'))
            continue
        if 'old' not in o:
            lines.append('| %s | %s=%s: no SHP in the export | n/a | n/a | n/a | n/a | n/a | art not available to the survey |' % (name, o['key'], o['anim']))
            continue
        cells = ov_cells(o, crash)
        if cells is None:
            lines.append('| %s | %s: no light pixels (machinery, smoke or construction art) | no | n/a | no | no | n/a | same before |' % (name, o['anim']))
            continue
        bt = before_text(o)
        why = ''
        if bt != 'same before':
            why = ': the lamp is drawn in the house colour ramp (palette 16..31) and flashes %d px over the loop; the 1202 rules took house colour as paint' % o['new']['flash']
            missed.append((r['id'], o['anim'], 'house colour flash (%d px)' % o['new']['flash']))
        elif o['glow']:
            why = ' (listed glow override %d)' % o['glow']
        elif o['new']['flash'] and not crash:
            why = ' (house colour flash %d px is part of it)' % o['new']['flash']
        lines.append('| %s | %s | %s | %s | %s | %s | %s | %s%s |' % ((name,) + cells + (bt, why)))
        summary[o['new']['kind']] += 1
    for x in r['raw']:
        if not x.get('shp'):
            lines.append('| %s | %s=%s: no SHP in the export | n/a | n/a | n/a | n/a | n/a | art not available (Z-order overlay, no light) |' % (name, x['key'], x['shape']))
            continue
        if x['new_lamps'] or x['old_lamps']:
            if x['key'] == 'DeployingAnim':
                lines.append('| %s | %s=%s (replaces the body while unloading): %d lamp finds over its frames | yes | yes | not drawn (the body lamps stay) | not drawn | n/a | **not scanned before**: building code draws it, not an overlay animation. Still not scanned: it stands in for the body frame |' % (name, x['key'], x['shape'], x['new_lamps']))
                missed.append((r['id'], x['shape'], 'raw shape, replaces body (not scanned)'))
            else:
                lines.append('| %s | %s=%s: %d lamp finds over its frames | yes | by lamp pixels | no light (flare only) | yes, while unloading | follows the drawn frame | **not scanned before**: building code draws it (while the factory unloads), not an overlay animation; scanned now |' % (name, x['key'], x['shape'], x['new_lamps']))
                missed.append((r['id'], x['shape'], 'raw shape drawn by building code'))
        else:
            lines.append('| %s | %s=%s: no light pixels | no | n/a | no | no | n/a | same before |' % (name, x['key'], x['shape']))
    if len(lines) == n0:
        lines.append('| %s | none: no lamp, glow, overlay or lit pixel in the art | no | no | no | no | n/a | same before |' % name)
open(out, 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print(len(rows), 'structures,', len(lines) - 2, 'rows;', dict(summary))
json.dump(missed, open(out + '.missed.json', 'w'))
