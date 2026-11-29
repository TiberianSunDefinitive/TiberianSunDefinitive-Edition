"""Frame sheets, previews and frame comparison for the abandoned infantry sweep (read only on the game).

Usage:
  py -I infantry_abandoned_sheets.py sheet <shp> <out_dir> [--seq E1Sequence] [--pal UNITTEM.PAL] [--title T]
      writes <out_dir>/<stem>_sheet.png (every body frame, shadow composited, labelled by sequence)
      and <out_dir>/<stem>_preview.png (ready x8, one walk cycle, idle, both deaths, fire)
  py -I infantry_abandoned_sheets.py compare <shp>
      compares every body frame with every shipped 61x61 infantry SHP in the index and prints
      the best match per sprite (identical frames, mean pixel agreement).
  py -I infantry_abandoned_sheets.py aud2wav <aud> <wav>
      decodes a Westwood IMA AUD (codec 99) to a WAV preview.

Archive bytes are read through mix_index.json offsets. Output is refused outside
modernization/assets/abandoned.
"""
import argparse, json, os, struct, sys, wave
from PIL import Image, ImageDraw

ROOT = r'C:\Westwood\SUN'
ALLOWED = os.path.normcase(os.path.abspath(os.path.join(ROOT, r'modernization\assets\abandoned')))
INDEX = os.path.join(ALLOWED, '_index', 'mix_index.json')
INI = os.path.join(ROOT, r'modernization\tools\mix\ini\EXPAND01.MIX__ART.INI')
REF = os.path.join(ALLOWED, 'infantry', '_ref')

SEQ_ORDER = ['Ready', 'Walk', 'Idle1', 'Idle2', 'Prone', 'Crawl', 'Die1', 'Die2', 'FireUp', 'FireProne',
             'Down', 'Up', 'Fly', 'Hover', 'FireFly', 'Tumble']


def guard(path):
    p = os.path.normcase(os.path.abspath(path))
    if not p.startswith(ALLOWED + os.sep):
        raise SystemExit('refused: output outside ' + ALLOWED)
    return path


def records():
    return json.load(open(INDEX))['records']


def read_record(r):
    top = None
    for f in os.listdir(ROOT):
        if f.lower() == r['top_file'].lower():
            top = os.path.join(ROOT, f)
    with open(top, 'rb') as fh:
        fh.seek(r['offset'])
        return fh.read(r['size'])


