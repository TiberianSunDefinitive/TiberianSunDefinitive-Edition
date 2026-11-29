"""Plain Tiberian Sun MIX writer, reader check and stock-id collision check.

The format written is the plain one the engine reads (mixfile.cpp, MixFileClass constructor): no encryption,
no digest.

    u32 flags = 0
    u16 count
    u32 data size
    count x (i32 id, u32 offset, u32 size)      sorted by id as a SIGNED 32-bit integer (the engine's
                                                 binary search compares `int CRC`, mixfile.h)
    data (offsets are relative to the start of the data)

A MIX stores only the hash of a name, so every archive also gets `<archive>.names.json` (name, id, size, sha256).
The id is the CRC-32 of the upper-cased name padded the way the stock files are (mix_id, equal to the one in
tools/missions/mixlib.py, which the unit check compares).

Commands (py -I write_mix.py ...):
    build  <recipe.json>                     write the archives named in the recipe, then check each one
    check  <archive> [--stock <game dir>]    read the archive back with mixlib.Mix and compare every member
                                             with its source (names.json) by bytes and SHA-256; with --stock
                                             also compare every id with the ids of the stock archives

Recipe (JSON):
    {"out_dir": "...", "stock_dir": "...",             stock_dir is optional: the collision check
     "allow_override": ["NAME", ...],                  names that may share an id with a stock file
     "archives": [{"name": "PCACHE.MIX",
                   "entries": [{"name": "AIRPICON.SHP", "src": "C:/.../AIRPICON.SHP"}, ...]}]}

Entry names are stored exactly as written (the engine hashes the name as the code spells it, so a backslash
path such as Speech\\EVA\\X.wav must be given with backslashes).
"""
import hashlib
import json
import os
import struct
import sys
import zlib

MAX_ENTRIES = 65535
MAX_DATA = 0x7FFFFFFF


def mix_id(name):
    """Unsigned 32-bit id of a name (same function as tools/missions/mixlib.py:mix_id)."""
    name = name.upper()
    n = len(name)
    a = n >> 2 << 2
    if n & 3:
        name += chr(n - a)
        name += name[a] * (3 - (n & 3))
    return zlib.crc32(name.encode('latin1')) & 0xffffffff


def signed(i):
    return i - 0x100000000 if i & 0x80000000 else i


def sha256_bytes(b):
    return hashlib.sha256(b).hexdigest()


def write_mix(out_path, entries):
    """entries: list of (name, source path). Returns the manifest (list of dicts). Raises on a duplicate id."""
    seen = {}
    items = []
    for name, src in entries:
        i = mix_id(name)
        if i in seen:
            raise ValueError('duplicate id %08x: %r and %r' % (i, seen[i], name))
        seen[i] = name
        with open(src, 'rb') as f:
            data = f.read()
        items.append((signed(i), i, name, data))
    if len(items) > MAX_ENTRIES:
        raise ValueError('too many entries: %d' % len(items))
    items.sort(key=lambda t: t[0])
    total = sum(len(t[3]) for t in items)
    if total > MAX_DATA:
        raise ValueError('archive data over 2 GB')
    table = []
    off = 0
    for s, i, name, data in items:
        table.append(struct.pack('<iII', s, off, len(data)))
        off += len(data)
    tmp = out_path + '.tmp'
    with open(tmp, 'wb') as f:
        f.write(struct.pack('<IHI', 0, len(items), total))
        f.write(b''.join(table))
        for s, i, name, data in items:
            f.write(data)
    os.replace(tmp, out_path)
    manifest = [{'name': name, 'id': '%08x' % i, 'size': len(data), 'sha256': sha256_bytes(data)}
                for s, i, name, data in items]
    with open(out_path + '.names.json', 'w') as f:
        json.dump({'archive': os.path.basename(out_path), 'count': len(items), 'data_bytes': total,
                   'entries': manifest}, f, indent=1)
    return manifest


# ---- stock id table (header-only walk of the stock archives, nested ones included) -------------------------

def _mixlib():
    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(os.path.dirname(here), 'missions'))
    import mixlib
    return mixlib


def _table(data, ml):
    """Parse a TS MIX held in `data` (bytes, may be only a prefix). Returns (entries dict id->(abs offset, size), body_end) or None."""
    n = len(data)
    if n < 10:
        return None
    flags, = struct.unpack_from('<I', data, 0)
    try:
        if flags in (0, 0x10000):
            count, size = struct.unpack_from('<HI', data, 4)
            if 10 + 12 * count > n:
                return None
            hdr = data[4:10 + 12 * count]
            body = 10 + 12 * count
        elif flags in (0x20000, 0x30000):
            from Crypto.Cipher import Blowfish
            ks = data[4:84]
            key = b''
            for k in range(0, 80, 40):
                key += pow(int.from_bytes(ks[k:k + 40], 'little'), ml._E, ml._N).to_bytes(39, 'little')
            bf = Blowfish.new(key[:56], Blowfish.MODE_ECB)
            count, size = struct.unpack_from('<HI', bf.decrypt(data[84:92]), 0)
            padded = (6 + 12 * count + 7) & ~7
            if 84 + padded > n:
                return None
            hdr = bf.decrypt(data[84:84 + padded])
            body = 84 + padded
        else:
            return None
    except Exception:
        return None
    if count == 0 or count > 30000:
        return None
    ents = {}
    for k in range(count):
        i, off, sz = struct.unpack_from('<III', hdr, 6 + 12 * k)
        if off + sz > size:
            return None
        ents[i] = (body + off, sz)
    return ents, body + size


