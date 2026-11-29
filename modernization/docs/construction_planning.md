# Construction planning

Wall plans, placement over the player's own units, walls on slopes and the garrison look. Code:
`OpenTS-src/code/buildplan.cpp` (plans, waiting placements, ground marks, the wall cursor's
shape and label), `buildgrid.cpp` (cell marks, the amber footprint cell, the run in the cursor's look),
`sidebar.cpp` and `hud.cpp` (the wall cameo), `house.cpp` `HouseClass::Place_Object`,
`cell.cpp` (`Is_Clear_To_Build`, `Draw_Overlay`), `building.cpp` (garrison flag, pips, window fire, door dust and sandbags),
`wallrise.cpp` and `wallrisemath.h` (walls rising out of the ground).

The simulation parts follow the Definitive ruleset through named predicates in `rulegate.h`
(`Smart_Walls`, `Place_Over_Units`, `Walls_On_Slopes`, `Walls_Rise`). Classic and CnCNet keep the original game.

Pavement's levelling and painting (`PavePlan`, event `PAVE_PLAN`) is in `pavement.md`.

## Wall plans

Applies to every wall type: a structure type whose `ToOverlay` is a wall (concrete, Nod wall,
sandbags, chain-link and other overlay walls), `IsFirestormWall` sections and `IsLaserFencePost`
posts. The design follows the stock wall placement (`_triage/i22-wall-spec.md`, version 0.2.21).

- Buy a wall and pick it up from the sidebar as before. The cursor is the stock one and nothing else
  appears beside it. There are no modes; Tab and Backspace are not used by walls (Tab opens the score
  table again).
- **Click**: the stock click. One section, plus the stock fill to an own wall of the same kind up to
  `GuardRange` - 1 cells away. The wall is used up. The cells the click would fill are drawn as
  green cursor cells joined to the cursor cell under one outline, in every ruleset (drawing only).
- **Drag** (press, move, release on another cell): a straight run from the pressed cell along the
  axis the drag is longer on (`WallCost::Snap_Straight`; a tie goes to X). The run is exactly the
  cells shown: no stock fill at its ends, so a gap left for a gate stays open. The wall stays on the
  cursor. A bend is two drags. Every cell must be in reach of the house's real structures (see
  "Walls do not extend the build area").
- **Ctrl+drag**: the outline of the rectangle between the pressed cell and the pointer, clockwise from
  its top left corner. Ctrl is read at the release.
- **Ctrl+click** (Ctrl down at the press and at the release): the ring round the base's build area
  for the type. Every cell within the type's reach (`Adjacent` + 1) of one of the house's base
  structures (not walls, gates or laser fence beams) that touches ground outside that area; enclosed
  pockets are not ringed. The ring is open for three cells where it passes nearest the click (for
  laser fence posts, every post within `ThreatRange` of that cell). While Ctrl is held with no button
  the ring is shown with its price and the opening follows the pointer. A click on one cell with Ctrl
  down only at the release sends nothing.
