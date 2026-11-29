import struct, zlib, os, collections

def load_pal(path):
    d = open(path, 'rb').read()
    return [(d[i*3]*255//63, d[i*3+1]*255//63, d[i*3+2]*255//63) for i in range(256)]

def read_shp(path_or_bytes):
    d = path_or_bytes if isinstance(path_or_bytes, (bytes, bytearray)) else open(path_or_bytes, 'rb').read()
    z, W, H, n = struct.unpack_from('<4H', d, 0)
    frames = []
    for i in range(n):
        x, y, w, h, flags, r, g, b, a, res, off = struct.unpack_from('<4HI4BII', d, 8 + i*24)
        pix = bytearray(w*h)
        if w and h and off:
            if flags & 2:
                p = off
                for row in range(h):
                    ln = struct.unpack_from('<H', d, p)[0]
                    q = p + 2; end = p + ln; col = 0
                    while q < end and col < w:
                        v = d[q]; q += 1
                        if v == 0:
                            cnt = d[q]; q += 1; col += cnt
                        else:
                            pix[row*w+col] = v; col += 1
                    p = end
            else:
                pix[:] = d[off:off+w*h]
        frames.append(dict(x=x, y=y, w=w, h=h, flags=flags, color=(r, g, b, a), res=res, pix=pix))
    return W, H, frames

def write_shp(path, W, H, frames):
    hdr = struct.pack('<4H', 0, W, H, len(frames))
    body = bytearray()
    base = 8 + 24*len(frames)
    fh = bytearray()
    for f in frames:
        w, h = f['w'], f['h']
        if w == 0 or h == 0:
            fh += struct.pack('<4HI4BII', f['x'], f['y'], w, h, 0, *f['color'], 0, 0)
            continue
        flags = f['flags'] if f['flags'] else 1
        # align offset to 8 like originals
        while (base + len(body)) % 8: body.append(0)
        off = base + len(body)
        if flags & 2:
            for row in range(h):
                line = bytearray(); col = 0
                rowpix = f['pix'][row*w:(row+1)*w]
                while col < w:
                    if rowpix[col] == 0:
                        cnt = 0
                        while col < w and rowpix[col] == 0 and cnt < 255:
                            cnt += 1; col += 1
                        line += bytes((0, cnt))
                    else:
                        line.append(rowpix[col]); col += 1
                body += struct.pack('<H', len(line) + 2) + line
        else:
            body += f['pix']
        fh += struct.pack('<4HI4BII', f['x'], f['y'], w, h, flags, *f['color'], f['res'], off)
    open(path, 'wb').write(hdr + fh + body)

def png(path, w, h, rgb_rows):
    raw = b''.join(b'\x00' + bytes(r) for r in rgb_rows)
    def chunk(t, data):
        c = struct.pack('>I', len(data)) + t + data
        return c + struct.pack('>I', zlib.crc32(t + data) & 0xffffffff)
    out = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    open(path, 'wb').write(out)

def frames_png(path, W, H, frames, pal, idx, scale=3, bg=(255, 0, 255)):
    """Lay out frames idx horizontally on full canvas WxH."""
    cw = W*len(idx); rows = []
    canvas = [[bg]*cw for _ in range(H)]
    for k, i in enumerate(idx):
        f = frames[i]
        for yy in range(f['h']):
            for xx in range(f['w']):
                v = f['pix'][yy*f['w']+xx]
                if v:
                    X = k*W + f['x'] + xx; Y = f['y'] + yy
                    if 0 <= X < cw and 0 <= Y < H: canvas[Y][X] = pal[v]
    for Y in range(H):
        r = bytearray()
        for X in range(cw): r += bytes(canvas[Y][X])*scale
        for _ in range(scale): rows.append(r)
    png(path, cw*scale, H*scale, rows)

def hist(frames):
    c = collections.Counter()
    for f in frames: c.update(v for v in f['pix'] if v)
    return c

def vxl_colors(path):
    d = open(path, 'rb').read()
    nlimbs, ntail, bodysz = struct.unpack_from('<III', d, 20)
    hdr_end = 32 + 2 + 768 + nlimbs*28
    body = hdr_end
    tail = body + bodysz
    c = collections.Counter()
    for L in range(ntail):
        t = tail + L*92
        s_start, s_end, s_data = struct.unpack_from('<III', d, t)
        xs, ys, zs, nt = struct.unpack_from('<4B', d, t + 88)
        nspans = xs*ys
        for s in range(nspans):
            st = struct.unpack_from('<i', d, body + s_start + s*4)[0]
            if st == -1: continue
            p = body + s_data + st; z = 0
            while z < zs:
                skip = d[p]; p += 1; z += skip
                num = d[p]; p += 1
                for k in range(num):
                    c[d[p]] += 1; p += 2
                z += num
                p += 1
    return c
