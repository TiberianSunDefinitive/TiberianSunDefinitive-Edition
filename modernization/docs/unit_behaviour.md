# Unit behaviour

Owner document for player-order behaviour of individual units that has no feature document of its own.
Related: the abandon-chase rule is in [audit_gameplay_balance.md](audit_gameplay_balance.md) section 3.3; the
chem sprayer's heal is in [chem_heal.md](chem_heal.md).

## Healers escort an attacking group

A healer is a foot unit (infantry or vehicle) whose weapon does negative damage: `TechnoClass::Combat_Damage() < 0`.
What it treats comes from its healing warhead (`HealerTriage::Classify` in `code/healertriage.h`): organic warheads
(`Verses` > 0 against `none`, such as `[MEDIC]` and a Medic-loaded `[FV]` IFV) treat infantry, and mechanical warheads
(`Verses` > 0 against `heavy`, such as `[REPAIR]` and an Engineer-loaded `[FV]` IFV) treat vehicles and landed or
low-loaded aircraft off buildings. The chem sprayer is not a dedicated escort healer; its weapon does positive damage
and heals Tiberium-friendly allies through its warhead.

### Before

`InfantryClass::What_Action` and `UnitClass::What_Action` return `ACTION_ATTACK_SUPPORT` for a healer over an enemy.
`FootClass::Active_Click_With` turns that into `MISSION_GUARD_AREA` on the healer itself, so in a mixed selection
ordered onto an enemy the attackers left and the healers stayed where they were, treating only units that came
within their guard scan. On Attack-Move or Patrol, healers received a plain `MISSION_MOVE` to the destination cell
and drove ahead of fighting units. Guarding medics also never approached wounded soldiers beyond weapon range within
`HealerGuardRange`.

### Now

When the player orders a mixed selection containing both non-healer ground units and healers to attack an enemy, or
issues an Attack-Move or non-waypoint Patrol on open ground, each selected healer is sent a `MEGAMISSION` event with
`MISSION_GUARD_AREA`, target = itself and destination = the enemy or target cell. No new event type.

On every peer, when the event executes:

- Non-healer ground units ordered to `MISSION_ATTACK`, `MISSION_PATROL`, or `MISSION_MOVE` record `OrderGroupFrame`
  and, when paired with a healer escorting on the same frame, latch `FootClass::EscortCohort` to that frame. Subsequent
  combat re-micro orders (`MISSION_ATTACK`, `MISSION_PATROL`, `MISSION_MOVE`, `REVERSE_MOVE`) keep `EscortCohort` intact
  until the unit enters a transport or building or joins a newer escort, so focusing targets or kiting no longer orphans
  the healer.
- A healer `Ctrl+Alt` area-guarding an allied ground unit (`ArchiveTarget` = that unit) runs `FootClass::Escort_Leader_AI`,
  shadowing `ESCORT_BACK_CELLS` behind the unit persistently even while it pauses and triaging injured allies within
  `ESCORT_REACH_CELLS`.
- Stationary guarding healers (`MISSION_GUARD`) approach patients acquired within `HealerGuardRange`, stop as soon as the
  patient is within weapon range, and return to `GuardOrigin` once all nearby allies are whole.

Each guard-area pass of an escorting healer (`FootClass::Escort_Group_AI` / `Escort_Leader_AI`), and stationary scans
under `HealerEscort` (`TechnoClass::Evaluate_Cell` / `Evaluate_Object` / `Target_Something_Nearby`), use
`HealerTriage::Patient_Score` and `HealerTriage::Should_Preempt`:

1. Multi-occupant cells evaluate every occupant and return the highest-scoring patient instead of stopping at the first
   injured ally.
2. Patients are scored deterministically in integers by missing-health permille, `ConditionRed` and `ConditionYellow`
   urgency, active combat (`TarCom != NULL`), unit cost, veterancy rank, weapon-range reach, distance, and a hazard
   penalty when approaching a patient on Tiberium would hurt a non-`TiberiumProof` healer.
3. Hysteresis keeps the current patient against minor score differences, while `Should_Preempt` switches immediately when
   another reachable ally drops into `ConditionRed` (or critical engaged `ConditionYellow`) while the current patient is
   safe.
4. Escort posts stand `ESCORT_BACK_CELLS` (3) cells behind the cohort centroid (filtering distant outliers beyond 18 cells
   when a nearer cluster exists) opposite the centroid of all active threats, or trailing behind the march destination
   while advancing unengaged.
5. Fixed-hull mechanical repairers (`[REPAIR]`) use a `DIR_STEP_16` (`22.5` degree) welding cone under `HealerEscort`, and
   `YRPARITY.INI` sets `[RepairBullet]` (`Range=2.6`, `ROF=23`, `Damage=-15`) and `[Heal]` (`ROF=31`, `Damage=-20`).

The escort ends, and the healer guards where it stands as it did before, when:

- no group member is left (dead, in a transport, or given another order);
- no member has a target or a destination and no member needs treatment (the attack is over);
- the owner gives the healer any order (`MEGAMISSION`) or stops it (`IDLE`).

A selection of healers only, or one where no non-healer can attack the clicked object, behaves as before.

### Limits

- Attack orders from two separate clicks that execute on the same frame for the same house form one group.
- Force-fire on the ground, waypoint orders and queued orders do not start an escort.
- Members in another movement zone still count for the centre; the post is snapped into the healer's zone.
- Computer-owned units and teams are unchanged: escorts start only from a player's click.
- Definitive rules only, through `[General] HealerEscort` (code default `no`, YRPARITY.INI `yes`). Without it the
  click sends the original `Active_Click_With` order (the healer guards where it stands), the event never sets
  `EscortGroupFrame`, and `Do_MISSION_GUARD_AREA` skips `Escort_Group_AI` (b55-leaks-units).

### Determinism and saves

Inputs: event data, `Frame`, house, positions, targets, destinations, `Strength`, rules. No `PlayerPtr`, `Options`,
wall clock or random numbers in the simulation part (`PlayerPtr` is used only in the click handler, which decides
what event to send). `AttackOrderFrame`, `EscortGroupFrame` and `EscortPost` are saved from save format 0x000211
(cleared on older loads); the two frames are in the unit CRC.

## Attack-move and hold ground (b32-move-orders)

Two player orders from the command bar and the keyboard (design: `_triage/plan-movement-modes.md`, decisions AM and
HG; layout and keys in [audit_gui_hud_ux.md](audit_gui_hud_ux.md)). Both are offered under the Definitive rules only
(`Rulesets::Is_Definitive()`, read by the interface; the commands refuse with `ScoldSound` elsewhere).

### Who takes them

`Order_Can_Hold_Ground` (ordermode.cpp): a foot object of the local player, not an aircraft, not in limbo, not a
loaner, that can move (`Can_Player_Move`) and fire (`Can_Player_Fire`: has a primary weapon, not stunned), and is not
an engineer (`Is_Renovator`). `Order_Can_Attack_Move` adds: it has a primary or secondary weapon, its weapons do not
heal (`Combat_Damage() < 0` rules out medics and the Mobile Repair Vehicle), and it is not a harvester or weed eater.
A weapon that lists no direct damage still counts (b54-ai-economy): the Cyborg Reaper's cluster launcher and web, the
Devil's Tongue and Flame Tank fireball, the Ghost Stalker's rail gun and the Mammoth Mk II's second weapon all have
`Damage=0` and were refused before.

- Medics on attack-move get the plain order a click there gives (a move to their spread cell). Chosen because what a
  negative-damage weapon does inside the patrol scan was never checked; a medic still heals on arrival in guard.
- Mixed selection: each object decides for itself in `TechnoClass::What_Action(Cell)`. Units that take attack-move
  get `ACTION_PATROL_WAYPOINT`; the rest get the action a plain click gives (move, harvest, enter tunnel). Hold ground
  goes only to the units that take it; the others are not ordered.

### Attack-move

The latch is local input state in ordermode.cpp (not saved, not sent, not in the CRC). While it is up,
`TechnoClass::What_Action(Cell)` returns `ACTION_PATROL_WAYPOINT` for an eligible unit before it looks at the
force-move and force-fire keys (so a Left Alt still held from Alt+A does not force-move), unless the caller is a
waypoint replay (`disallow_force`). `DisplayClass::Active_Click` then runs the existing group spread and each unit
sends `MEGAMISSION` with `MISSION_PATROL` to its spread cell (`FootClass::Active_Click_With`). While latched the click
ignores a waypoint on the clicked cell and does not set `IsOnWaypointPatrol` on the movers, so engineers and other
ineligible units are not turned into patrols (the existing test at techno.cpp `(ctrldown && altdown) ||
IsOnWaypointPatrol` admits renovators). The patrol engages units and structures (its scan has no filter and
`FootClass::Greatest_Threat` adds `THREAT_GROUND`), leaves its route for a target within reach and resumes it. Under
`VehicleFireOnMove` a player's vehicle that can fire on the move does not leave its route: it fires at what is in range
while it drives and fights the area only on arrival (see "Fire on the move").

A click on an enemy object is an ordinary attack; a click on an own object selects it. Any left click on the map ends
the latch, as do right click (`DisplayClass::Mouse_Right_Release`), Escape (`Keyboard_Process` pre-hook), an empty
selection and scenario clear.

Arrival (`[General] PatrolGuardsOnArrival`, foot.cpp `Do_MISSION_PATROL`, `PATROL_FIND_TARGET`): after the existing
`Enter_Idle_Mode` / `PATROL_RESET`, a patrol whose `NavCom` is empty, whose `RouteQueue` is empty, that has no team,
is not an aircraft and belongs to a human house is given `MISSION_GUARD`, the state a finished move ends in (guard with
leash). A unit waiting at a blockage keeps its `NavCom` and stays on patrol. The rule also needs an empty
`MissionQueue` (review fix): an attack, deploy or hold-ground order clears the `NavCom` and waits in the queue until
the vehicle has stopped rolling, and the patrol must not replace it with Guard in that gap. Without the key a patrol parks in
`PATROL_RESET` and answers only fire, as in the original game. This also ends a Ctrl+Alt waypoint patrol in guard;
the next waypoint leg, replayed from the owner's machine as an event, puts it back on patrol. The patrol scan's
threat pointer is now null-checked before `As_ObjectClass` (no change in result).

### Hold ground

`HoldGround` sends `MISSION_STICKY` through `Player_Assign_Mission` to each eligible selected unit; when every
eligible unit already reports `MISSION_STICKY` it sends `MISSION_GUARD_AREA` with no post instead (the Guard key's
order). Sticky runs the guard handler, drops an out-of-range target (`Approach_Target`), does not return fire from
out of range (`PlayerReturnFire=no`) and does not scatter from a crush threat (`[Sticky] Scatter=no Paralyzed=yes`).
Stop (`IDLE`) leaves the mission; Scatter moves the unit to a nearby cell and it keeps holding there. A
deploy-to-fire unit (Artillery, Juggernaut) switches to `MISSION_UNLOAD` when it gets a target, which ends the
order; accepted, not special-cased.

Leaving hold ground needs `[General] StickyTakesOrders` (review fix). In the original game
`UnitClass::Ready_To_Commence` and `InfantryClass::Ready_To_Commence` return false for the Sticky mission, so a
Sticky vehicle never starts a queued mission: a move order still drove it (the `NavCom` moves it) but it stayed
Sticky, the Guard toggle and Deploy did nothing, and an attack on a target out of range was dropped. A soldier left
it only after walking a cell (`InfantryClass::Per_Cell_Process` commences without the test). With the key on, a human
house's vehicle or soldier on Sticky is ready as one on any other mission is (a rolling vehicle still waits until it
stops), so the next move, attack, Guard or Deploy order replaces hold ground as HG-2 says. Computer houses and the
other rulesets keep the original test. Map-placed Sticky units of the player now also leave Sticky on their first
order under the Definitive rules (campaign included).

### Movement keys gated to the Definitive rules

All default to `no` in code, are reset at the start of every match's rules load (`RulesClass` reset beside
`ApproachGiveUpFrames`), and are set in YRPARITY.INI `[General]`:

| Key | Effect when on | Original game (key off) |
|---|---|---|
| `VehicleFireOnMove` | A player's armed vehicle on a move or attack-move order fires at targets in weapon range while it drives on; see "Fire on the move" below (`FootClass::Fires_On_Route`). Any vehicle's shot fired while it moves also takes the moving-fire aim error (`BulletClass::Moving_Aim_Offset`, `MovingFireScatter` 128 leptons, `MovingFireMissChance` 25 %; gated in review, it ran on every ruleset and drew sync random numbers there). | No scan; the stock `UnitClass::Do_MISSION_MOVE` only closes the door. No extra aim error. |
| `MoveDropsTarget` | Such a vehicle drops a target that leaves range instead of approaching it (`UnitClass::Firing_AI`, `FIRE_RANGE`). | `FIRE_RANGE` approaches the target. |
| `PatrolGuardsOnArrival` | See Arrival above. | Patrol waits in `PATROL_RESET`. |
| `StickyTakesOrders` | See Hold ground above. | A Sticky vehicle or soldier is never ready to start a queued mission. |
| `ContinuousDestinationCheck` | Drive locomotor re-paths every tick when the `NavCom` coordinate moves. | Not present in the original. Code default was `yes`. |
| `InstantStraightTrackStop` | Straight-track stop finishes at speed and halts on the cell. | Slows to `_deaccel`. Code default was `yes`. |
| `PreserveGlideOnFire` (`[General]` or `[Hover]`) | Hover locomotor damps throttle while firing. | No firing hook. Code default was `yes`. |

