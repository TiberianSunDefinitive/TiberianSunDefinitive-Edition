# Pavement: levelling and painting

Pavement (`GAPAVE`, rules `ToTile=pvclr01`, 4x4, 75 credits) levels its own ground and can be painted
over an area. Definitive ruleset only, human players only. It replaces the excavator
(`excavator_levelling.md`), which is removed. The user, 2026-11-20: "Pavement should adopt and replace
the dropped excavator's level function but do it at once. Should also have a sort of paint function."
Specification: `_triage/i22-pavement-spec.md`; design history: `_triage/i22-pavement-design.md`.

Code: `OpenTS-src/code/paveplan.cpp` (`PavePlan`: plan building, the click's levelling, the paint event,
the preview, cursor verdicts and hint), `pavelevel.h` (`PaveLevel`: the levelling rule, integer only,
no engine includes), `rampcorners.h` (ramp corner table shared with `smartdeform.cpp`),
`smartdeform.cpp` `Apply_Corner_Levels` (writes the ground as a crater does), `building.cpp`
`Pave_Cell` (lays one tile, the body of the stock `BuildingClass::Mark` pavement branch),
`house.cpp` `HouseClass::Place_Object`, `cell.cpp` (`Is_Clear_To_Build`, `Draw_Placement_Cursor`),
`buildgrid.cpp` `Is_Cell_Clear`, `display.cpp`, `tactical.cpp`. Test: `tests/pavelevel`.

## Use

- Buy pavement and pick it up from the sidebar as before.
- The brush is one cell: the cell under the pointer (footprint cell (1, 1) of the carried pad). The
  4x4 footprint is no longer drawn; the cell shows green (paved as it lies), amber or blue (levelled),
  or red (refused, or past the credits), with a hint beside the cursor.
- **Click** (press and release on one cell): paves that one cell. A `PAVE_PLAN` event with the click
  flag hands the finished pad back to the factory (full refund) and charges the cell at the cameo price
  (plus `PaveLevelCost` if the ground there is levelled), so the cell costs the cameo price in all. The
  pad is used up and the cursor ends. The stock 4x4 `PLACE` is no longer sent by the mouse.
- **Drag** (release on another cell): paints the rectangle between the press cell and the release
  cell, at most `PaveMaxSpan` (16) cells a side counted from the press cell. The rectangle is
  levelled to the height of the press cell. The level fee is paid first, then the paved cells in row
  order as far as the credits reach; the cells past that are not paved. The pad stays on the cursor,
  so one finished pad paints any number of rectangles, each paid per cell.
- Right click during a drag ends the drag and keeps the pad; right click otherwise puts the pad back.
- No queue, no wait, no vehicle.

## Price

Pavement is priced by the cell: the pad price (75) over the pad's cells (16), shown as 5 on the cameo
(`Cost_Of`, to the nearest credit). Every paved cell costs that cameo price, so a click costs the
cameo price and a whole 16 cell pad costs 16 times it (80 for 75, a rounding of at most half a credit a
cell). Nothing is charged beyond the cells laid.

- Click: the one cell costs the cameo price, paid by the pad handed back to the factory, plus
  `PaveLevelCost` (10) if the ground is levelled. A click the credits cannot pay is refused and the
  pad stays on the cursor.
- Drag: each paved cell at the cell price, plus `PaveLevelCost` for each levelled cell. Example: 22
  paved cells, 9 levelled: 110 + 90 = 200.
