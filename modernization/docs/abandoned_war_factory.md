# Abandoned War Factory

`CAOLDWF` is a ruined Tiberian Dawn weapons factory that works as a tech structure under the
Definitive rules. An engineer captures it; its holder builds eight First Tiberium War vehicles
there and at no other factory. Design and survey: `_triage/spec-abandoned-war-factory.md`.
Engine version 0.2.7.

## The structure

- Rules in `C:/Westwood/SUN/YRPARITY.INI` (`[BuildingTypes] 902=CAOLDWF`, section `[CAOLDWF]`).
  `GAOLDCC3` (the scenery "Old Weapons Factory") and every shipped map are unchanged.
- Look: `Image=GAOLDCC3`, so it reads the `[GAOLDCC3]` art section (2x2, `NewTheater=yes`):
  `GTOLDCC3.SHP` in temperate, `GAOLDCC3.SHP` in snow, the only two theaters. The art is
  remappable, so the house-colour bands show the holder. The ruin has no damaged frames.
- Keys: `Name=Abandoned War Factory`, `Owner=Neutral`, `TechLevel=-1`, `Factory=UnitType`,
  `Capturable=yes`, `TechBuilding=yes`, `Unsellable=yes`, `Strength=800`, `Armor=heavy`,
  `Sight=4`, `Power=0`, `Insignificant=yes`, `Nominal=yes`, `RadarInvisible=yes`, `BaseNormal=no`
  (so it does not extend its holder's build area),
  `Points=5`, `ThreatPosed=0`, `CanBeOccupied=no`, the usual explosion, debris and smoke keys.
- `TechBuilding=yes` gives what the Hospital and Armory have: repairable, never sellable, and the
  tech structure captured, lost and under attack announcements through the generic tech lines.
- Hover label: the name only.

## How production works

- Only there: the factory and the eight vehicles are `Owner=Neutral`.
  `ObjectTypeClass::Who_Can_Build_Me` pairs a factory with a unit only when their `Owner=` bits
  overlap, and no other unit or factory in the rules names Neutral. So GDI and Nod war factories
  cannot build the roster and `CAOLDWF` cannot build a Tiberian Sun vehicle. Both sides build the
  same roster, because nothing compares a unit's owners with the player's side.
- Each vehicle has `Prerequisite=CAOLDWF`: the cameos appear while the player holds one and leave
  the sidebar when the last one is lost. Vehicles already built stay.
- Exit: `Factory=UnitType` without `WeaponsFactory`, so the vehicle takes the generic unit-factory
  exit in `BuildingClass::Exit_Object`. It appears on the footprint cell beside the first free
  exit cell, facing out, and drives onto that cell. For a 2x2 the first exits are the two cells in
  front of the +Y face, which is the bay mouth in this art. If both are blocked, the next free
  cell on a side or the back is used. No door, bay-floor layer or drive-out track.
- After the exit cell a player's vehicle drives on: to the rally point when one is set on the
  structure, otherwise to a clear cell about two cells further out, so the ring of exit cells stays
  free for the next vehicle (`BuildingClass::Exit_Object`, `RuleGate::Generic_Exit_Moves_On`).
  If every exit cell is still blocked when a vehicle finishes, it is refunded, as at any factory.
- Lost, captured or destroyed while a vehicle is in production: the stock factory check
  (`HouseClass::Update_Factories`) abandons the order and refunds what was spent, and drops queued
  roster vehicles, as for any lost war factory. If the next queued vehicle needed the lost factory
  too, the queue is pruned and then restarts with the first vehicle that can still be built
  (`HouseClass::Update_Factories`, `RuleGate::Restart_Pruned_Queue`).
- Two held: either builds; the primary one is used first. One vehicle production line per house
  is shared with the player's own war factories, as for any second war factory.
  `MultipleFactory=0` in the rules, so holding it does not speed up vehicle production.
- Primary choice: marking it primary clears the mark only on the house's other Abandoned War
  Factories, and marking a war factory primary clears it only on war factories
  (`BuildingClass::Toggle_Primary`, `RuleGate::Primary_Per_Roster`). Tiberian Sun vehicles go to a
  GDI or Nod war factory, because the owner test skips `CAOLDWF`.
- A player with no war factory of their own builds the roster at it normally.
- Computer players build nothing there. A computer can come to hold it (its engineers capture
  enemy capturable buildings, it takes over a player who left, or a map gives it one), and it keeps
  the ruin, since tech structures are not sold on capture. Its factory logic skips tech structures,
  and the ruin does not count as a factory when the computer decides it has lost its base
  (`BuildingClass::Factory_AI`, `HouseClass::Check_Fire_Sale`, `AIFix::Tech_Factories_Idle`).

## Roster

All: `Owner=Neutral`, `Prerequisite=CAOLDWF`, `AllowedToStartInMultiplayer=no`, `CrateGoodie=no`,
`Crewed=yes`, drive locomotor, `Weight=3.5`, the stock generic vehicle voices. Each is cheaper or
plainer than the Tiberian Sun unit of its class and gives up something that unit has.

| Id | Name | Cost | Strength | Armor | Speed | Sight | Weapon | Tech level | Against |
|---|---|---:|---:|---|---:|---:|---|---:|---|
| `TD1TNK` | Light Tank | 600 | 300 | light | 7 | 5 | `90mm` | 3 | Tick Tank: faster and cheaper, weaker, cannot dig in |
| `TD2TNK` | Medium Tank | 800 | 380 | heavy | 5 | 6 | `120mm` | 4 | Titan: faster, less sight and strength |
| `TD4TNK` | Mammoth Tank | 1700 | 600 | heavy | 4 | 6 | `120mmx`, `MammothTusk`, self-healing | 8 | Mammoth Mk II: no railgun, weaker, not limited to one |
| `TDJEEP` | Humvee | 400 | 150 | light | 10 | 6 | `Vulcan` | 2 | Attack Buggy: cheaper, weaker gun and hull |
| `TDM113` | APC | 700 | 200 | heavy | 7 | 5 | `Vulcan`, 5 passengers | 3 | Amphibious APC: armed and cheaper, cannot swim, slower |
| `TDMLRS` | MLRS | 850 | 200 | light | 6 | 7 | `HoverMissile` | 6 | Hover MLRS: cannot cross water, slower, weaker |
| `TDARTY` | Field Artillery | 600 | 150 | light | 5 | 7 | `TDArtyShell` | 5 | Artillery: fires without deploying, half the range and strength |
| `TDFTNK` | Flame Tank | 700 | 300 | light | 6 | 5 | `FireballLauncher` | 5 | Devil's Tongue: faster, cannot tunnel |

`TD4TNK` and `TDFTNK` carry the values of the shipped `[4TNK]` and `[FLMTNK]`, which stay as they
are for the campaign maps that use them. `TDJEEP` and `TDARTY` do not crush. Turrets on all but `TDFTNK`; `TDARTY`'s turret is the Tiberian Dawn barrel.

New weapon `[TDArtyShell]`: `Damage=90`, `ROF=110`, `Range=9`, `MinimumRange=2`, ballistic and
lobbed, `Warhead=ARTYHE`, `Report=120MMF`. Every other weapon and warhead is the existing one.

## Art and cameos (art lane)

Loose voxels `TD*.VXL/.HVA` (copies of the shipped Tiberian Dawn models; `TDJEEP.VXL` has the stray
`GUN01` limb removed), art sections `[TD1TNK]` ... `[TDFTNK]` in the loose `art.ini`, and
**placeholder** cameos `<id>ICON.SHP` (64x48, loose) and `Cameos/<id>ICON.PNG` (256x192). The
placeholders are queued for replacement in `graphics/_cameo_study/hd/full/README.md`.

The engine reads a `Cameo=` file from the game folder when no archive holds it
(`TechnoTypeClass::Read_INI` and `Post_Load` use `MFCD::Retrieve_Or_Loose`). This applies under
every ruleset and changes only types whose cameo is missing from the archives; a loose file is kept
for the session. Presentation only.

## Where it appears

- Random maps (Definitive): `MapGeneratorClass::Generate_Tech_Structures` takes every capturable
  tech type with art in the theater, so `CAOLDWF` joins the pool in both theaters. A tech type that
  builds vehicles is placed beside a road or pavement (the Industrial setting, as the mech bays),
  not in a settlement (`RMGTech::Role_Of`, tested in `tests/rmgtech`). World Domination battles use
  the generator, so it can appear there.
- Mappers: `[Structures]` line `N=Neutral,CAOLDWF,256,<x>,<y>,64,None,1,0,1,0,0,None,0,0`.
  Under Classic and CnCNet the type does not exist.
- Shipped maps and missions are not edited. The campaign runs the Definitive rules, so the types
  exist there, but nothing places or unlocks them.

## Rulesets and modes

- Every rules entry is in `YRPARITY.INI`, which only the Definitive rules load. Classic and CnCNet
  never have the types. The engine changes are the cameo fallback (presentation), the generator
  setting (Definitive, only for a type that builds vehicles), and the four production switches
  named above, each on only under Definitive.
- Horde Defence: `Vehicles=no` bars the roster with every other vehicle, and `[CAOLDWF]
  Capturable=no` in `HORDE.INI` keeps the structure out of its random maps.
- Orbital Drop and Disc Arena: `[CAOLDWF] Capturable=no` in `DROPSHIP.INI` and `DISCARENA.INI`,
  so nobody captures it and the generator leaves it out.

## Saves

No new saved state and no save-format value. Types come from the rules each game; a building's
owner and production are the stock saved state.

## Limits

- Not run in the game. Check in play: the vehicle emerging from the bay (if it is drawn over the
  front wall, a `SpecialZOverlay` cut of the bay lintel is the fix), the art lane's fire points and
  turret offsets.
- Computer players do not seek it out (they capture it only as any enemy capturable building) and
  never build the roster.
- The Flame Tank's fuel tanks are palette index 32, the top of the grey ramp, so they render white
  in the proofs and the cameo. The model is kept a byte copy of the shipped `FTNK.VXL`, which the
  shipped `[FLMTNK]` also uses; whether the game's voxel lighting shades them is not checked.
  Recolouring them is an art change left to the user.
- Placeholder cameos; no Tiberian Dawn voice set (stock generic vehicle voices).
