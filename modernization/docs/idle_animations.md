# Vehicle idle animations

Request (b51-vehicle-idle): idle animations for every vehicle, rarer than the defence turret sweep, some of them
goofy (the Titan jogging on the spot, the Wolverine moonwalking).

Status 2026-11-16: built, not run. Presentation only.

Code: `code/idleanim.h` (schedule, curves, poses; no engine types, tested by `tests/idleanim`),
`code/idleanim.cpp` (idle test, side table, IDLEANIM.INI, resolving a pose for one unit's draw),
`code/unit.cpp` `UnitClass::Unit_Draw_Voxel` and `Unit_Draw_Shape` (apply the pose).

## What it is

A vehicle that stands idle in view now and then plays a short motion drawn on top of its simulation pose. Nothing in
the simulation changes: no field of the unit is written, no scenario random number is drawn, no order, facing,
position, mission or timer is touched. The game plays bit-identically with the option on or off, so it applies under
every ruleset and in multiplayer, with no rules key and no save-format value.

Per-unit state lives in a side table keyed by object ID (`idleanim.cpp` `_Entries`): when the unit started counting
as idle, the animation playing and its start, its last strength (to see hits) and the last slot played. It is cleared
with `RenderInterp::Clear` (scenario start, load) and an entry not drawn for 10 s is dropped. The clock is game time,
`(Frame - 1 + RenderInterp::Alpha()) / 15` seconds, so everything stands still while the game is paused and follows the
game speed, as the turret sweep and the infantry idles do.

## Idle test

A unit counts as idle on a frame where all of these hold (`Is_Idle`):

- Mission Guard, Sticky (hold ground), Sleep, Guard Area or Ambush, and nothing queued. A unit left alone is in Guard;
  one told to stop keeps its Guard or Sticky mission with target and destination cleared (`EventClass::IDLE`).
- No target (`TarCom`), no destination (`NavCom`); locomotor not moving (`Is_Moving`, `Is_Moving_Now`), powered (an
  EMP or a power cut stops it), in the ground layer (not underground, not in the air); body and turret not turning.
- Not: in limbo, dead or dying (`Strength`, `IsToExplode`, `DeathCounter`), in a transport, sinking, falling, tethered
  or in radio contact (docking, docked, on a repair pad, loading), cloaked or cloaking (`Cloak`), stunned
  (`StunDuration`), deploying, unloading, dumping or harvesting, firing (`IsFiring`, `FiringSyncDelay`, recoil), in a
  tunnel (`CurrentTube`).
- The locomotor is the type's own. A borrowed one (leaving the factory, a drop pod, a tunnel, or any piggyback such as
  a held unit) means something else is moving it. Tiberian Sun has no parasites or webs; a hold of that kind would
  show as a borrowed locomotor or a stun and is covered by the same tests.
- Its strength did not drop since its last draw (a hit counts as not idle).

The unit must have been seen idle continuously for `MinIdle` (12 s) before an animation's start. A unit that was not
drawn for more than 0.5 s counts its idle time from when it reappears.

When the test fails, or the unit was not drawn for 0.5 s, or the option drops a character piece, the animation in
progress is cancelled: its pose at that moment eases to rest over two game frames (133 ms at the nominal 15 frames a
second, less at higher speeds), turning back the short way, and any walk frame override stops at once. The drawing is
never more than those two frames off the simulation pose once the unit has a target, an order, a hit or starts moving.

## Rates

Every unit has its own subtle period, from its ID, between `SubtleMin` and `SubtleMax` (30 to 45 s), and its own
character period between `CharacterMin` and `CharacterMax` (180 to 300 s). Time is cut into slots of that period, each
with one start placed 10 to 70 percent into it by a hash of the ID and the slot number, so a unit starts one animation
per period on average and neighbours do not start together. A start counts only if the unit is drawn within 0.25 s of
it and was idle for `MinIdle` before it; a slot that is missed is skipped.

- Character pieces: at most two running among all units at a time (`CharacterLanes`, two lanes). A lane takes a new
  piece only `CharacterGap` after its last one ended or was cancelled; a cancelled piece frees its lane at once. A unit in red health (`ConditionRed`) plays none and plays only every other
  subtle slot (half the rate). Character pieces need flat ground (ramp 0) and the unit off a bridge.
- The defence turret sweep runs every 5 to 8 s per defence (Definitive rules only, see below), so the subtle rate is
  about six times rarer and the character rate about thirty times rarer.

## Primitives and draw paths

