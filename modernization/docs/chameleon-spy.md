# Chameleon Spy: RA2-style infiltration

The Chameleon Spy (`CHAMSPY`, Nod, defined in `rules.ini`; `Agent=yes`, `Infiltrate=yes`, `Cloakable=yes`, needs
`NAHAND` and `NATECH`, 700 credits, cameo `CHAMICON`, shared with the Mutant Hijacker) infiltrates enemy structures the
way Red Alert 2 spies do, without the technology theft and without a veterancy grant. Any `Agent=yes` infantry type gets
the same effects.

## Training

`rules.ini` ships the spy at `TechLevel=-1`, so no house can train it in the original game; it appears only where a map
places it. `YRPARITY.INI` sets `[CHAMSPY] TechLevel=6`, the Tech
Center's level, so under the Definitive rules a Nod player with a Hand of Nod and a Tech Center trains it, with or
without Firestorm. In the campaign it appears in the Nod sidebar once a mission allows tech level 6 and the Tech Center
stands. Classic and CnCNet keep `TechLevel=-1`.

## What it already did (all rulesets)

- Order: with the spy selected, the cursor over a non-allied `Capturable=yes` structure becomes the enter/capture
  cursor (`InfantryClass::What_Action`); the attack order becomes `MISSION_CAPTURE` (`Do_MISSION_ATTACK`).
- On reaching the structure's cell (`InfantryClass::Per_Cell_Process`), EVA says "Building infiltrated" to the spy's
  owner, `BuildingClass::Spied_By` records the spy's house in the structure's `SpiedBy` mask, and the spy is deleted.
- A spied structure shows its status text when selected (power output/drain on a power plant) and a spied factory
  draws the cameo of what it is building. A spied radar shares the owner's vision with the spy's house.
- Only `Capturable=yes` structures can be targeted. In the stock rules that covers the main base buildings
  (construction yards, power plants, refineries, silos, barracks, factories, radars, helipads, tech centres,
  Temple of Nod, missile silo) but not walls, gates or base defences.

## What `SpyEffects=yes` adds

| Structure infiltrated | Effect |
| --- | --- |
| Any | The spy's allies see the intelligence too. Selecting the structure lists, below it: the factory's product and percent done, the owner's credits (refinery or silo), each super weapon's charge time or "Ready", and any blackout still running. |
| `Radar=yes` | The owner's radar goes offline for `SpyRadarBlackout` frames. The spy's house stops sharing the owner's vision once the owner has no infiltrated radar left: selling the radar or losing it to a capture ends it, and the captor's vision is not shared either. Under the original rules the vision of the first owner outlasts the sale or capture. |
| `Power` above 0 | The owner's power output is zero for `SpyPowerBlackout` frames: powered defences and structures go down as in low power, the radar drops, production slows. |
| `Refinery=yes` or `Storage` above 0 | `SpyMoneyStealPercent` of the owner's credits plus stored Tiberium value moves to the spy's house, at most `SpyMoneyStealMax`. |

The owner also hears EVA: the radar line (`VOX_SPY_RADAR_OFFLINE`), the power line (`VOX_SPY_POWER_SABOTAGED`) or the
theft line (`VOX_SPY_FUNDS_STOLEN`), checked in that order; "Building infiltrated" when that voice is not installed or
the structure gave nothing up. The spy's owner hears "Building infiltrated" in every ruleset. A second infiltration extends a running
blackout, never shortens it.
The theft does not count toward the owner's credits-spent score. No technology steal, no veterancy.

## Upgrade Center: the Ion Cannon hijack (Definitive)

A spy of a house not allied with the owner that infiltrates an Upgrade Center hijacks its Ion Cannon in secret
(o20-sim, 2026-11-20, user item P11). The owner hears and sees nothing: no EVA line, no message. The next time the
owner fires an Ion Cannon, by the sidebar or as a computer, the blast strikes the middle of that Upgrade Center,
wherever it was aimed. That uses the hijack up. It also ends when the structure changes owner (capture or any other
change); a sold or destroyed Upgrade Center takes it with it. The hijack does not wait for the uplink: a spy in an
Upgrade Center without one still turns the owner's next Ion Cannon on it. With several hijacked Upgrade Centers, each
shot takes the first in the building list. The spy's owner hears "Building infiltrated" as for any structure, and
the infiltration gives the usual intelligence.

- Which structures: `BuildingClass::Is_Ion_Host`, a building whose type, or a plug that powers it up
  (`PowersUpBuilding`), grants a super weapon of the Ion Cannon kind (`GAPLUG` through `GAPLUG3`). `GAPLUG` is
  `Capturable=yes`, so the spy can enter it.