The original behaviour was confirmed against the first commit of the repository (dbfbfbfa: `UnitClass::Do_MISSION_MOVE`,
`Firing_AI` `FIRE_RANGE`, `DriveLocomotionClass::Process`, `Start_Of_Move` speed, hover locomotor). None of these keys
is saved: a loaded save reads them from the ruleset it was played on (and the mode overlay), in
`Get_All` beside the threat sensor keys.

### Determinism and saves

The orders travel as the existing `MEGAMISSION` event with existing missions; no new event, no new per-unit state,
no save format change. The arrival rule reads only `Rule`, `NavCom`, `RouteQueue`, `Team`, `RTTI` and the house's
human flag, all synced; the latch never reaches the simulation. A build with these rules and an older build would
desync in a Definitive game, so the project version moved to 0.2.1 (LAN compares the packed version, CnCNet the
version string).

### Limits

- Built, not run. Nothing here was tested in a game.
- Aircraft never attack-move (their patrol reads the local waypoint list).
- A patrolling army scans more often than a moving one (about once a second per unit); not measured.
- What a jumpjet infantry patrol does at a cliff edge was not checked.

## Reverse move (b32-reverse-move)

A player order from the command bar (Reverse, Alt+D; layout in [audit_gui_hud_ux.md](audit_gui_hud_ux.md)) that
backs vehicles up to a cell, hull and fixed guns still toward what they leave behind. Design: plan RV-1 to RV-12 and
the verification pass in `_triage/plan-movement-modes.md`; every body-facing read is classified in
`_triage/movement-modes/reverse-facing-audit.md`. Save format 0x000218.

### Who reverses

`FootClass::Can_Reverse` (foot.cpp): `[General] ReverseMove=yes` (YRPARITY.INI only), a unit of a human house, type
`Reverse=` not `no` (default yes), not a harvester, weed eater, train, wagon, visceroid or jellyfish, a weapon that
does not heal (`Combat_Damage() >= 0`: the Mobile Repair Vehicle is out; the Cyborg Reaper, whose `QuadLauncher` and
`WebLauncher` have `Damage=0` and deal damage through submunitions, is in), not tethered, sinking, falling, deploying or in a tube, and the
active locomotor is the unit's own Drive or Mech (not piggybacking: drop pod, factory exit, surfaced tunneller).
The fixed-gun units the order is for are the Tick Tank, Attack Buggy, Attack Cycle and Cyborg Reaper (Drive) and the
Wolverine and Mammoth Mk II (Mech); other armed Drive and Mech vehicles (Titan, Mammoth Tank, Disruptor and the like)
reverse too and only skip the turn-around. Hover, Tunnel, Jumpjet and Levitate units do not. In a mixed selection the
rest get the plain click order.

### The order

The latch sends `EventClass::REVERSE_MOVE` (id 43, `Data.NavCom` {Whom, Where}) per unit to its spread cell. The
handler runs the `MEGAMISSION` code for `MISSION_MOVE` to that cell, then sets `FootClass::ReverseCell` if the unit
is the sender's, its `NavCom` is the cell and `Can_Reverse()` holds. In the campaign the unit may also belong to a
second house the mission hands the player (`Is_Player_Control`); network games require the sender's own house, as
for every unit order. Without `ReverseMove` (Classic, CnCNet) it is a plain move. `Is_Reversing()` is true while `NavCom == ReverseCell`, the mission (current or queued) is
`MISSION_MOVE` and `Can_Reverse()` holds.

`ReverseCell` is cleared by the `MEGAMISSION`, `IDLE` (Stop), `SCATTER` and `DEPLOY` handlers, by any other non-null
destination (`FootClass::Assign_Destination`), by a cleared destination unless a blocker fight is under way
(`Override_Mission` with `SuspendedNavCom == ReverseCell`, so the unit backs on after it), on arrival (Drive
`While_Moving`, Mech `Movement_AI`), by `Abandon_Navigation` with a route queue, by `Limbo` (transport, carryall,
building) and when the path holds a tube (`FACING_COUNT`). The tube test runs where a track or step is picked; a
tube that is the first step of a fresh path is not seen there, so both locomotors also clear the order where the unit
enters the tube.

`FootClass::IsReverseDriving` is the physical state: the Drive locomotor sets it when a track starts
(`Start_Driver` succeeds in `Start_Of_Move`) and clears it at the track's end (after the cell-end processing, also
when the unit falls from there), when a start fails and in `Force_Track`; the Mech sets it when a step starts
(`Mark_Head_To`) and clears it on arrival (after the cell-end processing) or with nowhere to go. While set the hull is written
as the track facing + 180 (`While_Moving`) and the speed is `[General] ReverseSpeed` (0.75) times forward
(`Current_Speed`). A track jump is skipped when the flag and the order disagree, so a hull never swings 180 degrees in
one tick: an order that starts or ends mid-track takes effect at the next track or step, where the unit turns on the
spot. The turn before a step compares the hull with the path facing + 180 (Drive `Start_Of_Move`; Mech, the three
`Do_Turn` calls), and the Mech's `Move_Coord` keeps the travel direction.

### Fire while reversing

- Fixed guns (`!IsTurretEquipped || IsLockTurret`): `UnitClass::Can_Fire` widens the aim tolerance to
  `[General] ReverseFireArc` degrees either side (22.5; never narrower than the 11.25 or 22.5 of the weapon).
  `TechnoClass::Evaluate_Object` skips candidates outside that arc (`FootClass::Fixed_Gun_Bears`), and
  `UnitClass::Firing_AI` `FIRE_FACING` drops a target that left the arc so the move scan can pick another. The move
  scan itself is `VehicleFireOnMove` as for any player vehicle on a move order.
- Turreted units: with no target the turret rests over the hull (`UnitClass::Rotation_AI`) instead of swinging to
  `Direction(NavCom)`, which would point it backwards over the rear deck. Chosen as the audit recommended; it covers
  the enemy the unit backs away from.

### Travel direction for everyone else

`FootClass::Travel_Facing()` is the hull facing, + 180 while `IsReverseDriving`, or while `Is_Reversing()` and the
unit is not part way through a forward track or step (an order given mid-track takes effect at the next one, and
until then the unit still travels where its hull points). It replaces the
hull facing where the code means the direction of travel: enemy shot leading (`Predict_Target_Coord`, every shot,
the computer's included), the allied head-on test in `UnitClass::Can_Enter_Cell` (both units; the asking unit uses
the `dir` argument while it reverses), the A* moving-blocker chain and the searcher's next cell (astar.cpp), ice
breaking (`MapClass::Break_Ice`), the Drive no-path look-ahead, dust (drive.cpp and the GPU dust in shaderfx.cpp),
crush rocking (sign flipped; it is saved and in the CRC) and the mech walk cycle. While `IsReverseDriving` the walk
counter `TotalFramesWalked` (saved, not in the CRC, read only by drawing and sound) counts down instead of up
(`FootClass::AI`), so the voxel and SHP draw paths and the footstep sound phase play the cycle backwards from the
frame on show: the legs do not jump when reversing starts or stops. It counts on `ReverseSpeed` of its beats (3 in 4,
`ReverseMove::Walk_Beat_Steps`), so the feet keep pace with the slower ground speed instead of sliding a quarter more
than forward walking does. The counter may go below zero; `ReverseMove::Walk_Frame` takes the floor modulo. For a unit that never reverses every one of these reads exactly what
it read before.

### Saves, CRC, determinism

`ReverseCell` (cell pointer) and `IsReverseDriving` are in `FootClass::Serialize` from 0x000218 (older saves load
with both clear); `UnitTypeClass::IsReverse` is in `UnitTypeClass::Serialize` (older saves: yes). `Compute_CRC` adds
`ReverseCell`'s ID and the flag only while set, and the type flag only when `no`, so the check of a game without
reverse is unchanged. The rules keys are not saved; `Get_All` re-reads them from the save's ruleset. Every decision
reads synced state (`Rule`, mission, `NavCom`, path, locomotor, house's human flag) with no random numbers and no
`PlayerPtr`. The computer never sends the event. A build without the event fails the whole packet that carries it
(netpacket.cpp), so it must not meet this build: the working tree is 0.2.1 (deployed 0.2.0), which LAN and CnCNet
refuse.

### Limits

- Built, not run. The walk played backwards, the turret choice and the 22.5 degree arc are untested in a game.
- The 22.5 degree filter is a candidate filter; a homing weapon already had 22.5, so its arc does not widen.
- A unit shot at while reversing retaliates through `Override_Mission` like a moving unit, then backs on.
- Units already on a track when the order arrives finish that track forward, then turn on the spot.
- What gains what (rules.ini, firestrm.ini; YRPARITY.INI changes none of these units or weapons). Firing while
  reversing needs the move scan, which `UnitClass::Can_Acquire_While_Moving` limits. The arc doubles from 11.25 to
  22.5 degrees for the unguided guns of the Attack Buggy (RaiderCannon) and Wolverine (AssaultCannon) and for the
  Mammoth Mk II's railgun; the Attack Cycle's missiles and the Mammoth Mk II's tusks are homing and already had 22.5,
  so they gain the target filter only. The Tick Tank (`DeploysInto=GATICK`) and Cyborg Reaper (weapons with
  `Damage=0`) are refused by that scan, as are the Stealth Tank (cloak), Mobile Artillery and Juggernaut (deploy to
  fire): they pick no target on the move, reversing or not, so for them reverse only skips the turn-around. The plan's
  table and its Tick Tank test line assumed otherwise. Every reversing unit moves at 75 percent of its forward speed.

## Scout order (b56-scout-order)

A command bar button after Reverse and the command `ScoutOrder` on Alt+S (claimed with `Claim_Free_Key`; the keyboard
file wins), Control category, so it is listed in Options > CONTROLS > Hotkeys. Offered under the Definitive rules only
(`Order_Modes_Available`); elsewhere the button takes no room and the command plays `ScoldSound`. Design and decisions:
`_triage/plan-movement-modes.md` section 6. Code: `code/scoutorder.cpp` (the automation), `code/scoutpick.h` (the
rules, tested by `tests/scoutpick`).

### What it is

Interface automation on the ordering player's machine, like the auto-placed upgrades of the sidebar
(`Auto_Place_Upgrade`): `Scout_Order_AI` runs once a game frame in `Main_Loop` after `Drop_Bay_Request_Ready` and
before `Queue_AI`, and sends each scout ordinary `MEGAMISSION` / `MISSION_MOVE` events through `Queue_Mission`, one
leg at a time, exactly as a move click does. The simulation is unchanged: no new event, mission, saved field or CRC
input. Every choice reads the local player's own shroud and fog (`MapClass::Is_Shrouded`, `Is_Fogged`), the map's
movement zones through `FootClass::Move_Order` (the function a move click uses) and synced positions; it writes only
its own state in scoutorder.cpp and draws no game random numbers. Other machines see only the moves.

### Who scouts

`Scout_Can`: a foot object of the local player, not in limbo (so not inside a transport, a building or a carryall),
not a loaner, that the player can move (`Can_Player_Move`) and whose type has a speed above 0, ground units, infantry
and aircraft alike. Left out: harvesters and weed eaters (`IsToHarvest`, `IsToVeinHarvest`) and MCVs (a type that
`DeploysInto` a construction yard), which would wander off with the base. A loaded transport scouts and carries its
passengers along. A deployed Tick Tank or artillery piece is a building and cannot be selected for it; the mobile
form scouts. A scout that cannot move for the moment (an EMP) waits and keeps its order.

### Where it goes

The map is read as a grid of 8 x 8 cell patches. A patch is hidden while at least half of its playable cells
(16 sampled) are under the shroud. 64 patches are looked at each frame (a 512-cell map, 4,096 patches, is swept
every 64 frames, about four game seconds), the whole grid when the button is pressed, and each scout's own patch and
goal patch whenever the scout is looked at. Under fog of war each patch also keeps the last frame any of it was in
sight.

1. Hidden ground first: the hidden patch with the lowest cost, the distance in cells plus 12 for each step of
   crowding. Crowding is 4 on a patch another scout is heading for and falls by one per patch to 0 at four patches
   away. A patch another scout holds is taken only when no free hidden patch is left. The leg goes where a click on
   the patch's centre would send the unit; if that is more than two patches from the centre (an island, a plateau
   it cannot climb), the patch is given up for this scout and the next tried, three tries a search. A unit that may
   not be sent into the shroud (aircraft) goes to the last cell on the way it may be sent to.
2. Nothing hidden that it can reach, under fog of war: the known patch most worth seeing again, where each game second
   unseen is worth one cell of travel; patches seen in the last ten seconds and the scout's own patch are skipped.
3. Otherwise, a tour: the start positions (skirmish and multiplayer), the four far corners of the playable map, one
   patch in, and its middle, in order round the middle with the middle last. A scout joins at the nearest stop no
   other scout is heading for and then goes round, stepping over stops others are heading for.

A scout needs a new leg when it is within 3 cells of its leg's end or of its goal, when its hidden goal has been
uncovered, when it has stopped short (no `NavCom`), or when it has not come 2 cells closer to its goal for 150
frames (ten game seconds). Stopping short or stalling gives up that patch for this scout for 1,800 frames (two game
minutes). A scout never stands idle while any goal is left that it can be sent to; where it can be sent nowhere at
all it waits and is searched for again every 45 frames, not every frame. If the playable map changes size (a
campaign map that opens up), the grid is rebuilt and every scout picks a new goal.

### Ending

`Watch_Orders` reads the player's `OutList` every frame before `Queue_AI` sends it. A scout's own legs are known by
unit and destination. Any other order given to a scout since it began ends its scouting: a move, attack, guard, stop, hold ground,
scatter, deploy, enter, reverse, waypoint or queued order (`MEGAMISSION`, `MEGAMISSION_F`, `IDLE`, `SCATTER`,
`DEPLOY`, `ARCHIVE`, `REVERSE_MOVE`, `SELL`, `REPAIR`), and its own legs still waiting in `OutList` are taken back so
that none follows the player's order. Death, capture, entering a transport or anything else that takes it off the
map or out of the player's hands ends it too. Pressing Scout with every eligible selected unit already scouting
sends each a Stop (`IDLE`) and plays `StopSound`; with only some scouting it adds the rest. Everything ends when the
player is defeated, becomes an observer, the match is won or lost, in playback, and on scenario clear.

