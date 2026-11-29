# Infantry sheet pipeline

Builds true-colour sprite sets for the other infantry types from the redesigned light infantry (E1) and
each unit's cameo. An image tool redraws a grid of finished light infantry frames as the new unit; these
scripts prepare that grid and turn the redrawn sheet back into a full frame set, a `.TC32` sidecar and a
palette SHP. Nothing here installs anything into the game.

Which units, their layouts and the order: [INVENTORY.md](INVENTORY.md).
How the engine reads `.TC32`: `modernization/docs/true_32bit_colour.md`.

Run every command from this folder:

```
cd C:/Westwood/SUN/modernization/tools/graphics/infantry_sheet
```

## Pilot: Medic and Nod Rocket Infantry

Inputs are ready in `inputs/MEDIC/` and `inputs/E3/`. Each unit has four parts:

| Unit | Part | Rows | Columns | Size |
|---|---|---|---|---|
| MEDIC | 1 | ready, walk, heal | facings 0-3 / heal frames 1-4 | 1232x924 |
| MEDIC | 2 | ready, walk, heal | facings 4-7 / heal frames 5-8 | 1232x924 |
| MEDIC | 3 | crawl, die1, die2 | facings 0-3 / death frames 1-4 | 1232x924 |
| MEDIC | 4 | crawl, die1, die2 | facings 4-7 / death frames 5-8 | 1232x924 |
| E3 | 1 | ready, walk, fireup, fireprone | facings 0-3 | 1224x1224 |
| E3 | 2 | ready, walk, fireup, fireprone | facings 4-7 | 1224x1224 |
| E3 | 3 | crawl, die1, die2 | facings 0-3 / death frames 1-4 | 1224x918 |
| E3 | 4 | crawl, die1, die2 | facings 4-7 / death frames 5-8 | 1224x918 |

Facings: 0 up, 1 up-left, 2 left, 3 down-left, 4 down (toward the viewer), 5 down-right, 6 right, 7 up-right.

### Steps for the image agent (one generation per part)