- **A click the stock placement refuses** (the cell held by units) that a plan would accept (held
  by the house's own units) is shown as a
  one-cell plan with its label, and a click sends it instead of "Cannot deploy here". The wall stays
  on the cursor.
- **Right click during a drag** drops the drag; the wall stays on the cursor. **Right click** otherwise
  puts the cursor away as stock. If a plan was sent with this wall since it was picked up and the
  factory has no queued copy of the type, the wall is handed back with the stock `ABANDON`: its price
  returns and the defence slot is free. With queued copies, or with no plan sent, it stays READY.
- A release with the pointer off the map view drops the drag. A gesture with no cell that can take a
  wall sends nothing and says "Cannot deploy here".
- The map scrolls at the screen edge during a drag, as it does with no button down
  (`ScrollClass::Scroll_Edge` lets a wall drag through while the button is down).
- Laser fence posts: only the ends, the turns and every `ThreatRange` cells of a run get a post, so
  the posts link up into fences.

What is drawn:

- A shape (drag, Ctrl held, or the one-cell plan) is drawn over the objects in the placement cursor's
  own look (`BuildGrid_Draw_Run`): green cells (fill 0.22) where a wall will be queued, red cells with a
  cross (fill 0.30) where not (blocked ground, out of reach, past the queue limit), one outline round
  the whole shape, green when any cell is green. The stock cursor cell is not painted while a shape is
  shown. Cells that already hold a wall or a structure, or are queued, are not drawn. In the ring,
  ground that refuses a wall (cliff, water, corner ramp) is left out rather than drawn red.
- One label beside the pointer while a shape is shown and at least one cell is green: count and
  price, `12 walls  $150`, `1 wall  $50`, `4 posts  $800`. It uses the v2 hover label (`Hud_Label`), or
  the classic text when the v2 HUD is off.
- Queued cells of the local player are outlined faintly in the grid's pale green under the objects;
  the line worked next is stronger. The cells of a plan sent and not yet run are drawn the same way
  and count as queued in the local preview for at most 60 frames, so a second drag right after the
  first does not show those cells free (network delay).

The cameo:

- On the old sidebar strip and the v2 HUD card the wall's cameo shows the plan like a stock build:
  the unpaid lines added to the factory's own count (shown from 2 up), the clock (the v2 card: the
  percentage), `ON HOLD` while the plan is held. The clock is one sweep over the whole plan of the
  type: `WallCost::Plan_Stage(lines_left, peak)` = `53 * (peak - lines_left) / peak`, where `peak`
  is the most unpaid lines the cameo has shown since the type last had none (local, not saved; after
  a load it starts again from the lines left). While credits are short the clock stands still. A
  factory state on the slot (building, READY, on hold) wins; only the count is added.
- With no copy of the type in its factory: right click holds the plan ("On hold"), a second right
  click cancels the type's unpaid lines ("Canceled"), left click resumes a held plan. A second right
  click within 150 frames of the first counts the hold as made even if its event has not run yet, so
  two fast clicks hold and then cancel. Otherwise the stock cameo handling applies. A new plan of a
  held type releases the hold.

### Price

Under the Definitive rules a human player pays a wall by the cell. One stock purchase lays up to
`GuardRange` cells, so the sidebar price (`BuildingTypeClass::Cost_Of`) is the purchase cost divided by
`GuardRange` (`Cells_Per_Purchase`, `WallCost::Cell_Price`). `rules.ini` lists `Cost=50` for `GAWALL`, `NAWALL`
and `GAFSDF`, but `TechnoTypeClass::Read_INI` (techtype.cpp) forces those three to `Cost=250`, as the original
game did; with `GuardRange=5` a cell costs 50, five cost 250 and six cost 300. Sandbags `GASAND` keep
`Cost=25` per five, 5 a cell. Release 26.11.3 charged one purchase per started line of five (250 for 1 to 5
cells, 500 for 6). A paving pad is divided among its cells the same way. A computer house pays the stock
purchase price.

- A click lays one cell. The stock fill to an own wall is gone for human players and the cursor
  promises none; drag to lay more.
- A drag, box or ring queues one section per cell, each paid when it goes up. The label shows the
  count and the total (`12 walls  $120`). The event keeps only the cells the house can pay for after
  what its queue already owes, in plan order; the preview shows the cells past that point red and the
  label adds `need $N more`.
- The computer is unchanged: it buys each wall cell of its base plan at the stock purchase price,
  and a computer house's placement keeps the stock fill.
- Build time: a human player's wall cell from the factory takes the stock time of the whole purchase
  divided by the cells it laid (`WallCost::Cell_Build_Time`, applied in `TechnoClass::Time_To_Build_For`
  and the cameo tip), never under one frame a production step (54 frames) and never over the stock
  time. Five cells bought one after another take about as long as one stock purchase did. The computer
  builds at the stock time.

Laying:

- Each house works the front of its queue: its first job that is paid or not held. Each section is
  paid when it goes up, at the cell price; one held by units goes back to the queue unpaid. Saves from
  before per-cell pricing still hold paid cells, which go up free.