An order given before Scout was pressed does not end the scouting that followed it. A network game sends `OutList`
only every `FrameSendRate` frames (5 or 10), so such an order can still be waiting there; `Watch_Orders` passes over
events whose frame stamp is older than the scout's start, and in the start frame itself over the ones that were
already queued when Scout was pressed.

### Pacing

At most 4 goal searches a game frame, whatever the number of scouts; 8 scouts are looked at a frame in turn. Orders
come from an allowance of 15 that gains one each game frame, so a player sends at most 15 scout orders a game second
after a first burst of 15 (with 4 a frame at most). One scout gets a new leg at most every 45 frames (three game
seconds). With 100 scouts the worst case is 15 orders a game second for the whole army, each scout re-aimed at most
every 45 frames and on average no sooner than every 100 frames; a human's group move of 100 units sends 100 events at
once. Nothing is sent while the frame does not advance (paused), while scenario input is locked (cutscenes), or after
the conditions under Ending.

### Voices and display

The press plays one reply: the first newly scouting unit's `Response_Move`, after `UnitChatter::Note_Order`. The legs
bypass `Player_Assign_Mission` and `Active_Click_With`, so they have no reply, no order sound, no move flash and do not
pick up the queue-move key. The bar button is lit when every eligible selected unit scouts and shows the half foot
bar when some do (`Bar_Is_On`, `Bar_Is_Partial`); its tooltip shows "N OF M SCOUTING" and the command's description,
greyed with a reason when nothing selected can scout. A scout that cannot move for the moment (an EMP) still counts
as eligible and scouting, so the button stays lit and can stop it. The selection name adds "(scouting)" when every
selected object scouts. The glyph is a pair of binoculars (`GLYPH_SCOUT`; preview `_triage/evidence/movement-modes/glyphs-scout.png`).
Without the v2 HUD the message list says "Scouting.", "Scouting stopped." or "Nothing to scout."

### Campaign, saves, multiplayer

The campaign has it (it runs the Definitive rules), except on a map shown whole without fog: there the button is
greyed and the command refused, since the order could only tour; scouts already out when the last ground is
uncovered keep touring, and the button stays usable on them so that it can stop them. To know that, the grid is swept in the campaign
without fog even while nothing scouts (1,024 cell reads a frame). Which units scout is not saved: after a load a unit
finishes the leg it was on, which the simulation saved as an ordinary move, and stops. In multiplayer the other
machines never know a unit scouts.

### Cost

Largest map, 512 x 512 cells (4,096 patches), 50 scouts: the sweep reads 1,024 cells a frame (in-radar test, ground
height, shroud and fog flags), the looks about 8 x 32 more. Each of at most 4 searches a frame clears and stamps the
crowding grid (4,096 bytes plus 49 x 49 entries) and scans the 4,096 patches at most nine times (three tries of each
kind), and calls `Move_Order` (a `Nearby_Location` search) at most three times, plus up to 32 times for an aircraft
walking back out of the shroud. That bounds a frame at about 170,000 simple patch steps and a dozen
`Move_Order` calls; a usual frame is one search. Not measured: built, not run.

### Limits

- Built, not run. Nothing here was tried in a game.
- A goal a ground unit can come within two patches of but whose ground stays hidden from there is reached, then given
  up; it is not tried again for two game minutes.
- A Nod gap generator re-shrouds ground; scouts on fog or tour goals pick hidden ground again only at their next leg.
- Aircraft that must land or rearm between legs were not looked at; a TS aircraft on a move flies there and stops.
- The patch grid reads cells at the height of the ground; a raised cell drawn over another is judged by its own flags.

## Prone order (b60-prone-toggle)

A command bar button after Scout and the command `ProneOrder` on Alt+P (claimed with `Claim_Free_Key`; the keyboard
file wins), Control category. Offered under the Definitive rules only (`RuleGate::Prone_Order`, which is
`Rulesets::Is_Definitive()`); elsewhere the button takes no room, the command plays `ScoldSound` and the event is
refused. Code: `code/proneorder.cpp` (command, counts), `code/pronepick.h` (toggle rule and lamp, tested by
`tests/pronepick`), `InfantryClass::Can_Hold_Prone`, `Set_Hold_Prone` and the `IsHoldingProne` flag in infantry.cpp.

### Toggle

Pressing it looks at the selected infantry of the local player that can hold: if any of them is not holding, every
one of them holds; if all hold, all are released. One `PRONE_HOLD` event (event 44, `Data.Stance`: the soldier and an
on/off byte) goes out per soldier whose state changes. The button is lit when all eligible selected soldiers hold,
drawn with the half foot bar when some do, and greyed when nothing selected can hold. Its tooltip counts
"n OF m PRONE". There is no hover-label word: the soldier lying down is the marker.

### Who can hold

Infantry whose type crawls (`Crawls=yes` in the art file, the default), has lie-down, prone, crawl and get-up frames
(and prone firing frames if it is armed), and is not `Fraidycat` (civilians who panic), a cyborg, a dog type or a
jumpjet. In the stock game that leaves out CIV1 to CIV6 and the technician: a `Crawls=no` type runs half again
faster while down, which a hold would make permanent. Other selected objects are ignored. Computer players never
send the event, and a held soldier whose house stops being a player's (`Is_Human_Player`) is released.

### What holding does

- The soldier lies down through the normal `DO_LIE_DOWN` action at once, or on the first frame its current animation
  can be interrupted (checked each frame in `InfantryClass::AI` after `Fear_AI`), and not while falling.
- `Do_Action(DO_GET_UP)` is refused while the hold is on. That covers every engine path that stands a soldier up:
  fear wearing off (`Fear_AI`), the second move order to the same cell (`Assign_Destination`) and the rest.
- Everything else is the engine's existing prone behaviour, with no new numbers: it crawls when moving
  (`Current_Speed`: two thirds speed), fires with `DO_FIRE_PRONE` from `ProneLaunch`, and takes each warhead's
  `ProneDamage` share.
- It is harder to notice (see "Detection" below).
- Ordinary orders (move, attack, guard, scatter, stop) leave the hold on.
- `InfantryClass::Limbo` clears it, so entering a transport or a building ends it; the soldier gets up on its first
  frame back on the map.
- New infantry start without it.

Release clears the flag and, if the soldier is prone and its fear is below `FEAR_ANXIOUS`, stands it up as `Fear_AI`
would. A frightened soldier stays down until its fear passes, as without the order. `Fear_AI` stands only a soldier
that still has some fear, so `InfantryClass::AI` also stands any soldier that could hold, lies with no hold and has
no fear left. That covers a release that arrives while the lie-down animation cannot be interrupted and a soldier
coming out of a transport. It runs under `RuleGate::Prone_Order` only.

### Detection (b64)

`ProneHoldDetection=` in `[General]` (percent; code default 100% = no effect; `YRPARITY.INI` sets 60%) shortens the
distance at which automatic target scans notice a held soldier. The test is `Prone_Hold_Hides` in `techno.cpp`, called
from `TechnoClass::Evaluate_Object`, which every automatic scan passes through: guard and area-guard scans, base
defences, idle aircraft, computer units' ranged scans, for every owner, human or computer. The scan's own range is the
base (the range it was given, or for a weapon-range scan the chosen weapon's `Range`, or `ThreatRange` for an unarmed
scanner); the soldier is skipped beyond that times the percentage, never below 576 leptons (two and a quarter cells,
which reaches every infantry spot in a touching cell). The distance is measured on the ground plane, centre to centre,
so an aircraft's altitude and a cliff do not count; a scanning structure larger than one cell measures from its
middle. The rule is `PronePick::Detection_Range`, tested in `tests/pronepick`.

`TechnoClass::Evaluate_Cell` takes one candidate per cell. It passes over a soldier the rule hides, so a held soldier
does not shield the standing enemies that share its cell.

It does not apply when:

- the soldier fired within its last reload: its `Arm` rearm timer, started by every shot, is still running;
- the scanner is allied with it (medics still find it to heal);
- the scan is map-wide (range -1, the hunt and the computer's global target picks), which has no range to shorten;
- a target is given by hand, or the unit retaliates against what hit it (those do not go through the scan).

Cloak sensors, shroud and the soldier's visibility are unchanged. The key is re-read from the rules after a save
loads, like the other unit-behaviour keys, so it needs no save-format value. It reads only synced state (the hold flag,
the rearm timer, positions, rules).

### Determinism and saves

The flag is simulation state changed only by the event, on every machine at the same frame; the event checks the
ruleset, that the sender owns the soldier (as for `REVERSE_MOVE`, a campaign's second player-controlled house
included), and that the soldier is alive and on the map. It is saved from save format `SaveFormat_ProneStance`
(0x00021C; older saves load with no soldier holding). `InfantryClass::Compute_CRC` adds it only for a soldier that
holds, as `ReverseCell` is added, so a match that never uses the order has the checksum it had before. Under Classic
and CnCNet the flag is never set, so the added checks change nothing.

### Limits

- Built, not run.
- The lamp reads the synced flag, so in a network game it lights after the event's delay.
- A held soldier still uses the engine's prone animations as they are; types whose crawl frames are poor look it.

## Unit behaviour gated to the Definitive rules (b55-leaks-units)

These changes ran under every ruleset until b55. Each is now off in Classic and CnCNet, where the original code runs,
and on in Definitive (campaign and World Domination Tour included), where nothing changed. The keys are `[General]`
unless marked, set only in YRPARITY.INI, reset at every rules load (`RulesClass::Initialize`) and re-read after a
save loads (`Get_All`); none is saved except `ApproachGiveUpFrames`, whose saved value the re-read overrides.

| Switch (code default; Definitive) | Behaviour when on | Original (off) |
|---|---|---|
| `GuardLeash` (no; yes) | `FootClass::Do_MISSION_GUARD`: a guard takes a post, drops a chase past max(6, reach + 4) cells and walks back. King of the Hill turns it on in every ruleset (`GameModes::Is_Hill_Active`), because its hill holders use the post. | No post; Guard runs `Target_Something_Nearby` and returns `Arm` or `Normal_Delay + Random_Pick(0, 2)`. |
| `ApproachGiveUpFrames` (0; 180) | `FootClass::Approach_Target`: after that many frames with no reachable firing spot the unit drops the target, guards and ignores it for 900 frames (audit_gameplay_balance.md 3.3). With 0 neither the reachability test nor `Recently_Unreachable` runs. | Target kept; dropped only by the stock `Nearby_Location` path and the `TechnoClass::AI` zone check. |
| `ApproachReplanChase` (no; yes) | A unit on its way to an attack spot picks a new spot when its moving target has gone clamp(dist/4, 2, 6) cells, at most every 15 frames, and keeps the old spot when none is found. | The spot search runs only with no `NavCom` (or in the air). |
| `PlayerAttackKeepsTarget` (no; yes) | A human's attack order (current or queued) keeps its target out of range, out of zone, with no firing spot, or when a Drive unit is stuck. One test, `TechnoClass::Keeps_Player_Attack`, serves `Target_Something_Nearby`, the `TechnoClass::AI` zone check, `Approach_Target` and `DriveLocomotionClass::Start_Of_Move`. | The target is dropped at each of those places; Start_Of_Move also sets `IsScanLimited` and calls `Team->Scan_Limit()`. |
| `HealerEscort` (no; yes) | Healers escort an attacking group (above). | The healer guards where it stands. |
| `HoverMoveWhileTurning` (no; yes) | `HoverLocomotionClass::Process` starts within 135 degrees and travels at the next cell; `Motion_AI` scales the throttle by the turn left. | Starts only on a complete turn, travels along the body facing, throttle only within 45 degrees (`Is_Complete_Turn(newdir, DIR_STEP_8 << 8)`). |
| `JumpjetHoldsNearStructures` (no; yes) | An idle grounded jumpjet takes off within 5 cells of a hostile structure its owner knows of and stays up within 8 (`Hostile_Structure_Distance`, `Hold_Altitude`). A human owner knows a structure when the shroud over it is open; that shroud is the local player's, so in a network match every hostile structure counts instead (b55-leaks-review, a desync fix). | Grounded with no orders stays down; airborne with no target descends; ascent always steers to `HeadToCoord`. |
| `HealerGuardRange` (2; 6) | Cells a healer on Guard scans for patients (`TechnoClass::Greatest_Threat`). | 2 cells. |
| `PathBlockageEarlyStart` (no; yes) | `FootClass::Find_Path` starts the `BlockagePathDelay` countdown when the new path fails or its first step is blocked by traffic. | Only the locomotors start it, once blocked on the move. |
| `AircraftAirToAir` (no; yes) | `AircraftClass::Can_Engage_Air`: an aircraft with an AA primary (Orca Fighter, Harpy) keeps airborne targets, adds `THREAT_AIR` to its scans and engages aircraft in range when idle. | Every airborne target is dropped; no air scan. |
| `[CombatDamage] AirToAirDamage` (100; 50) | Percent of firepower an aircraft's shot does to an airborne target. | Full firepower. |
| `NightAccuracyPenalty` (0; 100) | Night scatter and instant-hit misses (`BulletClass::Night_Aim_Offset`), drawing one to three scenario random numbers a shot at night. | Aimed as by day; no draw. |
| `StreamNeedsClearGround` (no; yes) | A flame or chemical stream is out of range when the ground rises more than one full height level (`LEVEL_LEPTON_H`, 104 leptons) above the line from the muzzle (60 leptons over the attacker) to the target centre, sampled every half cell (`TechnoTypeClass::In_Range`). Until i19 the line started at ground level and the tolerance was a third of a level. | No ground-line test. |
| `SAMTracksWhileTurning` (no; yes) | A SAM site re-aims every pass and may fire while turning (`BuildingClass::Do_MISSION_ATTACK`). | It acts only when not rotating. |
| `AnticipateGates` (no; yes) | Friendly gates open ahead of planned paths (`BuildingClass::Anticipate_Gates`). | A gate opens when a unit reaches it. |
| `HarvesterAutoSeek` (no; yes), `HarvesterQueuePenalty` (0; 8), `HarvesterUnloadTime` (0; 90) | The Red Alert 2 harvester (owner document of the search: the b55-leaks-world note). | Original search, refinery choice and `HarvesterDumpRate` unloading. |
| `RuleGate::Stealth_By_Visual_Character()` (code/rulegate.h) | `TechnoClass::Evaluate_Object` treats an object as hidden by `Visual_Character(true, House)`, so a building fading in or out of stealth is skipped. | Only a fully cloaked object on a cell the house does not sense is skipped. |
| `RuleGate::Skirmish_Reveals_On_Move()` (code/rulegate.h) | `TechnoClass::Per_Cell_Process`: in a skirmish every moving enemy is revealed to the player. | In a skirmish only one on a cell the player sees. A network match keeps the unconditional reveal in every ruleset: the original test read the local player's view and could desync. |

Random numbers: with every switch off, Classic and CnCNet draw in the original order. The guard leash's early returns
drew `Random_Pick(0, 2)` where the original went through `Target_Something_Nearby`, and the night penalty drew per
shot; both are gone there. `FootClass` state the switches use (`GuardOrigin`, `GuardChased`, `ApproachTargetCell`,
`ApproachFrame`, `UnreachableTarget`, `EscortGroupFrame`, `EscortPost`, `HarvesterDockID`) stays and is unused.
A Classic save made before b55 may still hold an escort or a queued refinery id; it is ignored, and stays the same on
every peer. Built, not run.

## World and economy changes gated to the Definitive rules (b55-leaks-world)

These changes also ran under every ruleset until b55. They have no tuning value, so each follows the active ruleset
through a named predicate (`Rulesets::Is_Definitive()`); the computer-player ones use `AIFix` predicates in
`code/aifix.h`. In Classic and CnCNet the original code runs; in Definitive (campaign and World Domination Tour
included) nothing changed. No rules key, no saved field and no save-format value was added.

| Switch (file) | Definitive | Classic and CnCNet (original) |
|---|---|---|
| `HarvesterAutoSeek` off (foot.cpp `Search_For_Tiberium`, `Search_For_Tiberium_Weighted`) | The Red Alert 2 search: the reachable Tiberium nearest the harvester, refinery side breaking ties. | The original ring search: the richest cell of the nearest ring holding Tiberium. A computer harvester outside the campaign takes the weighted pick, one `Random_Pick` (through `DiscreteDistributionClass::Sample`) per search. The fork's field-edge pick, used only with the key off, is gone. |
| `Original_Tiberium_Passes()` (tiberium.cpp) | The campaign's stepped passes and the skirmish organic growth, unchanged. | `Spread_AI` and `Growth_AI` take a random share (one draw: spread 1..min(25, max(5, n x rate)), growth 1..min(50, ...)) and loop until that many spreads or growths; re-queued spread cells score 0; `Recalc_Spread` and `Recalc_Growth` score 0 and draw nothing (so scenario start draws nothing); `Queue_Growth` has no pending-cell test; the timers reset after every pass. The one addition: where the original wrote past the node array, the queue is rebuilt instead. |
| `RuleGate::Structure_Queue()` (rulegate.h; factory.cpp `Set`, house.cpp `Begin_Production`) | Up to five structures queue per factory. | A structure order while one is in production is refused ("Cannot queue buildings"); a new order abandons the current structure. `FactoryClass::Is_Building_Queue_Full` is true with one structure held, so the sidebar and the build cards refuse the click as the original does, instead of sending an order that would replace a suspended structure or one waiting to be placed (b55-leaks-review). |
| `RuleGate::Separate_Defense_Factory()` (house.cpp `Fetch_Factory`, `Set_Factory`, `Building_Place_RTTI`) | Defences build in their own factory beside other structures. | One factory for every structure; PLACE events carry `RTTI_BUILDING`. A defence factory left in a save made before b55 still finishes and places. |
| `Hospital_Heals_Map_Wide()` (building.cpp `Tech_Kind_Match`) | An owned hospital heals the owner's infantry map-wide. | No map-wide heal (the red-cross indicator follows). |
| `Tech_Defaults_Capturable()` (builtype.cpp `Read_INI`) | `Hospital=` and `Armory=` types are capturable without a `Capturable=` key. | Capturable only with `Capturable=yes`; the archived CAHOSP and CAARMR have none. |
| `RuleGate::Field_Uncloaks_Occupants()` (building.cpp `Cloak_Cell_Occupiers`, techno.cpp `TechnoClass::AI`) | A field uncloaks foreign occupants and a cloaked unit outside every own field uncloaks at once. | Every foot occupant is only asked to cloak; a cloaked unit outside a field calls `Try_To_Cloak`, so `CloakDelay` is not reset. |
| `Drop_Target_By_Visibility()` (aircraft.cpp `AircraftClass::AI`) | A target hidden from the house (`Visual_Character`) is dropped. | Only a `CLOAKED` target the house does not sense is dropped. |
| `Merged_Visceroid_Keeps_Attackers()` (unit.cpp `Per_Cell_Process`) | Attackers of an absorbed small visceroid turn on the merged adult. | They lose their target with it. |
| `Day_Night_Clock_Runs()` (ion.cpp `Weather_AI`, `Sim_Darkness`) | The 45-minute day-night director lights the map and darkness feeds night accuracy. | The director stops after the weather state and the ion-storm start: it does not pin `AmbientChangeTimer` or write ambient light or tint, so triggers and ion storms change ambient through the stock stepper. `Sim_Darkness` is 0. There is no night. |
| `Storms_Cut_Sight()` (ion.cpp `Sim_Sight_Range`) | Dust storms and blizzards cut sight (lobby "Active weather", on by default). | Weather is drawn but does not change sight. |
| `Shared_Side_Roster()` (scenario.cpp `Create_Units`) | One bag-drawn roster per side, the same for every player of that side. | Each house draws its own army: units with replacement up to two thirds of the value, then infantry, counting only what was placed (`Place_Drawn_Army`). Orbital Drop's bayless army keeps the roster in every ruleset. |
| `Change_House_Takes_Trigger_Object()` (taction.cpp) | Change House also hands over the object that sprang the trigger. | Only the tagged objects change hands. |
| `Spotlights_Hunt()` (blight.cpp) | Light towers circle, hunt the nearest enemy every 8 frames and follow it. | Light towers start sweeping; FOLLOW only when set (lerp 0.25, back to SWEEP); CIRCLE at SpotlightSpeed x 4 with no easing; the enemy-in-spotlight scan runs only while sweeping. |
| `Definitive_Map_Dressing()` (mapgen.cpp) | The newer town and rural types, no damage draw for them, clear and inviolate ground around placed buildings, the rural reachability test. | The original name lists and draws, so a seed generates the original map. The cached preview name gets a `c` suffix so the two rulesets do not share pictures. |
| `AIFix::Vision_Limits_Targets()` (aivision.cpp `Governs`) | The computer targets only what it has seen; idle hunters scout. | Every object is known; idle hunters `Random_Animate`. No `Pick_Scout_Cell` draws. |
| `AIFix::Seize_Opportunities()` (aiopportunity.cpp) | Cliff demolition, garrisons and tech capture. | None. |
| `AIFix::Defences_On_Wall_Nodes()` (house.cpp `AI_Building`, `AI_Build_Defense`) | Only wall-tower nodes use the outer cells. | Every defence node uses `Base.OuterCells` and passes its cell to the next node. |
| `AIFix::Upgrade_Skips_Leaving_Hosts()` (house.cpp `Where_To_Place_Upgrade`) | A plug-in skips a host in limbo or being sold. | Any matching host, for the computer's placement. |

Random numbers: with these off, Classic and CnCNet draw as the original. Tiberium spread and growth draw one number
per pass for the share and one per re-queued growth cell, and none at a rebuild; the weighted Tiberium pick draws one
per computer harvester search; starting armies draw one per placement attempt per house. The organic growth, the
computer's scouting picks and the roster bag draws are gone there. Built, not run.

## Harvester waiting line around structures (s22-harvester)

The user, after 0.2.26: harvesters held their positions in the field when structures boxed in a refinery. The queue
(Definitive, `HarvesterQueuePenalty` above 0) now plans on the ground round the refinery, around structures.

### Cause

- Every reachability test in the refinery choice and the waiting-cell choice was a movement-zone test
  (`Harvester_Dock_Usable`, `Harvester_Wait_Cell_Ok`). Zones ignore ordinary buildings: `CellClass::Recalc_Passability`
  blocks only an active firestorm wall and a closed laser fence. A refinery whose way in was built over still counted
  as usable, and a free cell walled off by buildings could be chosen to wait on.
- `Harvester_Wait_Cell` searched rings 1 to 4 round the footprint, stopped at the first ring holding any free cell and
  ranked by straight line to the approach cell, so a sealed cell beside the refinery beat open cells further out.
- When the route then failed, `FootClass::Basic_Path` put a human player's harvester on Guard (a computer's on Guard
  Area), where it stood loaded. One that had been granted the dock kept the refinery's radio contact, and
  `Harvester_Release_Stale_Dock` freed only a partner in the harvest mission, so the whole line waited.

### Survey (`code/harvwait.h`)

- `HarvWait` holds no game state. Its window is the footprint grown by 25 cells on each side (54 x 53 cells for the
  4x3 refinery; 9 cells, 22 x 21, before y22). A cell is open when it is on the map, in the harvester's movement
  zone, holds no allied wall the harvester may not cross (`Allied_Walls_Inviolate`) and no building that blocks it by the rules of
  `UnitClass::Can_Enter_Cell` (`Harvester_Building_Passable`: the +X column of a bibbed building, the pad of a
  mutually allied refinery or weeder of its kind, a gate it may pass, an open laser fence, a firestorm wall that is
  down, invisible buildings and limpets are open). Units are ignored.
- A breadth-first flood, 8-connected, from the pad (origin + (2,1)) gives every reached cell its step count from the
  pad. The harvester can drive onto the pad when its cell is reached or touches a reached cell, or when both it and the
  pad have a way to the window's edge (a harvester outside the window needs only the pad's way out).

### Choices

- Refinery (`Harvester_Best_Dock`): the score is unchanged (distance plus `HarvesterQueuePenalty` cells per harvester
  ahead, the allowances for the current and the leader refinery). The best six are surveyed in score order and the
  first the harvester can drive onto is taken. A refinery its route to failed in the last 900 frames counts as closed.
  A refinery the player picked (negative `HarvesterDockID`) that is closed gives way to the best open one.
- Waiting cell by a reachable refinery (`HarvWait::Pick`): cells 2 to 24 steps (`HarvWait::RADIUS`) from the pad,
  ordered by steps, then straight line to the approach cell (origin + (width, 1)), then Y, then X, so the line grows
  outward ring by ring. Excluded: the footprint; the pad lane (x 2 to width + 1, y 0 to 2 from the origin); when the approach cell is shut, the cells across both ends of the bib
  column (x width - 2 to width on rows -1 and height), the only ways left onto the pad; cells another unit of the
  house is heading for or a waiting harvester of the house stands on (also blocked in the flood); the pad lane of
  any other refinery or weeder of the house or an ally in the window, however many there are, so two refineries side
  by side keep each other's way in clear; and cells `Harvester_Wait_Cell_Ok` refuses (a building, another object, Tiberium, under a bridge, not
  enterable, or the cell this harvester's route to failed in the last 900 frames). A cell whose occupation would cut a reached cell or a
  waiting harvester off from the pad is passed over; after 48 such cells, or when none is left within 24 steps, the
  harvester stays where it is and asks again next pass. In open ground the first six cells are the old ones: (4,-1), (4,3), (3,-1),
  (3,3), (2,-1), (2,3).
- No refinery reachable (`HarvWait::Park`): the harvester parks on the free cell it can reach that is fewest rings
  from the best refinery (same tie-breaks), traced from its own cell when that is in the window, else from the
  window's edge. It stays in the harvest mission and docks by itself once a way opens.
- Queue: a harvester counts as waiting within 24 rings of the footprint (was 2, then 8), off building cells, Tiberium,
  bridges and the cells kept clear; one whose route to this refinery failed in the last 900 frames does not count. Order:
  fewer steps from the pad, then straight line to the approach cell, then lower ID. An idle waiting harvester moves
  up to a free cell nearer the pad.
- The same planner serves the full-storage wait (`Harvester_Wait_For_Storage`) and the player's order to a busy
  refinery.

### Queue length and nearby refineries (y22)

The user asked whether a refinery has a queue limit, hard or soft. It has none: nothing counts the harvesters at a
refinery against a cap. Until y22 the limit was space. `Pick` looked at most 8 steps from the pad, and with no fit cell
there the next harvester stayed where it was, usually in the field. Out there it did not count as waiting (more than 8
rings out, or on Tiberium), so the queue penalty did not see it and the next harvester could choose the same refinery.

The radius is now 24 steps and the window grew to match. Waiting harvesters block the flood and none may shut another
in, so a line spreads as a lattice and holds fewer harvesters than there are cells. In the contract test's model, open
ground round a 4x3 refinery held 28 waiting harvesters before y22 and holds 92 now; a yard boxed in by structures with
a two-cell way out held 12 and holds 67; a single-file way out held none (every cell in it would cut it) and holds 25.