- Ground that slopes outside the plan is free. Cells already pavement or road are skipped and free.
- Credits short for a drag: the simulation (on the event's frame) pays the level fee first (the whole
  plan's ground is levelled, so a drag that cannot pay it is refused), then paves the cells the credits
  reach in row order and leaves the rest unpaved. The preview shows the cells past that point red and
  the hint adds `needs $N more`. A house that cannot pay the fee and one cell gets nothing and hears
  "insufficient funds" (`VOX_NO_CASH`). A plan that paves no cell costs nothing and gives the stock
  "cannot deploy here" (`VOX_DEPLOY`). The local machine holds back a stroke it estimates paves
  nothing or cannot pay one cell and plays the same sound.
- Build time: a human player's pad from the factory takes the stock time divided by its 16 cells, never
  under one frame a production step (54 frames) (`WallCost::Cell_Build_Time`; see
  `construction_planning.md`). The computer builds and pays the stock pad.
- `PavePlan::Level_Pad` stays for a pad laid whole by a `PLACE` event (no mouse path sends one now): it
  charges the other fifteen cells beyond the one bought.

## The levelling rule

`PaveLevel::Solve`. Point (x, y) is the top corner of cell (x, y); its level is the cell's `Height`
plus its ramp's first corner. A point is fixed when one of its four cells is off the map or may not
be reshaped: `Can_Level_Cell` (the crater's `Can_Deform_Cell`, plus water, rock, beach, ice and tunnel
ground and cells at the map edge), road or pavement. Buildings, trees, walls, gates, bridges,
Tiberium, veins and crates hold their ground; infantry and vehicles ride it.

1. Each cell of the rectangle: off the map, failing the stock pavement test with its ramp ignored
   (`Is_Clear_To_Build(..., ignore_ramp = true)`: building, overlay, non-morphable tile, bridge,
   unbuildable land, Horde block) is refused, except a cell under the house's own structure that
   passes `PavePlan::Under_Ok` (see "Under structures"); road or pavement is skipped; out of reach is refused
   for a drag and never levelled for a click; a cell whose four corners are free and within
   `PaveLevelReach` (2) levels of the target, and which is not already flat at the target, is
   levelled; any other flat cell is paved where it lies (any height); any other slope is refused.
2. Every free point moves toward the target to within its distance from the levelled corners (one
   level per point step). The distance is counted through free points only, so ground behind a cliff
   or a structure is not reshaped.
3. Checks: a moved point at most `PaveSlopeSpan` (4) steps from the levelled corners; within one
   level of its eight neighbours; every reshaped cell a plain ramp (span of one level); with
   `CliffBackImpassability=2`, no written cell 4 or more below one of the six neighbour cells the
   cliff rule reads, lowered or not (a written cell becomes clear ground, which that rule turns to
   rock), and no raised cell that newly stands 4 or more above an unwritten cell the same way.
4. A check that fails refuses the levelled cells that force it, and the solve repeats (at most 64
   rounds; then every levelled cell left is refused).
5. A flat cell the solve would tilt is refused.

What it holds to: no fixed point moves; every reshaped cell ends flat or a plain ramp (0 to 12, 17,
18), never steep or cliff, so passability and pathfinding zones stay as they were; heights only move
toward the target; ground changes at most 4 cells outside the plan. One tree, Tiberium cell or wall in
the rectangle refuses that cell, not the area.

Reach: a cell is in reach when a cell of one of the house's base structures (`IsBase`, not
`CanBeOccupied`) lies within `Adjacent + Width` columns and `Adjacent + Height` rows (7 for `GAPAVE`).
Painted cells do not extend it. Tested in the simulation.

Writing: each reshaped cell takes the height of its lowest corner and the ramp its corners give,
through the same per-cell body as a crater (`Commit_Deform_Grid`): objects lifted and set down at
`HeightAGL` 0, fogged objects removed where the height changed, `Recalc_Attributes`, smudge removed,
ramp and tile set (a flat cell becomes clear ground, so sand, rough and green on a reshaped cell go),
redraw, then `Fixup_LAT` round the area. Then the stock `Pave_Cell` lays the tile on each levelled and
flat cell, row by row.

## Under structures

The user, 2026-11-20: "Can pavement "appear" under built up structures (sans leveling)? Right now
you need to sell a structure to build under pavement." Design: `_triage/m22-pave-under.md`.

- A drag and a click also pave the cells inside them on which one of the house's own structures
  stands. Own only: an ally's, an enemy's or a neutral or civilian structure keeps its ground (red
  with a cross in a drag, as before). A captured structure is the house's own.
- The test is `PavePlan::Under_Ok`: gate on, human house, a `PaveLevels` type; every structure in the
  cell is the house's own and not itself a tile-laying type; the cell's ramp is 0; `Can_Level_Cell`
  refuses the cell (so all four corners are fixed); and the stock pavement test passes with the
  structure left out (`Is_Clear_To_Build(..., ignore_structure = true)`: morphable tile or none, no
  overlay, no bridge, buildable land, inside the map, no Horde block).
