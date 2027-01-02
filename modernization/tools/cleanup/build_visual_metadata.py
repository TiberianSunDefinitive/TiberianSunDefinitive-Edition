#!/usr/bin/env python3
"""Generate zero-pixel VOXMETA.INI and SHPMETA.INI metadata tables for Option A.

Reads the live/staged MIX archives, game-src folders, loose files, and rules/art INIs
using the exact same lookup priority, theater naming conventions, and header math as
OpenTS (voxlib.cpp, motlib.h, objtype.cpp, techtype.cpp, builtype.cpp, animtype.cpp,
anim.cpp, terrtype.cpp, overtype.cpp, rect.h, lightgrow.h, birdmath.h).

Usage:
    python build_visual_metadata.py --game-dir <game-dir> \
        --game-src <game-src-dir> \
        --out-dir <out-dir> \
        --mix-override TKY.MIX=<mix-stage>/TKY.MIX \
        --mix-override ISOTKY.MIX=<mix-stage>/ISOTKY.MIX \
        --loose-override rules.ini=<loose-dir>/rules.ini \
        --loose-override TOKYO.INI=<loose-dir>/TOKYO.INI
"""
from __future__ import annotations

import argparse
import os
import struct
import sys
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Set, Tuple

# Reuse repo mixlib + write_mix (no hardcoded user-home paths).
_HERE = Path(__file__).resolve().parent
_TOOLS = _HERE.parent
sys.path.insert(0, str(_TOOLS / "missions"))
sys.path.insert(0, str(_TOOLS / "mix"))
import mixlib  # noqa: E402
import write_mix  # noqa: E402

PROJECT_DIR_ARCHIVES = ("SUNFIRST", "PCACHE", "EXPAND99", "EXPAND98", "EXPAND97")

# Theater traits matching OpenTS code/_theater.cpp and code/theatertraits.h verbatim.
THEATERS = (
    # (code, root, iso_root, suffix, base_code, building_letter)
    ("TEM", "TEMPERAT", "ISOTEMP", "TEM", None, "T"),
    ("SNO", "SNOW", "ISOSNOW", "SNO", None, "A"),
    ("PNW", "PACIFNW", "ISOPNW", "PNW", "TEM", "T"),
    ("TKY", "TOKYO", "ISOTKY", "TKY", "TEM", "T"),
    ("BAD", "BADLANDS", "ISOBAD", "BAD", "TEM", "T"),
)
THEATER_BY_CODE = {t[0]: t for t in THEATERS}


def ww_mix_id(name: str) -> int:
    return write_mix.mix_id(name)


def parse_ini(raw_bytes: bytes, target: Optional[Dict[str, Dict[str, str]]] = None) -> Dict[str, Dict[str, str]]:
    """Parse TS INI matching CCINIClass::Load (comments stripped at ';', duplicate sections merge)."""
    secs = target if target is not None else {}
    cur: Optional[str] = None
    for raw in raw_bytes.decode("latin1").splitlines():
        s = raw.split(";", 1)[0].strip()
        if not s:
            continue
        if s.startswith("[") and "]" in s:
            end = s.index("]")
            cur = s[1:end].strip().upper()
            secs.setdefault(cur, {})
        elif "=" in s and cur is not None:
            k, v = s.split("=", 1)
            secs[cur][k.strip().upper()] = v.strip()
    return secs


def ini_bool(val: Optional[str], default: bool = False) -> bool:
    if val is None or val == "":
        return default
    c = val.strip().lower()
    if c in ("yes", "true", "1", "y", "t"):
        return True
    if c in ("no", "false", "0", "n", "f"):
        return False
    return default


def ini_int(val: Optional[str], default: int = 0) -> int:
    if val is None or val == "":
        return default
    try:
        return int(val.strip().split(",")[0])
    except ValueError:
        try:
            return int(float(val.strip().split(",")[0]))
        except ValueError:
            return default


def ini_list(secs: Dict[str, Dict[str, str]], section: str) -> List[str]:
    out: List[str] = []
    seen: Set[str] = set()
    for _, v in secs.get(section.upper(), {}).items():
        name = v.strip().upper()
        if name and name not in seen:
            seen.add(name)
            out.append(name)
    return out


class MemMix:
    """Read-only MIX view over bytes (supports encrypted headers via mixlib._table helper)."""

    def __init__(self, label: str, data: bytes):
        self.label = label
        self.data = data
        tbl = write_mix._table(data, mixlib)
        self.entries: Dict[int, Tuple[int, int]] = tbl[0] if tbl is not None else {}

    def get(self, name: str) -> Optional[bytes]:
        e = self.entries.get(ww_mix_id(name))
        if e is None:
            return None
        off, sz = e
        return self.data[off:off + sz]

    def has(self, name: str) -> bool:
        return ww_mix_id(name) in self.entries

    def nested_mixes(self) -> Dict[int, "MemMix"]:
        out: Dict[int, MemMix] = {}
        for fid, (off, sz) in self.entries.items():
            if sz >= 64 and self.data[off:off + 4] in (
                b"\x00\x00\x00\x00",
                b"\x00\x00\x01\x00",
                b"\x00\x00\x02\x00",
                b"\x00\x00\x03\x00",
            ):
                sub = self.data[off:off + sz]
                t = write_mix._table(sub, mixlib)
                if t is not None and sz - 24 <= t[1] <= sz + 24:
                    out[fid] = MemMix(f"{self.label}>0x{fid:08x}", sub)
        return out