Distribution. The refinery score is the straight-line distance from the harvester to the refinery's centre cell in
tenths of a cell, plus `HarvesterQueuePenalty` x 10 (80 in Definitive) for each harvester ahead: the one docked
(within 2 rings) and every one that has arrived and waits for it. The refinery already chosen gets 20 off and the
primary 10. A harvester takes A over B when 80 x (qA - qB) < (dB - dA) + (A's allowances - B's allowances). For two
refineries 6 cells apart, dB - dA is at most 60 and the allowances differ by at most 30, so a queue two longer (160)
always sends the harvester to the shorter one, and a queue one longer (80) does unless the harvester stands well
beyond A and A is both its current refinery and the primary. The penalty is linear, so this holds at any queue
length, as long as every waiting harvester is counted; the 24-step line makes sure of that. Harvesters still driving
to their cell are not counted, so a burst that returns together can first pick one refinery; each re-decides every
pass and the split settles as they arrive.

Worked example: refinery A at origin (0,0), the primary, and B at (0,6), both 4x3 with the dock facing +X. Their centre
cells (2,1) and (2,7) are 6 cells apart. The field lies 12 cells east of A at (14,1): dA = 120, dB = 144. Eight
harvesters come back one after another while the earlier ones still unload or wait. An arriving harvester has no
current refinery (`HarvesterDockID` is cleared when it starts unloading).

| Harvester | qA | qB | A | B | Goes to |
|---|---|---|---|---|---|
| H1 | 0 | 0 | 110 | 144 | A, docks |
| H2 | 1 | 0 | 190 | 144 | B, docks |
| H3 | 1 | 1 | 190 | 224 | A, waits at (4,-1) |
| H4 | 2 | 1 | 270 | 224 | B, waits at (4,5) |
| H5 | 2 | 2 | 270 | 304 | A, waits at (4,3) |
| H6 | 3 | 2 | 350 | 304 | B |
| H7 | 3 | 3 | 350 | 384 | A, waits at (3,-1) |
| H8 | 4 | 3 | 430 | 384 | B |

Four go to each refinery: one docked and three waiting. A waiting harvester stays put on later passes: H7 at (3,-1)
scores A = 24 + 3 x 80 - 20 - 10 = 234 against B = 84 + 4 x 80 = 404. Now box A in so that its yard holds only two
waiting cells. Before y22, H7 got `Full` and stood in the field uncounted, so H8 saw qA = 3, scored A 350 against
B 384 and went to A as well, into the field. Now H7 waits further out, within 24 steps and counted, and H8 goes to B.

Cost: a survey tests 2862 cells for the 4x3 refinery (462 before). In the test model one survey and one `Pick` take
about 0.1 ms (0.02 ms before); the game's cell test is dearer. The planner's arrays take about 60 KB of stack at the
deepest call (10 KB before). The survey runs about once a second for each harvester heading home, `Pick` as often
for each one waiting.

### Failed routes

- `FootClass::Basic_Path`, before its drop to Guard, calls `UnitClass::Harvester_No_Route`. A harvester in the
  harvest mission heading home, or in the enter mission with a refinery as radio partner, stays in (or goes back to)
  the harvest mission. It signs off from the refinery (`RADIO_OVER_OUT`), records the refinery, or the waiting cell,
  in `UnreachableTarget` and `UnreachableFrame` for `UNREACHABLE_FRAMES` (900), and writes one
  `[HARV] <type> <id> has no route to <refinery or "its waiting cell"> at x,y` line to the debug log. It then holds
  still for three seconds (`Harvester_Route_Resting`) before the next pass sends it to the next cell or refinery, so a
  way that stays shut costs one path search per pause. Computer harvesters behave the same.
- `Harvester_Release_Stale_Dock` also frees a refinery held by a harvester that is in none of the harvest, enter or
  unload missions (current or queued) and not on the refinery.

### Determinism and saves

The survey and choices read only synced state (cells, zones, overlays, buildings, units' missions and `NavCom`,
`Frame`), use integers only, iterate in a fixed order and break every tie by cell position. No new field:
`UnreachableTarget` and `UnreachableFrame` are `FootClass` fields saved since 0x000210 and cleared when their building
is deleted. No event and no save-format value. Classic and CnCNet (`HarvesterQueuePenalty` 0) keep the original
nearest-free-refinery search and the original drop to Guard.

### Tests

`tests/harvwait` (`HarvWaitTest`, 23 checks): the open-ground order; a sealed free cell beside the refinery is never
chosen; a built-over entry gives no route and a park outside; a one-cell corridor is never waited in; a corridor-only
approach gives `Full`; a harvester in a walled pocket parks where it stands; regions joined outside the window count as
joined; the ring follows the ground round a structure; a refused cell gives way to the next; a waiting harvester is
never shut in; a window clipped by the map edge; with every cell to step 8, 16 or 23 taken, the next cell is on the
next ring, nearest the approach cell; with every cell to step 24 taken, `Full`, though free cells lie past step 24 in the
window; in a boxed-in yard twenty harvesters
all get a reachable cell, the line runs past step 8, none is shut in and the way in stays open; an oversized footprint.

### Limits

- Buildings more than 25 cells from the footprint are outside the window. A route blocked out there still fails in
  the pathfinder, which now sends the harvester on to the next cell or refinery instead of Guard. A refinery sealed
  that way is tried again and again: one memory slot holds either the refinery or the last waiting cell, so the
  harvester keeps alternating, at one failed path search per three-second pause.
- Height steps between cells of one movement zone are not checked; zones already separate cliffs and water.
- A footprint larger than 8 cells a side is not planned: such a dock is judged by zone alone and gets no waiting cell.
- The waiting radius (24 steps) is a constant, not a rules key.
- Building placement is unchanged: a player can still box a refinery in. Nothing tells the player.
- Weed eaters share the code; the weeder's footprint was not checked against its art.

## Computer player levels in the Definitive rules (b35-ai-data)

Data only, Definitive only. The analysis and the reasons are in `ai_review.md` (section 5 A); the per-key table is in
`_triage/done/b35-ai-data.md`. The `[General]` lists run Hard, Medium, Easy, which is handicap 0, 1, 2.

| Key (file) | Original | Definitive now |
|---|---|---|
| `[General] MultiplayerAICM` (`YRPARITY.INI`) | 250,200,100 | 150,50,0 |
| `[General] AIHateDelays` | 5400,4500,4050 | 4050,4500,5400 |
| `[General] MinimumAIDefensiveTeams` | 4,3,2 | 2,2,3 |
| `[AI] Paranoid` | yes | no |
| Easy attack teams (`AI.INI`, `AIFS.INI`, loose copies) | 1 unit, `Suicide=yes` | 2 units, `Suicide=no` (APC teams keep 6; the Mammoth Mk II and mutant hijacker teams keep 1, since both have `BuildLimit=1`) |
| Four harvester-attack triggers | test for `HORV` (never owned) | test for `HARV` |
| Six `replace MCV` triggers | owns `GACNST` != 1 | owns `GACNST` < 1 |

Classic and CnCNet read the archived `RULES.INI`, `AI.INI` and `AIFS.INI` and keep the original values. The money
and enemy-pick keys apply to skirmish, multiplayer and the Tour only; the defence minimum, the AI files and
`Paranoid` also reach campaign maps that switch AI triggers on. On a campaign map where a computer house can hold
only 2 defence teams, the new minimums move its AI-trigger attacks from Easy to Medium and Hard: Secure Crash Site,
Capture Umagon, Blackout and NOD 07: Determined Retribution. Sheep's Clothing (3 defence teams) now also attacks on
Hard.

Removed from `YRPARITY.INI` because nothing reads them: `[GlobalControls] AllowParallelAIQueues` (no code reads the
key, so the "duplication fix" it describes never existed) and `[ScriptTypes] 900/901` with their two scripts (the
game reads script types only from the AI files and maps, and actions 54, 64 and 65 do not exist; the last action is
52).

Keys the rules parse but no game logic reads, at any level and in every ruleset: `[General] FineDiffControl`; `[AI]
AttackInterval`, `PowerSurplus`, `PowerEmergency`, `InfantryReserve`, `InfantryBaseMult`, `BaseSizeAdd` and every
`...Ratio`/`...Limit` pair; in `[Easy]`/`[Normal]`/`[Difficult]` `BuildSlowdown`, `BuildDelay` (copied to the house,
never read) and `Airspeed` (copied to the house, never read); `[AI] AttackDelay` sets a house timer that only a
debug display reads. The review also lists `[IQ] Aircraft`, not re-checked here. Setting any of these changes
nothing. Exception since b54-ai-economy: under the Definitive rules `[AI] PowerSurplus` is read (below).

### Computer economy and team fixes (b54-ai-economy)

Code, switched by the predicates in `code/aifix.h` (on under the Definitive rules, which the campaign always uses);
Classic and CnCNet run the original code. Built, not run; nothing measured.

- Power headroom (`Power_Headroom`): `Expert_AI` copies `[AI] PowerSurplus` (stock 50) into the house each pass, so
  the computer orders a power plant before a new structure would bring drain within 50 of output. Skirmish and
  multiplayer only: campaign base AI skips the power check anyway.
- Tiberium-short recheck (`Tiberium_Short_Recheck`): the flag one harvester sets when it finds no reachable Tiberium
  (`unit.cpp`) used to stop replacement harvesters and idle harvesters for the rest of the match. `HouseClass::AI`
  now clears it once every 1,800 frames per house, at frame `(Frame + HeapID * 37) % 1800 == 0`. Applies in the
  campaign too (economy only, no scripted team or trigger reads it).
- Placement fallback (`Placement_Fallback`): when `Where_To_Place_Building` finds no room it returns `Cell(0,0)`,
  which `Coord()` turns into a real coordinate, so the failure was never seen and the same structure was built and
  refunded forever. `BuildingClass::Exit_Object` now treats that result as failure, tries every cell within 12 cells
  of the base centre (ring by ring, nearest first, without base spacing), and if none is legal refunds the structure
  and takes its plan node out of the way so the plan moves on: a factory or refinery node goes to the back of the plan
  to be tried again, any other node is dropped (b54-ai-code-review). Maps with their own base plan (campaign,
  `IsMPAIBaseNodes`) run the original search and the original failure unchanged.
- Early refineries (`Early_Refineries`): the extra refineries of the base plan go into the four slots after the first
  refinery instead of anywhere after it. Same number of random draws.
- Team cap release (`Team_Cap_Release`): at `TotalAITeamCap` with fewer than half pool teams, nothing freed a slot, so
  attack teams that never filled stopped all team creation. `Suggested_New_Team` now dissolves the oldest attack team
  of the house that has never launched or been full and is older than `DissolveUnfilledTeamDelay` (9000) frames. Not
  in the campaign.
- Unfillable teams launch (`Launch_Unfillable_Teams`): a forming AI-trigger team older than
  `DissolveUnfilledTeamDelay` whose missing member is a type the house can no longer build (no factory for it, or its
  `BuildLimit` reached) launches with the members it has (`TeamClass::AI`). Reinforceable teams and the campaign are
  left out.
- Teams from owned units (`Team_From_Owned_Units`): `Can_Create_Team` let a skirmish computer without the factory for a
  member type field no team with that type even when it owned such units; it now accepts owned recruitable units, as
  campaign houses always could.
- Megawealth prerequisites (`Barred_Prerequisites_Met`, every ruleset): a prerequisite the game mode bars (the
  refinery under `Economy=Derricks`) counts as met, in the computer's base plan (`AI_Has_Prerequisites`) and in
  `Can_Build` for players. Without it no house could build a War Factory or Radar, or anything behind them, in
  Megawealth. Outside a mode that bars structures nothing changes.
- Campaign crush (`Crush_Hard_Computer_Only`): `UnitClass::Should_Crush_It` applied its "Hard difficulty: no
  auto-crush" test to the human's house too, which on a Hard campaign carries `DIFF_HARD`. The test now applies to
  computer houses only.

## Limpet proximity mine (b31-limpet-proximity)

User request: limpet drone mines should explode when enemy units come in range, with a small EM burst.

### Original game

The first commit (dbfbfbfa) has no mine logic. The deployed `DLIMPET` (`IsLimpetMine=yes`, `Primary=LIMP`: Damage 1,
Range 2 cells, warhead `LIMPY` with `LimpetFactor=35`) fires at an enemy in range like any defence. `TechnoClass::Fire`
then latches the drone on instead of shooting: the target gets its owner's bit in `LimpetType`, runs at 65 % speed,
shares its sight with the drone's owner, springs `TEVENT_LIMPED`, and the mine is deleted. Any healing (negative
damage) removes it. A player cannot force-fire the mine (`What_Action`), and an EM pulse destroys it.

The first modernization commit replaced this on every ruleset with a contact mine (`Limpet_Mine_Contact_AI`, run in
`BuildingClass::AI`): no latch, detonation under a non-allied vehicle in the mine's own cell. It also made computer
limpet drones lay mines on their base approach (`UnitClass::Do_MISSION_HUNT`). Both were ruleset leaks.

### Now

