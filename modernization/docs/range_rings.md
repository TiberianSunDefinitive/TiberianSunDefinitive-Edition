# Range rings (minimum and maximum range of selected artillery)

Status 2026-11-15: written and compiled; never run, never seen on screen. Everything below about
how it looks is a design intent, not an observation.

Files: `code/rangering.cpp`, `code/rangering.h` (new; picked up by the source glob in
`code/CMakeLists.txt`, which needed no edit), one include and one call in `code/tactical.cpp`
(`RangeRing_Draw();` right after `BuildGrid_Draw(*composite);` in the foreground draw pass).

## What the player sees

Select one or more of your own units that have a weapon with a minimum range, or that must
deploy to fire. On the ground round each:

* a thin ring at the longest distance a shot can be fired at;
* where the weapon has a minimum range, a thinner inner ring at the shortest distance, the band
  between the rings very lightly tinted, and the dead zone inside the inner ring faintly hatched
  (thin horizontal lines, so it reads by pattern and not only by tone);
* a vehicle that must deploy and has not (Nod Artillery, GDI Juggernaut) shows the envelope it
  would have if it deployed where it stands: the same two rings, dashed, a little lighter, with
  no tint. Once deployed (it has become the structure) the rings are solid and tinted;
* several selected units show one outline instead of a ring each (below);
* the rings fade in over 0.15 s when the unit is selected and out over 0.15 s when it is not.
  Nothing pulses.

Colour is the player's own house colour, lightened a third toward white for the lines (as the
King of the Hill edge is), at low opacity. Own units only (not enemy, not allied); no option, INI
key or hotkey; on by default.

## Which units qualify (decided from rules data, not names)

`Qualify()` in `rangering.cpp`, reading the same fields the simulation reads:

1. a vehicle whose type has `IsDeployToFire` (`UnitTypeClass`, INI `DeployToFire=yes`)
   qualifies, undeployed, as a preview. The weapon is that of the structure it deploys into
   (`TechnoTypeClass::DeploysInto`, then `Get_Weapon(0)`, or slot 2 when the unit is elite: the
   same choice `TechnoClass::Get_Class_Weapon_Data` makes), falling back to the unit's own;
2. that structure qualifies once deployed: a building whose type's `UndeploysInto` is a
   `DeployToFire` vehicle, with its own weapon (`Get_Class_Weapon_Data(0)`);
3. any other vehicle qualifies when one of its two weapons has `MinimumRange > 0`
   (`WeaponTypeClass::MinimumRange`, INI `MinimumRange=`); if both do, the longer-ranged one.

A third kind, `RR_KIND_SENSOR` (`Qualify_Sensor()`), shows a sensor array's detection radius when
the array or its mobile unit is selected: a powered building of the player's with `SensorArray=yes`
draws a solid circle, and a unit whose `DeploysInto` is such a building (`LPST`, `NLPST`) draws a
dashed preview, 0.85 alpha, following the unit cell by cell. The radius is the type's
`CloakRadiusInCells` (25 for `GADPSA`/`NADPSA`; the mobile unit uses its `DeploysInto` type's),
the sim's strict flat radius from the centre cell (`BuildingClass::Enable_Sensor_Array`), drawn
on the ground and broken at the shroud. It has no tint and no minimum ring, never merges into a
group outline, and reuses the EM pulse's geometry builder. A deployed array also draws four
trailing spokes (alphas 0.05, 0.2, 0.4, 1.0 of the ring alpha) sweeping at 0.005 rad per frame,
replacing the old CPU spokes. With the GPU view on, `BuildingClass::Draw_Radial_Indicator` returns
early for sensor arrays; cloak generators and the classic view keep the old green ellipse.

Not included: buildings that are not the deployed form of such a vehicle (the garrisoned RPG
tower `GAROCK` has `MinimumRange=2` but is a structure, not a unit; the Tick Tank deploys but
does not need to), infantry, aircraft (none has a minimum range in the current rules).

### In the current rules (`C:\Westwood\SUN\rules.ini` plus `firestrm.ini`, scanned by
`modernization/tools/_rr_scan.ps1`)

