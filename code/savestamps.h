/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The save format stamps. A stamp is a counter of its own: it grows by one whenever the saved layout
 * changes and never follows the release number, which is date based (YY.MM.patch). Every stamp ever
 * issued keeps its value and meaning, so an existing save keeps loading.
 *
 * The 0.1.0 and 0.2.0 stamps are the packed release numbers of those releases. Stamps 0x000201 to
 * the newest are consecutive. When a layout change takes the next stamp, add it to the end of this
 * list and to saveload.cpp, where the constant names it.
 */

namespace SaveStamps {

/// OpenTS 0.1.0 packed stamp. Read by skipping members added after it.
inline constexpr unsigned int First_Release = 0x000100;

/// OpenTS 0.2.0 saves, written before the ruleset and mode were recorded.
inline constexpr unsigned int Second_Release = 0x000200;

/// The lowest stamp that records the ruleset and mode, and the start of the consecutive run.
inline constexpr unsigned int Run_First = 0x000201;

/// Zone and subzone ids are 32 bits wide: the cell zone records and the movement zone layers are
/// saved with 32-bit ids. An older save holds 16-bit ids, which are widened as they are read.
inline constexpr unsigned int Wide_Zones = 0x000236;

/// ImmuneToEMP= is unset, yes or no. An older save holds a plain flag, which is read as yes or unset.
inline constexpr unsigned int Immunity_Tristate = 0x000237;

/// A factory building owns its build queue number for its whole life (BuildingClass::QueueNumber),
/// and a house holds up to 24 queues per kind. An older save holds four queues per kind and no
/// numbers: the numbers are bound again by the old positional rule.
inline constexpr unsigned int Build_Queue_Numbers = 0x000238;

/// A unit carries its stance (FootClass::Stance). An older save loads with every unit on guard.
inline constexpr unsigned int Unit_Stances = 0x000239;

/// A vehicle carries the rearm timer of its tertiary weapon (TechnoClass::TertiaryArm). An older save
/// loads with the timer at zero, so a tertiary weapon is ready at once.
inline constexpr unsigned int Tertiary_Weapon = 0x00023A;

/// Sole Survivor's shrinking zone: the zone state (ZoneMode) and the lobby row (GameOptionsType::ShrinkingZone).
/// An older save loads with the zone off.
inline constexpr unsigned int Shrinking_Zone = 0x00023B;

/// The match option "Friendly fire" (GameOptionsType::FriendlyFire). An older save loads with it on.
inline constexpr unsigned int Friendly_Fire = 0x00023C;

/// A building type carries PaveRemove= (BuildingTypeClass::IsPaveRemove). An older save loads with it off.
inline constexpr unsigned int Pave_Remove = 0x00023D;

/// Horde Defence keeps a 512-entry soldier table and a stuck count per tracked soldier and vehicle. An older save
/// loads its 256-entry table into the first half, with no stuck counts.
inline constexpr unsigned int Horde_Routes = 0x00023E;

/// A unit type carries CliffLeap= and CliffLeapLevels=, and a unit in mid leap carries the leap locomotor. An older
/// save loads with no type leaping.
inline constexpr unsigned int Cliff_Leap = 0x00023F;

/// Horde Defence saves as many soldier and vehicle table entries as are in use (up to 2048 soldiers and 256
/// vehicles). An older save loads its fixed 512 or 256 soldier and 64 vehicle entries.
inline constexpr unsigned int Horde_Scale = 0x000240;

/// A unit type carries CliffLeapDamage=, and an aircraft carries the time it has left hovering over water. An older
/// save loads with the 2 percent default and no aircraft hovering over water.
inline constexpr unsigned int Leap_Damage_Water_Hover = 0x000241;

/// A building carries the frames a laser fence section laid during play has left to rise (BuildingClass::LaserFenceRise).
/// An older save loads with every section risen. laserfence-1605 took 0x000241 on its branch; the 26.12.3 release merge
/// renumbered it to 0x000242 because units-1287 was merged first with 0x000241.
inline constexpr unsigned int Laser_Fence_Rise = 0x000242;

/// HTOL aircraft type flag, Airstrip building type runway fields, FlyLocomotionClass HTOL phase state,
/// lamp post color, and MouseClass::Zones MZONE_WATER persistence (11 layers; older saves rebuild MZONE_WATER).
inline constexpr unsigned int HTOL_Airstrip = 0x000243;

/// RulesClass::HarvesterUnderAttackThrottleTime warning throttle rule,
/// TechnoTypeClass::IsSpawned and TechnoTypeClass::PipWrap fields,
/// Case-sensitive TutorialText string keys & TActionClass::TextKey, TrigSound attached trigger sounds,
/// SuperWeaponTypeClass::MissileLaunchedVoice,
/// and TechnoTypeClass destruction screen shake settings.
inline constexpr unsigned int Wave_2000 = 0x000244;

/// Match option "Ion Storms" tri-state (GameOptionsType::IonStorms: -1 Auto, 0 Off, 1 On).
/// An older save loads with -1 (Auto), leaving scenario Special.IsIonStorms in charge.
inline constexpr unsigned int Ion_Storms_Option = 0x000245;

/// A vehicle or deployed structure carries its chatter voice seed (TechnoClass::VoiceSeed), so a deployed
/// vehicle keeps its voice across a save. An older save loads with none: each object seeds from its own ID.
inline constexpr unsigned int Voice_Seed = 0x000246;

/// A radar scan's reveal wave in flight (SuperClass::ScanCoord, ScanRadius, ScanFrame, ScanFrames) and the super weapon
/// type's RevealWaveFrames= (-1 when unset), RevealWaveSeconds= (as RevealWaveMs) and RevealWaveLook=. ScanFrames holds
/// the frames worked out from the game speed when the scan landed. An older save loads with no wave in flight and the
/// default wave.
inline constexpr unsigned int Scan_Wave = 0x000247;

/// A house carries its computer seat, "new" or "classic" (HouseClass::AISeat), and the save holds the computer houses'
/// memory in a stream of its own (AIMEMORY, aimemory.h). An older save loads with no memory; Load_Game gives its
/// computers the seat they would be made with now.
inline constexpr unsigned int AI_Memory = 0x000248;

/// An AI trigger type carries its weight at the match start and whether only a "new" computer seat may spring it
/// (AITriggerTypeClass::StartWeight, IsNewSeatsOnly; stage 3, aiattack.h). An older save loads with no such trigger and
/// the current weight as the start.
inline constexpr unsigned int AI_Attack = 0x000249;

/// A vehicle sent to a busy service depot carries the frame it was sent (UnitClass::DepotLineFrame), which orders the
/// depot's waiting line. An older save loads with 0 for every waiting vehicle, so those go first, nearest first.
inline constexpr unsigned int Depot_Line = 0x00024A;

/// A projectile carries the ground height it was launched from (BulletClass::LaunchGround, shotline.h). An older save
/// loads its projectiles in flight without it, and they burst on any ground they meet as before. bugs-3008 took
/// 0x00024A on its branch; the 26.12.15 release merge renumbered it to 0x00024B because depot-3005 was merged first
/// with 0x00024A.
inline constexpr unsigned int Bullet_Launch_Ground = 0x00024B;

/// The upstream issue keys: waypoints past 100, the match tallies of every house, PauseRepairs=, the order voices and the
/// burrow speeds. An older save loads without waypoints past 100, with the tallies at zero and the keys at their defaults.
inline constexpr unsigned int Issue_Keys = 0x00024C;

/// The trigger variables: the number each global and local holds, the globals carried to the next mission as numbers,
/// and the second and third parameters of a trigger event; and VeteranSight= and EliteSight= of a type. An older save
/// loads with 1 for a set variable, 0 for a clear one, and the sight keys unset.
inline constexpr unsigned int Parity3_Keys = 0x00024D;

/// Land mines laid on foot: the mines a soldier carries (InfantryClass::Mines), MineType= and Mines= of his type, and the
/// Landmine keys of a structure type. An older save loads with no mine layers.
inline constexpr unsigned int Foot_Mines = 0x00024E;

/// The delivered match start: the timetable, who is still aboard and the transports (startdelivery.h). An older save
/// loads with no delivery under way.
inline constexpr unsigned int Start_Delivery = 0x00024F;

/// Orbital Drop's tunnelling transports on their way (GameModes). An older save loads with none.
inline constexpr unsigned int Drop_Diggers = 0x000250;

/// The match option "Shared credits" (GameOptionsType::SharedCredits). An older save loads with it off.
inline constexpr unsigned int Shared_Credits = 0x000251;

/// The transports that bring Sole Survivor's players back (startdelivery.h). An older save loads with none.
inline constexpr unsigned int Survivor_Carriers = 0x000252;

/// The tunnel an object is travelling through (FootClass::CurrentTube) and the height bonus to sight
/// (TechnoClass::SightIncrease) are four bytes each. An older save holds one byte of each and loads as it was.
inline constexpr unsigned int Wide_Tube_Sight = 0x000253;

/// The room a type takes as a passenger, the largest passenger it carries and whether it carries vehicles
/// (TechnoTypeClass::Size, SizeLimit, IsVehicleTransport). An older save loads with 1, 1 and no.
inline constexpr unsigned int Passenger_Size = 0x000254;

/// Whether a type is held out of mixed band-box selections (TechnoTypeClass::IsFilterFromBandBoxSelection).
/// An older save loads with it off.
inline constexpr unsigned int Band_Box_Filter = 0x000255;

/// The escort cohort stamp a ground unit carries across combat re-micro (FootClass::EscortCohort).
/// An older save loads with -1, falling back to AttackOrderFrame.
inline constexpr unsigned int Healer_Escort_Cohort = 0x000256;

/// Combat and explosion options: RulesClass::BuildingFlameSpawnBlockFrames, ExplosionEdgeInclusive,
/// AircraftExplosionHalfDistanceAirborneOnly and IceStrength; BuildingClass::LastFlameSpawnFrame;
/// BulletTypeClass::IsTorpedo; WarheadTypeClass CellSpread, PercentAtMax, SnapToCellCenter, Volumetric
/// and cell smudge/animation keys; and ScenarioClass::IsIceDestruction. Older saves load legacy defaults.
inline constexpr unsigned int Combat_Options = 0x000257;

/// Animation timing/event/spawning options (AnimTypeClass/AnimClass), projectile SpawnDelay,
/// BuildingTypeClass::IsBarGate, and terrain light settings and links (TerrainTypeClass/TerrainClass).
/// Older saves load legacy defaults.
inline constexpr unsigned int Anim_And_Visual_Options = 0x000258;

/// Unit, movement, economy, and engineer options: RulesClass::EscortRange,
/// AbandonTargetEscortRange, IsTiberiumStorage and IsPersistTagsOnAIDeploy; TechnoTypeClass
/// escort, jumpjet, and CrewCount fields; UnitTypeClass::TransformsInto,
/// IsTransformRequiresFullCharge and IsEngineer; and TiberiumClass::IsTiberiumHeal and
/// HealAmount. Older saves load legacy defaults.
inline constexpr unsigned int Unit_And_Economy_Options = 0x000259;

/// Production, difficulty, house-filter, and factory options:
/// RulesClass::HarvestersPerRefinery, IsAIOneHarvesterInSingleplayer, IsHasPlayerNormal and
/// PlayerNormal; TechnoTypeClass::BuiltAt, BuildTimeMultiplier, RequiredHouses and
/// ForbiddenHouses; and BuildingTypeClass::IsExclusiveFactory. Older saves load legacy defaults.
inline constexpr unsigned int Production_And_Trigger_Options = 0x00025A;

/// Terrain, Tiberium, tile-set, and overlay options:
/// TiberiumClass::SpreadMax, GrowthMax, MinSpreadStage and SpreadSpawnStage;
/// TerrainTypeClass Tiberium spreader fields; IsometricTileTypeClass::IsAllowVeins,
/// IsWaterTunnel, AllowedTiberiumsRaw and AllowedSmudgesRaw; and OverlayTypeClass::IsWaterTunnel.
/// Older saves load legacy defaults.
inline constexpr unsigned int Terrain_And_Tiberium_Options = 0x00025B;

/// Combat and trigger refinements: TechnoTypeClass::IsOpportunityFire.
/// Older saves load legacy defaults.
inline constexpr unsigned int Combat_And_Trigger_Refinements = 0x00025C;

/// Extended trigger variables (slots 50..499 in ScenarioClass and EnvironmentClass),
/// HouseClass::TotalCrates persistence, RulesClass::CustomPrerequisiteGroups,
/// RulesClass::IsUseBridgeHealth and BridgeArmor, and CellClass::BridgeHealth.
/// Older saves load legacy defaults.
inline constexpr unsigned int Extended_Vars_Prereqs_And_Bridges = 0x00025D;

/// Iron Curtain rules and timers (RulesClass, TechnoTypeClass, HouseClass, TechnoClass),
/// ScenarioClass::SidebarSide and RunId, ObjectTypeClass::AmbientSound,
/// ObjectClass::TypeAmbientStarted, and TrigSound entry source kind.
/// Older saves load legacy defaults.
inline constexpr unsigned int IronCurtain_Side_Ambient_And_RunId = 0x00025E;

/// Named armor type registry (RulesClass::ArmorTypes), per-armor warhead modifiers and
/// targeting permissions (WarheadTypeClass::ArmorData, ExplicitOrganic), named EVA
/// announcement mappings (Serialize_Eva_Registry), and SuperWeaponTypeClass::MissileLaunchedVoiceName.
/// Older saves load legacy defaults.
inline constexpr unsigned int Armor_And_Eva_Registries = 0x00025F;

/// Variable-length Tiberium storage slots (StorageClass::Store.Extra), opt-in harvester
/// last-refinery preference (RulesClass::IsHarvesterPreferLastRefinery), and tracked
/// harvester refinery pointer (UnitClass::LastRefinery). Older saves load legacy defaults.
inline constexpr unsigned int Storage_And_Harvester_Refinery = 0x000260;

/// Reusable aircraft spawner lifecycle: WeaponTypeClass::IsSpawner, TechnoTypeClass spawn
/// settings, AircraftClass::SpawnOwner, and TechnoClass spawn runtime state. Older saves
/// load inactive defaults.
inline constexpr unsigned int Aircraft_Spawner_Lifecycle = 0x000261;

/// Rocket and kamikaze aircraft spawners and spawner RevealOnFire:
/// WeaponTypeClass::IsRevealOnFire, AircraftTypeClass::IsMissileSpawn,
/// TechnoTypeClass::SecondSpawnOffset, RulesClass::RocketTypes, and KamikazeTracker.
/// Older saves load inactive defaults.
inline constexpr unsigned int Rocket_Spawner_And_Reveal = 0x000262;

/// Ally build eligibility (GameOptionsType::BuildOffAlly,
/// BuildingTypeClass::EligibleForAllyBuilding), cameo sort overrides
/// (TechnoTypeClass/SuperWeaponTypeClass HasCameoSortOrder/CameoSortOrder,
/// RulesClass::IsSortSuperWeaponsByRecharge), and silo phase tracking.
/// Older saves load inactive defaults.
inline constexpr unsigned int AllyBuild_Sort_And_Silo_Phases = 0x000263;

/// Opt-in modern Tiberium priority queues (RulesClass::IsTiberiumModernQueues) and
/// bounded ranked random start positions (RulesClass::IsRankedRandomStartPositions).
/// Older saves load inactive defaults.
inline constexpr unsigned int Modern_Queues_And_Start_Options = 0x000264;

/// Active RA2/YR type fields, BuildingTypeClass::IsUpgradeSellable, UnitTypeClass::IsRestsOnGround,
/// HouseClass match-decided frame, and WheeledLocomotionClass turn and auto-reverse state.
/// Older saves load their defaults.
inline constexpr unsigned int Audit_State_And_CRC = 0x000265;

/// Contact weapons of a vehicle's third slot (TechnoTypeClass::IsTertiaryWhileMoving and
/// TertiaryChewsWalls). Older saves load with the flag off and the list empty.
inline constexpr unsigned int Tertiary_Contact = 0x000266;

/// Habitats of animals: the sorted map (Habitat::Serialize), TechnoTypeClass::HabitatTerms, FootClass::HabitatHome and
/// HabitatStray, UnitTypeClass::HideFrames and UnitClass's hide state. Older saves sort the map as it stands.
inline constexpr unsigned int Habitats = 0x000267;

/// The threat regions of a house (HouseClass::Regions) as many as the map uses, after the length of a row. Older saves hold
/// the 130 by 130 regions of a 512 cell array.
inline constexpr unsigned int Wide_Maps = 0x000268;

/// Land beyond the playable edge: MapClass::IsEdgeScenery and SceneryRect. Older saves load with the black border.
inline constexpr unsigned int Edge_Scenery = 0x000269;

/// Tactical lighting/emergency/landing flares (flare.h FLARES stream) and infantry flare carry fields
/// (InfantryTypeClass::FlareKind, MaxFlares; InfantryClass::Flares). Older saves load with no active flares.
inline constexpr unsigned int Tactical_Flares = 0x00026A;

/// Live ambient railway traffic on Definitive skirmish and multiplayer maps (railtraffic.h,
/// GameOptionsType::AmbientTrains). Older saves load with ambient trains off and empty rail state.
inline constexpr unsigned int Rail_Traffic = 0x00026B;

/// Permanent rubble state for destroyed structures (leaverubble.h: BuildingTypeClass::LeaveRubble
/// and BuildingClass::IsRubble). Older saves load with both flags off.
inline constexpr unsigned int Leave_Rubble = 0x00026C;

/// Aircraft attack controller and salvo size (AircraftTypeClass::AttackController, Salvo;
/// AircraftClass::SalvoShotsRemaining) and campaign AI base-node auto-repair
/// (RulesClass::IsAIRepairBaseNodes). Older saves load their defaults.
inline constexpr unsigned int Upstream_Sync_1226 = 0x00026D;

/// Deterministic infantry collision and knockback physics (infantryphysics.h, KnockbackLocomotionClass,
/// RulesClass::IsInfantryPhysics, WarheadTypeClass::Knockback, UnitClass::RecentInfHits). Older saves load off.
inline constexpr unsigned int Infantry_Physics = 0x00026E;

/// Flight dynamics (fly.h, jumpjet.h, flightdynamics.h) and ground vehicle dynamics (hover.h,
/// vehicledynamics.h) deterministic Q8 velocity/drift state plus latched match flags
/// (RulesClass::IsFlightDynamics, IsVehicleDynamics). Older saves load zeroed state and disabled.
inline constexpr unsigned int Flight_And_Vehicle_Dynamics = 0x00026F;

/// Aerial-capable wheeled harvesters (UnitTypeClass::IsAerialHarvester, AirHarvLocomotionClass)
/// and first-capture free-unit tracking on offshore aerial refineries (BuildingClass::IsCaptureFreeUnitSpawned).
/// Older saves load with both flags off.
inline constexpr unsigned int Aerial_Harvester = 0x000270;

/// Synced interactive urban pedestrian crowds (simcrowd.h). Older saves load with empty interactive crowd state.
inline constexpr unsigned int Sim_Crowds = 0x000271;

/// Synced ambient urban road vehicles and emergency responders (roadtraffic.h). Older saves load with empty road traffic state.
inline constexpr unsigned int Road_Traffic = 0x000272;

/// Civic alert state, municipal station portals, and ambulance hospital evacuation tracking (roadtraffic.h).
/// Older saves load with calm alert state and zero onboard patients.
inline constexpr unsigned int Road_Traffic_Civic = 0x000273;

/// Wave C urban civilian refinements: GameOptionsType::UrbanCivilians toggle, dismounted synced emergency
/// responder crews in SimCrowd (Role/OwnerVehicleID), transit curb stops, and damaged-car driver bailouts.
/// Older saves load with civilian roles, zero slot flags, and UrbanCivilians matching prior availability.
inline constexpr unsigned int Urban_Civilians_WaveC = 0x000274;

/// Wave E urban tactical interplay: bounded Neutral Riot Police deterrent slots, dispatch counters,
/// and municipal emergency station-loss tracking (roadtraffic.h).
/// Older saves load cleanly with zero active Riot Police slots and zero station-loss counters.
inline constexpr unsigned int Urban_Civilians_WaveE = 0x000275;

/// Per-tileset building placement permission (IsometricTileTypeClass::IsAllowBuilding).
/// Older saves load true.
inline constexpr unsigned int Tile_Allow_Building = 0x000276;

// The Badlands storm phase and timer occupy one word. Older saves start dry.
inline constexpr unsigned int Badlands_Flood = 0x000277;

/// Building foundation terrain levelling rules (RulesClass::BuildingLevels,
/// BuildingLevelCostPercent, BuildingLevelReach, BuildingLevelSlopeSpan). Older saves load defaults.
inline constexpr unsigned int Building_Level = 0x000278;

/// How far a wheeled vehicle has got with a turn within its cell (WheeledLocomotionClass::InTurn, TurnLeg ... PivotRadius),
/// the post a guard returns to (FootClass::GuardOrigin, GuardChased), who has which pad of a building with several of them
/// (BuildingClass::DockSlots, DockReloadTimers), the map's gas vent settings (GasVents::Serialize), and which rockets a
/// Hover MLRS fired (BulletClass::IsHoverRocket). From an older save the turn is planned anew, the post is where the unit
/// stands, the pads are given out by where the aircraft are bound for, and the vents are read from the map's file.
inline constexpr unsigned int Turns_Posts_Pads = 0x000279;

/// Unified deterministic UrbanDirector blackboard and UrbanGeofence primitives (urbandirector.h, urbangeofence.h).
/// Older saves load with UrbanDirector inactive/default until initialized.
inline constexpr unsigned int Urban_Director = 0x00027A;

/// The newest stamp this build writes.
inline constexpr unsigned int Newest = Urban_Director;

/// Reports whether a save carrying this stamp is one this build lists and tries to load.
inline constexpr bool Is_Known(unsigned int stamp)
{
	return(stamp == First_Release || stamp == Second_Release || (stamp >= Run_First && stamp <= Newest));
}

}