- Pace (`Step_Frames`): one section every `WALLPLAN_WAVE_FRAMES` = 3 game frames for a type laid in
  lines of more than one (concrete, Nod wall, sandbags, Firestorm sections). That is a line of five in
  15 frames: five sections a second at 15 ticks a second, twenty at 60 (game speed Faster). A laser
  fence post keeps the stock purchase time of its type,
  `WallCost::Purchase_Frames(TechnoClass::Time_To_Build_For(type, house))` =
  `clamp(time / 54, 1, 255) * 54` frames: 108 frames at full power, 270 at low power. The wait is
  kept when the queue empties, so no way of cutting up drags beats one section per step. Walls do not
  use the defence factory: a turret can build while they go up. There is no slam per line; the rise
  below gives one slam when the last section stands.
- Credits short when a line with cells to lay is due: the line waits, the player hears "Insufficient
  funds" once, and it goes on by itself when credits come in.
- A cell held by the house's own mobile units: they are ordered off at the first try and every 9th
  try. A cell held by any other unit (ally, enemy, deployed, immobile) is waited for, not moved. A
  held cell waits at the back of the queue (paid when its line went up) and is dropped after 40 tries
  (200 frames); the owner then hears "Cannot deploy here" (at most every 150 frames).
- A cell that can no longer take a wall is dropped; a line of which nothing goes up is not charged.
  An unpaid line whose type the house can no longer build is dropped. A damaged own section under a
  plan is a taken cell and is skipped (the stock click renews it).
- Hold and cancel touch unpaid lines only. Nothing is charged before a wall stands, so neither owes a
  refund. Paid cells still go up: a line in motion finishes (at most four more sections, within 12
  frames), and paid cells waiting for units go up when the units leave.
- Reach: a cell passes when the proximity check passes it: one of the house's real structures
  within the type's reach (`Adjacent` + 1). Walls, gates, fence posts, queued cells and cells
  accepted earlier in the same plan do not count (see "Walls do not extend the build area"). A run or
  box side is capped at 64 cells; a house holds at most 400 queued cells, and cells past that limit
  are red.

### Changes in 0.2.21

The 0.2.19 wall planner had three modes on Tab, a cursor text line, its own green and light blue
marks under the objects, a one-bend path, a ring sent by any click in Perimeter mode, Backspace to
cancel everything, and a fixed pace of one line a second. The user asked for "better interface and
more resemblances to the stock works". All of that is replaced by the stock cursor and gestures
above. A ring now goes up at the stock rate (about 3.6 s a line against 1 s before).

Left as they are: a line whose last cells are dropped after waiting for units is not refunded; ring
cells off buildable ground are left out rather than routed round; the v2 hover label keeps one
picture, so if a unit tooltip shows in the same frame the label picture is redrawn each frame.

### Walls rise (0.2.22)

The user: "Wall build: I want perimeters not to build normally but animate from under terrain
shaking until they reach position." Design: `_triage/k22-wall-rise-spec.md`. Definitive only
(`RuleGate::Walls_Rise`); no options row of its own.

- What rises: every new overlay wall section (concrete, Nod wall, sandbags, any type whose
  `ToOverlay` is a wall), however it was laid: a planned section, the stock click with its fill, a
  computer house's wall. The one hook is `BuildingClass::Unlimbo`, where a wall type turns into its
  overlay. Not rising: walls present at scenario start or on load, a damaged own section renewed by
  a stock click, Firestorm sections (a flat plate; they get one light dust puff), laser fence posts,
  fence beams and gates (their own build animations).
- The simulation is unchanged by the rise: the section is a full wall on the tick it is laid
  (blocks movement, sight and shots, can be attacked and crushed). The rise is drawing only. The rise
  list is local, fed from the simulation and never read by it; nothing is saved
  (`WallRise::Clear` runs at scenario start and on every load, so a section rising when the game was
  saved loads standing). No new event, save format value or checksum entry.