class DirSource:
    """Case-insensitive flat view over a game-src/<ARCHIVE> directory."""

    def __init__(self, label: str, root: Path):
        self.label = label
        self.files: Dict[str, Path] = {}
        if root.is_dir():
            for dp, _, fn in os.walk(root):
                for f in fn:
                    full = Path(dp) / f
                    rel = os.path.relpath(full, root).replace(os.sep, "\\").upper()
                    self.files[rel] = full
                    # Also index bare filename only if at root (already in rel)

    def get(self, name: str) -> Optional[bytes]:
        p = self.files.get(name.upper())
        return p.read_bytes() if p is not None else None

    def has(self, name: str) -> bool:
        return name.upper() in self.files


class AssetFS:
    """Mirrors OpenTS MFCD file resolution order across loose files, game-src dirs, and MIXs."""

    def __init__(
        self,
        game_dir: Path,
        game_src: Optional[Path],
        mix_overrides: Dict[str, Path],
        loose_overrides: Dict[str, Path],
    ):
        self.game_dir = game_dir
        self.game_src = game_src
        self.mix_overrides = {k.upper(): v for k, v in mix_overrides.items()}
        self.loose_overrides = {k.upper(): v for k, v in loose_overrides.items()}
        self.loose_map: Dict[str, Path] = {}
        for f in os.listdir(game_dir):
            p = game_dir / f
            if p.is_file():
                self.loose_map[f.upper()] = p

        self._mix_cache: Dict[str, MemMix] = {}
        self.global_sources: List[Tuple[str, object]] = []
        self.theater_sources: Dict[str, List[Tuple[str, object]]] = {}
        self._nested_by_id: Dict[int, List[Tuple[str, MemMix]]] = {}
        self._mount_all()

    def _load_mix(self, name: str) -> Optional[MemMix]:
        up = name.upper()
        if up in self._mix_cache:
            return self._mix_cache[up]
        p = self.mix_overrides.get(up)
        if p is None:
            p = self.loose_map.get(up)
        if p is None or not p.is_file():
            return None
        mm = MemMix(up, p.read_bytes())
        self._mix_cache[up] = mm
        return mm

    def _add_nested_index(self, parent_name: str, mm: MemMix) -> None:
        for fid, sub in mm.nested_mixes().items():
            sub.label = f"{parent_name}>0x{fid:08x}"
            self._nested_by_id.setdefault(fid, []).append((sub.label, sub))

    def _find_mix_or_nested(self, name: str) -> List[Tuple[str, MemMix]]:
        res: List[Tuple[str, MemMix]] = []
        top = self._load_mix(name)
        if top is not None:
            res.append((top.label, top))
        fid = ww_mix_id(name)
        for lbl, sub in self._nested_by_id.get(fid, []):
            res.append((f"{lbl}({name.upper()})", sub))
        return res

    def _mount_all(self) -> None:
        # 1. SUNFIRST (ahead of PATCH.MIX)
        if self.game_src and (self.game_src / "SUNFIRST").is_dir():
            self.global_sources.append(("DIR:SUNFIRST", DirSource("SUNFIRST", self.game_src / "SUNFIRST")))
        else:
            m = self._load_mix("SUNFIRST.MIX")
            if m:
                self.global_sources.append((m.label, m))

        # 2. PATCH.MIX
        m = self._load_mix("PATCH.MIX")
        if m:
            self.global_sources.append((m.label, m))
            self._add_nested_index("PATCH.MIX", m)

        # 3. PCACHE.MIX
        if self.game_src and (self.game_src / "PCACHE").is_dir():
            self.global_sources.append(("DIR:PCACHE", DirSource("PCACHE", self.game_src / "PCACHE")))
        else:
            m = self._load_mix("PCACHE.MIX")
            if m:
                self.global_sources.append((m.label, m))

        # 4. EXPAND99..00 (use game-src dir when provided for EXPAND99/98/97)
        for idx in range(99, -1, -1):
            stem = f"EXPAND{idx:02d}"
            mname = f"{stem}.MIX"
            if stem in PROJECT_DIR_ARCHIVES and self.game_src and (self.game_src / stem).is_dir():
                self.global_sources.append((f"DIR:{stem}", DirSource(stem, self.game_src / stem)))
            else:
                m = self._load_mix(mname)
                if m:
                    self.global_sources.append((m.label, m))
                    self._add_nested_index(mname, m)

        # 5. TIBSUN.MIX (index nested MIXs after expand01.mix so expand01 wins!)
        tib = self._load_mix("TIBSUN.MIX")
        if tib:
            self._add_nested_index("TIBSUN.MIX", tib)

        # 6. ECACHE99..00 / ELOCAL99..00 (nested in expand01.mix etc.)
        for fmt in ("ECACHE%02d.MIX", "ELOCAL%02d.MIX"):
            for idx in range(99, -1, -1):
                for lbl, sub in self._find_mix_or_nested(fmt % idx):
                    self.global_sources.append((lbl, sub))

        # 7. Core nested stock MIXs in init.cpp order
        for core in ("CACHE.MIX", "LOCAL.MIX", "GENERIC.MIX", "ISOGEN.MIX", "CONQUER.MIX"):
            for lbl, sub in self._find_mix_or_nested(core):
                self.global_sources.append((lbl, sub))

        # 8. Side MIXs (cameos/side-specific fallbacks if referenced)
        for sname in ("SIDEC01.MIX", "SIDEC02.MIX", "SIDENC01.MIX", "SIDENC02.MIX"):
            for lbl, sub in self._find_mix_or_nested(sname):
                self.global_sources.append((lbl, sub))

        # 9. Theater-independent WDT voxel/art archives (last resort so we still inspect them if referenced)
        for extra in ("WDTVOX.MIX", "WDT.MIX"):
            m = self._load_mix(extra)
            if m:
                self.global_sources.append((m.label, m))

        # 10. Per-theater MIX stacks matching init.cpp:7860-7909
        for code, root, iso_root, suffix, base_code, _ in THEATERS:
            stack: List[Tuple[str, object]] = []
            for mname in (f"{root}.MIX", f"{suffix}.MIX", f"{iso_root}.MIX"):
                stack.extend(self._find_mix_or_nested(mname))
            self.theater_sources[code] = stack

    def get_loose(self, name: str) -> Optional[Tuple[str, bytes]]:
        up = name.upper()
        if up in self.loose_overrides:
            return (f"LOOSE_OVR:{up}", self.loose_overrides[up].read_bytes())
        p = self.loose_map.get(up)
        if p is not None:
            return (f"LOOSE:{up}", p.read_bytes())
        return None

    def _get_from_theater_chain(self, name: str, theater: str) -> Optional[Tuple[str, bytes]]:
        seen: Set[str] = set()
        cur: Optional[str] = theater
        while cur is not None and cur not in seen:
            seen.add(cur)
            for lbl, src in self.theater_sources.get(cur, []):
                data = src.get(name)  # type: ignore[attr-defined]
                if data is not None:
                    return (lbl, data)
            cur = THEATER_BY_CODE[cur][4]
        return None

    def get(self, name: str, theater: Optional[str] = None, allow_loose: bool = True) -> Optional[Tuple[str, bytes]]:
        if allow_loose:
            loose = self.get_loose(name)
            if loose is not None:
                return loose
        for lbl, src in self.global_sources:
            data = src.get(name)  # type: ignore[attr-defined]
            if data is not None:
                return (lbl, data)
        if theater is not None:
            got = self._get_from_theater_chain(name, theater)
            if got is not None:
                return got
        return None

    def exists(self, name: str, theater: Optional[str] = None, allow_loose: bool = True) -> bool:
        if allow_loose:
            up = name.upper()
            if up in self.loose_overrides or up in self.loose_map:
                return True
        for _, src in self.global_sources:
            if src.has(name):  # type: ignore[attr-defined]
                return True
        if theater is not None:
            seen: Set[str] = set()
            cur: Optional[str] = theater
            while cur is not None and cur not in seen:
                seen.add(cur)
                for _, src in self.theater_sources.get(cur, []):
                    if src.has(name):  # type: ignore[attr-defined]
                        return True
                cur = THEATER_BY_CODE[cur][4]
        return False


