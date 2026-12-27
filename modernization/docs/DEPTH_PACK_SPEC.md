# `DEPM` v1 — Unified 3D Sprite Depth-Map Pack Specification

Additive companion pack format to `MATP` v1 (`modernization/docs/gpu_material_maps.md`), generated from true 3D Cycles Z-passes and 4x orthographic SSAA mesh rasterization across the entire SUN / Tokyo / PNW / `ts_env` roster.

> **Status:** Asset packs & audit tools shipped in `DepthMaps/*.DEPM` beside `MatMaps/*.MATP`. **No changes were made to `OpenTS-src/`**; this document defines the drop-in contract for future runtime integration.

---

## 1. Binary Layout (mirrors `MATP` v1 in `OpenTS-src/code/gpumaterial.cpp`)

All integers are little-endian. Compression uses Windows `ntdll` `RtlCompressBuffer` / `RtlDecompressBufferEx` via `ntcompress.py` (`0 = stored`, `2 = LZNT1`, `4 = XPRESS_HUFF`).

```
Header (16 bytes, "<4sIII"):
  char[4]  magic          = "DEPM"
  u32      version        = 1
  u32      entry_count    = N
  u32      index_offset   = byte offset of index table

Blocks (packed back-to-back starting at offset 16):
  One compressed blob per entry. When decompressed, contains `frames`
  back-to-back frame records:
    FrameHeader (16 bytes, "<hhHHff"):
      i16  x, y           = tight-crop top-left inside (canvas_w, canvas_h)
      u16  w, h           = tight-crop size (0x0 = empty / no data)
      f32  z_near         = minimum foreground camera-space depth in this frame
      f32  z_far          = maximum foreground camera-space depth in this frame
    Pixels (w * h * 4 bytes, RGBA8; skipped when w*h == 0):
      R = 128 + z_offset_rows   (clamped 1..255; 0 = transparent / no data)
      G = round(height_px)      (clamped 0..255; world Z above ground in 1x px)
      B = depth16 & 0xFF        (low byte of normalized linear camera depth)
      A = (depth16 >> 8) & 0xFF (high byte; 0 = z_near / closest, 65535 = z_far)

Index (N * 56 bytes, "<32sIIIHHHBBI" — identical struct size/layout to MATP v1):
  char[32] name           = uppercase filename (e.g. "GACNST.SHP", "TREE01.TEM", "TKTOWR.TKY")
  u32      offset         = byte offset of compressed block
  u32      packed_size    = compressed size in bytes
  u32      raw_size       = uncompressed size in bytes
  u16      canvas_w, h    = 1x SHP/TC32 canvas size
  u16      frames         = total frame count
  u8       category       = GpuMaterialLook::MAT_* id (2=struct, 3=infantry, 4=object, 6=unit)
  u8       codec          = 0 | 2 | 4
  u32      flags          = bit 0 (1): CAM_Z_RANGE, bit 1 (2): ZSHAPE_CALIBRATED
```

---

## 2. Exact Mathematical Calibration (30° Orthographic Bijection & `BUILDNGZ.SHP`)

For every Tiberian Sun 30° elevation orthographic camera (any horizontal yaw):

* `s_cam = d_origin - d_cam = P · cam_f` (positive = closer to camera than world origin `(0, 0, 0)` on `Z = 0`).
* `y_rel = (y_px - oy) / px_per_unit` (screen `y` increases downward).
* **Exact world elevation:** `pz_world = 0.5 * (s_cam - sqrt(3) * y_rel)` (zero error across both `wp.GAME` and Blender 60° ortho).
* **1x screen-row height (`G`):** `height_px = pz_world * px_per_unit * sqrt(0.75)`.
* **Projected ground row:** `y_foot = y_px + max(height_px, 0)`.
* **Signed ground-row offset (`R`):** `z_offset_rows = oy - y_foot` (1:1 row units matching `0x8000 - ground_row` in `fs_worldlight.sc`).
* **`BUILDNGZ.SHP` equivalence:** `BUILDNGZ.SHP` (`288×197`, anchor `(144, 172)`, value `47`) follows:
  `z_buildngz(x, y) = 47 + (172 - y - |x - 143.5|) / 3.0` (`RMSE = 0.420`, `max err = 1.156` across all 46,512 nonzero pixels).
  Converting `DEPM` `R` to a `BUILDNGZ`-compatible z-shape byte is `47 + (z_offset_rows - |x - ox|) / 3.0` (`RMSE < 1.5` rows on synthetic 2×2 and 3×3 footprints).