| Type | Name | Why | Range / Min (cells, as written) |
|---|---|---|---|
| ART2 | Artillery (Nod) | DeployToFire=yes, Min 5 | 18 / 5, arcing |
| GAARTY | Deployed Artillery | UndeploysInto ART2 | 18 / 5, arcing |
| JUGG | Juggernaut (GDI, Firestorm) | DeployToFire=yes, Min 5 | 18 / 5, arcing |
| DJUGG | Deployed Juggernaut | UndeploysInto JUGG | 18 / 5, arcing |
| HVR | Hover MLRS (GDI) | Min 2 | 8 / 2, homing missile |
| REAPER | Reaper (Nod, Firestorm) | Min 3 (`QuadLauncher`) | 7 / 3, cluster, homing |

(Superseded by the update below: the Hover MLRS and Reaper no longer get rings. They do not deploy; they had qualified only
because they have a minimum range. The rule in `Qualify()` item 3 was the one line dropped.


## Where the numbers come from

The simulation's fire test is `TechnoClass::Can_Fire` (techno.cpp), whose range part is
`TechnoClass::In_Range` (techno.cpp) which calls `TechnoTypeClass::In_Range(coord, target, weapon)`
(techtype.cpp). The ring is that function solved for distance, per direction, with the height of
the ground there as the target height. The unit's own height is `Center_Coord().Z`; targets
are taken to stand on the ground (`Get_Height` of the cell, as the build grid does).

Minimum range: `(coord - tcoord).Length()` is the three dimensional length (`TPoint3D::Length`,
point.h) and a target is refused when it is under `weapon->MinimumRange`. So the dead zone's
horizontal radius is `sqrt(Min^2 - dz^2)` (zero where the ground is higher or lower than Min).

Maximum range, two cases, as in `TechnoTypeClass::In_Range`:

* **Lobbed weapons (arcing projectile, `BulletTypeClass::IsArcing`, which is Artillery and
  Juggernaut): the simulation has no `Range` test at all.** It asks only whether the shot can
  arrive: `Is_Projectile_Trajectory_Valid(weapon->MaxSpeed, horizontal distance, height,
  gravity)` (combat.cpp). `MaxSpeed` is not the INI `Speed=`: `WeaponTypeClass::Init_Max_Speed`
  (weapon.cpp, called from rules.cpp after the INI is read) overwrites it for projectiles with
  `ROT=0` with `Calculate_Projectile_Speed(Range, gravity)` = `floor(sqrt(Range * gravity * 1.2))`
  (combat.cpp). Gravity is `[AudioVisual] Gravity=6` here (halved for floaters,
  `Get_Floater_Gravity`). The reach for height difference dz comes out of the function's
  discriminant, `sqrt(v^4 - 2 v^2 dz g) / g`, and the code checks the answer against the real
  function (stepping inward if it refuses). **Effect: the Artillery and Juggernaut can fire
  farther than the INI `Range=18`**: on level ground v = 182, reach = 5520 leptons = 21.56
  cells. The ring shows 21.56, not 18, because that is where the simulation lets them fire. The
  18 is still used elsewhere (`TechnoClass::Weapon_Range`: target scanning, pursuit decisions),
  so a unit will not pick targets by itself out to 21.5, but an explicit attack order is
  accepted out to it. Higher ground (target above the gun) shortens it, lower ground lengthens it.
* **Other weapons** (Hover MLRS, Reaper): `Range - CELL_LEPTON / 3` (a third of a cell less than
  the INI value), measured in three dimensions, so horizontal reach is
  `sqrt(r^2 - dz^2)`; a target higher above than the horizontal distance cannot be hit. The
  simulation adds half a building's size to the reach against structures; the ring does not.

The deployed structure's weapon is read from its own type when selected as a structure, and for
a preview from the type the vehicle deploys into, so a ruleset that gives the two different
weapons draws the right one in each state. In the current rules they are identical.

What the ring does not model: the "ground firing angle" rule at the end of `In_Range` (a gun
at or below ground level), bridge decks (`IsUnderBridge`), and the deployed structure's centre
being a little off the vehicle's (a preview is drawn about the vehicle's own centre).