def theater_art_suffix(fs: AssetFS, stem: str, theater: str) -> str:
    """Exact port of code/_theater.cpp:Theater_Art_Suffix."""
    t = THEATER_BY_CODE[theater]
    ext = t[3]
    base = t[4]
    if base is not None:
        bext = THEATER_BY_CODE[base][3]
        if not fs.exists(f"{stem}.{ext}", theater=theater, allow_loose=True):
            if fs.exists(f"{stem}.{bext}", theater=theater, allow_loose=True):
                return bext
    return ext


def theater_naming_convention(filename: str, theater: str) -> str:
    """Exact port of code/objtype.cpp:Theater_Naming_Convention."""
    if len(filename) >= 2 and filename[:2].upper() in ("GA", "NA", "GT", "NT", "CA", "CT"):
        letter = THEATER_BY_CODE[theater][5]
        return filename[0] + letter + filename[2:]
    return filename


def resolve_building_shape(
    fs: AssetFS, stem: str, is_theater: bool, is_new_theater: bool, theater: str, ext: str = "SHP"
) -> Tuple[Optional[str], Optional[Tuple[str, bytes]]]:
    """Resolve building/buildup/bib/overlay/terrain/anim shape matching OpenTS fallbacks."""
    if is_theater:
        suf = theater_art_suffix(fs, stem, theater)
        fname = f"{stem}.{suf}".upper()
        got = fs.get(fname, theater=theater, allow_loose=True)
        return (fname if got else None, got)
    fname = f"{stem}.{ext}".upper()
    if is_new_theater:
        fname = theater_naming_convention(fname, theater).upper()
    got = fs.get(fname, theater=theater, allow_loose=True)
    if got is not None:
        return (fname, got)
    if is_new_theater and theater != "TEM":
        tfname = theater_naming_convention(f"{stem}.{ext}", "TEM").upper()
        if tfname != fname:
            got = fs.get(tfname, theater="TEM", allow_loose=True)
            if got is not None:
                return (tfname, got)
    return (None, None)


