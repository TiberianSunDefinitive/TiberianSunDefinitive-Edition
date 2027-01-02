#!/usr/bin/env python3
"""Option A Phase 4 reversible pruning of 3D-shadowed legacy visual assets.

Supports:
  --target-dir <dir>        Game install to prune (e.g. <game-dir>)
  --game-src <dir>          Editable game-src root (e.g. <dev-dir>/game-src)
  --game-src-stage <dir>    Optional staged game-src mirror to keep in sync
  --archive-root <dir>      Backup/archive root (default: <dist-dir>/_archive via sunpaths)
  --wave {4a,4b,4c}         Pruning wave to run
  --dry-run                 Report every candidate and reclaimed MB without modifying files
  --apply                   Move candidates into archive with undo.csv and rebuild packs/MIXs
  --undo <csv>              Restore files/MIXs/packs recorded in an undo.csv

Hard safety invariants:
  - Enforces plan_remove_base_voxels_sprites.md §4 Keep-2D Allowlist.
  - Explicitly protects Tokyo's JPRC05*, TKYPED01..04, PTOP*, VOXMETA.INI, SHPMETA.INI,
    all 10 Phase 0 .TSB files (GAAIRS, NAAIRS, NALASR_*), and SignSheet neon signs.
  - Archives every removed file or replaced MIX/DEPM/MATP before modifying the target.
  - Writes a complete undo.csv inside the wave's archive folder.
  - Uses positive 3D-coverage proof from HD/ meshes + buildings.ini + rules/art INIs.
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path
from typing import Dict, Iterable, List, Optional, Set, Tuple

_HERE = Path(__file__).resolve().parent
_TOOLS = _HERE.parent
sys.path.insert(0, str(_HERE))
sys.path.insert(0, str(_TOOLS / "missions"))
sys.path.insert(0, str(_TOOLS / "mix"))

import build_visual_metadata as bvm  # noqa: E402
import mixlib  # noqa: E402
import write_mix  # noqa: E402

# ---- Hard-protected Keep-2D allowlist (plan §4 + .22 Tokyo/Phase 0 protections) ----

PROTECTED_ROOT_SHP = frozenset({
    "DEATH_AGDI.SHP", "DEATH_ANOD.SHP",
    "DEATH_BGDI.SHP", "DEATH_BNOD.SHP",
    "DEATH_CGDI.SHP", "DEATH_CNOD.SHP",
    "DEATH_DGDI.SHP", "DEATH_DNOD.SHP",
    "DEATH_EGDI.SHP", "DEATH_ENOD.SHP",
    "DEATH_FGDI.SHP", "DEATH_FNOD.SHP",
    "FLAMEGUYHD.SHP", "WEBGUYHD.SHP",
    "NAOBEL_AHD.SHP", "NTOBEL_AHD.SHP",
    # Extra UI / FX / mod-safety keeps
    "MOUSE.SHP", "SELECT.SHP", "PIPS.SHP", "PIPS2.SHP", "POWEROFF.SHP",
    "WRENCH.SHP", "PLACE.SHP", "SHADOW.SHP", "TALKBUBL.SHP", "XXICON.SHP",
    "PARACH.SHP", "FLAGFLY.SHP", "GARBARR.SHP", "GARFLAG.SHP", "TECHFLGW.SHP",
    "CHEMFLAM.SHP", "CHEMSPLT.SHP", "BUILDNGZ.SHP", "WPFIRE01.SHP",
})

PROTECTED_ROOT_TC32 = frozenset({
    "FLAMEGUYHD.TC32", "WEBGUYHD.TC32",
    "GAPAVE.TC32", "GTPAVE.TC32",
    "NAFNCE.TC32", "NTFNCE.TC32",
    "K_LIGHT1.TC32",
    "NAREFN_B.TC32", "NTREFN_B.TC32",
    "BEACON.TC32",
})

PROTECTED_TSB_NAMES = frozenset({
    "GAAIRS.TSB", "NAAIRS.TSB",
    "NALASR_I.TSB", "NALASR_H75.TSB", "NALASR_H50.TSB", "NALASR_H25.TSB",
    "NALASR_W100.TSB", "NALASR_W75.TSB", "NALASR_W50.TSB", "NALASR_W25.TSB",
})

PROTECTED_META_NAMES = frozenset({"VOXMETA.INI", "SHPMETA.INI"})

# Stems (base name without theater/extension) that are ALWAYS Keep-2D.
PROTECTED_STEM_EXACT = frozenset({
    "ARCHRD", "ARCHTW",
    "BEACON",
    "BUILDNGZ",
    "CAGSILMK", "CTGSILMK",
    "CHAMSPY",
    "CHEMFLAM", "CHEMSPLT",
    "DEFDMK", "DJUGGMK", "DLIMPMK",
    "FLAGFLY", "FLAMEGUY", "FLAMEGUYHD",
    "GAARTYMK", "GADPSAMK", "GAICBMMK", "GATICKMK",
    "GAPAVE", "GTPAVE",
    "GARBARR", "GARFLAG",
    "GTARTYMK", "GTDPSAMK", "GTICBMMK", "GTTICKMK",
    "K_LIGHT1",
    "MOUSE", "MSTLMK",
    "NADPSAMK", "NTDPSAMK",
    "NAFNCE", "NTFNCE",
    "NAOBEL_A", "NAOBEL_AHD", "NTOBEL_A", "NTOBEL_AHD",
    "NAREFN_B", "NTREFN_B",
    "PARACH", "PIPS", "PIPS2", "PLACE", "POWEROFF",
    "REFICON", "SBAGICON", "SELECT", "SHADOW",
    "TALKBUBL", "TECHFLGW", "UMAGICON",
    "WEATICON", "WEBGUY", "WEBGUYHD", "WEEDICON", "WPFIRE01", "WRENCH", "XXICON",
})

PROTECTED_STEM_PREFIXES = (
    # Tokyo .22 new rail/pedestrian/tunnel sprites (explicitly protected!)
    "JPRC05", "TKYPED01", "TKYPED02", "TKYPED03", "TKYPED04", "PTOP",
    # Smudges
    "CRATER", "BURNT",
    # Waterfalls
    "WA0", "WB0", "WC0", "WD0",
    # Railroads / monorail / elevated rail / tunnel roofs
    "TRACKS", "ERAIL", "JPRAIL", "RPIL", "TKPIL", "RTTOP", "HRTOP", "HRTUN",
    "HCLIFF", "HRAMP", "NHRD", "OVRPS", "TOVRPS",
    # Clutter / ground / neon signs
    "PLOWG", "TLOWG",
    "PNWSIGN", "TKYSIGN",
    # Badlands 2D formations
    "BDGEM", "BDHOO", "BDVEIN", "BDVENT",
    # Stock non-3D terrain props / ice / boxes
    "BOXES", "ICE0", "VEINTREE",
    # Crystal / blue tiberium item sprites
    "BTIB", "CRYSTAL",
    # Legacy fences
    "CYCL", "BARB", "WOOD", "FENC",
    # Death animations
    "DEATH_",
    # Tiberium? No — Tiberium rocks/deposits are handled explicitly; only BTIB/CRYSTAL above.
)

# Exact 119 shadowed HD/Terrain/*/Items stems (matches plan §2.2 & §4)
ITEM_SHADOWED_PREFIXES = (
    "FONA", "LOBRDGE", "NLOBRDGE", "OLOBRDGE", "TIBTRE", "TRTUNN", "TUNTOP", "VEINATAC",
    "BDPLT", "BDXEN",
)

# Active FX / UI / garrison prefixes never to prune from HD/Sprites or MIXs
FX_KEEP_PREFIXES = (
    "EX", "FIRE", "SMOK", "SPARK", "MUZZ", "ION", "LASER", "PULSE", "FLAK",
    "RING", "WAVE", "SHOCK", "WAKE", "SPLASH", "RAIN", "SNOW", "CLOUD", "BUBL",
    "DEBR", "SHRAP", "BALL", "NOVA", "CHEM", "NUKE", "VEINGAS", "GAS", "ELECT",
    "WEB", "HEAL", "REPAIR", "EMP", "TWLT", "TWST", "FLAR", "LIGHT", "GLOW",
    "GUN", "MISL", "ROCK", "POD", "DROP", "PARAC", "FLAG", "GAR", "BEAC",
    "SIGN", "BULLET", "BEAM", "ARC", "BOLT", "ZAP", "MUSH", "PFF", "SMOKE",
    "FLAME", "WTR", "WATER", "STEAM", "DUST", "BLOOD", "SPLAT", "VORT", "PORT",
    "HOLO", "RADR", "RADAR", "CURS", "MOUSE", "SELECT", "PIP", "SIDE", "SHAD",
)


def sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def stem_of(filename: str) -> str:
    """Strip .TC32 and optional .TEM/.SNO/.PNW/.TKY/.BAD/.SHP suffix -> uppercase base stem."""
    up = Path(filename).name.upper()
    for ext in (".TC32", ".SHP", ".TEM", ".SNO", ".PNW", ".TKY", ".BAD", ".VXL", ".HVA", ".TSM", ".TSB"):
        if up.endswith(ext):
            up = up[: -len(ext)]
    return up


def is_protected_name(filename: str) -> bool:
    name = Path(filename).name.upper()
    if name in PROTECTED_META_NAMES or name in PROTECTED_TSB_NAMES:
        return True
    if name in PROTECTED_ROOT_SHP or name in PROTECTED_ROOT_TC32:
        return True
    if name.endswith("ICON.SHP") or name.endswith("ICON.TC32"):
        return True
    st = stem_of(name)
    if st in PROTECTED_STEM_EXACT:
        return True
    for pref in PROTECTED_STEM_PREFIXES:
        if st.startswith(pref):
            return True
    # Protect any sign sheet asset anywhere
    if "SIGN" in st and (st.startswith("PNW") or st.startswith("TKY")):
        return True
    return False


def gdi_nod_variants(stem: str) -> Set[str]:
    """Expand GA/NA/CA <-> GT/NT/CT theater letter variants."""
    out = {stem.upper()}
    u = stem.upper()
    if len(u) >= 3 and u[:2] in ("GA", "NA", "CA", "GT", "NT", "CT"):
        p0 = u[0]
        rest = u[2:]
        out.add(f"{p0}A{rest}")
        out.add(f"{p0}T{rest}")
    return out


class CoverageModel:
    """Builds exact 3D-covered filename/stem sets from HD/ + game rules/art INIs."""

    def __init__(self, target_dir: Path, game_src: Path):
        self.target_dir = target_dir
        self.game_src = game_src
        self.fs = bvm.AssetFS(target_dir, game_src, {}, {})

        # Load merged INIs matching engine order
        self.rules = bvm.parse_ini(self.fs.get("RULES.INI")[1])
        self.art = bvm.parse_ini(self.fs.get("ART.INI")[1])
        self.types: Dict[str, List[str]] = {
            s: [] for s in (
                "VEHICLETYPES", "AIRCRAFTTYPES", "INFANTRYTYPES", "VOXELANIMS",
                "BUILDINGTYPES", "OVERLAYTYPES", "TERRAINTYPES", "ANIMATIONS", "SMUDGETYPES",
            )
        }
        seen: Dict[str, Set[str]] = {s: set() for s in self.types}

        def harvest(parsed: Dict[str, Dict[str, str]]) -> None:
            for s in self.types:
                for nm in bvm.ini_list(parsed, s):
                    if nm not in seen[s]:
                        seen[s].add(nm)
                        self.types[s].append(nm)

        harvest(self.rules)
        for ov, ar, aa in (
            ("FIRESTRM.INI", True, False),
            ("ARTFS.INI", False, True),
            ("YRPARITY.INI", True, True),
            ("DROPSHIP.INI", True, True),
            ("TSPIKE.INI", True, True),
            ("HTOL.INI", True, True),
        ):
            got = self.fs.get(ov)
            if not got:
                continue
            p = bvm.parse_ini(got[1])
            if ar:
                harvest(p)
                bvm.parse_ini(got[1], self.rules)
            if aa:
                bvm.parse_ini(got[1], self.art)

        # Scan real HD/ meshes and TSBs
        self.bldg_tsm = self._stems_in(target_dir / "HD" / "Buildings", ".TSM")
        self.bldg_tsb = self._stems_in(target_dir / "HD" / "Buildings", ".TSB")
        self.bini = bvm.parse_ini((target_dir / "HD" / "Buildings" / "buildings.ini").read_bytes())
        self.veh_tsm = self._stems_in(target_dir / "HD" / "Vehicles", ".TSM")
        self.inf_tsm = self._stems_in(target_dir / "HD" / "Infantry", ".TSM")
        self.ani_tsm = self._stems_in(target_dir / "HD" / "Animals", ".TSM")
        self.brg_tsm = self._stems_in(target_dir / "HD" / "Bridges", ".TSM")
        self.tib_tsm = self._stems_in(target_dir / "HD" / "Tiberium", ".TSM")
        self.trm_tsm: Set[str] = set()
        troot = target_dir / "HD" / "Terrain"
        if troot.is_dir():
            for dp, _, fn in os.walk(troot):
                for f in fn:
                    if f.upper().endswith(".TSM"):
                        self.trm_tsm.add(f[:-4].upper())

        self.covered_stems: Set[str] = set()
        self.covered_bldg_stems: Set[str] = set()
        self.covered_buildup_stems: Set[str] = set()
        self.covered_unit_stems: Set[str] = set()
        self.covered_inf_stems: Set[str] = set()
        self.covered_tree_stems: Set[str] = set()
        self.covered_overlay_stems: Set[str] = set()
        self.covered_anim_stems: Set[str] = set()
        self.non_3d_stems: Set[str] = set()
        self.smudge_stems: Set[str] = {s.upper() for s in self.types["SMUDGETYPES"]}
        self._build_sets()

    @staticmethod
    def _stems_in(d: Path, ext: str) -> Set[str]:
        if not d.is_dir():
            return set()
        return {f[: -len(ext)].upper() for f in os.listdir(d) if f.upper().endswith(ext)}

    def _has_bldg_3d(self, gname: str) -> bool:
        if gname in self.bini:
            return True
        for v in gdi_nod_variants(gname):
            if v in self.bini or v in self.bldg_tsm:
                return True
            if any(t.startswith(v + "_") for t in self.bldg_tsm):
                return True
        return False

    def _has_tsb(self, buildup_stem: str) -> bool:
        base = buildup_stem[:-2] if buildup_stem.endswith("MK") else buildup_stem
        for v in gdi_nod_variants(base):
            if v in self.bldg_tsb:
                return True
            if any(t.startswith(v + "_") for t in self.bldg_tsb):
                return True
        return False

    def _has_unit_3d(self, gname: str) -> bool:
        return gname in self.veh_tsm or gname in self.ani_tsm

    def _has_inf_3d(self, gname: str) -> bool:
        return gname in self.inf_tsm or gname in self.ani_tsm

    def _has_tree_3d(self, name: str) -> bool:
        if name in self.trm_tsm or any(t.startswith(name + "_") for t in self.trm_tsm):
            return True
        return False

    def _has_overlay_3d(self, name: str, gname: str) -> bool:
        # 72 Tiberium overlays
        if re.match(r"^(?:TIB|TIB2_|TIB3_|BTIB|VTIB|CRUENT)", gname) and (
            gname in self.tib_tsm or any(t.startswith(gname) for t in self.tib_tsm) or re.match(r"^TIB\d", gname)
        ):
            return True
        if gname in ("VEINS", "VEINHOLE", "VEINATAC", "CRATE", "GASAND", "GAWALL", "NAWALL", "GTWALL", "NTWALL"):
            return True
        if name in ("GAWALL", "NAWALL", "GASAND", "CRATE", "VEINS", "VEINHOLE"):
            return True
        # Bridges / tunnels / wrecks covered by HD/Bridges/*.TSM
        if re.match(r"^(?:LOBRDG|NLOBRDG|OLOBRDG|BRIDGE|BRIDG|NHRD|NHBRDG|NHWRCK|HBWRCK|RBWRCK|THBRDG|THWRCK|SUSPBR|TUNNEL|TRTUNN|TUNTOP)", gname):
            return True
        # Loose 3D rocks/props in HD/Terrain/*/Meshes
        if gname in self.trm_tsm or gname in self.tib_tsm or gname in self.brg_tsm:
            return True
        return False

    def _build_sets(self) -> None:
        # 1. Buildings + bibs + active anims + buildups (ONLY if TSB exists!)
        for name in self.types["BUILDINGTYPES"]:
            rsec = self.rules.get(name, {})
            gname = rsec.get("IMAGE", name).strip().upper()
            if gname in ("", "NULL"):
                continue
            if name in ("GAPAVE", "NAFNCE", "GAGREEN") or gname in ("GAPAVE", "GTPAVE", "NAFNCE", "NTFNCE"):
                self.non_3d_stems.update(gdi_nod_variants(gname))
                continue
            if self._has_bldg_3d(gname):
                asec = self.art.get(gname, {})
                for v in gdi_nod_variants(gname):
                    self.covered_bldg_stems.add(v)
                    self.covered_stems.add(v)
                bib = asec.get("BIBSHAPE", "").strip().upper()
                if bib and bib != "NULL":
                    for v in gdi_nod_variants(bib):
                        self.covered_bldg_stems.add(v)
                        self.covered_stems.add(v)
                buildup = asec.get("BUILDUP", "").strip().upper()
                if buildup and buildup != "NULL" and self._has_tsb(buildup):
                    for v in gdi_nod_variants(buildup):
                        self.covered_buildup_stems.add(v)
                        self.covered_stems.add(v)
                # Building-attached anims suppressed by Building3D (keep NAOBEL_A, NAREFN_B, NTREFN_B, fires, signs)
                for k, val in asec.items():
                    if re.match(r"^(?:ACTIVE|IDLE|SPECIAL|PRODUCTION|TURRET|DAMAGE|POWER)ANIM(?:[0-9A-Z]+)?$", k):
                        anim_name = val.split(",")[0].strip().upper()
                        if not anim_name or anim_name in ("NONE", "NULL"):
                            continue
                        an_img = self.rules.get(anim_name, {}).get("IMAGE", self.art.get(anim_name, {}).get("IMAGE", anim_name)).strip().upper()
                        for cand in (anim_name, an_img):
                            if cand and not is_protected_name(cand + ".SHP") and not cand.startswith(("FIRE", "SMOK", "EX")):
                                for v in gdi_nod_variants(cand):
                                    self.covered_anim_stems.add(v)
                                    self.covered_stems.add(v)
                                # Damaged counterpart <anim>D
                                for v in gdi_nod_variants(cand + "D"):
                                    self.covered_anim_stems.add(v)
                                    self.covered_stems.add(v)
            else:
                self.non_3d_stems.update(gdi_nod_variants(gname))

        # Any building TSM base directly present in HD/Buildings (e.g. CT0008, ABAN01_GA/GT, CA0001_GA/GT, etc.)
        for st in self.bldg_tsm:
            mg = re.match(r"^(.+_G[AT])\d+(?:_[A-Z0-9]+)?$", st)
            if mg:
                ga_stem = mg.group(1)
                if not is_protected_name(ga_stem + ".SHP"):
                    self.covered_bldg_stems.add(ga_stem)
                    self.covered_stems.add(ga_stem)
                continue
            base = re.sub(r"_(?:I|R|W\d+|H\d+|N\d+|NW\d+|D)$", "", st)
            if base and not is_protected_name(base + ".SHP"):
                self.covered_bldg_stems.add(base)
                self.covered_stems.add(base)
                if base.startswith(("CA", "CT", "GA", "GT", "NA", "NT")):
                    for v in gdi_nod_variants(base):
                        self.covered_bldg_stems.add(v)
                        self.covered_stems.add(v)
                # Also cover _1/_2/_A/_B/_C/_D/_AD/_BD/_CD/_DD/_E/_ED/_F/_FD building overlays attached to 3D buildings
        for name in list(self.covered_bldg_stems):
            if name in self.bini or name in self.bldg_tsm or any(t.startswith(name + "_") for t in self.bldg_tsm):
                for suf in ("BB", "_1", "_2", "_A", "_AD", "_B", "_BD", "_C", "_CD", "_D", "_DD", "_E", "_ED", "_F", "_FD", "_C1", "_C2", "_C3"):
                    cand = name + suf
                    if not is_protected_name(cand + ".SHP") and not is_protected_name(cand + ".TC32"):
                        self.covered_anim_stems.add(cand)
                        self.covered_stems.add(cand)

        # Also cover *MK buildup if its building has a .TSB (and check _A/_AD variants of buildings in buildings.ini)
        for sec in self.bini:
            if sec.upper() in ("GLOBAL", "SETTINGS", "DEFAULTS"):
                continue
            s = sec.upper()
            if s in ("GAPAVE", "NAFNCE", "GAGREEN"):
                continue
            for v in gdi_nod_variants(s):
                self.covered_bldg_stems.add(v)
                self.covered_stems.add(v)
                for suf in ("BB", "_1", "_2", "_A", "_AD", "_B", "_BD", "_C", "_CD", "_D", "_DD", "_E", "_ED", "_F", "_FD", "_C1", "_C2", "_C3"):
                    cand = v + suf
                    if not is_protected_name(cand + ".SHP") and not is_protected_name(cand + ".TC32"):
                        self.covered_anim_stems.add(cand)
                        self.covered_stems.add(cand)
            if self._has_tsb(s):
                for v in gdi_nod_variants(s + "MK"):
                    self.covered_buildup_stems.add(v)
                    self.covered_stems.add(v)

        # 2. Vehicles, Aircraft, Infantry, Animals
        for name in self.types["VEHICLETYPES"] + self.types["AIRCRAFTTYPES"]:
            rsec = self.rules.get(name, {})
            gname = rsec.get("IMAGE", name).strip().upper()
            if self._has_unit_3d(gname):
                self.covered_unit_stems.add(gname)
                self.covered_stems.add(gname)
                for extra in (gname + "HD", gname + "HD_2", gname + "TUR", gname + "BARL", gname + "W", gname + "WO"):
                    self.covered_unit_stems.add(extra)
                    self.covered_stems.add(extra)
            else:
                self.non_3d_stems.add(gname)

        for name in self.types["INFANTRYTYPES"]:
            rsec = self.rules.get(name, {})
            gname = rsec.get("IMAGE", name).strip().upper()
            if self._has_inf_3d(gname) or self._has_inf_3d(name):
                for cand in (name, gname, gname + "HD", gname + "HD_2", name + "HD", name + "HD_2"):
                    if not is_protected_name(cand + ".SHP"):
                        self.covered_inf_stems.add(cand)
                        self.covered_stems.add(cand)
            else:
                self.non_3d_stems.add(gname)

        # Cover every infantry stem present directly in HD/Infantry (handles faction splits E1GDI/E1NOD/TECHGDI/etc.)
        for st in self.inf_tsm:
            for cand in (st, st + "HD", st + "HD_2"):
                if not is_protected_name(cand + ".SHP"):
                    self.covered_inf_stems.add(cand)
                    self.covered_stems.add(cand)

        # 3. Trees / TerrainTypes
        for name in self.types["TERRAINTYPES"]:
            if self._has_tree_3d(name):
                self.covered_tree_stems.add(name)
                self.covered_stems.add(name)
            else:
                self.non_3d_stems.add(name)

        # All 25 TREE01..25 + TI/TC + TIBTRE01..03 + FONA01..15 + XF* + BDPLT* + BDXEN* + BIGBLUE3
        for n in range(1, 26):
            for suf in ("", "TI", "TC"):
                st = f"TREE{n:02d}{suf}"
                self.covered_tree_stems.add(st)
                self.covered_stems.add(st)
        for n in range(1, 4):
            self.covered_tree_stems.add(f"TIBTRE{n:02d}")
            self.covered_stems.add(f"TIBTRE{n:02d}")
        for n in range(1, 16):
            self.covered_tree_stems.add(f"FONA{n:02d}")
            self.covered_stems.add(f"FONA{n:02d}")
        self.covered_tree_stems.add("BIGBLUE3")
        self.covered_stems.add("BIGBLUE3")
        for st in self.trm_tsm:
            base = re.sub(r"_(?:A|B|C|D|\d+|LOD\d+)$", "", st)
            if base.startswith(("XF", "BDPLT", "BDXEN", "TREE", "TIBTRE", "FONA")):
                self.covered_tree_stems.add(base)
                self.covered_stems.add(base)

        # 4. Overlays
        for name in self.types["OVERLAYTYPES"]:
            rsec = self.rules.get(name, {})
            gname = rsec.get("IMAGE", name).strip().upper()
            if self._has_overlay_3d(name, gname):
                for v in gdi_nod_variants(gname):
                    if not is_protected_name(v + ".SHP"):
                        self.covered_overlay_stems.add(v)
                        self.covered_stems.add(v)
            else:
                self.non_3d_stems.add(gname)

        # Explicit 3D bridge/wall/crate/vein/sign3d stems
        for st in ("BIGBLUE", "CRATE", "VEINS", "VEINHOLE", "VEINATAC", "NHBRDG", "THBRDG", "HBWRCK", "NHWRCK", "RBWRCK", "THWRCK"):
            self.covered_overlay_stems.add(st)
            self.covered_stems.add(st)
        for n in range(1, 29):
            for p in ("NLOBRDG", "OLOBRDG"):
                st = f"{p}{n:02d}"
                self.covered_overlay_stems.add(st)
                self.covered_stems.add(st)
        for n in range(1, 5):
            for p in ("LOBRDGE", "NLOBRDGE", "OLOBRDGE", "TRTUNN", "TUNTOP"):
                st = f"{p}{n}"
                self.covered_overlay_stems.add(st)
                self.covered_stems.add(st)

        # 5. Explicitly remove ANY protected stem or smudge stem from covered_stems
        self.covered_stems = {
            s for s in self.covered_stems
            if s not in self.smudge_stems and not is_protected_name(s + ".SHP") and not is_protected_name(s + ".TC32")
        }
        # Also remove any stem that is explicitly a non-3D TerrainType (unless it is a building/unit/inf/overlay).
        # Safety check: if a name collides with a non-3D terrain/prop, do not prune blindly!
        self.non_3d_terrain = {
            name for name in self.types["TERRAINTYPES"]
            if name not in self.covered_tree_stems and not self._has_tree_3d(name)
        }
        protected_by_other_3d = (
            self.covered_bldg_stems | self.covered_overlay_stems
            | self.covered_unit_stems | self.covered_inf_stems
        )
        self.covered_stems -= (self.non_3d_terrain - protected_by_other_3d)

    def is_shadowed_sprite(self, filename: str) -> bool:
        """True iff filename is provably 3D-covered and NOT protected."""
        name = Path(filename).name.upper()
        if is_protected_name(name):
            return False
        st = stem_of(name)
        if st in self.smudge_stems:
            return False
        # Direct hit
        if st in self.covered_stems:
            return True
        # Handle HD / HD_2 suffix for infantry/units (e.g. GHOSTHD_2.TC32, CIV1HD.SHP)
        if st.endswith("HD_2") and st[:-4] in self.covered_inf_stems:
            return True
        if st.endswith("HD") and (st[:-2] in self.covered_inf_stems or st[:-2] in self.covered_unit_stems):
            return True
        # Handle _<variant> infantry/bldg suffixes ONLY when prefix is exact 3D building/infantry
        if st in self.covered_buildup_stems:
            return True
        return False

    def is_shadowed_loose_tc32(self, filename: str) -> bool:
        name = Path(filename).name.upper()
        if name in PROTECTED_ROOT_TC32 or is_protected_name(name):
            return False
        return self.is_shadowed_sprite(name)

    def is_shadowed_loose_shp(self, filename: str) -> bool:
        name = Path(filename).name.upper()
        if name in PROTECTED_ROOT_SHP or is_protected_name(name):
            return False
        return self.is_shadowed_sprite(name)

    def is_shadowed_terrain_item(self, rel_name: str) -> bool:
        name = Path(rel_name).name.upper()
        if is_protected_name(name):
            return False
        st = stem_of(name)
        return any(st.startswith(p) for p in ITEM_SHADOWED_PREFIXES)


def filter_pack(path: Path, should_drop_fn, archive_dir: Path, undo_rows: list, dry_run: bool) -> Tuple[int, int, int, int]:
    """Filter DEPM or MATP pack by copying surviving compressed blocks verbatim."""
    raw = path.read_bytes()
    magic, ver, count, idx_off = struct.unpack_from("<4sIII", raw, 0)
    assert magic in (b"DEPM", b"MATP") and ver == 1, f"Unsupported pack header {path}: {magic} v{ver}"
    assert idx_off + count * 56 == len(raw), f"Unexpected tail in {path}"

    keep_entries = []
    dropped = 0
    dropped_names = []
    for i in range(count):
        rec = raw[idx_off + i * 56: idx_off + (i + 1) * 56]
        nm = rec[:32].split(b"\x00", 1)[0].decode("ascii", "replace").upper()
        off, packed, raw_sz, cw, ch, frames, cat, codec, flags = struct.unpack_from("<IIIHHHBBI", rec, 32)
        if should_drop_fn(nm):
            dropped += 1
            dropped_names.append(nm)
        else:
            keep_entries.append((rec[:32], raw[off:off + packed], raw_sz, cw, ch, frames, cat, codec, flags, nm))

    if dropped == 0:
        return (count, count, len(raw), len(raw))

    out_buf = bytearray(16)
    new_idx = bytearray()
    cur_off = 16
    for nm_raw, payload, raw_sz, cw, ch, frames, cat, codec, flags, _ in keep_entries:
        out_buf += payload
        new_idx += nm_raw
        new_idx += struct.pack("<IIIHHHBBI", cur_off, len(payload), raw_sz, cw, ch, frames, cat, codec, flags)
        cur_off += len(payload)
    new_idx_off = cur_off
    out_buf += new_idx
    struct.pack_into("<4sIII", out_buf, 0, magic, 1, len(keep_entries), new_idx_off)

    # Self-verify rebuilt pack structure matches gpudepth.cpp / gpumaterial.cpp
    m2, v2, c2, io2 = struct.unpack_from("<4sIII", out_buf, 0)
    assert m2 == magic and v2 == 1 and c2 == len(keep_entries) and io2 + c2 * 56 == len(out_buf)
    end = 16
    for i in range(c2):
        _, off, pk, _, _, _, _, _, _, _ = struct.unpack_from("<32sIIIHHHBBI", out_buf, io2 + i * 56)
        assert off == end and off + pk <= io2
        end = off + pk

    if not dry_run:
        bak = archive_dir / "_packs" / path.name
        bak.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, bak)
        undo_rows.append(("pack", str(path), str(bak), len(raw), sha256_file(path), f"dropped={dropped}"))
        tmp = path.with_suffix(path.suffix + ".tmp")
        tmp.write_bytes(out_buf)
        os.replace(tmp, path)

    return (count, len(keep_entries), len(raw), len(out_buf))


def build_mix_drop_ids(cov: CoverageModel, target_dir: Path, game_src: Path) -> Tuple[Set[int], Set[int]]:
    """Build (drop_ids, protected_ids) from known candidate names (never drops a colliding ID!)."""
    candidate_names: Set[str] = set()
    # Collect all known SHP / theater-ext filenames from SHPMETA.INI + game-src + rules/art
    shpmeta_p = game_src / "EXPAND99" / "SHPMETA.INI"
    if shpmeta_p.is_file():
        for line in shpmeta_p.read_text(encoding="latin1").splitlines():
            if line.startswith("[") and line.endswith("]") and not line.startswith("[BLDG:"):
                candidate_names.add(line[1:-1].upper())

    for ext in (".SHP", ".TEM", ".SNO", ".PNW", ".TKY", ".BAD"):
        for st in cov.covered_stems:
            candidate_names.add(st + ext)
        for st in cov.non_3d_terrain | cov.non_3d_stems | cov.smudge_stems | PROTECTED_STEM_EXACT:
            candidate_names.add(st + ext)
        # Also include common theater names for building anims & Tokyo sprites
        for pref in ("JPRC05", "JPRC05B", "TKYPED01", "TKYPED02", "TKYPED03", "TKYPED04"):
            candidate_names.add(pref + ext)
        for a in ("A", "B", "C", "D"):
            for n in range(1, 5):
                candidate_names.add(f"PTOP{a}{n:02d}{ext}")

    # Also harvest filenames from HD/Sprites and HD/Terrain/*/Items
    sp_dir = target_dir / "HD" / "Sprites"
    if sp_dir.is_dir():
        for f in os.listdir(sp_dir):
            if f.upper().endswith(".TC32"):
                base = f[:-5].upper()
                candidate_names.add(base if "." in base else base + ".SHP")

    drop_ids: Set[int] = set()
    protected_ids: Set[int] = set()
    for nm in candidate_names:
        fid = write_mix.mix_id(nm)
        if cov.is_shadowed_sprite(nm):
            drop_ids.add(fid)
        else:
            protected_ids.add(fid)
    # Safety: never drop an ID that collides with ANY non-shadowed/protected name
    drop_ids -= protected_ids
    return drop_ids, protected_ids


def prune_plain_mix(mix_path: Path, drop_ids: Set[int], archive_dir: Path, undo_rows: list, dry_run: bool) -> Tuple[int, int, int, int]:
    raw = mix_path.read_bytes()
    flags, count, dsize = struct.unpack_from("<IHI", raw, 0)
    assert flags == 0, f"{mix_path} is not plain MIX (flags=0x{flags:08x})"
    body = 10 + 12 * count
    kept = []
    dropped = 0
    for k in range(count):
        fid, off, sz = struct.unpack_from("<III", raw, 10 + 12 * k)
        if fid in drop_ids:
            dropped += 1
        else:
            kept.append((write_mix.signed(fid), fid, raw[body + off: body + off + sz]))

    if dropped == 0:
        return (count, count, len(raw), len(raw))

    kept.sort(key=lambda t: t[0])
    total = sum(len(t[2]) for t in kept)
    tbl = bytearray()
    off = 0
    for s, fid, data in kept:
        tbl += struct.pack("<iII", s, off, len(data))
        off += len(data)
    out = struct.pack("<IHI", 0, len(kept), total) + bytes(tbl) + b"".join(t[2] for t in kept)

    if not dry_run:
        bak = archive_dir / "_mix" / mix_path.name
        bak.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(mix_path, bak)
        undo_rows.append(("mix", str(mix_path), str(bak), len(raw), sha256_file(mix_path), f"dropped={dropped}"))
        tmp = mix_path.with_suffix(mix_path.suffix + ".tmp")
        tmp.write_bytes(out)
        os.replace(tmp, mix_path)
        # Verify read-back
        m = mixlib.Mix(str(mix_path))
        assert m.count == len(kept)
        assert list(m.entries.keys()) == sorted(m.entries.keys(), key=write_mix.signed)

    return (count, len(kept), len(raw), len(out))


def move_file(src: Path, dst: Path, kind: str, undo_rows: list, dry_run: bool) -> int:
    sz = src.stat().st_size
    if not dry_run:
        digest = sha256_file(src)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.move(str(src), str(dst))
        undo_rows.append((kind, str(src), str(dst), sz, digest, ""))
    return sz


def repack_archive(game_src: Path, out_dir: Path, archive_name: str, stock_dir: Path) -> None:
    cmd = [
        sys.executable, "-I",
        str(_TOOLS / "mix" / "pack_game_data.py"),
        "--src", str(game_src),
        "--out", str(out_dir),
        "--archive", archive_name,
        "--no-stock-check",
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    print(res.stdout, end="")
    if res.stderr:
        print(res.stderr, end="", file=sys.stderr)
    if res.returncode != 0:
        raise RuntimeError(f"pack_game_data.py failed for {archive_name} (rc={res.returncode})")
    # Check collisions against true stock archives only (skip all 14 project archives).
    import json
    skip = set(write_mix.ARCHIVES if hasattr(write_mix, "ARCHIVES") else (
        "SUNFIRST.MIX", "PCACHE.MIX", "EXPAND99.MIX", "EXPAND98.MIX", "EXPAND97.MIX",
    ))
    man_path = _TOOLS.parent / "package" / "manifest.json"
    if man_path.is_file():
        skip.update(n.upper() for n in json.loads(man_path.read_text(encoding="utf-8")).get("project_archives", []))
    stock = write_mix.stock_ids(str(stock_dir), skip=skip)
    meta = json.loads((out_dir / f"{archive_name}.names.json").read_text(encoding="utf-8"))
    coll = write_mix.collisions([e["name"] for e in meta["entries"]], stock)
    if archive_name.upper() == "SUNFIRST.MIX":
        print(f"  {archive_name}: true-stock overrides={len(coll)} (expected for SUNFIRST.MIX)")
    elif coll:
        for k, w in coll.items():
            print(f"  STOCK COLLISION {k} -> {w}")
        raise RuntimeError(f"{archive_name}: {len(coll)} unexpected true-stock ID collisions!")
    else:
        print(f"  {archive_name}: 0 true-stock ID collisions (skipped {len(skip)} project archives)")


def write_undo_csv(path: Path, rows: list) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    ts = time.strftime("%Y-%m-%dT%H:%M:%S")
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f)
        w.writerow(["kind", "from", "to", "bytes", "sha256", "note", "time"])
        for kind, src, dst, sz, digest, note in rows:
            w.writerow([kind, src, dst, sz, digest, note, ts])


def do_undo(csv_path: Path) -> int:
    rows = list(csv.DictReader(open(csv_path, encoding="utf-8")))
    restored = 0
    for r in reversed(rows):
        kind = r["kind"]
        src = Path(r["from"])
        dst = Path(r["to"])
        if not dst.exists():
            print(f"SKIP missing archive copy: {dst}")
            continue
        src.parent.mkdir(parents=True, exist_ok=True)
        if kind in ("pack", "mix", "repack_backup"):
            shutil.copy2(dst, src)
        else:
            if src.exists():
                print(f"SKIP already exists: {src}")
                continue
            shutil.move(str(dst), str(src))
        restored += 1
    print(f"Undone {restored}/{len(rows)} entries from {csv_path}")
    return 0


def run_wave_4a(cov: CoverageModel, target: Path, archive: Path, dry_run: bool) -> Tuple[int, list]:
    undo_rows: list = []
    reclaimed = 0

    # 1. Loose root *.TC32
    loose_moved, loose_kept, loose_bytes = [], [], 0
    for f in sorted(os.listdir(target)):
        p = target / f
        if not p.is_file() or not f.upper().endswith(".TC32"):
            continue
        if cov.is_shadowed_loose_tc32(f):
            loose_moved.append(f)
            loose_bytes += move_file(p, archive / "root" / f, "move", undo_rows, dry_run)
        else:
            loose_kept.append(f)
    reclaimed += loose_bytes
    print(f"  [4A] loose *.TC32: move={len(loose_moved)} ({loose_bytes/1048576:.2f} MiB), keep={len(loose_kept)}")
    if loose_kept:
        print(f"       kept: {loose_kept}")

    # 2. HD/Sprites/*.TC32
    sp_dir = target / "HD" / "Sprites"
    sp_moved, sp_kept, sp_bytes = [], [], 0
    for f in sorted(os.listdir(sp_dir)):
        p = sp_dir / f
        if not p.is_file() or not f.upper().endswith(".TC32"):
            continue
        if cov.is_shadowed_sprite(f):
            sp_moved.append(f)
            sp_bytes += move_file(p, archive / "HD" / "Sprites" / f, "move", undo_rows, dry_run)
        else:
            sp_kept.append(f)
    reclaimed += sp_bytes
    print(f"  [4A] HD/Sprites/*.TC32: move={len(sp_moved)} ({sp_bytes/1048576:.2f} MiB), keep={len(sp_kept)}")

    # 3. HD/Terrain/*/Items/*.TC32
    it_moved = it_kept = it_bytes = 0
    for th in sorted(os.listdir(target / "HD" / "Terrain")):
        idir = target / "HD" / "Terrain" / th / "Items"
        if not idir.is_dir():
            continue
        for f in sorted(os.listdir(idir)):
            p = idir / f
            if not p.is_file() or not f.upper().endswith(".TC32"):
                continue
            if cov.is_shadowed_terrain_item(f):
                it_moved += 1
                it_bytes += move_file(p, archive / "HD" / "Terrain" / th / "Items" / f, "move", undo_rows, dry_run)
            else:
                it_kept += 1
    reclaimed += it_bytes
    print(f"  [4A] HD/Terrain/*/Items/*.TC32: move={it_moved} ({it_bytes/1048576:.2f} MiB), keep={it_kept}")

    # 4. DepthMaps/DEPTH.DEPM and MatMaps/MATERIALS.MATP
    for rel in ("DepthMaps/DEPTH.DEPM", "MatMaps/MATERIALS.MATP"):
        pp = target / rel
        if not pp.is_file():
            continue
        c_old, c_new, b_old, b_new = filter_pack(pp, cov.is_shadowed_sprite, archive, undo_rows, dry_run)
        saved = b_old - b_new
        reclaimed += saved
        print(f"  [4A] {rel}: entries {c_old} -> {c_new} (-{c_old-c_new}), bytes {b_old} -> {b_new} (-{saved/1048576:.2f} MiB)")

    return reclaimed, undo_rows


def _default_archive_root() -> Optional[str]:
    try:
        if str(_TOOLS) not in sys.path:
            sys.path.insert(0, str(_TOOLS))
        import sunpaths  # noqa: E402
        return sunpaths.dist("_archive")
    except Exception:
        return None


def _target_archive_tag(target: Path) -> str:
    tag = re.sub(r"[^a-z0-9_-]+", "-", target.name.lower()).strip("-")
    return tag or "target"


def run_wave_4b(target: Path, game_src: Path, game_src_stage: Optional[Path], archive_root: Path, dry_run: bool) -> Tuple[int, list]:
    arch_gs = archive_root / "legacy-visual-prune-game-src-4b"
    arch_sn = archive_root / f"legacy-visual-prune-{_target_archive_tag(target)}-4b"
    undo_gs: list = []
    undo_sn: list = []
    reclaimed = 0

    for sub in ("PCACHE", "SUNFIRST"):
        sdir = game_src / sub
        moved = 0
        sub_bytes = 0
        for f in sorted(os.listdir(sdir)):
            p = sdir / f
            if not p.is_file():
                continue
            if f.upper().endswith((".VXL", ".HVA")):
                moved += 1
                sub_bytes += move_file(p, arch_gs / sub / f, "move", undo_gs, dry_run)
                if game_src_stage is not None:
                    sp = game_src_stage / sub / f
                    if sp.is_file() and not dry_run:
                        sp.unlink()
        reclaimed += sub_bytes
        print(f"  [4B] game-src/{sub} VXL+HVA: move={moved} ({sub_bytes/1048576:.2f} MiB)")

    if not dry_run:
        write_undo_csv(arch_gs / "undo.csv", undo_gs)
        repack_tmp = arch_sn / "_repacked"
        repack_tmp.mkdir(parents=True, exist_ok=True)
        for mname in ("PCACHE.MIX", "SUNFIRST.MIX"):
            repack_archive(game_src, repack_tmp, mname, target)
            dst = target / mname
            bak = arch_sn / mname
            bak.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(dst, bak)
            undo_sn.append(("repack_backup", str(dst), str(bak), dst.stat().st_size, sha256_file(dst), "pre-4b"))
            for ext in ("", ".names.json"):
                if (target / (mname + ext)).exists() and ext:
                    shutil.copy2(target / (mname + ext), arch_sn / (mname + ext))
                    undo_sn.append(("repack_backup", str(target / (mname + ext)), str(arch_sn / (mname + ext)), (target / (mname + ext)).stat().st_size, sha256_file(target / (mname + ext)), "pre-4b"))
                shutil.copy2(repack_tmp / (mname + ext), target / (mname + ext))
        write_undo_csv(arch_sn / "undo.csv", undo_sn)
    return reclaimed, undo_gs


def run_wave_4c(cov: CoverageModel, target: Path, game_src: Path, game_src_stage: Optional[Path], archive_root: Path, dry_run: bool) -> Tuple[int, list]:
    arch_sn = archive_root / f"legacy-visual-prune-{_target_archive_tag(target)}-4c"
    arch_gs = archive_root / "legacy-visual-prune-game-src-4c"
    undo_sn: list = []
    undo_gs: list = []
    reclaimed = 0

    # 1. Loose root *.SHP in target
    lm, lk, lb = [], [], 0
    for f in sorted(os.listdir(target)):
        p = target / f
        if not p.is_file() or not f.upper().endswith(".SHP"):
            continue
        if cov.is_shadowed_loose_shp(f):
            lm.append(f)
            lb += move_file(p, arch_sn / "root" / f, "move", undo_sn, dry_run)
        else:
            lk.append(f)
    assert len(lk) >= 16, f"SAFETY STOP: expected >=16 kept root .SHP, got {len(lk)}: {lk}"
    reclaimed += lb
    print(f"  [4C] loose *.SHP: move={len(lm)} ({lb/1048576:.2f} MiB), keep={len(lk)}")
    print(f"       kept: {lk}")

    # 2. game-src/{EXPAND99,PCACHE,SUNFIRST} shadowed .SHP/.TEM/.SNO
    for sub, exts in (
        ("EXPAND99", (".SHP",)),
        ("PCACHE", (".SHP", ".TEM", ".SNO")),
        ("SUNFIRST", (".SHP",)),
    ):
        sdir = game_src / sub
        moved = kept = sb = 0
        kept_sample = []
        for f in sorted(os.listdir(sdir)):
            p = sdir / f
            if not p.is_file() or not f.upper().endswith(exts):
                continue
            if cov.is_shadowed_sprite(f):
                moved += 1
                sb += move_file(p, arch_gs / sub / f, "move", undo_gs, dry_run)
                if game_src_stage is not None:
                    sp = game_src_stage / sub / f
                    if sp.is_file() and not dry_run:
                        sp.unlink()
            else:
                kept += 1
                if len(kept_sample) < 12:
                    kept_sample.append(f)
        reclaimed += sb
        print(f"  [4C] game-src/{sub}: move={moved} ({sb/1048576:.2f} MiB), keep={kept} (sample={kept_sample})")

    # 3. Repack EXPAND99.MIX, PCACHE.MIX, SUNFIRST.MIX
    if not dry_run:
        write_undo_csv(arch_gs / "undo.csv", undo_gs)
        repack_tmp = arch_sn / "_repacked"
        repack_tmp.mkdir(parents=True, exist_ok=True)
        for mname in ("EXPAND99.MIX", "PCACHE.MIX", "SUNFIRST.MIX"):
            repack_archive(game_src, repack_tmp, mname, target)
            dst = target / mname
            bak = arch_sn / "_mix" / mname
            bak.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(dst, bak)
            undo_sn.append(("repack_backup", str(dst), str(bak), dst.stat().st_size, sha256_file(dst), "pre-4c"))
            if (target / (mname + ".names.json")).exists():
                shutil.copy2(target / (mname + ".names.json"), arch_sn / "_mix" / (mname + ".names.json"))
                undo_sn.append(("repack_backup", str(target / (mname + ".names.json")), str(arch_sn / "_mix" / (mname + ".names.json")), (target / (mname + ".names.json")).stat().st_size, sha256_file(target / (mname + ".names.json")), "pre-4c"))
            for ext in ("", ".names.json"):
                shutil.copy2(repack_tmp / (mname + ext), target / (mname + ext))

    # 4. Prune shadowed members from TKY.MIX, PNW.MIX, BAD.MIX, EXPAND95.MIX
    drop_ids, _ = build_mix_drop_ids(cov, target, game_src)
    for mname in ("TKY.MIX", "PNW.MIX", "BAD.MIX", "EXPAND95.MIX"):
        mp = target / mname
        if not mp.is_file():
            continue
        c_old, c_new, b_old, b_new = prune_plain_mix(mp, drop_ids, arch_sn, undo_sn, dry_run)
        saved = b_old - b_new
        reclaimed += saved
        print(f"  [4C] {mname}: members {c_old} -> {c_new} (-{c_old-c_new}), bytes {b_old} -> {b_new} (-{saved/1048576:.2f} MiB)")

    if not dry_run:
        write_undo_csv(arch_gs / "undo.csv", undo_gs)
        write_undo_csv(arch_sn / "undo.csv", undo_sn)
    return reclaimed, undo_sn


def main(argv: List[str]) -> int:
    ap = argparse.ArgumentParser(description="Option A Phase 4 reversible asset pruning.")
    ap.add_argument("--target-dir", help="Target game directory (<game-dir>)")
    ap.add_argument("--game-src", help="Editable game-src root (<game-src-dir>)")
    ap.add_argument("--game-src-stage", help="Optional staged game-src mirror")
    ap.add_argument("--archive-root", default=_default_archive_root(), help="Archive root (default: <dist-dir>/_archive via sunpaths)")
    ap.add_argument("--wave", choices=("4a", "4b", "4c"), help="Wave to run")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--dry-run", action="store_true")
    mode.add_argument("--apply", action="store_true")
    mode.add_argument("--undo", help="Path to undo.csv to restore")
    args = ap.parse_args(argv)

    if args.undo:
        return do_undo(Path(args.undo))

    if not args.target_dir or not args.game_src or not args.wave:
        raise SystemExit("--target-dir, --game-src, and --wave are required for --dry-run/--apply")
    if not args.archive_root:
        raise SystemExit("--archive-root is required when sunpaths.dist() is unavailable")

    target = Path(args.target_dir).resolve()
    game_src = Path(args.game_src).resolve()
    game_src_stage = Path(args.game_src_stage).resolve() if args.game_src_stage else None
    archive_root = Path(args.archive_root).resolve()

    # Safety: refuse to touch C:/Westwood/SUN unless explicitly intended? Always print warning and abort.
    if str(target).replace("\\", "/").rstrip("/").lower() == "c:/westwood/sun":
        raise SystemExit("SAFETY REFUSAL: refusing to modify C:/Westwood/SUN!")

    mode_str = "DRY-RUN" if args.dry_run else "APPLY"
    print(f"=== prune_legacy_visuals.py wave={args.wave} mode={mode_str} target={target} game_src={game_src} ===")

    if args.wave == "4a":
        cov = CoverageModel(target, game_src)
        arch = archive_root / f"legacy-visual-prune-{_target_archive_tag(target)}-4a"
        reclaimed, rows = run_wave_4a(cov, target, arch, args.dry_run)
        if not args.dry_run:
            write_undo_csv(arch / "undo.csv", rows)
            print(f"  undo log: {arch / 'undo.csv'} ({len(rows)} entries)")
    elif args.wave == "4b":
        reclaimed, _ = run_wave_4b(target, game_src, game_src_stage, archive_root, args.dry_run)
    else:
        cov = CoverageModel(target, game_src)
        reclaimed, _ = run_wave_4c(cov, target, game_src, game_src_stage, archive_root, args.dry_run)

    print(f"=== wave={args.wave} {mode_str} total reclaimed: {reclaimed} bytes ({reclaimed/1048576:.2f} MiB) ===")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
