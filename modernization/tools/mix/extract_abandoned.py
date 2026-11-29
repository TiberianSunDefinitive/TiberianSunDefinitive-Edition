"""Extract one raw file from a game archive for the abandoned-asset sweep (read only on the game).

Usage:
  py -I extract_abandoned.py <container> <id-or-name> [--out DIR] [--as NAME]
  py -I extract_abandoned.py --find <id-or-name>          (list every container that holds it)

<container>  a container path as written in mix_index.json, e.g. TIBSUN.MIX/LOCAL.MIX,
             EXPAND01.MIX/ECACHE01.MIX, SIDECD01.MIX. "auto" picks the copy the game reads
             (the first record that is not overridden), else the first holder.
<id-or-name> an 8-digit hex id (F4F38B70, 0xF4F38B70) or a file name (1TNK.VXL).

The default output folder is modernization/assets/abandoned/_extracted/<container with / -> __>/.
The file is named after the resolved name, else <ID>.<type>. Output outside
modernization/assets/abandoned is refused, so nothing can land in the game folders.
The archive is read through mix_index.json offsets when the index exists, and by walking the
archive headers otherwise; the bytes are checked against the index sha1 when one is recorded.
"""
import argparse, hashlib, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import abandoned_lib as L

ROOT = r'C:\Westwood\SUN'
ALLOWED = os.path.normcase(os.path.abspath(os.path.join(ROOT, r'modernization\assets\abandoned')))
INDEX = os.path.join(ALLOWED, '_index', 'mix_index.json')
EXT = {'SHP': 'shp', 'VXL': 'vxl', 'HVA': 'hva', 'AUD': 'aud', 'WAV': 'wav', 'PAL': 'pal', 'TMP': 'tmp',
       'PCX': 'pcx', 'VQA': 'vqa', 'FNT': 'fnt', 'INI': 'ini', 'MAP': 'map', 'TEXT': 'txt', 'MIX': 'mix'}


def parse_id(s):
    t = s.strip().upper()
    if t.startswith('0X'):
        t = t[2:]
    if len(t) == 8 and all(c in '0123456789ABCDEF' for c in t) and '.' not in s:
        return int(t, 16), None
    return L.tsid(s), s.upper()


_records = None
def records():
    global _records
    if _records is None:
        _records = json.load(open(INDEX))['records'] if os.path.exists(INDEX) else []
    return _records


def find(fid):
    return [r for r in records() if int(r['id'], 16) == fid]


def read_by_walk(container, fid):
    top = container.split('/')[0]
    path = None
    for f in os.listdir(ROOT):
        if f.upper() == top:
            path = os.path.join(ROOT, f)
    if not path:
        raise SystemExit('no top-level archive ' + top)
    known = {L.tsid(n): n for n in ('LOCAL.MIX CACHE.MIX CONQUER.MIX ISOSNOW.MIX ISOTEMP.MIX SNOW.MIX TEMPERAT.MIX SNO.MIX '
                                    'TEM.MIX SOUNDS.MIX SOUNDS01.MIX SPEECH01.MIX SPEECH02.MIX SIDEC01.MIX SIDEC02.MIX '
                                    'SIDENC01.MIX SIDENC02.MIX ECACHE01.MIX E01VOX01.MIX E01VOX02.MIX E01SC01.MIX '
                                    'E01SC02.MIX GMENU.MIX').split()}
    cs, srcs = L.walk_archives(ROOT, [os.path.basename(path)], known)
    for c, topf, ents, kind in cs:
        if c.upper() == container.upper() and fid in ents:
            off, size = ents[fid]
            return L.Src(topf).read(off, size), None
    raise SystemExit('id %08X not found in %s' % (fid, container))


def extract(container, ident, out=None, as_name=None, quiet=False):
    fid, given = parse_id(ident)
    cands = find(fid)
    rec = None
    if container.lower() == 'auto':
        rec = next((r for r in cands if not r.get('overridden_by')), cands[0] if cands else None)
        if rec is None:
            raise SystemExit('id %08X is not in the index' % fid)
        container = rec['container']
    else:
        rec = next((r for r in cands if r['container'].upper() == container.upper()), None)
    if rec:
        data = L.Src(os.path.join(ROOT, rec['top_file'])).read(rec['offset'], rec['size'])
        sha = rec.get('sha1')
        if sha and not sha.startswith('head:') and hashlib.sha1(data).hexdigest() != sha:
            raise SystemExit('sha1 mismatch for %s %08X: the archive changed since the index was built' % (container, fid))
    else:
        data, sha = read_by_walk(container, fid)
    name = as_name or (rec and rec.get('name')) or given or ('%08X.%s' % (fid, EXT.get(rec['type'] if rec else '', 'bin')))
    outdir = out or os.path.join(ALLOWED, '_extracted', container.replace('/', '__'))
    outdir = os.path.abspath(outdir)
    if not os.path.normcase(outdir).startswith(ALLOWED):
        raise SystemExit('refusing to write outside %s' % ALLOWED)
    os.makedirs(outdir, exist_ok=True)
    dest = os.path.join(outdir, name)
    with open(dest, 'wb') as f:
        f.write(data)
    if not quiet:
        print('%s %08X -> %s (%d bytes)' % (container, fid, dest, len(data)))
    return dest


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('container', nargs='?')
    ap.add_argument('ident', nargs='?')
    ap.add_argument('--out')
    ap.add_argument('--as', dest='as_name')
    ap.add_argument('--find')
    a = ap.parse_args()
    if a.find:
        fid, _ = parse_id(a.find)
        for r in find(fid):
            print('%-32s %08X %-16s %-5s %9d used=%s overridden_by=%s' % (r['container'], fid, r.get('name'), r['type'],
                                                                      r['size'], r.get('used'), r.get('overridden_by')))
        return
    if not (a.container and a.ident):
        ap.error('container and id-or-name are required')
    extract(a.container, a.ident, a.out, a.as_name)


if __name__ == '__main__':
    main()