1. Attach three images, in this order:
   - Image 1: `inputs/<UNIT>/base_part<N>.png` (the light infantry frames to redraw)
   - Image 2: `inputs/<UNIT>/original_part<N>.png` (the unit's original sprite on the same grid)
   - Image 3: `inputs/<UNIT>/cameo.png` (the unit's build icon: HD for the Medic, the original for E3)
2. Prompt: the text of `inputs/<UNIT>/prompt_part<N>.txt` from its third line on (the first line only names
   the attachments). Do not shorten it; it names every row of that part.
3. Save the result unedited, full size, as PNG: `generated/<UNIT>/part<N>.png`
   (for example `generated/MEDIC/part1.png`, `generated/E3/part3.png`). If the tool returns JPEG, save it as
   `part<N>.jpg`; the cutter reads either.
4. Look at it against the acceptance list below before spending another generation. Redo only the part that
   failed. Parts 1 and 2 matter most: they hold the Ready row every other frame is built from.

### Commands after the images are in

```
py -I cut_sheet.py MEDIC generated/MEDIC/part1.png
py -I cut_sheet.py MEDIC generated/MEDIC/part2.png
py -I cut_sheet.py MEDIC generated/MEDIC/part3.png
py -I cut_sheet.py MEDIC generated/MEDIC/part4.png
py -I complete_frames.py MEDIC
py -I preview.py MEDIC
```

The same with `E3`. A part can be re-cut alone after a redo; then run `complete_frames.py` and
`preview.py` again. To start a unit over, delete `out/<UNIT>/keys/` first (cuts of different parts are kept
side by side in it).

Results in `out/<UNIT>/`: `keys/` (cut key frames, accent masks, `keys.json`), `frames4x/` and `frames/`
(every frame), `<UNIT>.SHP`, `<UNIT>_4x.TC32`, `<UNIT>_1x.TC32`, `report.md` (how each sequence block was
filled), `preview/` (proof sheets, GIFs, `checks.md`).

### What makes a result acceptable

Per generated part, by eye:

- Every cell holds one figure in the same pose and facing as Image 1 (rows taken from Image 2: the Medic's
  heal row). No cell is empty, none has two figures.
- Size and place are kept: the figure is as tall as in Image 1 and its feet are where Image 1's are.
- The gear follows the cameo (the Medic's white helmet, armour and medical case; the Rocket Infantry's
  launcher on the shoulder and the cameo's armour), and the weapon is held as in Image 2.
- The pink-magenta accent is present on small trim parts in most cells, and the uniform itself is not pink.
- The background is one flat colour; nothing crosses into a neighbouring cell; there is no text, border or
  grid line.

From the commands:

- `cut_sheet.py` prints no warning (warnings name the cell: empty cell, figure touching the cut margin,
  foot far from the grid position, a lying figure far from where the sheet shift puts it). Its first line per
  part gives the sheet shift; a few tenths of a game pixel is normal.
- In `out/<UNIT>/keys/keys.json`, `foot_shift_game_px` stays within about 1 pixel each way for most cells
  (a uniformly shifted sheet shows the same shift everywhere and is corrected). Upright rows are placed by
  their own foot; crawl, fireprone, death and tumble cells by the sheet shift (`placed_by`), their own foot
  shift kept as `foot_shift_own_game_px`. A generator that misplaces a single lying figure by less than
  2.5 game pixels is therefore not corrected: check those rows by eye in the proof sheets.
- Cells whose pose comes from Image 2 (the Medic's heal, jumpjet flight, the second fire key) are anchored
  on the original sprite's feet; in a dry run with the base sheet they warn by design, with drawn art
  they should not.
- `preview/checks.md`: frame counts match; accent share above about 2% with few frames without accent;
  in the proof sheets the new 1x frames read as the unit at game size; the walk, fire and die GIFs do not
  jump.

## The tools

| Script | Usage | What it does |
|---|---|---|
| `make_inputs.py` | `py -I make_inputs.py <UNIT> [--cell 300]` | Base sheet parts from the finished 4x light infantry frames of the unit's side, the same grid with the unit's original frames enlarged without smoothing (house colour shown grey), the cameo, one prompt per part and `grid.json` (grid, slot map, foot anchors, crop). Rows follow the unit's own sequence: Ready, Walk, FireUp, FireProne, Crawl, Die1, Die2 (the rows the E1 sheet had), plus the unit's own blocks (heal, fly, hover, fire in flight, tumble) and a second fire key where the original shot changes shape a lot (E2's throw, GHOST). Units without a weapon get no fire rows. Columns: 4 per part, cells about 300 px. |
| `cut_sheet.py` | `py -I cut_sheet.py <UNIT> <generated image> [part] [--anchor base\|original] [--no-accent-snap]` | Cuts the cells by the recorded grid (scaled to the image's real size), keys out the background measured on each cell's border, drops pieces that belong to a neighbour, re-registers each upright figure by its foot anchor and lying ones by the sheet's median shift, box-filters it to the native frame size x 4, pulls near-magenta pixels onto the accent ramp so the house-colour mask survives, and writes the key frames and accent masks. |
| `complete_frames.py` | `py -I complete_frames.py <UNIT> [--mirror-walk]` | Builds every frame of the unit's sequence from the keys by the E1 method (walk warped from Ready, fire with the flash on the frames where the original sprite flashes and stripped on the others, crawl bob, crouch, idle, held death frames, mirrored keys for missing facings), writes the 4x and 1x frames, the palette SHP and both TC32 files, and `report.md` with the stand-ins for blocks the light infantry has no art for. |
| `preview.py` | `py -I preview.py <UNIT>` | Proof sheet per sequence block (original 1x, new 1x, new 4x for every facing and frame), walk/fire/die GIFs on clear terrain at game scale and x3, and `checks.md`/`checks.json`: frame counts, foot drift and jitter per block, accent share, silhouette overlap with the original. |
| `partial_preview.py` | `py -I partial_preview.py <UNIT>` | Animation previews (GIFs, contact sheet) from a partial key set such as part 1 only; see below. Writes only `proofs/`. |
| `tc32_write.py` | `py -I tc32_write.py <frames root> <prefix> <in.SHP> <out folder>` | The `tc32tool import` rules in Python (accent and emissive planes, hard shadows from the 1x silhouette). Byte-identical to the parked `E1GDI.TC32` and `E1NOD.TC32` on their frames. |
| `tc32_read.py` | `py -I tc32_read.py <file.TC32> [<matching .SHP>] [--png out.png --frame n]` | Independent reader written from `Tc32File::Parse` and the registry check; reports any structural fault and can draw a frame. |
| `dry_run.py` | `py -I dry_run.py <UNIT> [--distort]` | The whole chain with the base sheets standing in for generated images, into `out/_dryrun/` (or `out/_dryrun_distorted/` with a resized, shifted, noisy JPEG). |
| `dry_compare.py` | `py -I dry_compare.py <UNIT>` | Used by the dry run: compares cut keys with the base frames. |
| `e1_port/` | see below | The E1 scripts ported to this machine. |
| `infantry_lib.py` | | Shared code: INI and SHP reading, slot map, foot anchor, masks without scipy. |

## E1 port

`e1_port/complete_e1_frames.py`, `e1_port/build_nod_e1.py` and `e1_port/build_shp.py` are the E1 scripts with
paths as arguments and outputs under `out/_e1_port/`. `py -I e1_port/port_check.py` re-derives the whole
E1 set from the 56 delivered key frames and checks it: GDI frames, `E1GDI.SHP`, Nod frames and both 4x TC32
files come out identical to the asset folders and to `_parked/e1_custom` (result in `out/_e1_port_check.txt`).

The original reference sheet `5d3c7599-image.jpg` is not on this machine (searched C:, D: and E: on
2026-11-16), nor is the rig folder `build_shp.py` read. The finished frames are therefore the base:
`assets/gdi_light_infantry/integrated/truecolour_complete/frames4x` for GDI units and
`assets/nod_light_infantry/frames4x` for Nod units. `build_shp.py` is ported (scipy replaced) but stops
with a message until both inputs exist.

## Animation previews from part 1 alone (`partial_preview.py`)

`py -I partial_preview.py <UNIT>` (MEDIC or E3) shows what part 1 allows. `complete_frames.py` cannot be used
for this: it needs a full Ready row (it exits otherwise), fills missing facings by mirroring or by copying the
nearest facing, and rewrites the whole frame set, SHP and TC32. The new script imports its frame builders
(`run30` walk cycle, `strip_flash_clean`, `original_flash_frames`, `make_idle_frame`) unchanged, reads only
`out/<UNIT>/keys/` and writes only `proofs/`. Nothing in `out/<UNIT>/frames*`, the SHP or TC32 is touched.

Output per unit in `proofs/`: `<UNIT>_part1_preview_<name>_4x.gif` (game-size frame enlarged 4x, nearest
neighbour, labelled) and `_1x.gif` (game size, 61 px per facing, unlabelled), facings 0-3 side by side on the
neutral sheet background (62,60,71); the same with `_mirrored` for facings 5-7; `<UNIT>_part1_preview_sheet.png`
(every frame, 4x frames at full size, tag per frame: KEY = cut from the generated sheet, GEN = built by the
pipeline, MIRROR = left-right flip, HOLD = copy of the previous key); `<UNIT>_part1_preview_metrics.txt`.
Names: `stand` (the drawn Ready key, one frame), `idle` (the pipeline's idle fidget applied to the Ready key of each
facing 0-3; in the game it only runs on the Idle facing, so this is an illustration), `walk`, `walkkey` (the drawn
walk key, which the pipeline does not use), `fire` / `fireprone` (E3), `heal` (Medic).

What is real and what is built: only Ready, the walk key, the heal keys 1-4 and the E3 fire keys are drawn.
Walk frames are the pipeline's 30-frame run cycle warped from the Ready key, sampled to 6 frames. Fire is the same
drawn pose on all 6 frames; the flash is kept on frames 3-5 (where the original sprite flashes) and stripped on
1, 2 and 6, so the only motion is the flash. Heal is the 4 drawn keys held for 2 frames each, as `complete_frames.py`
holds facing-less blocks. Mirrored facings 5, 6, 7 are the flip of 3, 2, 1 (walk: the flipped cycle, as with
`--mirror-walk`).

Cannot be shown until parts 2 to 4 exist: facing 4 (down, no mirror of its own) and therefore any full
turn-around; the true facings 5-7 (the mirror is only a stand-in, see below); the Medic's heal frames 5-8 (the
block has 15 frames, part 1 covers the first 8 slots, so the loop cannot close and the last frame does not return
to the first); crawling, getting down and up (needs the crawl key), both deaths (parts 3 and 4), the Medic's
standing fire (FireUp is the heal block here), the E3's crouch/prone transitions, jump-style blocks. Any shot with a recoil,
a reload, or a walk that is drawn instead of warped is also not there; the drawn walk row is not used by the pipeline.

### Would facings 0-4 per sheet, with mirrored 5-7, save image calls?

Per unit today: 4 calls (parts 1 and 2 hold the standing rows, 3 and 4 crawl and deaths). Cells needed with
5 facings per row: Medic ready 5 + walk 5 + heal 8 (not facings) = 18, crawl 5 + die1 8 + die2 8 = 21; E3 ready,
walk, fireup, fireprone 4 x 5 = 20, crawl 5 + die1 8 + die2 8 = 21. A 5 column sheet with 4 rows (20 cells; the Medic
heal on two rows) and one with 5 rows (25 cells) would carry them: 2 calls per unit instead of 4, so 2 saved per
unit, 4 for the pair. Mirroring does not shrink the death rows (the 8 death frames are a sequence, not facings), so
that is the floor unless the sheets get still denser.

Cost in looks: (1) every mirrored facing has the case or launcher in the other hand, the light from the
top left reversed to the top right, and any one-sided detail (the Medic's case side, the E3's shoulder pad and
launcher, a blood patch, text on gear) flipped. The wrong hand is visible at once in `*_mirrored` previews and
cannot be fixed by the pipeline. The original game sprites are drawn for all 8 facings, so the engine would show
a mirrored soldier only where the new set does it. (2) At the same sheet width a cell is about 20 to 25 percent
smaller (about 245 px instead of 306 px), so less detail per figure, and one image then holds 20 to 25 figures instead
of 12, which in practice makes cells drift off their grid more often (the cutter warns about this) and raises the
chance that a whole call must be redone. (3) Facing 4 and 0 are never mirrored, and an unusual facing like the
down-left case-carry (3) becomes the source for 5. Saving is real only if the mirror look is accepted; if the
Medic's case-hand and the E3's launcher side matter, keep 8 drawn facings. Not tested here: this is an estimate
from the cell counts, no 5-column sheet was generated.

## Known limits

- The engine draws true-colour sprites at 1x (sprite pixel = screen pixel; the 4x frames are box-filtered
  down once). The visible figure is about 12 x 28 pixels, so detail beyond that only survives as averaged
  colour. The generator's cells give about 6 to 7 output pixels per game pixel (1.5 to 1.7 per 4x texel),
  more than the 4x frames can hold.
- The output size of the image tool is not fixed: the cameo study saw 1200 x 896 and 587 x 437 for the
  same aspect. At 1200 wide a cell is about 300 px; at 1 megapixel, 250 to 290 px. The cutter scales the
  grid to whatever size comes back, but an aspect ratio change (a square sheet returned as 4:3) breaks the
  grid and is reported.
- Walk frames are warped from the Ready keys (as for E1); the drawn walk row is kept in `keys/` but not used.
  Fire frames without a flash are the drawn key with the flash removed; the flash is kept on the frames where the
  original sprite shows one (E1 1,3,5; E3 3-5; CYBORG 2-5; none for the sprayers and the hijacker); a unit with a long animation (the
  disc throw) gets one extra drawn key, not a full animation. Deaths hold the last of 8 drawn frames.
- A flash drawn over the body is removed and the hole filled from the surrounding pixels, which smears a
  little. Small specks near the barrel can remain.
- Foot drift against the original sprite is several pixels in prone and death poses because the new poses
  follow the light infantry, not the unit's old sprite. Standing poses in the E3 dry run sat up to 5 pixels
  from E3's original feet (the finished E1 frames sit up to 2 pixels from E1's). `--anchor original` puts
  every cell on the original's feet.
- ENGINEER and the civilians are shared by both sides, so one design serves both; the house colour is only
  on the accents. Types sharing an image (CIV4 to CIV6, CTECH, HUEY, ELCAD) cannot get their own art
  without engine work.
- DOGGIE (not a person) and OXANNA (no sprite) are outside this pipeline.

## If the user decides to try a unit in the game

Not part of this pipeline. The sidecar would be `out/<UNIT>/<UNIT>_4x.TC32` copied as `<UNIT>.TC32` beside
`Game.exe`; the registry accepts it with the original SHP too, since canvas and frame count match. The new
`<UNIT>.SHP` only matters for the CPU path and the 8-bit fallback frames.