- Timing is real time, so it looks the same at every game speed: `RISE_MS` = 930 ms from first pixel
  to full height (`RenderInterp::Wall_Seconds`, which stops while the game is paused). The sink is
  `round(H * (1 - p)^2)` pixels, where `H` is one height for the whole shape set (the art frames'
  highest to lowest opaque row: 31 for concrete and Nod wall, 26 for sandbags).
- Drawing (`CellClass::Draw_Overlay` wall branch, `WallRise::Draw`): the frame is drawn sunk and
  clipped column by column at its own foot (the lowest opaque row of each column), in runs of
  columns with the same foot row, each one `Draw_Shape` with its own clip window. Depth is kept at
  the standing section's: the sink is added to the height offset, less the rows cut and a third of
  them for an uncompressed frame. Both views use the same path; the GPU view records each run as an
  ordinary sprite record. A column that holds two separate pieces of wall (a T or a cross) clips
  both at the lower foot, so the rear piece shows in its gap while it rises (measured: 1 to 3 columns
  in about half the frames).
- Shake: sideways only, a fixed pattern at 30 steps a second, 2 px below half height, 1 px to 0.85,
  then still; neighbouring cells are out of step. Accessibility "Screen shake" off stills it.
- Shadow: not drawn under half height (`Draw_Overlay_Shadow`).
- Dust, sound: three dust puffs and six clods at the start (`Spawn_Dig_Effects`, which makes no
  sound), one light puff at half height, the stock gate grind (`Rule->GateUpSound`, `GATEUP1`, played
  with the cue `WallRise`) at most once every 2.1 s for all sections, and one `BuildingSlam` when the
  last rising section tops out (not when the list empties because
  a section was destroyed, and not again within 2 s). Only for cells the local player sees (mapped
  and not fogged); a fogged cell, including the fog's remembered wall, is drawn standing. The stock
  placement slam in `HouseClass::Place_Object` is skipped for a wall type under the gate.
- CPU drawer: `WallRise::Frame_Begin` runs in `Tactical::Render` before the redraw decision and
  registers each rising cell's overlay and shadow rectangle (2 px wider for the shake, half a level
  higher on a straight ramp) as a dirty area, also on the render it tops out.
- Classic and CnCNet: nothing rises and the stock slam plays.

### Rise sound (after 0.2.23)

