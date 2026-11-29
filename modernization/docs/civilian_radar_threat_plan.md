# Civilian Array as a captured threat-detection system (YR Psychic Sensor style) - plan, 2026-11-11

Request: "Stock/unscripted civilian radar could function as a threat detection system when captured in the same
way the YR psychic radar does, devise a plan for this."

Status: implemented 2026-11-15 (built, not run). What was built, and where it departs from the plan below, is in
section 11. The plan sections are kept as the design record. Follows the pattern of the Batch 12 tech structures
(Tech Hospital, Tech Mech Bay, Mutant Hovel; `building.cpp` `Tech_Structure_Heal_AI`, `Tech_Heal_Indicator`).

## 1. What YR does (and how sure I am)

Checked on the web in this session (limited sources, mostly unofficial):

- ModEnc `PsychicDetectionRadius` (BuildingTypes, Rules(md).ini, default 0, unit **cells**): "the radius, in cells,
  that this structure can detect and warn of enemy presence" ("Psi Warning"). The page says nothing about visuals,
  power or which targets trigger it.
- Ares tracker: the flag only works on **structures** (a feature request asks for infantry/vehicles; a "detection
  ring" is mentioned as the visual element).
- CNCNet forum thread (player posts, not documentation): the Psychic Sensor reveals approaching enemies, "sight
  lines" are shown (players ask for a toggle because they clutter Survival maps), in YR it moved to Yuri's main
  buildings where it doubles as the radar, and it is reported to expose Spies; Mirage Tank behaviour disputed.

Not verified from a source I could open, from memory of the game, so treat as unconfirmed: the sensor draws a line
from enemy units inside its radius to the thing they are about to attack or move to, when they have been given an
order; the line is visible only to the sensor's owner; an EVA/"Psi Warning" cue accompanies it; building must be
owned (and probably powered). This plan does not depend on those details: it defines its own behaviour (section 3)
and lists the points to confirm in section 9.

## 2. The candidate building in TS data

| item | finding |
|---|---|
| Type | `[CAARAY]` "Civilian Array", `rules.ini:6806`. TechLevel=-1, Strength=400, Armor=concrete, `LegalTarget=yes`, Insignificant, Nominal, RadarInvisible, IsBase=no. No `Radar=`, `Capturable=`, `Power=`, `Sensors`/`SensorArray` keys. Art `CAARAY`, `CAARAY_A.._DD` damage/anim frames (firestrm.ini:1246-1251) |
| Other civilians that could be reused | None are radars. Real radars are `GARADR`/`NARADR` (`Radar=yes`). `GADPSA`/`NADPSA` are the deployed Sensor Arrays (`SensorArray=yes`, cloak detection only, no threat display). `CA0014` Observation Tower exists on 11 MP maps but is a plain civilian prop |
| MP maps containing CAARAY (mapscan.py, MULTI.MIX, all `Neutral`) | **Grassy Knoll (1), Drawbridges (1), Cityscape (2), Grand Canyon (1), Casey's Canyon (1)**; 5 of 78 MP maps |
| SP maps containing CAARAY | 13 missions (for example "Destroy Radar Array", "Secure the Region", "Retaliation", "Factory Recall", "Core of the Problem" x2, "Seeds of Destruction"); owned by scenario houses, often a mission objective |

Consequences: the feature is small in reach (5 stock MP maps, 1-2 arrays each) so the reward can be generous without
breaking the game; and **SP missions must not change** (a capturable, destroy-objective array could soft-lock a
mission trigger), so capture and effect are gated to multiplayer/skirmish.

How the existing tech structures work (the template): neutral object, `Capturable` implied by `Hospital=yes`
(builtype.cpp:1238), identified by flag or fixed IniName in `BuildingTypeClass::Tech_Name_Flags`
(builtype.cpp:218-231), ownership counted from `HouseClass::ABQuantity` in `Tech_Structure_Count`
(building.cpp:~11920), effect applied per house from `HouseClass::AI` (house.cpp:1331), no saved state added, indicator
drawn by `TechnoClass::Draw_Insignia` (techno.cpp:7634-7678) via the render-only `Tech_Heal_Indicator` with a
per-frame cache. Other relevant existing code:

- Radar: `HouseClass` radar block (house.cpp:1585-1615) activates the minimap from `ActiveBScan & STRUCTF_RADAR`
  and **requires `Power_Fraction() >= 1`** (or GPS). Captured buildings announce `VOX_BUILDING_CAPTURED`
  (`BuildingClass::Captured`, building.cpp:5051-5077).
- Sensor array (cloak detection): `Enable_Sensor_Array`/`Disable_Sensor_Array` (building.cpp:10788-10852) mark cells
  `Sensed_By(houseid)`; `StealthEngineClass::Is_Unit_Revealed` (cloak.cpp:93-148) consults `Cell::Is_Sensed`.
- Action lines (what to reuse for drawing): `FootClass::Draw_Action_Line` (foot.cpp:3867) and
  `Draw_Action_Line_Segment` (actionline.cpp:61) with `UIControls.Target_Line_Style()`; called from the tactical
  foreground pass only for the **player's selected objects** (tactical.cpp:2233-2240). `TargetLineColor` default
  173,0,0 (uicontrol.h:59).
- "Threat Rating Node" (`IsThreatRatingNode`, `HouseClass::IsThreatRatingNodeActive`, `Activate_Threat_Node`,
  building.cpp:2704) is the **AI target-evaluation upgrade**, i.e. sim-side AI scoring. It has nothing to do with
  displaying threats and must not be reused or confused with this feature. (Superseded 2026-11-16: the node's
  plug, `GAPLUG1`, now carries this threat sensor on the Definitive rules; its old targeting flag is untouched. See 11.3.)
- Base alert: `HouseClass::Attacked` plays `VOX_BASE_UNDER_ATTACK` (house.cpp:1788-1795). Available EVA lines:
  `VOX_BASE_UNDER_ATTACK`, `VOX_UNIT_LOST`, `VOX_INCOMING_TRANSMISSION`, `VOX_NEW_CONSTRUCT`, `VOX_NEW_TERRAIN`
  (no dedicated "enemy approaching" line exists; see section 3.7).

## 3. Behaviour specification

Working name: **Threat Sensor** (rules key `ThreatSensor=yes`), carried by `CAARAY`. Defaults below are proposals;
every number is a rules key (section 5) so the user can tune them.

### 3.1 Acquiring it
- Neutral at game start. An Engineer captures it like the Tech Hospital (`Capturable=yes`, via the same
  `IsCaptureable` path; `ThreatSensor=yes` implies capturable exactly as `Hospital=yes` does).
- Capture is allowed only in multiplayer/skirmish (`Session.Type != GAME_NORMAL`, or `Scen->IsMultiplayerOnly`
  at scenario.cpp:3740). In campaign missions the array stays a plain destroyable objective, so no trigger can break.
  (Superseded 2026-11-21: six missions use its capture, five as an objective; the campaign now follows each map's
  own `Capturable=`. See 11.4.)
- `LegalTarget=yes` and 400 HP already make it attackable: an enemy can destroy or recapture it. Losing it ends the
  effect immediately (counted from `ABQuantity`, so capture/destruction need no extra bookkeeping).
- Effect is per owning house and stacks as "any owned array" (no stacking of strength; 2 arrays on Cityscape give
  overlapping coverage, the union of their radii).

### 3.2 What is detected ("a threat")
An enemy techno U is a threat to house H (the array owner) when all hold, evaluated from simulation state only:
1. U is active, not in limbo, and **not owned by H or an ally of H** (`HouseClass::Is_Ally`); neutral/special
   houses are ignored.
2. U has a target T: `U->TarCom` resolves to a techno or cell-object owned by H or an ally of H. This covers
   ground units (`FootClass`), infantry, aircraft (`AircraftClass` TarCom while attacking/approaching), and
   defensive structures with a turret are excluded (static threat is already visible). T is an object of H, so
   *attack on any building or unit of the owner or allies counts* ("enemy units/aircraft whose target is the
   owner's units/buildings").
3. Secondary (optional, `ThreatSensorShowsMoves=no` default): U's `NavCom` is the cell of an H building or within
   2 cells of one while U's mission is Attack/Move/Hunt. Off by default to avoid the clutter players complain about
   in YR; useful for catching an assault that has not acquired a target yet.
4. U is within `ThreatSensorRadius` cells of the center of **any** owned, active Threat Sensor building (distance
   from the attacker to the array, as in `PsychicDetectionRadius`). Radius 0 = map-wide. Proposed default 24 cells
   (about the width of a small MP map's base area); the maps are small enough that map-wide is also reasonable.
   Because the radius is measured to the attacker, an array placed forward screens approach routes, not the base.

Power: the array is a neutral tech building with no `Power=`; detection does **not** depend on the owner's power
(key `ThreatSensorNeedsPower=no`; set `yes` to use `Is_Powered_On`, as `Enable_Sensor_Array` does).

### 3.3 Cloak, stealth, shroud
- Detection ignores shroud and fog (the point of a psychic sensor); the line is drawn over them.
- Cloaked/stealth attackers: `ThreatSensorSeesCloaked=no` default. A U for which
  `StealthEngineClass::Is_Unit_Revealed(U, H)` is false still creates a **target-side marker only** (pulsing ring on
  T plus the EVA cue) but no origin point or line, so players learn that X is under attack from something hidden,
  not where it stands. `yes` draws the full line (YR-like, makes stealth units a poor counter).
- Hidden/transported/garrisoned units have no TarCom and are not detected, unchanged from the sim.
- Units attacking H from out of every array radius, and no-TarCom approaches, are by definition not shown.

### 3.4 What the owner sees (render-only, local player only)
- **Attack line:** a dashed pulsing line from U's turret/position to T, drawn through the existing
  `Draw_Action_Line_Segment` (actionline.cpp:61) with a new `UIControls.Threat_Line_Style()` (default red 255,64,64,
  dashed, thick, drop shadow; INI keys alongside the other line styles in uicontrol.cpp:41/93). End squares at both
  ends are drawn by the same function.
- **Target marker:** a pulsing ring/corner brackets around T (reuse the radial-indicator or selection-pip path;
  `Frame % 30` pulse as in `Draw_Insignia`, techno.cpp:7670).
- **Attacker marker:** small red diamond above U (skipped for the cloaked case in 3.3).
- **Radar minimap:** pulsing red pixel at U's radar position, and a brighter one on T, drawn as an overlay at the end
  of `RadarClass::Draw_It` (radar.cpp:297) from the same per-frame list. Not entered in `RadarTrackingTable`
  (that table also drives normal blips and hit-testing; keep the overlay out of it).
- **Declutter:** at most `ThreatSensorMaxLines` (default 12) lines, nearest-to-target first; lines auto-fade 1.5 s
  after the threat disappears (render-local timer). Options.ActionLines-style toggle `[Options] ThreatLines=yes`
  (default on, per the project preference for modern features on by default).
- Only the local player (`PlayerPtr`) sees anything, and only for houses he owns or is allied to (shared view of
  allied owners' sensors is `ThreatSensorShareAllies=yes`). Observers/replays: shown for `PlayerPtr` as normal.

### 3.5 Does it grant the radar minimap?
Yes, optionally: the user's phrase "in the same way the YR psychic radar does" (Yuri's radar building doubles as
sensor). Key `Radar=yes` on `CAARAY` makes `ActiveBScan` carry `STRUCTF_RADAR`, so a house with no radar gets the
minimap while it owns the array. The existing rule in house.cpp:1593-1614 then applies (radar needs
`Power_Fraction() >= 1`), which is consistent with real radars and is the safe default. Caveat: `CAARAY` has
`RadarInvisible=yes` and `Insignificant=yes`; verify `Radar=yes` on an Insignificant neutral does not affect
defeat/short-game counting (the Tech Hospital was made `Insignificant=yes` for the same reason, rules.ini:6649 comment).
Knob: omit `Radar=yes` for a pure threat sensor with no minimap.

### 3.6 Feedback on capture / loss
`VOX_BUILDING_CAPTURED` plays on capture already (building.cpp:5076). Add a short on-screen message ("Threat sensor
online" / "Threat sensor lost") using `Session.Messages`, local text only.

### 3.7 EVA warning
`ThreatSensorEva=yes` default. When the set of threats for H goes from empty to non-empty, or a **new** attacker
group appears, speak once and start a cooldown (default 450 sim frames, gated by the sim `Frame` counter read
render-side, see 4.3). Voice: no dedicated line exists. `VOX_UNIT_LOST` is wrong (it reports a loss). Recommended:
add one new VOX entry "Enemy approaching" (needs an audio asset); until then reuse `VOX_INCOMING_TRANSMISSION`
(neutral) or stay silent. Never speak for a threat that the existing `HouseClass::Attacked` alert
(`VOX_BASE_UNDER_ATTACK`) already voiced within the cooldown.

## 4. Determinism

Rule: nothing in this feature may write simulation state, consume sim RNG, or depend on wall-clock in sim code.

4.1 Detection is a pure function of sim state read at render time: `Technos` iteration in heap order, `TarCom`,
`House`, `Is_Ally`, `Center_Coord`, cell sense bits. Reads only. No new saved fields (like the Tech Hospital:
ownership comes from `ABQuantity`; kind from `ThreatSensor=` flag saved in `BuildingTypeClass`, which must be added
to `Serialize` and `crc(...)` at builtype.cpp:1764/1885-1928 so all clients agree on rules; it is a rules key and
therefore identical on all machines anyway).
4.2 Drawing is local-player only (`PlayerPtr`). The cache of "threats this frame" is presentation state (like
`Tech_Heal_Indicator`'s `_cache`, keyed by `Frame`), never serialised, never read by AI. Render can run several times
per tick (`Sync_Delay`), so compute once per `Frame` and reuse.
4.3 Cooldowns and fades use `Frame` (the sim frame counter, deterministic and identical across clients, but only
read) or render-local counters; EVA is audio only. Do not use a `CDTimerClass<FrameTimerClass>` member on a sim
object for the cooldown (sim-side timers are saved/CRC'd); a function-static in the render module is correct.
4.4 Capture effect on sim: the only sim-visible change is `Radar=yes` (minimap), which is local UI state, and the
engineer capture, which is a normal command already synchronised. Engineers capture via existing events.
4.5 Stealth query uses `Is_Unit_Revealed(U, H)` which reads sensed-cell bits (sim data) without modification.
4.6 Replays/spectators and multi-human same-machine: PlayerPtr only. Allied sharing must not look at other
players' *private* state, only at objects owned by allies (already shared).
4.7 Verification: run the existing sync tests (tests/syncrec, tests/desync) and a CRC-compare of the same save with
the feature on/off in a game where the array is captured; GameCRC series must be identical (the feature changes no
sim input). Also run with `Spawner_Frame_Checksum()`; the overlay should not alter the checksum unless the checksum
hashes the composite (it hashes the tactical composite, `Log_Frame_Checksum` gscreen.cpp:92, so lines would change it;
suppress the threat overlay when `Spawner_Frame_Checksum()` is true, as the tooltip already is, gscreen.cpp ~516).

## 5. Data keys

`rules.ini` (CAARAY, next to the existing keys), all optional with the defaults shown:

    [CAARAY]
    ThreatSensor=yes              ; new: enables the behaviour; implies Capturable=yes (like Hospital=yes)
    Radar=yes                     ; existing key: owner gets the minimap (3.5); omit for pure sensor
    ThreatSensorRadius=24         ; cells from the array to the attacker; 0 = map-wide
    ThreatSensorNeedsPower=no
    ThreatSensorSeesCloaked=no
    ThreatSensorShowsMoves=no
    ThreatSensorMaxLines=12
    ThreatSensorEva=yes
    ThreatSensorEvaCooldown=450   ; sim frames (used only as a render-side gate)

`UI.INI` (INGAME section, next to `TargetLineColor`): `ThreatLineColor=255,64,64`, `ThreatLineDashed=yes`,
`ThreatLineThick=yes`, `ThreatLineDropShadow=yes`, `ThreatLineDropShadowColor`. `SUN.INI [Options]`:
`ThreatLines=yes`.

Where to define: the stock `rules.ini` (as Batch 12 did for CAHOSP), not only `YRPARITY.INI`, because the request is
for the stock/unscripted maps. The effect is inert in campaign (3.1), so the shared file is safe. Keep a
`YRPARITY.INI` mirror only if the user wants the radius/power tuned differently in the YR ruleset.
No map changes needed: the 5 stock maps already place `CAARAY` as Neutral.

## 6. Code touch points

| file / function | change |
|---|---|
| builtype.h / builtype.cpp: ctor (~323-360), `Read_INI` (~1236-1285), `Compute_CRC` (~1764), `Serialize` (~1885-1928) | add `IsThreatSensor` and the numeric keys; `IsCaptureable = ... \|\| IsHospital \|\| IsArmory \|\| IsThreatSensor` (line 1238) |
| builtype.cpp `Tech_Name_Flags` (218) | optional `TECHNAME_THREAT_SENSOR` for `CAARAY` so the feature also works for a mod that forgets the key (same idea as CAMACH/ABAN16) |
| building.cpp, new `Threat_Sensor_Count(house)` beside `Tech_Structure_Count` (~11920) | counts owned sensors from `ABQuantity`; plus `Threat_Sensor_Buildings(house, out)` iterating `Buildings` for centres and radii |
| building.cpp `BuildingClass::Captured` (5051) | SP/MP gate is in the capture-permission path (`Can_Capture`/engineer entry: `Mission_Capture`/enter checks near building.cpp:563 where `IsHospital/IsArmory` are tested); local message on capture/loss |
| new `threatsensor.cpp/.h` | `ThreatSensor_Update(Frame)` builds the per-frame list `{attacker id, target id, attacker coord, target coord, cloaked flag}` once per `Frame`; `ThreatSensor_Draw_Lines()`; `ThreatSensor_Draw_Radar(...)`; EVA cooldown state (function-static). Pure reads |
| tactical.cpp foreground pass, near the selected-object action-line loop (2233-2240) | call `ThreatSensor_Draw_Lines()` for `PlayerPtr`; skip when `Spawner_Frame_Checksum()` |
| actionline.cpp / uicontrol.cpp,h | `Threat_Line_Style()` and INI keys; `Draw_Action_Line_Segment` is reused unchanged |
| radar.cpp `RadarClass::Draw_It` (297) | draw pulsing overlay pixels from the cached list when the minimap is up (use `Cell_To_Radar_Pixel`, radar.cpp:1252) |
| techno.cpp `Draw_Insignia` (7634) (optional) | red target bracket on T via a render-only query like `Tech_Heal_Indicator` |
| house.cpp (1585-1615) | none if `Radar=yes` is used; verify that `ActiveBScan` picks up the neutral-captured building (it is built from owned buildings' `Class->IsRadar`, building.cpp:2913/11494) |
| options.cpp (394 pattern) | `ThreatLines` option and gamedlg.cpp checkbox next to Action Lines (optional) |
| audio: voxes list | optional new "enemy approaching" VOX; otherwise reuse (see 3.7) |
| mapscan / docs | `modernization/docs` note; no map edits |

AI note: the AI ignores this feature (render-only). If AI houses should also benefit, that is a separate sim-side
design (use `Greatest_Threat` machinery) and a determinism review; out of scope.

## 7. Effort

| piece | estimate |
|---|---|
| Rules keys, capture gate, ownership count | 0.5 day |
| Threat list builder + per-frame cache | 1 day |
| Line/marker/target rendering with new style, declutter and fade | 1-1.5 days |
| Minimap overlay | 0.5-1 day (radar surface is in its own coordinate space; test with jammed/inactive radar) |
| EVA + cooldown + messages | 0.5 day (+ audio asset if a new line is wanted) |
| UI/INI options, docs | 0.5 day |
| Tests (sections 8, MP sync) | 1-2 days incl. user-run sessions |
| **Total** | about 5-7 engineer-days |

## 8. Risks

1. **Clutter / readability.** Mitigations: line cap, fade, off-by-default move lines, option toggle (YR players already
   ask for a toggle).
2. **Balance.** A forward array with a 24-cell radius is strong in 1v1 on 5 maps; it is also contestable (400 HP,
   capturable, listed in the pre-game map). Tunable radius, and `ThreatSensorNeedsPower=yes`/radius 12 as a mild preset.
3. **Cloak leakage** (3.3). Default hides origin of undetected cloaked units.
4. **SP soft-lock** if capture gating is wrong. Test every SP mission that spawns `CAARAY` (list in section 2)
   with an engineer; capture must follow the map (refused unless the map sets `Capturable=`) and triggers unchanged.
   This happened: the blanket refusal blocked five mission objectives until 2026-11-21 (11.4).
5. **Radar side effects.** `Radar=yes` on an Insignificant, RadarInvisible neutral; `Power_Fraction` coupling means the
   minimap can blink off in low power. If undesired, grant the minimap through a dedicated flag instead of `STRUCTF_RADAR`.
6. **Render-only drift.** Anyone later making the cache feed AI or EVA into sim events breaks determinism; keep the
   module free of non-const sim calls (review rule: `threatsensor.cpp` includes no header that declares a sim mutator it calls).
7. **Performance.** O(Technos) per sim frame, once, only when the player owns a sensor; negligible next to the
   render cost (see `gamespeed_gpu_impact.md`). Lines go through the CPU line drawer now; under the GPU plan they are in the
   "CPU overlay set" until Stage 5/6 (dx12_gpu_plan.md 3.4).
8. **Checksum/replay mode.** Overlay must be suppressed when `Spawner_Frame_Checksum()` (the checksum hashes the composite).

## 9. Test plan

Unit/data (no game run needed): `mapscan.py CAARAY` still shows the 5 MP maps; INI parse test for new keys and
defaults; CRC/serialize round trip of `BuildingTypeClass`.

In game (ask the user before each batch, per the project preference), on Cityscape (2 arrays) and Grassy Knoll:
1. Neutral array: no lines, no radar change, engineer can capture (MP), cannot capture in campaign.
2. Captured: enemy infantry/vehicle/aircraft with TarCom on owner's building -> line + markers + minimap blip; the
   same enemy walking elsewhere -> nothing; ally-owned target -> shown when `ShareAllies=yes`.
3. Radius: unit just inside/outside 24 cells; radius 0 map-wide.
4. Cloaked Stealth Tank attacking: marker only (default), full line with the key on; sensed cells make it visible
   normally (`Is_Unit_Revealed`).
5. Shroud/fog: threat in fog is shown; no new terrain revealed.
6. Loss: array destroyed or recaptured -> effect stops within one frame; message; EVA cooldown works (one cue per window).
7. No radar owner: gains minimap; with `Radar=yes` omitted: no minimap but lines still work.
8. Two humans + AI over LAN/loopback: GameCRC identical with and without the feature; `tests/syncrec`, `tests/desync`; save/load
   with an owned array; Classic 1999 visual mode (lines are plain, no modern-only effects required).
9. Perf: 60-line stress (cap works), frame-time delta under 0.1 ms.

To confirm against sources (web access was partial): exact YR trigger (target-set vs order-given), YR power
requirement, YR default radius numbers and whether the line is drawn to the unit's target or destination, and the
actual EVA line. None changes the architecture; they only change defaults.

## 10. Files read for this plan

rules.ini (CAARAY 6806, CAHOSP 6650, CA0014, sensor array types 4283-4317, GARADR/NARADR), firestrm.ini (art entries),
YRPARITY.INI (Gemini Work copy), builtype.cpp, building.cpp (tech structures 11865-12044, sensor array 10788-10852,
Captured 5051), house.cpp (radar 1585-1615, Attacked 1788), techno.cpp (Draw_Insignia 7634), foot.cpp (Draw_Action_Line
3867), actionline.cpp, tactical.cpp (2233), radar.cpp, cloak.cpp, scenario.cpp (MultiplayerOnly), mapscan.py output.
Web: ModEnc PsychicDetectionRadius, Ares tracker (psychicdetectionradius structures-only), CNCNet Psychic Sensor thread.

## 11. Implemented (2026-11-15)

Before this, only the capture half existed: `CAARAY` was `Capturable=yes` in `rules.ini`, refused in campaign by
`BuildingTypeClass::Is_Captureable_Here` (`TECHNAME_CIVILIAN_ARRAY`), unsellable through `TechBuilding=yes`, and
placed by the random map generator. Capturing it did nothing. No threat sensor code, key or line drawing existed; the
only "threat" display was the HUD edge glow below, which is a different feature.

**Keys** (BuildingType, read in `BuildingTypeClass::Read_Threat_Sensor`):

| key | code default | Definitive `YRPARITY.INI [CAARAY]` |
|---|---|---|
| `ThreatSensor=` | no | yes |
| `ThreatSensorRadius=` (cells from the sensor to the attacker, 0 = whole map) | 24 | 0 |
| `ThreatSensorNeedsPower=` (off while the owner's power is short, or the building is off) | no | no |
| `ThreatSensorSeesCloaked=` | no | no |
| `ThreatSensorApproachRange=` (cells from a destination to the nearest friendly structure, 0 = off; added 2026-11-16, see 11.1) | 0 | 8 |

Since 2026-11-21 these values are on `[CASENSOR]`, the threat-sensor clone of the array; `CAARAY` has none (11.5).

Classic and CnCNet do not load `YRPARITY.INI`, so they are unchanged. The keys are display settings, so they are
not saved or CRC'd; `Load_Game` re-reads them from the active ruleset and mode overlay after `Rulesets::Activate`.
No save format change.

**Behaviour** (`code/threatsensor.cpp`):
- A sensor counts while it is owned by the local player, or in skirmish/multiplayer by a playing house allied both
  ways (not passive, not defeated), is on the map, alive, not being built or sold, not EMP-stunned
  (`StunDuration`), and, with `ThreatSensorNeedsPower=yes`, powered and the owner's `Power_Fraction() >= 1`. In
  campaign only the player's own sensors count, so arrays held by scenario houses allied to the player do nothing.
- A threat is a techno of a house that is not the player, not allied both ways and not passive, whose `TarCom`
  is a living structure of the player or of an allied playing house (allied structures only outside campaign),
  standing within the radius of a counting sensor. Units, infantry, aircraft and armed structures count. Structures
  are included, against plan 3.2, because deployed Nod Artillery (`GAARTY`) and the deployed Tick Tank (`GATICK`)
  are structures while they fire, and they are the usual siege on a base. Move orders are shown by the approach
  rule in 11.1 (plan 3.2 item 3, `ThreatSensorShowsMoves`, in a different form).
- Each threat draws a dotted line (2-pixel dashes) in the attacker's `RemapColorRGB` from its turret coordinate to
  the target's centre, dots marching toward the target every 40 ms, at alpha 208/256, with the user's
  `TargetLine*` thickness and drop shadow from UI.INI. Lines on one structure end up to 80 leptons apart
  (fanned sideways) so several stay separate. Caps: 12 lines, 4 per structure, nearest attacker first.
- Drawn through `Draw_Action_Line_Segment` in the tactical foreground pass, after the observer lines and inside the
  same interface scope: over shroud and fog, under the sidebar and messages, clipped to the tactical view. The GPU
  world view gets the same lines through the overlay line list (`GpuPost_Add_Overlay_Line`), the classic view blends
  them into the composite. `Draw_Action_Line_Segment` gained an `alpha` argument (default 256, existing callers
  unchanged).
- A cloaked attacker the player cannot see (`Visual_Character() == VISUAL_HIDDEN`) or a buried one
  (`!Not_Underground()`) draws no line; its target gets a blinking box (0.4 s) in the attacker's colour, once per
  structure. `ThreatSensorSeesCloaked=yes` on a covering sensor draws the full line instead. Since 2026-11-16 a
  buried attacker under a cell the player's own sensor arrays sense counts as seen (11.1).
- Radar: a cross in the attacker's colour at the attacker and a red/white blinking cross on the target, drawn after
  the beacon blips and put back the next frame the same way (`ThreatSensor_Radar_Process/Draw` in `radar.cpp`).
  `ThreatSensor_Radar_Process` also queues the radar pixel under each mark, because the radar only redraws (and
  so only draws the marks) when a pixel is queued. Only while the player's radar is on; the array does not grant
  radar (plan 3.5 `Radar=yes` not set).
- Nothing for observers (they already see every side's attack lines), defeated players, `Debug_Map`, or checksum
  runs (`Spawner_Frame_Checksum`).
- Cost: sensors and candidate attackers are gathered every 4 game frames (one pass over `Buildings`, and one over
  `Technos` only while a sensor counts), at most 32 candidates kept. Each draw re-checks the candidates against the
  live game (the stored `Technos`/`Buildings` slot must still hold the pointer before it is read), so a line drops
  the frame its attacker dies or retargets, or the sensor is lost. A removal from either list moves every later
  slot, so a draw that finds any stored slot changed gathers again at once instead of waiting for the next
  4-frame scan; without that every line after the removed object went out for up to 3 game frames.
- Feedback: the hover label on the array is the plain name, with "(offline)" after it while the owner's array is
  not counting (the sentences it first carried were removed; see `changes_from_opents.md`). On capture the local player gets the message "Threat sensor
  online: enemy attacks on your structures are shown."; losing it by capture gives "Threat sensor lost." The EVA
  line stays the generic `VOX_BUILDING_CAPTURED` until a `VOX_ARRAY_CAPTURED` recording exists.
- Not done from the plan: EVA "enemy approaching" cue (no voice line exists; plan 3.7 allows silence), the
  `[Options] ThreatLines` toggle and UI.INI `ThreatLine*` style keys (no options row requested; lines use the target
  line style with the attacker's colour), the attacker diamond marker, fade-out after a threat ends, minimap grant.

Simulation: none. Every function reads game state only, uses the wall clock only for the dash and blink phase, and
writes only its own render-side lists. Nothing is saved, sent or read by the AI.

Files: `code/threatsensor.cpp`, `code/threatsensor.h` (new); `code/builtype.h`, `code/builtype.cpp` (fields,
`Read_Threat_Sensor`); `code/saveload.cpp` (re-read on load); `code/actionline.h`, `code/actionline.cpp` (alpha);
`code/tactical.cpp` (draw call); `code/radar.cpp` (radar marks); `code/building.cpp` (`Captured` notice);
`code/display.cpp` (tooltip); `C:\Westwood\SUN\YRPARITY.INI` (`[CAARAY]`); manual record
`manual/changes/civilian-array-threat-sensor.md`.

Check in game: skirmish on Grassy Knoll, Drawbridges, Cityscape, Grand Canyon or Casey's Canyon (they place a
Civilian Array) on the Definitive ruleset. Hover the array: the label is its name, with "(offline)" if it has no power. Capture it with an
Engineer: the message appears. When an AI wave attacks a structure, dotted lines in the AI's colour run from each
attacker to the structure, including attackers under shroud, and the radar shows crosses at both ends. Lose the
array (destroyed or recaptured): the lines stop at once.

### 11.1 Approaches (2026-11-16, b39-sensor-approach; built, not run)

Request: "Sensor array needs to have a detection range for APCs", explained as "if you're sending units in the
general range of your own structures". A transport never targets a structure, so an APC on its way into the base
showed nothing.

- Rule: with `ThreatSensorApproachRange=` above 0 on a counting sensor, an enemy unit, soldier or aircraft (not in
  limbo, of a hostile house as for attacks) whose `FootClass::NavCom` lies within that many cells of the centre of
  any living structure of the player or of a mutually allied playing house (outside campaign) is an approach,
  provided the mover itself stands inside a counting sensor's radius. The range used is the largest
  `ThreatSensorApproachRange` of the sensors covering the mover. Structures with `InvisibleInGame=yes` are
  ignored; walls are overlays in TS and never count. The deployed form of a vehicle
  (`BuildingTypeClass::Is_Mobile_Deployer`: deployed artillery, Juggernaut, Tick Tank, Mobile Sensor Array, stealth
  generator, ICBM launcher, Core Defender, and the deployed Limpet Drone mine) is not counted either (review):
  artillery deployed outside the enemy base, or a mine on a road, would otherwise turn the traffic around it into
  approaches. Attacks on those still draw attack lines.
- Destination (review): the far end of the mover's planned route, `RouteQueue`'s last entry when there is one,
  else `NavCom`, which is what the game's own order line uses (`FootClass::Draw_Action_Line`). Only subterranean
  units plan routes (`UnitClass::Plan_Route`): a Subterranean APC that starts on ground it cannot burrow through
  (its own base's pavement) or is sent onto such ground gets a first leg to the nearest burrowable cell as
  `NavCom`, with the ordered cell queued behind it. Reading `NavCom` alone showed nothing until that first leg
  ended.
- Who counts: every enemy mover, following the user's "sending units". The Subterranean APC keeps its `NavCom`
  through the whole dig, tunnel and ascent (`TunnelLocomotionClass` clears it only on emerging or abort), so it is
  shown under ground. The amphibious APC is an ordinary mover. A loaded transport and a carrier (Carryall, dropship)
  stand for their load, since passengers and carried vehicles are in limbo; an empty one shows the same. AI teams
  set each member's `NavCom` to the team's destination or a cell beside it (`TeamClass`, `Assign_Destination`),
  so a wave sent at the base shows before any member picks a target. An Engineer sent to capture a structure has that structure as `NavCom` and shows too. A mover that
  also attacks a structure shows only its attack line.
- Default 8 cells: it matches the GDI RPG tower's range (`RPGTower` Range=8; the Vulcan tower is 6, the Obelisk
  10.5), so a destination counts when it lies about where the base's own guns would reach, which is where a
  Subterranean APC surfaces or an APC unloads to strike. A larger value starts to catch ordinary traffic between
  bases on the small two-player maps, where bases sit 30-40 cells apart. It is measured to structure centres, so
  from the edge of a large structure it is one or two cells less.
- Look: a one-pixel line (target-line style without the thick option, drop shadow as the user's style) of 4-pixel
  dashes with 4-pixel gaps, alpha 160/256, marching every 80 ms, from the mover's centre to its destination, against
  the attack line's 2-pixel dots at alpha 208 every 40 ms. With the default UI.INI (`TargetLineThick=no`) the attack
  line is one pixel wide too, so the two differ by dash length, brightness, march speed, the end squares (1 pixel
  against 3) and the diamond, not by width. A small diamond (96 leptons, about 18 by 9 pixels) in the mover's
  colour marks the destination, once per cell. Lines to one cell fan apart as for attacks. On the radar: a dot in
  the owner's colour on the mover and a small x on the destination (attacks keep their + crosses).
- Caps: attacks first, up to 12 (4 per structure) as before; approaches fill the slots left up to 16 in all, at
  most 3 to one destination cell, nearest to their destination first. Up to 32 approach candidates are kept per
  scan, separate from the 32 attack candidates.
- Hidden movers: a cloaked mover the player cannot see (`Visual_Character() == VISUAL_HIDDEN`) or a buried one
  draws no line and no mark at its position; the destination diamond blinks (0.4 s), and only while every mover
  to that cell is hidden. The unit itself is never drawn. `ThreatSensorSeesCloaked=yes` on a covering sensor draws
  the full line.
- What the original sensor units reveal: a deployed Mobile Sensor Array (`SensorArray=yes`,
  `CloakRadiusInCells=25`) marks every cell in its radius as sensed by its owner
  (`BuildingClass::Enable_Sensor_Array`). In a sensed cell a cloaked unit is drawn shadowy
  (`Is_Cloak_Visible_To_Local_Player` via `Is_Sensed_By_Player`), so `Visual_Character()` is no longer
  `VISUAL_HIDDEN` and the sensor already drew its line. A buried unit in a sensed cell gets its selection box and
  health bar drawn (`TechnoClass::Draw_Post_Render`) and a subterranean radar blip (`Is_Radar_Visible`). The
  sensor did not follow that for buried units; it now does, for attacks and approaches alike: a buried unit
  counts as hidden only when its cell is not sensed by the player (`Is_Sensed_By_Player`). Allies' sensor arrays
  do not count, as in the game.
- Message on capture, when the range is above 0: "Threat sensor online: enemy attacks on your structures and units
  sent toward them are shown." The hover label is unchanged (name, "(offline)").
- Files: `code/threatsensor.cpp` (`Is_Hostile_House`, `Ordered_Destination`, `Near_Player_Structure`,
  `Concealed_From_Player`, `Sensor_Cover`, `Scan`, `Gathered_Slots_Moved`, `Collect_Threats`, `Draw_Diamond`,
  `Draw_Approach`, `Threat_End_Coord`, `ThreatSensor_Draw_Lines`, the radar functions, `ThreatSensor_Note_Capture`),
  `code/threatsensor.h` (comment), `code/builtype.h`/`.cpp` (`ThreatSensorApproachRange`, constructor,
  `Read_Threat_Sensor`), `code/saveload.cpp` (reset before the re-read on load), `YRPARITY.INI [CAARAY]`.
- Simulation: none. Reads `NavCom`, positions, cloak and sensed-cell state of other houses' objects on the local
  machine only, writes only the module's render lists; nothing saved, sent or read by the AI.
- Limits: a waypoint path (`NavQueue`) shows when its leg into the base is the current one. An enemy harvester
  sent to a Tiberium field within range of a structure shows like any other unit. A unit sent toward one of the player's units outside the base shows only if that unit
  stands within range of a structure. Structures are re-gathered every 4 game frames, so a structure that just
  died can keep an approach shown for up to 4 frames. In campaign a non-passive civilian house hostile to the
  player would show its wandering units near the base; campaign arrays are rare (the player must own one).

### 11.2 The Mobile Sensor Array as a second threat sensor (not switched on; the user decides)

`ThreatSensor=yes` under `[GADPSA]` and `[NADPSA]` in `YRPARITY.INI` (no code change) would make each deployed
Mobile Sensor Array a threat sensor for its owner. What would change:

- Every match, not just the 5 maps with a Civilian Array: GDI and, in this project, Nod build the unit, so the
  attack and approach display becomes a normal part of play for any player who deploys one.
- Reach: `ThreatSensorRadius` falls back to the code default 24 unless set; `ThreatSensorRadius=25` would match its
  cloak-detection circle (`CloakRadiusInCells=25`, the green radial indicator). Only enemies standing inside that
  circle are shown, attacks and, with `ThreatSensorApproachRange=8` also set, approaches. Inside the circle cloaked
  and buried units are already sensed, so they get full lines; `ThreatSensorSeesCloaked` makes no difference there.
- Power: it uses `Power=0` and its cloak detection runs only while `Is_Powered_On()`. The threat display ignores
  power unless `ThreatSensorNeedsPower=yes` is set, which would also switch it off whenever its owner is low on
  power, unlike its cloak detection.
- Only while deployed: the mobile unit (`LPST`/`NLPST`) is not a building, so it shows nothing while driving; undeploying
  drops the lines at once.
- Hover label: the owner sees "Deployed Sensor Array (offline)" while it is not counting (being deployed or sold,
  EMP-stunned, or short of power with `NeedsPower=yes`). If an enemy captured one, the capture messages would show.
- The computer player sees nothing; the display stays local.
- Several arrays: the sensor list holds up to 16 counting sensors; the union of their circles counts.

### 11.3 The Threat Rating Node (2026-11-16, b40-threat-rating-node; built, not run)

Request: "Re-enable threat rating node with the same functionalities. If a spy infiltrates the structure, it is
permanently disabled for the duration of the game for that player. If the structure holding it is destroyed, same
thing happens, you can't rebuilt it. Single time build item that grays out."

What survives of it: `[GAPLUG1]` in the stock `rules.ini` ("OBSOLETE Upgrade No. 1 for GDI radar": Name=Threat
Rating Node, Image=GAPLUG_D, Prerequisite=GAPLUG, TechLevel=-1, Owner=GDI, Cost=500, Power=-20,
PowersUpBuilding=gaplug, PowersUpToLevel=-1, IsThreatRatingNode=true, no AIBuildThis), listed in [BuildingTypes].
Art `[GAPLUG_D]` (Cameo=RAD1ICON, 15-frame loop), shared with the Firestorm Drop Pod Node (`GAPLUG4`,
`firestrm.ini`). No voice line or string beyond the rules name. Its engine effect (`IsThreatRatingNodeActive`,
careful per-type targeting in `TechnoClass` threat evaluation) is already on for every house, so it did nothing.
It was a plug on the GDI Upgrade Center (`GAPLUG`, Upgrades=2), like Seeker Control, the Ion Cannon Uplink and the
Drop Pod Node. Nod has no structure that takes plugs, so the node stays GDI only.

Form: the original plug, with the threat sensor of the Civilian Array. `YRPARITY.INI [GAPLUG1]`:

| key | value | source |
|---|---|---|
| `TechLevel=` | 10 | proposal (original -1): the Upgrade Center and its other plugs are 10 |
| `ThreatNode=` | yes | new key, code default no |
| `AIBuildThis=` | no | as the original (it had none) |
| `ThreatSensor=`, `ThreatSensorRadius=`, `ThreatSensorSeesCloaked=`, `ThreatSensorApproachRange=` | yes, 0, no, 8 | the Civilian Array's values |
| `ThreatSensorNeedsPower=` | yes | the plug draws power (original Power=-20) |
| Cost, Power, Prerequisite, Owner, Image | 500, -20, GAPLUG, GDI, GAPLUG_D | original, unchanged |

`ThreatNode=` is read only while the Definitive ruleset is active (`BuildingTypeClass::Read_INI`), so a later
Classic or CnCNet match in the same session does not keep it. It is saved and in the type CRC from save format
`0x000219`.

Behaviour:
- The sensor test (`Sensor_Type` in `threatsensor.cpp`) accepts a structure that holds its owner's working node.
  Lines, approach rule, radar marks, caps and visibility rules are the Civilian Array's; the distance is measured
  from the Upgrade Center. It works while the Upgrade Center is on the map, alive, not being built or sold, not
  EMP-stunned, powered and its owner's power is not short. The hover label on the Upgrade Center is its name, plus
  "(offline)" for the owner while the node is offline.
- Once per match: placing the plug sets the house's `IsThreatNodeBuilt` and records the Upgrade Center's ID as
  `ThreatNodeHost`. From then `HouseClass::Can_Build` answers -1 for the type, before any other check, so the
  production event is refused in the simulation (`Who_Can_Build_Me` needs above 0), queued copies are dropped, and
  `Is_Build_Limited` also refuses a second one queued while the first is in production.
- Lost for good (`HouseClass::Threat_Node_Lost`, `IsThreatNodeLost`): an enemy (non-allied) spy entering the
  Upgrade Center (`BuildingClass::Spied_By`; the spy's other effects apply as before and the dead plug stays on the
  Upgrade Center, still using its slot and its 20 power); the Upgrade Center destroyed or sold
  (`BuildingClass::Limbo`); captured (`BuildingClass::Captured`, so the captor never gets the node); or the plug sold
  off it (`BuildingClass::Remove_Upgrade`). The owner reads "Threat Rating Node disabled by a spy." or "Threat
  Rating Node lost." in the message list. No announcer line exists for it.
- Sidebar: the card stays, darkened, with "Built" (classic sidebar) or the badge "BUILT" (v2 HUD), and "Lost" /
  "LOST" once lost. A click plays the scold sound and sends nothing.
- The computer does not build it (`AIBuildThis=no`; `Make_Base_Nodes` and the Firestorm plug pick skip it), and
  sees nothing from it.
- Campaign: available only in a mission whose tech level and Upgrade Center allow it; only the player's own node
  counts there.

Simulation: `HouseClass::IsThreatNodeBuilt`, `IsThreatNodeLost`, `ThreatNodeHost` are set only in simulation code
(placement, spy entry, limbo, capture, upgrade removal), saved from `0x000219` and in the house CRC.
`BuildingTypeClass::IsThreatNode` is a rules value, saved and CRC'd. The build refusal reads only those. The display
side reads them and writes nothing.

Limits: the node uses one of the Upgrade Center's two slots, against Seeker Control, the Ion Cannon Uplink and the
Drop Pod Node. Its plug image and cameo are the Drop Pod Node's; only the name tells them apart. A spied node stays
plugged in and keeps drawing power until sold off. After the Upgrade Center is gone the card stays only while a
construction yard is up, as for any structure card.

### 11.4 Capture in campaign missions follows the map (2026-11-21, ll22-tv-station; not built, not run)

The user: Nod mission 2's TV station could not be captured, so the mission could not be won. The TV station is a
`CAARAY` renamed by the map. `BuildingTypeClass::Is_Captureable_Here` refused every Civilian Array in a campaign
mission, whatever the map said. The original rules.ini has no `Capturable=` on `CAARAY` (so no), and the missions
that need the capture set it in their own rules.

| Map | Array owner | Map `[CAARAY] Capturable=` | Use |
|---|---|---|---|
| NOD2A Retaliation | Neutral | true | Objective 1: capture the TV station (win trigger on "entered by Nod") |
| FSGDI04 In the Box | Nod (3) | true | Fence technicians (`TRATOS`, `Infiltrate=yes`) capture the fence command stations |
| FSGDI09 Core of the Problem | Cabal (3) | true | Objective 2: capture the 3 control stations |
| FSNOD07 Determined Retribution | Cabal1 | true | Objective 2: capture the command station |
| FSNOD09 Core of the Problem | Cabal (3) | true | Objective 2: capture the 3 control stations |
| GDI3B Secure the Region | Nod2 (2) | true | Optional: each capture brings reinforcements |
| FSNOD05 Escape from CABAL | Nod2 (allied) | yes | Engineer repairs it (allied, so the refusal never applied) |
| GDI5A, FSGDI02, FSGDI08, FSNOD02, FSNOD03, FSNOD04 | various | none | Destroy objective or prop: not capturable, as before |

GDI6A sets `Capturable=yes` but places no array.

Now: in a campaign mission (`Session.Type == GAME_NORMAL`) `Read_Scenario_INI` calls
`BuildingTypeClass::Reset_Mission_Capture` after `Rule->Initialize` and before the map's rules are added. It sets the
Civilian Array's `IsCaptureable` to the original rules' no, so the map (and a loose `<mission>.INI`) decide, as in the
original game. `Is_Captureable_Here` returns `IsCaptureable` with no campaign exception. Skirmish and multiplayer keep
the Definitive `Capturable=yes` from rules.ini. Loading a campaign save re-reads the value from the mission's map
(`Reread_Mission_Capture`), because saves made before this hold the array capturable in every mission.

`IsCaptureable` is an existing saved and CRC'd type field; the change reads only the session type and the mission's
own files, so the campaign stays deterministic. No new save format value or event.

Kept as it is: once the player holds a captured array in a mission it is the player's threat sensor ("Threat sensor
online" message, attack lines), as `Is_Friendly_Player_House` already allows in the campaign; the capture voice is
the Civilian Array's line. The tech flag shows on an array a mission makes capturable. (Superseded 2026-11-21: the
threat sensor and the capture voice moved to the clone `CASENSOR`; a campaign array is a plain building. See 11.5.)

Other capture objectives were checked (map triggers "entered by" on a structure, and the Definitive data for each
type): nothing else refuses a capture. `CA0004` (GDI3B train station) and `CITY15` (NOD6C) are garrisonable under
Definitive, but engineers are not occupiers, so they still capture them.

### 11.5 The threat-sensor array is its own type (2026-11-21, mm22-array-clone; not built, not run)

The user, asked whether a captured campaign array should stay a threat sensor with the array capture voice:
"Possible to clone the structure to remove the functional overlap?" The threat sensor, the tech capture rules and
the voice now belong to a clone; the original type is the original game's again.

| | `CAARAY` (original) | `CASENSOR` (clone) |
|---|---|---|
| Defined in | `rules.ini` | `YRPARITY.INI` (`[BuildingTypes] 903=CASENSOR`) |
| Art, name, stats | original | `Image=CAARAY`, `Name=Civilian Array`, the same stats |
| `Capturable=` | no (only a campaign map's own key makes it yes) | yes |
| `TechBuilding=`, `Unsellable=` | no | yes |
| `ThreatSensor=` and its keys | none | yes, radius 0, approach 8, as the array had |
| Capture line | "Building captured" | Civilian Array captured (`VOX_ARRAY_CAPTURED`) |
| Tech flag | only while capturable in the mission | always |
| Placed by | the campaign maps; nothing else | the map generator; any skirmish or multiplayer map's `CAARAY` |

`rules.ini [CAARAY]` writes `Capturable=no`, `Unsellable=no` and `TechBuilding=no` out at their original values. Types
are not rebuilt between matches and a key a section omits keeps its last value, so a campaign map's
`[CAARAY] Capturable=true` (or FSNOD05's `Unsellable=yes`) would otherwise stay on the type into the next match, and
in a multiplayer match the type CRC of a player who played that mission would differ.

Placement: `BuildingClass::Read_INI` passes each `[Structures]` type through `BuildingTypeClass::Scenario_Placed_Type`.
When `Session.Type` is not `GAME_NORMAL` and the entry names `CAARAY`, it returns `CASENSOR` if the type list has it;
otherwise the type as named. The stock maps that place an array are Casey's Canyon, Grand Canyon and Grassy Knoll
(TS) and Cityscape (two) and Drawbridges (Firestorm); none has a `[CAARAY]` rules section or a tag on it. The
substitution reads only the session type and the type list, which every peer has the same, so every peer creates the
same type at the same place. The map generator needs no change: its pool is the capturable tech types, which is now
`CASENSOR` and not `CAARAY`.

Code: `TECHNAME_CIVILIAN_ARRAY` (builtype.h) now names `CASENSOR`, so the capture line (`Tech_Capture_Line`), the map
generator's standalone array role (mapgen.cpp `Generate_Tech_Structures`) and the computer's tech capture pick
(aiopportunity.cpp `Is_Tech`) follow the clone. `BuildingTypeClass::Is_Original_Civilian_Array` names `CAARAY` for
the campaign rule (`Reset_Mission_Capture`, `Reread_Mission_Capture`) and the tech flag (`Tech_Flag_Type`,
`Tech_Flag_Owned`). threatsensor.cpp needed nothing: it follows `ThreatSensor=` (the sensor, the ion storm
offline rule, the "(offline)" label, the "Threat sensor online/lost" messages).

Saves: no save format value. A save holds its own type list. A skirmish or multiplayer save made before this has no
`CASENSOR`; its arrays are `CAARAY` and keep their saved capture state, but on load the threat sensor keys are read
from the rules (as for every save), so those arrays show no threat lines, and they speak the generic tech capture line.
A campaign save keeps its saved `TechBuilding=yes` and `Unsellable=yes` on `CAARAY` until the next mission.

## Related, implemented: directional threat indicator (code/battleoverlay.cpp)

Separate from the sensor plan above. An amber-to-red glow on the edge of the tactical view points toward a threat that is off the view. It draws only while `Map.Is_Radar_Active()` is true (the same call the v2 HUD uses for the radar pane), never for observers, defeated players or checksum runs. Threats are: an own object damaged by an enemy (`TechnoClass::Take_Damage`), the radar's base-attacked, harvester-attacked, combat and enemy-sensed alerts, and visible enemy units within 8 to 16 cells of an own building (rescanned every 15 frames; neutral and passive houses and allies are ignored). Full strength for 1.5 s after the last event, gone at 5 s, pulsing as described under Pulse below, band 5 percent of the shorter view side, sharp scanlines. In the GPU world view the lit rows go to the overlay quad list (drawn with the interface, after weather and grade); otherwise they are blended into the composite. Debug log lines: `Threat indicator: new threat at cell X,Y strength S` and `Threat indicator: glow on/off (gpu=N)`.

### Pulse (2026-11-20, UI12)

The user: "HUD threat overlay needs to pulse to call player's attention." The glow no longer pulses all the time. Each threat (`Threat_Pulse`):

- New, for 2.4 s after it first appears: four quick beats (0.6 s each, between 0.20 and 1 of its strength), starting at the peak.
- Acute: an attack or radar alert (strength 0.85 or more) renewed within the last 1.5 s: one beat a second between 0.45 and 1, handing over from the quick beats at a peak.
- Otherwise (an enemy contact, or a threat that has gone quiet and is fading): steady at 0.70.
- Reduce flashes (Accessibility) on: new and acute threats swell slowly instead (2.4 s, between 0.75 and 1); calm ones as above.

The beat runs on wall-clock time and is drawn only; nothing in the simulation reads it.