- Code: `RuleGate::Spy_Ion_Hijack()` (`Rulesets::Is_Definitive()`); `BuildingClass::Spied_By` sets
  `BuildingClass::IsIonHijacked`; `BuildingClass::Captured` clears it; `SuperClass::Place` (`Ion_Hijack_Strike` in
  super.cpp) moves the strike and clears it; `InfantryClass::Per_Cell_Process` skips the owner's voice. Saved from
  save format 0x00022B and in the building CRC when set. Classic and CnCNet never set it.
- A Threat Rating Node on the same Upgrade Center is still disabled by the spy, and that tells its owner "Threat
  Rating Node disabled by a spy." as before.

## Rules keys (`[General]`)

| Key | Code default | Definitive (`YRPARITY.INI`) |
| --- | --- | --- |
| `SpyEffects` | `no` | `yes` |
| `SpyRadarBlackout` | 675 frames (45 game seconds) | 675 |
| `SpyPowerBlackout` | 450 frames (30 game seconds) | 450 |
| `SpyMoneyStealPercent` | 50% | 50% |
| `SpyMoneyStealMax` | 5000 credits (0 = no limit) | 5000 |

Write the percentage with `%` (`50%` or `0.5`). Classic and CnCNet never set `SpyEffects`, and `RulesClass::Initialize`
resets it to `no` for any non-Definitive match, so the spy keeps its original behaviour there. The campaign always
runs on the Definitive rules, so campaign spies use the new effects.

## Counters

The spy is cloaked and unarmed, and dogs do not exist in this game. It is revealed by sensor structures and units
(`Sensors=yes`: radars, towers, the Temple of Nod, Firestorm defences), the sensor array (`SensorArray=yes`) and an IFV
carrying a spy or similar infantry (Recon Sensor turret). Once seen, any armed unit kills it (120 hit points, no armour).
The AI's base defence responds to it like any other intruder it can see. No AI team or task force lists the spy, so
the computer never trains one; a map-placed spy the computer owns hunts `Capturable` structures through the same logic
as its engineers.

## Implementation

- `RulesClass`: `SpyEffects`, `SpyRadarBlackout`, `SpyPowerBlackout`, `SpyMoneyStealPercent` (integer percent),
  `SpyMoneyStealMax`; read in `General()`, saved from save format `0x00020E`.
- `HouseClass`: `SpyRadarBlackoutEnd` and `SpyPowerBlackoutEnd` (game frame the blackout ends, 0 = none), saved and in
  the house CRC. `Spy_Blackout()` starts one; `HouseClass::AI` clears an expired one and requests a power or radar
  recalculation. `Recalc_Power_Drain` zeroes `Power` during a power blackout; `Recalc_Radar_Availability` keeps the
  radar off during a radar blackout.
- `BuildingClass::Spied_By` applies the blackout and the theft (integer arithmetic) and returns the credits stolen.
  `BuildingClass::Is_Spied_By_Player` (presentation only) adds the allies. The intel lines are drawn by
  `Draw_Spy_Intel` in `building.cpp`, under the selected structure, presentation only.
- `SpiedBy` and `HouseClass::RadarSpied` are bit masks over the house index (`HeapID`), in every ruleset. They were
  keyed by side, so in a match with two houses of one side a spy's intelligence and radar vision also went to every
  other house of that side. A skirmish save from before this change that holds a spied structure reads its bits
  as house indices.
- With `SpyEffects`, `BuildingClass::Limbo` (a sale) and `BuildingClass::Captured` rebuild `RadarSpied` for the houses
  involved from the infiltrated radars each still owns (`Recalc_Radar_Spied` in `building.cpp`). Without it the mask is
  only rebuilt when an infiltrated radar is destroyed or captured by the spy's own house, as in the original.
- With `SpyEffects`, a change of owner (`BuildingClass::Captured`: an engineer capture or any other owner change)
  clears the structure's whole `SpiedBy` mask, so every spy's access ends: no intelligence text, no factory cameo,
  and for a radar no shared vision of the old or the new owner. Blackouts already running on the old owner keep their
  timers. Without it the structure keeps its bits and only the captor's own bit is cleared, as in the original, so the
  spy's house reads the new owner's intelligence there.
- A spy forced (Ctrl) into an own or allied structure is spent for nothing: the mask bit is set, no effect applies.
- The blackout and theft apply only to a house that is not allied with the spy's. The spy's house receives what the
  owner actually lost, so nothing changes hands when the owner's money cannot be spent.
- Determinism: the effects run inside the simulation step where the spy enters the cell, read only rules, the
  houses' synced state and `Frame`, and use no random numbers. Blackout ends are frame numbers, saved and CRC'd.
