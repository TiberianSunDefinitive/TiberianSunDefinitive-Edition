"""icons2119_inventory -- lists every selectable techno type and whether the HUD has a selection icon for it.

Mirrors the engine's lookup (OpenTS code/hud.cpp Cameo_Stem_For_House + Fetch_Cameo, code/techtype.cpp Read_INI):
the art section of a type is its rules Image= (or its id); its icon stem is that section's Cameo= (a building that
undeploys into a vehicle and has no Cameo= of its own shows the vehicle's). The HUD draws Cameos/<STEM>.PNG beside
the exe, else <STEM>.PNG/.PCX/.SHP from the archives; a type with no Cameo= gets the XXICON placeholder.

Sources, in the engine's order: rules = game-folder rules.ini, firestrm.ini, then EXPAND99 YRPARITY.INI, TSPIKE.INI
(Definitive), and the mode overlays DROPSHIP.INI / HTOL.INI; art = SUNFIRST art.ini, stock ARTFS.INI, then the art
sections of YRPARITY.INI, HTOL.INI and the mode overlays.

    py -I icons2119_inventory.py            writes <T>/icons-2119-inventory.json and .md
"""
import json
import os
import pickle
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MOD = os.path.dirname(os.path.dirname(os.path.dirname(HERE))).replace('\\', '/')
sys.path.insert(0, os.path.join(MOD, 'tools'))
from sunpaths import GAME, DEV  # noqa: E402

GSRC = DEV + '/game-src'
GFX = MOD + '/graphics'
T = MOD + '/docs/_triage'
INI_STOCK = MOD + '/tools/mix/ini'
YES = ('y', 't', '1')

RULE_FILES = [GAME + '/rules.ini', GAME + '/firestrm.ini', GSRC + '/EXPAND99/YRPARITY.INI', GSRC + '/EXPAND99/TSPIKE.INI',
              GSRC + '/EXPAND99/DROPSHIP.INI', GSRC + '/EXPAND99/HTOL.INI']
ART_FILES = [GSRC + '/SUNFIRST/art.ini', INI_STOCK + '/EXPAND01.MIX__ARTFS.INI', GSRC + '/EXPAND99/YRPARITY.INI',
             GSRC + '/EXPAND99/DROPSHIP.INI', GSRC + '/EXPAND99/HTOL.INI']
LISTS = [('BuildingTypes', 'building'), ('VehicleTypes', 'vehicle'), ('InfantryTypes', 'infantry'), ('AircraftTypes', 'aircraft')]


def parse(path):
    secs = {}
    cur = None
    for line in open(path, encoding='latin-1'):
        line = line.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('['):
            cur = line[1:line.index(']')] if ']' in line else line[1:]
            secs.setdefault(cur, {})
            continue
        if cur is None or '=' not in line:
            continue
        k, v = line.split('=', 1)
        secs[cur][k.strip()] = v.strip()
    return secs


def merge(files):
    out = {}
    lists = {name: [] for name, _ in LISTS}
    origin = {}
    for f in files:
        secs = parse(f)
        for s, kv in secs.items():
            if s in lists:
                for v in kv.values():
                    if v and v.upper() not in [x.upper() for x in lists[s]]:
                        lists[s].append(v)
                        origin[v.upper()] = os.path.basename(f)
                continue
            out.setdefault(s.upper(), {}).update({k: v for k, v in kv.items()})
    return out, lists, origin


def yes(sec, key, default=False):
    v = sec.get(key)
    if v is None or v == '':
        return default
    return v[:1].lower() in YES


def num(sec, key, default=0):
    try:
        return int(float(sec.get(key, default)))
    except ValueError:
        return default


