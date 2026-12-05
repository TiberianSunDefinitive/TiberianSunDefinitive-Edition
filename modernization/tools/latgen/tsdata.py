"""Read stock Tiberian Sun data for the LAT generator tools: files from the MIX archives, tile (TMP) files,
theatre INI files and map tile packs. Read only. Loose files in the game folder win, as in the engine."""
import os, sys, struct, base64, collections
_d = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(_d), 'missions'))
sys.path.insert(0, os.path.dirname(_d))
import mixlib
try:
    from sunpaths import GAME as GAME_DIR
except Exception:
    GAME_DIR = 'C:/Westwood/SUN'

TOP = ['patch.mix', 'expand01.mix', 'maps03.mix', 'MAPS01.MIX', 'MAPS02.MIX', 'multi.mix', 'TIBSUN.MIX',
       'sidecd01.mix', 'sidecd02.mix', 'e01scd01.mix', 'e01scd02.mix']
NESTED = ['LOCAL.MIX', 'CONQUER.MIX', 'CACHE.MIX', 'TEMPERAT.MIX', 'ISOTEMP.MIX', 'TEM.MIX', 'SNOW.MIX',
          'ISOSNOW.MIX', 'SNO.MIX', 'E01SC01.MIX', 'E01SC02.MIX', 'E01VOX01.MIX', 'E01VOX02.MIX',
          'ISOTEM01.MIX', 'ISOSNO01.MIX', 'ISOGEN01.MIX', 'SIDEC01.MIX', 'SIDEC02.MIX', 'GENERIC.MIX', 'ISOGEN.MIX']

_mixes = None


def mixes():
    """Every archive searched, in the engine's priority order, as (label, Mix)."""
    global _mixes
    if _mixes is None:
        out = []
        for f in TOP:
            p = os.path.join(GAME_DIR, f)
            if not os.path.exists(p):
                continue
            try:
                m = mixlib.Mix(p)
            except Exception:
                continue
            out.append((f.upper(), m))
            for n in NESTED:
                if m.has(n):
                    try:
                        out.append((f.upper() + '>' + n, mixlib.Nested(m, n)))
                    except Exception:
                        pass
        _mixes = out
    return _mixes


def read(name, loose=True):
    """The bytes of a game file, or None."""
    if loose:
        p = os.path.join(GAME_DIR, name)
        if os.path.isfile(p):
            return open(p, 'rb').read()
    for _, m in mixes():
        d = m.get(name)
        if d is not None:
            return d
    return None


def where(name):
    return [label for label, m in mixes() if m.has(name)]


def parse_ini(text):
    secs = collections.OrderedDict()
    cur = None
    for raw in text.splitlines():
        line = raw.split(';', 1)[0].strip()
        if not line:
            continue
        if line.startswith('['):
            cur = secs.setdefault(line[1:line.find(']')].strip(), collections.OrderedDict())
        elif cur is not None and '=' in line:
            k, v = line.split('=', 1)
            cur.setdefault(k.strip(), v.strip())
    return secs


class Theatre:
    """The tile sets of a theatre INI in the engine's order: sets[i] = (name, file, count, first tile id)."""

    def __init__(self, ini_name, suffix, text=None):
        if text is None:
            text = read(ini_name).decode('latin1')
        self.ini = parse_ini(text)
        self.suffix = suffix
        self.sets = []
        tid = 0
        n = 0
        while True:
            sec = self.ini.get('TileSet%04d' % n)
            if sec is None or 'TilesInSet' not in sec:
                break
            count = int(sec['TilesInSet'])
            self.sets.append((sec.get('SetName', ''), sec.get('FileName', ''), count, tid))
            tid += count
            n += 1
        self.tile_count = tid
        self.general = self.ini.get('General', {})

    def set_of(self, key):
        v = self.general.get(key)
        return None if v is None else int(v)

    def first_tile(self, key):
        s = self.set_of(key)
        return None if s is None or s < 0 or s >= len(self.sets) else self.sets[s][3]

    def tile_file(self, set_index, k, variant=''):
        return '%s%02d%s.%s' % (self.sets[set_index][1], k + 1, variant, self.suffix)

    def set_index_of_tile(self, tid):
        for i, s in enumerate(self.sets):
            if s[3] <= tid < s[3] + s[2]:
                return i
        return None


TILE_W, TILE_H = 48, 24


def half_span(y):
    if y < 0 or y > 22:
        return 0
    return 2 * (y + 1) if y < 12 else 2 * (23 - y)


def diamond_rows():
    """(y, x0, count) of each row of the 48 x 24 diamond, as the tile file stores it (576 pixels)."""
    return [(y, 24 - half_span(y), 2 * half_span(y)) for y in range(23)]


