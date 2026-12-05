# Generated ground transition pieces (LAT generation)

Lane lat-1306, target 26.12.2. Plan and the owner's answers: `docs/_triage/plan-lat-autogeneration.md`.
Progress, evidence and open questions: `docs/_triage/progress-lat-1306.md`.

A mask says which pixels of a cell are one ground and which the other. The game makes transition pieces from
masks and the plain tiles of the two grounds, so a new ground needs no hand-painted pieces.

## Files

| File | Where | What |
| --- | --- | --- |
| `LATGEN.INI` | `game-src/EXPAND99` (packed) | The families per theatre, where the first generated set goes, the fix-up mask prefix |
| `alphlat01.png` .. `alphlat15.png` | `game-src/EXPAND99` | The flat masks, one per neighbour case |
| `alphfix<RR>_<MM>.png` (24 files) | `game-src/EXPAND99` | Corner ramp edge fix-up masks: ramp type RR (05-12), edges MM |
| `alphslop01.png` .. `alphslop20.png` | `game-src/EXPAND99` | Slope masks: no longer read (since the latedge-1503 follow-up); left in the data for a lane that owns `game-src` to remove |
| `code/latgen.h`, `tests/latgen` | engine | The generator: pure, no engine types |
| `code/latgensets.h/.cpp` | engine | Reads the data, holds the families, builds tiles and picture records, writes the editor export |
| `tools/latgen/*.py` | modernization | Make the masks and sheets, test maps, the stock map scan, the editor helper |

A loose file in the game folder wins over the packed one, so a mask can be tried without repacking.

## Masks

- **Flat (`alphlatNN.png`)**: 48 x 24. Pure blue (0, 0, 255) outside the tile's diamond, white the new ground,
  black the ground it meets; any other colour counts as the nearer of white and black. The blue area must be
  exactly the outside of the diamond, or the mask is refused and the debug log says how many pixels differ.
- **NN is the neighbour mask** of `CellClass::Fixup_LAT`: 1 = north (the upper right edge on screen), 2 = east
  (lower right), 4 = south (lower left), 8 = west (upper left). A set bit means the neighbour on that side is the
  other ground. 15 is a lone cell. Checked against the stock art: all sixteen stock sand pieces read as their own
  number (`tools/latgen/stockmask.py`).
- **Where the fifteen came from**: 01, 03, 05, 06, 08, 09 and 12 are the seven `alphLAT` boxes of the owner's
  picture (drawn at twice tile size, read with no outline error). 02, 04, 07, 10, 11, 13, 14 and 15 are measured
  from the stock sand pieces `dlat03`, `05`, `08`, `11`, `12`, `14`, `15`, `16`. Sheet for the owner to replace
  them: `docs/_triage/shots-fixes-1300/lat-1306/01_masks_sheet.png`. Remake: `py -I tools/latgen/make_masks.py`.
  The boxes of the picture carry no numbers (each is labelled `alphLAT`): which case a box stands for is the
  lane's reading of its shape.
- **What an edge must look like**: along an edge whose bit is set the mask is black at the edge (the other ground
  carries on into the piece); along an edge whose bit is clear it is white (the neighbour is the same ground, and
  black there draws a line of the other ground between two cells of the same ground). The game does not check
  this; `py -I tools/latgen/edge_report.py <mask folder> [sheet.png]` does. Open on the shipped masks (owner's
  decision, 2026-12-04): `alphlat06` has a black band along its whole north edge (23 of 24 edge pixels) and so
  draws a thin grass line there; `alphlat05` has only a 1 to 3 row band along north and south; `alphlat10` (from
  stock `dlat11`) is black on 14 of its 24 west edge pixels. Picture: `07_mask_edge_flags_and_grass_lines.png`.
- **Ramp fix-ups (`alphfixRR_MM.png`)**: 48 wide; the diamond's 24 rows at the bottom and the rows of the slope
  tile's raised art above them (slope 05: 24 rows, 06 and 08: 25, 09: 26, 07, 10, 11, 12: 36). Blue exactly where
  the stock slope tile has no art, white where the ramp keeps its art, black where the flat ground beside it is
  let in. The 24 files are every combination of the two level edges of each corner ramp. Their bands are measured
  from the stock fix-ups of the straight ramps (`rmpfx01`-`12` against `slope01`-`04`). The temperate and snow
  slope tiles 05 to 12 have the same outline, so one set serves both theatres. Sheet:
  `02_ramp_fixup_masks_sheet.png`. Remake: `py -I tools/latgen/make_fix_masks.py`.