The user, after 0.2.23: "Walls should not be making burrowing sounds". The rise played the
subterranean drill (`DigSound=SUBDRIL1`); it no longer plays any dig, drill or tunnelling sound. The
dust (`Spawn_Dig_Effects`) has no sound of its own. The rise now plays the stock gate grind
`GATEUP1` ("Gate going up" in the game's sound list), a heavy slab grinding up in its frame. The
other candidates were the Renegade samples in the `Ambient` folder: `exterior_rumble_01` and
`earthquake_large_01` are the tunnelling and surfacing sounds of the subterranean APC and tank, the metal
thunks are slams, `metalskid` is a bright scrape. `GATEUP1` is held to 0.4 of full level and two at
once by `SPATIAL.INI` `[WorldSounds]`; the rise starts it at most once every 2.1 s, about the
length of the gate sample, so a long wave plays one grind at a time. One `BuildingSlam` when the
last section stands, as before. `SPATIAL.INI` `[WorldSwap]` `GATEUP1@WallRise=level,sample` can
give the rise another sample without touching gates.

## Walls do not extend the build area

The user, after 0.2.23: "Walls ... should not be expanding build perimeter." Definitive only
(`RuleGate::Walls_Not_Base`); Classic and CnCNet keep the original test. The rule is the pure
`code/wallreach.h`, tested in `tests/wallcost`.

How the original lets walls creep: the proximity check
(`DisplayClass::Passes_Proximity_Check`) passes a placement when, within the type's `Adjacent` + 1
cells of its foundation, it finds one of the house's structures with `BaseNormal=yes` that cannot be
garrisoned, or, for a wall type (`Wall=yes`), any cell whose `Owner` is the house. A wall section
owns its cell (`BuildingClass::Unlimbo` sets it; a scenario wall takes the house of the nearest structure whose house is a wall owner),
so each section lets the next be placed up to `Adjacent` + 1 cells further out (5 for concrete), and
walls walk across the map. Wall plans did the same through cells accepted earlier in the plan and
cells queued. Other structures and pavement were never placed off walls: wall sections are overlays,
not structures, and the stock rules give walls, gates and laser fence posts `BaseNormal=no` (the
engine also forces it off for `NAPOST` and `NAFNCE`).

Under the Definitive rules:

- An owned cell no longer counts for any placement.
- No wall kind counts as base, whatever its `BaseNormal`: a type whose overlay is a wall, a
  Firestorm section, a laser fence post or beam, a `Wall=yes` type and a gate. Gates and posts are
  included because they are wall pieces the player strings along a wall line; counting them would
  let a gate or post at the end of a wall carry the build area on.
- A wall plan accepts a cell only when the house's real structures reach it. Queued cells and cells
  accepted earlier in the plan give no reach.
- The same test is used by the stock click (`Passes_Proximity_Check`), the placement grid's build
  area (`buildgrid.cpp` `Is_Proximity_Source`), wall plans (`buildplan.cpp` `Near_Base`) and
  pavement plans (`paveplan.cpp` `Base_Feet`), through `BuildPlan::Is_Base_Structure`.
- The base ring is unchanged and stays whole: its cells are the edge of the area within `Adjacent`
  + 1 of the real structures' foundations, which is exactly the reach the proximity test now uses, and
  laying its sections changes no one's reach, so no later section of a ring becomes illegal.
- Unchanged: the stock click's fill between the clicked section and an own wall of the same kind in
  line, up to `GuardRange` - 1 cells (the clicked section itself must be in reach). Walls that stand
  already keep their place. Computer players do not use the check
  (`Passes_Proximity_Check` passes every house but the local player's, and their own base planner
  picks sites from their base nodes), so their placement is unchanged.

Determinism: the test reads only synced state (the ruleset, cells, structures and their types). The
stock click's check runs only on the placing player's machine, as in the original; a wall plan's
reach is worked out inside the `WALL_PLAN` event on every machine. No new event, save format value
or checksum term. A replay with wall plans recorded under the Definitive rules on an earlier build
can go out of step where a plan chained beyond the base.

## Placing over own units

- A structure placed where the house's own or allied mobile units stand (infantry and vehicles that
  are not deploying, not levelling or unloading, and not immobilized) is accepted: the units are
  ordered to the nearest free cells outside the foundation and the structure is placed by itself
  once the cells are clear. Units still on the cells are ordered off again every 3 seconds. A
  unit already driving to a destination outside the foundation is left to its own orders.
- If the cells are not clear within 20 seconds (300 frames), or something that will not move
  arrives, the placement is dropped with the announcer's "cannot deploy here"; the finished
  structure stays ready on the sidebar, so nothing is lost. A new placement order from the same
  factory replaces a waiting one.
- The cursor shows three kinds of cell: green (free), amber with a small diamond (held only by units
  that will move off), red with a cross (blocked: buildings, enemy units, deployed units, terrain).
  A footprint with amber cells and no red one is outlined in amber. A waiting placement shows its
  foundation in amber until it is placed or dropped.
- Walls, gates, laser fences, upgrades and paving are not deferred. Computer players are not
  affected.

## Walls on slopes

- Overlay walls (concrete, sandbags, fences) may be placed on a straight ramp (`RAMP_WEST` to
  `RAMP_SOUTH`) and are drawn half a height level up, standing on the middle of the slope. The
  stock gap fill and any other code that asks whether a wall may stand on a cell follow the same
  rule. Human houses only; a computer house's walls stay off ramps. The lift is drawn under the
  Definitive rules only.
- Not done: corner and double ramps and cliffs. The wall art is upright sprites with fixed
  connection frames; a corner ramp has no single middle height, and a cliff cell changes height
  inside the cell, so a wall there would float or sink into the ground. Firestorm sections and
  laser fence posts are structures on a foundation, which the engine keeps off every ramp.