---

## 3. Pack Distribution (`DepthMaps/*.DEPM`)

| Folder(s) | Pack(s) | Contents |
|---|---|---|
| `C:\Westwood\SUN\DepthMaps\`, `dist\_build\{game-data,original_lighting}\DepthMaps\` | `STOCK_STRUCT_3D.DEPM`, `STOCK_INFANTRY_3D.DEPM`, `STOCK_UNITS_3D.DEPM`, `TS_ENV_3D.DEPM` | Stock base/civ/v2 structures, 21 stock infantry, 3D SHP units, `ts_env` flora/trees/xenoflora/elevrail/turrets/fauna |
| `dist\_build\ts_env\DepthMaps\`, `dist\ts-classic-hd-tryout\DepthMaps\` | `STOCK_STRUCT_3D.DEPM`, `TS_ENV_3D.DEPM` | Classic HD tryout coverage |
| `dist\_build\tokyo\DepthMaps\` | `TOKYO_BLDG_3D.DEPM` | Tokyo buildings, monorail, port, airport, JP rail, flora, props, bridges, Tiberium spawners |
| `dist\_build\pnw\DepthMaps\` | `PNW_BLDG_3D.DEPM` | PNW town, rural, airport, trees, flora, props, bridges |

---

## 4. Future `OpenTS-src/` Integration Notes

1. **Loader:** Copy `gpumaterial.cpp` into `gpudepth.cpp`, scanning `DepthMaps\*.DEPM` beside `Game.exe` (ASCII sort, lazy XPRESS_HUFF decode under a small LRU budget).
2. **`Width >= 6` Landmarks:** `building.cpp:1798` and `building.cpp:4407` currently set `zshapefile = NULL` when `type->Width() >= 6` (affecting wide landmarks, airfields, and large Tokyo stations — see `work/original_lighting/depth_zshape_audit.json`). With `DEPM`, every sprite frame supplies exact per-pixel depth regardless of footprint width.
3. **Sprite Shader (`fs_gpusprite.sc`):** Bind `DEPM` frame texels alongside `s_spriteMat`. For buildings, replace `ZShape_Byte` lookup with `z_ref - (height_px_adj + z_offset_rows)`; for `fs_worldlight.sc` height reconstruction and overhang occlusion, read `G` (`height_px`) directly (or reconstruct `d_cam` from `B/A` + frame `z_near, z_far`).
4. **Cutouts:** Alpha-cutout lattice structures (e.g., Tokyo Tower `TKSPIR`) keep `R = 0` on transparent gaps so background units remain visible through truss openings.
5. **Tall Landmarks (`> 255px`):** `G` (`height_px`) is an unsigned 8-bit integer `[0, 255]`, so ultra-tall landmarks such as Tokyo Tower (`TKSPIR`, `312.1px` at 1x) saturate `G = 255` above 255px while `R` (`z_offset_rows`, signed ground-row delta) and `BA` (`depth16`, linear `[z_near, z_far]`) stay linear and exact. Future `OpenTS-src` shaders can recover exact unclipped height from `z_near`/`z_far` + `BA` if desired.
6. **Honest Skip Policy:** Classic 1x `TIBERIUM.MATP` vs `ts_field.py` (`mean_IoU=0.409`, `0` frames `>= 0.72`) and 2D `terrain_hd` flora in `TS_Z_ENV_3D.MATP` (`TIBTRE01..03`, `FONA01..15`, `BIGBLUE`/`BIGBLUE3`, `CRYSTAL1..4`, `VEINATAC`, `UFO`) are NOT force-overridden in `.MATP`; `TIB01..20`, `TIB2_01..20`, `TIB3_01..20` depth maps are shipped in `TS_ENV_3D.DEPM` matching `ts_env`'s HD `.TC32` sprites (`IoU=0.933`).