`[DLIMPET] ProximityMine=yes` (BuildingType keys, read in `BuildingTypeClass::Read_Proximity_Mine`) switches the mine
behaviour on. Only YRPARITY.INI sets it; without it the Classic and CnCNet rulesets, and any mod, have the original
latch-on drone exactly (`BuildingClass::Can_Fire`, `TechnoClass::Fire` and the computer's hunt are as in dbfbfbfa).

The campaign keeps the latch-on drone as well, although it plays on the Definitive rules: `Read_Proximity_Mine` forces
`ProximityMine` off when `Session.Type == GAME_NORMAL` (review, 2026-11-16). Stock missions are scripted against the
latch. Firestorm Nod mission 3, "Tratos' Final Act" (maps03.mix), gives the player six drones and has the trigger
"Truck is bugged" on event 55 (`TEVENT_LIMPED`), which the triggers "Truck has a bug", "Bugged truck is in" and
"Truck Destroyed" build on; Nod mission 7, "Determined Retribution", pre-places ten `DLIMPET` for a CABAL house. A
proximity mine never springs that event, so the truck could not be bugged (true of the contact mine since 346016a1
too). A campaign map cannot turn the key on either. World Domination
Tour battles are skirmish games and use the mine.

| Key (BuildingType) | Code default | YRPARITY.INI | Meaning |
|---|---|---|---|
| `ProximityMine` | `no` | `yes` | Never latch; detonate on a hostile unit in range. |
| `ProximityMineRange` | 1.5 | 1.5 | Trigger range in cells (stored in leptons, 384), horizontal distance from the mine's centre to the unit's centre. |
| `ProximityMineEMPRadius` | 2 | 2 | EM pulse radius in cells after the blast; 0 = no pulse. Whole cells: `EMPulseClass` keeps an integer radius. |
| `ProximityMineEMPDuration` | 90 | 90 | Pulse length in frames (6 s at normal speed; the EM Pulse cannon uses 1200); 0 = no pulse. |

What sets it off: a vehicle or soldier (`RTTI_UNIT`, `RTTI_INFANTRY`) of any house the owner is not allied with,
standing on the ground in the cells around the mine. Not aircraft, not jump-jet infantry in the air (`In_Air`), not
units underground (`LAYER_UNDERGROUND`), in a map tunnel (`CurrentTube`) or in limbo (transported), not units on a
bridge, never allies. Cloaked units do set it off. Neutral units count as hostile, as before (a real session log,
12-11-2026 01:40, shows a mine going off under a small visceroid). During a game mode's truce
(`GameModes::Truce_Between`) another player's units do not set it off: the blast could not hurt them (`Take_Damage`
zeroes it) and the pulse, which has no source, would stun them through the ceasefire (review, 2026-11-16). Neutral
units still set it off during a truce.