- **Slopes (`alphslopNN.png`, NN the ramp type 01-20)**, no longer read since the latedge-1503 follow-up (the engine
  code that laid them, `LatGen_Slope_Record`, is gone): the format of the fix-up masks (48 wide, the diamond's rows
  at the bottom and the stock temperate slope's raised art above them, blue exactly where `slopeNN` has no art), but
  white is the ground laid on the slope and black where the slope keeps its own art. Each is the example split the
  owner drew beside the slopes in part #2 of his picture: neighbour case 3 (the other ground north and east, so the
  slope's right side keeps its art). Seventeen are read from his boxes; the outline comes from the stock art (his
  boxes are a little over twice tile size and not pixel exact), and an art pixel that falls on blue in his box takes
  the geometric split (slopes 03, 04, 07, 09, 10 and 15 have such pixels: 25 to 273). `alphslop13` (his box is empty:
  the stock temperate `slope13` has only a 4-pixel extra image) and `alphslop19`/`20` (his boxes are height bands,
  as the stock temperate `slope19`/`20` are) are derived: `alphlat03` carried onto the slope's shape. Sheet:
  `08_slope_masks_sheet.png`. Remake: `py -I tools/latgen/make_slope_masks.py <alphlat folder> <out> [sheet.png]`.

## LATGEN.INI

```
[RampFixups]
Masks=alphfix          ; remove the section to draw no fix-ups

[SlopeGround]          ; no longer read (latedge-1503 follow-up); still in the shipped file
Masks=alphslop
Flat=alphlat

[TEMPERATE]
FirstSet=87            ; the set number and first tile number of the first appended set
FirstTile=1050
1=SandGreen            ; families, in an order that must never change once maps use them
2=SandClearVariety
3=SandSlopes
4=GreenSlopes

[SandSlopes]           ; appends a set of slopes: one tile per stock slope of the ramp set
SetName=Sand Slopes
FileName=sdslp
Plain=33               ; the ground laid on them (Sand); GreenSlopes: FileName=grslp, Plain=41 (Green)
Slopes=yes

[SandGreen]            ; appends a set of 16 tiles
SetName=Sand/Green LAT
FileName=sglat
Plain=33               ; the theatre's tile set of the new ground (Sand)
Base=41                ; the tile set of the ground it meets (Green)
Masks=alphlat

[SandClearVariety]     ; varies a stock set, picture only
Stock=34               ; Sand/Clear LAT
Plain=33
Base=0
Masks=alphlat
Share=35               ; percent of cells that draw the generated piece
```

`FirstSet`/`FirstTile` exist because the map editor's theatre files hold more sets than the game's (FinalSun
`temperat.ini`: 87 sets, 1050 tiles; the game's `TEMPERAT.INI`: 82 sets, 1032 tiles; `snow.ini` 75 / 1074 against
71 / 1062). The game fills the tile numbers between with placeholder tiles that have no image; a map that holds
one loses that tile, exactly as it did when the number was past the end of the theatre.

## What the game does

