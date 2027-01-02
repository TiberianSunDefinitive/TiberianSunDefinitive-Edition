#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 OpenTS contributors
"""Lossless HDP v3/v4 -> HDP v5 (MipCount == 2) terrain pack cooker and verifier.

Upgrades THDP v4 (and v3) terrain packs to THDP v5:
  - RGBA colour tiles (IsExtra == 0, or IsExtra == 1 with Slot < 256):
      MipCount = 2, MipBytes = (len(comp_4x_pngsub), 0, len(comp_1x_raw)),
      payload = comp_4x_pngsub + comp_1x_raw.
      4x pixels are preserved 100% losslessly; 1x pixels are derived with the exact
      alpha-weighted Box_Downsample_2x_Rgba8 integer rounding used by code/hdterrain.h.
      At runtime, 1x pan-in and Pinned 1x Atlas population inflate ONLY comp_1x_raw
      (8-15x faster than decoding 4x + unfiltering + double-downsampling).
  - Non-colour records (IsExtra == 2 ground maps, and IsExtra == 1 with Slot >= 256
    such as SNO bent-flow motion maps):
      Preserved with MipCount = 3 and all 3 Zstd streams intact.

Safety:
  Refuses to write inside directories listed in OPENTS_PROTECTED_ROOTS (os.pathsep-delimited).

Examples:
  py tools/ground_compress/hdp4_to_hdp5.py --input path/to/terrain.hdp --output scratch/terrain.hdp
  py tools/ground_compress/hdp4_to_hdp5.py --input path/to/HD/Terrain --output scratch/Terrain_v5 --recursive
"""

from __future__ import annotations

import argparse
import concurrent.futures
import ctypes
import hashlib
import json
import os
import struct
import sys
import threading
import time
import zlib
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np

HDP_MAGIC = b"THDP"
HDP_VER_V3 = 3
HDP_VER_V4 = 4
HDP_VER_V5 = 5
HDP_SCALE = 4
HDP_HEADER_BYTES = 16
HDP_ENTRY_BYTES = 48
HDP_ENTRIES_MAX = 262144
DEFAULT_CAP_BYTES = 1_900_000_000  # <= 1.9 GiB safe for 32-bit and 64-bit offsets
DEFAULT_ZSTD_LEVEL = 9

DEFAULT_ZSTD_DLL_CANDIDATES = (
    os.environ.get("ZSTD_DLL", ""),
    r"C:\Program Files\Git\ucrt64\bin\libzstd.dll",
    r"C:\Program Files\Git\mingw64\bin\libzstd.dll",
    "libzstd.dll",
    "zstd.dll",
    "libzstd.so.1",
    "libzstd.dylib",
)

def _protected_write_roots() -> Tuple[Path, ...]:
    raw = os.environ.get("OPENTS_PROTECTED_ROOTS", "")
    return tuple(Path(p) for p in raw.split(os.pathsep) if p.strip())


def _is_under_root(path: Path, root: Path) -> bool:
    try:
        rp = os.path.normcase(os.path.abspath(str(path)))
        rr = os.path.normcase(os.path.abspath(str(root)))
        return rp == rr or rp.startswith(rr + os.sep)
    except Exception:
        return False


def assert_safe_output_path(path: Path) -> None:
    for root in _protected_write_roots():
        if _is_under_root(path, root):
            raise PermissionError(
                f"Refusing to write inside protected directory '{root}': {path}"
            )