- Such a cell is paved as it lies, never levelled. Its corners are fixed, so neither it nor the
  structure moves, and the levelling of the open cells round it is exactly what it would be without
  the structure cells (test 20 of `tests/pavelevel`). A structure cell whose data is a ramp is
  refused, since the flat tile would change it.
- Price: the cell counts toward the drag's paved cells (75 per 16 or part); no level fee. A click's
  pad is already paid.
- Every kind of own structure qualifies: buildings, gates, laser fence posts and sections, structures
  under construction or being sold. Since 0.2.38 the house's own walls qualify too (user: "It should go
  under walls like it goes under buildings"): `Under_Ok` accepts a cell whose overlay is a wall of the
  house, `Is_Clear_To_Build` skips its overlay refusal for that wall when `ignore_structure` is set, and
  `IsometricTileClass::Mark` leaves a wall overlay on the cell when the tile is laid. Another house's wall
  and every other overlay still refuse the cell.
- Nothing about the structure changes. Pavement is the cell's tile, which a structure never writes;
  the structure's art is drawn over the ground, so the pavement shows where the art leaves ground
  visible. A structure placed later on pavement keeps it, and a sold or destroyed one leaves it; a
  structure destroyed on pavement leaves no scorch or crater, as pavement refuses smudges.
- Display: in a drag those cells are green as any cell paved as it lies, and the hint's second line
  ends `UNDER n` (cells under structures that will be paved). With a carried pad the placement cursor
  and the build grid show them as valid. A pad over a lone structure passes the nearness check, since
  for a levelling pad its own footprint cells count (`DisplayClass::Passes_Proximity_Check`).
- Code: `paveplan.cpp` (`Under_Ok`, `Build`, `Cursor_Cell_Ok`, `Draw_Hint`), `cell.cpp`
  `Is_Clear_To_Build` (`ignore_structure`), `building.cpp` `Pave_Cell`, `techtype.cpp`
  `Legal_Placement`, `buildgrid.cpp` `Is_Cell_Clear`, `display.cpp` `Passes_Proximity_Check`.
- No new event, rules key or save value: `PAVE_PLAN` and `PLACE` are unchanged, `Under_Ok` reads only
  synced state (cell, its occupiers, their house), and the tile fields are already saved. Computer
  players do not pave under structures (`Pave_Around` is unchanged).

## Display

Local only, drawn with the build grid's cell marks under the objects, nothing over the shroud.

- Carrying a pad: the footprint shows the click's plan. The stock cursor cells are green where the
  cell is paved (levelled or as it lies) and red where not; a cell to be cut down also gets an amber
  fill and one to be filled a blue fill, each with a light outline drawn flat at the target height.
  Ground outside the footprint that will slope gets a faint amber or blue fill.
- Dragging: the footprint cursor is hidden and the rectangle is drawn: green paved as it lies, amber
  or blue with the flat outline levelled, red with a cross refused, nothing on pavement or road,
  faint amber or blue outside where the ground slopes. The preview is worked out again when the
  rectangle changes and every 8 frames.
- Build area grid (since 26.12.1): the grid leaves the brush's own cells (one cell, or the dragged
  rectangle) to the brush, not the type's 4x4 foundation. Cells that are already pavement (the tile
  or its edge pieces) or road get a plain outline, no cross: a stroke passes over them. Only cells a
  stroke would pave but may not keep the amber cross.