# ---- Binary header parsers (zero pixel decoding!) ---------------------------------------------------

def parse_vxl_header(data: bytes) -> Optional[dict]:
    """Parse VXL header + layer headers + layer info records matching voxlib.cpp:Read_File."""
    if len(data) < 32:
        return None
    pal_count, layer_count, info_count, data_size = struct.unpack_from("<Iiii", data, 16)
    if layer_count <= 0 or info_count <= 0 or data_size < 0 or pal_count > 256:
        return None
    layers_at = 32 + pal_count * 770
    body_at = layers_at + layer_count * 28
    infos_at = body_at + data_size
    if infos_at + info_count * 92 > len(data):
        return None

    layer_info_indices: List[int] = []
    for i in range(layer_count):
        info_idx = struct.unpack_from("<i", data, layers_at + i * 28 + 16)[0]
        if info_idx < 0 or info_idx >= info_count:
            return None
        layer_info_indices.append(info_idx)

    def read_info(idx: int) -> dict:
        off = infos_at + idx * 92
        scale = struct.unpack_from("<f", data, off + 12)[0]
        min_b = struct.unpack_from("<3f", data, off + 64)
        max_b = struct.unpack_from("<3f", data, off + 76)
        xs, ys, zs, norm_t = struct.unpack_from("<4B", data, off + 88)
        return {
            "scale": scale,
            "min": min_b,
            "max": max_b,
            "x": xs,
            "y": ys,
            "z": zs,
            "normal_type": norm_t,
        }

    infos = [read_info(idx) for idx in layer_info_indices]
    l0 = infos[0]
    # Exact objtype.cpp:462-474
    largest = l0["x"]
    for li in infos:
        if largest <= li["x"]:
            largest = li["x"]
        if largest <= li["y"]:
            largest = li["y"]
        if largest <= li["z"]:
            largest = li["z"]
    max_size = max(largest, 8)
    # Exact techtype.cpp:1058-1059
    center_x = l0["x"] * 0.5
    center_y = l0["y"] * 0.5 + 0.5
    return {
        "x": l0["x"],
        "y": l0["y"],
        "z": l0["z"],
        "layer_count": layer_count,
        "info_count": info_count,
        "scale": l0["scale"],
        "min": l0["min"],
        "max": l0["max"],
        "center_x": center_x,
        "center_y": center_y,
        "max_size": max_size,
        "normal_type": l0["normal_type"],
    }


def parse_hva_frames(data: bytes) -> int:
    """Parse HVA header matching voxel.hh:VoxelAnimFileHeaderStruct."""
    if len(data) < 24:
        return 0
    frame_count, layer_count = struct.unpack_from("<ii", data, 16)
    return frame_count if frame_count >= 0 and layer_count >= 0 else 0


def ww_union(r1: Tuple[int, int, int, int], r2: Tuple[int, int, int, int]) -> Tuple[int, int, int, int]:
    """Exact port of code/rect.h:Union (including Westwood's +1 quirk on right/bottom growth!)."""
    v1 = r1[2] > 0 and r1[3] > 0
    v2 = r2[2] > 0 and r2[3] > 0
    if v1:
        if v2:
            rx, ry, rw, rh = r1
            if rx > r2[0]:
                rw += rx - r2[0]
                rx = r2[0]
            if ry > r2[1]:
                rh += ry - r2[1]
                ry = r2[1]
            if rx + rw < r2[0] + r2[2]:
                rw = ((r2[0] + r2[2]) - rx) + 1
            if ry + rh < r2[1] + r2[3]:
                rh = ((r2[1] + r2[3]) - ry) + 1
            return (rx, ry, rw, rh)
        return r1
    return r2