class Tmp:
    """A Tiberian Sun tile file. cells[i] is None or a dict with the header fields and 'pix' (576 bytes, diamond order)."""

    def __init__(self, data):
        self.data = data
        self.cx, self.cy, self.w, self.h = struct.unpack_from('<4i', data, 0)
        self.cells = []
        for i in range(self.cx * self.cy):
            off, = struct.unpack_from('<I', data, 16 + 4 * i)
            if off == 0:
                self.cells.append(None)
                continue
            x, y, extra_off, z_off, extra_z_off, ex, ey, ew, eh, flags = struct.unpack_from('<9iI', data, off)
            height, tile_type, ramp = struct.unpack_from('<Bbb', data, off + 40)
            low = data[off + 43:off + 46]
            high = data[off + 46:off + 49]
            c = dict(off=off, x=x, y=y, extra_off=extra_off, z_off=z_off, extra_z_off=extra_z_off, ex=ex, ey=ey,
                     ew=ew, eh=eh, flags=flags, height=height, tile_type=tile_type, ramp=ramp, low=low, high=high)
            c['pix'] = data[off + 52:off + 52 + 576]
            c['z'] = data[off + z_off:off + z_off + 576] if (flags & 2) and z_off else None
            if (flags & 1) and extra_off:
                c['extra'] = data[off + extra_off:off + extra_off + ew * eh]
            else:
                c['extra'] = None
            self.cells.append(c)


def diamond_to_rect(pix, fill=None):
    """576 diamond bytes -> 24 rows of 48 values (fill outside the diamond)."""
    out = [[fill] * TILE_W for _ in range(TILE_H)]
    p = 0
    for y, x0, n in diamond_rows():
        for i in range(n):
            out[y][x0 + i] = pix[p + i]
        p += n
    return out


def palette(suffix_name):
    """ISO<theatre>.PAL as 256 (r, g, b), 0 to 255."""
    d = read('ISO%s.PAL' % suffix_name)
    return [(min(d[i * 3] * 4, 255), min(d[i * 3 + 1] * 4, 255), min(d[i * 3 + 2] * 4, 255)) for i in range(256)]


THEATRES = {'TEMPERATE': ('TEMPERAT.INI', 'TEM'), 'SNOW': ('SNOW.INI', 'SNO')}


def theatre(name):
    ini, suf = THEATRES[name.upper()]
    return Theatre(ini, suf)


def lzo1x_decompress(src):
    """LZO1X decompressor (a port of the reference decoder's control flow)."""
    out = bytearray()
    ip = 0

    def copy(pos, n):
        for _ in range(n):
            out.append(out[pos]); pos += 1

    t = src[ip]
    state = 'loop'
    if t > 17:
        ip += 1
        t -= 17
        if t < 4:
            state = 'match_next'
        else:
            out.extend(src[ip:ip + t]); ip += t
            state = 'first_literal_run'
    while True:
        if state == 'loop':
            t = src[ip]; ip += 1
            if t >= 16:
                state = 'match'
                continue
            if t == 0:
                while src[ip] == 0:
                    t += 255; ip += 1
                t += 15 + src[ip]; ip += 1
            out.extend(src[ip:ip + t + 3]); ip += t + 3
            state = 'first_literal_run'
        if state == 'first_literal_run':
            t = src[ip]; ip += 1
            if t >= 16:
                state = 'match'
            else:
                pos = len(out) - (1 + 0x0800) - (t >> 2) - (src[ip] << 2); ip += 1
                copy(pos, 3)
                state = 'match_done'
        if state == 'match':
            if t >= 64:
                pos = len(out) - 1 - ((t >> 2) & 7) - (src[ip] << 3); ip += 1
                copy(pos, (t >> 5) - 1 + 2)
            elif t >= 32:
                t &= 31
                if t == 0:
                    while src[ip] == 0:
                        t += 255; ip += 1
                    t += 31 + src[ip]; ip += 1
                pos = len(out) - 1 - (src[ip] >> 2) - (src[ip + 1] << 6); ip += 2
                copy(pos, t + 2)
            elif t >= 16:
                pos = len(out) - ((t & 8) << 11)
                t &= 7
                if t == 0:
                    while src[ip] == 0:
                        t += 255; ip += 1
                    t += 7 + src[ip]; ip += 1
                pos -= (src[ip] >> 2) + (src[ip + 1] << 6); ip += 2
                if pos == len(out):
                    return bytes(out)
                pos -= 0x4000
                copy(pos, t + 2)
            else:
                pos = len(out) - 1 - (t >> 2) - (src[ip] << 2); ip += 1
                copy(pos, 2)
            state = 'match_done'
        if state == 'match_done':
            t = src[ip - 2] & 3
            if t == 0:
                state = 'loop'
                continue
            state = 'match_next'
        if state == 'match_next':
            out.extend(src[ip:ip + t]); ip += t
            t = src[ip]; ip += 1
            state = 'match'


def map_cells(text):
    """The cells of a map's IsoMapPack5: a list of (x, y, tile, subtile, level). tile is the 32-bit tile number."""
    ini = parse_ini(text)
    sec = ini.get('IsoMapPack5')
    if not sec:
        return None
    b64 = ''.join(sec[k] for k in sorted(sec, key=lambda k: int(k)))
    data = base64.b64decode(b64)
    raw = bytearray()
    ip = 0
    while ip + 4 <= len(data):
        csize, usize = struct.unpack_from('<HH', data, ip); ip += 4
        chunk = lzo1x_decompress(data[ip:ip + csize])
        if len(chunk) != usize:
            raise ValueError('chunk size %d, expected %d' % (len(chunk), usize))
        raw += chunk
        ip += csize
    cells = []
    for i in range(0, len(raw) - 10, 11):
        x, y, tile, sub, level, ice = struct.unpack_from('<hhiBBB', raw, i)
        cells.append((x, y, tile, sub, level))
    return cells