class ZstdCodec:
    """Thread-safe Zstd compress/decompress wrapper (uses Python zstandard if present, else libzstd via ctypes)."""

    def __init__(self, dll_path: Optional[str] = None) -> None:
        self._py_zstd = None
        self._lib = None
        self._tls = threading.local()

        if not dll_path:
            try:
                import zstandard  # type: ignore

                self._py_zstd = zstandard
                return
            except ImportError:
                pass

        candidates = [dll_path] if dll_path else list(DEFAULT_ZSTD_DLL_CANDIDATES)
        last_err: Optional[Exception] = None
        for cand in candidates:
            if not cand:
                continue
            try:
                lib = ctypes.CDLL(cand)
                lib.ZSTD_createCCtx.argtypes = []
                lib.ZSTD_createCCtx.restype = ctypes.c_void_p
                lib.ZSTD_freeCCtx.argtypes = [ctypes.c_void_p]
                lib.ZSTD_freeCCtx.restype = ctypes.c_size_t
                lib.ZSTD_compressCCtx.argtypes = [
                    ctypes.c_void_p,
                    ctypes.c_void_p,
                    ctypes.c_size_t,
                    ctypes.c_void_p,
                    ctypes.c_size_t,
                    ctypes.c_int,
                ]
                lib.ZSTD_compressCCtx.restype = ctypes.c_size_t
                lib.ZSTD_createDCtx.argtypes = []
                lib.ZSTD_createDCtx.restype = ctypes.c_void_p
                lib.ZSTD_freeDCtx.argtypes = [ctypes.c_void_p]
                lib.ZSTD_freeDCtx.restype = ctypes.c_size_t
                lib.ZSTD_decompressDCtx.argtypes = [
                    ctypes.c_void_p,
                    ctypes.c_void_p,
                    ctypes.c_size_t,
                    ctypes.c_void_p,
                    ctypes.c_size_t,
                ]
                lib.ZSTD_decompressDCtx.restype = ctypes.c_size_t
                lib.ZSTD_compressBound.argtypes = [ctypes.c_size_t]
                lib.ZSTD_compressBound.restype = ctypes.c_size_t
                lib.ZSTD_isError.argtypes = [ctypes.c_size_t]
                lib.ZSTD_isError.restype = ctypes.c_uint
                self._lib = lib
                return
            except OSError as exc:
                last_err = exc
        raise RuntimeError(
            f"Unable to load zstandard or libzstd.dll (tried {candidates}): {last_err}"
        )

    def _get_cctx(self):
        cctx = getattr(self._tls, "cctx", None)
        if cctx is None:
            cctx = self._lib.ZSTD_createCCtx()
            self._tls.cctx = cctx
        return cctx

    def _get_dctx(self):
        dctx = getattr(self._tls, "dctx", None)
        if dctx is None:
            dctx = self._lib.ZSTD_createDCtx()
            self._tls.dctx = dctx
        return dctx

    def compress(self, data: bytes, level: int = DEFAULT_ZSTD_LEVEL) -> bytes:
        if self._py_zstd is not None:
            cctx = getattr(self._tls, f"pyc_{level}", None)
            if cctx is None:
                cctx = self._py_zstd.ZstdCompressor(level=level)
                setattr(self._tls, f"pyc_{level}", cctx)
            return cctx.compress(data)
        bound = self._lib.ZSTD_compressBound(len(data))
        out = ctypes.create_string_buffer(bound)
        sz = self._lib.ZSTD_compressCCtx(self._get_cctx(), out, bound, data, len(data), level)
        if self._lib.ZSTD_isError(sz):
            raise RuntimeError(f"ZSTD_compressCCtx failed: code={sz}")
        return out.raw[:sz]

    def decompress_exact(self, comp: bytes, expected_size: int) -> bytes:
        if self._py_zstd is not None:
            dctx = getattr(self._tls, "pyd", None)
            if dctx is None:
                dctx = self._py_zstd.ZstdDecompressor()
                self._tls.pyd = dctx
            raw = dctx.decompress(comp, max_output_size=expected_size)
            if len(raw) != expected_size:
                raise RuntimeError(f"Zstd size mismatch: got {len(raw)} != expected {expected_size}")
            return raw
        out = ctypes.create_string_buffer(expected_size)
        sz = self._lib.ZSTD_decompressDCtx(
            self._get_dctx(), out, expected_size, comp, len(comp)
        )
        if self._lib.ZSTD_isError(sz) or sz != expected_size:
            raise RuntimeError(f"ZSTD_decompressDCtx failed: sz={sz} expected={expected_size}")
        return out.raw[:sz]


def is_colour_tile(is_extra: int, slot: int) -> bool:
    """Matches code/hdterrain.h: bent-flow motion maps live at IsExtra==1, Slot>=256 and keep 3 mips."""
    return is_extra == 0 or (is_extra == 1 and slot < 256)


def max_packed_stream_bytes(raw_bytes: int) -> int:
    """Matches Parse_Hdp_Index in code/hdterrain.h."""
    return raw_bytes + raw_bytes // 1000 + 64


