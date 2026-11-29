"""Windows' own compression (ntdll RtlCompressBuffer / RtlDecompressBufferEx), so the engine can
decode the packs with the same system library and no new third-party code.

Codec ids (stored per entry in the MATP index, matching gpumaterial.cpp):
  0 = stored (no compression), 2 = LZNT1, 4 = XPRESS_HUFF (Windows 8 and later).
"""
import ctypes
import sys

CODEC_STORED = 0
CODEC_LZNT1 = 2
CODEC_XPRESS_HUFF = 4
_ENGINE_MAXIMUM = 0x0100

_ntdll = ctypes.WinDLL("ntdll") if sys.platform == "win32" else None


def _workspace(fmt):
    cw = ctypes.c_ulong(0)
    fw = ctypes.c_ulong(0)
    st = _ntdll.RtlGetCompressionWorkSpaceSize(ctypes.c_ushort(fmt | _ENGINE_MAXIMUM), ctypes.byref(cw), ctypes.byref(fw))
    if st != 0:
        raise OSError("RtlGetCompressionWorkSpaceSize failed 0x%08x" % (st & 0xFFFFFFFF))
    return cw.value, fw.value


def compress(data, fmt=CODEC_XPRESS_HUFF):
    """Returns (codec, bytes). Falls back to stored when compression does not help."""
    if _ntdll is None or not data:
        return CODEC_STORED, bytes(data)
    cw, _ = _workspace(fmt)
    ws = ctypes.create_string_buffer(max(cw, 1))
    cap = len(data) + len(data) // 8 + 4096
    out = ctypes.create_string_buffer(cap)
    final = ctypes.c_ulong(0)
    src = ctypes.create_string_buffer(bytes(data), len(data))
    st = _ntdll.RtlCompressBuffer(ctypes.c_ushort(fmt | _ENGINE_MAXIMUM), src, ctypes.c_ulong(len(data)),
                                  out, ctypes.c_ulong(cap), ctypes.c_ulong(4096), ctypes.byref(final), ws)
    if st != 0 or final.value == 0 or final.value >= len(data):
        return CODEC_STORED, bytes(data)
    return fmt, out.raw[: final.value]


def decompress(codec, blob, raw_size):
    if codec == CODEC_STORED:
        return bytes(blob)
    _, fw = _workspace(codec)
    ws = ctypes.create_string_buffer(max(fw, 1))
    out = ctypes.create_string_buffer(raw_size)
    final = ctypes.c_ulong(0)
    src = ctypes.create_string_buffer(bytes(blob), len(blob))
    st = _ntdll.RtlDecompressBufferEx(ctypes.c_ushort(codec), out, ctypes.c_ulong(raw_size), src,
                                      ctypes.c_ulong(len(blob)), ctypes.byref(final), ws)
    if st != 0 or final.value != raw_size:
        raise OSError("RtlDecompressBufferEx failed 0x%08x (%d of %d bytes)" % (st & 0xFFFFFFFF, final.value, raw_size))
    return out.raw
