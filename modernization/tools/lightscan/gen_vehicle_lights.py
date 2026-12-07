# Generates code/vehiclelights_data.h: per type head/tail light placement.
# Vehicles: from each body voxel's bounds. Mechs: one headlamp, no taillights. Infantry/Aircraft: hand lists below.
# Usage: python -I gen_vehicle_lights.py <graphics dir> <out header> [rules.ini firestrm.ini ...]
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import mix_assets

gfx, out, inis = sys.argv[1], sys.argv[2], sys.argv[3:]
L = 6.0   # leptons per voxel (tuning constant)

# Infantry that carry a small helmet or suit lamp (edit freely, then rerun).
INFANTRY_LAMPS = [
    'E1', 'E2', 'E3', 'MEDIC', 'JUMPJET', 'GHOST', 'ENGINEER', 'CYBORG',
    'WEEDGUY', 'CYC2', 'ELCAD', 'CHAMSPY', 'MWMN', 'UMAGON', 'MUTANT',
    'MUTANT3', 'MHIJACK', 'SLAV', 'OXANNA', 'TRATOS', 'HUEY',
]
# Aircraft that carry nose/landing ground wash and wingtip/tail navigation beacons.
AIRCRAFT_LIGHTS = ['FIREHAWK', 'ORCA', 'ORCAB', 'ORCATRAN', 'TRNSPORT', 'APACHE', 'SCRIN', 'DSHP']
# Mechs and other walkers: a single headlamp, no taillights.
MECHS = {'REAPER', 'JUGG', 'MMCH', 'HMEC', 'SMECH', 'DEFENDER'}
# No lights at all.
NO_LIGHTS = {'VISC_SML', 'VISC_LRG', 'GHUNTER', 'NHUNTER', 'JFISH', 'LIMPET'}


def bounds_bytes(d):
    if not d or d[:15] != b'Voxel Animation':
        return None
    nl = struct.unpack_from('<I', d, 20)[0]
    body = struct.unpack_from('<I', d, 28)[0]
    o = 802 + 28 * nl + body
    mat = struct.unpack_from('<12f', d, o + 16)
    mn = struct.unpack_from('<3f', d, o + 64)
    mx = struct.unpack_from('<3f', d, o + 76)
    return mn, mx, (mat[3], mat[7], mat[11]), nl


lib = mix_assets.AssetLibrary(gfx, here=HERE)
lists = {'VehicleTypes': [], 'InfantryTypes': [], 'AircraftTypes': []}
secs = mix_assets.merge_rule_sources(inis, lib, lists=lists)
art = mix_assets.merge_art_sources([], lib)

WALK = '55D141B8'
NO_HEAD, NO_TAIL, ONE_HEAD, ONE_TAIL, NONE, AIRCRAFT = 1, 2, 4, 8, 16, 32
rows = []
for name in lists['VehicleTypes']:
    s = secs.get(name, {})
    image = s.get('Image', art.get(name.upper(), {}).get('Image', name)).upper()
    loco = s.get('Locomotor', '').upper()
    if name in NO_LIGHTS or image.startswith('VIS'):
        rows.append((name, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1.0, NONE, image)); continue
    mech = name in MECHS or WALK in loco
    vd, _hd, _src = lib.find_vxl_hva(image)
    b = bounds_bytes(vd)
    if (not b) or b[3] > 1 or image == 'JEEP':
        if mech:
            rows.append((name, 70, 0, 0, 0, 50, 220, 260, 420, 380, 1.0, ONE_HEAD | NO_TAIL, image))
        else:
            rows.append((name, 100, 50, 100, 55, 55, 300, 280, 560, 420, 1.0, 0, image))
        continue
    mn, mx, t, _n = b
    lo, hi = mn[0] + t[0], mx[0] + t[0]
    half_w = max(abs(mn[1] + t[1]), abs(mx[1] + t[1]))
    length = (hi - lo) * L
    width = 2 * half_w * L
    head_fwd = max(60.0, hi * L * 0.92)
    tail_back = max(60.0, -lo * L * 0.92)
    head_half = half_w * L * 0.62
    tail_half = half_w * L * 0.68
    dot = min(110.0, max(55.0, width * 0.30))
    strength = min(1.25, max(0.75, length / 216.0)) ** 0.5
    flags = 0
    if mech: flags |= ONE_HEAD | NO_TAIL
    if image == 'BIKE': flags |= ONE_HEAD | ONE_TAIL
    if image in ('MONOCAR', 'CARGOCAR'): flags |= NO_HEAD
    p1d = head_fwd + 0.7 * length; p1r = min(520.0, max(240.0, length))
    p2d = head_fwd + 1.6 * length; p2r = min(760.0, max(380.0, 1.5 * length))
    rows.append((name, head_fwd, head_half, tail_back, tail_half, dot, p1d, p1r, p2d, p2r, strength, flags, image))

