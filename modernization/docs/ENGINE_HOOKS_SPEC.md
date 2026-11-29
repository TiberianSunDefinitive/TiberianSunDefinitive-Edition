# OpenTS Modernization - Engine INI & Subsystem Hook Specification

This specification documents the exact C++ engine hooks, member variables, and serialization entry points in OpenTS connecting the `YRPARITY_COMPLETE.INI` ruleset to the underlying simulation logic.

---

## 1. Class & Struct Member Variable Bindings

### 1.1 `RulesClass` (`code/rules.h`)
| INI Key | Section | C++ Field | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `RulesetMode` | `[General]` | `RulesetMode` | `RulesetModeType` | `RULESET_PURIST` | Skirmish/lobby ruleset discriminator. |
| `MaximumQueuedObjects` | `[General]` | `MaxQueuedObjects` | `int` | `5` (Purist) / `30` (YR) | Caps multi-unit production queue capacity. |
| `VeteranCombatFormula` | `[General]` | `IsVeteranMultiplicative` | `bool` | `false` (TS) / `true` (YR) | Distinguishes additive vs multiplicative damage scaling. |
| `ContinuousDestinationCheck` | `[General]` | `ContinuousDestinationCheck` | `bool` | `false` | Per-tick waypoint re-evaluation for responsive pathing. |
| `InstantStraightTrackStop` | `[General]` | `InstantStraightTrackStop` | `bool` | `false` | Phobos ReadyToNextMission instant drive stop fix. |
| `BlockagePathDelay` | `[General]` | `BlockagePathDelay` | `int` | `60` (TS) / `15` (YR) | Pathfinding retry delay frames on blocked cell. |
| `BalloonHoverPathingFix` | `[General]` | `BalloonHoverPathingFix` | `bool` | `false` | Prevents hovercraft cluster deadlocks on cliff edges. |
| `FixPiggybackState` | `[General]` | `FixPiggybackState` | `bool` | `false` | Restores cell occupancy after Chrono/Magnetron lifts. |
| `PreserveGlideOnFire` | `[Hover]` | `PreserveGlideOnFire` | `bool` | `false` | Preserves Hover MLRS momentum glide while firing. |
| `AircraftGiveUpFrames` | `[General]` | `AircraftGiveUpFrames` | `int` | `0` (code) / `45` (YRPARITY) | Frames an aircraft keeps a target it cannot fire on before dropping it (computer aircraft retarget, human aircraft return to base); above 0 also lets the attack switch to the secondary weapon. See [Aircraft give-up](#aircraftgiveupframes-aircraft-give-up). |
| `AircraftFireWhileMoving` | `[General]` | `AircraftFireWhileMoving` | `bool` | `false` (code) / `yes` (YRPARITY) | Hover-attack aircraft (homing or invisible projectile) may fire while flying to their attack spot. Per-type opt-out `[Aircraft] FireWhileMoving=no` (`AircraftTypeClass::IsFireWhileMoving`, default `yes`). See [Aircraft fire while moving](#aircraftfirewhilemoving-aircraft-fire-while-moving). |
| `AllowParallelAIQueues` | `[GlobalControls]` | `AllowParallelAIQueues` | `bool` | `true` (TS bug) / `false` | Prevents duplicate AI units across multiple factories. |
| `SelfHealInfantryAmount` | `[General]` | `SelfHealInfantryAmount` | `int` | `20` | HP granted per hospital tick to owned infantry. |
| `SelfHealInfantryFrames` | `[General]` | `SelfHealInfantryFrames` | `int` | `75` | Frame interval for passive hospital heals. |
| `SelfHealUnitAmount` | `[General]` | `SelfHealUnitAmount` | `int` | `5` | HP granted per machine shop tick to vehicles. |
| `SelfHealUnitFrames` | `[General]` | `SelfHealUnitFrames` | `int` | `75` | Frame interval for passive machine shop heals. |
| `ForceShieldRadius` | `[General]` | `ForceShieldRadius` | `int` | `4` | Building invulnerability radius in cells. |
| `ForceShieldDuration` | `[General]` | `ForceShieldDuration` | `int` | `450` | Invulnerability duration (30 seconds at 15 FPS). |
| `ForceShieldBlackoutDuration`| `[General]` | `ForceShieldBlackoutDuration`| `int` | `300` | Temporary power drain duration (20 seconds). |
| `DominatorCaptureRange` | `[General]` | `DominatorCaptureRange` | `int` | `3` | Permanent mind control radius for Psychic Dominator. |

---

### 1.2 `TechnoTypeClass` (`code/technotype.h` & `code/infantrytype.h` / `vehicletype.h`)
| INI Key | Section | C++ Field | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `Occupier` | `[Techno]` | `IsOccupier` | `bool` | `false` | Infantry can enter civilian structures and fire outward. |
| `OccupyWeapon` | `[Techno]` | `OccupyWeapon` | `WeaponTypeClass*` | `nullptr` | Specialized weapon used when firing from garrisons. |
| `EliteOccupyWeapon` | `[Techno]` | `EliteOccupyWeapon` | `WeaponTypeClass*` | `nullptr` | Elite weapon used from garrisons. |
| `Assaulter` | `[Techno]` | `IsAssaulter` | `bool` | `false` | Unit breaches and clears enemy-occupied buildings. |
| `IFVMode` | `[Techno]` | `IFVMode` | `uint8_t` | `0` | Turret/weapon mode assigned when entering an IFV (1..7). |
| `Gunner` | `[Techno]` | `IsGunner` | `bool` | `false` | Vehicle swaps weapon & turret based on passenger IFVMode. |
| `TurretCount` | `[Techno]` | `TurretCount` | `int` | `1` | Number of distinct voxel turrets loaded (`fvtur1..N.vxl`). |
| `OpenTopped` | `[Techno]` | `IsOpenTopped` | `bool` | `false` | Passengers can fire weapons while riding in the transport. |
| `OpenToppedRangeBonus` | `[Techno]` | `OpenToppedRangeBonus` | `int` | `0` | Range bonus granted to passengers inside open-topped units. |

---

### 1.3 `BuildingTypeClass` (`code/builtype.h`)
| INI Key | Section | C++ Field | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `CanBeOccupied` | `[Building]` | `CanBeOccupied` | `bool` | `false` | Civilian structure allows infantry garrisoning. |
| `CanOccupyFire` | `[Building]` | `CanOccupyFire` | `bool` | `false` | Occupants fire their OccupyWeapons out of windows. |
| `MaxNumberOccupants` | `[Building]` | `MaxNumberOccupants` | `int` | `0` | Maximum garrison passenger capacity. |
| `UC.PassThrough` | `[Building]` | `UCPassThroughChance`| `int` | `15` | Percentage of external weapon damage hitting occupants. |
| `ProduceCashStartup` | `[Building]` | `ProduceCashStartup` | `int` | `0` | Instant credit bounty on capture by an Engineer. |
| `ProduceCashAmount` | `[Building]` | `ProduceCashAmount` | `int` | `0` | Periodic credit grant. |
| `ProduceCashDelay` | `[Building]` | `ProduceCashDelay` | `int` | `0` | Frame delay between credit grants. |
| `SecretLab` | `[Building]` | `IsSecretLab` | `bool` | `false` | Neutral structure that grants random build boons. |
| `Cloning` | `[Building]` | `IsCloningFacility` | `bool` | `false` | Duplicates infantry trained at primary Barracks. |
| `Grinding` | `[Building]` | `IsGrinder` | `bool` | `false` | Converts units into refund credits on entry. |

---

### 1.4 `WeaponTypeClass` & `WarheadTypeClass` (`code/weapon.h` & `code/warhead.h`)
| INI Key | Section | C++ Field | Type | Default | Description |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `SubjectToTrenches` | `[Projectiles]` | `SubjectToTrenches` | `bool` | `true` | When `false`, weapon bypasses building armor to clear occupants. |
| `MindControl` | `[Warheads]` | `IsMindControl` | `bool` | `false` | Warhead takes psionic ownership of target TechnoClass. |
| `MindControl.Permanent` | `[Warheads]` | `IsPermanentMindControl`| `bool`| `false` | Permanent capture (Psychic Dominator) vs tethered link (Adept). |
| `Radiation` | `[Warheads]` | `IsRadiation` | `bool` | `false` | Detonation spawns persistent Tiberium/Rad site field. |

---

## 2. Serialization & OLE Stream Swizzling Specification

### 2.1 Save Game Stream Invariants
1. In `Put_All` / `Get_All` (`code/scenario.cpp`):
   - All modernization subsystem pointers (`UrbanGarrisonSystemClass`, `TechBuildingSystemClass`, `ModularGunnerSystemClass`, `ShieldSystemClass`, `RadiationFieldSystemClass`, `CaptureManagerSystemClass`) are appended strictly after standard game objects.
   - Pointers are swizzled using `SwizzleClass::Register_Pointer` and `SwizzleClass::Fetch_Pointer`.
2. Purist Saves:
   - When `RulesetMode == RULESET_PURIST`, modernization stream sections are written as 0-length chunks or omitted entirely, guaranteeing save/load compatibility with unmodded OpenTS saves.

---

## 3. Network Packet Wire Compatibility
- `EventClass` constraint: exactly 46 bytes (`Header` 10 bytes + `Data` 36 bytes).
- New Event IDs:
  - `36`: `EVENT_PLACE_BEACON`
  - `37`: `EVENT_GARRISON_BUILDING`
  - `38`: `EVENT_EVACUATE_GARRISON`
  - `39`: `EVENT_DEPLOY_FORCE_SHIELD`
  - `40`: `EVENT_TRIGGER_SECRET_BOON`
- In `RulesetMode == RULESET_PURIST`, receiving event IDs `36..40` results in an immediate packet rejection / CRC mismatch check, preserving lockstep purity.

---

## 4. Simulation Rules

#### AircraftGiveUpFrames (aircraft give-up)

`[General] AircraftGiveUpFrames=` is the number of consecutive game frames an aircraft keeps a target it cannot fire on before it drops the target. With the target cleared, the attack mission's `RETURN_TO_BASE` step sends the aircraft to its pad. The code default `0` keeps the original rule: a hidden enemy target is dropped at once and a hidden allied target is kept, which let an aircraft circle a cloaked, unsensed allied target forever. YRPARITY.INI sets `45` (3 seconds at 15 frames per second), long enough to ride out a one-frame sensor flicker.

A target counts as unfirable when either test holds:

- It is hidden by stealth: `AircraftClass::Target_Hidden_Unfirable` is the hidden-target test from `TechnoClass::Can_Fire` (raw `Visual_Character(true, House) == VISUAL_HIDDEN`, cell not sensed by the aircraft's house, other house, and the aircraft deals damage or the target is not an ally). A repair aircraft keeps a hidden ally. This applies in any mission.
- During `MISSION_ATTACK`, both weapons refuse it: `TechnoClass::Can_Fire(TarCom, 0)` and `TechnoClass::Can_Fire(TarCom, 1)` both return `FIRE_CANT` or `FIRE_ILLEGAL` (for example an AA-only weapon against a landed target with no ground-capable secondary, or a truce). A missing secondary counts as refusing. Facing, range, reloading, an active ion storm and the aircraft's own EMP stun do not count, and an aircraft with no weapon or no ammunition is not tested.

The counter runs in `AircraftClass::AI` and resets whenever the target becomes firable or is cleared. When it expires, a computer-owned aircraft on `MISSION_ATTACK` with ammunition takes `Greatest_Threat(THREAT_NORMAL)` as its new target if that is a different object one of its weapons can hit; otherwise, and always for a human player's aircraft, the target stays cleared and the aircraft returns to base. Guard and area guard drop a hidden target instead of switching back to attack. Airborne targets are dropped at once when neither the primary nor (with the rule on) the secondary weapon is anti-air.

The counter `AircraftClass::CantFireFrames` is saved from save stamp `0x000205` (`SaveFormat_AircraftGiveUp`) and is part of the aircraft CRC. All inputs are house-based simulation state, so every machine computes the same result.

The rule values `AircraftGiveUpFrames` and `AircraftFireWhileMoving` live in `RulesClass`, which is kept between matches and reads each key with its current value as the default. Only YRPARITY.INI sets them, so `RulesClass::Initialize` puts both back to `0` / `no` when the match's ruleset is not Definitive; a Classic or CnCNet match never inherits them from an earlier Definitive match. Both are saved in `RulesClass::Serialize` from save stamp `0x00020A` (`SaveFormat_AircraftRules`). An older save takes them from the `[General]` section of its ruleset's rules file when it loads, so an existing Definitive save gets `45` / `yes`.

#### Aircraft weapon choice (same rule)

With `AircraftGiveUpFrames` above 0, the aircraft attack mission picks its weapon at each `PICK_ATTACK_LOCATION` step: the primary if it can hit the target (by the facing- and range-independent test above), else the secondary if it can, else the primary. The choice, `AircraftClass::ActiveWeapon`, drives `Can_Fire`, `Fire_At`, `In_Range`, the rate of fire and range in every attack state, the ring radius in `Good_Fire_Location`, and `Is_Strafe`. It changes only at `PICK_ATTACK_LOCATION`, so the locomotor sees the same strafe answer for a whole pass. When `FIRE_AT_TARGET` or `FIRE_AT_TARGET2` finds the active weapon can no longer hit (the target landed or took off mid-pass) and the other weapon can, the mission goes back to `PICK_ATTACK_LOCATION` to switch. An aircraft whose primary can hit the target behaves as before, so stock Orca Fighter, Harpy and Banshee are unchanged. With the rule at 0 the primary is always used. `ActiveWeapon` is saved from save stamp `0x000208` (`SaveFormat_AircraftWeapon`), resets to 0 when the target is cleared, and is part of the aircraft CRC.

Diagnostics: the `default:` branch of `FIRE_AT_TARGET` and `FIRE_AT_TARGET2` writes `AircraftAttack: <type> #<id> <state> weapon <n>, Can_Fire w0=<code> w1=<code>, target <type> air=<0|1> ground=<0|1>, unfirable <n> frames` to the debug log, at most once every 15 frames per aircraft. The codes are `FireErrorType` values. The log timestamp is not saved or checksummed and nothing reads it.

#### AircraftFireWhileMoving (aircraft fire while moving)

Strafing aircraft (projectile `ROT` 0 or 1 and visible, such as the Orca Bomber) already fire during their run. Hover-attack aircraft (Orca Fighter, Harpy, Banshee) originally flew to a spot from `Good_Fire_Location`, waited until their speed reached 0, then fired two shots and shuffled to the next spot. With `[General] AircraftFireWhileMoving=yes` (code default `no`, YRPARITY.INI `yes`) and the type's `FireWhileMoving=` left at `yes`, they can take both shots while still flying to the spot.

`AircraftClass::Fires_While_Moving` is true when both keys are on and the aircraft is armed with a damaging active weapon, does not strafe, and is not a carryall, hunter-seeker, dropship or passenger carrier. A shot on the move is allowed (`AircraftClass::Can_Shoot_In_Motion`) only while the aircraft is on `MISSION_ATTACK`, airborne, has speed, has ammunition, the target is within weapon range, at least 2 cells away (planar), and no more than 90 degrees off the flight heading (`PrimaryFacing`). While that holds, the locomotor (`FlyLocomotionClass::Nearing_Target`) turns the body (`SecondaryFacing`, which is also the launch direction for homing missiles) toward the target instead of the destination. `Can_Fire` still requires the body within 11.25 degrees of the target, so a homing missile always launches toward the target.

Attack sequence: in `FLY_TO_POSITION`, when a shot on the move is allowed and `Can_Fire` returns `FIRE_OK`, the aircraft fires, marks the round spent and goes to `FIRE_AT_TARGET2` while still flying. There, as long as it is moving, it holds the second shot until the shot is again allowed and the body is aligned, and it does not turn its flight heading toward the target. Once it reaches its spot and stops, the original hover attack takes over. If no shot on the move was possible (target too close, behind, or out of range), the original stop-and-fire runs unchanged. Ammunition still costs one round per two shots. Flight speed staging, landing, rearming and crashing are unchanged; the aircraft still slows down at each attack spot.

`IsFireWhileMoving` is part of the aircraft type CRC and is saved from save stamp `0x000209` (`SaveFormat_AircraftFireMove`); older saves load it as `yes`. The rule itself is reset and saved as described under AircraftGiveUpFrames. All inputs are simulation state, so every machine computes the same result.