def load_pal(name='UNITTEM.PAL'):
    p = name if os.path.exists(name) else os.path.join(REF, name)
    d = open(p, 'rb').read()
    return [(d[i * 3] * 255 // 63, d[i * 3 + 1] * 255 // 63, d[i * 3 + 2] * 255 // 63) for i in range(256)]


def read_shp(d):
    z, W, H, n = struct.unpack_from('<4H', d, 0)
    frames = []
    for i in range(n):
        x, y, w, h, flags, r, g, b, a, res, off = struct.unpack_from('<4HI4BII', d, 8 + i * 24)
        pix = bytearray(w * h)
        if w and h and off:
            if flags & 2:
                p = off
                for row in range(h):
                    ln = struct.unpack_from('<H', d, p)[0]
                    q, end, col = p + 2, p + ln, 0
                    while q < end and col < w:
                        v = d[q]; q += 1
                        if v == 0:
                            col += d[q]; q += 1
                        else:
                            pix[row * w + col] = v; col += 1
                    p = end
            else:
                pix[:] = d[off:off + w * h]
        frames.append(dict(x=x, y=y, w=w, h=h, pix=pix))
    return W, H, frames


def canvas_index(W, H, f):
    c = bytearray(W * H)
    for row in range(f['h']):
        for col in range(f['w']):
            v = f['pix'][row * f['w'] + col]
            if v:
                X, Y = f['x'] + col, f['y'] + row
                if 0 <= X < W and 0 <= Y < H:
                    c[Y * W + X] = v
    return c


def frame_rgba(W, H, frames, i, pal, shadow=True):
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    half = len(frames) // 2
    px = im.load()
    if shadow and i + half < len(frames):
        s = canvas_index(W, H, frames[i + half])
        for k, v in enumerate(s):
            if v:
                px[k % W, k // W] = (0, 0, 0, 110)
    b = canvas_index(W, H, frames[i])
    for k, v in enumerate(b):
        if v:
            r, g, bb = pal[v]
            px[k % W, k // W] = (r, g, bb, 255)
    return im


def parse_seq(name):
    seq, cur = {}, None
    for raw in open(INI, encoding='latin-1'):
        line = raw.split(';')[0].strip()
        if line.startswith('['):
            cur = line[1:line.index(']')]
            continue
        if cur == name and '=' in line:
            k, v = [t.strip() for t in line.split('=', 1)]
            p = [t.strip() for t in v.split(',')]
            if len(p) >= 3 and p[0].isdigit():
                seq[k] = (int(p[0]), int(p[1]), int(p[2]))
    return seq


def labels_for(seq, body):
    lab = {}
    for act in SEQ_ORDER:
        if act not in seq:
            continue
        s, c, j = seq[act]
        if c <= 0 or (act in ('Die3', 'Die4', 'Die5')):
            continue
        idxs = [s + k for k in range(c)] if j == 0 else [s + f * j + k for f in range(8) for k in range(c)]
        for x in idxs:
            if 0 <= x < body:
                lab.setdefault(x, act)
    return lab


COLORS = {'Ready': (100, 200, 255), 'Walk': (100, 230, 140), 'Idle1': (200, 170, 255), 'Idle2': (180, 140, 255),
          'Prone': (255, 200, 100), 'Crawl': (255, 175, 80), 'Die1': (255, 95, 95), 'Die2': (235, 70, 110),
          'FireUp': (255, 235, 90), 'FireProne': (255, 140, 60), 'Down': (140, 210, 210), 'Up': (140, 230, 230)}


def make_sheet(path, out_dir, seq_name, pal_name, title, cols=24, scale=2):
    d = open(path, 'rb').read()
    W, H, frames = read_shp(d)
    pal = load_pal(pal_name)
    body = len(frames) // 2
    seq = parse_seq(seq_name)
    lab = labels_for(seq, body)
    cw, ch = W * scale + 4, H * scale + 14
    rows = (body + cols - 1) // cols
    head = 30
    sh = Image.new('RGB', (cols * cw, head + rows * ch), (40, 44, 52))
    dr = ImageDraw.Draw(sh)
    dr.text((4, 4), '%s  %dx%d  %d frames (%d body + %d shadow)  %s  palette %s' % (
        title, W, H, len(frames), body, len(frames) - body, seq_name, pal_name), fill=(255, 255, 255))
    x0 = 4
    for act in SEQ_ORDER:
        if act in COLORS and act in seq and seq[act][1] > 0:
            dr.rectangle([x0, 18, x0 + 8, 26], fill=COLORS[act]); dr.text((x0 + 11, 16), act, fill=(220, 220, 220))
            x0 += 14 + 7 * len(act)
    for i in range(body):
        x, y = (i % cols) * cw, head + (i // cols) * ch
        t = frame_rgba(W, H, frames, i, pal).resize((W * scale, H * scale), Image.NEAREST)
        sh.paste(t, (x + 2, y + 12), t)
        col = COLORS.get(lab.get(i), (120, 120, 120))
        dr.rectangle([x + 1, y + 1, x + cw - 2, y + 10], fill=tuple(c // 3 for c in col))
        dr.text((x + 3, y), '%d %s' % (i, lab.get(i, '-')), fill=col)
    stem = os.path.splitext(os.path.basename(path))[0]
    out1 = guard(os.path.join(out_dir, stem + '_sheet.png'))
    sh.save(out1)
    # preview: ready 8 facings / walk facing 0 / idle1 / die1 / die2 / fireup facing 0, at 3x
    rows_spec = []
    def rng(act, facing=0):
        if act not in seq: return []
        s, c, j = seq[act]
        return [s + k for k in range(c)] if j == 0 else [s + facing * j + k for k in range(c)]
    rows_spec.append(('Ready (8 facings)', [seq['Ready'][0] + f * seq['Ready'][2] for f in range(8)] if 'Ready' in seq else []))
    for act in ('Walk', 'Crawl', 'FireUp', 'Idle1', 'Die1', 'Die2'):
        rows_spec.append((act, rng(act, 2 if act in ('Walk', 'Crawl', 'FireUp') else 0)))
    sc = 3
    pw = 16 * (W * sc) // 2
    ph = sum(((len(r) + 7) // 8) * (H * sc // 1) + 14 for _, r in rows_spec) + 24
    pv = Image.new('RGB', (8 * W * sc // 1 + 8, ph), (40, 44, 52))
    dp = ImageDraw.Draw(pv)
    dp.text((4, 4), title, fill=(255, 255, 255))
    y = 22
    for name, idxs in rows_spec:
        dp.text((4, y), name, fill=COLORS.get(name.split()[0], (220, 220, 220)))
        y += 12
        for k, i in enumerate(idxs):
            t = frame_rgba(W, H, frames, i, pal).resize((W * sc, H * sc), Image.NEAREST)
            pv.paste(t, (4 + (k % 8) * W * sc, y + (k // 8) * H * sc), t)
        y += ((len(idxs) + 7) // 8) * H * sc + 2
    out2 = guard(os.path.join(out_dir, stem + '_preview.png'))
    pv.save(out2)
    print(out1); print(out2)


def compare(path):
    W, H, fr = read_shp(open(path, 'rb').read())
    a = [canvas_index(W, H, f) for f in fr]
    res = []
    for r in records():
        if r['type'] != 'SHP' or r['info'].get('width') != W or r['info'].get('height') != H:
            continue
        if r['info']['frames'] < 200 or r.get('overridden_by'):
            continue
        W2, H2, fr2 = read_shp(read_record(r))
        n = min(len(fr), len(fr2)) // 2
        same = 0; agree = 0.0; shape = 0.0
        for i in range(n):
            b = canvas_index(W2, H2, fr2[i])
            if b == a[i]:
                same += 1
            tot = sum(1 for k in range(W * H) if a[i][k] or b[k])
            if tot:
                agree += sum(1 for k in range(W * H) if (a[i][k] or b[k]) and a[i][k] == b[k]) / tot
                shape += sum(1 for k in range(W * H) if a[i][k] and b[k]) / tot
        res.append((agree / n, shape / n, same, r['name'] or r['id'], r['container'], len(fr2)))
    res.sort(reverse=True)
    print('mean colour agreement, mean silhouette overlap, identical body frames, sprite, container, frames')
    for x in res:
        print('%.3f %.3f %4d %s %s %d' % x)


def aud2wav(src, dst):
    d = open(src, 'rb').read()
    rate, size, outsize, flags, codec = struct.unpack_from('<HIIBB', d, 0)
    if codec != 99:
        raise SystemExit('codec %d not handled' % codec)
    steps = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88,
             97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658,
             724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660,
             4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818,
             18500, 20350, 22385, 24623, 27086, 29794, 32767]
    idx_adj = [-1, -1, -1, -1, 2, 4, 6, 8]
    p = 12; out = bytearray(); smp = 0; si = 0
    while p + 8 <= len(d):
        csize, cout, magic = struct.unpack_from('<HHI', d, p); p += 8
        for byte in d[p:p + csize]:
            for code in (byte & 15, byte >> 4):
                st = steps[si]
                diff = st >> 3
                if code & 1: diff += st >> 2
                if code & 2: diff += st >> 1
                if code & 4: diff += st
                smp = smp - diff if code & 8 else smp + diff
                smp = max(-32768, min(32767, smp))
                si = max(0, min(88, si + idx_adj[code & 7]))
                out += struct.pack('<h', smp)
        p += csize
    with wave.open(guard(dst), 'wb') as w:
        w.setnchannels(2 if flags & 1 else 1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(bytes(out))
    print(dst, len(out) // 2, 'samples')


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd'); ap.add_argument('a'); ap.add_argument('b', nargs='?')
    ap.add_argument('--seq', default='E1Sequence'); ap.add_argument('--pal', default='UNITTEM.PAL')
    ap.add_argument('--title', default=None)
    o = ap.parse_args()
    if o.cmd == 'sheet':
        make_sheet(o.a, o.b, o.seq, o.pal, o.title or os.path.basename(o.a))
    elif o.cmd == 'compare':
        compare(o.a)
    elif o.cmd == 'aud2wav':
        aud2wav(o.a, o.b)