- HUD explainer (since 26.12.1): with the HUD on and nothing under the mouse, the HUD's tooltip panel
  beside the sidebar shows the type's name, the stroke's figures (the hint's lines) and what a click
  and a drag do and cost (`PavePlan::Explainer`); the hint beside the cursor is then not drawn.
- Hint beside the cursor (HUD off only): `PAVE  drag to paint` (nothing to level), `PAVE 16  LEVEL 6  +$60` (a
  click with level work), `PAVE 6x4  22 cells  $150` and `LEVEL 9  +$90  2 blocked` (a drag),
  `PAVE  nothing to pave`. Short of credits the last line ends `needs $240` (the whole price).
- The owner hears the building slam once for a painted rectangle (a click plays the stock slam) and
  sees dig dust on at most 24 levelled cells.
- Sidebar tip (`BUILDTIP.INI`): `Pavement. Fast ground that stops Tiberium and burrowing units.`;
  under Definitive `Pavement. Levels the ground. Drag to paint an area.`
- The build grid counts a slope that levelling can reshape as usable for pavement.

## Remove Pavement

`GAUNPAVE` (`YRPARITY.INI`, `[BuildingTypes] 904`), `PaveRemove=yes` on a `PaveLevels=yes` type: the
same pad, cell price, build time, reach and strokes as pavement, beside it in the sidebar (cameo
`PAVEICON` until it has its own). A click clears the cell under the pointer, a drag a rectangle up to
`PaveMaxSpan` a side; each cleared cell is paid at the cell price as far as the credits reach. A cell
is cleared when it holds the pavement tile or one of its edge pieces (`ClearToPaveLat`, 16 pieces),
no wall or structure stands on it and it is in reach of the base (`paveremove.h`). Clearing sets the
clear tile and redoes the four neighbours' edge pieces; no ground moves. Road, map pavement of other
sets and medians are not touched. The preview marks cleared cells amber, blocked ones red with a
cross; the grid marks pavement open to it and leaves other ground plain. It goes through `PAVE_PLAN`
(the type decides) and `Level_Pad` refuses it, so it is never placed whole. The computer never builds
it (`AIBuildThis` unset). Save format `0x00023D`: building types save `PaveRemove`; an older save loads
with it off.

## Keys, event, save

Keys on the building type (`BuildingTypeClass::Read_INI`), set in `YRPARITY.INI` `[GAPAVE]`:

| Key | Default | Definitive | Meaning |
|---|---|---|---|
| `PaveLevels` | no | yes | Levels and paints. Read only under the Definitive ruleset. |
| `PaveLevelReach` | 2 | 2 | Levels a corner may move (0 to 12). |
| `PaveLevelCost` | 10 | 10 | Credits per levelled cell. |
| `PaveMaxSpan` | 16 | 16 | Cells a side of a painted rectangle (1 to 32). |
| `PaveSlopeSpan` | 4 | 4 | Point steps outside the plan the ground may slope (0 to 11). |

The four numbers enter the type CRC only for a type with `PaveLevels=yes`.

Rule gate: `RuleGate::Pavement_Levels()` (`Rulesets::Is_Definitive()`).

Event: `PAVE_PLAN` (49), data `PavePlan` (`short Type` building type heap index, `unsigned char
Flags` 0 or `PLAN_CLICK` (1: one cell, spends the pad), `xCell From`, `xCell To`; the size of
`WallPlan`). `LAST_EVENT` is 50. `PLACE` is unchanged on the wire and `Place_Object` still calls
`PavePlan::Level_Pad` before the stock placement. `PAVE_PLAN` is refused when the gate is off, the house is not human or is defeated,
the type has no `ToTile` or not `PaveLevels`, `Can_Build` is not 1, no finished pad of the type waits
in the house's structure factory, or the start cell is off the map. `cmdstats.cpp` counts it as a
command; replays and the sync recorder take it as any event below `LAST_EVENT`.

Determinism: the plan reads the event, the house (money, buildings, factory), the type and map cells;
no random numbers, no local player, no mouse, no render state, no floating point, no unordered
container. Sound, sight, dust and marks are local.

Save format `0x000232` (`SaveFormat_PaveLevel`): building types save the five keys; an older save
loads with `PaveLevels` off for its types. Nothing else is saved: heights, ramps and tiles are in the
map part of the save, and a drag is interface state (`PavePlan::Clear` runs on scenario clear and on
load).

## Classic and CnCNet

They do not load `YRPARITY.INI` and the gate is off: `Level_Pad` does nothing, `PAVE_PLAN` is refused,
`Is_Clear_To_Build` is called with its defaults, `Under_Ok` returns false before reading the map, and
no drag starts. The pad places only on flat
ground, as in the original.

## The excavator's remains

Removed: the excavator's code (`unit.cpp`/`unit.h` levelling, fade, pips and overrides;
`unittype.cpp`/`unittype.h` `LevelsTerrain`, `LevelRate`, `LevelAnim`, `LevelCharges`, `LevelCooldown`;
the deploy tests in `techno.cpp` and `event.cpp`; the dig pose in `idleanim.cpp`; the chatter
deployer term; `buildplan.cpp` `Leveler_Marks`; `smartdeform.cpp` `Level_Cell_Step`, `Is_Cell_Level`,
`Level_Distance`), its rules (`YRPARITY.INI` `[GEXC]`, `[NEXC]`, `100=GEXC`, `101=NEXC`, the
`GEXC=NEXC` counterpart) and text (`BUILDTIP.INI`, `SPATIAL.INI`, `IDLEANIM.INI`, `CHATTER.INI`).
Saves from `0x00020F` (types) and `0x000212` (vehicles) up to `0x000231` have their excavator fields
read and dropped.