A pose has body yaw, turret yaw, pitch (nose up), roll, a ground slide along the unit's own facing and to its right
(leptons, projected through the game's isometric projection from world axes), a lift (screen pixels) and a walk phase
(walk cycles from the rest frame). Bounds: slide 85 leptons (a third of a cell), lift 6 px, pitch and roll 16 degrees.

What each drawing can show (`Caps_Of`):

| Drawing | Body yaw, pitch, roll | Turret yaw | Lift | Walk frames |
|---|---|---|---|---|
| Voxel vehicle | yes | if it has a voxel turret (also the gun lift) | yes | Mech or Walk locomotor with more than one HVA frame (Mammoth Mk II) |
| Sprite vehicle with a turret (Titan) | no | yes, in the turret art's 32 steps | yes | if it has walk frames |
| Sprite vehicle without a turret (Wolverine) | no | no | no (its shadow is drawn with the body) | if it has walk frames |
| Limpet Drone | no | no | no | no |

An animation plays only on a unit whose drawing has every part it needs (`Info().Needs`); parts a drawing cannot show
are dropped from the pose. The slide moves body and shadow; the lift moves only the body.

`Unit_Draw_Voxel` builds the same matrices for the GPU voxel job, its CPU fallback and the software world view, so all
three draw the same pose. Body yaw, pitch and roll are applied in model space after the locomotor's draw matrix, the
turret yaw after the turret's own turn, so a wheelie or a slide follows the unit's facing at every angle. A pose with
body rotation draws the hull uncached (key -1) only while it runs; a turret-only pose keeps the hull cache. The
shadow takes the body yaw and the slide, never pitch, roll or lift. The barrel's draw order uses the drawn turret
direction. In the classic visual mode the poses still apply (they do not depend on smooth rotation).

Redraw: vehicles are not in the cached tile surface; `Tactical::Draw_Objects` draws every mobile object on every
tactical render, and frames are rendered between ticks (`Sync_Delay`, paced by `[Video] RenderFPS`). The Floater's bob
and smooth facing rely on the same thing. A pose is a function of the clock, so nothing has to be marked for redraw.

The health bar, selection bracket, hit area, targeting and firing coordinates are untouched (they use the simulation
position and facing; the FLH path asks the locomotor without a smooth-rotation scope and never sees a pose).

## Animations

Subtle (durations in game seconds):

| Name | Needs | Motion |
|---|---|---|
| scan | turret | turret turns 30 to 45 degrees to one side, holds, returns (5.0) |
| settle | voxel body | small pitch rock on the suspension (2.2) |
| shudder | voxel body | fast small roll and pitch, engine idle (1.6) |
| drift | voxel body | 5 degrees of yaw with a lean and a small side drift (5.0) |
| sway | none | weight shift: roll 1.5 degrees and a 10 lepton side sway, twice (2.8) |
| step | walk | one step of the walk cycle forward and back on the spot (1.8) |
| twitch | voxel body | two quick 3 degree yaw twitches (1.2) |
| rev | none | 12 lepton side jitter, about a pixel (1.4) |
| sweep | turret | turret turns slowly 32 to 42 degrees to one side, across to the other and back (7.0) |
| lift | gun | gun raised 6 to 10 degrees, held, lowered: the barrel where the type has a barrel voxel, else the whole turret (3.2) |

Character:

| Name | Needs | Motion |
|---|---|---|
| jog | walk | four walk cycles on the spot, bouncing 3 px on each footfall where lift is drawn (4.0) |
| moonwalk | walk | walk cycle forward while the body slides 70 leptons back, then walks forward to its spot (6.0) |
| stomp | lift | two slow steps, the body rising 4 px and coming down (3.6) |
| squat | lift | body lowered 3 px with the nose down, then rises (3.0) |
| doughnut | voxel body | full turn of body yaw with a 4 degree lean (3.2) |
| wheelie | voxel body | nose up 14 degrees with a wobble, lifted on the rear wheel, then down (2.8) |
| turretspin | turret | turret makes a full turn (3.0) |
| nod | voxel body | nose raised 7 degrees and lowered (3.2) |
| shake | voxel body | wet-dog roll wiggle, 3.5 degrees at 4 Hz (1.8) |
| sigh | voxel body | nose rises 2 degrees, settles 1.2 below, back (3.6) |
| bounce | lift | two bounces on the springs, 2.5 to 3.5 px (2.0) |
| pirouette | voxel body | slow full turn of body yaw (6.0) |
| tremble | turret | turret trembles 2.5 degrees at 6 Hz (2.2) |
| wave | turret | turret swings 28 degrees out and back twice (3.0) |
| waggle | voxel body | body rocks 4 degrees and yaws 5, twice (2.6) |
| scuttle | none | 40 lepton side to side, twice (2.4) |
| wiggle | voxel body | nose wiggles 4 degrees of yaw, dipped 1 degree (1.8) |
| tapstep | walk | two quarter steps forward and back (2.2) |

Curves ease in and out; every one starts and ends at rest (a full turn ends on the same facing). Seeds from the ID
and slot pick direction and size.

Assignment (`IDLEANIM.INI [Types]`, the built-in table is the same). A type plays the listed animations its drawing
can show; a missing or unplayable subtle list falls back by drawing: scan (turret), step and sway (walker), settle and
shudder (voxel), rev (anything else). A type has no character piece unless one is listed.

| Types | Subtle | Character |
|---|---|---|
| MMCH Titan | scan, sweep, step | jog |
| SMECH Wolverine | sway, step | moonwalk |
| HMEC Mammoth Mk II | sway, step | stomp |
| JUGG Juggernaut | sway, step | squat, stomp (none if its art is a sprite without a turret: neither can be drawn) |
| DEFENDER Core Defender | sway, step | stomp |
| REAPER Cyborg Reaper | sway, step | tapstep |
| BGGY Attack Buggy | settle, shudder | doughnut |
| BIKE Attack Cycle | settle, shudder | wheelie |
| TTNK Tick Tank | scan, sweep, lift, settle | turretspin |
| ART2 Artillery, STNK Stealth Tank, ICBM | settle, shudder (ICBM settle) | nod |
| HARV, HORV Harvester, WEED Weed Eater | twitch, settle | shake |
| MCV, NMCV, LPST, NLPST, SGEN, MOBWARG, MOBWARN | settle | sigh |
| 4TNK Mammoth Tank | scan, sweep, lift | sigh |
| APC Amphibious APC, MOBILEMP, CMOBILEMP | settle, shudder | bounce |
| HVR Hover MLRS | drift, sweep, lift | pirouette |
| SONIC Disruptor | scan, sweep | tremble |
| REPAIR Mobile Repair Vehicle | settle, shudder | wave or waggle (wave only if drawn with a turret) |
| LIMPET Limpet Drone | rev | scuttle |
| SAPC Subterranean APC, SUBTANK Devil's Tongue | settle, shudder | wiggle |
| FLMTNK | settle, shudder | shake |
| CAR, BUS, PICK, WINI, TRUCKA, TRUCKB | settle | bounce |
| TD1TNK, TD2TNK, TD4TNK (Abandoned War Factory tanks) | scan, sweep, lift, settle | none |
| TDJEEP, TDM113 | sweep, settle, shudder | none |
| TDMLRS | sweep, lift, settle | none |
| TDARTY | lift, settle | none |
| JFISH Floater, VISC_SML, VISC_LRG, GHUNTER, NHUNTER | none | none |

Trains (`IsTrain`: LOCOMOTIVE, TRAINCAR, CARGOCAR) and aircraft are never animated. A type the table does not name
(a mod's) gets the fallback subtle list and no character piece. Which drawing a Firestorm type has (voxel or sprite,
turret or not) is decided at run time from its loaded art, so a listed animation the art cannot show is skipped.

## IDLEANIM.INI

`C:/Westwood/SUN/IDLEANIM.INI`, read once on first use through the game's file search; built-in defaults apply when
it is missing.

| Key | Default | Meaning |
|---|---|---|
| `[General] SubtleMin`, `SubtleMax` | 30, 45 (installed file: 18, 28) | per-unit subtle period range, game seconds |
| `CharacterMin`, `CharacterMax` | 180, 300 (installed: 100, 160) | per-unit character period range |
| `MinIdle` | 12 (installed: 8) | idle time before a start |
| `CharacterGap` | 20 (installed: 8) | time after a character piece ends before that lane may start another (two lanes, see Rates) |
| `Test` | empty | an animation's name: every idle vehicle on screen that has it plays it every 9 s; `*`: each cycles through all its animations, 9 s apart. Ignores the character limit, red health and the ground test; needs 2 s of idle |
| `[Types] TYPE=` | table above | `subtle,subtle / character,character`, or `none` |

## Option

Video page, Quality group: "Vehicle idle animations", Off, Subtle, All (default All). `SUN.INI [Video]
VehicleIdleAnimations=Off|Subtle|All`, `Options.VehicleIdleAnimations` 0/1/2. Subtle drops character pieces (one in
progress is cancelled). There is no reduce-motion switch in the accessibility options, so none is followed.

## Cost

Per drawn vehicle per frame: one hash-map lookup, the idle test (about 25 field tests, five locomotor calls and one
`QueryInterface`/`GetClassID`), two slot computations (a few integer hashes and a floor). Estimate 0.3 to 0.5 us, so
60 to 100 us a frame for 200 idle vehicles on screen. No per-frame allocation (an entry is allocated when a unit is
first drawn). At the default rates about 14 of 200 idle vehicles are in a subtle motion at once; those with body
rotation draw their hull uncached: on the GPU world view that costs nothing extra (GPU voxel jobs are not cached), on
the CPU view about one hull raster each (estimate 50 to 150 us each, so up to 2 ms in that case).

## Turret sweep and gun lift (2026-12-04, item 32)

`sweep` and `lift` were added for turreted vehicles (table above). A pose's `GunPitch` is applied in
`Unit_Draw_Voxel` after the turret's own turn: added to the barrel's pitch when the type has a barrel voxel
(`AuxVoxel2`), otherwise as a pitch of the turret matrix. The simulation's `BarrelPitch` and turret facing are not
written. Gun structures keep the simulation sweep below; no picture-only motion was added for them (open question
in `_triage/progress-units-1287.md`).

## Lively values and infantry weight shift (2026-11-20, item AN1)

The installed `IDLEANIM.INI` now carries the "lively" values: `SubtleMin=18`, `SubtleMax=28`, `CharacterMin=100`,
`CharacterMax=160`, `CharacterGap=8`, `MinIdle=8`. The previous file is `IDLEANIM.INI.pre-lively.bak` beside it. The
code defaults in the tables above are unchanged, so a missing file behaves as before.

Standing infantry now shift their weight: `IdleAnim::Infantry_Draw_Lift` raises the body 1 px for 0.7 s (the middle
half of each 1.4 s shift), once per unit period of 8 to 16 s (`Infantry_Lift`, salt `SALT_INFANTRY`, a function of ID
and game clock). It is applied in `TechnoClass::Techno_Draw_Object` (techno.cpp), which draws an infantry sprite's
body and its shadow in one call: only the body draw takes the lift, so the shadow stays put.

Standing infantry also glance aside: `IdleAnim::Infantry_Draw_Glance` (called from `InfantryClass::Draw_It`) draws
the unit one facing step of eight to the left or right for 1.5 s, once per unit period of 12 to 24 s
(`Infantry_Glance`, salt `SALT_GLANCE`; the side comes from the ID and the slot). Only the drawn frame changes, within
the standing sequence's eight facings; the unit's facing is not written.

Both apply only while the unit is standing (`DO_STAND_READY`, `DO_STAND_GUARD`), on the ground, with no target or
destination, not moving, firing, cloaked, in a transport or in a tunnel. They keep no state and draw no random
number; selection and hit areas use the undisplaced point. They follow the Vehicle idle animations option: Off
disables them; Subtle and All both show them. The stock `Idle1` and `Idle2` sequences are untouched.

Not done: the infantry breathing bob, cyborg servo twitch with a spark, and facing a chatter partner; handing the second character piece to the vehicle nearest the view centre; dust, tyre-mark and
headlight accents on the character pieces (they spawn effect objects, which are not purely presentation here);
N3, N5 to N8 of `_triage/t19-idle-animation-range.md`.

## Defence turret sweep

`Building_Idle_Turret_Sweep` (building.cpp) is this fork's (`git log -S` finds it only in 346016a1, the modernization
import on top of upstream e7f25965). It is simulation state, so it is a ruleset leak: it now runs only with `[General]
DefenseIdleSweep=yes`, set only in `C:/Westwood/SUN/YRPARITY.INI`, reset to `no` at every rules load and re-read from
the save's ruleset on load (the movement-key pattern). Classic and CnCNet defences hold their turret as in the original
game and draw no random number for it. No render-only sweep was given to them: building turrets are drawn into the
cached building layer, which would need a per-frame dirty area for every swept turret; they stay still.

## Not done

- No sound. The accent profiles in SPATIAL.INI are played only from inside ambience.cpp, which has no public entry
  point for a one-shot profile, and another lane owns that file.
- Lift and character pieces on sprite vehicles without a turret (Wolverine, Juggernaut, Reaper): the shadow is drawn
  with the body by `Techno_Draw_Object`, so only slides and walk frames show there.
- Body yaw on sprite vehicles (eight facings are too coarse).
- Not seen in game. Times are game seconds, so at higher game speeds everything plays faster, as walk cycles do.