The blast is the present mine's: the `Primary` weapon's damage and warhead, or 300 damage with `C4Warhead` while the
weapon is the stock latch weapon (stock `LIMP`), then the combat animation; the mine is then destroyed through the
normal path. Then an EM pulse (`new EMPulseClass(cell, radius, duration, NULL)`, the EM Pulse cannon's own path) hits
everything in its radius by the existing rules: vehicles and cyborgs stunned, structures powered down, landed
aircraft crashed, other limpet mines destroyed. The owner's own units and structures are affected too. The pulse has
no source, so it credits nobody and does not count toward the EMP achievement.

Visuals: the existing EMP burst (gpu_combat_effects.md section 17) scales with the pulse radius, so the mine gets a
2-cell ring. The centre glow is now capped at the pulse radius and the flash light reach at radius + 2 cells (7 for the
cannons, unchanged), dimmed in proportion, so a small pulse does not light 7 cells (`Draw_Emp_Pulses`,
`Emp_Lights` in shaderfx.cpp; presentation only).

Computer players: under the key their limpet drones lay mines a third of the way from their base toward their enemy
(the earlier modernization logic, now gated). The pulse also stuns the AI's own units that pass a mine at the wrong
moment; accepted. Without the key the original hunt applies (deploy wherever it stands once it has a target). The
mine-laying hunt keeps its step in `Status` (0 to 3) and the original deploy hunt knows only 0 and 1, so a drone that
changes from one to the other part-way (a save from the 0x000215 build loaded under Classic, or a computer house a
player takes over) would have stopped for good at step 2 or 3; the original switch now has a `default` that restarts
it. The original game never reaches that `default`.

Achievement: `LIMPET_ATTACH` (ACH_FEAT_LIMPET_TAG) still fires from the latch poll in `Live_Look` under the original
rules. Under the Definitive rules `Achievements_Note_Limpet` fires it when the player's mine is set off by an enemy
unit whose type is in `TargetType` (HARV, HORV, WEED): the unit that set it off, which is the nearest one.

### Determinism and saves

`Proximity_Mines_AI` (building.cpp) runs once per logic frame from `LogicClass::AI`, after `EMPulseClass::Update_All`
and before object AI. It first decides for every mine whether a qualifying unit is in range (cells scanned in fixed
order, nearest unit with the lowest ID on a tie), then detonates all those mines in mine ID order, then creates their
pulses in the same order. A mine chosen in the first step goes off even if an earlier blast that frame already
destroyed it (then crediting nobody). A mine not chosen does not go off when a neighbour's blast or pulse destroys it;
it only goes off on a later frame if a hostile unit is in its own range. The trigger draws no random numbers and
reads no local-player state; the blast, the destruction and the pulse draw from the synced generator in that fixed
order, as any explosion does. Objects destroyed during the pass stay allocated until `Process_Deferred_Deletion` in
the main loop, so the mine and victim pointers held across the three steps stay readable. The
four keys are type data: in `Compute_CRC`, and saved from save format 0x000217 (`SaveFormat_ProximityMine`); an
older save reads them from the ruleset it was played on and the mode overlay.

### Limits

Built, not run. The pulse radius is whole cells. A mine under a bridge ignores traffic on the bridge. The trigger range
equals the blast reach of `Explosion_Damage` (1.5 cells), so a unit that sets the mine off at the edge of its range
takes the warhead's reduced edge damage; the pulse still covers it. Only the unit that set the mine off is checked
for the achievement.

The blast is weak at trigger distance, weaker than the contact mine's, which was weak already. `Modify_Damage`
divides the damage by distance / (`Spread` x 3), capped at 16, and `C4Warhead` is `HE` (`Spread=4`). The contact mine
caught a vehicle about half a cell away (a tenth: 30 before armour); a unit that sets the proximity mine off at 1.5
cells is past the 192-lepton cap and takes a sixteenth: about 19 against no armour, 13 against light and 6 against
heavy (`Verses` 100 %, 70 %, 35 %). The pulse is what stops a vehicle. A stronger blast is a rules change: give `DLIMPET` a
`Primary` weapon with real damage and a wide `Spread` in YRPARITY.INI (the code uses it as soon as its warhead has no
`LimpetFactor` and its damage is above 1).

Balance, not changed: a soldier sets the mine off and the pulse does not affect ordinary infantry, so one cheap
soldier clears a mine; a drone deployed beside enemy vehicles goes off on the next frame, which makes it a short EM
bomb; a pulse destroys every other limpet mine within its 2 cells, so mines closer than that go together; neutral
creatures (visceroids, Tiberium fiends, civilians) set mines off. The trigger measures horizontal distance only, so a
unit one cliff level below can set off a mine whose blast then misses it by height.

## Commandeering civilian vehicles (b78-commandeer)

Definitive rules only. Two type keys, both code default `no`, set only in `YRPARITY.INI`: `Commandeer=` on an infantry
type (`InfantryTypeClass::IsCommandeer`) and `Commandeerable=` on a vehicle type (`UnitTypeClass::IsCommandeerable`).
Under Classic and CnCNet neither key is set, so no code path changes.

### Who and what

- Soldiers: `E1` (Light Infantry, both sides) and `ENGINEER`. Heavier infantry, cyborgs, jumpjet infantry and the
  Mutant Hijacker (`VehicleThief=yes`, which already steals vehicles) are not marked.
- Vehicles marked: `CAR` (Automobile), `PICK` (Pickup Truck), `BUS` (School Bus), `WINI` (Recreational Vehicle),
  `TRUCKA` and `TRUCKB` (Truck, Truck loaded). All are unarmed in rules.ini.
- Not marked: `BGGY` (armed buggy), `FLMTNK` and `DEFENDER` (armed civilian-owned Firestorm units), `JFISH`,
  `VISC_SML`, `VISC_LRG` (creatures, not vehicles), `LOCOMOTIVE`, `TRAINCAR`, `CARGOCAR` (trains),
  every side combat or support vehicle, and `JEEP` (listed in `[VehicleTypes]` but with no
  section). A mission map that gives a marked type a weapon (the Forgotten's armed mission variants) is refused by
  the code, whatever the key says.

### Refusals

`UnitClass::Can_Be_Commandeered_By` decides, through `CommandeerPick::Check` (`code/commandeerpick.h`, tested by
`tests/commandeerpick`). It refuses when the soldier is not a marked type, is not on the map, or belongs to a house
that is not human (computer players never commandeer); when the vehicle is not a marked type, is a train or linked to
a follower, is off the map or tethered, or has any weapon (type slots 0 to 2 or the vehicle's own); when it already
has a driver or anyone in its cargo hold; when its owner is not a passive house (`MultiplayPassive=`: Neutral and
Special in rules.ini; a mission's own civilian houses such as `Neutral2` or `Civs1` are not passive); when it is in a
scripted team; when a trigger is attached.

Two more refusals keep mission scripts and deploying types safe:

- A vehicle that a team type of its own house lists and may still recruit (the vehicle's recruit flag for that kind
  of team is set) is refused, in a team or not. Missions park a Neutral truck and recruit it later with a
  create-team action (Operation Reboot, Seeds of Destruction, Harvester Hunting, The Cyborgs are Coming); taking the
  truck first would leave the script without it. The skirmish team types belong to GDI and Nod and the stock
  multiplayer maps script only trains, so nothing is refused there.
- A type that uses the deploy order itself (`DeploysInto=`, a harvester, a levelling vehicle, the mobile EM pulse)
  is refused even when marked, because deploy on a commandeered vehicle always means "get out".

Checked against every campaign and multiplayer map in the MIX files: only Sheep's Clothing arms marked types (`CAR`
RaiderCannon, `PICK` AssaultCannon, `BUS` 120mm, `WINI` HoverMissile), and the weapon test refuses all four there.

### Getting in

The enter cursor shows over a vehicle the selected soldier may take (`InfantryClass::What_Action`; force-fire keeps
the attack cursor). The click sends the ordinary `MISSION_ENTER` mega-mission event. No radio contact is used, as for
a garrison: `InfantryClass::Assign_Destination` skips the transport handshake, `FootClass::Do_MISSION_ENTER` keeps the
soldier walking onto the vehicle, and `InfantryClass::Per_Cell_Process` climbs in when the soldier reaches the
vehicle's cell. When the vehicle can no longer be taken, a human player's soldier stands guard, unless the vehicle
has a seat for it (a friendly type with `Passengers=`): then the ordinary transport logic takes over, exactly as
before this feature. Computer-controlled soldiers never enter this branch, so scripted loading (an Engineer into a
pickup, Light Infantry into a truck) runs as in the original.

`UnitClass::Commandeer` records the owner's house in `UnitClass::CommandeeredFrom`, moves the vehicle to the
soldier's house with `UnitClass::Lend_To` and puts the soldier in the cargo hold. `Lend_To` is a loan, not a
capture: it moves the house counts, threat and radar entries as `Captured` does and stops the vehicle, but records
no kill, loss or score and springs no trigger. The vehicle's two team-recruit flags are cleared, so no team type of
the driver's house can recruit it. The vehicle gains no weapon or ability. A type without passengers (the trucks)
carries only the driver; a type with `Passengers=` (car 4, pickup 2, bus 20, recreational vehicle 5) takes the driver
in one seat and the owner's other infantry in the rest, as any friendly transport does.

### Getting out

The deploy click or the `DeployObject` command (the existing `DEPLOY` event) runs the transport unload in
`UnitClass::Do_MISSION_UNLOAD`: everyone aboard gets out into the cells beside the vehicle. The moment the last
occupant is out, `UnitClass::Release_Commandeer` hands the vehicle back to the house it was taken from (`Lend_To`
again), deselects it and stops it, so an order given right after cannot keep it. `TechnoClass::Can_Deploy_Now` and
`UnitClass::What_Action` treat a commandeered vehicle as a transport, so the same bridge and tunnel limits apply.

### Losing the vehicle

- Destroyed: the cargo hold is emptied as for any transport (`UnitClass::Take_Damage`). An infantry occupant may
  scramble out alive when the vehicle is not blown up outright and the cell lets it stand; otherwise it dies. A
  `Crewed=yes` truck sends out no extra crew member while commandeered: the driver is its crew.
- Owner defeated: the house's units are destroyed with forced damage, so the occupants die with the vehicle.
- Stolen by a Mutant Hijacker or captured by other means (`UnitClass::Captured`): the occupants stay aboard as a
  transport's do, and `CommandeeredFrom` becomes the captor. The captor's deploy puts them out and the vehicle stays
  with the captor, like any stolen vehicle.
- Sold: it cannot be. `FootClass::Can_Demolish` and `FootClass::Sell_Back` refuse a commandeered vehicle, and a
  repair bay sold with one on it is sold itself.
- Carried by a carryall or lost with one: nothing special, the driver is cargo of the vehicle.

### Determinism and saves

Every step goes through the enter and deploy events and reads synced state only (types, houses, teams, team types,
tags, cargo). The recruit flags cleared when a vehicle is taken are existing saved state. `CommandeeredFrom` is saved
from save format `SaveFormat_Commandeer` (0x000224), with both type keys; an older save loads with none of them, so
the feature is off in that game. `UnitClass::Compute_CRC` adds `CommandeeredFrom` only for a commandeered vehicle,
and the type CRCs add the keys only when set, so matches without the feature keep their checksums.

### Limits

- Built, not run.
- No new sound: transports in Tiberian Sun have no enter or exit sound, so none plays.
- The hover label and selection name stay the vehicle's type name.
- A soldier ordered onto a vehicle that drives away follows it only while the vehicle can still be taken; civilian
  vehicles are mostly parked.
- While commandeered the vehicle counts as a unit of the driver's house (unit totals, the defeat test, the house
  "all units destroyed" trigger events), and no longer as one of the house it came from. A mission that waits for a
  passive house to lose its last unit could see that event when its last vehicle is taken.
- A returned vehicle stands in guard, whatever mission the map gave it, and stays unrecruitable by scripts.
- In a game loaded from a save older than 0x000224 the types carry no keys, so nobody can commandeer there.

## Bug pass 2026-11-19, unit behaviour (i19-game)

All of it runs in the Definitive rules only, through the named predicates in `code/rulegate.h`; Classic and CnCNet
run the original code. No new saved state, no save-format change. Built, not run.

| Predicate | Behaviour when on | Original |
|---|---|---|
| `Deploy_Survives_Halt` | A human player's deploy order given to a moving Artillery, Tick Tank or other armed Drive vehicle with `DeploysInto=` is kept: the vehicle halts at the next cell centre and deploys. `UnitClass::Enter_Idle_Mode` leaves the deploy alone while it is queued, has just started (unload status 0 or 1) or is turning to deploy; a deploy that was tried and refused ends in Guard as before. Computer houses keep the original. | At the end of every track the Drive locomotor calls `FootClass::Is_Docked_For_Repair`, which calls `Enter_Idle_Mode` when the unit has no destination and no target. The deploy had just become the current mission (`UnitClass::Per_Cell_Process` starts a queued order at the cell centre), and the armed branch of `Enter_Idle_Mode` queued Guard over it, which started in the same frame. The unarmed branch (MCV) already left a current deploy alone, and a Mech (Juggernaut) has no such call. |
| `Train_Cars_Follow_Route` | `FootClass::Train_Route_Cars`: each car of a train is sent to the cell as many places back along the locomotive's whole new route (train cells, head-to cell, kept path, new path) as it stands behind the locomotive. A partial detach (cloaking, capture of something else) keeps the coupling (`UnitClass::Detach`); a captured car is uncoupled from the one ahead in `UnitClass::Captured`. The locomotive does not crush its own cars when it runs into their cells (`DriveLocomotionClass::While_Moving`). | Every car was sent backwards from the destination along the reverse of the route's last step only, so on a route that curves near its end the cars got cells off the rails and stopped; a car hidden by a stealth field was uncoupled; a locomotive that came upon its own stopped cars (on a loop of track, for one) destroyed them. A train never reverses: the path search bars the cells behind it (`astar.cpp`). |
| `Harvester_Waits_For_Storage` | Switched off in 0.2.38 (the predicate returns false): a full house now gets the original behaviour, the harvester unloads in full, the excess is lost and it returns to harvesting. Until then: a human player's Tiberium harvester (campaign included; a computer's never) stops unloading when its house has `Tiberium >= Capacity`, leaves the dock with the rest of its load and, when it next heads home, takes a place in the waiting line by its nearest refinery it can reach (`Harvester_Best_Dock`, `Harvester_Place`; see "Harvester waiting line around structures") and stays there; it docks again once there is room. Weed eaters are not affected. | The load is unloaded and whatever does not fit is lost. |
| `Idle_Aircraft_Seeks_Pad` | A human player's own aircraft (not a loaner) standing on the ground in Guard with less than full ammunition, no team, no destination, no target and no pad, within 10 cells of a structure of its own or an allied house, flies to its own free pad (`Dock=`) as soon as `Find_Docking_Bay` finds one (`AircraftClass::Do_MISSION_GUARD`). The pad is taken in the same call, so two aircraft never leave for one pad. | It waits for an order; only the computer's aircraft rearm by themselves, and only when empty. |
| `Mutant_Soldier_Variants` | The Mutant (MUTANT), Mutant Soldier (MWMN) and Mutant Sergeant (MUTANT3) are one unit. YRPARITY.INI names all three "Mutant Soldier" and sets `TechLevel=-1` on MWMN and MUTANT3, so only MUTANT is on the build list. A MUTANT that leaves a factory (`HouseClass::Place_Object`, `BuildingClass::Factory_AI`) or joins the Forgotten starting squad becomes one of the three with equal odds, drawn with `Random_Pick` (`InfantryClass::Take_Soldier_Variant`), and keeps that type's sprite and voice. | Three build entries with three names. |

The Mutant variants elsewhere: map-placed mutants keep the type the map gives them; the Horde bands already list the
three types with their own shares, so every Horde mutant is already a random pick from the synchronised stream; crates
give no mutants (`CrateGoodie=` is not set on them); no computer team uses them. The dropship loadout screen offers
MUTANT only and lands it as MUTANT. The Mutant Soldier's (MWMN) voice is item A5 of the audio lane. In an online
match's statistics a trained soldier counts once, under the type it became.

The `std::max(0, path->Length - 2)` in `FootClass::Basic_Path` applies in every ruleset: with a one-step path the
original read `workpath[-1]`, an uninitialised stack value, which could differ between peers.

## Fire on the move (g11-fire-on-move)

User, 2026-11-19: "Fire on the move logic really needs to work in this game, at least for vehicles." The key
`VehicleFireOnMove` already scanned for targets on a player's move order, but most stock vehicles never fired: their
guns are fixed to the hull and the scan picked targets off the nose, the Tick Tank was filtered out, the Hover MLRS cut
its path at every cell, and attack-move stopped to fight. Diagnosis: `_triage/g11-fire-on-move-diagnosis.md`. All of
it is under `VehicleFireOnMove` (Definitive rules only); Classic and CnCNet run the original code.

### Who fires from the route

`FootClass::Fires_On_Route()` is true for a vehicle when the key is on, its house is human, no attack order waits in
its mission queue, its mission is a move (`MISSION_MOVE`, `MISSION_QMOVE`) or an attack-move still driving its route
(`MISSION_PATROL` with status 0, `PATROL_FIND_TARGET`), and `UnitClass::Can_Acquire_While_Moving()` admits it. That
filter excludes unarmed units, healers, harvesters, `NoMovingFire`, `DeployToFire`, visceroids and jellyfish, flame and
spark stream weapons, cloaking units, tethered units and team members. The Tick Tank is admitted now: a player's Tick
Tank never deploys by itself (`UnitClass::Deploy_To_Fire`), so it drives and fires like the other tanks until the
player deploys it. Artillery and the Juggernaut stay out through `NoMovingFire`.

### What it does

- Move order: `UnitClass::Do_MISSION_MOVE` scans for a target within weapon range while the vehicle has a `NavCom` or
  moves. A target still in range is kept. While it scans, the mission runs at least every 5 frames
  (`FootClass::ROUTE_FIRE_SCAN_DELAY`, was about 14 to 16), so a target is picked within about a third of a second.
- Attack-move: `FootClass::Do_MISSION_PATROL`, `PATROL_FIND_TARGET`, runs the same in-range scan every 5 frames while
  the vehicle drives and skips the area scan that would clear its route. On arrival (no `NavCom`, not moving) the
  original area scan runs: the vehicle engages threats near its destination and then stands guard
  (`PatrolGuardsOnArrival`). A target that leaves range is dropped (`UnitClass::Firing_AI`, `FIRE_RANGE`), never
  chased, so the route is never replaced by an approach.
- Turreted vehicles turn the turret to the target (`UnitClass::Rotation_AI`) and fire when it bears; the hull stays on
  the path and the speed is untouched (no locomotor stops for a shot).
- Hull-fixed guns (`!IsTurretEquipped || IsLockTurret`: Wolverine, Mammoth Mk.II, Attack Buggy, Attack Cycle, Cyborg
  Reaper, Tick Tank) never turn off the path for a shot. The in-range scan takes only targets within `[General]
  ReverseFireArc` (22.5) degrees of the hull (`FootClass::Fixed_Gun_Bears`, called from
  `TechnoClass::Evaluate_Object` for range scans only, so the attack-move area scan on arrival still sees every
  direction). `UnitClass::Can_Fire` accepts that arc or the weapon's own 11.25 or 22.5 degrees, whichever is wider
  (`ReverseMove::Fixed_Gun_Arc`). `UnitClass::Firing_AI` `FIRE_FACING` drops a target that left the arc so the next
  scan picks one ahead. The same arc and code serve the reverse order.
- Hover vehicles: `HoverLocomotionClass::Reduce_Path_Length` no longer cuts the path for an in-range target while the
  vehicle fires from its route, so the Hover MLRS does not re-plan at every cell. The cut stays for attack approaches.
- A move or attack-move given to such a vehicle while it rolls on a move, attack-move or guard-area order now starts at
  once (`UnitClass::Ready_To_Commence`); the original waited until it stopped, so the old mission ran the whole drive
  and an attack-move's scan could clear the new destination.
- The moving-fire aim error is unchanged (`BulletClass::Moving_Aim_Offset`).

Computer houses keep the original behaviour (`FootClass::Do_MISSION_MOVE` scans for them and chases a target that
leaves range). Units that must stop to fire (Artillery, Juggernaut, Disruptor, Devil's Tongue) still stop, and cloaked
units still do not reveal themselves.

### Determinism and saves

The predicate reads `Rule`, the type, the house's human flag, the mission, the mission queue, the patrol status, the
`NavCom` and the locomotor, all synced; it consumes no random numbers and adds no per-unit state, so there is no save
format change and nothing new for the CRC. The shorter mission delay is a pure function of the same state; because the
move mission runs more often while it scans, its existing synced `Random_Pick(0, 2)` is drawn more often, the same on
every machine. The
behaviour differs from 0.2.7 in a Definitive game, covered by the 0.2.8 version bump of the bug pass.

### Tests

`tests/reversemove` checks `ReverseMove::Fixed_Gun_Arc` and the forward arc: a target 20 degrees off the path is
taken, one 31 degrees off, abeam or behind is not, and a homing weapon keeps its own 22.5 degrees.

### Limits

- Built, not run. Nothing here was seen in a game.
- A hull-fixed gun fires only at what is ahead; an enemy beside the road is left alone on a move order and fought on
  arrival of an attack-move.
- An attack-move no longer stops for threats along the way, only for threats around its destination. Enemies passed
  out of range are not chased.
- The AWF Field Artillery (TDARTY) stops to fire (`NoMovingFire=yes` in YRPARITY.INI, user's decision 2026-11-20).
- The Tick Tank (Definitive) has a turret: `Turret=yes` and `TurretArc=45` in YRPARITY.INI draw its `TTNKTUR` turret
  and `TTNKBARL` barrel on the hull, and the turret turns at most 45 degrees either side of the hull. The turret is
  carried round when the hull turns past the arc. A stopped Tick Tank turns its hull to a target outside the arc; on
  a move order it takes only targets inside the arc. The deployed Tick Tank (GATICK) is unchanged, so deploying still
  buys the all-round gun. `TurretArc=` (unit type, degrees, default 0 = full circle) is read for any vehicle.
- The Tick Tank's barrel (`TTNKBARL`) is the deployed GATICK's. It is modelled at the ground origin, and the building
  drawer lifts it by GATICK's `PrimaryFireFLH=48,0,64`. The vehicle drawer never moved a barrel, so from 0.2.9 the mobile
  gun floated at the hull's floor, below the turret. `BarrelOffset=48,0,64` on `[TTNK]` in YRPARITY.INI now puts the
  barrel's root at that point in the turret's frame, and the barrel pitches about its root
  (`UnitClass::Unit_Draw_Voxel`). `BarrelOffset=` (unit art, leptons forward, side, up, default 0,0,0 = old placement)
  is read for any vehicle. It is outside the type CRC; saves carry it from format 0x000233. A unit with it set also
  mounts its weapon with `TurretOffset` along the hull, as drawn (next bullet). The GPU
  job and Smooth vehicles take the same matrix. GATICK is unchanged.
- The Tick Tank fires from its gun (Definitive). `[TTNK]` in YRPARITY.INI sets `PrimaryFireFLH=48,0,64`
  (the barrel's root, the same point as `BarrelOffset`) and `PBarrelLength=131` (root to muzzle of `TTNKBARL`,
  measured from the voxel; stock 136). The muzzle flash, light and shader flash use `TechnoClass::Fire_Coord`, which
  pitches with `BarrelPitch` about the fire point and then goes out the barrel length, so they sit on the drawn muzzle
  at every pitch. The shell is created at `Turret_Coord`, the fire point without pitch or barrel; `Fire_At` then
  moves a visible shell two steps along its launch line, so it first shows past the muzzle. The elite weapon reads
  the same keys. Stock values put the flash 43 leptons behind and 35 above the muzzle and started the shell at the
  turret's centre, near its top. The fire point is simulation data (the shell's start and the aim are measured from
  it) but is not in the type CRC. A unit with `BarrelOffset=` set takes `TurretOffset` along the hull in
  `Fire_Coord` and `Turret_Coord` (`Hull_Turret_Offset`, techno.cpp), as `Unit_Draw_Voxel` draws the turret pivot,
  so the flash stays on the muzzle with the turret anywhere in its arc; other units keep the original offset along
  the turret's facing. Limit: `Fire_Coord` ignores hull tilt on slopes.
- Scan cost: a moving player vehicle with no target runs a weapon-range `Greatest_Threat` up to every 5 frames
  instead of every 14 to 16. Not measured.

### Infantry (plan only)

Today: `InfantryClass::Can_Fire` returns `FIRE_MOVING` while `Speed > 0.1` or while a `NavCom` is set and the current
sequence cannot be interrupted, and `InfantryClass::Firing_AI` does nothing on `FIRE_MOVING`. A shot plays the
`DO_FIRE_WEAPON` (or `DO_FIRE_PRONE`) sequence and sets the facing to the target. A player's soldier on a move order
has no scan; a computer soldier picks a target in range (`FootClass::Do_MISSION_MOVE`) and fires once it stops.
Infantry have one facing for body and weapon, so a soldier can only aim where it faces.

Options:

- (a1) Stop-step with existing art. A player's soldier on a move order gets the in-range scan; on `FIRE_OK` it halts at
  the next sub-cell spot, turns, plays one fire sequence with its existing frames, and walks on with its `NavCom`
  kept. Size: a new key, the scan in an `InfantryClass::Do_MISSION_MOVE`, a `Can_Fire` exception, and a pause and
  resume in `WalkLocomotionClass` that keeps cell reservation and the walk cycle right; about 100 to 150 lines over
  infantry.cpp and walk.cpp, plus play testing of squads and crowds. Looks like a fire-and-advance drill: each shot
  costs the soldier the length of one fire sequence, so a squad in contact moves noticeably slower.
- (a2) Muzzle flash and tracer over the walk frames. `Can_Fire` lets a walking soldier shoot, `Firing_AI` fires
  without starting `DO_FIRE_WEAPON`, and the weapon's flash and bullet leave the FLH while the walk frames play. Size:
  about 30 to 50 lines in infantry.cpp. Looks wrong except for targets straight ahead: the walk pose carries the weapon
  low and the body faces the path, so shots leave sideways or backwards from a soldier not aiming; limiting it to a
  forward arc leaves few shots.
- (b) New walk-fire frames. A `WalkFire` sequence per soldier (eight facings times about six frames, with shadows)
  for each armed infantry type, about 15 types and roughly 700 frames, plus a `DO_WALK_FIRE` action wired in like
  (a2). Looks right for targets ahead of the walk; still one facing, so targets beside or behind need (a1) anyway.
  New sprite art is parked by the user.

Recommended: (a1), behind its own Definitive key (`InfantryFireOnMove`), when the user wants infantry to fight on the
move. It uses only existing art and looks like real fire and movement. Nothing was built for infantry: (a2) is small
but looks wrong, and (a1) is not small (the walk locomotor pause is the risky part).

Built (p20-units, 0.2.14): option (a1), see "Infantry fire on the move" below.

## Infantry fire on the move (p20-units)

`[General] InfantryFireOnMove=` (code default `no`; the Definitive overlay sets `yes`). A player's soldier on a move
order to a cell scans for an enemy in weapon range every 5 frames (`InfantryClass::Do_MISSION_MOVE`). When it has one
in range and its weapon is loaded, it keeps the destination (`InfantryClass::MoveFireCell`), clears its `NavCom`, ends
the step under way, fires one shot with its normal `DO_FIRE_WEAPON` or `DO_FIRE_PRONE` frames and walks on to the kept
cell. A target that leaves range before the stop is dropped, not chased. After a shot the soldier walks 30 frames (2
seconds) before it may stop again. A stop whose shot never starts ends after 45 frames, or at once when the target is
gone or out of range, and the soldier then walks 150 frames (10 seconds) before it may stop again (review fix), so a
soldier that cannot get its shot off still crosses the field.

Who: human houses only; not engineers, spies, thieves, capturers, medics (`Combat_Damage() <= 0`), jumpjet infantry,
soldiers held by the Prone order, team members, and not on a move to an object (following, entering). A soldier never stops for a target its weapon's warhead does 0% against (`InfantryClass::Do_MISSION_MOVE`, 2026-11-20, bb22 review): such a shot does 1 point and starts a fight for nothing. This keeps `FSNOD02`'s toxin soldiers (warhead `Fire`, 0% against every armour) from shooting a passing Wolverine patrol on their own; the patrols carry the `GDI attacked by Nod` tag and the mission is lost on any shot. A new order
during the stop takes over at once; any mission other than Move clears the stop (`InfantryClass::Movement_AI`).

Saved from save format 0x00022D (`MoveFireCell`, `MoveFireFrame`, `IsMoveFireShot`), added to the CRC while a stop is
under way. Deterministic: synced state only, no random numbers beyond the base move mission's.

Limits: a squad in contact moves noticeably slower, as planned. A soldier on attack-move (patrol) is unchanged.

## Defence response (p20-units, G5)

`[General] DefenceResponse=` cells (code default 0, off; the Definitive overlay sets 8) and `DefenceResponseHealth=`
(health ratio, code default and Definitive 50%). When an enemy unit, soldier or aircraft damages a structure
(`BuildingClass::Take_Damage`, next to the original `Base_Is_Attacked`), `DefenceResponse::Structure_Attacked` sends
every human player's unit that meets all of these against the attacker:

- its house is the structure's owner or an ally of it, and an enemy of the attacker;
- idle: Guard mission with nothing queued, no target, no destination and not moving (or already returning from an
  earlier response); not in a team, not holding a King of the Hill post;
- within `DefenceResponse` cells of both the structure's centre and the attacker;
- at least `DefenceResponseHealth` of its strength;
- armed, and the weapon it would use does damage to the attacker's armor and can reach it (anti-air against an
  aircraft, anti-ground otherwise), and the attacker is in its movement zone;
- not a harvester, engineer, spy, thief, capturer or medic, not a vehicle that deploys to fire (`DeployToFire=`), and
  not docked (`IsTethered`: on a repair bay or loading) (review fix).

Units on hold ground (Sticky), under any order, or in transports stay. The unit records where it stood
(`FootClass::DefencePost`) and takes Guard Area with that cell as its guard point. While responding it fights only that
attacker (`DefenceResponse::Responder_AI`), drops it past `DefenceResponse + 4` cells from its post, walks back once the
attacker is gone, and takes plain Guard again within one cell of its post. A later hit can re-task a unit that is
walking back. An order from the owner during a response ends it; the next attack on a structure clears the post the
unit left behind, so it can answer again from where it now stands (review fix). Computer houses are not affected: they
keep `Base_Is_Attacked`.

`[General] ArtilleryDucking=` cells (code default 0, off; Definitive 2): when an arcing projectile fired by anything but
infantry explodes on the ground, every infantry within that radius that is not fearless (and not a dog) has its fear
raised to `FEAR_SCARED`, so it lies down as the original fear logic does. A player's soldier still walking does not lie
down (original rule); it does once it stops.

Saved from save format 0x00022D (`DefencePost`), in the CRC while set. Deterministic: object arrays in order, no
random numbers.

## Walls block sight (p20-units, G7)

`[General] WallsBlockSight=` (code default `no`; Definitive `yes`). A vehicle or soldier on the ground does not reveal a
cell when the line from its cell to that cell (Bresenham, ends excluded) crosses a wall overlay, or passes diagonally
between two wall sections that touch at their corners. The wall cell itself is revealed. Aircraft, units in the air,
buildings and types with `SeesOverWalls=yes` see past walls; the Definitive overlay gives it to ART2, JUGG, TDARTY,
HMEC, CYC2, GHOST, UMAGON, MHIJACK and SLAV. `SeesOverWalls` is read with the type and re-read after a load.

The rule acts on the local player's shroud (`MapClass::Sight_From`, via `TechnoClass::Look`) and on computer players'
sight (`AIVision::Update`), so walls blind both. Cost: a sight pass first looks for any wall overlay in the square of
its range plus one; only with one there does it test each cell's line and drop the incremental ring scan for a full
one.

A target cell inside the range of a powered sensor array of the viewer's house or an ally (the cell's `SensedBy` bits)
is never blocked. `SensorArrayReveal=` (code default `no`; Definitive `yes`) also maps every cell within the array's
`CloakRadiusInCells` (25 for the deployed Mobile Sensor Array) for the local player when it owns the array or shares an
ally's sight (`IsAllyReveal`), each time the array switches on; a computer owner gets the same range as sight in
`AIVision`. `SensorArrayAccuracy=` percent (code default 0; Definitive 25) cuts the ballistic scatter, night aim error
and moving-fire aim error of shots fired from inside a friendly array's range.