Also removed, on the user's word "Excavator can be cleared" (2026-11-20, lane l22-excavator): the four
model files `GEXC.VXL`, `GEXC.HVA`, `NEXC.VXL`, `NEXC.HVA` from the game folder, the "Engineering
vehicle model" credit line (`shellcredits.cpp`), the announcer line "Excavator depleted" (its two WAV
files in `Speech\EVA` and `Speech\CABAL`, its caption rows in `Captions\en\speech.csv` and its rows in
`Speech\lines.csv`), the idle-animation table rows and the unused `Level_Point_Height` helper. The voice
id keeps its slot as `VOX_RETIRED_I701` (stem `00-I701`) so the later ids do not move; nothing speaks it.
Backups of the models and the two WAV files are in `modernization/graphics/_retired/excavator`; the
converter's own output is in `modernization/work_ra2dozer/out`. The manual keeps the 0.2.0 records
(`excavator-buildable.md`, `excavator-terrain-levelling.md`), since released records do not change; the
five keys have tombstones in `manual/data/tombstones.yaml`.

Old saves and maps:

- A save made before `0x000232` (0.2.21 and older) that holds a GDI or Nod excavator: when it loads,
  `Retire_Excavators` (`saveload.cpp`) sets both excavator types' tech level to -1, so they cannot be
  built, and each excavator on the map leaves at once without an explosion, a kill or a loss. An
  excavator still inside a factory or a carrier at that moment stays and has no model: it is not drawn,
  and it can still be selected and ordered.
- A map whose `[Units]`, task forces or teams name `GEXC` or `NEXC`: the name matches no type, so the
  unit is not placed and the task force member is dropped, as for any unknown type. A map that defines
  its own `[GEXC]` type gets a vehicle with no model, as any custom type without art.

## Building foundation levelling

Under the Definitive ruleset (`RuleGate::Building_Levels()`, `[General] BuildingLevels=yes`), human
players placing ordinary land structures (`ToTile=none`, not walls, upgrades, gates, laser fences,
naval structures or `PlaceAnywhere`) on sloped ground automatically level the structure's entire
`Occupy_List` foundation onto one flat height before `Unlimbo`, leaving clear ground (no pavement
laid). Already-flat footprints take the stock path at no extra cost.

- **Cost penalty**: when one or more foundation cells are levelled, placement charges
  `BuildingLevelCostPercent=` percent (default `25`, clamped `0..500`) of `BuildingTypeClass::Cost_Of`
  upfront (rounded to the nearest credit, at least 1 when positive), non-refundable on sell. Short
  credits refuse placement with `VOX_NO_CASH`, leaving ground untouched and the structure ready.
- **Geometry**: uses `BuildingLevel::Solve_Footprint` (`code/buildlevel.h`) on top of `PaveLevel`, with
  `BuildingLevelReach=` (default `2`) and `BuildingLevelSlopeSpan=` (default `4`). All-or-nothing
  onto one flat height, trying the pointer cell's height first and falling back to other heights
  present on the footprint (e.g. to match adjacent fixed pavement or structures). Fixed corners
  already at the target height stay unmoved, so buildings can level flush against existing bases.
- **Deferred placement & display**: works with `BuildPlan::Defer_Place` over own/allied mobile units
  (checking affordability before deferring and again when units clear). `BuildLevelPlan`
  (`code/buildlevelplan.h`, `code/buildlevelplan.cpp`) shows amber/blue cut/fill cells, flat
  target-height outlines, faint outside slopes, a cursor surcharge pill (`Hud_Label`) and the HUD
  explainer panel. Save format `0x000278` (`SaveStamps::Building_Level`). Test: `tests/buildlevel`.

## Not testable without the game

Zones after levelling, the GPU view's occluder and material maps over changed ground, a unit crossing a
cell as it changes, and the hitch of a 16 by 16 plan.