def main():
    rules, lists, origin = merge(RULE_FILES)
    art, _, _ = merge(ART_FILES)
    index, _ = pickle.load(open(MOD + '/tools/mix/index.pkl', 'rb'))
    sys.path.insert(0, MOD + '/snapshots/pre-buildanim2/tools')
    from mixread import tsid

    loose = {n.upper() for d in (GAME, GSRC + '/PCACHE', GSRC + '/SUNFIRST') for n in os.listdir(d)}
    pngs = {n.upper()[:-4] for n in os.listdir(GAME + '/Cameos') if n.upper().endswith('.PNG')}

    def shp_exists(stem):
        name = stem.upper() + '.SHP'
        return name in loose or tsid(name) in index

    def sprite_of(kind, image):
        image = image.upper()
        cands = {'building': ['buildings'], 'infantry': ['infantry'], 'vehicle': ['voxels', 'units'], 'aircraft': ['voxels', 'units']}[kind]
        for c in cands:
            p = GFX + '/' + c + '/' + image
            if os.path.isdir(p):
                return c + '/' + image
        return ''

    rows = []
    for lst, kind in LISTS:
        for tid in lists[lst]:
            r = rules.get(tid.upper(), {})
            image = (r.get('Image') or tid).upper()
            a = art.get(image, {})
            cameo = a.get('Cameo') or art.get(tid.upper(), {}).get('Cameo', '')
            cameo = cameo.upper()
            if cameo == 'XXICON':
                cameo = ''
            via = ''
            stem = cameo
            if kind == 'building' and r.get('UndeploysInto') and not yes(r, 'ConstructionYard') and not cameo:
                v = rules.get(r['UndeploysInto'].upper(), {})
                vimg = (v.get('Image') or r['UndeploysInto']).upper()
                stem = (art.get(vimg, {}).get('Cameo') or '').upper()
                via = r['UndeploysInto'].upper()
            nod = (a.get('NodCameo') or '').upper()
            has_png = stem in pngs
            has_shp = bool(stem) and shp_exists(stem)
            selectable = yes(r, 'Selectable', True)
            notes = []
            if kind == 'building':
                if r.get('ToOverlay'):
                    selectable = False
                    notes.append('becomes overlay %s when placed' % r['ToOverlay'])
                if r.get('ToTile'):
                    selectable = False
                    notes.append('becomes a tile when placed')
                if yes(r, 'InvisibleInGame'):
                    selectable = False
                    notes.append('InvisibleInGame')
            if yes(r, 'Invisible'):
                notes.append('Invisible=yes')
            tech = kind == 'building' and not yes(r, 'BridgeRepairHut') and yes(r, 'Capturable') and (
                yes(r, 'TechBuilding') or yes(r, 'Hospital') or yes(r, 'Armory') or num(r, 'GrantsVeterancy') > 0
                or num(r, 'ProduceCashAmount') > 0)
            owner = r.get('Owner', '')
            sides = {o.strip().lower() for o in owner.split(',') if o.strip()}
            if tech:
                group = 'tech'
            elif kind == 'building' and yes(r, 'BridgeRepairHut'):
                group = 'neutral'
            elif sides & {'gdi', 'nod'}:
                group = 'side'
            elif tid.upper().startswith(('CA', 'CITY', 'ABAN', 'BBOARD', 'CT')) or 'civilian' in sides:
                group = 'civilian'
            else:
                group = 'neutral'
            if stem and has_png:
                status, reason = 'has_icon', 'Cameos/%s.PNG' % stem
            elif stem and has_shp:
                status, reason = 'classic_only', 'only the original 64x48 %s.SHP, no HD picture' % stem
            elif stem:
                status, reason = 'no_icon', 'art Cameo=%s names a file that does not exist; the HUD shows XXICON' % stem
            else:
                status, reason = 'no_icon', 'no Cameo= in art [%s]; the HUD shows the XXICON placeholder' % image
            rows.append({
                'id': tid.upper(), 'kind': kind, 'group': group, 'name': r.get('Name', ''), 'owner': owner,
                'image': image, 'art_cameo': cameo, 'cameo_via': via, 'stem': stem, 'nod_cameo': nod,
                'has_hd_png': has_png, 'has_shp': has_shp, 'selectable': selectable,
                'techlevel': num(r, 'TechLevel', -1), 'defined_in': origin.get(tid.upper(), ''),
                'sprite': sprite_of(kind, image), 'status': status, 'reason': reason, 'notes': '; '.join(notes),
            })
    return rows


if __name__ == '__main__':
    rows = main()
    out = sys.argv[1] if len(sys.argv) > 1 else T + '/icons-2119-inventory.raw.json'
    json.dump(rows, open(out, 'w'), indent=1)
    from collections import Counter
    print(Counter((r['kind'], r['status'], r['selectable']) for r in rows))