Not saved (walls and sensor bits are already saved map state). The shroud is local to each machine; `AIVision` is
deterministic and unsaved as before.

Only enemy and neutral walls block (j22-allied-walls). A wall section whose cell `Owner` is the viewer's house or an
ally lets sight through, on the straight line and at a corner pair alike (a corner pair blocks only when both halves
block). `Owner` is the saved, synced cell field the original game already keeps for walls: set to the placing house
when a wall is built, otherwise to the house of the nearest `IsWallOwner` building at map load, `HOUSE_NONE` (neutral)
when there is none. The line walk is `WallLine::Crosses` in `wallline.h`, tested by `tests/wallline`.

Allied walls are also off limits to movement under the Definitive ruleset (`RuleGate::Allied_Walls_Inviolate()`):
`UnitClass::Can_Enter_Cell` and `InfantryClass::Can_Enter_Cell` return `MOVE_NO` for a wall cell the unit's house or
an ally owns, where the original returned `MOVE_FRIENDLY_DESTROYABLE`. So no path crushes or shoots through it and a
blocked unit never turns on it. Automatic target scans already skip own, allied and unowned walls
(`TechnoClass::Evaluate_Just_Cell`, computer players only) and the plain click on an allied wall already gives no
attack cursor; a force-fire order on any wall still works. Classic and CnCNet keep the original behaviour.

Limits: walls do not stop targeting or fire, only sight; an enemy behind a wall already seen stays known. Fences and
sandbags count as walls (every `Wall=yes` overlay). Firestorm and laser fence sections are buildings and do not block.
Splash damage from shots at nearby enemies still hurts allied walls.

## Hover units rest only when idle (g22-hover-orca)

A unit type with `RestsOnGround=yes` (only YRPARITY.INI sets it, on `[HVR]` the Hover MLRS) settles onto land with its
engines off when it has no move order. It now also stays up while it is in combat and for 5 seconds (75 frames,
`COMBAT_HOLD_FRAMES` in hover.cpp) after the last sign of combat, so it does not drop between volleys. In combat means
any of: a target (`TarCom`, which an attack order, a guard or area-guard pick and retaliation all set), the attack
mission, a weapon still reloading after a shot (`Arm`), or damage taken within `RadarCombatFlashTime` (`RadarFlashTimer`).
A settled unit lifts back to hover height as soon as one of these holds.

`HoverLocomotionClass::Combat_Hold_AI` runs from `Gravity_AI` each frame and pushes `CombatHoldUntil` to frame + 75;
`Is_Resting_On_Ground` refuses to rest before that frame. Height above ground is simulation state, so the rule reads
only synced members. Types without `RestsOnGround` (Classic, CnCNet, every other hover type) are untouched.
`CombatHoldUntil` is saved with the hover locomotor from save format 0x000231; an older save loads with no hold running.

## Structure animations hold while a structure is down (s22-emp-dish)

User: "EM Pulse effect on radars need to stop radar dishes."

### Original game

An EM pulse (`EMPulseClass::Create`, empulse.cpp) calls `BuildingClass::Power_Off` on each structure it reaches and sets
`StunDuration` to the pulse length (1200 frames for the EMP Cannon and the Mobile EMP). `Power_Off` freezes
(`AnimClass::Disable`) every animation slot whose art key `ActiveAnimPowered=` (or the matching key of another slot) is
yes, the default. The freeze does not last. `Adjust_House_Power` enables every `Powered=` animation of every structure
of the house whenever the house has full power, without asking whether that structure itself runs. It runs at each
power recalculation: whenever a structure of the house changes strength (`BuildingClass::AI`), is finished, sold,
upgraded or captured, and inside every other structure's `Power_On` and `Power_Off`. A damage-state swap
(`Create_Anim`) also replaces a frozen animation with a running one. So a stunned radar dish starts turning again at
the next of these, usually within seconds in a fight, and a dish the player switched off turns again at the
recalculation its own switch-off asks for, when that leaves the house at full power.

### Now (Definitive rules)

`RuleGate::Disabled_Structure_Anims_Hold` (rulegate.h) switches it. `BuildingClass::Powered_Anims_Held` is true while
the structure is not powered on (`Is_Powered_On`: switched off, stunned, or a toggleable `Powered=yes` consumer whose
house is short of power). While it is true:

- `Adjust_House_Power` neither enables the structure's `Powered=` animations nor begins its `PoweredLight=` ones.
- `Power_On` does not enable them, so a stun that runs out while the house is short of power leaves them held until
  power returns.
- A damage-state swap keeps a `Powered=` animation disabled, and `Begin_Anim` refuses a `PoweredLight=` one.
- `Power_Off` (the pulse, the switch-off) also ends `PoweredLight=` animations, as low power does.

When the stun runs out (`TechnoClass::AI` calls `Power_On`) or the structure is switched on, the animations run again,
provided the house has the power.

The art decides which animations stop: every structure animation whose `...Powered=` key is yes or absent. That is 34
art sections, among them both radar dishes (`GARADR_A`, `NARADR_A` and their damaged forms), the power plants, the
refineries, the factories, the Construction Yard and the Temple of Nod. `Powered=no` animations keep running
(`CAARMR_A`, `GAPILE_C`, `NAREFN_B`); the Upgrade Center's two light animations (`PoweredLight=yes`) go out.

In the GPU world view with smooth dishes on, a disabled dish coasts to its next whole frame and stands there
(`gpu_combat_effects.md` 24.5). The pulse's own effects keep running: the arcs over stunned objects are drawn from
`StunDuration` on the GPU, and the `EMP_FX01` sparkles over a deployed vehicle (artillery, tick tank, sensor array)
are a separate animation, not one of the structure's slots.

### Determinism and saves

The test reads only synced state: the ruleset, `IsOn`, `StunDuration`, `Strength` and the house's power and drain.
An animation's stage and `IsDisabled` are already in the CRC and the saves. No new field, event or save-format value.
Classic and CnCNet run the original code.

### Limits

- A fresh animation begun while the structure is held (a plug added to a stunned Upgrade Center, a factory's
  production animation) starts running, as in the original, and keeps running for the rest of the hold.
- A damage-state swap during the hold restarts the coast from the held stage, so the smooth dish may step back one
  frame and coast again.
