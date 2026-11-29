import re, sys
path = sys.argv[1]
secs = {}
cur = None
for line in open(path, encoding='latin-1'):
    line = line.split(';')[0].strip()
    if not line: continue
    m = re.match(r'\[(.+?)\]', line)
    if m:
        cur = m.group(1); secs.setdefault(cur, {}); continue
    if cur and '=' in line:
        k, v = line.split('=', 1); secs[cur].setdefault(k.strip(), v.strip())
vt = secs.get('VehicleTypes', {})
names = list(vt.values())
for n in names:
    s = secs.get(n, {})
    print(n, '| image', s.get('Image', n), '| loco', s.get('Locomotor', ''), '| speed', s.get('SpeedType', s.get('Speed', '')), '| organic', s.get('Organic', ''), '| naval', s.get('Naval', ''), '| turret', s.get('Turret', ''), '| cloak', s.get('Cloakable',''), '| harvest', s.get('Harvester',''), '| size', s.get('Size',''), '| dim', s.get('Dimensions',''))