## Drawing method

* Per unit, `RR_N = 128` samples evenly spaced in angle. For each: ground height at the nominal
  radius, reach for that height, move the point, read the height again, reach again (two
  passes, since the height depends on where the point lands); the final point's ground height
  and `Coord_To_Pixel_Absolute` give the screen position, so rings follow ramps and cliffs
  the way the build grid's cell corners do. The inner ring is built the same way with the
  minimum reach. Samples outside the playable area (`In_Radar`, `In_Local_Radar`), under the
  shroud (`MapClass::Is_Shrouded`), or that the weapon cannot reach at that height, are not
  shown; a ring breaks at such a sample (segments need both ends shown), so it never outlines
  unexplored ground.
* Lines: `GpuPost_Add_Overlay_Line` (anti-aliased, `GPU_WEATHER_ALPHA`), one per segment; the
  inner ring uses every second sample; dashes are cut in screen space (9 px on, 7 off).
* Tint: even-odd scanline fill of the outer and inner ring (a ring with a hole), in 4 px rows,
  as `GpuPost_Add_Overlay_Rect` rectangles, like the build grid's GPU fill; the dead zone's
  hatch is a 1 px rectangle on every third row. Sectors with a hidden sample are left out, so
  the tint stops where the lines do. Absolute map pixels are cached per sample; each frame only
  subtracts the scroll.
* Layer: the GPU overlay lists, drawn after weather and the shroud and under the CPU interface
  sprites (selection boxes, health bars, text). They are never graded, bloomed or distorted.
  **GPU world view only** (`GpuSprite_Skip_Cpu`): with the view off nothing is drawn.
* Rebuilds: a unit's rings are rebuilt when it has moved a sixteenth of a cell (about 3 to 4
  px) or its weapon or deployed state changed; the shroud test is repeated every 6 game frames.
  Fades use the wall clock, so they continue while paused.

## Groups

Two or more selected qualifying units: no ring per unit and no tint. One outline, the edge of
the ground at least one unit can fire on, so a group reads as one deployment footprint. Each
unit's sample on its outer ring is kept only if no other selected unit's firing area (outside
its minimum range and inside its maximum range, by more than 6 leptons) strictly covers it; an
inner-ring sample likewise survives only where no other unit can fire on it. That is the exact
boundary of the union of the units' firing areas, so the inner rings that remain mark only the
ground that **no** unit in the group can hit (the combined dead zone), drawn fainter than the
outline. Chosen over drawing every unit's inner ring because 30 stacked inner circles are noise,
and because "where can this group not shoot" is what the player needs. A deployed and an
undeployed unit in one group both count as coverage; each draws its own pieces solid or dashed.
Two units standing on the same spot show one ring.

Cap: 32 units (in selection order); qualifying units beyond that get nothing. A unit leaving the
selection fades out as itself while the rest re-form the outline, so the outline changes
shape at once on the frame the selection changes, without a cross-fade of the pieces.

## Look values (all in `rangering.cpp`, alphas at full fade-in, times the fade)

| Value | Setting |
|---|---|
| Outer ring | half width 0.75 px, alpha 0.42 (King of the Hill edge: 1.0 px, 0.95) |
| Inner ring | half width 0.60 px, alpha 0.30 |
| Group outline / combined dead zone | alpha 0.46 / 0.30, same widths |
| Band tint | alpha 0.035, house colour |
| Dead zone hatch | 1 px lines every 12 px, alpha 0.10 |
| Deploy preview | dashed 9 on / 7 off px, alpha x0.85, no tint |
| Line colour | house colour + 34% toward white; tint colour: house colour |
| Fade in / out | 0.15 s linear (wall clock), tint fades with the same ease; none when grouping |
| Pulse | none |

## Cost (estimates, nothing measured)