def parse_shp_header(data: bytes) -> Optional[dict]:
    """Parse ShapeSet header + ShapeRecord table ONLY (zero pixel decoding!)."""
    if len(data) < 8:
        return None
    flags, w, h, count = struct.unpack_from("<hhhh", data, 0)
    if count < 0 or w < 0 or h < 0 or 8 + count * 24 > len(data):
        return None
    rects: List[Tuple[int, int, int, int]] = []
    colors: List[Tuple[int, int, int]] = []
    for i in range(count):
        rx, ry, rw, rh, rf, rsz, cr, cg, cb = struct.unpack_from("<hhhhhhBBB", data, 8 + i * 24)
        rects.append((rx, ry, rw, rh))
        colors.append((cr, cg, cb))

    union_rect = (0, 0, 0, 0)
    for r in rects:
        union_rect = ww_union(union_rect, r)

    # Exact tactical.cpp:2650-2654: min Y across first max(Count/2, 1) valid frames.
    half_count = max(count // 2, 1)
    half_top_y = -1
    for i in range(min(half_count, count)):
        _, ry, rw, rh = rects[i]
        if rw > 0 and rh > 0 and (half_top_y < 0 or ry < half_top_y):
            half_top_y = ry

    # Exact animtype.cpp:353-364 for full frame range & shadow-halved range.
    def find_biggest(limit: int) -> Tuple[int, Tuple[int, int]]:
        best_sz = 0
        best_f = 0
        for f in range(min(limit, count)):
            sz = rects[f][2] * rects[f][3]
            if sz > best_sz:
                best_sz = sz
                best_f = f
        if count > 0 and best_f < count:
            return best_f, (rects[best_f][2], rects[best_f][3])
        return 0, (0, 0)

    usable_ns = count // 2 if count >= 2 else count
    biggest, biggest_wh = find_biggest(count)
    biggest_ns, biggest_ns_wh = find_biggest(usable_ns)

    return {
        "flags": flags,
        "w": w,
        "h": h,
        "count": count,
        "rects": rects,
        "colors": colors,
        "union_rect": union_rect,
        "rect0": rects[0] if count > 0 else (0, 0, 0, 0),
        "half_top_y": half_top_y,
        "color0": colors[0] if count > 0 else (0, 0, 0),
        "biggest": biggest,
        "biggest_wh": biggest_wh,
        "biggest_ns": biggest_ns,
        "biggest_ns_wh": biggest_ns_wh,
    }


def fmt_rect(r: Tuple[int, int, int, int]) -> str:
    return f"{r[0]},{r[1]},{r[2]},{r[3]}"


def fmt_rgb(c: Tuple[int, int, int]) -> str:
    return f"{c[0]},{c[1]},{c[2]}"


def main(argv: List[str]) -> int:
    ap = argparse.ArgumentParser(description="Build zero-pixel VOXMETA.INI and SHPMETA.INI.")
    ap.add_argument("--game-dir", required=True, help="Game directory (read-only).")
    ap.add_argument("--game-src", required=True, help="Staged game-src directory (read-only).")
    ap.add_argument("--out-dir", required=True, help="Output directory for VOXMETA.INI and SHPMETA.INI.")
    ap.add_argument("--mix-override", action="append", default=[], metavar="NAME=PATH",
                    help="Override a top-level MIX archive (e.g. TKY.MIX=...).")
    ap.add_argument("--loose-override", action="append", default=[], metavar="NAME=PATH",
                    help="Override a loose file (e.g. rules.ini=...).")
    args = ap.parse_args(argv)

    def parse_kv(items: List[str]) -> Dict[str, Path]:
        out: Dict[str, Path] = {}
        for item in items:
            if "=" not in item:
                raise SystemExit(f"Expected NAME=PATH, got {item!r}")
            k, v = item.split("=", 1)
            out[k.strip().upper()] = Path(v.strip())
        return out

    game_dir = Path(args.game_dir)
    game_src = Path(args.game_src)
    out_dir = Path(args.out_dir)
    mix_ovr = parse_kv(args.mix_override)
    loose_ovr = parse_kv(args.loose_override)

    fs = AssetFS(game_dir, game_src, mix_ovr, loose_ovr)

    # Load Rules + Firestorm + YRPARITY + Addon overlays matching init.cpp / rules.cpp:4722-4752
    rules_got = fs.get("RULES.INI")
    art_got = fs.get("ART.INI")
    if not rules_got or not art_got:
        raise SystemExit("RULES.INI or ART.INI not found")
    rules_ini = parse_ini(rules_got[1])
    art_ini = parse_ini(art_got[1])
    overlay_sources = [("RULES.INI", rules_got[0]), ("ART.INI", art_got[0])]

    TYPE_LIST_SECTIONS = (
        "VEHICLETYPES", "AIRCRAFTTYPES", "INFANTRYTYPES", "VOXELANIMS",
        "BUILDINGTYPES", "OVERLAYTYPES", "TERRAINTYPES", "ANIMATIONS",
    )
    all_type_names: Dict[str, List[str]] = {s: [] for s in TYPE_LIST_SECTIONS}
    seen_type_names: Dict[str, Set[str]] = {s: set() for s in TYPE_LIST_SECTIONS}

    def harvest_types(secs: Dict[str, Dict[str, str]]) -> None:
        for s in TYPE_LIST_SECTIONS:
            for nm in ini_list(secs, s):
                if nm not in seen_type_names[s]:
                    seen_type_names[s].add(nm)
                    all_type_names[s].append(nm)

    harvest_types(rules_ini)

    for ov_name, apply_rules, apply_art in (
        ("FIRESTRM.INI", True, False),
        ("ARTFS.INI", False, True),
        ("YRPARITY.INI", True, True),
        ("DROPSHIP.INI", True, True),
        ("TSPIKE.INI", True, True),
        ("HTOL.INI", True, True),
    ):
        ov = fs.get(ov_name)
        if not ov:
            continue
        parsed = parse_ini(ov[1])
        overlay_sources.append((ov_name, ov[0]))
        if apply_rules:
            harvest_types(parsed)
            parse_ini(ov[1], rules_ini)
        if apply_art:
            parse_ini(ov[1], art_ini)

    print("Loaded INIs:", " ".join(f"{k}={v}" for k, v in overlay_sources))

    vehicles = all_type_names["VEHICLETYPES"]
    aircraft = all_type_names["AIRCRAFTTYPES"]
    infantry = all_type_names["INFANTRYTYPES"]
    vanims = all_type_names["VOXELANIMS"]
    buildings = all_type_names["BUILDINGTYPES"]
    overlays = all_type_names["OVERLAYTYPES"]
    terrains = all_type_names["TERRAINTYPES"]
    anims = all_type_names["ANIMATIONS"]
    print(
        f"Types: vehicles={len(vehicles)} aircraft={len(aircraft)} infantry={len(infantry)} "
        f"vanims={len(vanims)} buildings={len(buildings)} overlays={len(overlays)} "
        f"terrains={len(terrains)} anims={len(anims)}"
    )

    # =========================================================================
    # 1. VOXMETA.INI (keyed by uppercase VXL stem)
    # =========================================================================
    vxl_candidates: Set[str] = set()
    for name in vehicles + aircraft + infantry:
        rsec = rules_ini.get(name, {})
        gname = rsec.get("IMAGE", name).strip().upper()
        asec = art_ini.get(gname, {})
        if ini_bool(asec.get("VOXEL"), False):
            vxl_candidates.add(gname)
            vxl_candidates.add(f"{gname}TUR")
            vxl_candidates.add(f"{gname}BARL")
            vxl_candidates.add(f"{gname}W")
            vxl_candidates.add(f"{gname}WO")
        elif ini_bool(rsec.get("TURRET"), False):
            vxl_candidates.add(f"{gname}TUR")
            vxl_candidates.add(f"{gname}BARL")

    for name in vanims:
        rsec = rules_ini.get(name, {})
        if (
            ini_bool(rsec.get("SHAREBODYDATA"), False)
            or ini_bool(rsec.get("SHARETURRETDATA"), False)
            or ini_bool(rsec.get("SHAREBARRELDATA"), False)
        ):
            continue
        gname = rsec.get("IMAGE", name).strip().upper()
        vxl_candidates.add(gname)

    # Also catch any loose/project *.VXL files not already in candidates (e.g. DropPod / custom / WDT)
    for f in fs.loose_map:
        if f.endswith(".VXL"):
            vxl_candidates.add(f[:-4])
    for lbl, src in fs.global_sources:
        if isinstance(src, DirSource):
            for f in src.files:
                if f.endswith(".VXL"):
                    vxl_candidates.add(f[:-4])
    # Also scan [ART] sections declaring Voxel=yes
    for sec, kv in art_ini.items():
        if ini_bool(kv.get("VOXEL"), False):
            vxl_candidates.add(sec)
            vxl_candidates.add(f"{sec}TUR")
            vxl_candidates.add(f"{sec}BARL")
            vxl_candidates.add(f"{sec}W")
            vxl_candidates.add(f"{sec}WO")

    vox_entries: Dict[str, dict] = {}
    vox_sources: Dict[str, int] = {}
    for stem in sorted(vxl_candidates):
        got = fs.get(f"{stem}.VXL")
        if got is None:
            continue
        lbl, raw = got
        meta = parse_vxl_header(raw)
        if meta is None:
            print(f"  WARN: unreadable VXL {stem}.VXL from {lbl}")
            continue
        hva_got = fs.get(f"{stem}.HVA")
        meta["hva_frames"] = parse_hva_frames(hva_got[1]) if hva_got else 0
        meta["source"] = lbl
        vox_entries[stem] = meta
        vox_sources[lbl] = vox_sources.get(lbl, 0) + 1

    # Verify every live Voxel=yes base type resolved
    missing_vox_bases: List[str] = []
    for name in vehicles + aircraft + infantry:
        rsec = rules_ini.get(name, {})
        gname = rsec.get("IMAGE", name).strip().upper()
        if ini_bool(art_ini.get(gname, {}).get("VOXEL"), False) and gname not in vox_entries:
            missing_vox_bases.append(f"{name}(Image={gname})")
    if missing_vox_bases:
        print(f"  NOTE: Voxel=yes bases with no .VXL found ({len(missing_vox_bases)}): {missing_vox_bases}")

    # Also check VoxelAnims non-shared
    missing_vanims: List[str] = []
    for name in vanims:
        rsec = rules_ini.get(name, {})
        if (
            ini_bool(rsec.get("SHAREBODYDATA"), False)
            or ini_bool(rsec.get("SHARETURRETDATA"), False)
            or ini_bool(rsec.get("SHAREBARRELDATA"), False)
        ):
            continue
        gname = rsec.get("IMAGE", name).strip().upper()
        if gname not in vox_entries:
            missing_vanims.append(f"{name}(Image={gname})")
    if missing_vanims:
        print(f"  NOTE: non-shared VoxelAnims with no .VXL found ({len(missing_vanims)}): {missing_vanims}")

    # =========================================================================
    # 2. SHPMETA.INI (keyed by uppercase full filename, e.g. GTTECH.SHP, TREE01.TKY)
    # =========================================================================
    shp_cache: Dict[str, dict] = {}
    shp_sources: Dict[str, int] = {}
    overlay_shapes: Set[str] = set()
    anim_explicit_shapes: Set[str] = set()
    bldg_drawrect_diffs = 0
    bldg_drawrects: Dict[str, Tuple[int, int, int, int]] = {}

    def record_shape(fname: str, got: Tuple[str, bytes]) -> dict:
        up = fname.upper()
        if up in shp_cache:
            return shp_cache[up]
        lbl, raw = got
        meta = parse_shp_header(raw)
        if meta is None:
            raise ValueError(f"Unreadable SHP {up} from {lbl}")
        shp_cache[up] = meta
        shp_sources[lbl] = shp_sources.get(lbl, 0) + 1
        return meta

    # Track building DrawRect across all 5 theaters (exact builtype.cpp:2599-2639).
    for name in buildings:
        rsec = rules_ini.get(name, {})
        gname = rsec.get("IMAGE", name).strip().upper()
        if gname in ("NULL", ""):
            continue
        asec = art_ini.get(gname, {})
        is_th = ini_bool(asec.get("THEATER"), False)
        is_nt = ini_bool(asec.get("NEWTHEATER"), False)
        buildup = asec.get("BUILDUP", "").strip().upper()
        bib = asec.get("BIBSHAPE", "").strip().upper()
        # Also record wall structures' body art for Gpu_Light_Wall_Art_Height
        for th in THEATERS:
            tcode = th[0]
            bfn, bgot = resolve_building_shape(fs, gname, is_th, is_nt, tcode)
            if not bfn or not bgot:
                continue
            bm = record_shape(bfn, bgot)
            # Exact frame-by-frame ww_union matching builtype.cpp:2618-2634
            rect = (0, 0, 0, 0)
            for r in bm["rects"]:
                rect = ww_union(rect, r)
            # Compare against composing pre-unioned UnionRects
            rect_composed = bm["union_rect"]

            if buildup:
                mfn, mgot = resolve_building_shape(fs, buildup, is_th, is_nt, tcode)
                if mfn and mgot:
                    mm = record_shape(mfn, mgot)
                    for r in mm["rects"]:
                        rect = ww_union(rect, r)
                    rect_composed = ww_union(rect_composed, mm["union_rect"])
            if bib:
                # builtype.cpp:1374-1378 uses Retrieve_With_Temperate_Fallback with NewTheater
                ifn, igot = resolve_building_shape(fs, bib, False, is_nt, tcode)
                if ifn and igot:
                    im = record_shape(ifn, igot)
                    rect = ww_union(rect, im["rect0"])
                    rect_composed = ww_union(rect_composed, im["rect0"])

            dr = (rect[0] - bm["w"] // 2, rect[1] - bm["h"] // 2, rect[2], rect[3])
            drc = (rect_composed[0] - bm["w"] // 2, rect_composed[1] - bm["h"] // 2, rect_composed[2], rect_composed[3])
            if dr != drc:
                bldg_drawrect_diffs += 1
                bldg_drawrects[f"{name}.{tcode}"] = dr

    # Overlays (all 5 theaters)
    for name in overlays:
        rsec = rules_ini.get(name, {})
        gname = rsec.get("IMAGE", name).strip().upper()
        if not gname or gname == "NULL":
            continue
        asec = art_ini.get(gname, {})
        is_th = ini_bool(asec.get("THEATER"), False)
        is_nt = ini_bool(asec.get("NEWTHEATER"), False)
        for th in THEATERS:
            fn, got = resolve_building_shape(fs, gname, is_th, is_nt, th[0])
            if fn and got:
                record_shape(fn, got)
                overlay_shapes.add(fn)

    # TerrainTypes (all 5 theaters; note terrtype.cpp uses Name(), not GraphicName!)
    for name in terrains:
        asec = art_ini.get(name, {})
        is_th = ini_bool(asec.get("THEATER"), False)
        for th in THEATERS:
            fn, got = resolve_building_shape(fs, name, is_th, False, th[0])
            if fn and got:
                record_shape(fn, got)

    # Animations (all 5 theaters; GraphicName defaults to Name())
    for name in anims:
        rsec = rules_ini.get(name, {})
        asec = art_ini.get(name, {})
        # AnimTypeClass inherits ObjectTypeClass (Image=) and checks ArtINI for Theater/NewTheater
        gname = rsec.get("IMAGE", asec.get("IMAGE", name)).strip().upper()
        if not gname or gname == "NULL":
            gname = name
        is_th = ini_bool(asec.get("THEATER"), False)
        is_nt = ini_bool(asec.get("NEWTHEATER"), False)
        has_explicit_mid = (
            "MIDDLEFRAMES" in rsec
            or "MIDDLEFRAMES" in asec
            or "MIDDLEFRAME" in rsec
            or "MIDDLEFRAME" in asec
        )
        for th in THEATERS:
            fn, got = resolve_building_shape(fs, gname, is_th, is_nt, th[0])
            if fn and got:
                record_shape(fn, got)
                if has_explicit_mid:
                    anim_explicit_shapes.add(fn)

    # Non-voxel Infantry, Vehicles, Aircraft (for ObjectTypeClass::MaxSize parity, crowds, ragdolls)
    for name in infantry + vehicles + aircraft:
        rsec = rules_ini.get(name, {})
        gname = rsec.get("IMAGE", name).strip().upper()
        asec = art_ini.get(gname, {})
        if ini_bool(asec.get("VOXEL"), False):
            continue
        is_th = ini_bool(asec.get("THEATER"), False)
        is_nt = ini_bool(asec.get("NEWTHEATER"), False)
        for th in THEATERS:
            fn, got = resolve_building_shape(fs, gname, is_th, is_nt, th[0])
            if fn and got:
                record_shape(fn, got)

    # =========================================================================
    # Write outputs (deterministic sorted sections, LF newlines)
    # =========================================================================
    out_dir.mkdir(parents=True, exist_ok=True)
    vox_path = out_dir / "VOXMETA.INI"
    shp_path = out_dir / "SHPMETA.INI"

    with open(vox_path, "w", encoding="ascii", newline="\n") as f:
        f.write("; Generated by modernization/tools/cleanup/build_visual_metadata.py\n")
        f.write("; Option A zero-pixel voxel metadata (keyed by uppercase VXL stem).\n")
        f.write("; Formulas: CenterX=XSize*0.5, CenterY=YSize*0.5+0.5, MaxSize=max(all layer XYZ, 8).\n")
        for stem in sorted(vox_entries):
            m = vox_entries[stem]
            f.write(f"\n[{stem}]\n")
            f.write(f"XSize={m['x']}\n")
            f.write(f"YSize={m['y']}\n")
            f.write(f"ZSize={m['z']}\n")
            f.write(f"LayerCount={m['layer_count']}\n")
            f.write(f"HvaFrames={m['hva_frames']}\n")
            f.write(f"CenterX={m['center_x']:.1f}\n")
            f.write(f"CenterY={m['center_y']:.1f}\n")
            f.write(f"MaxSize={m['max_size']}\n")
            f.write(f"Scale={m['scale']:.6g}\n")
            f.write(f"BoxMin={m['min'][0]:.4f},{m['min'][1]:.4f},{m['min'][2]:.4f}\n")
            f.write(f"BoxMax={m['max'][0]:.4f},{m['max'][1]:.4f},{m['max'][2]:.4f}\n")

    with open(shp_path, "w", encoding="ascii", newline="\n") as f:
        f.write("; Generated by modernization/tools/cleanup/build_visual_metadata.py\n")
        f.write("; Option A zero-pixel ShapeSet metadata (keyed by uppercase art filename).\n")
        f.write("; UnionRect uses Westwood rect.h:Union() (+1 right/bottom growth quirk) over frames 0..Count-1.\n")
        f.write("; HalfTopY=min valid rect.Y over frames 0..max(Count/2,1)-1 (-1 if none), for LightGrow::Wall_Rows.\n")
        f.write("; Biggest/BiggestWH over 0..Count-1; BiggestNS/BiggestNSWH over 0..(Count>=2 ? Count/2 : Count)-1.\n")
        f.write("; [BLDG:<TYPE>.<TH>] emitted ONLY when frame-by-frame ww_union differs from composed UnionRects.\n")
        for fn in sorted(shp_cache):
            m = shp_cache[fn]
            f.write(f"\n[{fn}]\n")
            f.write(f"W={m['w']}\n")
            f.write(f"H={m['h']}\n")
            f.write(f"Count={m['count']}\n")
            f.write(f"UnionRect={fmt_rect(m['union_rect'])}\n")
            f.write(f"Rect0={fmt_rect(m['rect0'])}\n")
            f.write(f"HalfTopY={m['half_top_y']}\n")
            f.write(f"Color0={fmt_rgb(m['color0'])}\n")
            f.write(f"Biggest={m['biggest']}\n")
            f.write(f"BiggestWH={m['biggest_wh'][0]},{m['biggest_wh'][1]}\n")
            f.write(f"BiggestNS={m['biggest_ns']}\n")
            f.write(f"BiggestNSWH={m['biggest_ns_wh'][0]},{m['biggest_ns_wh'][1]}\n")
            if fn in overlay_shapes and m["count"] > 1:
                cset = set(m["colors"])
                if len(cset) > 1:
                    f.write("Colors=" + ";".join(fmt_rgb(c) for c in m["colors"]) + "\n")
            if fn in anim_explicit_shapes and 0 < m["count"] <= 256:
                f.write("FrameWH=" + ";".join(f"{r[2]},{r[3]}" for r in m["rects"]) + "\n")
        for bkey in sorted(bldg_drawrects):
            f.write(f"\n[BLDG:{bkey}]\n")
            f.write(f"DrawRect={fmt_rect(bldg_drawrects[bkey])}\n")

    print(f"Wrote {vox_path}: {len(vox_entries)} VXL sections, {vox_path.stat().st_size} bytes")
    print("  VOX sources:", dict(sorted(vox_sources.items(), key=lambda kv: -kv[1])[:12]))
    print(f"Wrote {shp_path}: {len(shp_cache)} SHP sections (+{len(bldg_drawrects)} [BLDG:*] ww_union overrides), {shp_path.stat().st_size} bytes")
    print(f"  Building DrawRect ww_union quirk overrides: {bldg_drawrect_diffs}")
    print("  SHP sources (top 12):", dict(sorted(shp_sources.items(), key=lambda kv: -kv[1])[:12]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