def stock_ids(game_dir, skip=()):
    """Return {id: [archive path, ...]} for every stock MIX in game_dir (top level), nested MIX files included."""
    ml = _mixlib()
    out = {}

    def add(i, where):
        out.setdefault(i, []).append(where)

    def walk(label, data, fsize_check):
        t = _table(data, ml)
        if t is None:
            return False
        ents, end = t
        if fsize_check is not None and not (fsize_check - 24 <= end <= fsize_check + 24):
            return False
        for i, (off, sz) in ents.items():
            add(i, label)
            if sz >= 64 and data[off:off + 4] in (b'\x00\x00\x00\x00', b'\x00\x00\x02\x00', b'\x00\x00\x01\x00', b'\x00\x00\x03\x00'):
                sub = data[off:off + sz]
                if _table(sub, ml) is not None:
                    walk(label + '>%08x' % i, sub, sz)
        return True

    for fn in sorted(os.listdir(game_dir)):
        if not fn.lower().endswith('.mix') or fn.upper() in skip:
            continue
        p = os.path.join(game_dir, fn)
        if not os.path.isfile(p):
            continue
        size = os.path.getsize(p)
        if size > 400 * 1024 * 1024:
            # movie archives: read the header only (the entries are VQA, never nested archives)
            with open(p, 'rb') as f:
                head = f.read(10 + 12 * 30000 + 8)
            t = _table(head, ml)
            if t:
                for i in t[0]:
                    add(i, fn)
            continue
        with open(p, 'rb') as f:
            data = f.read()
        walk(fn, data, size)
    return out


def collisions(names, stock):
    """names: iterable of entry names. Returns {name: [stock archive labels]} for names whose id exists in the stock set."""
    res = {}
    for n in names:
        i = mix_id(n)
        if i in stock:
            res[n] = stock[i]
    return res


# ---- reading back --------------------------------------------------------------------------------------------

def check_archive(path, sources=None):
    """Read `path` back with mixlib.Mix and compare each member with names.json (sha256) and, when `sources` maps
    name -> source path, with the source bytes. Returns a list of problems (empty = all fine)."""
    ml = _mixlib()
    problems = []
    meta = json.load(open(path + '.names.json'))
    m = ml.Mix(path)
    if m.count != meta['count']:
        problems.append('count %d != %d' % (m.count, meta['count']))
    ids = sorted(m.entries, key=signed)
    if ids != list(m.entries):
        problems.append('entries are not stored in signed-id order')
    for e in meta['entries']:
        got = m.get(e['name'])
        if got is None:
            problems.append('missing ' + e['name'])
            continue
        if sha256_bytes(got) != e['sha256'] or len(got) != e['size']:
            problems.append('hash differs ' + e['name'])
        if sources is not None:
            with open(sources[e['name']], 'rb') as f:
                if f.read() != got:
                    problems.append('bytes differ from source ' + e['name'])
    return problems


def build(recipe_path):
    r = json.load(open(recipe_path))
    out_dir = r['out_dir']
    os.makedirs(out_dir, exist_ok=True)
    allow = set(n.upper() for n in r.get('allow_override', []))
    stock = stock_ids(r['stock_dir']) if r.get('stock_dir') else None
    bad = 0
    for a in r['archives']:
        entries = [(e['name'], e['src']) for e in a['entries']]
        out = os.path.join(out_dir, a['name'])
        write_mix(out, entries)
        probs = check_archive(out, {n: s for n, s in entries})
        coll = collisions([n for n, _ in entries], stock) if stock is not None else {}
        unexpected = {n: w for n, w in coll.items() if n.upper() not in allow}
        print('%s: %d entries, %d data bytes, read-back problems %d, stock id collisions %d (unexpected %d)' % (
            a['name'], len(entries), os.path.getsize(out), len(probs), len(coll), len(unexpected)))
        for p in probs:
            print('  PROBLEM', p)
        for n, w in coll.items():
            print('  %s %s -> %s' % ('UNEXPECTED' if n.upper() not in allow else 'override', n, ', '.join(w)))
        bad += len(probs) + len(unexpected)
    return 1 if bad else 0


def main(argv):
    if len(argv) >= 3 and argv[1] == 'build':
        return build(argv[2])
    if len(argv) >= 3 and argv[1] == 'check':
        probs = check_archive(argv[2])
        print('problems:', len(probs))
        for p in probs:
            print(' ', p)
        if '--stock' in argv:
            meta = json.load(open(argv[2] + '.names.json'))
            coll = collisions([e['name'] for e in meta['entries']], stock_ids(argv[argv.index('--stock') + 1]))
            for n, w in coll.items():
                print('collision', n, w)
        return 1 if probs else 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