* Nothing selected, or nothing qualifying: a scan of `CurrentObject` (a few type checks per
  selected object) and an early return. No allocation.
* One unit, standing: no rebuild; about 190 line quads (128 outer, 64 inner) and, deployed,
  roughly 400 to 600 tint rectangles for a ring about 800 px tall at 4K, about 2 000 to 3 000
  overlay vertices. Estimated 0.05 to 0.15 ms CPU a frame. Moving: add one rebuild per 3 to 4 px
  of travel, 256 samples with a few square roots and two cell reads each, estimated 30 to 80 us.
* 30-unit group, standing: the outline only (the covered samples are not drawn), a few hundred
  to about 1 500 line quads, estimated 0.1 to 0.3 ms; the mask is recomputed only when a
  unit moved, changed, or the selection changed (6 game frames apart at most, for the shroud).
  While the whole group moves: 30 rebuilds (estimated 1 to 2.5 ms) and a mask pass
  (up to 7 700 samples against up to 29 others, early exit when covered, estimated 0.3 to 1.5 ms).
  GPU cost of the primitives is small (thin lines and a few hundred translucent rectangles).

## Limits and open points

* GPU world view only. With it off nothing draws (the CPU path would need the build grid's
  pixel blending; it was left out as the brief limits graphics to the GPU view).
* Overlay lists are rebuilt once per rendered frame by `GpuPost_Begin_Overlay_Frame`; the call
  sits in the same pass as the build grid and the hill zone and shares their behaviour on frames
  that do not run that pass.
* The shroud is read every 6 game frames and on rebuild; a ring can show a few frames of a
  segment that has just been shrouded again, or lag a few frames behind newly explored ground.
* Not drawn for enemies, allies, or spectators; not shown for units inside transports.
* The tint is a scanline fill: its edge steps by up to 4 px against the line on near-horizontal
  parts of the ring, which the line covers at the alpha used (to be judged on screen).
* Ground height is the cell's own (`CellClass::Get_Height`); bridge decks are ignored.
* Reading only: no simulation state, random numbers, saves or network messages touched.


## Update 2026-11-15 (after first try in game)

Changes made by the main session and checked here:

* Only deploy-to-fire vehicles and their deployed structures get artillery rings. The Hover MLRS and
  Reaper rows of the table above no longer qualify (the user ruled them out); `Qualify()` returns
  false for any other vehicle.
* The artillery outer ring is capped at the weapon's rules Range: `Max_Reach()` returns
  `min(trajectory reach, Range)`. Checked: on level ground the ring is 18 cells (the trajectory
  allows 21.56). Higher ground shrinks the trajectory reach, but it only drops below 18 cells when
  the target is about 840 leptons (about 3 cells) higher than the gun, so on ordinary slopes the ring
  stays at 18 and does not shrink; on lower ground the cap holds it at 18 (it never exceeds Range).
  Nothing else assumed the old value: the group union (`Covered_By`, `Compute_Masks`) and the tint
  read the per-sample radius and `PeakMax` computed from the same function.
* What a manually ordered attack really fires from (foot.cpp, the approach-target code, around
  lines 1182 to 1400): the unit tests `In_Range(TarCom)`. If the target is already in range by the
  trajectory test (about 21.6 cells on level ground) it fires without moving. If not, it looks for a
  clear cell to stand on that is in range, starting at `Weapon_Range - 179` leptons (18 cells less 0.7
  of a cell, so about 17.3 cells; more for a building target, by half its size; 255 minimum) from
  the target and stepping in a cell at a time, and walks there. So a unit that has to move parks
  about 17.3 cells out, and one that is already within about 21.6 cells just fires. The drawn 18
  therefore lies between the two; to match exactly one would have to pick one of them.

## EM pulse cannon range (added 2026-11-15)

The Nod/GDI EM Pulse Cannon (`NAPULS`, "EMP Cannon", `EMPulseCannon=yes`, `SuperWeapon=EMPulseSpecial`,
`Primary=EMPulseWeapon`) is a building. Its super weapon is `[EMPulseSpecial]` (`Type=EMPulse`,
`Action=EMPulse`). The pulse can be aimed only at ground within `EMPulseWeapon Range=40` (cells; the INI
comment says "was 30") of a powered cannon of the player's. Sources:

* The cursor: `SuperWeaponTypeClass::What_Action` (suprtype.cpp), called from the scroll code
  (scroll.cpp, while `Map.IsTargettingMode` is set). It picks the player's powered
  (`Is_Powered_On`) `IsEMPulseCannon` building nearest the target (`Distance`), takes
  `range = weapon->Range / CELL_LEPTON` (an integer number of cells, 40), the offset between the target
  cell and the cannon's `PositionCell` (the building's top-left cell), and returns `ACTION_EMPULSE`
  (valid) when `dx*dx + dy*dy < range*range`, otherwise `ACTION_EMPULSE_RANGE` (the "out of range"
  cursor). With no powered cannon it is always out of range.
* The click: display.cpp turns a click into a `SPECIAL_PLACE` event only when the action maps to a
  super weapon (`SuperWeaponTypeClass::From_Action`); `ACTION_EMPULSE_RANGE` maps to none, so an
  out-of-range click does nothing. `SuperClass::Place` (super.cpp) does not test the range again.
  The cursor is therefore the whole check.
* No minimum range, no height term: the test is flat in cells. The weapon's `MinimumRange` (none in
  the rules) would not be used by the simulation, so no inner ring is drawn.
* Area of effect: the warhead `EMPuls` `Spread=11`, which `EMPulseClass` (empulse.cpp) uses as a radius of
  11 cells.

### What is drawn

Kind `RR_KIND_EMPULSE` in the same code (`Qualify_Em`, `Build_Em_Geometry`):

* **When:** while an EM pulse is being aimed (`Map.IsTargettingMode` names the EM pulse super weapon, the
  state the cursor logic works in), a ring round every powered cannon the player owns; otherwise a ring
  round each selected powered cannon. An unpowered cannon (the cursor ignores it) gets none.
* **Where:** a circle of exactly `(Range / CELL_LEPTON) * CELL_LEPTON` leptons (40 cells) round the
  centre of the cannon's position cell, so the edge is where the cursor flips from valid to invalid, at the
  cell scale the cursor works at (a cell is valid when its centre is inside). Same drawing as the artillery
  ring: 128 ground-following samples, breaks at the shroud and map edge, thin lightened house colour line
  (half width 0.75 px, alpha 0.42), 0.15 s fade.
* **Several cannons:** one outline of the union (same masks as the artillery group), 0.46 alpha.
* **Tint:** while aiming only, the union of the cannons' ranges at alpha 0.045 in the house colour (the
  build grid's is 0.12), filled once where cannons overlap (`Fill_Union`).
* **Area of effect at the cursor:** while aiming, when the cursor cell is accepted by the cursor's own
  test (nearest powered cannon by `Distance`, cell offset inside the whole-cell range), a faint thin circle
  of the warhead's `Spread` (11 cells) round the cell under the cursor, 48 ground-following samples, alpha
  0.26, 0.60 px half width, fading in and out with the same ease. The cell comes from
  `Map.Click_Cell_Calc(MouseCursor->Get_Mouse_Point())`, the call the cursor code makes; no input handling
  is touched. When the pointer is over an object the cursor tests the object's own position cell, which
  may differ from the cell under the pointer by a cell or so; the circle uses the pointer's cell.

### Other range-limited super weapons (checked in suprtype.cpp, super.cpp, rules.ini, firestrm.ini)

Only the EM pulse has a launcher-relative range: `What_Action` returns the rules `Action` unchanged for
every other type. Multi Missile and Chemical Missile (`Action=Nuke`/`ChemBomb`) launch from any silo
(`Find_Building`) or, when a one-time missile, fly in from the nearest map edge; no range. Ion Cannon
(`Action=IonCannon`) and Drop Pods (`Action=DropPod`) land anywhere; Firestorm Defense has no target;
Hunter Seeker is placed near its building with no target. So no other ring was added.

