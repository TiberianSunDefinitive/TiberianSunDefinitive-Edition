# Saves a screenshot of the primary display to the path given.
import ctypes, sys
from ctypes import wintypes as W
u = ctypes.WinDLL("user32"); g = ctypes.WinDLL("gdi32")
u.SetProcessDPIAware()
w, h = u.GetSystemMetrics(0), u.GetSystemMetrics(1)
src = u.GetDC(0); dc = g.CreateCompatibleDC(src); bmp = g.CreateCompatibleBitmap(src, w, h)
g.SelectObject(dc, bmp); g.BitBlt(dc, 0, 0, w, h, src, 0, 0, 0x00CC0020)
class BIH(ctypes.Structure):
    _fields_ = [("biSize", W.DWORD), ("biWidth", W.LONG), ("biHeight", W.LONG), ("biPlanes", W.WORD), ("biBitCount", W.WORD),
        ("biCompression", W.DWORD), ("biSizeImage", W.DWORD), ("biXPelsPerMeter", W.LONG), ("biYPelsPerMeter", W.LONG),
        ("biClrUsed", W.DWORD), ("biClrImportant", W.DWORD)]
bih = BIH(); bih.biSize = 40; bih.biWidth = w; bih.biHeight = -h; bih.biPlanes = 1; bih.biBitCount = 24
stride = (w * 3 + 3) & ~3
buf = ctypes.create_string_buffer(stride * h)
g.GetDIBits(dc, bmp, 0, h, buf, ctypes.byref(bih), 0)
import struct, zlib
raw = b"".join(b"\x00" + bytes(buf.raw[y*stride:y*stride+w*3][i:i+3][::-1] for i in range(0, w*3, 3)) if False else b"" for y in range(0))
rows = []
data = buf.raw
for y in range(h):
    row = bytearray(data[y*stride:y*stride+w*3])
    row[0::3], row[2::3] = row[2::3], row[0::3]
    rows.append(b"\x00" + bytes(row))
def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) + chunk(b"IEND", b"")
open(sys.argv[1], "wb").write(png)
print("saved", w, h)