# Infantry: small single lamp at the head, a short pool ahead, no taillight. Weak.
for name in INFANTRY_LAMPS:
    if name in lists['InfantryTypes'] or name in secs:
        rows.append((name, 30, 0, 0, 0, 28, 110, 150, 0, 0, 0.45, ONE_HEAD | NO_TAIL, 'infantry'))

# Aircraft: nose/wing/tail beacon offsets and landing ground wash from airframe voxel bounds.
for name in AIRCRAFT_LIGHTS:
    if name in lists['AircraftTypes'] or name in secs:
        s = secs.get(name, {})
        image = s.get('Image', art.get(name.upper(), {}).get('Image', name)).upper()
        vd, _hd, _src = lib.find_vxl_hva(image)
        b = bounds_bytes(vd)
        if b and b[3] == 1:
            mn, mx, t, _n = b
            lo, hi = mn[0] + t[0], mx[0] + t[0]
            half_w = max(abs(mn[1] + t[1]), abs(mx[1] + t[1]))
            length = max(140.0, (hi - lo) * L)
            width = max(100.0, 2 * half_w * L)
            head_fwd = max(60.0, hi * L * 0.92)
            tail_back = max(60.0, -lo * L * 0.92)
            head_half = max(32.0, half_w * L * 0.85)
            dot = min(110.0, max(55.0, width * 0.30))
            p1d = head_fwd + 0.55 * length
            p1r = min(460.0, max(240.0, length * 0.95))
            strength = min(1.20, max(0.75, (length / 240.0) ** 0.5))
            rows.append((name, head_fwd, head_half, tail_back, 0, dot, p1d, p1r, 0, 0, strength, ONE_TAIL | AIRCRAFT, image))
        else:
            rows.append((name, 110, 72, 110, 0, 65, 240, 280, 0, 0, 0.90, ONE_TAIL | AIRCRAFT, image))

with open(out, 'w', newline='\n') as f:
    f.write('// Generated by modernization/tools/lightscan/gen_vehicle_lights.py (vehicle voxel bounds, mech, infantry and aircraft lists).\n')
    f.write('// Distances are leptons from the object centre along its facing; do not edit by hand, rerun the script.\n')
    f.write('// Pool2Reach 0 means no second pool.\n#pragma once\n\n')
    f.write('enum { VLF_NO_HEAD = 1, VLF_NO_TAIL = 2, VLF_ONE_HEAD = 4, VLF_ONE_TAIL = 8, VLF_NONE = 16, VLF_AIRCRAFT = 32 };\n\n')
    f.write('struct VehicleLightDef\n{\n\tchar const * Name;\n\tshort HeadFwd, HeadHalf, TailBack, TailHalf, DotReach;\n\tshort Pool1Dist, Pool1Reach, Pool2Dist, Pool2Reach;\n\tfloat Strength;\n\tunsigned char Flags;\n};\n\n')
    f.write('static VehicleLightDef const VehicleLightDefs[] = {\n')
    for r in rows:
        f.write('\t{ "%s", %d, %d, %d, %d, %d, %d, %d, %d, %d, %.2ff, %d },\t// %s\n' % (r[0], *[int(round(v)) for v in r[1:10]], r[10], r[11], r[12]))
    f.write('};\n')
print(len(rows), 'entries;', len(lists['VehicleTypes']), 'vehicles,', len(lists['InfantryTypes']), 'infantry,', len(lists['AircraftTypes']), 'aircraft in rules')