def png_sub_rgba8(raw: bytes, w_px: int, h_px: int) -> bytes:
    arr = np.frombuffer(raw, dtype=np.uint8).reshape((h_px, w_px * 4))
    out = np.empty_like(arr)
    out[:, :4] = arr[:, :4]
    out[:, 4:] = arr[:, 4:] - arr[:, :-4]  # modulo-256 wraparound
    return out.tobytes()


def png_unsub_rgba8(sub: bytes, w_px: int, h_px: int) -> bytes:
    arr = np.frombuffer(sub, dtype=np.uint8).reshape((h_px, w_px, 4))
    out = np.cumsum(arr, axis=1, dtype=np.uint32).astype(np.uint8)
    return out.tobytes()


def box_downsample_2x_rgba8(raw: bytes, src_w: int, src_h: int) -> bytes:
    """Bit-exact match to HdTerrain::Box_Downsample_2x_Rgba8 in code/hdterrain.h."""
    dw = max(1, src_w // 2)
    dh = max(1, src_h // 2)
    arr = np.frombuffer(raw, dtype=np.uint8).reshape((src_h, src_w, 4)).astype(np.uint32)
    y0 = np.minimum(np.arange(dh) * 2, src_h - 1)
    y1 = np.minimum(np.arange(dh) * 2 + 1, src_h - 1)
    x0 = np.minimum(np.arange(dw) * 2, src_w - 1)
    x1 = np.minimum(np.arange(dw) * 2 + 1, src_w - 1)
    p00 = arr[np.ix_(y0, x0)]
    p10 = arr[np.ix_(y0, x1)]
    p01 = arr[np.ix_(y1, x0)]
    p11 = arr[np.ix_(y1, x1)]
    a00 = p00[:, :, 3:4]
    a10 = p10[:, :, 3:4]
    a01 = p01[:, :, 3:4]
    a11 = p11[:, :, 3:4]
    a_sum = a00 + a10 + a01 + a11
    out = np.zeros((dh, dw, 4), dtype=np.uint8)
    out[:, :, 3] = ((a_sum[:, :, 0] + 2) >> 2).astype(np.uint8)
    rgb_num = (
        p00[:, :, :3] * a00
        + p10[:, :, :3] * a10
        + p01[:, :, :3] * a01
        + p11[:, :, :3] * a11
        + (a_sum >> 1)
    )
    denom = np.where(a_sum > 0, a_sum, 1)
    rgb = np.where(a_sum > 0, rgb_num // denom, 0)
    out[:, :, :3] = rgb.astype(np.uint8)
    return out.tobytes()


def derive_1x_from_4x_rgba8(raw_4x: bytes, w1x: int, h1x: int) -> bytes:
    w4, h4 = w1x * 4, h1x * 4
    w2, h2 = max(1, w4 // 2), max(1, h4 // 2)
    raw_2x = box_downsample_2x_rgba8(raw_4x, w4, h4)
    return box_downsample_2x_rgba8(raw_2x, w2, h2)


def parse_hdp_bytes(
    data: bytes,
    allowed_versions: Tuple[int, ...] = (HDP_VER_V3, HDP_VER_V4, HDP_VER_V5),
    max_dim_1x: int = 508,
    label: str = "<memory>",
):
    fsize = len(data)
    if fsize < HDP_HEADER_BYTES or data[:4] != HDP_MAGIC:
        raise ValueError(f"Bad THDP magic in {label}")
    ver, scale, count, _ = struct.unpack_from("<HHII", data, 4)
    if ver not in allowed_versions or scale != HDP_SCALE or count > HDP_ENTRIES_MAX:
        raise ValueError(f"Bad THDP header in {label}: ver={ver} scale={scale} count={count}")
    table_end = HDP_HEADER_BYTES + count * HDP_ENTRY_BYTES
    if table_end > fsize:
        raise ValueError(f"Truncated THDP index in {label}")

    entries = []
    for i in range(count):
        off = HDP_HEADER_BYTES + i * HDP_ENTRY_BYTES
        fname = data[off : off + 24].split(b"\x00", 1)[0].decode("ascii").upper()
        slot, is_extra, mip_count, w1x, h1x, doff, m0, m1, m2 = struct.unpack_from(
            "<HBBHHIIII", data, off + 24
        )
        if (
            not fname
            or is_extra > 2
            or w1x == 0
            or h1x == 0
            or w1x > max_dim_1x
            or h1x > max_dim_1x
        ):
            raise ValueError(f"Invalid entry {i} in {label}: {fname} slot={slot} extra={is_extra} {w1x}x{h1x}")
        if is_extra != 1 and (w1x != 48 or h1x != 24):
            raise ValueError(f"Non-48x24 IsExtra={is_extra} entry in {label}: {fname} {w1x}x{h1x}")

        colour = is_colour_tile(is_extra, slot)
        mip0_only = ver in (HDP_VER_V4, HDP_VER_V5) and mip_count == 1 and colour
        mip0_and_2 = ver == HDP_VER_V5 and mip_count == 2 and colour
        if not mip0_only and not mip0_and_2 and mip_count != 3:
            raise ValueError(
                f"Invalid MipCount={mip_count} for v{ver} IsExtra={is_extra} Slot={slot} in {label}"
            )

        raw0 = w1x * h1x * 64
        raw1 = w1x * h1x * 16
        raw2 = w1x * h1x * 4
        if mip0_only:
            if not (0 < m0 <= max_packed_stream_bytes(raw0) and m1 == 0 and m2 == 0):
                raise ValueError(f"Bad mip0_only sizes ({m0},{m1},{m2}) in {label}")
            total = m0
        elif mip0_and_2:
            if not (
                0 < m0 <= max_packed_stream_bytes(raw0)
                and m1 == 0
                and 0 < m2 <= max_packed_stream_bytes(raw2)
            ):
                raise ValueError(f"Bad mip0_and_2 sizes ({m0},{m1},{m2}) in {label}")
            total = m0 + m2
        else:
            for mb, rsz in ((m0, raw0), (m1, raw1), (m2, raw2)):
                if not (0 < mb <= max_packed_stream_bytes(rsz)):
                    raise ValueError(f"Bad 3-mip size {mb} vs raw {rsz} in {label}")
            total = m0 + m1 + m2

        if doff < table_end or doff + total > fsize:
            raise ValueError(f"Out-of-bounds payload in {label}: off={doff} total={total} size={fsize}")
        entries.append((fname, slot, is_extra, mip_count, w1x, h1x, doff, m0, m1, m2))
    return ver, entries


def convert_hdp_file(
    src_path: Path,
    dst_path: Path,
    codec: ZstdCodec,
    level: int = DEFAULT_ZSTD_LEVEL,
    workers: int = 8,
    verify: bool = True,
    recompress_4x: bool = False,
    max_dim_1x: int = 508,
    cap_bytes: int = DEFAULT_CAP_BYTES,
) -> Dict[str, object]:
    """Converts a single THDP v3/v4/v5 file into a lossless THDP v5 file with full verification."""
    assert_safe_output_path(dst_path)
    t0 = time.perf_counter()
    src_data = src_path.read_bytes()
    src_ver, entries = parse_hdp_bytes(
        src_data,
        allowed_versions=(HDP_VER_V3, HDP_VER_V4, HDP_VER_V5),
        max_dim_1x=max_dim_1x,
        label=str(src_path),
    )

    def encode_one(entry):
        fname, slot, is_extra, mc, w1x, h1x, doff, m0, m1, m2 = entry
        colour = is_colour_tile(is_extra, slot)
        raw0_len = w1x * h1x * 64
        raw1_len = w1x * h1x * 16
        raw2_len = w1x * h1x * 4

        if colour:
            if src_ver == HDP_VER_V3:
                raw0 = zlib.decompress(src_data[doff : doff + m0])
                if len(raw0) != raw0_len:
                    raise ValueError(f"v3 raw0 length mismatch for {fname}/{slot}: {len(raw0)} != {raw0_len}")
                c0 = codec.compress(png_sub_rgba8(raw0, w1x * 4, h1x * 4), level)
            elif mc in (1, 2):
                orig_c0 = src_data[doff : doff + m0]
                sub0 = codec.decompress_exact(orig_c0, raw0_len)
                raw0 = png_unsub_rgba8(sub0, w1x * 4, h1x * 4)
                c0 = codec.compress(sub0, level) if recompress_4x else orig_c0
            else:
                # v4/v5 colour entry stored with 3 plain Zstd streams -> upgrade cleanly to pngsub 4x + raw 1x.
                raw0 = codec.decompress_exact(src_data[doff : doff + m0], raw0_len)
                c0 = codec.compress(png_sub_rgba8(raw0, w1x * 4, h1x * 4), level)

            raw1x = derive_1x_from_4x_rgba8(raw0, w1x, h1x)
            c2 = codec.compress(raw1x, level)
            if len(c0) > max_packed_stream_bytes(raw0_len) or len(c2) > max_packed_stream_bytes(raw2_len):
                raise RuntimeError(
                    f"Compressed stream exceeded Parse_Hdp_Index cap for {fname}/{slot}: c0={len(c0)} c2={len(c2)}"
                )
            payload = c0 + c2
            dig = hashlib.blake2b(raw0, digest_size=16).digest()
            dig1 = hashlib.blake2b(raw1x, digest_size=16).digest()
            return (fname, slot, is_extra, 2, w1x, h1x, (len(c0), 0, len(c2)), payload, (dig, dig1))
        else:
            # IsExtra == 2 ground maps and IsExtra == 1 && Slot >= 256 bent-flow motion maps keep 3 Zstd streams.
            if src_ver == HDP_VER_V3:
                r0 = zlib.decompress(src_data[doff : doff + m0])
                r1 = zlib.decompress(src_data[doff + m0 : doff + m0 + m1])
                r2 = zlib.decompress(src_data[doff + m0 + m1 : doff + m0 + m1 + m2])
                if len(r0) != raw0_len or len(r1) != raw1_len or len(r2) != raw2_len:
                    raise ValueError(f"v3 3-mip size mismatch for {fname}/{slot}/{is_extra}")
                c0 = codec.compress(r0, level)
                c1 = codec.compress(r1, level)
                c2 = codec.compress(r2, level)
            else:
                orig_c0 = src_data[doff : doff + m0]
                orig_c1 = src_data[doff + m0 : doff + m0 + m1]
                orig_c2 = src_data[doff + m0 + m1 : doff + m0 + m1 + m2]
                r0 = codec.decompress_exact(orig_c0, raw0_len)
                r1 = codec.decompress_exact(orig_c1, raw1_len)
                r2 = codec.decompress_exact(orig_c2, raw2_len)
                if recompress_4x:
                    c0 = codec.compress(r0, level)
                    c1 = codec.compress(r1, level)
                    c2 = codec.compress(r2, level)
                else:
                    c0, c1, c2 = orig_c0, orig_c1, orig_c2
            h = hashlib.blake2b(digest_size=16)
            h.update(r0)
            h.update(r1)
            h.update(r2)
            payload = c0 + c1 + c2
            return (fname, slot, is_extra, 3, w1x, h1x, (len(c0), len(c1), len(c2)), payload, (h.digest(), b""))

    max_workers = max(1, min(workers, len(entries) or 1))
    if max_workers == 1:
        encoded = [encode_one(e) for e in entries]
    else:
        with concurrent.futures.ThreadPoolExecutor(max_workers=max_workers) as ex:
            encoded = list(ex.map(encode_one, entries, chunksize=32))

    # Deduplicate identical payloads via shared DataOffset.
    blob_offsets: Dict[bytes, int] = {}
    unique_blobs: List[bytes] = []
    payload_bytes = 0
    out_rows = []
    colour_entries = 0
    mip3_entries = 0
    total_1x_bytes = 0
    for fname, slot, is_extra, mc, w1x, h1x, mbs, payload, _dig in encoded:
        if mc == 2:
            colour_entries += 1
            total_1x_bytes += mbs[2]
        else:
            mip3_entries += 1
        rel_off = blob_offsets.get(payload)
        if rel_off is None:
            rel_off = payload_bytes
            blob_offsets[payload] = rel_off
            unique_blobs.append(payload)
            payload_bytes += len(payload)
        out_rows.append((fname, slot, is_extra, mc, w1x, h1x, mbs, rel_off))

    count = len(out_rows)
    table_end = HDP_HEADER_BYTES + count * HDP_ENTRY_BYTES
    projected = table_end + payload_bytes
    if projected > cap_bytes:
        raise RuntimeError(
            f"Output pack {dst_path} would exceed {cap_bytes} bytes ({projected} bytes); split shards first."
        )

    dst_path.parent.mkdir(parents=True, exist_ok=True)
    with open(dst_path, "wb") as f:
        f.write(struct.pack("<4sHHII", HDP_MAGIC, HDP_VER_V5, HDP_SCALE, count, 0))
        for fname, slot, is_extra, mc, w1x, h1x, mbs, rel_off in out_rows:
            fn_bytes = fname.encode("ascii")[:24].ljust(24, b"\x00")
            f.write(
                struct.pack(
                    "<24sHBBHHIIII",
                    fn_bytes,
                    slot,
                    is_extra,
                    mc,
                    w1x,
                    h1x,
                    table_end + rel_off,
                    mbs[0],
                    mbs[1],
                    mbs[2],
                )
            )
        for blob in unique_blobs:
            f.write(blob)

    verified_entries = 0
    if verify:
        expected = {
            (fname, slot, is_extra): (w1x, h1x, mc, dig)
            for fname, slot, is_extra, mc, w1x, h1x, _mbs, _pl, dig in encoded
        }
        verified_entries = verify_hdp5_file(dst_path, codec, expected, workers=max_workers, max_dim_1x=max_dim_1x)

    dst_bytes = dst_path.stat().st_size
    elapsed = time.perf_counter() - t0
    return {
        "src": str(src_path),
        "dst": str(dst_path),
        "src_version": src_ver,
        "dst_version": HDP_VER_V5,
        "entries": count,
        "colour_mip2_entries": colour_entries,
        "preserved_mip3_entries": mip3_entries,
        "unique_blobs": len(unique_blobs),
        "src_bytes": len(src_data),
        "dst_bytes": dst_bytes,
        "delta_bytes": dst_bytes - len(src_data),
        "added_1x_stream_bytes": total_1x_bytes,
        "verified_entries": verified_entries,
        "elapsed_sec": round(elapsed, 3),
    }


def verify_hdp5_file(
    path: Path,
    codec: ZstdCodec,
    expected_digests: Optional[Dict[Tuple[str, int, int], Tuple[int, int, int, Tuple[bytes, bytes]]]] = None,
    workers: int = 8,
    max_dim_1x: int = 508,
) -> int:
    """Independently parses and round-trip verifies every entry of a THDP v5 file."""
    data = path.read_bytes()
    ver, entries = parse_hdp_bytes(data, allowed_versions=(HDP_VER_V5,), max_dim_1x=max_dim_1x, label=str(path))
    assert ver == HDP_VER_V5

    def check_one(entry):
        fname, slot, is_extra, mc, w1x, h1x, doff, m0, m1, m2 = entry
        colour = is_colour_tile(is_extra, slot)
        raw0_len = w1x * h1x * 64
        raw1_len = w1x * h1x * 16
        raw2_len = w1x * h1x * 4
        if colour:
            if mc != 2 or m1 != 0 or m0 == 0 or m2 == 0:
                raise AssertionError(f"Expected MipCount==2 for colour tile {fname}/{slot}: mc={mc} ({m0},{m1},{m2})")
            sub0 = codec.decompress_exact(data[doff : doff + m0], raw0_len)
            raw0 = png_unsub_rgba8(sub0, w1x * 4, h1x * 4)
            raw2_stored = codec.decompress_exact(data[doff + m0 : doff + m0 + m2], raw2_len)
            raw2_derived = derive_1x_from_4x_rgba8(raw0, w1x, h1x)
            if raw2_stored != raw2_derived:
                raise AssertionError(f"1x mip mismatch vs Box_Downsample_2x_Rgba8 for {fname}/{slot}")
            dig = (
                hashlib.blake2b(raw0, digest_size=16).digest(),
                hashlib.blake2b(raw2_stored, digest_size=16).digest(),
            )
        else:
            if mc != 3:
                raise AssertionError(f"Expected MipCount==3 for IsExtra={is_extra} Slot={slot}: mc={mc}")
            r0 = codec.decompress_exact(data[doff : doff + m0], raw0_len)
            r1 = codec.decompress_exact(data[doff + m0 : doff + m0 + m1], raw1_len)
            r2 = codec.decompress_exact(data[doff + m0 + m1 : doff + m0 + m1 + m2], raw2_len)
            h = hashlib.blake2b(digest_size=16)
            h.update(r0)
            h.update(r1)
            h.update(r2)
            dig = (h.digest(), b"")
        return (fname, slot, is_extra), (w1x, h1x, mc, dig)

    max_workers = max(1, min(workers, len(entries) or 1))
    seen = {}
    if max_workers == 1:
        for e in entries:
            k, val = check_one(e)
            seen[k] = val
    else:
        with concurrent.futures.ThreadPoolExecutor(max_workers=max_workers) as ex:
            for k, val in ex.map(check_one, entries, chunksize=32):
                seen[k] = val

    if expected_digests is not None:
        if set(seen.keys()) != set(expected_digests.keys()):
            raise AssertionError(
                f"Entry key set mismatch in {path}: expected {len(expected_digests)}, got {len(seen)}"
            )
        for k, exp_val in expected_digests.items():
            if seen[k] != exp_val:
                raise AssertionError(f"Round-trip pixel mismatch for key {k} in {path}")
    return len(seen)


def collect_terrain_packs(input_path: Path, recursive: bool) -> List[Path]:
    if input_path.is_file():
        return [input_path]
    if not input_path.is_dir():
        raise FileNotFoundError(f"Input path does not exist: {input_path}")
    pattern = "**/*.hdp" if recursive else "*.hdp"
    found = []
    for p in sorted(input_path.glob(pattern)):
        name_up = p.name.upper()
        if name_up == "TERRAIN.HDP" or name_up.startswith("TERRAIN_"):
            found.append(p)
    return found


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        description="Losslessly convert THDP v3/v4 terrain packs to THDP v5 (MipCount == 2 with fast 1x stream)."
    )
    parser.add_argument("--input", "-i", required=True, help="Source .hdp file or directory of terrain*.hdp packs.")
    parser.add_argument("--output", "-o", required=True, help="Destination .hdp file or output directory.")
    parser.add_argument("--recursive", "-r", action="store_true", help="Recurse into theater/Env subdirectories.")
    parser.add_argument("--level", type=int, default=DEFAULT_ZSTD_LEVEL, help="Zstd compression level (default: 9).")
    parser.add_argument("--workers", type=int, default=min(16, os.cpu_count() or 4), help="Worker threads.")
    parser.add_argument("--zstd-dll", default=None, help="Optional explicit path to libzstd.dll.")
    parser.add_argument("--recompress-4x", action="store_true", help="Recompress v4 4x streams at --level instead of keeping original compressed bytes.")
    parser.add_argument("--no-verify", action="store_true", help="Skip post-write full round-trip verification.")
    parser.add_argument("--report", default=None, help="Optional JSON report output path.")
    args = parser.parse_args(argv)

    src = Path(args.input)
    dst = Path(args.output)
    assert_safe_output_path(dst)
    if args.report:
        assert_safe_output_path(Path(args.report))

    codec = ZstdCodec(args.zstd_dll)
    packs = collect_terrain_packs(src, args.recursive)
    if not packs:
        print(f"No terrain*.hdp files found under {src}", file=sys.stderr)
        return 1

    results = []
    for p in packs:
        if src.is_file():
            out_file = dst if dst.suffix.lower() == ".hdp" else (dst / p.name)
        else:
            out_file = dst / p.relative_to(src)
        res = convert_hdp_file(
            p,
            out_file,
            codec=codec,
            level=args.level,
            workers=args.workers,
            verify=not args.no_verify,
            recompress_4x=args.recompress_4x,
        )
        results.append(res)
        src_mib = res["src_bytes"] / 1048576.0
        dst_mib = res["dst_bytes"] / 1048576.0
        pct = (100.0 * res["delta_bytes"] / res["src_bytes"]) if res["src_bytes"] else 0.0
        print(
            f"[HDP v{res['src_version']}->v5] {p.name}: {src_mib:.2f} -> {dst_mib:.2f} MiB ({pct:+.2f}%) | "
            f"entries={res['entries']} (mip2={res['colour_mip2_entries']}, mip3={res['preserved_mip3_entries']}) | "
            f"verified={res['verified_entries']} in {res['elapsed_sec']:.2f}s",
            flush=True,
        )

    if args.report:
        Path(args.report).write_text(json.dumps({"packs": results}, indent=2), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