### Cost (estimates, nothing measured)

Not aiming and no cannon selected: nothing beyond the scan of the selection. Aiming with a few cannons:
one pass over `Buildings` (hundreds of entries) per frame, a rebuild only when something changes (a
cannon built, sold or powered down) or every 6 frames for the shroud, 128 line quads plus up to about
250 to 300 tint rectangles per cannon after merging (the 40-cell ring is large on screen and mostly
clipped at the view edge), the cursor circle 48 samples a frame. Estimated 0.05 to 0.2 ms.

### Limits

* The ring is drawn at the cell scale of the cursor; between cell centres the true "valid" boundary is a
  staircase of cells, the circle passes through its corners.
* Cannon power state is read each frame; a cannon that loses power fades out.
* GPU world view only, like the rest.



## Placement previews (added 2026-11-15)

While the player carries a building for placement (`Map.PendingObject` is a building type of the local house and the cursor is on the map), `Qualify_Pending` in `rangering.cpp` adds `RR_KIND_PLACE` rings. They never group with other rings, carry no tint, and fade as the others do (entries are keyed by one of eight static slots). Same GPU-view-only rule as the rest; render-only, nothing written to simulation state.

- Plain defense (Obelisk, Laser, SAM site, and so on, any building with a weapon that does not undeploy): one ring from the weapon's range, centred on the footprint's centre (`Center_Coord`'s formula applied to the top-left cell). Built with `Build_Geometry`, so arcing weapons, minimum range, terrain height and the shroud behave as for artillery.
- EM pulse cannon: one dashed circle of the whole-cell range (40 cells) round the centre of the top-left cell, the same circle `Qualify_Em` draws for a built cannon.
- Base structure that takes an upgrade (Component Tower): one ring per owned, buildable upgrade type that has a weapon, at the cursor. Types the player cannot build yet draw at half strength. A tower holds one upgrade, so the rings are alternatives.
- Upgrade being carried: full strength on the own host under the cursor that `Can_Upgrade` accepts; otherwise half-strength rings on up to eight own hosts that accept it.

Rings are told apart by colour and dash: a ground weapon is solid amber, an arcing one dashed orange, an anti-air one dashed sky blue (each blended 40% into the house line colour), the pulse cannon dashed in the house colour. Placement rings use the preview scale (0.85) on the normal ring alpha. There are no text labels; the ring code has no text path.

## MCV build zone

While an own undeployed MCV (a unit whose `DeploysInto` is a Construction Yard) is selected and no structure is being carried, `BuildGrid_Draw_Deploy_Preview` (buildgrid.cpp, called from tactical.cpp before `BuildGrid_Draw`) tints the ground the yard would open for building. The yard's footprint sits at `Adjacent_Cell(PositionCell, FACING_NW)`, the cell `Try_To_Deploy` uses. The zone is the ring of cells within the yard's `Adjacent + 1` (3 for GACNST) around that footprint, limited to clear terrain (`Is_Clear_To_Build` with no object test, so water, cliffs and rock are left out). Several selected MCVs (up to 8) draw as one union. It is the King of the Hill neutral look (colour 214/226/240) at a fraction of the strength: fill 0.022, lines 0.06, edge 0.22, edge half width 0.60, no centre diamond. It fades over 0.15 s. It is drawn in the GPU world view only (`GpuSprite_Skip_Cpu`); the classic view shows nothing. It does not check that the deploy spot is legal and does not follow the structure picked, only the yard's own adjacency. Both the zone and King of the Hill share `Draw_Zone_Cells`; `BuildGrid_Draw_Zone` is a wrapper with the circle test and is unchanged in look.

## Support power areas (added 2026-11-19, i19-powers-hud)

`Draw_Support_Areas` in `rangering.cpp` runs every frame of the GPU world view, ahead of the selection checks, so it needs nothing selected. The classic view shows nothing, like the rest of this file.

- Aiming: while `Map.IsTargettingMode` names a support power (`SupportPower=yes`) that acts on an area and the cursor is over the tactical view, an outline follows the cell under the cursor (`Click_Cell_Calc`). Radar Scan: a circle of `RevealRadius` cells plus half a cell (8.5 cells for `NodRadarScan`), the area `Map.Sight_From` reveals. Seed Tiberium: a diamond of the seeding craft's primary warhead `SeedRadius` plus half a cell (2.5 cells for `TibSeedWH`), the shape combat.cpp plants (|dx| + |dy| cells). Powers without an area (Air Raid, the drops) show nothing.
- After a scan: `SuperClass::Place` calls `RangeRing_Note_Scan` for every radar scan; a scan by the local player, an ally, or any house for an observer keeps its circle on the map for 12 seconds of wall-clock time, fading in over 0.15 s and out over the last 2 s. At most 8 are kept. The scan's reveal is permanent; since 26.12.13 it is no longer instant (next item), and this ring marks where it went, not a live window.
- Reveal wave (scan-2201, `code/scanwave.h`): the scan opens the shroud behind a front that runs from the target to `RevealRadius` over `RevealWaveSeconds=` (scan2-2224: default 1, 0 to 3, read to the millisecond; 0 is the old instant reveal). When the scan lands, `SuperClass::Place` turns it once into game frames with `ScanWave::Wave_Frames` from `Options.GameSpeed` and whether the game is a network game, and keeps them in `ScanFrames` for that wave. Nominal rates: campaign and skirmish speed n 62.5 / n a second (`mainloop.cpp` `Paced_Tick_Ms`, n * 16 ms), speed 0 140 (`FASTEST_TICKS_PER_SECOND`, the pacer's rate; unpaced without camera zoom); network speed 0 60, speed 1 45, speed n 60 / n (`queue.cpp`, the most the lockstep runs at). 1 s is 140 frames at speed 0 and 21 at speed 3 in skirmish, 60 at speed 0 in network play. `RevealWaveFrames=` (0 to 300, unset by default) overrides with a fixed frame count. With the classic CPU world view (`GpuSprite_Skip_Cpu` false) `RangeRing_Draw` returns early: the reveal is still gradual but no front is drawn. `SuperClass::Scan_Wave_AI` (called for every super weapon from `HouseClass::Super_Weapon_Handler`) calls `Map.Sight_From` at `ScanWave::Revealed_Radius(frames since landing)` whenever it grows and at the full radius on the last frame, so the final cells are the instant scan's. The wave in flight is saved (`SaveStamps::Scan_Wave`). `Draw_Scan_Waves` draws the front at `(RevealRadius + 1) * t / ScanFrames` cells, up to one frame ahead of the latest tick, 128 samples following the ground: `RevealWaveLook=Ring` one line (half width 1.1 px, alpha 0.85), `Field` (default) a wider front line and six fainter lines 26 leptons apart behind it; in over 2 frames, out over the last fifth of the wave.
- Look: the house line colour (as the other rings), alpha 0.60, half width 0.90 px, 64 samples, following the ground height. The outline is drawn over the shroud too, because a scan may be aimed into it; it breaks only off the map.

Render-only: `RangeRing_Note_Scan` writes only this file's own list, which nothing in the simulation, saves or network reads.

### Arrival path (added 2026-11-20, P14)

While a power whose craft fly in from the map edge is aimed (`SuperClass::Support_Arrives_From_Edge`: Air Raid, Seed Tiberium, a drop by aircraft; not the tunnelling Rapid Deployment), `Draw_Support_Areas` asks `SuperClass::Support_Arrival_Cell(PlayerPtr, cell under the cursor)` where they enter, the same call the simulation uses when the power fires. From that cell it steps toward the aim, 64 leptons at a time, to the first shown cell of the play area, and draws there a chevron pointing inward (11 px). A dashed line (10 px dashes, 7 px gaps, half width 0.80 px) runs from the chevron to the area ring, or to the aim cell when the power has no area, and ends in a smaller chevron. House line colour, alpha 0.70, fading in and out with the ring. It reads synced state only and writes nothing outside this file.