- The sprite is lifted, not sheared: on a steep straight ramp the wall's foot shows a small gap on
  the low side.

## Garrison look

Display only.

- A garrisoned civilian structure flies the waving flag (GARFLAG.SHP) in the holder's house colour on
  the roof line above the middle of the foundation, as before version 0.2.12. The roof lamp of 0.2.12
  is gone. Tech structures keep their flag.
- A row of occupant pips stands over the structure, drawn like a transport's passenger pips
  (PIPS2.SHP, 4 pixels apart, at most 20): one per place, filled with the occupant's own pip colour
  (the infantry type's `Pip=`), empty for a free place. Whoever can see the structure (not shrouded,
  not fogged) sees the row, which matches what the flag and the manned window barricades already show
  every player. The `n/max` count text is gone; the pips carry the count.
- Window fire (GPU world view only): each shot a garrison occupant fires flashes a manned window
  barricade on the wall face that points most toward the target, other manned windows on that face
  taking the next shots of the same frame. A weapon with an invisible projectile (rifles, machine
  guns) also draws a tracer streak (at most 36 pixels) running from that window to the target over
  3 game frames. The window positions are the barricade slots, so they come from each building's own
  wall outline. Only the front walls have slots, so a target behind the building is fired at from the
  window on the nearer side. The projectile and its stock muzzle animation still leave from the
  shooter's own slot; only the flash and tracer move to the facing wall.
- Door dust (GPU world view only): when the occupant count changes (soldiers entering or leaving,
  or killed inside), five soft dust puffs spread from the door, the front corner of the walls, over
  24 game frames (lighter on snow maps).
- The Developer page scales the window fire, tracers and door dust with "Garrison fire and dust"
  (`[Developer] GarrisonEffects`, default 100%; 0 turns them off).
- The sandbags ring the structure: the front runs follow its camera-facing walls (the wall bases the
  window barricades use), and two runs parallel to them close the ring behind it. The barricade
  plates, and on structures with a designed flat roof the roof parapet and rooftop fixtures, carry
  the holder's house colour; walls and sandbags keep their own. Taking, joining and leaving a
  garrison each play a sound. Details in `garrison_clearing.md` ("Garrison look: house colour,
  sandbag ring and sound").

## Determinism and saves

The queues are changed only by the `WALL_PLAN` event (number 48), by `PLACE` events and by
`BuildPlan::AI` in the game logic. They read only synced state (house, map, buildings, credits,
frame), iterate houses and queues in a fixed order and use no random numbers. They are saved from
format `0x00022A` (an older save loads with none) and added to the game CRC while any is queued.
A queued cell's line start, paid and held marks (`WALLJOB_LEAD`, `WALLJOB_PAID`, `WALLJOB_HOLD`
0x40000) are flag bits above the retry count in the saved and checksummed `Tries` field, so the
save format did not change (0x000231 stays the last); a save made before the line price loads with
no marks, and its queued cells are bought in lines of up to `GuardRange` consecutive cells. A
0.2.20 save with queued walls loads and is built at the new pace. The event's mode byte takes three
new values: 4 `WALLPLAN_HOLD`, 5 `WALLPLAN_RESUME`, 6 `WALLPLAN_CANCEL_TYPE` (they need a wall type
and act on the house's unpaid jobs of it); 3 `WALLPLAN_CANCEL` is kept and no longer sent. No new
event number. A replay recorded on 0.2.20 or earlier with wall plans goes out of step (the pace
changed). The pace reads only the type's line length and, for a fence post, the house's power,
factories and build bias and the type's cost. The wave pace changed the simulation after the
first 0.2.22 build (commit a95c5904, stock pace): a replay with wall plans recorded on that build
goes out of step; a save from it with queued walls loads and goes on at the wave pace.
Everything the cursor, the label, the sent-plan marks and the cameo use is local and never read by
the simulation.
Unit move-off orders are executed as move orders in the owner's name.
