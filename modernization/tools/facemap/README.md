# facemap - prototype face maps for building sprites

> Folder roles (one setting, `modernization/paths.json`, read by `paths.ps1` and `tools/sunpaths.py`): `<GAME>` is the installed game (`C:\Westwood\SUN`); `<DEV>` holds `OpenTS-src`, `modernization` and `_worktrees` (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-dev`); `<WORK>` holds `Reference` and generation material (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-work`); `<DIST>` holds packages, backups and archives (`C:\Westwood\SUN-dist`). Read each placeholder as the folder that file names.


Offline tool. Nothing here is wired into the engine, the game data or the MIX files. It only reads
art and writes PNGs under this folder.

Face map labels per pixel of a building frame:

| value | meaning |
|---|---|
| 0 | none / transparent |
| 1 | roof (up-facing) |
| 2 | left wall (faces screen down-left, south-west) |
| 3 | right wall (faces screen down-right, south-east) |

## Run it

Needs Python 3 with numpy and Pillow (`python -m pip install numpy pillow`). Tested with Python 3.13.

    cd <DEV>\modernization\tools\facemap
    python extract_art.py                 # one-off: copies the SHPs and palettes into .\raw
    python facemap.py                     # the 10 default sample buildings -> .\samples
    python facemap.py GACNST NATMPL       # chosen buildings (rules.ini names)
    python facemap.py --no-fit            # stage 1 = plain foundation x art Height box, no extent search
    python facemap.py --shp X.SHP --foundation 2x2 --height 1 --name X     # an arbitrary SHP
    python diag_brightness.py             # how well brightness separates the faces (see Findings)

All 10 samples take about 15 s. Outputs:

* `samples\<NAME>.png` - five panels at 3x nearest-neighbour: original (house colour recoloured, gold for GDI, red for Nod),
  stage 1 (box only), final (roof = cyan, left = orange, right = purple, on dark), lit from the left, lit from the right.
* `samples\_all.png` - contact sheet of all of them (2x, resampled from the 3x samples so the captions stay legible).
* `samples\labels\<NAME>_final.png` and `<NAME>_box.png` - the label images themselves (SHP canvas size, pixel values 0..3).

## Where it reads art from

* Sprites: the game's own MIX archives. `extract_art.py` reads the existing index
  `modernization\tools\mix\index.pkl` (made by `modernization\tools\mix\mixindex.py`, decrypted contents of TIBSUN.MIX and
  friends) and copies the files to `.\raw`. It does not read or write the game's data folders. The temperate theatre files
  are `GT*.SHP` and `NT*.SHP` (the engine rewrites the second letter of `GA`/`NA` art with `NewTheater=yes` to `T`; see
  `ObjectTypeClass::Fetch_Normal_Image`). `GA*`/`NA*` are the snow files (`A`).
* Foundation and Height: `C:\Westwood\SUN\art.ini` (the loose file the game uses), image names via `rules.ini`
  (`PROC` uses image `NAREFN`).
* Palette: `UNITTEM.PAL` (buildings are drawn through the house colour scheme on the unit palette; only buildings flagged
  terrain-palette use the ground drawer).
* Frame 0 of the SHP is the healthy full-built frame (the second half of the frames are shadows, `count/2` offset in
  `TechnoClass::Techno_Draw_Object`; damaged frames follow frame 0). Animation overlays (`*_A.SHP`) are separate files and are not handled.

## Geometry used (checked in the engine source)

* Cell = 48x24 px, one height level = 12 px (`globals.cpp`: `ISO_TILE_PIXEL_W/H`, `LEVEL_PIXEL_H`; `Tactical::Coord_To_Pixel_Absolute`).
  Foundation X runs down-right on screen, Y runs down-left: `screen = T + ((i-j)*24, (i+j)*12)`.
* Anchor: `BuildingClass::Render_Coord` is the top-left cell corner of the footprint (`PositionCoord - (128,128)`), and
  `Techno_Draw_Object` draws with `SHAPE_CENTER`, so the SHP canvas centre (W/2, H/2) sits exactly on the footprint's top
  vertex. Sprite pixel = canvas + (frame.x, frame.y). Confirmed on GTCNST (3x3): the ground diamond occupies the lower half of
  the 144x144 canvas and the roof line sits 17 px above the top vertex for `Height=1.5` (18 px).
* Box: footprint diamond extruded upward by `Height` x 12 px (`Height` defaults to 1). Top face = roof, the SW edge face = left
  wall, the SE edge face = right wall. `art.ini` `Height=` is read as a float (the engine stores `ZHeight` from `Get_Int`; I could not
  confirm whether it truncates `1.5`; 18 px matches the GTCNST art, so float is used).

## Stage 1 - proxy box

1. Take Foundation WxH and Height from the INI, project the box with the anchor above.
2. Extent fit (default, `--no-fit` turns it off): many buildings do not fill their whole foundation (bibs, bay doors, pads). The
   tool tries every sub-rectangle of the foundation cells at the art Height and keeps the one whose silhouette has the best
   intersection-over-union with the sprite's opaque mask. The anchor never moves and the height stays the art value. IoU for
   the plain box and the fitted box are printed in the panel caption (e.g. GAWEAP 0.43 -> 0.74, PROC 0.36 -> 0.59).
