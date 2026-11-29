import struct
import numpy as np

def read_shp(data):
    """Tiberian Sun SHP: returns (width, height, [frames as uint8 arrays full-size, 0 = clear])."""
    zero, w, h, n = struct.unpack_from('<4H', data, 0)
    frames = []
    for i in range(n):
        x, y, fw, fh, flags = struct.unpack_from('<4HI', data, 8 + 24 * i)
        off, = struct.unpack_from('<I', data, 8 + 24 * i + 20)
        img = np.zeros((h, w), np.uint8)
        if fw and fh and off:
            comp = flags & 0xff
            p = off
            if comp in (1, 0):
                img[y:y+fh, x:x+fw] = np.frombuffer(data, np.uint8, fw * fh, p).reshape(fh, fw)
            elif comp == 2:
                for r in range(fh):
                    ln, = struct.unpack_from('<H', data, p)
                    row = np.frombuffer(data, np.uint8, ln - 2, p + 2)
                    img[y + r, x:x + len(row[:fw])] = row[:fw]
                    p += ln
            elif comp == 3:
                for r in range(fh):
                    ln, = struct.unpack_from('<H', data, p)
                    q = p + 2; end = p + ln; c = 0
                    row = np.zeros(fw, np.uint8)
                    while q < end and c < fw:
                        b = data[q]; q += 1
                        if b == 0:
                            c += data[q]; q += 1
                        else:
                            row[c] = b; c += 1
                    img[y + r, x:x + fw] = row
                    p = end
        frames.append(img)
    return w, h, frames

def read_pal(data):
    p = np.frombuffer(data[:768], np.uint8).reshape(256, 3).astype(np.int32)
    return np.clip(p * 255 // 63, 0, 255).astype(np.uint8)

def read_pcx(data):
    """8-bit PCX -> (indices, palette)."""
    xmin, ymin, xmax, ymax = struct.unpack_from('<4H', data, 4)
    bpl, = struct.unpack_from('<H', data, 66)
    w = xmax - xmin + 1; h = ymax - ymin + 1
    out = bytearray(); p = 128
    while len(out) < bpl * h:
        b = data[p]; p += 1
        if b >= 0xC0:
            out += bytes([data[p]]) * (b & 0x3F); p += 1
        else:
            out.append(b)
    img = np.frombuffer(bytes(out[:bpl * h]), np.uint8).reshape(h, bpl)[:, :w]
    pal = np.frombuffer(data[-768:], np.uint8).reshape(256, 3)
    return img, pal