- **Theatre load** (`isotype.cpp` `Append_Generated_Sets`, after the theatre's own sets): placeholders, then 16
  tiles a family. Tile 1 of the set is the plain ground (a copy of the new ground's plain tile), tiles 2 to 16 the
  pieces for cases 1 to 15. A generated tile has no file: `Load_Tile_Data` builds it (a copy of the new ground's
  plain tile file with the diamond composed from the two plain tiles by the mask, radar colours mixed by the
  mask's share). So its height, land type, depth data and flags are the new ground's.
- **Picking pieces** (`cell.cpp` `Fixup_LAT`, simulation): a cell of a generated set takes `first + case`. A
  neighbour counts as the same ground when it is in the set, or is the stock ground the family is made of (its
  plain tile or its stock pieces). In return a stock ground cell counts a generated tile as its own ground when
  the family is made of that ground or meets it, so stock sand runs into the set without a clear fringe and stock
  green runs up to it.
- **Stock maps keep every tile.** The only new writes to a cell's tile are in a block that runs when the cell
  already holds a generated tile, and the one new condition in the stock blocks is true only when a neighbour
  holds one. No stock map holds one (`tools/latgen/scan_stock_maps.py`: 96 maps, highest tile number 1031 /
  1061), and the stock code cannot make one.
- **Multiplayer**: `LATGEN.INI` is folded into `Rulesets::Match_Hash` and `Lobby_Hash`. The masks are not: the
  land type of a piece comes from the plain tile's record, so a different mask changes pixels only.
- **Saves**: nothing new is saved. A cell saves its tile number and the sets are rebuilt at theatre load.
- **Slope sets** (`Slopes=yes`): set 88 "Sand Slopes" (tiles 1066-1085) and set 89 "Green Slopes" (1086-1105).
  Tile N is a copy of the stock slope file of ramp type N (the theatre's `RampBase` set) with the new ground laid on
  all of its art: each pixel takes the plain tile's colour at the same place of the cell (`Ramp_Place`), lit as the
  stock slope is lit there (the mean brightness of the art within 3 pixels over the mean of flat clear ground, held
  between 0.45 and 1.6), as the nearest colour among those the ground, clear ground and the slope already use. The
  record keeps the slope's height, ramp type and depth data; it takes the new ground's tile type (land) and radar
  colours, and the set takes the ramp set's flags. `Fixup_LAT` leaves a slope set's cells as placed; a stock ground
  cell beside one of its own ground counts it as that ground (`LatGen_Joins`), and so does a generated flat set
  made of that ground.
- **Picture only, while "Blend ground tiles" is on** (`gputerrain.cpp` `Lat_Gen_Record`):
  - *Ground on slopes* (since latedge-1503, both theatres; `gpu_ground_shading.md` section 15): a stock slope (ramp
    set or ramp edge fix-ups) is drawn by the blend in the shader from the same ground field as the flat ground
    beside it; no picture is laid on it on the CPU any more, and `alphslopNN` and `[SlopeGround]` are not read.
    `Slope_Ground` runs whenever the blend is on (temperate only): a slope that takes a ground
    on all edges but two at most counts as that ground in the field (the flat pieces beside it join it, below);
    every other stock slope cannot be read, so the field carries on over it. A corner ramp's edge fix-up is still
    made as a picture. A placed slope set is drawn as placed.
  - *Joined pieces*: a flat transition piece whose clear rim faces a slope counted as its ground draws with that
    ground let in from those edges (`LatGen_Join_Record`).
  - *Variety*: `Share` percent of the cells of a stock transition set (a fixed pick by map position) draw the
    generated piece of their case. The map keeps its stock tile.
  - *Corner ramp fix-ups*: a corner ramp of the theatre's ramp set (types 5-12) whose level edge meets flat open
    ground at the same height draws with that ground let in along the edge: the plain tile of the neighbour's
    ground (clear ground beside a transition piece, as the stock fix-ups assume). The answer is kept per cell and
    made again only when the ramp's art or one of the four cells beside it changes.
  - A generated set's cells are drawn as painted (the blend does not soften them); sand and green carry on under
    them, and they take the ground class of the ground they are made of.
  With the option off the picture is the classic one.
- **Editor export**: whenever a theatre with generated sets loads, `Cache/LatGen/editor/<THEATRE>/` is brought
  up to date (the tile files of each set, `<THEATRE>_latgen.ini`, `<THEATRE>_latgen.txt`, a stamp so nothing is rewritten
  when nothing changed). `py -I tools/latgen/editor_files.py <export> <editor ini> <out>` checks the export against
  the editor's theatre file and writes a merged copy and the tiles into a new folder.

## Limits

- Ground on slopes is not drawn by the classic CPU view or with Blend ground tiles off. The placeable slope sets lay
  the ground on the stock temperate slopes 13 (no diamond art), 19 and 20 (placeholder height bands with grey side
  faces) as they are: the side faces of 19 and 20 come out as vertical streaks.
- A placed slope set's ground is its plain tile's first variation (`SANDY01`, `GREEN01`).
- The blend does not soften generated sets; a new family beyond sand and green would also need a blend group.
- Fix-ups cover the ramp set's corner ramps only (not the Marble Madness ramps, cliff ramps or road slopes), and
  the classic CPU view never shows them.
- Not tried in FinalSun itself: the export was read back with the tools' tile reader only.