3. Box faces are rasterised at pixel centres. Sprite pixels outside the box silhouette have no stage-1 label (grey in the panel).

A height search by silhouette IoU was tried and dropped: it always collapses to the minimum height because the sprite never
fills the prism silhouette. Art `Height=` matched the real sprite top well on the buildings checked (GTCNST), so it is kept.

## Stage 2 - brightness refinement (`stage2_refine`)

1. Luminance from the true palette colour, 3x3 median. Pixels excluded from the brightness judgement: palette 1-15 (specials),
   16-31 (house colour ramp), 176-199 (fire / glow / lights), 240-255. They are labelled by smoothing from their neighbours instead.
2. Per face, a smoothed 1-D brightness histogram is learned from confident box pixels (inside the face, away from its edges), giving a
   likelihood cost per pixel. A box prior (strong in face interiors, weak near face edges, none outside the box) is added.
3. Potts smoothing over the 8-neighbourhood, with the coupling weakened across strong brightness steps, minimised by iterated
   conditional modes (checkerboard updates). The histograms are re-fitted from the result for 3 rounds.
4. Clean-up: 3x3 majority filter, then islands under 28 px are merged into the surrounding label.

The "% differ from box" figure in the final-panel caption counts every opaque pixel, including those outside the box that stage 1
leaves unlabelled, so it overstates how much stage 2 moved box labels. For the plain boxy buildings (GACNST, GAPOWR, GAPILE,
NAHAND) stage 2 changes almost nothing inside the box (2-4% total).

## Findings and failure cases (honest)

* **Brightness barely separates the faces in this art.** `diag_brightness.py` measures a Fisher ratio (between-face variance over
  within-face variance, inside the box faces) of 0.00-0.19 for all 10 buildings (0 = no separation). Face mean luminance
  differs by 0-35 levels out of 255 and the order is not consistent (GTCNST roof 81 / left 100 / right 81; GTPILE 77 / 81 / 99;
  NTTMPL 51 / 84 / 83). The old art is not shaded by a single directional light the way the task assumed, so stage 2 is mostly
  the box prior plus smoothing; the brightness likelihood is weak evidence and mainly nudges outside-box pixels.
* **Curved or non-box shapes**: domes, tori, spires and shells (NTTMPL, NTOBEL, NTREFN, NTHAND) get a box-shaped answer: the
  lower front is wall, the rest roof. The split between left and right wall is a straight vertical seam through the front corner,
  which is wrong for curved surfaces.
* **Ground-level parts inside the footprint** (the three pads of GTPOWR, crates and bib in GTRADR, hatch of the closed NTSAM) are
  flat/up-facing but sit on screen where the box's wall polygons are, so they are labelled wall.
* **Towers, chimneys, dishes above the box** (GTPOWR tower, NTOBEL spire, NTREFN stacks, NTTMPL spire): labelled by brightness and
  smoothing only; they come out as mostly roof with a few wall patches. A cylinder should be left wall + right wall.
* **Thin parts** (antennas, poles) vanish in the island clean-up or take the wrong label; cosmetic.
* **Extent fit** can shrink the box onto the wrong sub-rectangle when a building is very non-boxy (PROC fit x1-2 of 4, NTHAND).
* **House-colour-heavy art** (Nod red shells) gives stage 2 almost no brightness evidence (most pixels are excluded).
* Only frame 0 of the temperate art is handled. Damaged frames, construction frames and animation overlays need their own pass
  (damaged frames can reuse the frame-0 map if the silhouette is similar; verify per building).
* The preview's house colour recolouring (gold for GDI, red for Nod) is an approximation of the game's colour schemes.

## Proposed sidecar format (not implemented)

Same pattern as the existing true-colour sidecar (`NAME.TC32` found next to `NAME.SHP` through the `TcRegistry`
reader hook): a `NAME.FMAP` sidecar.

    header:  magic "FMP1", u16 frame count, u16 canvas W, u16 canvas H (must equal the SHP header, else rejected)
    per frame: u8 flags (bit0 = frame has map, bit1 = same map as previous frame),
               i16 x, i16 y, u16 w, u16 h   (the SHP frame rectangle; 0 size = empty)
               ceil(w*h/4) bytes: 2 bits per pixel, row-major, 4 pixels per byte, low bits first
               values 0 none, 1 roof, 2 left wall, 3 right wall

Sizes: a 128x86 frame is 2752 bytes raw. Maps compress very well (large flat regions); wrap in the existing container's
compression if it has one, or run-length encode per row. Frames with no map fall back to "no face info" (flat lighting as today).
Shadow frames (second half) need no map. The GPU loader would upload the map as an R8 or RG-packed atlas page that shares the
sprite atlas slot, then the light shader samples one label per pixel and picks the face normal from a 4-entry table.
A hand-fixed map would just be edited as a PNG (`labels\<NAME>_final.png`, values 0..3) and re-packed.

## Files

* `facemap.py` - the generator (stage 1, stage 2, previews)
* `extract_art.py` - copies SHP/PAL files out of the MIX index into `.\raw`
* `diag_brightness.py` - brightness separability check
* `raw\` - extracted game art (derived from the game's own data; do not redistribute)
* `samples\` - output
