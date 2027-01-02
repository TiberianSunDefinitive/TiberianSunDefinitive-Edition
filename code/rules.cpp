/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/RULES.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : RULES.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 05/12/96                                                     *
 *                                                                                             *
 *                  Last Update : September 10, 1996 [JLB]                                     *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Difficulty_Get -- Fetch the difficulty bias values.                                       *
 *   RulesClass::AI -- Processes the AI control constants from the database.                   *
 *   RulesClass::General -- Process the general main game rules.                               *
 *   RulesClass::Heap_Maximums -- Fetch and process the heap override values.                  *
 *   RulesClass::IQ -- Fetches the IQ control values from the INI database.                    *
 *   RulesClass::Land_Types -- Inits the land type values.                                     *
 *   RulesClass::MPlayer -- Fetch and process the multiplayer default settings.                *
 *   RulesClass::Powerups -- Process the powerup values from the database.                     *
 *   RulesClass::Process -- Fetch the bulk of the rule data from the control file.             *
 *   RulesClass::Recharge -- Process the super weapon recharge statistics.                     *
 *   RulesClass::RulesClass -- Default constructor for rules class object.                     *
 *   RulesClass::Themes -- Fetches the theme control values from the INI database.             *
 *   Techno_Get -- Get rule data common for all techno type objects.                           *
 *   _Scale_To_256 -- Scales a 1..100 number into a 1..255 number.                             *
 *   RulesClass::Difficulty -- Fetch the various difficulty group settings.                    *
 *   RulesClass::Objects -- Fetch all the object characteristic values.                        *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "rules.h"

#include "_bench.h"
#include "_palette.h"
#include "_rules.h"
#include "_uicontrol.h"
#include "_voxel.h"
#include "_warhead.h"
#include "_weapon.h"
#include "addon.h"
#include "gamemode.h"
#include "airctype.h"
#include "areaguardescort.h"
#include "anim.h"
#include "animtype.h"
#include "bench.h"
#include "benchplay.h"
#include "buildingflame.h"
#include "buildlevel.h"
#include "builtype.h"
#include "bullettype.h"
#include "ccfile.h"
#include "conquer.h"
#include "convert.h"
#include "cratemath.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "eboltstyle.h"
#include "engineermulti.h"
#include "findmake.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "icedamage.h"
#include "ironcurtain.h"
#include "ilocos.h"
#include "infatype.h"
#include "prereqgroups.h"
#include "levitate.h"
#include "langrulesload.h"
#include "mission.h"
#include "movie.h"
#include "overtype.h"
#include "pipstyle.h"
#include "resourcepips.h"
#include "psystype.h"
#include "playercolors.h"
#include "ptype.h"
#include "savestamps.h"
#include "savestream.h"
#include "scheme.h"
#include "script.h"
#include "session.h"
#include "side.h"
#include "sidebarorder.h"
#include "smudtype.h"
#include "startdelivery.h"
#include "stimer.h"
#include "stbuffer.h"
#include "sun.h"
#include "suprtype.h"
#include "taskforc.h"
#include "teamtype.h"
#include "terrtype.h"
#include "tiberium.h"
#include "tibflora.h"
#include "techcapture.h"
#include "trim.h"
#include "uicontrol.h"
#include "unitchatter.h"
#include "unittype.h"
#include "vanimtype.h"
#include "vector.h"
#include "veinslope.h"
#include "voxel.h"
#include "voxelalt.h"
#include "voxellight.h"
#include "wakeanim.h"
#include "warhead.h"
#include "weapon.h"
#include "halfcliff.h"
#include "maprules.h"
#include "railtraffic.h"

#include "bench.hh"
#include "revent.hh"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>


namespace
{
	unsigned _ArtGeneration = 1;

	CCINIClass const * Load_Cached_Overlay_INI(char const * primary, char const * fallback = nullptr)
	{
		struct CachedOverlay {
			std::string Key;
			bool Available = false;
			CCINIClass Ini;
		};
		static std::vector<std::unique_ptr<CachedOverlay>> _overlays;

		std::string key = primary != nullptr ? primary : "";
		if (fallback != nullptr) {
			key += '|';
			key += fallback;
		}
		for (std::unique_ptr<CachedOverlay> const & entry : _overlays) {
			if (entry->Key == key) {
				return(entry->Available ? &entry->Ini : nullptr);
			}
		}

		std::unique_ptr<CachedOverlay> entry = std::make_unique<CachedOverlay>();
		entry->Key = std::move(key);
		CCFileClass file(primary);
		if (!file.Is_Available() && fallback != nullptr) {
			file.Set_Name(fallback);
		}
		if (file.Is_Available() && entry->Ini.Load(file, false)) {
			entry->Available = true;
		}
		CCINIClass const * result = entry->Available ? &entry->Ini : nullptr;
		_overlays.push_back(std::move(entry));
		return(result);
	}

	// Init_Rules may have selected another ruleset or failed to merge the entire overlay.
	bool Has_Parity_Rules(CCINIClass const & ini, CCINIClass const & overlay)
	{
		if (&ini != RuleINI || &ini != Rulesets::Base_Rules()) return false;
		for (auto const & section : overlay.SectionList) {
			// An inherited section can depend on parents outside the delta.
			if (section->Find_Entry("$Inherits")) return false;
			auto const * base = ini.Find_Section(section->Section.c_str());
			if (!base) return false;
			for (auto const & entry : section->EntryList) {
				auto const * value = base->Find_Entry(entry->Entry.c_str());
				if (!value || value->Value != entry->Value) return false;
			}
		}
		return true;
	}

	struct ParityDelta {
		CCINIClass const & Overlay;
		CCINIClass Pending;
		int Objects = ObjectTypeClass::ObjectTypes.Count();
		int WeaponCount = Weapons.Count();
		int WarheadCount = Warheads.Count();
		int Houses = HouseTypes.Count();
		int SideCount = Sides.Count();
		int Supers = SuperWeaponTypes.Count();
		int Resources = Tiberiums.Count();
		int Armors;
		int Rockets;

		ParityDelta(CCINIClass const & overlay, RulesClass const & rules)
			: Overlay(overlay), Armors(rules.ArmorTypes.Count()), Rockets(rules.RocketTypes.Count())
		{
		}

		void Include(char const * name)
		{
			auto const * section = Overlay.Find_Section(name);
			if (!section || Pending.Is_Present(name)) return;
			for (auto const & entry : section->EntryList) {
				Pending.Put_String(name, entry->Entry.c_str(), entry->Value.c_str());
			}
		}

		static std::string Type_Key(std::string_view name)
		{
			std::string key(name);
			for (char & c : key) {
				if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
			}
			return key;
		}

		void Include_New_Types(RulesClass const & rules)
		{
			std::unordered_set<std::string> added;
			auto include_type = [&](char const * name) {
				Include(name);
				added.insert(Type_Key(name));
			};
			auto collect = [&](auto const & types, int & first) {
				for (; first < types.Count(); ++first) {
					if (types[first]) include_type(types[first]->IniName);
				}
			};
			// ObjectTypes also tracks projectiles, animations, overlays, terrain and all technos.
			collect(ObjectTypeClass::ObjectTypes, Objects);
			collect(Weapons, WeaponCount);
			collect(Warheads, WarheadCount);
			collect(HouseTypes, Houses);
			collect(Sides, SideCount);
			collect(SuperWeaponTypes, Supers);
			collect(Tiberiums, Resources);
			for (; Armors < rules.ArmorTypes.Count(); ++Armors) include_type(rules.ArmorTypes.Entries[Armors].Name.c_str());
			for (; Rockets < rules.RocketTypes.Count(); ++Rockets) include_type(rules.RocketTypes.Entries[Rockets].Name.c_str());
			if (added.empty()) return;

			// Existing types can now resolve names that were absent at base load (Payload, WildGrowsInto).
			auto references_new_type = [&](auto const & entry) {
				std::string_view const value = entry->Value;
				for (size_t start = 0; start < value.size();) {
					size_t const end = value.find_first_of(", \t", start);
					if (end != start && added.contains(Type_Key(value.substr(start, end - start)))) return true;
					if (end == std::string_view::npos) break;
					start = end + 1;
				}
				return false;
			};
			for (auto const & section : Overlay.SectionList) {
				if (!Pending.Is_Present(section->Section.c_str())
					&& std::any_of(section->EntryList.begin(), section->EntryList.end(), references_new_type)) {
					Include(section->Section.c_str());
				}
			}
		}
	};

	// Definitive Edition enables smooth car locomotion by default for Attack Cycles (as
	// motorcycles), Attack Buggies, and civilian wheeled vehicles unless overridden away from Drive.
	void Apply_Definitive_Wheeled_Defaults(void)
	{
		if (!Rulesets::Is_Definitive()) {
			return;
		}
		static char const * const _wheeled_units[] = {
			"BIKE", "BGGY", "TRUCKA", "TRUCKB", "BUS", "PICK", "CAR", "WINI",
			// Tokyo Blue-Zone wheeled fleet (smooth car steering & cornering lean)
			"TKKBOX", "TKKOBV", "TKKTR", "TKSHOB", "TKAMBU", "TKKEI", "TKDELV", "TKCLNR",
			"TKSEDN", "TKHATC", "TKMPV", "TKCPEX", "TKCVAN", "TKCROS"
		};
		for (char const * name : _wheeled_units) {
			UnitType const id = UnitTypeClass::From_Name(name);
			if (id != UNIT_NONE && UnitTypes[id] != nullptr && UnitTypes[id]->Locomotor == CLSID_DriveLocomotion) {
				UnitTypes[id]->Locomotor = (std::strcmp(name, "BIKE") == 0) ? CLSID_MotorcycleLocomotion : CLSID_WheeledLocomotion;
			}
		}
	}
}


void Difficulty_Get(CCINIClass const & ini, DifficultyClass & diff, char const * section, bool keep_defaults = false);


// A list read by a fixed number holds that many values; a shorter one repeats its last.
static TypeList<int> Fill_List(TypeList<int> list, int count)
{
	while (list.Count() < count) {
		int const last = list.Count() > 0 ? list[list.Count() - 1] : 0;
		list.Add(last);
	}
	return(list);
}


// A list the game needs an entry of keeps the old one when the new one is empty.
template<typename T>
static TypeList<T> Or_Keep(TypeList<T> const & list, TypeList<T> const & old)
{
	return(list.Count() > 0 ? list : old);
}

/***********************************************************************************************
 * _Scale_To_256 -- Scales a 1..100 number into a 1..255 number.                               *
 *                                                                                             *
 *    This is a helper routine that will take a decimal percentage number and convert it       *
 *    into a game based fixed point number.                                                    *
 *                                                                                             *
 * INPUT:   val   -- Decimal percent number to convert.                                        *
 *                                                                                             *
 * OUTPUT:  Returns with the decimal percent number converted to a game fixed point number.    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/17/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static inline int _Scale_To_256(int val)
{
	val = 100.0 / (MPH_LIGHT_SPEED + 1) * val;
	val = std::min<int>(val, MPH_LIGHT_SPEED);
	return(val);
}


/***********************************************************************************************
 * RulesClass::RulesClass -- Default constructor for rules class object.                       *
 *                                                                                             *
 *    This is the default constructor for the rules class object. Although it initializes the  *
 *    rule data with default values, it is expected that they will all be overridden by the    *
 *    rules control file.                                                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/17/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
RulesClass::RulesClass(void) :
	TurboBoost(1.5),
	AttackInterval(3),
	AttackDelay(5),
	PowerEmergencyFraction(.75),
	AirstripRatio(.12),
	AirstripLimit(5),
	HelipadRatio(.12),
	HelipadLimit(5),
	TeslaRatio(.16),
	TeslaLimit(10),
	AARatio(.14),
	AALimit(10),
	DefenseRatio(.5),
	DefenseLimit(40),
	WarRatio(.1),
	WarLimit(2),
	BarracksRatio(.16),
	BarracksLimit(2),
	RefineryLimit(4),
	HarvestersPerRefinery(),
	IsAIOneHarvesterInSingleplayer(true),
	IsAIRepairBaseNodes(false),
	RefineryRatio(.16),
	BaseSizeAdd(3),
	PowerSurplus(50),
	InfantryReserve(2000),
	InfantryBaseMult(2),
	SoloCrateMoney(2000),
	UnitCrateType(NULL),
	PatrolTime(.016),
	CloakDelay(0),
	GameSpeedBias(1),
	NervousBias(1),
	ExplosionSpread(.5),
	SupressRadius(CELL_LEPTON_W),
	MaxIQ(5),
	IQSuperWeapons(4),
	IQProduction(5),
	IQGuardArea(4),
	IQRepairSell(3),
	IQCrush(2),
	IQScatter(3),
	IQContentScan(4),
	IQAircraft(4),
	IQHarvester(3),
	IQSellBack(2),
	AIBaseSpacing(1),
	SilverCrate(CRATE_HEAL_BASE),
	WoodCrate(CRATE_MONEY),
	CrateMinimum(1),
	CrateMaximum(255),
	LZScanRadius(16*CELL_LEPTON_W),
	FlareAnim(NULL),
	MPMoney(3000),
	MPMaxMoney(10000),
	MPUnitCount(10),
	MPBuildLevel(10),
	IsMPShadowGrow(true),
	IsMPBasesOn(true),
	IsMPTiberiumGrow(true),
	IsMPCrates(true),
	IsMPAIPlayers(false),
	IsMPCaptureTheFlag(false),
	IsMPBridgeDestruction(true),
	DropZoneRadius(4*CELL_LEPTON_W),
	MessageDelay(.6),
	SavourDelay(.03),
	MaxPlayers(MAX_PLAYERS),
	BaseDefenseDelay(.25),
	SuspendPriority(20),
	SuspendDelay(2),
	SurvivorFraction(.5),
	SurvivorDivisor(100),
	ReloadRate(.05),
	AutocreateTime(5),
	BuildupTime(.05),
	HarvesterLoadRate(2),
	HarvesterDumpRate(.016),
	HarvesterUnloadTime(0),
	HarvesterQueuePenalty(0),
	IsHarvesterAutoSeek(false),
	IsHarvesterPreferLastRefinery(false),
	IsSortSuperWeaponsByRecharge(false),
	IsTiberiumModernQueues(false),
	IsRankedRandomStartPositions(false),
	IsInfantryPhysics(false),
	IsFlightDynamics(false),
	IsVehicleDynamics(false),
	AtomDamage(1000),
	Diff(),
	IsComputerParanoid(true),
	IsCurleyShuffle(false),
	IsBlendedFog(true),
	IsCompEasyBonus(true),
	IsFineDifficulty(false),
	IsExplosiveHarvester(false),
	IsHealthBar(true),
	IsAllyReveal(true),
	IsSeparate(false),
	IsTreeTarget(false),
	IsNamed(false),
	IsAutoCrush(false),
	IsSmartDefense(false),
	IsScatter(false),
	GrowthRate(2),
	ShroudRate(4),
	FogRate(.05),
	IceGrowthRate(1),
	VeinGrowthRate(1),
	IceSolidifyDelay(500),
	AmbientLightChangeRate(.2),
	AmbientLightChangeStep(.1),
	CrateTime(10),
	TimerWarning(2),
	NukeTime(14),
	EMPulseTime(5),
	IonCannonTime(10),
	FirestormTime(10),
	SpeakDelay(2),
	DamageDelay(1),
	HarvesterUnderAttackThrottleTime(0.0),
	Gravity(3),
	LeptonsPerSightIncrease(50),
	Incoming(MPH_IMMOBILE),
	MinDamage(1),
	MaxDamage(1000),
	BuildingFlameSpawnBlockFrames(0),
	ExplosionEdgeInclusive(false),
	AircraftExplosionHalfDistanceAirborneOnly(false),
	IceStrength(0),
	RepairStep(5),
	RepairPercent(.25),
	IRepairStep(1),
	RepairRate(.016),
	URepairRate(.016),
	IRepairRate(.016),
	ConditionGreen(1),
	ConditionYellow(.5),
	ConditionRed(.5),
	RandomAnimateTime(.083),
	CloseEnoughDistance(5 * CELL_LEPTON / 2),
	StrayDistance(2 * CELL_LEPTON),
	CrushDistance(3 * CELL_LEPTON / 2),
	CrateRadius(5 * CELL_LEPTON / 2),
	HomingScatter(2 * CELL_LEPTON),
	BallisticScatter(CELL_LEPTON),
	RefundPercent(.5),
	BridgeStrength(1000),
	IsUseBridgeHealth(false),
	BridgeArmor(ARMOR_NONE),
	BuildSpeedBias(1),
	C4Delay(.03),
	RepairThreshhold(1000),
	PathDelay(.016),
	BlockagePathDelay(1 * TICKS_PER_SECOND),
	ContinuousDestinationCheck(false),
	InstantStraightTrackStop(false),
	BalloonHoverPathingFix(true),
	FixPiggybackState(true),
	PreserveGlideOnFire(false),
	VehicleFireOnMove(false),
	MoveDropsTarget(false),
	PatrolGuardsOnArrival(false),
	StickyTakesOrders(false),
	DefenseIdleSweep(false),
	UpgradeQueueLimit(false),
	UpgradeSell(false),
	UpgradeSellRefund(25),
	AircraftLookPerCell(false),
	ReverseMove(false),
	ReverseSpeed(0.75),
	ReverseFireArc(22.5),
	AircraftGiveUpFrames(0),
	AircraftFireWhileMoving(false),
	SpyEffects(false),
	SpyRadarBlackout(45 * TICKS_PER_SECOND),
	SpyPowerBlackout(30 * TICKS_PER_SECOND),
	SpyMoneyStealPercent(50),
	SpyMoneyStealMax(5000),
	ApproachGiveUpFrames(0),
	GuardLeash(false),
	ApproachReplanChase(false),
	PlayerAttackKeepsTarget(false),
	HealerEscort(false),
	HoverMoveWhileTurning(false),
	JumpjetHoldsNearStructures(false),
	HealerGuardRange(2),
	PathBlockageEarlyStart(false),
	AircraftAirToAir(false),
	StreamNeedsClearGround(false),
	SAMTracksWhileTurning(false),
	AnticipateGates(false),
	VeinsGrowOnSlopes(false),
	VeinholeSlopeReach(VeinSlope::SLOPE_REACH_UNLIMITED),
	GroupMoveFormation(false),
	DefenceResponse(0),
	DefenceResponseHealth(0.5),
	ArtilleryDucking(0),
	InfantryFireOnMove(false),
	WallsBlockSight(false),
	SensorArrayReveal(false),
	SensorArrayAccuracy(0),
	HalfCliffSight(HalfCliff::SIGHT_PERCENT_DEFAULT),
	TertiaryWeapons(false),
	MovieTime(.25),
	TiberiumShortScan(6 * CELL_LEPTON),
	TiberiumLongScan(32 * CELL_LEPTON),
	TreeStrength(25),
	TeamDelays(),
	AIHateDelays(),
	DissolveUnfilledTeamDelay(5000),
	AIIonCannonConYardValue(),
	AIIonCannonWarFactoryValue(),
	AIIonCannonPowerValue(),
	AIIonCannonEngineerValue(),
	AIIonCannonThiefValue(),
	AIIonCannonHarvesterValue(),
	AIIonCannonMCVValue(),
	AIIonCannonAPCValue(),
	AIIonCannonBaseDefenseValue(),
	AIIonCannonPlugValue(),
	AIIonCannonHelipadValue(),
	AIIonCannonTempleValue(),
	AIAlternateProductionCreditCutoff(1000),
	MultiplayerAICreditMultipliers(),
	MinimumAIDefensiveTeams(),
	MaximumAIDefensiveTeams(),
	TotalAITeamCap(),
	AIUseTurbineUpgradeChance(1),
	FillEarliestTeamProbability(),
	LightningFrequency(250),
	LightningRandomness(75),
	LightningDamage(500),
	LightningDuration(20),
	LightningDeferment(31),
	CollapseChance(100),
	WeedCapacity(0),
	ExtraUnitLight(0),
	ExtraInfantryLight(0),
	ExtraAircraftLight(0),
	IsRevealByHeight(true),
	IsShroudedSubteranneanMovesAllowed(false),
	IsShroudGrow(false),
	NodAIBuildsWalls(true),
	AIBuildsWalls(true),
	UseMinDefenseRule(true),
	EMPulseSparkles(NULL),
	WebbedInfantry(NULL),
	JumpjetCloakDetectionRadius(0),
	DropPodInfantryMinimum(3),
	DropPodInfantryMaximum(5),
	TalkBubbleTime(5 * TIMER_SECOND),
	PrerequisiteGDIFactory(),
	PrerequisiteNodFactory(),
	CustomPrerequisiteGroups(),
	EngineerCaptureLevel(EngineerMulti::DEFAULT_CAPTURE_LEVEL),
	EngineerDamage(EngineerMulti::DEFAULT_DAMAGE),
	EscortRange(AreaGuardEscort::UNSET),
	AbandonTargetEscortRange(AreaGuardEscort::UNSET),
	IsTiberiumStorage(true),
	IsPersistTagsOnAIDeploy(false),
	IsHasPlayerNormal(false),
	HasPlayerNormalSection(false),
	PlayerNormal(),
	AmmoCrateDamage(100),
	LargeVisceroid(NULL),
	SmallVisceroid(NULL),
	UnloadingHarvester(NULL),
	AttackingAircraftSightRange(5),
	TunnelSpeed(1),
	TiberiumHeal(1.0/60.0),
	HSBuilding(),
	IronCurtains(),
	IronCurtainDuration(IronCurtain::DEFAULT_DURATION),
	IronCurtainRechargeTime(IronCurtain::DEFAULT_RECHARGE_FRAMES),
	IronCurtainFlashRate(IronCurtain::DEFAULT_FLASH_RATE),
	IronCurtainFlashIntensityMultiplier(IronCurtain::DEFAULT_INTENSITY_MULTIPLIER),
	IronCurtainPulseTable(),
	IronCurtainSound(VOC_NONE),
	IsFreeMCV(false),
	IsBerzerkAllowed(false),
	PoseDir(DIR_N),
	DropPodPuff(NULL),
	WaypointAnimationSpeed(12),
	BarrelExplode(NULL),
	BarrelDebris(),
	BarrelParticle(NULL),
	RadarEventColorSpeed(.05f),
	RadarEventMinRadius(5),
	RadarEventSpeed(1),
	RadarEventRotationSpeed(.1f),
	FlashFrameTime(7),
	RadarCombatFlashTime(21),
	MaxWaypointPathLength(15),
	Wake(NULL),
	FlamingInfantry(NULL),
	AITriggerSuccessWeightDelta(1),
	AITriggerFailureWeightDelta(-1),
	AITriggerTrackRecordCoefficient(1),
	VeinholeMonsterStrength(10000),
	MaxVeinholeGrowth(1000),
	VeinholeGrowthRate(100),
	VeinholeShrinkRate(100),
	VeinAttack(NULL),
	VeinDamage(2),
	MaximumQueuedObjects(100),
	AircraftFogReveal(6),
	HeldUnitTimeout(60),
	EnableTriggerKeepsTimer(true),
	PauseRepairs(true),
	AIAntiAirSecondWeapon(true),
	ChargeThroughLowPower(true),
	VehiclesBackOut(true),
	VehiclesKeepDistance(true),
	PrerequisitesRevoke(true),
	PowerPlantToggle(true),
	StopGuardsInPlace(true),
	AvoidTiberium(true),
	TiberiumPathCost(3.0f),
	MapCratesKept(true),
	BuildingLevels(true),
	BuildingLevelCostPercent(BuildingLevel::DEFAULT_COST_PERCENT),
	BuildingLevelReach(BuildingLevel::DEFAULT_REACH),
	BuildingLevelSlopeSpan(BuildingLevel::DEFAULT_SLOPE_SPAN),
	CrateLifeScale(CrateMath::DEFAULT_LIFE_SCALE),
	WoodCrateImg(NULL),
	CrateImg(NULL),
	DropPod(),
	VehicleDropPod(NULL),
	DeadBodies(),
	MetallicDebris(),
	BridgeExplosions(),
	DigSound(VOC_NONE),
	Dig(NULL),
	IonBlast(NULL),
	IonBeam(NULL),
	InfantryExplode(NULL),
	AtmosphereEntry(NULL),
	PrerequisitePower(),
	PrerequisiteFactory(),
	PrerequisiteBarracks(),
	PrerequisiteRadar(),
	PrerequisiteTech(),
	GateUpSound(VOC_NONE),
	GateDownSound(VOC_NONE),
	JumpjetTurnRate(3),
	JumpjetSpeed(30),
	JumpjetClimb(5),
	JumpjetCruiseHeight(400),
	JumpjetAcceleration(.25),
	JumpjetWobblesPerSecond(.25),
	JumpjetWobbleDeviation(40),
	RadarEventSuppressionDistances(),
	RadarEventVisibilityDurations(),
	RadarEventDurations(),
	IonCannonDamage(700),
	RailgunDamageRadius(CELL_LEPTON / 2),
	ZoomInFactor(2),
	ConditionRedSparkingProbability(.02),
	ConditionYellowSparkingProbability(.01),
	TiberiumExplosionDamage(100),
	TiberiumStrength(10),
	MinLowPowerProductionSpeed(.5),
	MultipleFactory(1),
	CraterLevel(4),
	TreeFlammability(.1),
	MissileSpeedVar(.25),
	MissileROTVar(.25),
	DropPodWeapon(NULL),
	VehicleDropPodWeapon(NULL),
	DropPodHeight(1500),
	DropPodSpeed(40),
	DropPodAngle(M_PI/2), /// 90 deg
	ScrollMultiplier(1),
	CrewEscape(.5),
	ShakeScreen(400),
	HoverHeight(120),
	HoverBob(30),
	HoverBoost(1.3),
	HoverAcceleration(.03),
	HoverBrake(.03),
	HoverDampen(.8),
	PlacementDelay(.05),
	ExplosiveVoxelDebris(),
	TireVoxelDebris(NULL),
	ScrapVoxelDebris(NULL),
	BridgeVoxelMax(3),
	CloakingStages(9),
	RevealTriggerRadius(5),
	IceCrackingWeight(2),
	IceBreakingWeight(4),
	IceCrackSounds(),
	CliffBackImpassability(0),
	VeteranRatio(10),
	VeteranCombat(1),
	VeteranSpeed(1),
	VeteranSight(1),
	VeteranArmor(1),
	VeteranROF(1),
	VeteranCap(1),
	GrantedVeterancyCap(2),
	RankBonusesGrantedVeterancyCap(-1),
	RankBonuses(true),
	CloakSound(VOC_NONE),
	SellSound(VOC_NONE),
	GameClosed(VOC_NONE),
	IncomingMessage(VOC_NONE),
	SystemError(VOC_NONE),
	OptionsChanged(VOC_NONE),
	GameForming(VOC_NONE),
	PlayerLeft(VOC_NONE),
	PlayerJoined(VOC_NONE),
	Construction(VOC_NONE),
	CreditTicks(),
	CrumbleSound(VOC_NONE),
	BuildingSlam(VOC_NONE),
	RadarOn(VOC_NONE),
	RadarOff(VOC_NONE),
	ScoldSound(VOC_NONE),
	TeslaCharge(VOC_NONE),
	TeslaZap(VOC_NONE),
	GenericClick(VOC_NONE),
	GenericBeep(VOC_NONE),
	BlowupSound(VOC_NONE),
	HealCrateSound(VOC_NONE),
	ChuteSound(VOC_NONE),
	StopSound(VOC_NONE),
	GuardSound(VOC_NONE),
	ScatterSound(VOC_NONE),
	DeploySound(VOC_NONE),
	LightningSound(VOC_NONE),
	VoxelLightAzimuth(VoxelLight::DEFAULT_AZIMUTH_DEG),
	VoxelLightElevation(VoxelLight::DEFAULT_ELEVATION_DEG),
	VoxelShadowOffset(VoxelLight::DEFAULT_SHADOW_OFFSET),
	MaxPips(PipStyle::DEFAULT_GLOBAL_MAX_PIPS),
	WeedPipIndex(ResourcePips::DEFAULT_WEED_PIP_INDEX),
	WorstLowPowerBuildRateCoefficient(.3),
	BestLowPowerBuildRateCoefficient(.75),
	WallBuildSpeedCoefficient(.5),
	ChargeToDrainRatio(3),
	DamageToFirestormDamageCoefficient(.1),
	TrackedUphill(1),
	TrackedDownhill(1),
	WheeledUphill(1),
	WheeledDownhill(1),
	SpotlightMovementRadius(2000),
	SpotlightLocationRadius(1000),
	SpotlightSpeed(.05),
	SpotlightAcceleration(.005),
	SpotlightAngle(20),
	SpotlightRadius(175),
	WindDirection(FACING_NONE),
	CameraRange(9*CELL_LEPTON_W),
	FlightLevel(500),
	BuildingDrop(VOC_NONE),
	Scorches(),
	Scorches1(),
	Scorches2(),
	Scorches3(),
	Scorches4(),
	Craters(),
	RepairBay(NULL),
	GDIGateOne(NULL),
	GDIGateTwo(NULL),
	NodGateOne(NULL),
	NodGateTwo(NULL),
	WallTower(NULL),
	GDIPowerPlant(NULL),
	GDIPowerTurbine(NULL),
	NodRegularPower(NULL),
	NodAdvancedPower(NULL),
	GDIFirestormGenerator(NULL),
	GDIHunterSeeker(NULL),
	NodHunterSeeker(NULL),
	BuildConst(),
	BuildPower(),
	BuildRefinery(),
	BuildBarracks(),
	BuildTech(),
	BuildWeapons(),
	BuildDefense(),
	BuildPDefense(),
	BuildAA(),
	BuildHelipad(),
	BuildRadar(),
	ConcreteWalls(),
	NSGates(),
	EWGates(),
	GDIWallDefense(6),
	GDIWallDefenseCoefficient(3),
	NodBaseDefenseCoefficient(1),
	GDIBaseDefenseCoefficient(1),
	ComputerBaseDefenseResponse(3),
	AIDetectDisguise(false),
	MaximumBaseDefenseValue(60),
	BaseUnit(NULL),
	BaseUnitNames{},
	BaseUnitNameCount(0),
	HarvesterUnit(),
	PadAircraft(),
	OnFire(),
	TreeFire(),
	Smoke1(NULL),
	Smoke2(NULL),
	FirestormActiveAnim(NULL),
	FirestormIdleAnim(NULL),
	FirestormAirAnim(NULL),
	FirestormGroundAnim(NULL),
	MoveFlash(NULL),
	BombParachute(NULL),
	Parachute(NULL),
	SplashList(),
	SmallFire(NULL),
	LargeFire(NULL),
	Paratrooper(NULL),
	Disguise(NULL),
	Technician(NULL),
	Engineer(NULL),
	Pilot(NULL),
	Crew(NULL),
	FlameDamage(NULL),
	FlameDamage2(NULL),
	NukeWarhead(NULL),
	NukeProjectile(NULL),
	NukeDown(NULL),
	EMPulseWarhead(NULL),
	EMPulseProjectile(NULL),
	C4Warhead(NULL),
	IonCannonWarhead(NULL),
	FirestormWarhead(NULL),
	VeinholeWarhead(NULL),
	IonStormWarhead(NULL),
	VeinholeTypeClass(NULL),
	DefaultLargeGreySmokeSystem(NULL),
	DefaultSmallGreySmokeSystem(NULL),
	DefaultSparkSystem(NULL),
	DefaultLargeRedSmokeSystem(NULL),
	DefaultSmallRedSmokeSystem(NULL),
	DefaultDebrisSmokeSystem(NULL),
	DefaultFireStreamSystem(NULL),
	DefaultFirestormExplosionSystem(NULL),
	DefaultTestParticleSystem(NULL),
	DefaultRepairParticleSystem(NULL),
	MyEffectivenessCoefficientDefault(0),
	TargetEffectivenessCoefficientDefault(0),
	TargetSpecialThreatCoefficientDefault(0),
	TargetStrengthCoefficientDefault(0),
	TargetDistanceCoefficientDefault(0),
	DumbMyEffectivenessCoefficient(0),
	DumbTargetEffectivenessCoefficient(0),
	DumbTargetSpecialThreatCoefficient(0),
	DumbTargetStrengthCoefficient(0),
	DumbTargetDistanceCoefficient(0),
	EnemyHouseThreatBonus(0),
	HunterSeekerDetonateProximity(0),
	HunterSeekerDescendProximity(0),
	HunterSeekerDescentSpeed(0),
	HunterSeekerAscentSpeed(0),
	HunterSeekerEmergeSpeed(0),
	SelfHealInfantryAmount(20),
	SelfHealInfantryFrames(50),
	SelfHealUnitAmount(5),
	SelfHealUnitFrames(75),
	NightAccuracyPenalty(0),
	NightScatterMax(CELL_LEPTON),
	ProneHoldDetection(100),
	MovingFireScatter(CELL_LEPTON / 2),
	MovingFireMissChance(25),
	AirToAirDamage(100),
	DustStormSightPercent(60),
	BlizzardSightPercent(45),
	WindGasDriftScale(0),
	RainGasWashoutPercent(0),
	MudWheelSpeedPercent(100),
	BlizzardOffroadSpeedPercent(100),
	LightCountersNightPenalty(0),
	HeavyRainSightPercent(100),
	NightSightPercent(100),
	BlizzardAirPenaltyPercent(0),
	WindBallisticDrift(0),
	IonStormAutoRTBAI(false),
	IonStormTiberiumGrowthPercent(100),
	DryLightningTreeFire(false)
{
	for (int value : IronCurtain::DEFAULT_PULSE_TABLE) {
		IronCurtainPulseTable.Add(value);
	}
}


/// <summary>
/// Destructor for the rules class object.
/// The rules own nothing that needs releasing -- the type objects they point at belong to
/// their own heaps and outlive the rules.
/// </summary>
RulesClass::~RulesClass(void)
{

}


/// <summary>
/// Builds the game's rule data from scratch.
/// This routine wipes every object type heap clean, reloads the art database, and then
/// processes the rule file supplied. The Firestorm and language specific rule files are
/// layered over the top afterwards, so that each may override what came before it.
/// </summary>
/// <remarks>Every type object in the game is destroyed here, so nothing may be holding a
/// pointer to one when this routine is called.</remarks>
void RulesClass::Initialize(CCINIClass const & ini)
{
	UIControls.Release_Color_Scheme_References();
	while (ColorSchemes.Count()) {
		delete ColorSchemes[0];
	}
	while (TeamTypes.Count()) {
		delete TeamTypes[0];
	}
	while (TaskForces.Count()) {
		delete TaskForces[0];
	}
	while (ScriptTypes.Count()) {
		delete ScriptTypes[0];
	}
	while (OverlayTypes.Count()) {
		delete OverlayTypes[0];
	}
	while (SmudgeTypes.Count()) {
		delete SmudgeTypes[0];
	}
	while (TerrainTypes.Count()) {
		delete TerrainTypes[0];
	}
	while (InfantryTypes.Count()) {
		delete InfantryTypes[0];
	}
	while (UnitTypes.Count()) {
		delete UnitTypes[0];
	}
	while (AircraftTypes.Count()) {
		delete AircraftTypes[0];
	}
	while (BulletTypes.Count()) {
		delete BulletTypes[0];
	}
	while (BuildingTypes.Count()) {
		delete BuildingTypes[0];
	}
	while (SuperWeaponTypes.Count()) {
		delete SuperWeaponTypes[0];
	}
	while (AnimTypes.Count()) {
		delete AnimTypes[0];
	}
	while (Weapons.Count()) {
		delete Weapons[0];
	}
	while (::Warheads.Count()) {
		delete ::Warheads[0];
	}
	while (VoxelAnimTypes.Count()) {
		delete VoxelAnimTypes[0];
	}
	while (ParticleTypes.Count()) {
		delete ParticleTypes[0];
	}
	while (ParticleSystemTypes.Count()) {
		delete ParticleSystemTypes[0];
	}
	while (::Houses.Count()) {
		delete ::Houses[0];
	}
	while (HouseTypes.Count()) {
		delete HouseTypes[0];
	}

	WebbedInfantry = NULL;
	PrerequisiteGDIFactory.Clear();
	PrerequisiteNodFactory.Clear();
	CustomPrerequisiteGroups.clear();
	ArmorTypes.Reset();
	RocketTypes.Reset();

	Apply_Base_Art_Overlays();

	// Every scenario starts from the code defaults, so a value one ruleset or one map sets does not carry over.
	*this = RulesClass();
	std::fill(std::begin(MissionControl), std::end(MissionControl), MissionControlClass());
	std::fill(std::begin(Ground), std::end(Ground), GroundType());
	std::fill(std::begin(CrateData), std::end(CrateData), 0.0);
	StartDelivery::Default_Settings();
	EngineerCaptureLevel = EngineerMulti::DEFAULT_CAPTURE_LEVEL;
	EngineerDamage = EngineerMulti::DEFAULT_DAMAGE;
	EscortRange = AreaGuardEscort::UNSET;
	AbandonTargetEscortRange = AreaGuardEscort::UNSET;
	IsTiberiumStorage = true;
	IsPersistTagsOnAIDeploy = false;
	IsHasPlayerNormal = false;
	HasPlayerNormalSection = false;
	PlayerNormal = Diff[DIFF_NORMAL];
	HarvestersPerRefinery.Clear();
	IsAIOneHarvesterInSingleplayer = true;
	IsAIRepairBaseNodes = false;
	IsUseBridgeHealth = false;
	BridgeArmor = ARMOR_NONE;
	IronCurtains.Clear();
	IronCurtainDuration = IronCurtain::DEFAULT_DURATION;
	IronCurtainRechargeTime = IronCurtain::DEFAULT_RECHARGE_FRAMES;
	IronCurtainFlashRate = IronCurtain::DEFAULT_FLASH_RATE;
	IronCurtainFlashIntensityMultiplier = IronCurtain::DEFAULT_INTENSITY_MULTIPLIER;
	IronCurtainPulseTable.Clear();
	for (int value : IronCurtain::DEFAULT_PULSE_TABLE) {
		IronCurtainPulseTable.Add(value);
	}
	IronCurtainSound = VOC_NONE;
	EnableTriggerKeepsTimer = true;
	PauseRepairs = true;
	AIAntiAirSecondWeapon = true;
	ChargeThroughLowPower = true;
	VehiclesBackOut = true;
	VehiclesKeepDistance = true;
	PrerequisitesRevoke = true;
	PowerPlantToggle = true;
	StopGuardsInPlace = true;
	AvoidTiberium = true;
	TiberiumPathCost = 3.0f;
	MapCratesKept = true;
	BuildingLevels = true;
	BuildingLevelCostPercent = BuildingLevel::DEFAULT_COST_PERCENT;
	BuildingLevelReach = BuildingLevel::DEFAULT_REACH;
	BuildingLevelSlopeSpan = BuildingLevel::DEFAULT_SLOPE_SPAN;
	CrateLifeScale = CrateMath::DEFAULT_LIFE_SCALE;
	ApproachGiveUpFrames = 0;
	GuardLeash = false;
	ApproachReplanChase = false;
	PlayerAttackKeepsTarget = false;
	HealerEscort = false;
	HoverMoveWhileTurning = false;
	JumpjetHoldsNearStructures = false;
	HealerGuardRange = 2;
	PathBlockageEarlyStart = false;
	AircraftAirToAir = false;
	StreamNeedsClearGround = false;
	SAMTracksWhileTurning = false;
	AnticipateGates = false;
	VeinsGrowOnSlopes = false;
	VeinholeSlopeReach = VeinSlope::SLOPE_REACH_UNLIMITED;
	GroupMoveFormation = false;
	DefenceResponse = 0;
	DefenceResponseHealth = 0.5;
	ArtilleryDucking = 0;
	InfantryFireOnMove = false;
	WallsBlockSight = false;
	SensorArrayReveal = false;
	SensorArrayAccuracy = 0;
	HalfCliffSight = HalfCliff::SIGHT_PERCENT_DEFAULT;
	TertiaryWeapons = false;
	NightAccuracyPenalty = 0;
	WindGasDriftScale = 0;
	RainGasWashoutPercent = 0;
	MudWheelSpeedPercent = 100;
	BlizzardOffroadSpeedPercent = 100;
	LightCountersNightPenalty = 0;
	HeavyRainSightPercent = 100;
	NightSightPercent = 100;
	BlizzardAirPenaltyPercent = 0;
	WindBallisticDrift = 0;
	IonStormAutoRTBAI = false;
	IonStormTiberiumGrowthPercent = 100;
	DryLightningTreeFire = false;
	ProneHoldDetection = 100;
	AirToAirDamage = 100;
	HarvesterUnloadTime = 0;
	HarvesterQueuePenalty = 0;
	IsHarvesterAutoSeek = false;
	IsHarvesterPreferLastRefinery = false;
	IsSortSuperWeaponsByRecharge = false;
	IsTiberiumModernQueues = false;
	IsRankedRandomStartPositions = false;
	IsInfantryPhysics = false;
	IsFlightDynamics = false;
	IsVehicleDynamics = false;
	GrantedVeterancyCap = 2;
	RankBonusesGrantedVeterancyCap = -1;
	RankBonuses = true;
	for (int index = 0; index < RANK_BONUS_CLASS_COUNT; index++) {
		VeteranBonuses[index] = AbilityFlagsType();
		EliteBonuses[index] = AbilityFlagsType();
	}
	ContinuousDestinationCheck = false;
	InstantStraightTrackStop = false;
	PreserveGlideOnFire = false;
	VehicleFireOnMove = false;
	MoveDropsTarget = false;
	PatrolGuardsOnArrival = false;
	StickyTakesOrders = false;
	DefenseIdleSweep = false;
	UpgradeQueueLimit = false;
	UpgradeSell = false;
	UpgradeSellRefund = 25;
	AircraftLookPerCell = false;
	ReverseMove = false;
	ReverseSpeed = 0.75;
	ReverseFireArc = 22.5;
	HarvesterUnderAttackThrottleTime = 0.0;
	VoxelLightAzimuth = VoxelLight::DEFAULT_AZIMUTH_DEG;
	VoxelLightElevation = VoxelLight::DEFAULT_ELEVATION_DEG;
	VoxelShadowOffset = VoxelLight::DEFAULT_SHADOW_OFFSET;
	MaxPips = PipStyle::DEFAULT_GLOBAL_MAX_PIPS;
	WeedPipIndex = ResourcePips::DEFAULT_WEED_PIP_INDEX;
	AIOverhaul = AIOverhaulRules{};
	AISearch = AISearchRules{};
	Attack = AIAttack::Values{};
	Army = AIArmy::Values{};
	Learn = AILearn::Values{};
	Styles = AIStyles::Values{};
	Profile = AIProfile::Values{};
	Tactics = AITactics::Values{};
	Base = AIBase::Values{};

	MaximumQueuedObjects = 5;
	VeteranCap = 1;
	SelfHealInfantryAmount = 20;
	SelfHealInfantryFrames = 50;
	SelfHealUnitAmount = 5;
	SelfHealUnitFrames = 75;
	AircraftGiveUpFrames = 0;
	AircraftFireWhileMoving = false;
	SpyEffects = false;
	SpyRadarBlackout = 45 * TICKS_PER_SECOND;
	SpyPowerBlackout = 30 * TICKS_PER_SECOND;
	SpyMoneyStealPercent = 50;
	SpyMoneyStealMax = 5000;

	RailTraffic::Reset_Rules();
	CCINIClass const * const yrini = Rulesets::Is_Definitive() ? Load_Cached_Overlay_INI("YRPARITY.INI", "YRPARITY_COMPLETE.INI") : nullptr;
	bool const merged = yrini && Has_Parity_Rules(ini, *yrini);
	if (merged) {
		// The match rebuilds ArtINI separately, before object types read their art.
		ArtINI.Merge_From(*yrini, "YRPARITY.INI");
		++_ArtGeneration;
	}
	Heap_Maximums(ini);
	Addition(ini);
	Sidebar_Order_Reset();

	std::unique_ptr<ParityDelta> delta;
	if (merged) delta = std::make_unique<ParityDelta>(*yrini, *this);
	auto apply_before_parity = [&](CCINIClass const & layer) {
		if (delta) {
			for (auto const & section : layer.SectionList) {
				delta->Include(section->Section.c_str());
			}
			// TiberiumClass::Process visits resources through their numbered list.
			delta->Include("Tiberiums");
		}
		Addition(layer);
	};

	CCFileClass langfile("LANGRULE.INI");
	bool const lang_available = langfile.Is_Available() == true;
	if (lang_available) {
		CCINIClass langini;
		int const load_result = langini.Load(langfile, LangRulesLoad::USE_DIGEST_CHECK);
		LangRulesLoad::Outcome const outcome = LangRulesLoad::Evaluate_Load(lang_available, load_result);
		if (LangRulesLoad::Should_Apply(outcome)) {
			DebugString("Processing LangRule.ini\n");
			apply_before_parity(langini);
		} else {
			DebugString("RulesClass::Initialize: ignoring malformed LANGRULE.INI (Load=%d)\n", load_result);
		}
	}

	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		float const before_capture = EngineerCaptureLevel;
		float const before_damage = EngineerDamage;
		apply_before_parity(Rulesets::Firestorm_Rules());
		EngineerMulti::Normalize_Firestorm_Defaults(before_capture, before_damage, EngineerCaptureLevel, EngineerDamage);
	}

	if (CCINIClass const * langfs = Load_Cached_Overlay_INI("LANGFS.INI")) {
		apply_before_parity(*langfs);
	}

	if (yrini) {
		if (delta) delta->Include_New_Types(*this);
		if (!delta || delta->Pending.Is_Loaded()) {
			// If chatter audio (EXPAND97.MIX) is not mounted (e.g. public package), keep stock unit voice lists
			// so YRPARITY.INI's Voice*=<none> clears do not leave core units silent.
			bool const keep_stock_voices = !UnitChatter::Has_Audio_Samples();
			struct SavedVoices {
				std::vector<int> Select;
				std::vector<int> Move;
				std::vector<int> Attack;
			};
			auto save_list = [](TypeList<int> const & src) {
				std::vector<int> out;
				out.reserve(src.Count());
				for (int j = 0; j < src.Count(); ++j) out.push_back(src[j]);
				return out;
			};
			auto restore_list = [](TypeList<int> & dst, std::vector<int> const & src) {
				if (dst.Count() != 0 || src.empty()) return;
				for (int v : src) dst.Add(v);
			};
			std::vector<SavedVoices> unit_voices, inf_voices, air_voices, bld_voices;
			if (keep_stock_voices) {
				unit_voices.reserve(UnitTypes.Count());
				for (int i = 0; i < UnitTypes.Count(); ++i) unit_voices.push_back({save_list(UnitTypes[i]->VoiceSelect), save_list(UnitTypes[i]->VoiceMove), save_list(UnitTypes[i]->VoiceAttack)});
				inf_voices.reserve(InfantryTypes.Count());
				for (int i = 0; i < InfantryTypes.Count(); ++i) inf_voices.push_back({save_list(InfantryTypes[i]->VoiceSelect), save_list(InfantryTypes[i]->VoiceMove), save_list(InfantryTypes[i]->VoiceAttack)});
				air_voices.reserve(AircraftTypes.Count());
				for (int i = 0; i < AircraftTypes.Count(); ++i) air_voices.push_back({save_list(AircraftTypes[i]->VoiceSelect), save_list(AircraftTypes[i]->VoiceMove), save_list(AircraftTypes[i]->VoiceAttack)});
				bld_voices.reserve(BuildingTypes.Count());
				for (int i = 0; i < BuildingTypes.Count(); ++i) bld_voices.push_back({save_list(BuildingTypes[i]->VoiceSelect), save_list(BuildingTypes[i]->VoiceMove), save_list(BuildingTypes[i]->VoiceAttack)});
			}
			if (delta) {
				do {
					Addition(delta->Pending);
					delta->Pending.Clear();
					// A unit can introduce a weapon that in turn introduces a projectile or warhead.
					delta->Include_New_Types(*this);
				} while (delta->Pending.Is_Loaded());
			} else {
				ArtINI.Merge_From(*yrini, "YRPARITY.INI");
				++_ArtGeneration;
				Addition(*yrini);
			}
			if (keep_stock_voices) {
				for (int i = 0; i < (int)unit_voices.size() && i < UnitTypes.Count(); ++i) {
					restore_list(UnitTypes[i]->VoiceSelect, unit_voices[i].Select);
					restore_list(UnitTypes[i]->VoiceMove, unit_voices[i].Move);
					restore_list(UnitTypes[i]->VoiceAttack, unit_voices[i].Attack);
				}
				for (int i = 0; i < (int)inf_voices.size() && i < InfantryTypes.Count(); ++i) {
					restore_list(InfantryTypes[i]->VoiceSelect, inf_voices[i].Select);
					restore_list(InfantryTypes[i]->VoiceMove, inf_voices[i].Move);
					restore_list(InfantryTypes[i]->VoiceAttack, inf_voices[i].Attack);
				}
				for (int i = 0; i < (int)air_voices.size() && i < AircraftTypes.Count(); ++i) {
					restore_list(AircraftTypes[i]->VoiceSelect, air_voices[i].Select);
					restore_list(AircraftTypes[i]->VoiceMove, air_voices[i].Move);
					restore_list(AircraftTypes[i]->VoiceAttack, air_voices[i].Attack);
				}
				for (int i = 0; i < (int)bld_voices.size() && i < BuildingTypes.Count(); ++i) {
					restore_list(BuildingTypes[i]->VoiceSelect, bld_voices[i].Select);
					restore_list(BuildingTypes[i]->VoiceMove, bld_voices[i].Move);
					restore_list(BuildingTypes[i]->VoiceAttack, bld_voices[i].Attack);
				}
			}
		}
		Sidebar_Order_Read(*yrini);
	}

	// The Tiberium Spike is a Definitive tech structure the map generator places; the modes
	// that pay from spikes list the same file again.
	if (Rulesets::Is_Definitive()) {
		if (CCINIClass const * spikeini = Load_Cached_Overlay_INI("TSPIKE.INI")) {
			ArtINI.Merge_From(*spikeini, "TSPIKE.INI");
			++_ArtGeneration;
			Addition(*spikeini);
		}
	}

	// HTOL aircraft and airstrips are skirmish-only when the HTOL demo toggle or HTOL benchmark is active.
	if (Rulesets::Is_Definitive() && Session.Type == GAME_SKIRMISH && (Dev_Htol_Demo_Enabled() || Benchplay_Is_Htol_Test())) {
		if (CCINIClass const * htolini = Load_Cached_Overlay_INI("HTOL.INI")) {
			ArtINI.Merge_From(*htolini, "HTOL.INI");
			++_ArtGeneration;
			Addition(*htolini);
			Sidebar_Order_Read(*htolini);
		}
	}

	bool const is_skirmish_mode = (Session.Type == GAME_SKIRMISH || Session.Type == GAME_WDT);
	bool const is_mp_mode = (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET);

	IsFlightDynamics = Dev_Flight_Dynamics_Sim_Active(
		Rulesets::Is_Definitive(),
		is_skirmish_mode,
		is_mp_mode,
		DevOptions.Enabled,
		DevOptions.FlightDynamics,
		Benchplay_Is_Flight_Test());

	IsVehicleDynamics = Dev_Vehicle_Dynamics_Sim_Active(
		Rulesets::Is_Definitive(),
		is_skirmish_mode,
		is_mp_mode,
		DevOptions.Enabled,
		DevOptions.VehicleDynamics,
		Benchplay_Is_Vehicle_Test());

	// The match's mode has the last word on the rules.
	CCINIClass modeini;
	if (GameModes::Rules_Overlay(modeini)) {
		if (GameModes::Art_Overlay(ArtINI)) {
			++_ArtGeneration;
		}
		Addition(modeini);
		Sidebar_Order_Read(modeini);
	}

	IsInfantryPhysics = ini.Get_Bool("General", "InfantryPhysics", false);
	if (modeini.Is_Present("General", "InfantryPhysics")) {
		IsInfantryPhysics = modeini.Get_Bool("General", "InfantryPhysics", IsInfantryPhysics);
	}
	int const infphys_override = Benchplay_Infantry_Physics_Override();
	if (infphys_override >= 0) {
		IsInfantryPhysics = (infphys_override == 1);
	} else if (Session.Type == GAME_SKIRMISH && DevOptions.Enabled && !DevOptions.InfantryPhysics) {
		IsInfantryPhysics = false;
	}

	Apply_Definitive_Wheeled_Defaults();
	Apply_Voxel_Light();
}


/***********************************************************************************************
 * RulesClass::Process -- Fetch the bulk of the rule data from the control file.               *
 *                                                                                             *
 *    This routine will fetch the rule data from the control file.                             *
 *                                                                                             *
 * INPUT:   file  -- Reference to the rule file to process.                                    *
 *                                                                                             *
 * OUTPUT:  bool; Was the rule file processed?                                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/17/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Addition(CCINIClass const & ini)
{
	BStart(BENCH_RULES);

	Color_Schemes(ini);
	Do_HouseTypes(ini);
	Do_Sides(ini);
	Read_Armor_Types(ini);
	Do_OverlayTypes(ini);
	Do_SuperWeaponTypes(ini);
	Do_WarheadTypes(ini);
	Do_SmudgeTypes(ini);
	Do_TerrainTypes(ini);
	Do_BuildingTypes(ini);
	Do_VehicleTypes(ini);
	Do_AircraftTypes(ini);
	Do_InfantryTypes(ini);
	Do_AnimTypes(ini);
	Do_VoxelAnimTypes(ini);
	Do_ParticleTypes(ini);
	Do_ParticleSystemTypes(ini);
	Read_Rocket_Types(ini);

	Jumpjet_Controls(ini);
	MPlayer(ini);
	AI(ini);
	Powerups(ini);
	Land_Types(ini);
	IQ(ini);

	General(ini);
	Read_Prerequisite_Groups(ini);
	int const gravity_before = Gravity;
	Objects(ini);
	Difficulty(ini);
	Crate_Rules(ini);
	Combat_Damage(ini);
	Audio_Visual_Rules(ini);
	if (Gravity != gravity_before) {
		for (int windex = 0; windex < Weapons.Count(); windex++) {
			Weapons[windex]->Init_Max_Speed();
		}
	}
	Special_Weapons(ini);

	if (ini.Is_Present("Hover")) {
		PreserveGlideOnFire = ini.Get_Bool("Hover", "PreserveGlideOnFire", PreserveGlideOnFire);
	}
	RailTraffic::Read_Rules(ini);
	bool result = TiberiumClass::Process(ini);
	TiberiumFlora::Rules_Changed();

	BEnd(BENCH_RULES);

	return(result);
}


/// <summary>
/// Applies scenario TechLevel=-1 bans authored against stock unit IDs (LPST, MCV) to the
/// Definitive Edition Nod split variants (NLPST, NMCV) unless overridden in the map INI.
/// </summary>
void RulesClass::Mirror_Split_Bans(CCINIClass const & ini) const
{
	if (!Rulesets::Is_Definitive()) {
		return;
	}
	for (auto const & entry : TechCapture::SplitBans) {
		if (!ini.Is_Present(entry.Base, "TechLevel") || ini.Is_Present(entry.Split, "TechLevel")) {
			continue;
		}
		UnitType const base_id = UnitTypeClass::From_Name(entry.Base);
		UnitType const split_id = UnitTypeClass::From_Name(entry.Split);
		if (base_id != UNIT_NONE && split_id != UNIT_NONE
			&& UnitTypes[base_id] != NULL && UnitTypes[split_id] != NULL
			&& UnitTypes[base_id]->Level < 0) {
			UnitTypes[split_id]->Level = UnitTypes[base_id]->Level;
		}
	}
}


/// <summary>
/// Fetches the special weapon control values.
/// These are the warheads, projectiles and animations the nuclear missile and the EM pulse
/// are built from. Every warhead in the game is given a chance to reread itself here as
/// well, since the special weapons can redefine what the ordinary ones do.
/// </summary>
/// <returns>bool; Was a special weapons section found in the control file?</returns>
bool RulesClass::Special_Weapons(CCINIClass const & ini)
{
	static char const * const SPECIALWEAPONS = "SpecialWeapons";
	if (ini.Is_Present(SPECIALWEAPONS)) {
		HSBuilding = TGet_TypeList<BuildingTypeClass>(ini, SPECIALWEAPONS, "HSBuilding", HSBuilding);
		NukeWarhead = TGet_Class(ini, SPECIALWEAPONS, "NukeWarhead", NukeWarhead);
		NukeProjectile = TGet_Class(ini, SPECIALWEAPONS, "NukeProjectile", NukeProjectile);
		NukeDown = TGet_Class(ini, SPECIALWEAPONS, "NukeDown", NukeDown);
		EMPulseWarhead = TGet_Class(ini, SPECIALWEAPONS, "EMPulseWarhead", EMPulseWarhead);
		EMPulseProjectile = TGet_Class(ini, SPECIALWEAPONS, "EMPulseProjectile", EMPulseProjectile);
		for (int i = 0; i < ::Warheads.Count(); i++) {
			::Warheads[i]->Read_INI(ini);
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the audio and visual control values.
/// This is the catch-all section for presentation -- the sounds the interface plays, the
/// animations attached to smoke, fire, parachutes and drop pods, the shroud and fog rates,
/// and the extra lighting the various object kinds are drawn with.
/// </summary>
/// <returns>bool; Was an audio visual section found in the control file?</returns>
void RulesClass::Read_Vehicle_Drop_Pod(CCINIClass const & ini)
{
	static char const * const AUDIOVISUAL = "AudioVisual";
	static char const * const GENERAL = "General";
	if (ini.Is_Present(AUDIOVISUAL)) {
		VehicleDropPod = TGet_Class(ini, AUDIOVISUAL, "VehicleDropPod", VehicleDropPod);
	}
	if (ini.Is_Present(GENERAL)) {
		VehicleDropPodWeapon = TGet_Class(ini, GENERAL, "VehicleDropPodWeapon", VehicleDropPodWeapon);
	}
}


bool RulesClass::Audio_Visual_Rules(CCINIClass const & ini)
{
	static char const * const AUDIOVISUAL = "AudioVisual";
	if (ini.Is_Present(AUDIOVISUAL)) {
		UnloadingHarvester = TGet_Class(ini, AUDIOVISUAL, "UnloadingHarvester", UnloadingHarvester);
		PoseDir = (Dir256)ini.Get_Int(AUDIOVISUAL, "PoseDir", PoseDir);
		DropPodPuff = TGet_Class(ini, AUDIOVISUAL, "DropPodPuff", DropPodPuff);
		WaypointAnimationSpeed = ini.Get_Int(AUDIOVISUAL, "WaypointAnimationSpeed", WaypointAnimationSpeed);
		BarrelExplode = TGet_Class(ini, AUDIOVISUAL, "BarrelExplode", BarrelExplode);
		BarrelDebris = TGet_TypeList<VoxelAnimTypeClass>(ini, AUDIOVISUAL, "BarrelDebris", BarrelDebris);
		BarrelParticle = TGet_Class(ini, AUDIOVISUAL, "BarrelParticle", BarrelParticle);
		Wake = TGet_Class(ini, AUDIOVISUAL, "Wake", Wake);
		FlamingInfantry = TGet_Class(ini, AUDIOVISUAL, "FlamingInfantry", FlamingInfantry);
		VeinAttack = TGet_Class(ini, AUDIOVISUAL, "VeinAttack", VeinAttack);
		DropPod = TGet_TypeList<AnimTypeClass>(ini, AUDIOVISUAL, "DropPod", DropPod);
		VehicleDropPod = TGet_Class(ini, AUDIOVISUAL, "VehicleDropPod", VehicleDropPod);
		DigSound = ini.Get_VocType(AUDIOVISUAL, "DigSound", DigSound);
		Dig = TGet_Class(ini, AUDIOVISUAL, "Dig", Dig);
		IonBlast = TGet_Class(ini, AUDIOVISUAL, "IonBlast", IonBlast);
		IonBeam = TGet_Class(ini, AUDIOVISUAL, "IonBeam", IonBeam);
		InfantryExplode = TGet_Class(ini, AUDIOVISUAL, "InfantryExplode", InfantryExplode);
		AtmosphereEntry = TGet_Class(ini, AUDIOVISUAL, "AtmosphereEntry", AtmosphereEntry);
		GateUpSound = ini.Get_VocType(AUDIOVISUAL, "GateUp", GateUpSound);
		GateDownSound = ini.Get_VocType(AUDIOVISUAL, "GateDown", GateDownSound);
		IsShroudGrow = ini.Get_Bool(AUDIOVISUAL, "ShroudGrow", IsShroudGrow);
		ScrollMultiplier = ini.Get_Float(AUDIOVISUAL, "ScrollMultiplier", ScrollMultiplier);
		ShakeScreen = ini.Get_Int(AUDIOVISUAL, "ShakeScreen", ShakeScreen);
		CloakSound = ini.Get_VocType(AUDIOVISUAL, "CloakSound", CloakSound);
		SellSound = ini.Get_VocType(AUDIOVISUAL, "SellSound", SellSound);
		GameClosed = ini.Get_VocType(AUDIOVISUAL, "GameClosed", GameClosed);
		IncomingMessage = ini.Get_VocType(AUDIOVISUAL, "IncomingMessage", IncomingMessage);
		SystemError = ini.Get_VocType(AUDIOVISUAL, "SystemError", SystemError);
		OptionsChanged = ini.Get_VocType(AUDIOVISUAL, "OptionsChanged", OptionsChanged);
		GameForming = ini.Get_VocType(AUDIOVISUAL, "GameForming", GameForming);
		PlayerLeft = ini.Get_VocType(AUDIOVISUAL, "PlayerLeft", PlayerLeft);
		PlayerJoined = ini.Get_VocType(AUDIOVISUAL, "PlayerJoined", PlayerJoined);
		Construction = ini.Get_VocType(AUDIOVISUAL, "Construction", Construction);
		CreditTicks = ini.Get_VocType_List(ini, AUDIOVISUAL, "CreditTicks", CreditTicks);
		CrumbleSound = ini.Get_VocType(AUDIOVISUAL, "CrumbleSound", CrumbleSound);
		BuildingSlam = ini.Get_VocType(AUDIOVISUAL, "BuildingSlam", BuildingSlam);
		RadarOn = ini.Get_VocType(AUDIOVISUAL, "RadarOn", RadarOn);
		RadarOff = ini.Get_VocType(AUDIOVISUAL, "RadarOff", RadarOff);
		ScoldSound = ini.Get_VocType(AUDIOVISUAL, "ScoldSound", ScoldSound);
		TeslaCharge = ini.Get_VocType(AUDIOVISUAL, "TeslaCharge", TeslaCharge);
		TeslaZap = ini.Get_VocType(AUDIOVISUAL, "TeslaZap", TeslaZap);
		BlowupSound = ini.Get_VocType(AUDIOVISUAL, "BlowupSound", BlowupSound);
		ChuteSound = ini.Get_VocType(AUDIOVISUAL, "ChuteSound", ChuteSound);
		GenericClick = ini.Get_VocType(AUDIOVISUAL, "GenericClick", GenericClick);
		GenericBeep = ini.Get_VocType(AUDIOVISUAL, "GenericBeep", GenericBeep);
		BuildingDrop = ini.Get_VocType(AUDIOVISUAL, "BuildingDrop", BuildingDrop);
		StopSound = ini.Get_VocType(AUDIOVISUAL, "StopSound", StopSound);
		GuardSound = ini.Get_VocType(AUDIOVISUAL, "GuardSound", GuardSound);
		ScatterSound = ini.Get_VocType(AUDIOVISUAL, "ScatterSound", ScatterSound);
		DeploySound = ini.Get_VocType(AUDIOVISUAL, "DeploySound", DeploySound);
		LightningSound = ini.Get_VocType(AUDIOVISUAL, "LightningSound", LightningSound);
		TreeFire = TGet_TypeList<AnimTypeClass>(ini, AUDIOVISUAL, "TreeFire", TreeFire);
		DeadBodies = TGet_TypeList<AnimTypeClass>(ini, AUDIOVISUAL, "DeadBodies", DeadBodies);
		MetallicDebris = TGet_TypeList<AnimTypeClass>(ini, AUDIOVISUAL, "MetallicDebris", MetallicDebris);
		BridgeExplosions = TGet_TypeList<AnimTypeClass>(ini, AUDIOVISUAL, "BridgeExplosions", BridgeExplosions);
		OnFire = TGet_TypeList<AnimTypeClass>(ini, AUDIOVISUAL, "OnFire", OnFire);
		Smoke1 = TGet_Class(ini, AUDIOVISUAL, "Smoke", Smoke1);
		Smoke2 = TGet_Class(ini, AUDIOVISUAL, "Smoke", Smoke2);
		FirestormActiveAnim = TGet_Class(ini, AUDIOVISUAL, "FirestormActiveAnim", FirestormActiveAnim);
		FirestormIdleAnim = TGet_Class(ini, AUDIOVISUAL, "FirestormIdleAnim", FirestormIdleAnim);
		FirestormAirAnim = TGet_Class(ini, AUDIOVISUAL, "FirestormAirAnim", FirestormAirAnim);
		FirestormGroundAnim = TGet_Class(ini, AUDIOVISUAL, "FirestormGroundAnim", FirestormGroundAnim);
		MoveFlash = TGet_Class(ini, AUDIOVISUAL, "MoveFlash", MoveFlash);
		Parachute = TGet_Class(ini, AUDIOVISUAL, "Parachute", Parachute);
		BombParachute = TGet_Class(ini, AUDIOVISUAL, "BombParachute", BombParachute);
		SmallFire = TGet_Class(ini, AUDIOVISUAL, "SmallFire", SmallFire);
		LargeFire = TGet_Class(ini, AUDIOVISUAL, "LargeFire", LargeFire);
		IsAllyReveal = ini.Get_Bool(AUDIOVISUAL, "AllyReveal", IsAllyReveal);
		ConditionGreen = 1;
		ConditionRed = ini.Get_Float(AUDIOVISUAL, "ConditionRed", ConditionRed);
		ConditionYellow = ini.Get_Float(AUDIOVISUAL, "ConditionYellow", ConditionYellow);
		DropZoneRadius = ini.Get_Lepton(AUDIOVISUAL, "DropZoneRadius", DropZoneRadius);
		FlareAnim = TGet_Class(ini, AUDIOVISUAL, "DropZoneAnim", FlareAnim);
		IsHealthBar = ini.Get_Bool(AUDIOVISUAL, "EnemyHealth", IsHealthBar);
		Gravity = ini.Get_Int(AUDIOVISUAL, "Gravity", Gravity);
		RandomAnimateTime = ini.Get_Float(AUDIOVISUAL, "IdleActionFrequency", RandomAnimateTime);
		MessageDelay = ini.Get_Float(AUDIOVISUAL, "MessageDelay", MessageDelay);
		MovieTime = ini.Get_Float(AUDIOVISUAL, "MovieTime", MovieTime);
		IsNamed = ini.Get_Bool(AUDIOVISUAL, "NamedCivilians", IsNamed);

		SavourDelay = ini.Get_Float(AUDIOVISUAL, "SavourDelay", SavourDelay);
		ShroudRate = ini.Get_Float(AUDIOVISUAL, "ShroudRate", ShroudRate);
		FogRate = ini.Get_Float(AUDIOVISUAL, "FogRate", FogRate);
		VeinGrowthRate = ini.Get_Float(AUDIOVISUAL, "VeinGrowthRate", VeinGrowthRate);
		IceGrowthRate = ini.Get_Float(AUDIOVISUAL, "IceGrowthRate", IceGrowthRate);
		IceSolidifyDelay = ini.Get_Int(AUDIOVISUAL, "IceSolidifyFrameTime", IceSolidifyDelay);

		IceCrackSounds.Clear();
		IceCrackSounds = ini.Get_VocType_List(ini, AUDIOVISUAL, "IceCrackSounds", IceCrackSounds);

		if (ini.Is_Present(AUDIOVISUAL, "MaxPips")) {
			TypeList<int> list = ini.Get_IntList(AUDIOVISUAL, "MaxPips", TypeList<int>());
			PipStyle::Apply_Global_Max_Pips(MaxPips, list.Count() > 0 ? &list[0] : nullptr, list.Count());
		}
		VoxelLightAzimuth = VoxelLight::Sanitize_Angle(
			static_cast<float>(ini.Get_Float(AUDIOVISUAL, "VoxelLightAzimuth", VoxelLightAzimuth)),
			VoxelLightAzimuth);
		IronCurtainFlashRate = ini.Get_Int(AUDIOVISUAL, "IronCurtainFlashRate", IronCurtainFlashRate);
		IronCurtainFlashIntensityMultiplier = ini.Get_Int(AUDIOVISUAL, "IronCurtainFlashIntensityMultiplier", IronCurtainFlashIntensityMultiplier);
		IronCurtainPulseTable = ini.Get_IntList(AUDIOVISUAL, "IronCurtainPulseTable", IronCurtainPulseTable);
		IronCurtainSound = ini.Get_VocType(AUDIOVISUAL, "IronCurtainSound", IronCurtainSound);
		VoxelLightElevation = VoxelLight::Sanitize_Angle(
			static_cast<float>(ini.Get_Float(AUDIOVISUAL, "VoxelLightElevation", VoxelLightElevation)),
			VoxelLightElevation);
		VoxelShadowOffset = VoxelLight::Sanitize_Shadow_Offset(
			static_cast<float>(ini.Get_Float(AUDIOVISUAL, "VoxelShadowOffset", VoxelShadowOffset)),
			VoxelShadowOffset);
		WeedPipIndex = ini.Get_Int(AUDIOVISUAL, "WeedPipIndex", WeedPipIndex);
		Apply_Voxel_Light();

		AmbientLightChangeRate = ini.Get_Float(AUDIOVISUAL, "AmbientChangeRate", AmbientLightChangeRate);
		AmbientLightChangeStep = ini.Get_Float(AUDIOVISUAL, "AmbientChangeStep", AmbientLightChangeStep);
		SpeakDelay = ini.Get_Float(AUDIOVISUAL, "SpeakDelay", SpeakDelay);
		TimerWarning = ini.Get_Float(AUDIOVISUAL, "TimerWarning", TimerWarning);
		HarvesterUnderAttackThrottleTime = std::max(0.0, ini.Get_Float(AUDIOVISUAL, "HarvesterUnderAttackThrottleTime", HarvesterUnderAttackThrottleTime));

		ExtraUnitLight = (int)(NORMAL_LIGHT * ini.Get_Float(AUDIOVISUAL, "ExtraUnitLight", ExtraUnitLight / NORMAL_LIGHT));
		ExtraInfantryLight = (int)(NORMAL_LIGHT * ini.Get_Float(AUDIOVISUAL, "ExtraInfantryLight", ExtraInfantryLight / NORMAL_LIGHT));
		ExtraAircraftLight = (int)(NORMAL_LIGHT * ini.Get_Float(AUDIOVISUAL, "ExtraAircraftLight", ExtraAircraftLight / NORMAL_LIGHT) );

		EMPulseSparkles = TGet_Class(ini, AUDIOVISUAL, "EMPulseSparkles", EMPulseSparkles);
		WebbedInfantry = TGet_Class(ini, AUDIOVISUAL, "WebbedInfantry", WebbedInfantry);
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the crate control values.
/// These are the values the crate system works from -- how many crates the map is to carry,
/// how far from the crate a unit may be and still claim it, how long before a claimed crate
/// is replaced, and which bonus the wood and silver crates hand out.
/// </summary>
/// <returns>bool; Was a crate rules section found in the control file?</returns>
bool RulesClass::Crate_Rules(CCINIClass const & ini)
{
	static char const * const CRATERULES = "CrateRules";
	if (ini.Is_Present(CRATERULES)) {
		IsFreeMCV = ini.Get_Bool(CRATERULES, "FreeMCV", IsFreeMCV);
		WoodCrateImg = TGet_Class(ini, CRATERULES, "WoodCrateImg", WoodCrateImg);
		CrateImg = TGet_Class(ini, CRATERULES, "CrateImg", CrateImg);
		HealCrateSound = ini.Get_VocType(CRATERULES, "HealCrateSound", HealCrateSound);
		CrateMinimum = ini.Get_Int(CRATERULES, "CrateMinimum", CrateMinimum);
		CrateMaximum = ini.Get_Int(CRATERULES, "CrateMaximum", CrateMaximum);
		CrateRadius = ini.Get_Lepton(CRATERULES, "CrateRadius", CrateRadius);
		CrateTime = ini.Get_Float(CRATERULES, "CrateRegen", CrateTime);
		CrateLifeScale = CrateMath::Clamp_Life_Scale(ini.Get_Float(CRATERULES, "CrateLifeScale", CrateLifeScale));
		UnitCrateType = TGet_Class(ini, CRATERULES, "UnitCrateType", UnitCrateType);
		SoloCrateMoney = ini.Get_Int(CRATERULES, "SoloCrateMoney", SoloCrateMoney);
		SilverCrate = ini.Get_CrateType(CRATERULES, "SilverCrate", SilverCrate);
		WoodCrate = ini.Get_CrateType(CRATERULES, "WoodCrate", WoodCrate);
		//WaterCrate = ini.Get_CrateType(CRATERULES, "WaterCrate", WaterCrate);
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the combat and damage control values.
/// This section holds the constants the combat system works from -- the damage figures for
/// the fixed weapons, the scatter of ballistic and homing projectiles, the crushing and
/// suppression distances, and the scorches, craters and smoke systems left behind.
/// </summary>
/// <returns>bool; Was a combat damage section found in the control file?</returns>
bool RulesClass::Combat_Damage(CCINIClass const & ini)
{
	static char const * const COMBATDAMAGE = "CombatDamage";
	if (ini.Is_Present(COMBATDAMAGE)) {
		AmmoCrateDamage = ini.Get_Int(COMBATDAMAGE, "AmmoCrateDamage", AmmoCrateDamage);
		IonCannonDamage = ini.Get_Int(COMBATDAMAGE, "IonCannonDamage", IonCannonDamage);
		RailgunDamageRadius = ini.Get_Int(COMBATDAMAGE, "RailgunDamageRadius", RailgunDamageRadius);
		TiberiumExplosionDamage = ini.Get_Int(COMBATDAMAGE, "TiberiumExplosionDamage", TiberiumExplosionDamage);
		TiberiumStrength = ini.Get_Int(COMBATDAMAGE, "TiberiumStrength", TiberiumStrength);
		Scorches = TGet_TypeList<SmudgeTypeClass>(ini, COMBATDAMAGE, "Scorches", Scorches);
		Scorches1 = TGet_TypeList<SmudgeTypeClass>(ini, COMBATDAMAGE, "Scorches1", Scorches1);
		Scorches2 = TGet_TypeList<SmudgeTypeClass>(ini, COMBATDAMAGE, "Scorches2", Scorches2);
		Scorches3 = TGet_TypeList<SmudgeTypeClass>(ini, COMBATDAMAGE, "Scorches3", Scorches3);
		Scorches4 = TGet_TypeList<SmudgeTypeClass>(ini, COMBATDAMAGE, "Scorches4", Scorches4);
		Craters = TGet_TypeList<SmudgeTypeClass>(ini, COMBATDAMAGE, "Craters", Craters);
		SplashList = TGet_TypeList<AnimTypeClass>(ini, COMBATDAMAGE, "SplashList", SplashList);
		FlameDamage = TGet_Class(ini, COMBATDAMAGE, "FlameDamage", FlameDamage);
		FlameDamage2 = TGet_Class(ini, COMBATDAMAGE, "FlameDamage2", FlameDamage2);
		C4Warhead = TGet_Class(ini, COMBATDAMAGE, "C4Warhead", C4Warhead);
		IonCannonWarhead = TGet_Class(ini, COMBATDAMAGE, "IonCannonWarhead", IonCannonWarhead);
		FirestormWarhead = TGet_Class(ini, COMBATDAMAGE, "FirestormWarhead", FirestormWarhead);
		VeinholeWarhead = TGet_Class(ini, COMBATDAMAGE, "VeinholeWarhead", VeinholeWarhead);
		DefaultFirestormExplosionSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultFirestormExplosionSystem", DefaultFirestormExplosionSystem);
		DefaultLargeGreySmokeSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultLargeGreySmokeSystem", DefaultLargeGreySmokeSystem);
		DefaultSmallGreySmokeSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultSmallGreySmokeSystem", DefaultSmallGreySmokeSystem);
		DefaultSparkSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultSparkSystem", DefaultSparkSystem);
		DefaultLargeRedSmokeSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultLargeRedSmokeSystem", DefaultLargeRedSmokeSystem);
		DefaultSmallRedSmokeSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultSmallRedSmokeSystem", DefaultSmallRedSmokeSystem);
		DefaultDebrisSmokeSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultDebrisSmokeSystem", DefaultDebrisSmokeSystem);
		DefaultFireStreamSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultFireStreamSystem", DefaultFireStreamSystem);
		DefaultTestParticleSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultTestParticleSystem", DefaultTestParticleSystem);
		DefaultRepairParticleSystem = TGet_Class(ini, COMBATDAMAGE, "DefaultRepairParticleSystem", DefaultRepairParticleSystem);
		IsBerzerkAllowed = ini.Get_Bool(COMBATDAMAGE, "BerzerkAllowed", IsBerzerkAllowed);
		TurboBoost = ini.Get_Float(COMBATDAMAGE, "TurboBoost", TurboBoost);
		AtomDamage = ini.Get_Int(COMBATDAMAGE, "AtomDamage", AtomDamage);
		BallisticScatter = ini.Get_Lepton(COMBATDAMAGE, "BallisticScatter", BallisticScatter);
		BridgeStrength = ini.Get_Int(COMBATDAMAGE, "BridgeStrength", BridgeStrength);
		IsUseBridgeHealth = ini.Get_Bool(COMBATDAMAGE, "UseBridgeHealth", IsUseBridgeHealth);
		BridgeArmor = ini.Get_ArmorType(COMBATDAMAGE, "BridgeArmor", BridgeArmor);
		C4Delay = ini.Get_Float(COMBATDAMAGE, "C4Delay", C4Delay);
		CrushDistance = ini.Get_Lepton(COMBATDAMAGE, "Crush", CrushDistance);
		ExplosionSpread = ini.Get_Float(COMBATDAMAGE, "ExpSpread", ExplosionSpread);
		SupressRadius = ini.Get_Lepton(COMBATDAMAGE, "FireSupress", SupressRadius);
		HomingScatter = ini.Get_Lepton(COMBATDAMAGE, "HomingScatter", HomingScatter);
		AirToAirDamage = std::clamp(ini.Get_Int(COMBATDAMAGE, "AirToAirDamage", AirToAirDamage), 0, 200);
		MaxDamage = ini.Get_Int(COMBATDAMAGE, "MaxDamage", MaxDamage);
		MinDamage = ini.Get_Int(COMBATDAMAGE, "MinDamage", MinDamage);
		BuildingFlameSpawnBlockFrames = BuildingFlame::Sanitize_Block_Frames(ini.Get_Int(COMBATDAMAGE, "BuildingFlameSpawnBlockFrames", BuildingFlameSpawnBlockFrames));
		ExplosionEdgeInclusive = ini.Get_Bool(COMBATDAMAGE, "ExplosionEdgeInclusive", ExplosionEdgeInclusive);
		AircraftExplosionHalfDistanceAirborneOnly = ini.Get_Bool(COMBATDAMAGE, "AircraftExplosionHalfDistanceAirborneOnly", AircraftExplosionHalfDistanceAirborneOnly);
		IceStrength = IceDamage::Sanitize_Ice_Strength(ini.Get_Int(COMBATDAMAGE, "IceStrength", IceStrength));
		IsExplosiveHarvester = ini.Get_Bool(COMBATDAMAGE, "TiberiumExplosive", IsExplosiveHarvester);
		IsAutoCrush = ini.Get_Bool(COMBATDAMAGE, "PlayerAutoCrush", IsAutoCrush);
		IsSmartDefense = ini.Get_Bool(COMBATDAMAGE, "PlayerReturnFire", IsSmartDefense);
		IsScatter = ini.Get_Bool(COMBATDAMAGE, "PlayerScatter", IsScatter);
		IsTreeTarget = ini.Get_Bool(COMBATDAMAGE, "TreeTargeting", IsTreeTarget);
		Incoming = ini.Get_MPHType(COMBATDAMAGE, "Incoming", Incoming);
		CollapseChance = ini.Get_Int(COMBATDAMAGE, "CollapseChance", CollapseChance);
		return(true);
	}
	return(false);
}


/// <summary>
/// Creates the color schemes declared in the control file.
/// Each entry names a scheme and gives the hue, saturation and value that the game palette
/// is to be remapped through. Both a flat scheme and a full intensity ramp are built for
/// every entry, since the drawing code asks for whichever suits the object being drawn.
/// </summary>
/// <returns>bool; Were any color schemes declared?</returns>
bool RulesClass::Color_Schemes(CCINIClass const & ini)
{
	static char const * const COLORS = "Colors";
	if (ini.Is_Present(COLORS)) {
		int count = ini.Entry_Count(COLORS);
		for (int i = 0; i < count; i++) {
			HSVClass hsv = ini.Get_HSVClass(COLORS, ini.Get_Entry(COLORS, i), HSVClass());
			ColorScheme::Find_Or_Make(ini.Get_Entry(COLORS, i), hsv, SchemePalette, GamePalette, 1);
			ColorScheme::Find_Or_Make(ini.Get_Entry(COLORS, i), hsv, SchemePalette, GamePalette, NUM_INTENSITY_LEVELS);
		}
	}

	// The player colours past the game's eight bring their own schemes unless the rules name them.
	for (int color = PlayerColors::DRAWN; color < PlayerColors::COUNT; color++) {
		PlayerColors::ColorType const & entry = PlayerColors::Table[color];
		if (ini.Is_Present(COLORS, entry.Scheme)) {
			continue;
		}
		HSVClass hsv(entry.Hue, entry.Saturation, entry.Value);
		ColorScheme::Find_Or_Make(entry.Scheme, hsv, SchemePalette, GamePalette, 1);
		ColorScheme::Find_Or_Make(entry.Scheme, hsv, SchemePalette, GamePalette, NUM_INTENSITY_LEVELS);
	}
	return(ini.Is_Present(COLORS));
}


/***********************************************************************************************
 * RulesClass::General -- Process the general main game rules.                                 *
 *                                                                                             *
 *    This fetches the control constants uses for regular game processing. Any game behavior   *
 *    controlling values that don't properly fit in any of the other catagories will be        *
 *    stored here.                                                                             *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the database to fetch the values from.                       *
 *                                                                                             *
 * OUTPUT:  bool; Was the general section found and processed?                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::General(CCINIClass const & ini)
{
	static char const * const GENERAL = "General";

	StartDelivery::Read_INI(ini);

	if (ini.Is_Present(GENERAL)) {
		LargeVisceroid = TGet_Class(ini, GENERAL, "LargeVisceroid", LargeVisceroid);
		SmallVisceroid = TGet_Class(ini, GENERAL, "SmallVisceroid", SmallVisceroid);
		TiberiumHeal = ini.Get_Float(GENERAL, "TiberiumHeal", TiberiumHeal);
		PrerequisitePower = ini.Get_BuildingType_List(ini, GENERAL, "PrerequisitePower", PrerequisitePower);
		PrerequisiteFactory = ini.Get_BuildingType_List(ini, GENERAL, "PrerequisiteFactory", PrerequisiteFactory);
		PrerequisiteBarracks = ini.Get_BuildingType_List(ini, GENERAL, "PrerequisiteBarracks", PrerequisiteBarracks);
		PrerequisiteRadar = ini.Get_BuildingType_List(ini, GENERAL, "PrerequisiteRadar", PrerequisiteRadar);
		PrerequisiteTech = ini.Get_BuildingType_List(ini, GENERAL, "PrerequisiteTech", PrerequisiteTech);
		PrerequisiteGDIFactory = ini.Get_BuildingType_List(ini, GENERAL, "PrerequisiteGDIFactory", PrerequisiteGDIFactory);
		PrerequisiteNodFactory = ini.Get_BuildingType_List(ini, GENERAL, "PrerequisiteNodFactory", PrerequisiteNodFactory);
		ZoomInFactor = ini.Get_Float(GENERAL, "ZoomInFactor", ZoomInFactor);
		IsRevealByHeight = ini.Get_Bool(GENERAL, "RevealByHeight", IsRevealByHeight);
		IsShroudedSubteranneanMovesAllowed = ini.Get_Bool(GENERAL, "AllowShroudedSubteranneanMoves", IsShroudedSubteranneanMovesAllowed);
		AircraftFogReveal = ini.Get_Int(GENERAL, "AircraftFogReveal", AircraftFogReveal);
		HeldUnitTimeout = std::max(0, ini.Get_Int(GENERAL, "HeldUnitTimeout", HeldUnitTimeout));
		EnableTriggerKeepsTimer = ini.Get_Bool(GENERAL, "EnableTriggerKeepsTimer", EnableTriggerKeepsTimer);
		PauseRepairs = ini.Get_Bool(GENERAL, "PauseRepairs", PauseRepairs);
		AIAntiAirSecondWeapon = ini.Get_Bool(GENERAL, "AIAntiAirSecondWeapon", AIAntiAirSecondWeapon);
		ChargeThroughLowPower = ini.Get_Bool(GENERAL, "ChargeThroughLowPower", ChargeThroughLowPower);
		VehiclesBackOut = ini.Get_Bool(GENERAL, "VehiclesBackOut", VehiclesBackOut);
		VehiclesKeepDistance = ini.Get_Bool(GENERAL, "VehiclesKeepDistance", VehiclesKeepDistance);
		PrerequisitesRevoke = ini.Get_Bool(GENERAL, "PrerequisitesRevoke", PrerequisitesRevoke);
		PowerPlantToggle = ini.Get_Bool(GENERAL, "PowerPlantToggle", PowerPlantToggle);
		StopGuardsInPlace = ini.Get_Bool(GENERAL, "StopGuardsInPlace", StopGuardsInPlace);
		AvoidTiberium = ini.Get_Bool(GENERAL, "AvoidTiberium", AvoidTiberium);
		TiberiumPathCost = ini.Get_Float(GENERAL, "TiberiumPathCost", TiberiumPathCost);
		MapCratesKept = ini.Get_Bool(GENERAL, "MapCratesKept", MapCratesKept);
		BuildingLevels = ini.Get_Bool(GENERAL, "BuildingLevels", BuildingLevels);
		BuildingLevelCostPercent = BuildingLevel::Sanitize_Cost_Percent(ini.Get_Int(GENERAL, "BuildingLevelCostPercent", BuildingLevelCostPercent));
		BuildingLevelReach = BuildingLevel::Sanitize_Reach(ini.Get_Int(GENERAL, "BuildingLevelReach", BuildingLevelReach));
		BuildingLevelSlopeSpan = BuildingLevel::Sanitize_Slope_Span(ini.Get_Int(GENERAL, "BuildingLevelSlopeSpan", BuildingLevelSlopeSpan));
		MinLowPowerProductionSpeed = ini.Get_Float(GENERAL, "MinProductionSpeed", MinLowPowerProductionSpeed);
		MultipleFactory = ini.Get_Float(GENERAL, "MultipleFactory", MultipleFactory);
		CraterLevel = ini.Get_Int(GENERAL, "CraterLevel", CraterLevel);
		TreeFlammability = ini.Get_Float(GENERAL, "TreeFlammability", TreeFlammability);
		MissileROTVar = ini.Get_Float(GENERAL, "MissileROTVar", MissileROTVar);
		MissileSpeedVar = ini.Get_Float(GENERAL, "MissileSpeedVar", MissileSpeedVar);
		DropPodWeapon = TGet_Class(ini, GENERAL, "DropPodWeapon", DropPodWeapon);
		VehicleDropPodWeapon = TGet_Class(ini, GENERAL, "VehicleDropPodWeapon", VehicleDropPodWeapon);
		DropPodHeight = ini.Get_Int(GENERAL, "DropPodHeight", DropPodHeight);
		DropPodSpeed = ini.Get_Int(GENERAL, "DropPodSpeed", DropPodSpeed);
		DropPodAngle = ini.Get_Float(GENERAL, "DropPodAngle", DropPodAngle);
		DropPodAngle = std::min(DropPodAngle, DEG_TO_RAD(67.5));
		DropPodAngle = std::max(DropPodAngle, DEG_TO_RAD(22.5));
		CrewEscape = ini.Get_Float(GENERAL, "CrewEscape", CrewEscape);
		TunnelSpeed = ini.Get_Float(GENERAL, "TunnelSpeed", TunnelSpeed);
		HoverDampen = ini.Get_Float(GENERAL, "HoverDampen", HoverDampen);
		HoverBob = std::max(ini.Get_Float(GENERAL, "HoverBob", HoverBob), 1.0 / TICKS_PER_MINUTE);		// One frame shows no bob.
		HoverHeight = ini.Get_Int(GENERAL, "HoverHeight", HoverHeight);
		HoverBoost = ini.Get_Float(GENERAL, "HoverBoost", HoverBoost);
		HoverAcceleration = ini.Get_Float(GENERAL, "HoverAcceleration", HoverAcceleration);
		HoverBrake = ini.Get_Float(GENERAL, "HoverBrake", HoverBrake);
		VeteranRatio = ini.Get_Float(GENERAL, "VeteranRatio", VeteranRatio);
		VeteranCombat = ini.Get_Float(GENERAL, "VeteranCombat", VeteranCombat);
		VeteranSpeed = ini.Get_Float(GENERAL, "VeteranSpeed", VeteranSpeed);
		VeteranSight = ini.Get_Float(GENERAL, "VeteranSight", VeteranSight);
		VeteranArmor = ini.Get_Float(GENERAL, "VeteranArmor", VeteranArmor);
		VeteranROF = ini.Get_Float(GENERAL, "VeteranROF", VeteranROF);
		VeteranCap = ini.Get_Float(GENERAL, "VeteranCap", VeteranCap);
		GrantedVeterancyCap = std::max(0, ini.Get_Int(GENERAL, "GrantedVeterancyCap", GrantedVeterancyCap));
		RankBonusesGrantedVeterancyCap = ini.Get_Int(GENERAL, "RankBonusesGrantedVeterancyCap", RankBonusesGrantedVeterancyCap);
		RankBonuses = ini.Get_Bool(GENERAL, "RankBonuses", RankBonuses);
		for (int index = 0; index < RANK_BONUS_CLASS_COUNT; index++) {
			static char const * const classes[RANK_BONUS_CLASS_COUNT] = {"Infantry", "Vehicle", "Aircraft", "Building"};
			char key[40];
			std::snprintf(key, sizeof(key), "%sVeteranBonuses", classes[index]);
			VeteranBonuses[index] = ini.Get_Abilities(GENERAL, key, VeteranBonuses[index]);
			std::snprintf(key, sizeof(key), "%sEliteBonuses", classes[index]);
			EliteBonuses[index] = ini.Get_Abilities(GENERAL, key, EliteBonuses[index]);
		}
		ExplosiveVoxelDebris = TGet_TypeList<VoxelAnimTypeClass>(ini, GENERAL, "ExplosiveVoxelDebris", ExplosiveVoxelDebris);
		BridgeVoxelMax = ini.Get_Int(GENERAL, "BridgeVoxelMax", BridgeVoxelMax);
		TireVoxelDebris = TGet_Class(ini, GENERAL, "TireVoxelDebris", TireVoxelDebris);
		ScrapVoxelDebris = TGet_Class(ini, GENERAL, "ScrapVoxelDebris", ScrapVoxelDebris);
		CloakingStages = ini.Get_Int(GENERAL, "CloakingStages", CloakingStages);
		IceCrackingWeight = ini.Get_Float(GENERAL, "IceCrackingWeight", IceCrackingWeight);
		IceBreakingWeight = ini.Get_Float(GENERAL, "IceBreakingWeight", IceBreakingWeight);
		CliffBackImpassability = ini.Get_Int(GENERAL, "CliffBackImpassability", CliffBackImpassability);
		PlacementDelay = ini.Get_Float(GENERAL, "PlacementDelay", PlacementDelay);
		TrackedUphill = ini.Get_Float(GENERAL, "TrackedUphill", TrackedUphill);
		TrackedDownhill = ini.Get_Float(GENERAL, "TrackedDownhill", TrackedDownhill);
		WheeledUphill = ini.Get_Float(GENERAL, "WheeledUphill", WheeledUphill);
		WheeledDownhill = ini.Get_Float(GENERAL, "WheeledDownhill", WheeledDownhill);
		WindDirection = (FacingType)ini.Get_Int(GENERAL, "WindDirection", WindDirection);
		CameraRange = ini.Get_Lepton(GENERAL, "CameraRange", CameraRange);
		FlightLevel = ini.Get_Int(GENERAL, "FlightLevel", FlightLevel);
		RepairBay = TGet_Class(ini, GENERAL, "RepairBay", RepairBay);
		GDIGateOne = TGet_Class(ini, GENERAL, "GDIGateOne", GDIGateOne);
		GDIGateTwo = TGet_Class(ini, GENERAL, "GDIGateTwo", GDIGateTwo);
		NodGateOne = TGet_Class(ini, GENERAL, "NodGateOne", NodGateOne);
		NodGateTwo = TGet_Class(ini, GENERAL, "NodGateTwo", NodGateTwo);
		WallTower = TGet_Class(ini, GENERAL, "WallTower", WallTower);
		GDIPowerPlant = TGet_Class(ini, GENERAL, "GDIPowerPlant", GDIPowerPlant);
		GDIPowerTurbine = TGet_Class(ini, GENERAL, "GDIPowerTurbine", GDIPowerTurbine);
		NodRegularPower = TGet_Class(ini, GENERAL, "NodRegularPower", NodRegularPower);
		NodAdvancedPower = TGet_Class(ini, GENERAL, "NodAdvancedPower", NodAdvancedPower);
		GDIFirestormGenerator = TGet_Class(ini, GENERAL, "GDIFirestormGenerator", GDIFirestormGenerator);
		GDIHunterSeeker = TGet_Class(ini, GENERAL, "GDIHunterSeeker", GDIHunterSeeker);
		NodHunterSeeker = TGet_Class(ini, GENERAL, "NodHunterSeeker", NodHunterSeeker);
		/*
		**	BaseUnit can list one base unit per side ("MCV,NMCV"); the first entry is BaseUnit.
		*/
		if (Read_Base_Unit_Names(ini)) {
			// Only the first entry is made here; the others are looked up by name when needed, so the
			// type list order is left as [VehicleTypes] gives it.
			BaseUnit = UnitTypeClass::Find_Or_Make(BaseUnitNames[0]);
		}
		HarvesterUnit = Or_Keep(TGet_TypeList<UnitTypeClass>(ini, GENERAL, "HarvesterUnit", HarvesterUnit), HarvesterUnit);
		PadAircraft = Or_Keep(TGet_TypeList<AircraftTypeClass>(ini, GENERAL, "PadAircraft", PadAircraft), PadAircraft);
		Paratrooper = TGet_Class(ini, GENERAL, "Paratrooper", Paratrooper);
		Disguise = TGet_Class(ini, GENERAL, "Disguise", Disguise);
		Engineer = TGet_Class(ini, GENERAL, "Engineer", Engineer);
		Technician = TGet_Class(ini, GENERAL, "Technician", Technician);
		Pilot = TGet_Class(ini, GENERAL, "Pilot", Pilot);
		Crew = TGet_Class(ini, GENERAL, "Crew", Crew);
		IsCurleyShuffle = ini.Get_Bool(GENERAL, "CurleyShuffle", IsCurleyShuffle);
		IsFineDifficulty = ini.Get_Bool(GENERAL, "FineDiffControl", IsFineDifficulty);
		TeamDelays = Fill_List(ini.Get_IntList(GENERAL, "TeamDelays", TeamDelays), DIFF_COUNT);
		AIHateDelays = Fill_List(ini.Get_IntList(GENERAL, "AIHateDelays", AIHateDelays), DIFF_COUNT);
		AIAlternateProductionCreditCutoff = ini.Get_Int(GENERAL, "AIAlternateProductionCreditCutoff", AIAlternateProductionCreditCutoff);
		AIUseTurbineUpgradeChance = ini.Get_Float(GENERAL, "AIUseTurbineUpgradeProbability", AIUseTurbineUpgradeChance);
		NodAIBuildsWalls = ini.Get_Bool(GENERAL, "NodAIBuildsWalls", NodAIBuildsWalls);
		AIBuildsWalls = ini.Get_Bool(GENERAL, "AIBuildsWalls", AIBuildsWalls);
		FillEarliestTeamProbability = Fill_List(ini.Get_IntList(GENERAL, "FillEarliestTeamProbability", FillEarliestTeamProbability), DIFF_COUNT);
		MinimumAIDefensiveTeams = Fill_List(ini.Get_IntList(GENERAL, "MinimumAIDefensiveTeams", MinimumAIDefensiveTeams), DIFF_COUNT);
		MaximumAIDefensiveTeams = Fill_List(ini.Get_IntList(GENERAL, "MaximumAIDefensiveTeams", MaximumAIDefensiveTeams), DIFF_COUNT);
		TotalAITeamCap = Fill_List(ini.Get_IntList(GENERAL, "TotalAITeamCap", TotalAITeamCap), DIFF_COUNT);
		UseMinDefenseRule = ini.Get_Bool(GENERAL, "UseMinDefenseRule", UseMinDefenseRule);
		DissolveUnfilledTeamDelay = ini.Get_Int(GENERAL, "DissolveUnfilledTeamDelay", DissolveUnfilledTeamDelay);
		MultiplayerAICreditMultipliers = Fill_List(ini.Get_IntList(GENERAL, "MultiplayerAICM", MultiplayerAICreditMultipliers), DIFF_COUNT);
		AIIonCannonConYardValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonConYardValue", AIIonCannonConYardValue), DIFF_COUNT);
		AIIonCannonWarFactoryValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonWarFactoryValue", AIIonCannonWarFactoryValue), DIFF_COUNT);
		AIIonCannonPowerValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonPowerValue", AIIonCannonPowerValue), DIFF_COUNT);
		AIIonCannonEngineerValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonEngineerValue", AIIonCannonEngineerValue), DIFF_COUNT);
		AIIonCannonThiefValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonThiefValue", AIIonCannonThiefValue), DIFF_COUNT);
		AIIonCannonHarvesterValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonHarvesterValue", AIIonCannonHarvesterValue), DIFF_COUNT);
		AIIonCannonMCVValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonMCVValue", AIIonCannonMCVValue), DIFF_COUNT);
		AIIonCannonAPCValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonAPCValue", AIIonCannonAPCValue), DIFF_COUNT);
		AIIonCannonBaseDefenseValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonBaseDefenseValue", AIIonCannonBaseDefenseValue), DIFF_COUNT);
		AIIonCannonPlugValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonPlugValue", AIIonCannonPlugValue), DIFF_COUNT);
		AIIonCannonHelipadValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonHelipadValue", AIIonCannonHelipadValue), DIFF_COUNT);
		AIIonCannonTempleValue = Fill_List(ini.Get_IntList(GENERAL, "AIIonCannonTempleValue", AIIonCannonTempleValue), DIFF_COUNT);
		CloakDelay = ini.Get_Float(GENERAL, "CloakDelay", CloakDelay);
		GameSpeedBias = ini.Get_Float(GENERAL, "GameSpeedBias", GameSpeedBias);
		NervousBias = ini.Get_Float(GENERAL, "BaseBias", NervousBias);
		IsSeparate = ini.Get_Bool(GENERAL, "SeparateAircraft", IsSeparate);
		BaseDefenseDelay = ini.Get_Float(GENERAL, "BaseDefenseDelay", BaseDefenseDelay);
		SuspendPriority = ini.Get_Int(GENERAL, "SuspendPriority", SuspendPriority);
		SuspendDelay = ini.Get_Float(GENERAL, "SuspendDelay", SuspendDelay);
		SurvivorFraction = ini.Get_Float(GENERAL, "SurvivorRate", SurvivorFraction);
		SurvivorDivisor = ini.Get_Int(GENERAL, "SurvivorDivisor", SurvivorDivisor);
		ReloadRate = ini.Get_Float(GENERAL, "ReloadRate", ReloadRate);
		BuildupTime = ini.Get_Float(GENERAL, "BuildupTime", BuildupTime);
		HarvesterDumpRate = ini.Get_Float(GENERAL, "HarvesterDumpRate", HarvesterDumpRate);
		HarvesterLoadRate = ini.Get_Int(GENERAL, "HarvesterLoadRate", HarvesterLoadRate);
		HarvesterUnloadTime = std::max(0, ini.Get_Int(GENERAL, "HarvesterUnloadTime", HarvesterUnloadTime));
		HarvesterQueuePenalty = std::max(0, ini.Get_Int(GENERAL, "HarvesterQueuePenalty", HarvesterQueuePenalty));
		IsHarvesterAutoSeek = ini.Get_Bool(GENERAL, "HarvesterAutoSeek", IsHarvesterAutoSeek);
		IsHarvesterPreferLastRefinery = ini.Get_Bool(GENERAL, "HarvesterPreferLastRefinery", IsHarvesterPreferLastRefinery);
		IsSortSuperWeaponsByRecharge = ini.Get_Bool(GENERAL, "SortSuperWeaponsByRecharge", IsSortSuperWeaponsByRecharge);
		IsTiberiumModernQueues = ini.Get_Bool(GENERAL, "TiberiumModernQueues", IsTiberiumModernQueues);
		IsRankedRandomStartPositions = ini.Get_Bool(GENERAL, "RankedRandomStartPositions", IsRankedRandomStartPositions);
		BuildSpeedBias = ini.Get_Float(GENERAL, "BuildSpeed", BuildSpeedBias);
		BuildSpeedPermille = (int)std::lround(BuildSpeedBias * 1000.0);
		DamageDelay = ini.Get_Float(GENERAL, "DamageDelay", DamageDelay);
		GrowthRate = ini.Get_Float(GENERAL, "GrowthRate", GrowthRate);
		RefundPercent = ini.Get_Float(GENERAL, "RefundPercent", RefundPercent);
		RepairPercent = ini.Get_Float(GENERAL, "RepairPercent", RepairPercent);
		RepairStep = ini.Get_Int(GENERAL, "RepairStep", RepairStep);
		IRepairStep = ini.Get_Int(GENERAL, "IRepairStep", IRepairStep);
		RepairRate = ini.Get_Float(GENERAL, "RepairRate", RepairRate);
		URepairRate = ini.Get_Float(GENERAL, "URepairRate", URepairRate);
		IRepairRate = ini.Get_Float(GENERAL, "IRepairRate", IRepairRate);
		StrayDistance = ini.Get_Lepton(GENERAL, "Stray", StrayDistance);
		CloseEnoughDistance = ini.Get_Lepton(GENERAL, "CloseEnough", CloseEnoughDistance);
		IsBlendedFog = ini.Get_Bool(GENERAL, "BlendedFog", IsBlendedFog);
		AttackingAircraftSightRange = ini.Get_Int(GENERAL, "AttackingAircraftSightRange", AttackingAircraftSightRange);
		LeptonsPerSightIncrease = ini.Get_Int(GENERAL, "LeptonsPerSightIncrease", LeptonsPerSightIncrease);
		if (LeptonsPerSightIncrease == 0) LeptonsPerSightIncrease = INT_MAX;		// No bonus by height.
		TiberiumTransmogrify = ini.Get_Int(GENERAL, "TiberiumTransmogrify", TiberiumTransmogrify);
		LightningFrequency = int(ini.Get_Float(GENERAL, "IonLightningFrequency", LightningFrequency / 10) * 10);
		LightningRandomness = ini.Get_Int(GENERAL, "IonLightningRandomness", LightningRandomness);
		LightningDamage = ini.Get_Int(GENERAL, "IonLightningDamage", LightningDamage);
		LightningDuration = ini.Get_Int(GENERAL, "IonStormDuration", LightningDuration);
		LightningDeferment = ini.Get_Int(GENERAL, "IonStormWarning", LightningDeferment);
		IonStormWarhead = TGet_Class(ini, GENERAL, "IonStormWarhead", IonStormWarhead);
		SpotlightMovementRadius = ini.Get_Int(GENERAL, "SpotlightMovementRadius", SpotlightMovementRadius);
		SpotlightLocationRadius = ini.Get_Int(GENERAL, "SpotlightLocationRadius", SpotlightLocationRadius);
		SpotlightSpeed = ini.Get_Float(GENERAL, "SpotlightSpeed", SpotlightSpeed);
		SpotlightAcceleration = ini.Get_Float(GENERAL, "SpotlightAcceleration", SpotlightAcceleration);
		SpotlightAngle = ini.Get_Float(GENERAL, "SpotlightAngle", SpotlightAngle);
		SpotlightRadius = ini.Get_Int(GENERAL, "SpotlightRadius", SpotlightRadius);
		RevealTriggerRadius = ini.Get_Int(GENERAL, "RevealTriggerRadius", RevealTriggerRadius);
		ChargeToDrainRatio = ini.Get_Float(GENERAL, "ChargeToDrainRatio", ChargeToDrainRatio);
		DamageToFirestormDamageCoefficient = ini.Get_Float(GENERAL, "DamageToFirestormDamageCoefficient", DamageToFirestormDamageCoefficient);
		WallBuildSpeedCoefficient = ini.Get_Float(GENERAL, "WallBuildSpeedCoefficient", WallBuildSpeedCoefficient);
		WorstLowPowerBuildRateCoefficient = ini.Get_Float(GENERAL, "WorstLowPowerBuildRateCoefficient", WorstLowPowerBuildRateCoefficient);
		BestLowPowerBuildRateCoefficient = ini.Get_Float(GENERAL, "BestLowPowerBuildRateCoefficient", BestLowPowerBuildRateCoefficient);
		ConditionYellowSparkingProbability = ini.Get_Float(GENERAL, "ConditionYellowSparkingProbability", ConditionYellowSparkingProbability);
		IronCurtains = TGet_TypeList<BuildingTypeClass>(ini, GENERAL, "IronCurtains", IronCurtains);
		IronCurtainDuration = IronCurtain::Clamp_Duration(ini.Get_Int(GENERAL, "IronCurtainDuration", IronCurtainDuration));
		if (ini.Is_Present(GENERAL, "IronCurtainRechargeTime")) {
			double const ic_minutes = ini.Get_Float(GENERAL, "IronCurtainRechargeTime", -1.0);
			IronCurtainRechargeTime = IronCurtain::Parse_Recharge_Frames(ic_minutes, IronCurtainRechargeTime);
		}
		ConditionRedSparkingProbability = ini.Get_Float(GENERAL, "ConditionRedSparkingProbability", ConditionRedSparkingProbability);
		AITriggerSuccessWeightDelta = ini.Get_Float(GENERAL, "AITriggerSuccessWeightDelta", AITriggerSuccessWeightDelta);
		AITriggerFailureWeightDelta = ini.Get_Float(GENERAL, "AITriggerFailureWeightDelta", AITriggerFailureWeightDelta);
		AITriggerTrackRecordCoefficient = ini.Get_Float(GENERAL, "AITriggerTrackRecordCoefficient", AITriggerTrackRecordCoefficient);
		WeedCapacity = ini.Get_Int(GENERAL, "WeedCapacity", WeedCapacity);
		FlashFrameTime = MapRules::Divisor(ini.Get_Int(GENERAL, "FlashFrameTime", FlashFrameTime));
		RadarCombatFlashTime = ini.Get_Int(GENERAL, "RadarCombatFlashTime", RadarCombatFlashTime);
		RadarEventSpeed = (float)ini.Get_Float(GENERAL, "RadarEventSpeed", RadarEventSpeed);
		RadarEventRotationSpeed = (float)ini.Get_Float(GENERAL, "RadarEventRotationSpeed", RadarEventRotationSpeed);
		RadarEventSuppressionDistances = Fill_List(ini.Get_IntList(GENERAL, "RadarEventSuppressionDistances", RadarEventSuppressionDistances), RADAREVENT_COUNT);
		RadarEventVisibilityDurations = Fill_List(ini.Get_IntList(GENERAL, "RadarEventVisibilityDurations", RadarEventVisibilityDurations), RADAREVENT_COUNT);
		RadarEventDurations = Fill_List(ini.Get_IntList(GENERAL, "RadarEventDurations", RadarEventDurations), RADAREVENT_COUNT);
		RadarEventMinRadius = ini.Get_Int(GENERAL, "RadarEventMinRadius", RadarEventMinRadius);
		RadarEventColorSpeed = (float)ini.Get_Float(GENERAL, "RadarEventColorSpeed", RadarEventColorSpeed);
		HunterSeekerDetonateProximity = ini.Get_Int(GENERAL, "HunterSeekerDetonateProximity", HunterSeekerDetonateProximity);
		HunterSeekerDescendProximity = ini.Get_Int(GENERAL, "HunterSeekerDescendProximity", HunterSeekerDescendProximity);
		HunterSeekerDescentSpeed = ini.Get_Int(GENERAL, "HunterSeekerDescentSpeed", HunterSeekerDescentSpeed);
		HunterSeekerAscentSpeed = ini.Get_Int(GENERAL, "HunterSeekerAscentSpeed", HunterSeekerAscentSpeed);
		SelfHealInfantryAmount = ini.Get_Int(GENERAL, "SelfHealInfantryAmount", SelfHealInfantryAmount);
		SelfHealInfantryFrames = ini.Get_Int(GENERAL, "SelfHealInfantryFrames", SelfHealInfantryFrames);
		SelfHealUnitAmount = ini.Get_Int(GENERAL, "SelfHealUnitAmount", SelfHealUnitAmount);
		SelfHealUnitFrames = ini.Get_Int(GENERAL, "SelfHealUnitFrames", SelfHealUnitFrames);
		NightAccuracyPenalty = std::clamp(ini.Get_Int(GENERAL, "NightAccuracyPenalty", NightAccuracyPenalty), 0, 400);
		NightScatterMax = std::clamp(ini.Get_Int(GENERAL, "NightScatterMax", NightScatterMax), 0, CELL_LEPTON * 4);
		ProneHoldDetection = std::clamp((int)(ini.Get_Float(GENERAL, "ProneHoldDetection", ProneHoldDetection / 100.0) * 100.0 + 0.5), 0, 100);
		MovingFireScatter = std::clamp(ini.Get_Int(GENERAL, "MovingFireScatter", MovingFireScatter), 0, CELL_LEPTON * 4);
		MovingFireMissChance = std::clamp(ini.Get_Int(GENERAL, "MovingFireMissChance", MovingFireMissChance), 0, 100);
		DustStormSightPercent = std::clamp(ini.Get_Int(GENERAL, "DustStormSightPercent", DustStormSightPercent), 0, 100);
		BlizzardSightPercent = std::clamp(ini.Get_Int(GENERAL, "BlizzardSightPercent", BlizzardSightPercent), 0, 100);
		WindGasDriftScale = std::clamp(ini.Get_Int(GENERAL, "WindGasDriftScale", WindGasDriftScale), 0, 200);
		RainGasWashoutPercent = std::clamp(ini.Get_Int(GENERAL, "RainGasWashoutPercent", RainGasWashoutPercent), 0, 90);
		MudWheelSpeedPercent = std::clamp(ini.Get_Int(GENERAL, "MudWheelSpeedPercent", MudWheelSpeedPercent), 40, 100);
		BlizzardOffroadSpeedPercent = std::clamp(ini.Get_Int(GENERAL, "BlizzardOffroadSpeedPercent", BlizzardOffroadSpeedPercent), 40, 100);
		LightCountersNightPenalty = std::clamp(ini.Get_Int(GENERAL, "LightCountersNightPenalty", LightCountersNightPenalty), 0, 100);
		HeavyRainSightPercent = std::clamp(ini.Get_Int(GENERAL, "HeavyRainSightPercent", HeavyRainSightPercent), 50, 100);
		NightSightPercent = std::clamp(ini.Get_Int(GENERAL, "NightSightPercent", NightSightPercent), 50, 100);
		BlizzardAirPenaltyPercent = std::clamp(ini.Get_Int(GENERAL, "BlizzardAirPenaltyPercent", BlizzardAirPenaltyPercent), 0, 60);
		WindBallisticDrift = std::clamp(ini.Get_Int(GENERAL, "WindBallisticDrift", WindBallisticDrift), 0, 200);
		IonStormAutoRTBAI = ini.Get_Bool(GENERAL, "IonStormAutoRTBAI", IonStormAutoRTBAI);
		IonStormTiberiumGrowthPercent = std::clamp(ini.Get_Int(GENERAL, "IonStormTiberiumGrowthPercent", IonStormTiberiumGrowthPercent), 100, 300);
		DryLightningTreeFire = ini.Get_Bool(GENERAL, "DryLightningTreeFire", DryLightningTreeFire);
		HunterSeekerEmergeSpeed = ini.Get_Int(GENERAL, "HunterSeekerEmergeSpeed", HunterSeekerEmergeSpeed);
		MyEffectivenessCoefficientDefault = ini.Get_Float(GENERAL, "MyEffectivenessCoefficientDefault", MyEffectivenessCoefficientDefault);
		TargetEffectivenessCoefficientDefault = ini.Get_Float(GENERAL, "TargetEffectivenessCoefficientDefault", TargetEffectivenessCoefficientDefault);
		TargetSpecialThreatCoefficientDefault = ini.Get_Float(GENERAL, "TargetSpecialThreatCoefficientDefault", TargetSpecialThreatCoefficientDefault);
		TargetStrengthCoefficientDefault = ini.Get_Float(GENERAL, "TargetStrengthCoefficientDefault", TargetStrengthCoefficientDefault);
		TargetDistanceCoefficientDefault = ini.Get_Float(GENERAL, "TargetDistanceCoefficientDefault", TargetDistanceCoefficientDefault);
		DumbMyEffectivenessCoefficient = ini.Get_Float(GENERAL, "DumbMyEffectivenessCoefficient", DumbMyEffectivenessCoefficient);
		DumbTargetEffectivenessCoefficient = ini.Get_Float(GENERAL, "DumbTargetEffectivenessCoefficient", DumbTargetEffectivenessCoefficient);
		DumbTargetSpecialThreatCoefficient = ini.Get_Float(GENERAL, "DumbTargetSpecialThreatCoefficient", DumbTargetSpecialThreatCoefficient);
		DumbTargetStrengthCoefficient = ini.Get_Float(GENERAL, "DumbTargetStrengthCoefficient", DumbTargetStrengthCoefficient);
		DumbTargetDistanceCoefficient = ini.Get_Float(GENERAL, "DumbTargetDistanceCoefficient", DumbTargetDistanceCoefficient);
		EnemyHouseThreatBonus = ini.Get_Float(GENERAL, "EnemyHouseThreatBonus", EnemyHouseThreatBonus);
		VeinholeMonsterStrength = ini.Get_Int(GENERAL, "VeinholeMonsterStrength", VeinholeMonsterStrength);
		MaxVeinholeGrowth = std::max(0, ini.Get_Int(GENERAL, "MaxVeinholeGrowth", MaxVeinholeGrowth));
		VeinholeGrowthRate = ini.Get_Int(GENERAL, "VeinholeGrowthRate", VeinholeGrowthRate);
		VeinholeShrinkRate = ini.Get_Int(GENERAL, "VeinholeShrinkRate", VeinholeShrinkRate);
		VeinDamage = ini.Get_Int(GENERAL, "VeinDamage", VeinDamage);
		VeinholeTypeClass = TGet_Class(ini, GENERAL, "VeinholeTypeClass", VeinholeTypeClass);
		bool is_yrparity = false;
		char mode_buf[64];
		if (ini.Get_String(GENERAL, "RulesetMode", "", mode_buf, sizeof(mode_buf)) > 0) {
			if (stricmp(mode_buf, "YRParity") == 0) {
				is_yrparity = true;
			}
		}
		int def_queued = (is_yrparity || MaximumQueuedObjects >= 100) ? 100 : MaximumQueuedObjects;
		MaximumQueuedObjects = ini.Get_Int(GENERAL, "MaximumQueuedObjects", def_queued);

		ContinuousDestinationCheck = ini.Get_Bool(GENERAL, "ContinuousDestinationCheck", ContinuousDestinationCheck);
		InstantStraightTrackStop = ini.Get_Bool(GENERAL, "InstantStraightTrackStop", InstantStraightTrackStop);
		BlockagePathDelay = ini.Get_Int(GENERAL, "BlockagePathDelay", BlockagePathDelay);
		BalloonHoverPathingFix = ini.Get_Bool(GENERAL, "BalloonHoverPathingFix", BalloonHoverPathingFix);
		FixPiggybackState = ini.Get_Bool(GENERAL, "FixPiggybackState", FixPiggybackState);
		PreserveGlideOnFire = ini.Get_Bool(GENERAL, "PreserveGlideOnFire", PreserveGlideOnFire);
		VehicleFireOnMove = ini.Get_Bool(GENERAL, "VehicleFireOnMove", VehicleFireOnMove);
		MoveDropsTarget = ini.Get_Bool(GENERAL, "MoveDropsTarget", MoveDropsTarget);
		PatrolGuardsOnArrival = ini.Get_Bool(GENERAL, "PatrolGuardsOnArrival", PatrolGuardsOnArrival);
		StickyTakesOrders = ini.Get_Bool(GENERAL, "StickyTakesOrders", StickyTakesOrders);
		DefenseIdleSweep = ini.Get_Bool(GENERAL, "DefenseIdleSweep", DefenseIdleSweep);
		UpgradeQueueLimit = ini.Get_Bool(GENERAL, "UpgradeQueueLimit", UpgradeQueueLimit);
		UpgradeSell = ini.Get_Bool(GENERAL, "UpgradeSell", UpgradeSell);
		UpgradeSellRefund = std::clamp(ini.Get_Int(GENERAL, "UpgradeSellRefund", UpgradeSellRefund), 0, 100);
		AircraftLookPerCell = ini.Get_Bool(GENERAL, "AircraftLookPerCell", AircraftLookPerCell);
		ReverseMove = ini.Get_Bool(GENERAL, "ReverseMove", ReverseMove);
		ReverseSpeed = std::clamp(ini.Get_Float(GENERAL, "ReverseSpeed", ReverseSpeed), 0.1, 1.0);
		ReverseFireArc = std::clamp(ini.Get_Float(GENERAL, "ReverseFireArc", ReverseFireArc), 0.0, 90.0);
		AircraftGiveUpFrames = std::max(0, ini.Get_Int(GENERAL, "AircraftGiveUpFrames", AircraftGiveUpFrames));
		AircraftFireWhileMoving = ini.Get_Bool(GENERAL, "AircraftFireWhileMoving", AircraftFireWhileMoving);
		SpyEffects = ini.Get_Bool(GENERAL, "SpyEffects", SpyEffects);
		SpyRadarBlackout = std::max(0, ini.Get_Int(GENERAL, "SpyRadarBlackout", SpyRadarBlackout));
		SpyPowerBlackout = std::max(0, ini.Get_Int(GENERAL, "SpyPowerBlackout", SpyPowerBlackout));
		SpyMoneyStealPercent = std::clamp((int)(ini.Get_Float(GENERAL, "SpyMoneyStealPercent", SpyMoneyStealPercent / 100.0) * 100.0 + 0.5), 0, 100);
		SpyMoneyStealMax = std::max(0, ini.Get_Int(GENERAL, "SpyMoneyStealMax", SpyMoneyStealMax));
		ApproachGiveUpFrames = std::max(0, ini.Get_Int(GENERAL, "ApproachGiveUpFrames", ApproachGiveUpFrames));
		GuardLeash = ini.Get_Bool(GENERAL, "GuardLeash", GuardLeash);
		ApproachReplanChase = ini.Get_Bool(GENERAL, "ApproachReplanChase", ApproachReplanChase);
		PlayerAttackKeepsTarget = ini.Get_Bool(GENERAL, "PlayerAttackKeepsTarget", PlayerAttackKeepsTarget);
		HealerEscort = ini.Get_Bool(GENERAL, "HealerEscort", HealerEscort);
		HoverMoveWhileTurning = ini.Get_Bool(GENERAL, "HoverMoveWhileTurning", HoverMoveWhileTurning);
		JumpjetHoldsNearStructures = ini.Get_Bool(GENERAL, "JumpjetHoldsNearStructures", JumpjetHoldsNearStructures);
		HealerGuardRange = std::clamp(ini.Get_Int(GENERAL, "HealerGuardRange", HealerGuardRange), 0, 32);
		PathBlockageEarlyStart = ini.Get_Bool(GENERAL, "PathBlockageEarlyStart", PathBlockageEarlyStart);
		AircraftAirToAir = ini.Get_Bool(GENERAL, "AircraftAirToAir", AircraftAirToAir);
		StreamNeedsClearGround = ini.Get_Bool(GENERAL, "StreamNeedsClearGround", StreamNeedsClearGround);
		SAMTracksWhileTurning = ini.Get_Bool(GENERAL, "SAMTracksWhileTurning", SAMTracksWhileTurning);
		AnticipateGates = ini.Get_Bool(GENERAL, "AnticipateGates", AnticipateGates);
		VeinsGrowOnSlopes = ini.Get_Bool(GENERAL, "VeinsGrowOnSlopes", VeinsGrowOnSlopes);
		VeinholeSlopeReach = VeinSlope::Clamp_Slope_Reach(ini.Get_Int(GENERAL, "VeinholeSlopeReach", VeinholeSlopeReach));
		GroupMoveFormation = ini.Get_Bool(GENERAL, "GroupMoveFormation", GroupMoveFormation);
		DefenceResponse = std::clamp(ini.Get_Int(GENERAL, "DefenceResponse", DefenceResponse), 0, 32);
		DefenceResponseHealth = std::clamp(ini.Get_Float(GENERAL, "DefenceResponseHealth", DefenceResponseHealth), 0.0, 1.0);
		ArtilleryDucking = std::clamp(ini.Get_Int(GENERAL, "ArtilleryDucking", ArtilleryDucking), 0, 8);
		InfantryFireOnMove = ini.Get_Bool(GENERAL, "InfantryFireOnMove", InfantryFireOnMove);
		WallsBlockSight = ini.Get_Bool(GENERAL, "WallsBlockSight", WallsBlockSight);
		SensorArrayReveal = ini.Get_Bool(GENERAL, "SensorArrayReveal", SensorArrayReveal);
		SensorArrayAccuracy = std::clamp(ini.Get_Int(GENERAL, "SensorArrayAccuracy", SensorArrayAccuracy), 0, 100);
		HalfCliffSight = std::clamp(ini.Get_Int(GENERAL, "HalfCliffSight", HalfCliffSight), 0, 100);
		TertiaryWeapons = ini.Get_Bool(GENERAL, "TertiaryWeapons", TertiaryWeapons);
		MaxWaypointPathLength = ini.Get_Int(GENERAL, "MaxWaypointPathLength", MaxWaypointPathLength);
		TreeStrength = ini.Get_Int(GENERAL, "TreeStrength", TreeStrength);
		DropPodInfantryMinimum = ini.Get_Int(GENERAL, "DropPodInfantryMinimum", DropPodInfantryMinimum);
		DropPodInfantryMaximum = ini.Get_Int(GENERAL, "DropPodInfantryMaximum", DropPodInfantryMaximum);
		LevitateLocomotionClass::Read_INI(ini);
		EngineerCaptureLevel = (float)ini.Get_Float(GENERAL, "EngineerCaptureLevel", EngineerCaptureLevel);
		EngineerDamage = (float)ini.Get_Float(GENERAL, "EngineerDamage", EngineerDamage);
		EscortRange = AreaGuardEscort::Cells_To_Leptons(ini.Get_Int(GENERAL, "EscortRange", AreaGuardEscort::Leptons_To_Cells(EscortRange)));
		AbandonTargetEscortRange = AreaGuardEscort::Cells_To_Leptons(ini.Get_Int(GENERAL, "AbandonTargetEscortRange", AreaGuardEscort::Leptons_To_Cells(AbandonTargetEscortRange)));
		IsTiberiumStorage = ini.Get_Bool(GENERAL, "TiberiumStorage", IsTiberiumStorage);
		IsPersistTagsOnAIDeploy = ini.Get_Bool(GENERAL, "PersistTagsOnAIDeploy", IsPersistTagsOnAIDeploy);
		IsHasPlayerNormal = ini.Get_Bool(GENERAL, "HasPlayerNormal", IsHasPlayerNormal);
		TalkBubbleTime = int(TIMER_SECOND * ini.Get_Float(GENERAL, "TalkBubbleTime", TalkBubbleTime * (1.0f/TIMER_SECOND)));
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * RulesClass::MPlayer -- Fetch and process the multiplayer default settings.                  *
 *                                                                                             *
 *    This is used to set the default settings for the multiplayer system.                     *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database.                                            *
 *                                                                                             *
 * OUTPUT:  bool; Was the multiplayer default override section found and processed?            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::MPlayer(CCINIClass const & ini)
{
	static char const * const MPLAYER = "MultiplayerDefaults";
	if (ini.Is_Present(MPLAYER)) {
		MPMoney = ini.Get_Int(MPLAYER, "Money", MPMoney);
		MPMaxMoney = ini.Get_Int(MPLAYER, "MaxMoney", MPMaxMoney);
		MPUnitCount = ini.Get_Int(MPLAYER, "UnitCount", MPUnitCount);
		MPBuildLevel = ini.Get_Int(MPLAYER, "TechLevel", MPBuildLevel);
		IsMPBridgeDestruction = ini.Get_Bool(MPLAYER, "BridgeDestruction", IsMPBridgeDestruction);
		IsMPShadowGrow = ini.Get_Bool(MPLAYER, "ShadowGrow", IsMPShadowGrow);
		IsMPBasesOn = ini.Get_Bool(MPLAYER, "Bases", IsMPBasesOn);
		IsMPTiberiumGrow = ini.Get_Bool(MPLAYER, "TiberiumGrows", IsMPTiberiumGrow);
		IsMPCrates = ini.Get_Bool(MPLAYER, "Crates", IsMPCrates);
		IsMPCaptureTheFlag = ini.Get_Bool(MPLAYER, "CaptureTheFlag", IsMPCaptureTheFlag);
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * RulesClass::Heap_Maximums -- Fetch and process the heap override values.                    *
 *                                                                                             *
 *    This fetches the maximum heap sizes from the database specified. The heaps will be       *
 *    initialized by this routine as indicated.                                                *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database.                                            *
 *                                                                                             *
 * OUTPUT:  bool; Was the maximum section found and processed?                                 *
 *                                                                                             *
 * WARNINGS:   This process is catastrophic to any data currently existing in the heaps        *
 *             modified. This should only be processed during the game initialization stage.   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Heap_Maximums(CCINIClass const & ini)
{
	/*
	**	Heap maximum values.
	*/
	static char const * const MAXIMUMS = "Maximums";
	if (ini.Is_Present(MAXIMUMS)) {
		MaxPlayers = ini.Get_Int(MAXIMUMS, "Players", MaxPlayers);
	}

	return(true);
}


/// <summary>
/// Creates the infantry types declared in the control file.
/// Each entry of the infantry list names a soldier, which is created if the game has not
/// heard of it before. The soldier then reads its own section for its statistics.
/// </summary>
/// <returns>bool; Were any infantry declared?</returns>
bool RulesClass::Do_InfantryTypes(CCINIClass const & ini)
{
	static char const * const INFANTRYTYPES = "InfantryTypes";
	char buffer[32];
	int count = ini.Entry_Count(INFANTRYTYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(INFANTRYTYPES, ini.Get_Entry(INFANTRYTYPES, i), "", buffer, sizeof(buffer))) {
			InfantryTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the house types declared in the control file.
/// Each entry of the house list names a house, which is created if the game has not heard
/// of it before. The house then reads its own section for its personality and colors.
/// </summary>
/// <returns>bool; Were any houses declared?</returns>
bool RulesClass::Do_HouseTypes(CCINIClass const & ini)
{
	static char const * const HOUSES = "Houses";
	char buffer[32];
	int count = ini.Entry_Count(HOUSES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(HOUSES, ini.Get_Entry(HOUSES, i), "", buffer, sizeof(buffer))) {
			HouseTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the vehicle types declared in the control file.
/// Each entry of the vehicle list names a vehicle, which is created if the game has not
/// heard of it before. The vehicle then reads its own section for its statistics.
/// </summary>
/// <returns>bool; Were any vehicles declared?</returns>
bool RulesClass::Do_VehicleTypes(CCINIClass const & ini)
{
	static char const * const VEHICLETYPES = "VehicleTypes";
	char buffer[32];
	int count = ini.Entry_Count(VEHICLETYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(VEHICLETYPES, ini.Get_Entry(VEHICLETYPES, i), "", buffer, sizeof(buffer))) {
			UnitTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the aircraft types declared in the control file.
/// Each entry of the aircraft list names an aircraft, which is created if the game has not
/// heard of it before. The aircraft then reads its own section for its statistics.
/// </summary>
/// <returns>bool; Were any aircraft declared?</returns>
bool RulesClass::Do_AircraftTypes(CCINIClass const & ini)
{
	static char const * const AIRCRAFTTYPES = "AircraftTypes";
	char buffer[32];
	int count = ini.Entry_Count(AIRCRAFTTYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(AIRCRAFTTYPES, ini.Get_Entry(AIRCRAFTTYPES, i), "", buffer, sizeof(buffer))) {
			AircraftTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the sides declared in the control file and populates them.
/// A side is the umbrella a group of houses fights under -- GDI and Nod being the obvious
/// pair. Each entry names a side and lists the houses that belong to it, and every house
/// named is pointed back at its side so that either can be reached from the other.
/// </summary>
/// <returns>bool; Were any sides declared?</returns>
bool RulesClass::Do_Sides(CCINIClass const & ini)
{
	static char const * const SIDES = "Sides";
	int count = ini.Entry_Count(SIDES);
	if (count <= 0) {
		return(false);
	}
	DebugString("Processing sides.\n");
	for (int i = 0; i < count; i++) {
		char const * name = ini.Get_Entry(SIDES, i);
		int side = SideClass::From_Name(name);
		SideClass * sidep;
		if (side == SIDE_NONE) {
			sidep = new SideClass(name);
		} else {
			sidep = ::Sides[side];
		}
		DebugString("Side %d: %s \n", i, (char const *)sidep->IniName);
		sidep->Houses = ini.Get_House_List(SIDES, name, sidep->Houses);
		for (int house = 0; house < sidep->Houses.Count(); house++) {
			side = sidep->Houses[house];
			HouseTypes[side]->Side = (SideType)::Sides.ID(sidep);
			DebugString("  %s\n", (char const *)HouseTypes[side]->IniName);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the super weapon types declared in the control file.
/// Each entry of the super weapon list names a super weapon, which is created if the game
/// has not heard of it before. The weapon then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any super weapons declared?</returns>
bool RulesClass::Do_SuperWeaponTypes(CCINIClass const & ini)
{
	static char const * const SUPERWEAPONTYPES = "SuperWeaponTypes";
	char buffer[32];
	int count = ini.Entry_Count(SUPERWEAPONTYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(SUPERWEAPONTYPES, ini.Get_Entry(SUPERWEAPONTYPES, i), "", buffer, sizeof(buffer))) {
			SuperWeaponTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the building types declared in the control file.
/// Each entry of the building list names a building, which is created if the game has not
/// heard of it before. The building then reads its own section for its statistics.
/// </summary>
/// <returns>bool; Were any buildings declared?</returns>
bool RulesClass::Do_BuildingTypes(CCINIClass const & ini)
{
	static char const * const BUILDINGTYPES = "BuildingTypes";
	char buffer[32];
	int count = ini.Entry_Count(BUILDINGTYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(BUILDINGTYPES, ini.Get_Entry(BUILDINGTYPES, i), "", buffer, sizeof(buffer))) {
			BuildingTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the terrain types declared in the control file.
/// Each entry of the terrain list names a terrain object, which is created if the game has
/// not heard of it before. The object then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any terrain objects declared?</returns>
bool RulesClass::Do_TerrainTypes(CCINIClass const & ini)
{
	static char const * const TERRAINTYPES = "TerrainTypes";
	char buffer[32];
	int count = ini.Entry_Count(TERRAINTYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(TERRAINTYPES, ini.Get_Entry(TERRAINTYPES, i), "", buffer, sizeof(buffer))) {
			TerrainTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the team types declared in the control file.
/// Unlike the other type readers, each team is filled in as soon as it is created, since a
/// team declaration carries its whole roster and script assignment with it.
/// </summary>
/// <returns>bool; Were any teams declared?</returns>
bool RulesClass::Do_TeamTypes(CCINIClass const & ini)
{
	static char const * const TEAMS = "Teams";
	int count = ini.Entry_Count(TEAMS);
	for (int i = 0; i < count; i++) {
		TeamTypeClass * team = TGet_Class<TeamTypeClass>(ini, TEAMS, ini.Get_Entry(TEAMS, i), NULL);
		team->Read_INI(ini);
	}
	return(count > 0);
}


/// <summary>
/// Creates the smudge types declared in the control file.
/// Each entry of the smudge list names a smudge, which is created if the game has not
/// heard of it before. The smudge then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any smudges declared?</returns>
bool RulesClass::Do_SmudgeTypes(CCINIClass const & ini)
{
	static char const * const SMUDGETYPES = "SmudgeTypes";
	char buffer[32];
	int count = ini.Entry_Count(SMUDGETYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(SMUDGETYPES, ini.Get_Entry(SMUDGETYPES, i), "", buffer, sizeof(buffer))) {
			SmudgeTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the overlay types declared in the control file.
/// Each entry of the overlay list names an overlay, which is created if the game has not
/// heard of it before. The overlay then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any overlays declared?</returns>
bool RulesClass::Do_OverlayTypes(CCINIClass const & ini)
{
	static char const * const OVERLAYTYPES = "OverlayTypes";
	char buffer[32];
	int count = ini.Entry_Count(OVERLAYTYPES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(OVERLAYTYPES, ini.Get_Entry(OVERLAYTYPES, i), "", buffer, sizeof(buffer))) {
			OverlayTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the animation types declared in the control file.
/// Each entry of the animation list names an animation, which is created if the game has
/// not heard of it before. The animation then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any animations declared?</returns>
bool RulesClass::Do_AnimTypes(CCINIClass const & ini)
{
	char const * const ANIMATIONS = "Animations";
	char buffer[32];
	int count = ini.Entry_Count(ANIMATIONS);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(ANIMATIONS, ini.Get_Entry(ANIMATIONS, i), "", buffer, sizeof(buffer))) {
			AnimTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the voxel animation types declared in the control file.
/// Each entry of the voxel animation list names a type, which is created if the game has
/// not heard of it before. The type then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any voxel animations declared?</returns>
bool RulesClass::Do_VoxelAnimTypes(CCINIClass const & ini)
{
	char const * const VOXELANIMS = "VoxelAnims";
	char buffer[32];
	int count = ini.Entry_Count(VOXELANIMS);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(VOXELANIMS, ini.Get_Entry(VOXELANIMS, i), "", buffer, sizeof(buffer))) {
			VoxelAnimTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the warhead types declared in the control file.
/// Each entry of the warhead list names a warhead, which is created if the game has not
/// heard of it before. The warhead then reads its own section for its damage behavior.
/// </summary>
/// <returns>bool; Were any warheads declared?</returns>
bool RulesClass::Do_WarheadTypes(CCINIClass const & ini)
{
	char buffer[32];
	int count = ini.Entry_Count("Warheads");
	for (int i = 0; i < count; i++) {
		if (ini.Get_String("Warheads", ini.Get_Entry("Warheads", i), "", buffer, sizeof(buffer))) {
			WarheadTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the particle types declared in the control file.
/// Each entry of the particle list names a particle, which is created if the game has not
/// heard of it before. The particle then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any particles declared?</returns>
bool RulesClass::Do_ParticleTypes(CCINIClass const & ini)
{
	char const * const PARTICLES = "Particles";
	char buffer[32];
	int count = ini.Entry_Count(PARTICLES);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(PARTICLES, ini.Get_Entry(PARTICLES, i), "", buffer, sizeof(buffer))) {
			ParticleTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/// <summary>
/// Creates the particle system types declared in the control file.
/// Each entry of the particle system list names a system, which is created if the game has
/// not heard of it before. The system then reads its own section for its behavior.
/// </summary>
/// <returns>bool; Were any particle systems declared?</returns>
bool RulesClass::Do_ParticleSystemTypes(CCINIClass const & ini)
{
	char const * const PARTICLESYSTEMS = "ParticleSystems";
	char buffer[32];
	int count = ini.Entry_Count(PARTICLESYSTEMS);
	for (int i = 0; i < count; i++) {
		if (ini.Get_String(PARTICLESYSTEMS, ini.Get_Entry(PARTICLESYSTEMS, i), "", buffer, sizeof(buffer))) {
			ParticleSystemTypeClass::Find_Or_Make(buffer);
		}
	}
	return(count > 0);
}


/***********************************************************************************************
 * RulesClass::AI -- Processes the AI control constants from the database.                     *
 *                                                                                             *
 *    This will examine the database specified and set the AI override values accordingly.     *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database that holds the AI overrides.                *
 *                                                                                             *
 * OUTPUT:  bool; Was the AI section found and processed?                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::AI(CCINIClass const & ini)
{
	static char const * const AI = "AI";
	if (ini.Is_Present(AI)) {
		BuildConst = Or_Keep(TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildConst", BuildConst), BuildConst);
		BuildPower = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildPower", BuildPower);
		BuildRefinery = Or_Keep(TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildRefinery", BuildRefinery), BuildRefinery);
		BuildBarracks = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildBarracks", BuildBarracks);
		BuildTech = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildTech", BuildTech);
		BuildWeapons = Or_Keep(TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildWeapons", BuildWeapons), BuildWeapons);
		BuildDefense = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildDefense", BuildDefense);
		BuildPDefense = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildPDefense", BuildPDefense);
		BuildAA = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildAA", BuildAA);
		BuildHelipad = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildHelipad", BuildHelipad);
		BuildRadar = TGet_TypeList<BuildingTypeClass>(ini, AI, "BuildRadar", BuildRadar);
		ConcreteWalls = TGet_TypeList<BuildingTypeClass>(ini, AI, "ConcreteWalls", ConcreteWalls);
		NSGates = TGet_TypeList<BuildingTypeClass>(ini, AI, "NSGates", NSGates);
		EWGates = TGet_TypeList<BuildingTypeClass>(ini, AI, "EWGates", EWGates);
		AttackInterval = ini.Get_Float(AI, "AttackInterval", AttackInterval);
		AttackDelay = ini.Get_Float(AI, "AttackDelay", AttackDelay);
		PatrolTime = ini.Get_Float(AI, "PatrolScan", PatrolTime);
		RepairThreshhold = ini.Get_Int(AI, "CreditReserve", RepairThreshhold);
		PathDelay = ini.Get_Float(AI, "PathDelay", PathDelay);
		BlockagePathDelay = ini.Get_Int(AI, "BlockagePathDelay", BlockagePathDelay);
		TiberiumShortScan = ini.Get_Lepton(AI, "TiberiumNearScan", TiberiumShortScan);
		TiberiumLongScan = ini.Get_Lepton(AI, "TiberiumFarScan", TiberiumLongScan);
		AutocreateTime = ini.Get_Float(AI, "AutocreateTime", AutocreateTime);
		InfantryReserve = ini.Get_Int(AI, "InfantryReserve", InfantryReserve);
		InfantryBaseMult = ini.Get_Int(AI, "InfantryBaseMult", InfantryBaseMult);
		PowerSurplus = ini.Get_Int(AI, "PowerSurplus", PowerSurplus);
		BaseSizeAdd = ini.Get_Int(AI, "BaseSizeAdd", BaseSizeAdd);
		RefineryRatio = ini.Get_Float(AI, "RefineryRatio", RefineryRatio);
		RefineryLimit = ini.Get_Int(AI, "RefineryLimit", RefineryLimit);
		HarvestersPerRefinery = ini.Get_IntList(AI, "HarvestersPerRefinery", HarvestersPerRefinery);
		IsAIOneHarvesterInSingleplayer = ini.Get_Bool(AI, "AIOneHarvesterInSingleplayer", IsAIOneHarvesterInSingleplayer);
		IsAIRepairBaseNodes = ini.Get_Bool(AI, "AIRepairBaseNodes", IsAIRepairBaseNodes);
		BarracksRatio = ini.Get_Float(AI, "BarracksRatio", BarracksRatio);
		BarracksLimit = ini.Get_Int(AI, "BarracksLimit", BarracksLimit);
		WarRatio = ini.Get_Float(AI, "WarRatio", WarRatio);
		WarLimit = ini.Get_Int(AI, "WarLimit", WarLimit);
		DefenseRatio = ini.Get_Float(AI, "DefenseRatio", DefenseRatio);
		DefenseLimit = ini.Get_Int(AI, "DefenseLimit", DefenseLimit);
		AARatio = ini.Get_Float(AI, "AARatio", AARatio);
		AALimit = ini.Get_Int(AI, "AALimit", AALimit);
		TeslaRatio = ini.Get_Float(AI, "TeslaRatio", TeslaRatio);
		TeslaLimit = ini.Get_Int(AI, "TeslaLimit", TeslaLimit);
		HelipadRatio = ini.Get_Float(AI, "HelipadRatio", HelipadRatio);
		HelipadLimit = ini.Get_Int(AI, "HelipadLimit", HelipadLimit);
		AirstripRatio = ini.Get_Float(AI, "AirstripRatio", AirstripRatio);
		AirstripLimit = ini.Get_Int(AI, "AirstripLimit", AirstripLimit);
		IsCompEasyBonus = ini.Get_Bool(AI, "CompEasyBonus", IsCompEasyBonus);
		IsComputerParanoid = ini.Get_Bool(AI, "Paranoid", IsComputerParanoid);
		PowerEmergencyFraction = ini.Get_Float(AI, "PowerEmergency", PowerEmergencyFraction);
		AIBaseSpacing = ini.Get_Int(AI, "AIBaseSpacing", AIBaseSpacing);
		GDIWallDefense = ini.Get_Float(AI, "GDIWallDefense", GDIWallDefense);
		GDIWallDefenseCoefficient = ini.Get_Float(AI, "GDIWallDefenseCoefficient", GDIWallDefenseCoefficient);
		NodBaseDefenseCoefficient = ini.Get_Float(AI, "NodBaseDefenseCoefficient", NodBaseDefenseCoefficient);
		GDIBaseDefenseCoefficient = ini.Get_Float(AI, "GDIBaseDefenseCoefficient", GDIBaseDefenseCoefficient);
		MaximumBaseDefenseValue = ini.Get_Int(AI, "MaximumBaseDefenseValue", MaximumBaseDefenseValue);
		ComputerBaseDefenseResponse = ini.Get_Int(AI, "ComputerBaseDefenseResponse", ComputerBaseDefenseResponse);
		AIDetectDisguise = ini.Get_Bool(AI, "AIDetectDisguise", AIDetectDisguise);

		// The computer-player overhaul (AIOverhaulRules in rules.h); no INI file sets these.
		AIOverhaul.Search = ini.Get_Bool(AI, "AINewSearch", AIOverhaul.Search);
		AIOverhaul.Defence = ini.Get_Bool(AI, "AINewDefence", AIOverhaul.Defence);

		// Stage 1a, the search and the scout (AISearchRules in rules.h); no INI file sets these.
		AISearch.StartReach = ini.Get_Int(AI, "AISearchStartReach", AISearch.StartReach);
		AISearch.BaseReach = ini.Get_Int(AI, "AISearchBaseReach", AISearch.BaseReach);
		AISearch.GoneWait = ini.Get_Int(AI, "AISearchGoneWait", AISearch.GoneWait);
		AISearch.LookMargin = ini.Get_Int(AI, "AISearchLookMargin", AISearch.LookMargin);
		AISearch.RecheckMin = std::clamp(ini.Get_Int(AI, "AISearchRecheckMin", AISearch.RecheckMin), 0, 1 << 20);
		AISearch.RecheckMax = std::clamp(ini.Get_Int(AI, "AISearchRecheckMax", AISearch.RecheckMax), 0, 1 << 20);
		AISearch.RecheckMargin = ini.Get_Int(AI, "AISearchRecheckMargin", AISearch.RecheckMargin);
		AISearch.EmptyNeedsSensor = ini.Get_Bool(AI, "AISearchEmptyNeedsSensor", AISearch.EmptyNeedsSensor);
		AISearch.FixedStartsKnown = ini.Get_Bool(AI, "AISearchFixedStartsKnown", AISearch.FixedStartsKnown);
		AISearch.ScoutFastSpeed = ini.Get_Int(AI, "AIScoutFastSpeed", AISearch.ScoutFastSpeed);
		AISearch.ScoutBackoff1 = ini.Get_Int(AI, "AIScoutBackoff1", AISearch.ScoutBackoff1);
		AISearch.ScoutBackoff2 = ini.Get_Int(AI, "AIScoutBackoff2", AISearch.ScoutBackoff2);
		AISearch.ScoutBackoff3 = ini.Get_Int(AI, "AIScoutBackoff3", AISearch.ScoutBackoff3);
		AISearch.ScoutLossesForMeans = ini.Get_Int(AI, "AIScoutLossesForMeans", AISearch.ScoutLossesForMeans);
		AISearch.ScoutGroupSize = ini.Get_Int(AI, "AIScoutGroupSize", AISearch.ScoutGroupSize);
		AISearch.ScoutRestFrames = ini.Get_Int(AI, "AIScoutRestFrames", AISearch.ScoutRestFrames);
		AISearch.TeamClaimFrames = ini.Get_Int(AI, "AITeamClaimFrames", AISearch.TeamClaimFrames);
		AISearch.ScoutClaimFrames = ini.Get_Int(AI, "AIScoutClaimFrames", AISearch.ScoutClaimFrames);
		AISearch.ScoutLegFrames = ini.Get_Int(AI, "AIScoutLegFrames", AISearch.ScoutLegFrames);
		AISearch.ScoutTryFrames = ini.Get_Int(AI, "AIScoutTryFrames", AISearch.ScoutTryFrames);
		AISearch.ScoutSameLegs = ini.Get_Int(AI, "AIScoutSameLegs", AISearch.ScoutSameLegs);
		AISearch.ScoutStuckFrames = ini.Get_Int(AI, "AIScoutStuckFrames", AISearch.ScoutStuckFrames);
		AISearch.ScoutFirstWait = ini.Get_Int(AI, "AIScoutFirstWait", AISearch.ScoutFirstWait);
		AISearch.CloakFrame = ini.Get_Int(AI, "AISearchCloakFrame", AISearch.CloakFrame);
		AISearch.CloakSpeed = ini.Get_Int(AI, "AISearchCloakSpeed", AISearch.CloakSpeed);
		AISearch.Seer = ini.Get_Bool(AI, "AISearchSeer", AISearch.Seer);
		AIOverhaul.DefenceWindow = ini.Get_Int(AI, "AIDefenceWindow", AIOverhaul.DefenceWindow);
		AIOverhaul.DefenceCap = ini.Get_Int(AI, "AIDefenceCap", AIOverhaul.DefenceCap);
		AIOverhaul.DefenceAnswer = ini.Get_Int(AI, "AIDefenceAnswer", AIOverhaul.DefenceAnswer);
		AIOverhaul.DefenceLostShare = ini.Get_Int(AI, "AIDefenceLostShare", AIOverhaul.DefenceLostShare);
		AIOverhaul.DefenceLeash = ini.Get_Int(AI, "AIDefenceLeash", AIOverhaul.DefenceLeash);
		AIOverhaul.HarvestQuiet = ini.Get_Int(AI, "AIHarvestQuiet", AIOverhaul.HarvestQuiet);
		AIOverhaul.HarvestClear = ini.Get_Int(AI, "AIHarvestClear", AIOverhaul.HarvestClear);
		AIOverhaul.HarvestEscort = ini.Get_Int(AI, "AIHarvestEscort", AIOverhaul.HarvestEscort);
		AIOverhaul.DefenceHurt = ini.Get_Int(AI, "AIDefenceHurt", AIOverhaul.DefenceHurt);
		// aifair-3602: the answer to a veinhole (AIVeinThreat::Values in aiveinthreat.h).
		AIOverhaul.Veinhole = ini.Get_Bool(AI, "AINewVeinhole", AIOverhaul.Veinhole);
		AIOverhaul.Vein.Losses = ini.Get_Int(AI, "AIVeinLosses", AIOverhaul.Vein.Losses);
		AIOverhaul.Vein.Damage = ini.Get_Int(AI, "AIVeinDamage", AIOverhaul.Vein.Damage);
		AIOverhaul.Vein.BaseCells = ini.Get_Int(AI, "AIVeinBaseCells", AIOverhaul.Vein.BaseCells);
		AIOverhaul.Vein.RouteHits = ini.Get_Int(AI, "AIVeinRouteHits", AIOverhaul.Vein.RouteHits);
		AIOverhaul.Vein.Force = ini.Get_Int(AI, "AIVeinForce", AIOverhaul.Vein.Force);
		AIOverhaul.Vein.ForceMin = ini.Get_Int(AI, "AIVeinForceMin", AIOverhaul.Vein.ForceMin);
		AIOverhaul.Vein.GiveUp = ini.Get_Int(AI, "AIVeinGiveUp", AIOverhaul.Vein.GiveUp);
		AIOverhaul.Vein.Retry = ini.Get_Int(AI, "AIVeinRetry", AIOverhaul.Vein.Retry);

		// Stage 3, bigger and sooner attacks (AIAttack::Values in aiattack.h); no INI file sets these.
		AIOverhaul.Attack = ini.Get_Bool(AI, "AINewAttack", AIOverhaul.Attack);
		Attack.SpendLow = ini.Get_Int(AI, "AISpendLow", Attack.SpendLow);
		Attack.SpendHigh = ini.Get_Int(AI, "AISpendHigh", Attack.SpendHigh);
		Attack.SpendFast = ini.Get_Int(AI, "AISpendFast", Attack.SpendFast);
		Attack.SpendHold = ini.Get_Int(AI, "AISpendHold", Attack.SpendHold);
		Attack.RichCredits = ini.Get_Int(AI, "AISpendRich", Attack.RichCredits);
		Attack.CheapCost = ini.Get_Int(AI, "AISpendCheapCost", Attack.CheapCost);
		Attack.CheapPercent = ini.Get_Int(AI, "AISpendCheapPercent", Attack.CheapPercent);
		Attack.WeightUp = ini.Get_Int(AI, "AIWeightUp", Attack.WeightUp);
		Attack.WeightDown = ini.Get_Int(AI, "AIWeightDown", Attack.WeightDown);
		// The first-wave deadline at Hard per style (AIPersonalityIndex order), and the level's share of it.
		Attack.Deadline[0] = ini.Get_Int(AI, "AIFirstWaveBalanced", Attack.Deadline[0]);
		Attack.Deadline[1] = ini.Get_Int(AI, "AIFirstWaveRusher", Attack.Deadline[1]);
		Attack.Deadline[2] = ini.Get_Int(AI, "AIFirstWaveTurtle", Attack.Deadline[2]);
		Attack.Deadline[3] = ini.Get_Int(AI, "AIFirstWaveGuerrilla", Attack.Deadline[3]);
		Attack.Deadline[4] = ini.Get_Int(AI, "AIFirstWaveSteamroller", Attack.Deadline[4]);
		Attack.Deadline[5] = ini.Get_Int(AI, "AIFirstWaveUrbanist", Attack.Deadline[5]);
		Attack.LevelPercent[0] = ini.Get_Int(AI, "AIFirstWaveEasy", Attack.LevelPercent[0]);
		Attack.LevelPercent[1] = ini.Get_Int(AI, "AIFirstWaveMedium", Attack.LevelPercent[1]);
		Attack.LevelPercent[2] = ini.Get_Int(AI, "AIFirstWaveHard", Attack.LevelPercent[2]);

		// Stage 4, waves that gather and fight (AIArmy::Values in aiarmy.h); no INI file sets these.
		AIOverhaul.Army = ini.Get_Bool(AI, "AINewArmy", AIOverhaul.Army);
		Army.RouteCap = ini.Get_Int(AI, "AIArmyRouteCap", Army.RouteCap);
		Army.HomeDistance = ini.Get_Int(AI, "AIArmyHomeDistance", Army.HomeDistance);
		Army.StageDistance = ini.Get_Int(AI, "AIArmyStageDistance", Army.StageDistance);
		Army.RouteSpread = ini.Get_Int(AI, "AIArmyRouteSpread", Army.RouteSpread);
		Army.ArrivePercent = ini.Get_Int(AI, "AIArmyArrivePercent", Army.ArrivePercent);
		Army.ArriveCells = ini.Get_Int(AI, "AIArmyArriveCells", Army.ArriveCells);
		Army.JoinWait = ini.Get_Int(AI, "AIArmyJoinWait", Army.JoinWait);
		Army.HomeWait = ini.Get_Int(AI, "AIArmyHomeWait", Army.HomeWait);
		Army.StageWait = ini.Get_Int(AI, "AIArmyStageWait", Army.StageWait);
		Army.MarchWait = ini.Get_Int(AI, "AIArmyMarchWait", Army.MarchWait);
		Army.HopCells = ini.Get_Int(AI, "AIArmyHopCells", Army.HopCells);
		Army.HopWait = ini.Get_Int(AI, "AIArmyHopWait", Army.HopWait);
		Army.StrikeCells = ini.Get_Int(AI, "AIArmyStrikeCells", Army.StrikeCells);
		Army.Jitter = ini.Get_Int(AI, "AIArmyJitter", Army.Jitter);
		Army.JitterFrames = ini.Get_Int(AI, "AIArmyJitterFrames", Army.JitterFrames);
		Army.Outmatch = ini.Get_Int(AI, "AIArmyOutmatch", Army.Outmatch);
		Army.DefenceRadius = ini.Get_Int(AI, "AIArmyDefenceRadius", Army.DefenceRadius);
		Army.OutmatchWait = ini.Get_Int(AI, "AIArmyOutmatchWait", Army.OutmatchWait);
		Army.OutmatchRecheck = ini.Get_Int(AI, "AIArmyOutmatchRecheck", Army.OutmatchRecheck);
		Army.MaxTurns = ini.Get_Int(AI, "AIArmyMaxTurns", Army.MaxTurns);
		Army.AnswerCells = ini.Get_Int(AI, "AIArmyAnswerCells", Army.AnswerCells);
		Army.HitMemory = ini.Get_Int(AI, "AIArmyHitMemory", Army.HitMemory);
		Army.LeashCells = ini.Get_Int(AI, "AIArmyLeashCells", Army.LeashCells);
		Army.ModeHold = ini.Get_Int(AI, "AIArmyModeHold", Army.ModeHold);
		Army.TargetBonus = ini.Get_Int(AI, "AIArmyTargetBonus", Army.TargetBonus);
		Army.QuarterPercent = ini.Get_Int(AI, "AIArmyQuarterPercent", Army.QuarterPercent);
		Army.BlockCells = ini.Get_Int(AI, "AIArmyBlockCells", Army.BlockCells);
		Army.ProbePercent = ini.Get_Int(AI, "AIArmyProbePercent", Army.ProbePercent);
		Army.ProbeTime = ini.Get_Int(AI, "AIArmyProbeTime", Army.ProbeTime);
		Army.FollowCells = ini.Get_Int(AI, "AIArmyFollowCells", Army.FollowCells);
		Army.FightTime = ini.Get_Int(AI, "AIArmyFightTime", Army.FightTime);
		Army.FightMin = ini.Get_Int(AI, "AIArmyFightMin", Army.FightMin);
		Army.ScoreDefence = ini.Get_Int(AI, "AIArmyScoreDefence", Army.ScoreDefence);
		Army.ScoreFactory = ini.Get_Int(AI, "AIArmyScoreFactory", Army.ScoreFactory);
		Army.ScoreEconomy = ini.Get_Int(AI, "AIArmyScoreEconomy", Army.ScoreEconomy);
		Army.ScoreYard = ini.Get_Int(AI, "AIArmyScoreYard", Army.ScoreYard);
		Army.ScoreYardSteamroller = ini.Get_Int(AI, "AIArmyScoreYardSteamroller", Army.ScoreYardSteamroller);
		Army.ScoreOther = ini.Get_Int(AI, "AIArmyScoreOther", Army.ScoreOther);
		Army.RaidSize = ini.Get_Int(AI, "AIArmyRaidSize", Army.RaidSize);
		Army.RaidTime = ini.Get_Int(AI, "AIArmyRaidTime", Army.RaidTime);
		Army.NewsFactory = ini.Get_Int(AI, "AIArmyNewsFactory", Army.NewsFactory);
		Army.NewsAgeCap = ini.Get_Int(AI, "AIArmyNewsAgeCap", Army.NewsAgeCap);
		Army.NewsWait = ini.Get_Int(AI, "AIArmyNewsWait", Army.NewsWait);
		Army.RusherJoinWait = ini.Get_Int(AI, "AIArmyRusherJoinWait", Army.RusherJoinWait);
		Army.UrbanistWaitPercent = ini.Get_Int(AI, "AIArmyUrbanistWaitPercent", Army.UrbanistWaitPercent);
		Army.Sensor = ini.Get_Int(AI, "AIArmySensor", Army.Sensor);
		Army.SensorSpare = ini.Get_Int(AI, "AIArmySensorSpare", Army.SensorSpare);
		Army.SensorSafe = ini.Get_Int(AI, "AIArmySensorSafe", Army.SensorSafe);

		// know-2430: stage 5, knowing only what it found (AIKnow::Values in aiknow.h); no INI file sets these.
		Know.Know = ini.Get_Bool(AI, "AINewKnow", Know.Know);
		Know.Owned = ini.Get_Bool(AI, "AIKnowOwned", Know.Owned);
		Know.PowerMoney = ini.Get_Bool(AI, "AIKnowPowerMoney", Know.PowerMoney);
		Know.Shot = ini.Get_Bool(AI, "AIKnowShot", Know.Shot);
		Know.LastSeen = ini.Get_Bool(AI, "AIKnowLastSeen", Know.LastSeen);
		Know.Danger = ini.Get_Bool(AI, "AIKnowDanger", Know.Danger);
		Know.Limpet = ini.Get_Bool(AI, "AIKnowLimpet", Know.Limpet);
		Know.SeenNow = ini.Get_Int(AI, "AIKnowSeenNow", Know.SeenNow);
		Know.PlaceFrames = ini.Get_Int(AI, "AIKnowPlaceFrames", Know.PlaceFrames);
		Know.ArriveCells = ini.Get_Int(AI, "AIKnowArriveCells", Know.ArriveCells);
		Know.ShotFrames = ini.Get_Int(AI, "AIKnowShotFrames", Know.ShotFrames);
		Know.ShotCells = ini.Get_Int(AI, "AIKnowShotCells", Know.ShotCells);
		Know.DangerCells = ini.Get_Int(AI, "AIKnowDangerCells", Know.DangerCells);
		Know.DangerFrames = ini.Get_Int(AI, "AIKnowDangerFrames", Know.DangerFrames);
		Know.DarkFrames = ini.Get_Int(AI, "AIKnowDarkFrames", Know.DarkFrames);
		Know.PlantFrames = ini.Get_Int(AI, "AIKnowPlantFrames", Know.PlantFrames);
		Know.SeenDying = ini.Get_Int(AI, "AIKnowSeenDying", Know.SeenDying);
		Know.MoneyPerBail = ini.Get_Int(AI, "AIKnowMoneyPerBail", Know.MoneyPerBail);
		Know.Sight.Max = ini.Get_Int(AI, "AISightMax", Know.Sight.Max);
		Know.Sight.MergeCells = ini.Get_Int(AI, "AISightMergeCells", Know.Sight.MergeCells);
		Know.Sight.MergeFrames = ini.Get_Int(AI, "AISightMergeFrames", Know.Sight.MergeFrames);
		// learn-2431: stage 6, learning within a match (AILearn::Values in ailearn.h); no INI file sets these.
		AIOverhaul.Learn = ini.Get_Bool(AI, "AINewLearn", AIOverhaul.Learn);
		Learn.Full = ini.Get_Int(AI, "AILearnFull", Learn.Full);
		Learn.Gain = ini.Get_Int(AI, "AILearnGain", Learn.Gain);
		Learn.FactorMin = ini.Get_Int(AI, "AILearnFactorMin", Learn.FactorMin);
		Learn.FactorMax = ini.Get_Int(AI, "AILearnFactorMax", Learn.FactorMax);
		Learn.FadeEvents = ini.Get_Int(AI, "AILearnFadeEvents", Learn.FadeEvents);
		Learn.Level[0] = ini.Get_Int(AI, "AILearnEasy", Learn.Level[0]);
		Learn.Level[1] = ini.Get_Int(AI, "AILearnMedium", Learn.Level[1]);
		Learn.Level[2] = ini.Get_Int(AI, "AILearnHard", Learn.Level[2]);
		Learn.SideMin = ini.Get_Int(AI, "AILearnSideMin", Learn.SideMin);
		Learn.SideShare = ini.Get_Int(AI, "AILearnSideShare", Learn.SideShare);
		Learn.SideCells = ini.Get_Int(AI, "AILearnSideCells", Learn.SideCells);
		Learn.SidePeriod = ini.Get_Int(AI, "AILearnSidePeriod", Learn.SidePeriod);
		Learn.Towers = ini.Get_Int(AI, "AILearnTowers", Learn.Towers);
		Learn.CrossFails = ini.Get_Int(AI, "AILearnCrossFails", Learn.CrossFails);
		Learn.CrossNear = ini.Get_Int(AI, "AILearnCrossNear", Learn.CrossNear);
		Learn.CrossDetour = ini.Get_Int(AI, "AILearnCrossDetour", Learn.CrossDetour);
		Learn.CrossTarget = ini.Get_Int(AI, "AILearnCrossTarget", Learn.CrossTarget);
		Learn.CrossWait = ini.Get_Int(AI, "AILearnCrossWait", Learn.CrossWait);
		Learn.WeakRange = ini.Get_Int(AI, "AILearnWeakRange", Learn.WeakRange);
		Learn.WeakRadius = ini.Get_Int(AI, "AILearnWeakRadius", Learn.WeakRadius);
		Learn.WeakShare = ini.Get_Int(AI, "AILearnWeakShare", Learn.WeakShare);
		Learn.WhenAttacks = ini.Get_Int(AI, "AILearnWhenAttacks", Learn.WhenAttacks);
		Learn.WhenWindow = ini.Get_Int(AI, "AILearnWhenWindow", Learn.WhenWindow);
		Learn.Sensor = ini.Get_Int(AI, "AILearnSensor", Learn.Sensor);
		Learn.SensorReach = ini.Get_Int(AI, "AILearnSensorReach", Learn.SensorReach);
		Learn.SensorRetry = ini.Get_Int(AI, "AILearnSensorRetry", Learn.SensorRetry);
		// styles-2432 begin: stage 7, the style and level tables (AIStyles::Values in aistyles.h); no INI file sets these.
		// Style lists run Balanced, Rusher, Turtle, Guerrilla, Steamroller, Urbanist; level lists Easy, Medium, Hard.
		{
			AIStyles::Values & styles = Styles;
			int const S = AIStyles::STYLES;
			int const L = AIStyles::LEVELS;
			styles.Enabled = ini.Get_Bool(AI, "AINewStyles", styles.Enabled);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleTeamDelay").c_str(), styles.TeamDelay, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleTeamCap").c_str(), styles.TeamCap, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleDefenceTeams").c_str(), styles.DefenceTeams, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleDefenceBuild").c_str(), styles.DefenceBuild, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleRefineries").c_str(), styles.Refineries, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleHateDelay").c_str(), styles.HateDelay, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleCostBias").c_str(), styles.CostBias, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleRaidsEconomy").c_str(), styles.RaidsEconomy, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleGrid").c_str(), styles.Grid, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStylePaves").c_str(), styles.Paves, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleWalls").c_str(), styles.Walls, S);
			styles.TypicalCost = ini.Get_Int(AI, "AIStyleTypicalCost", styles.TypicalCost);
			styles.CostLow = ini.Get_Int(AI, "AIStyleCostLow", styles.CostLow);
			styles.CostHigh = ini.Get_Int(AI, "AIStyleCostHigh", styles.CostHigh);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleWaveWait").c_str(), styles.WaveWait, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleRaidShare").c_str(), styles.RaidShare, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleDefenceShare").c_str(), styles.DefenceShare, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleRecheck").c_str(), styles.Recheck, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AIStyleHomeSensor").c_str(), styles.HomeSensor, S);
			AIStyles::Parse_List(ini.Get_String(AI, "AILevelWaveCap").c_str(), styles.LevelWaveCap, L);
			AIStyles::Parse_List(ini.Get_String(AI, "AILevelRaids").c_str(), styles.LevelRaids, L);
			AIStyles::Parse_List(ini.Get_String(AI, "AILevelSignature").c_str(), styles.LevelSignature, L);
			AIStyles::Parse_List(ini.Get_String(AI, "AILevelRecheck").c_str(), styles.LevelRecheck, L);
			AIStyles::Parse_List(ini.Get_String(AI, "AILevelFirstCall").c_str(), styles.LevelFirstCall, L);
			AIStyles::Parse_List(ini.Get_String(AI, "AILevelCallDelay").c_str(), styles.LevelCallDelay, L);
			AIStyles::Parse_List(ini.Get_String(AI, "AILevelRaidWithWave").c_str(), styles.LevelRaidWithWave, L);
		}
		// styles-2432 end
		// ai-567: the tuning step of wave 2430; no INI file sets these.
		Army.DeadlineGather = ini.Get_Int(AI, "AIArmyDeadlineGather", Army.DeadlineGather);
		// ai-567 end
		// --- profile-2440 ---
		{
			AIProfile::Values & prof = Profile;
			prof.Enabled = ini.Get_Bool(AI, "AINewProfile", prof.Enabled);
			prof.CommanderNames = ini.Get_Bool(AI, "AICommanderNames", prof.CommanderNames);
			prof.ShowExpects = ini.Get_Bool(AI, "AIProfileShowExpects", prof.ShowExpects);
			prof.MinFrames = ini.Get_Int(AI, "AIProfileMinFrames", prof.MinFrames);
			prof.EarlyRaidFrames = ini.Get_Int(AI, "AIProfileEarlyRaidFrames", prof.EarlyRaidFrames);
			prof.BaseAttackCells = ini.Get_Int(AI, "AIProfileBaseAttackCells", prof.BaseAttackCells);
			prof.AttackGapFrames = ini.Get_Int(AI, "AIProfileAttackGapFrames", prof.AttackGapFrames);
			prof.LargeAttackUnits = ini.Get_Int(AI, "AIProfileLargeAttackUnits", prof.LargeAttackUnits);
			prof.LargeAttackWorth = ini.Get_Int(AI, "AIProfileLargeAttackWorth", prof.LargeAttackWorth);
			int inf[3] = { prof.Influence1, prof.Influence2, prof.Influence3 };
			AIProfile::Parse_Ints(ini.Get_String(AI, "AIProfileInfluence").c_str(), inf, 3);
			prof.Influence1 = inf[0];
			prof.Influence2 = inf[1];
			prof.Influence3 = inf[2];
			AIProfile::Parse_Ints(ini.Get_String(AI, "AIProfileLevelScale").c_str(), prof.LevelScale, 3);
			prof.EarlyRushMin = ini.Get_Int(AI, "AIProfileEarlyRushMin", prof.EarlyRushMin);
			prof.BiasPct = ini.Get_Int(AI, "AIProfileBiasPct", prof.BiasPct);
			prof.SpecialPct = ini.Get_Int(AI, "AIProfileSpecialPct", prof.SpecialPct);
			prof.ApproachPct = ini.Get_Int(AI, "AIProfileApproachPct", prof.ApproachPct);
			prof.WatchCells = ini.Get_Int(AI, "AIProfileWatchCells", prof.WatchCells);
			prof.FadeSightings = ini.Get_Int(AI, "AIProfileFadeSightings", prof.FadeSightings);
			if (ini.Is_Present(AI, "AICommandersGDI")) {
				prof.CommandersGDI = ini.Get_String(AI, "AICommandersGDI");
			}
			if (ini.Is_Present(AI, "AICommandersNod")) {
				prof.CommandersNod = ini.Get_String(AI, "AICommandersNod");
			}
		}
		// --- end profile-2440 ---
		// --- tactics-2441 ---
		Tactics.Powers = ini.Get_Bool(AI, "AINewPowers", Tactics.Powers);
		Tactics.EMPMinWorth = ini.Get_Int(AI, "AIEMPMinWorth", Tactics.EMPMinWorth);
		Tactics.FirestormTriggerCells = ini.Get_Int(AI, "AIFirestormTriggerCells", Tactics.FirestormTriggerCells);
		Tactics.FirestormMinChargePct = ini.Get_Int(AI, "AIFirestormMinChargePct", Tactics.FirestormMinChargePct);
		Tactics.FirestormMinOnFrames = ini.Get_Int(AI, "AIFirestormMinOnFrames", Tactics.FirestormMinOnFrames);
		Tactics.FirestormQuietFrames = ini.Get_Int(AI, "AIFirestormQuietFrames", Tactics.FirestormQuietFrames);
		Tactics.ScanStaleFrames = ini.Get_Int(AI, "AIScanStaleFrames", Tactics.ScanStaleFrames);
		Tactics.SuperWaveHold = ini.Get_Int(AI, "AISuperWaveHold", Tactics.SuperWaveHold);
		AIStyles::Parse_List(ini.Get_String(AI, "AILevelSuperWave").c_str(), Tactics.LevelSuperWave, AITactics::LEVELS);
		Tactics.Retreat = ini.Get_Bool(AI, "AINewRetreat", Tactics.Retreat);
		Tactics.RetreatHealthPct = ini.Get_Int(AI, "AIRetreatHealthPct", Tactics.RetreatHealthPct);
		Tactics.RetreatFastSpeed = ini.Get_Int(AI, "AIRetreatFastSpeed", Tactics.RetreatFastSpeed);
		Tactics.RetreatCooldown = ini.Get_Int(AI, "AIRetreatCooldown", Tactics.RetreatCooldown);
		Tactics.FallbackRange = ini.Get_Int(AI, "AIFallbackRange", Tactics.FallbackRange);
		Tactics.FallbackHealthPct = ini.Get_Int(AI, "AIFallbackHealthPct", Tactics.FallbackHealthPct);
		Tactics.FactionTools = ini.Get_Bool(AI, "AINewFactionTools", Tactics.FactionTools);
		Tactics.SubDropMaxGuard = ini.Get_Int(AI, "AISubDropMaxGuard", Tactics.SubDropMaxGuard);
		Tactics.SubDropCooldown = ini.Get_Int(AI, "AISubDropCooldown", Tactics.SubDropCooldown);
		Tactics.AirStrikeMin = ini.Get_Int(AI, "AIAirStrikeMin", Tactics.AirStrikeMin);
		Tactics.AirGroupWait = ini.Get_Int(AI, "AIAirGroupWait", Tactics.AirGroupWait);
		Tactics.AirThreatRadius = ini.Get_Int(AI, "AIAirThreatRadius", Tactics.AirThreatRadius);
		Tactics.AirMaxThreatPct = ini.Get_Int(AI, "AIAirMaxThreatPct", Tactics.AirMaxThreatPct);
		Tactics.SearchFields = ini.Get_Bool(AI, "AISearchFields", Tactics.SearchFields);
		Tactics.SearchFieldRadius = ini.Get_Int(AI, "AISearchFieldRadius", Tactics.SearchFieldRadius);
		Tactics.SearchAgeFramesPerCell = ini.Get_Int(AI, "AISearchAgeFramesPerCell", Tactics.SearchAgeFramesPerCell);
		// --- tactics-2441 ---
		// --- base-2442 ---
		{
			AIBase::Values & base = Base;
			int const L = AIBase::LEVELS;
			base.Enabled = ini.Get_Bool(AI, "AINewBase", base.Enabled);
			base.LowPowerInterrupt = ini.Get_Bool(AI, "AILowPowerInterrupt", base.LowPowerInterrupt);
			base.LowPowerKeepPct = ini.Get_Int(AI, "AILowPowerKeepPct", base.LowPowerKeepPct);
			base.EngineerSell = ini.Get_Bool(AI, "AIEngineerSell", base.EngineerSell);
			base.EngineerSellCells = ini.Get_Int(AI, "AIEngineerSellCells", base.EngineerSellCells);
			AIStyles::Parse_List(ini.Get_String(AI, "AIEngineerSellDelay").c_str(), base.EngineerSellDelay, L);
			AIStyles::Parse_List(ini.Get_String(AI, "AIEngineerSellLevels").c_str(), base.EngineerSellLevels, L);
			base.YardRebuild = ini.Get_Bool(AI, "AIYardRebuild", base.YardRebuild);
			base.YardRebuildMax = ini.Get_Int(AI, "AIYardRebuildMax", base.YardRebuildMax);
			base.HarvestersByDistance = ini.Get_Bool(AI, "AIHarvestersByDistance", base.HarvestersByDistance);
			base.HarvCloseCells = ini.Get_Int(AI, "AIHarvCloseCells", base.HarvCloseCells);
			base.HarvMedCells = ini.Get_Int(AI, "AIHarvMedCells", base.HarvMedCells);
			base.HarvestersPerRefMax = ini.Get_Int(AI, "AIHarvestersPerRefMax", base.HarvestersPerRefMax);
			base.HarvestersEasyMax = ini.Get_Int(AI, "AIHarvestersEasyMax", base.HarvestersEasyMax);
			base.HarvestersTotalMax = ini.Get_Int(AI, "AIHarvestersTotalMax", base.HarvestersTotalMax);
			base.BaseLayoutCare = ini.Get_Bool(AI, "AIBaseLayoutCare", base.BaseLayoutCare);
			base.ExitLaneCells = ini.Get_Int(AI, "AIBaseExitLaneCells", base.ExitLaneCells);
			base.PaveAgainstSub = ini.Get_Bool(AI, "AIPaveAgainstSub", base.PaveAgainstSub);
			base.PaveMinCredits = ini.Get_Int(AI, "AIPaveMinCredits", base.PaveMinCredits);
			base.PavePeriod = ini.Get_Int(AI, "AIPavePeriod", base.PavePeriod);
			base.PaveBatch = ini.Get_Int(AI, "AIPaveBatch", base.PaveBatch);
			base.PaveRadius = ini.Get_Int(AI, "AIPaveRadius", base.PaveRadius);
			base.BaseCreep = ini.Get_Bool(AI, "AIBaseCreep", base.BaseCreep);
			base.CreepLocalCells = ini.Get_Int(AI, "AICreepLocalCells", base.CreepLocalCells);
			base.CreepThinCells = ini.Get_Int(AI, "AICreepThinCells", base.CreepThinCells);
			base.CreepMinCells = ini.Get_Int(AI, "AICreepMinCells", base.CreepMinCells);
			base.CreepMaxCells = ini.Get_Int(AI, "AICreepMaxCells", base.CreepMaxCells);
			base.CreepFieldMinCells = ini.Get_Int(AI, "AICreepFieldMinCells", base.CreepFieldMinCells);
			base.SecondBase = ini.Get_Bool(AI, "AISecondBase", base.SecondBase);
			base.SecondBaseCredits = ini.Get_Int(AI, "AISecondBaseCredits", base.SecondBaseCredits);
			base.SecondBaseMinFrame = ini.Get_Int(AI, "AISecondBaseMinFrame", base.SecondBaseMinFrame);
			base.SecondBaseMax = ini.Get_Int(AI, "AISecondBaseMax", base.SecondBaseMax);
			AIStyles::Parse_List(ini.Get_String(AI, "AISecondBaseLevels").c_str(), base.SecondBaseLevels, L);
			base.SecondBaseFieldMinCells = ini.Get_Int(AI, "AISecondBaseFieldMinCells", base.SecondBaseFieldMinCells);
			base.SecondBaseEscortsMin = ini.Get_Int(AI, "AISecondBaseEscortsMin", base.SecondBaseEscortsMin);
			base.SecondBaseEscortsMax = ini.Get_Int(AI, "AISecondBaseEscortsMax", base.SecondBaseEscortsMax);
		}
		// --- base-2442 end ---
		// --- chatter-15b ---
		Chatter.Enabled = ini.Get_Bool(AI, "AIChatterEnabled", Chatter.Enabled);
		Chatter.CooldownFrames = ini.Get_Int(AI, "AIChatterCooldownFrames", Chatter.CooldownFrames);
		Chatter.GlobalGap = ini.Get_Int(AI, "AIChatterGlobalGap", Chatter.GlobalGap);
		Chatter.MaxPerHouse = ini.Get_Int(AI, "AIChatterMaxPerHouse", Chatter.MaxPerHouse);
		// --- chatter-15b end ---
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * RulesClass::Powerups -- Process the powerup values from the database.                       *
 *                                                                                             *
 *    This will examine the database and initialize the powerup override values accordingly.   *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database the the powerup values are to be            *
 *                   initialized from.                                                         *
 *                                                                                             *
 * OUTPUT:  bool; Was the powerup section found and processed?                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Powerups(CCINIClass const & ini)
{
	static char const * const POWERUPS = "Powerups";
	if (ini.Is_Present(POWERUPS)) {
		for (int crate = CRATE_FIRST; crate < CRATE_COUNT; crate++) {
			char buffer[128];
			if (ini.Get_String(POWERUPS, CrateNames[crate], "0,NONE", buffer, sizeof(buffer))) {

				/*
				**	Share odds.
				*/
				char * token = strtok(buffer, ",");
				if (token) {
					strtrim(token);
					CrateShares[crate] = atoi(token);
				}

				/*
				**	Animation to use.
				*/
				token = strtok(NULL, ",");
				if (token) {
					strtrim(token);
					CrateAnims[crate] = Anim_From_Name(token);
				}

				/*
				**	Optional data number.
				*/
				token = strtok(NULL, ",");
				if (token != NULL) {
					if (strchr(token, '%') != NULL) {
						CrateData[crate] = atof(token) / 100;
					} else {
						strtrim(token);
						CrateData[crate] = atof(token);
					}
				}
			}
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * RulesClass::Land_Types -- Inits the land type values.                                       *
 *                                                                                             *
 *    This will set the land movement attributes from the database specified.                  *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the database that has the land value overrides.              *
 *                                                                                             *
 * OUTPUT:  bool; Was the land type sections found and processed?                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Land_Types(CCINIClass const & ini)
{
	/*
	**	Fetch the movement characteristic data for terrain types.
	*/
	for (int land = LAND_FIRST; land < LAND_COUNT; land++) {
		static char const * _lands[LAND_COUNT] = {
			"Clear",
			"Road",
			"Water",
			"Rock",
			"Wall",
			"Tiberium",
			"Beach",
			"Rough",
			"Ice",
			"Railroad",
			"Tunnel",
			"Weeds",
		};

		static char const * _speeds[SPEED_COUNT] = {
			"Foot",
			"Track",
			"Wheel",
			"Hover",
			"Winged",
			"Float",
			"Amphibious",
			"Creep",
		};

		GroundType * gptr = &Ground[land];

		if (ini.Is_Present(_lands[land])) {
			for (int speed = 0; speed < SPEED_COUNT; speed++) {
				gptr->Cost[speed] = std::min(ini.Get_Float(_lands[land], _speeds[speed], gptr->Cost[speed]), 1.0);
			}
			gptr->Build = ini.Get_Bool(_lands[land], "Buildable", gptr->Build);
		}
	}
	return(true);
}


/***********************************************************************************************
 * RulesClass::IQ -- Fetches the IQ control values from the INI database.                      *
 *                                                                                             *
 *    This will scan the database specified and retrieve the IQ control values from it. These  *
 *    IQ control values are what gives the IQ rating meaning. It fundimentally controls how    *
 *    the computer behaves.                                                                    *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database to read the IQ controls from.               *
 *                                                                                             *
 * OUTPUT:  bool; Was the IQ section found and processed?                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/11/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::IQ(CCINIClass const & ini)
{
	static char const * const IQCONTROL = "IQ";
	if (ini.Is_Present(IQCONTROL)) {
		MaxIQ = ini.Get_Int(IQCONTROL, "MaxIQLevels", MaxIQ);
		IQSuperWeapons = ini.Get_Int(IQCONTROL, "SuperWeapons", IQSuperWeapons);
		IQProduction = ini.Get_Int(IQCONTROL, "Production", IQProduction);
		IQGuardArea = ini.Get_Int(IQCONTROL, "GuardArea", IQGuardArea);
		IQRepairSell = ini.Get_Int(IQCONTROL, "RepairSell", IQRepairSell);
		IQCrush = ini.Get_Int(IQCONTROL, "AutoCrush", IQCrush);
		IQScatter = ini.Get_Int(IQCONTROL, "Scatter", IQScatter);
		IQContentScan = ini.Get_Int(IQCONTROL, "ContentScan", IQContentScan);
		IQAircraft = ini.Get_Int(IQCONTROL, "Aircraft", IQAircraft);
		IQHarvester = ini.Get_Int(IQCONTROL, "Harvester", IQHarvester);
		IQSellBack = ini.Get_Int(IQCONTROL, "SellBack", IQSellBack);
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the flight controls used by jumpjet units.
/// These are the values the jumpjet locomotor consults for its turn rate, speed, cruising
/// height and the lazy wobble it performs while hovering.
/// </summary>
/// <returns>bool; Was a jumpjet control section found in the control file?</returns>
bool RulesClass::Jumpjet_Controls(CCINIClass const & ini)
{
	static char const * const SECTION = "JumpjetControls";
	if (ini.Is_Present(SECTION)) {
		JumpjetTurnRate = ini.Get_Int(SECTION, "TurnRate", JumpjetTurnRate);
		JumpjetSpeed = ini.Get_Int(SECTION, "Speed", JumpjetSpeed);
		JumpjetClimb = ini.Get_Float(SECTION, "Climb", JumpjetClimb);
		JumpjetCruiseHeight = ini.Get_Int(SECTION, "CruiseHeight", JumpjetCruiseHeight);
		JumpjetAcceleration = ini.Get_Float(SECTION, "Acceleration", JumpjetAcceleration);
		JumpjetWobblesPerSecond = ini.Get_Float(SECTION, "WobblesPerSecond", JumpjetWobblesPerSecond);
		JumpjetWobbleDeviation = ini.Get_Int(SECTION, "WobbleDeviation", JumpjetWobbleDeviation);
		JumpjetCloakDetectionRadius = ini.Get_Int(SECTION, "CloakDetectionRadius", JumpjetCloakDetectionRadius);
		PreserveGlideOnFire = ini.Get_Bool(SECTION, "PreserveGlideOnFire", PreserveGlideOnFire);
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * RulesClass::Difficulty -- Fetch the various difficulty group settings.                      *
 *                                                                                             *
 *    This routine is used to fetch the various group settings for the difficulty levels.      *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database that has the difficulty setting values.     *
 *                                                                                             *
 * OUTPUT:  bool; Was the difficulty section found and processed.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/10/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Difficulty(CCINIClass const & ini)
{
	Difficulty_Get(ini, Diff[DIFF_EASY], "Easy");
	Difficulty_Get(ini, Diff[DIFF_NORMAL], "Normal");
	Difficulty_Get(ini, Diff[DIFF_HARD], "Difficult");
	if (!HasPlayerNormalSection) {
		PlayerNormal = Diff[DIFF_NORMAL];
	}
	if (ini.Is_Present("PlayerNormal")) {
		HasPlayerNormalSection = true;
		Difficulty_Get(ini, PlayerNormal, "PlayerNormal", true);
	}
	return(true);
}


/***********************************************************************************************
 * Difficulty_Get -- Fetch the difficulty bias values.                                         *
 *                                                                                             *
 *    This will fetch the difficulty bias values for the section specified.                    *
 *                                                                                             *
 * INPUT:   ini   -- Reference the INI database to fetch the values from.                      *
 *                                                                                             *
 *          diff  -- Reference to the difficulty class object to fill in with the values.      *
 *                                                                                             *
 *          section  -- The section identifier to lift the values from.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/11/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Difficulty_Get(CCINIClass const & ini, DifficultyClass & diff, char const * section, bool keep_defaults)
{
	if (ini.Is_Present(section)) {
		diff.FirepowerBias = ini.Get_Float(section, "FirePower", keep_defaults ? diff.FirepowerBias : 1.0);
		diff.GroundspeedBias = ini.Get_Float(section, "Groundspeed", keep_defaults ? diff.GroundspeedBias : 1.0);
		diff.AirspeedBias = ini.Get_Float(section, "Airspeed", keep_defaults ? diff.AirspeedBias : 1.0);
		diff.ArmorBias = ini.Get_Float(section, "Armor", keep_defaults ? diff.ArmorBias : 1.0);
		diff.ROFBias = ini.Get_Float(section, "ROF", keep_defaults ? diff.ROFBias : 1.0);
		diff.CostBias = ini.Get_Float(section, "Cost", keep_defaults ? diff.CostBias : 1.0);
		diff.RepairDelay = ini.Get_Float(section, "RepairDelay", keep_defaults ? diff.RepairDelay : 0.02);
		diff.BuildDelay = ini.Get_Float(section, "BuildDelay", keep_defaults ? diff.BuildDelay : 0.03);
		diff.IsBuildSlowdown = ini.Get_Bool(section, "BuildSlowdown", keep_defaults ? diff.IsBuildSlowdown : false);
		diff.BuildSpeedBias = ini.Get_Float(section, "BuildTime", keep_defaults ? diff.BuildSpeedBias : 1.0);
		diff.IsWallDestroyer = ini.Get_Bool(section, "DestroyWalls", keep_defaults ? diff.IsWallDestroyer : true);
		diff.IsContentScan = ini.Get_Bool(section, "ContentScan", keep_defaults ? diff.IsContentScan : false);
	}
}


/// <summary>
/// Registers any movies declared in the control file.
/// Movies named in the control file that the game does not already recognize are added to
/// the global movie list, so that a mission can call for a movie the executable was never
/// built to know about.
/// </summary>
/// <returns>bool; Was a movie section found in the control file?</returns>
bool RulesClass::Do_Movies(CCINIClass const & ini)
{
	static char const * const MOVIES = "Movies";
	char buffer[32];
	if (ini.Is_Present(MOVIES)) {
		int count = ini.Entry_Count(MOVIES);
		for (int i = 0; i < count; i++) {
			if (ini.Get_String(MOVIES, ini.Get_Entry(MOVIES, i), "<none>", buffer, sizeof(buffer))) {
				if (VQ_From_Name(buffer) == -1) {
					::Movies.Add(strdup(buffer));
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Writes the rule data out to a save game stream.
/// </summary>
void RulesClass::Save(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_SAVE);
	Serialize(savestream);
}


/// <summary>
/// Reads the names of the base units. A file without the key leaves them as they are.
/// </summary>
/// <returns>bool; Did the file name a base unit?</returns>
bool RulesClass::Read_Base_Unit_Names(CCINIClass const & ini)
{
	char basebuf[BASE_UNIT_NAMES_MAX * BASE_UNIT_NAME_LEN];
	int count = 0;
	if (ini.Get_String("General", "BaseUnit", "", basebuf, sizeof(basebuf)) != 0) {
		char * context = NULL;
		for (char * token = strtok_s(basebuf, ", \t", &context); token != NULL && count < BASE_UNIT_NAMES_MAX; token = strtok_s(NULL, ", \t", &context)) {
			if (token[0] == '\0') continue;
			strncpy(BaseUnitNames[count], token, BASE_UNIT_NAME_LEN - 1);
			BaseUnitNames[count][BASE_UNIT_NAME_LEN - 1] = '\0';
			count++;
		}
		if (count > 0) BaseUnitNameCount = count;
	}
	return(count > 0);
}


/// <summary>
/// Fetches the base unit (the unit that deploys into the construction yard) for a house type:
/// the first BaseUnit= entry whose Owner= takes that house, else the first entry. With the
/// stock "BaseUnit=MCV,NMCV" GDI gets MCV and Nod gets NMCV.
/// </summary>
/// <param name="house">House type index (HouseClass::Class->HeapID or an object's ActLike).</param>
UnitTypeClass const * RulesClass::Base_Unit_For(int house) const
{
	if (house >= 0 && house < 32) {
		for (int i = 0; i < BaseUnitNameCount; i++) {
			UnitType id = UnitTypeClass::From_Name(BaseUnitNames[i]);
			if (id == UNIT_NONE) continue;
			UnitTypeClass const * type = UnitTypes[id];
			if (type != NULL && (type->Ownable & (1L << house)) != 0) {
				return(type);
			}
		}
	}
	return(BaseUnit);
}


/// <summary>
/// Is this one of the BaseUnit= types (MCV or a side's equivalent, e.g. NMCV)?
/// </summary>
bool RulesClass::Is_Base_Unit(TechnoTypeClass const * type) const
{
	if (type == NULL || type->RTTI != RTTI_UNITTYPE) return(false);
	if (type == BaseUnit) return(true);
	for (int i = 0; i < BaseUnitNameCount; i++) {
		if (stricmp(type->Name(), BaseUnitNames[i]) == 0) return(true);
	}
	return(false);
}


/// <summary>
/// Maps a base unit type to the given house type's own base unit (so that an AI task force
/// written with "MCV" makes a Nod house build and recruit NMCV); any other type is returned
/// unchanged.
/// </summary>
TechnoTypeClass const * RulesClass::Base_Unit_Substitute(TechnoTypeClass const * type, int house) const
{
	if (Is_Base_Unit(type)) {
		UnitTypeClass const * own = Base_Unit_For(house);
		if (own != NULL) return(own);
	}
	return(type);
}


/// <summary>
/// Can an object of type "have" fill a task force slot asking for "wanted"? Exact match, or
/// both are base units (MCV / NMCV are interchangeable team members).
/// </summary>
bool RulesClass::Is_Same_Team_Member(TechnoTypeClass const * wanted, TechnoTypeClass const * have) const
{
	if (wanted == have) return(true);
	return(Is_Base_Unit(wanted) && Is_Base_Unit(have));
}


/// <summary>
/// Reads the rule data back from a save game stream.
/// </summary>
/// <remarks>Be sure the object heaps have been loaded before calling this routine, since
/// the pointer swizzle needs them.</remarks>
/// <returns>bool; Was the rules block restored?</returns>
bool RulesClass::Load(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_LOAD);
	savestream.Set_Context("RulesClass");
	Serialize(savestream);
	return(!savestream.Was_Error());
}


/// <summary>
/// Lists the members the rules hold.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void RulesClass::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(AmmoCrateDamage);
	stream.Serialize(LargeVisceroid);
	stream.Serialize(SmallVisceroid);
	stream.Serialize(UnloadingHarvester);
	stream.Serialize(AttackingAircraftSightRange);
	stream.Serialize(TunnelSpeed);
	stream.Serialize(TiberiumHeal);
	stream.Serialize(HSBuilding);
	stream.Serialize(IsFreeMCV);
	stream.Serialize(IsBerzerkAllowed);
	stream.Serialize(PoseDir);
	stream.Serialize(DropPodPuff);
	stream.Serialize(WaypointAnimationSpeed);
	stream.Serialize(BarrelExplode);
	stream.Serialize(BarrelDebris);
	stream.Serialize(BarrelParticle);
	stream.Serialize(RadarEventColorSpeed);
	stream.Serialize(RadarEventMinRadius);
	stream.Serialize(RadarEventSpeed);
	stream.Serialize(RadarEventRotationSpeed);
	stream.Serialize(FlashFrameTime);
	stream.Serialize(RadarCombatFlashTime);
	stream.Serialize(MaxWaypointPathLength);
	stream.Serialize(Wake);
	stream.Serialize(FlamingInfantry);
	stream.Serialize(AITriggerSuccessWeightDelta);
	stream.Serialize(AITriggerFailureWeightDelta);
	stream.Serialize(AITriggerTrackRecordCoefficient);
	stream.Serialize(VeinholeMonsterStrength);
	stream.Serialize(MaxVeinholeGrowth);
	stream.Serialize(VeinholeGrowthRate);
	stream.Serialize(VeinholeShrinkRate);
	stream.Serialize(VeinAttack);
	stream.Serialize(VeinDamage);
	stream.Serialize(MaximumQueuedObjects);
	stream.Serialize(AircraftFogReveal);
	stream.Serialize(WoodCrateImg);
	stream.Serialize(CrateImg);
	stream.Serialize(DropPod);
	stream.Serialize(DeadBodies);
	stream.Serialize(MetallicDebris);
	stream.Serialize(BridgeExplosions);
	stream.Serialize(DigSound);
	stream.Serialize(Dig);
	stream.Serialize(IonBlast);
	stream.Serialize(IonBeam);
	stream.Serialize(InfantryExplode);
	stream.Serialize(AtmosphereEntry);
	stream.Serialize(PrerequisitePower);
	stream.Serialize(PrerequisiteFactory);
	stream.Serialize(PrerequisiteBarracks);
	stream.Serialize(PrerequisiteRadar);
	stream.Serialize(PrerequisiteTech);
	stream.Serialize(GateUpSound);
	stream.Serialize(GateDownSound);
	stream.Serialize(JumpjetTurnRate);
	stream.Serialize(JumpjetSpeed);
	stream.Serialize(JumpjetClimb);
	stream.Serialize(JumpjetCruiseHeight);
	stream.Serialize(JumpjetAcceleration);
	stream.Serialize(JumpjetWobblesPerSecond);
	stream.Serialize(JumpjetWobbleDeviation);
	stream.Serialize(RadarEventSuppressionDistances);
	stream.Serialize(RadarEventVisibilityDurations);
	stream.Serialize(RadarEventDurations);
	stream.Serialize(IonCannonDamage);
	stream.Serialize(RailgunDamageRadius);
	stream.Serialize(ZoomInFactor);
	stream.Serialize(ConditionRedSparkingProbability);
	stream.Serialize(ConditionYellowSparkingProbability);
	stream.Serialize(TiberiumExplosionDamage);
	stream.Serialize(TiberiumStrength);
	stream.Serialize(MinLowPowerProductionSpeed);
	stream.Serialize(MultipleFactory);
	stream.Serialize(CraterLevel);
	stream.Serialize(TreeFlammability);
	stream.Serialize(MissileSpeedVar);
	stream.Serialize(MissileROTVar);
	stream.Serialize(DropPodWeapon);
	stream.Serialize(DropPodHeight);
	stream.Serialize(DropPodSpeed);
	stream.Serialize(DropPodAngle);
	stream.Serialize(ScrollMultiplier);
	stream.Serialize(CrewEscape);
	stream.Serialize(ShakeScreen);
	stream.Serialize(HoverHeight);
	stream.Serialize(HoverBob);
	stream.Serialize(HoverBoost);
	stream.Serialize(HoverAcceleration);
	stream.Serialize(HoverBrake);
	stream.Serialize(HoverDampen);
	stream.Serialize(PlacementDelay);
	stream.Serialize(ExplosiveVoxelDebris);
	stream.Serialize(TireVoxelDebris);
	stream.Serialize(ScrapVoxelDebris);
	stream.Serialize(BridgeVoxelMax);
	stream.Serialize(CloakingStages);
	stream.Serialize(RevealTriggerRadius);
	stream.Serialize(IceCrackingWeight);
	stream.Serialize(IceBreakingWeight);
	stream.Serialize(IceCrackSounds);
	stream.Serialize(CliffBackImpassability);
	stream.Serialize(VeteranRatio);
	stream.Serialize(VeteranCombat);
	stream.Serialize(VeteranSpeed);
	stream.Serialize(VeteranSight);
	stream.Serialize(VeteranArmor);
	stream.Serialize(VeteranROF);
	stream.Serialize(VeteranCap);
	stream.Serialize(CloakSound);
	stream.Serialize(SellSound);
	stream.Serialize(GameClosed);
	stream.Serialize(IncomingMessage);
	stream.Serialize(SystemError);
	stream.Serialize(OptionsChanged);
	stream.Serialize(GameForming);
	stream.Serialize(PlayerLeft);
	stream.Serialize(PlayerJoined);
	stream.Serialize(Construction);
	stream.Serialize(CreditTicks);
	stream.Serialize(CrumbleSound);
	stream.Serialize(BuildingSlam);
	stream.Serialize(RadarOn);
	stream.Serialize(RadarOff);
	stream.Serialize(ScoldSound);
	stream.Serialize(TeslaCharge);
	stream.Serialize(TeslaZap);
	stream.Serialize(GenericClick);
	stream.Serialize(GenericBeep);
	stream.Serialize(BlowupSound);
	stream.Serialize(HealCrateSound);
	stream.Serialize(ChuteSound);
	stream.Serialize(StopSound);
	stream.Serialize(GuardSound);
	stream.Serialize(ScatterSound);
	stream.Serialize(DeploySound);
	stream.Serialize(LightningSound);
	stream.Serialize(WorstLowPowerBuildRateCoefficient);
	stream.Serialize(BestLowPowerBuildRateCoefficient);
	stream.Serialize(WallBuildSpeedCoefficient);
	stream.Serialize(ChargeToDrainRatio);
	stream.Serialize(DamageToFirestormDamageCoefficient);
	stream.Serialize(TrackedUphill);
	stream.Serialize(TrackedDownhill);
	stream.Serialize(WheeledUphill);
	stream.Serialize(WheeledDownhill);
	stream.Serialize(SpotlightMovementRadius);
	stream.Serialize(SpotlightLocationRadius);
	stream.Serialize(SpotlightSpeed);
	stream.Serialize(SpotlightAcceleration);
	stream.Serialize(SpotlightAngle);
	stream.Serialize(SpotlightRadius);
	stream.Serialize(WindDirection);
	stream.Serialize(CameraRange);
	stream.Serialize(FlightLevel);
	stream.Serialize(BuildingDrop);
	stream.Serialize(Scorches);
	stream.Serialize(Scorches1);
	stream.Serialize(Scorches2);
	stream.Serialize(Scorches3);
	stream.Serialize(Scorches4);
	stream.Serialize(Craters);
	stream.Serialize(RepairBay);
	stream.Serialize(GDIGateOne);
	stream.Serialize(GDIGateTwo);
	stream.Serialize(NodGateOne);
	stream.Serialize(NodGateTwo);
	stream.Serialize(WallTower);
	stream.Serialize(GDIPowerPlant);
	stream.Serialize(GDIPowerTurbine);
	stream.Serialize(NodRegularPower);
	stream.Serialize(NodAdvancedPower);
	stream.Serialize(GDIFirestormGenerator);
	stream.Serialize(GDIHunterSeeker);
	stream.Serialize(NodHunterSeeker);
	stream.Serialize(BuildConst);
	stream.Serialize(BuildPower);
	stream.Serialize(BuildRefinery);
	stream.Serialize(BuildBarracks);
	stream.Serialize(BuildTech);
	stream.Serialize(BuildWeapons);
	stream.Serialize(BuildDefense);
	stream.Serialize(BuildPDefense);
	stream.Serialize(BuildAA);
	stream.Serialize(BuildHelipad);
	stream.Serialize(BuildRadar);
	stream.Serialize(ConcreteWalls);
	stream.Serialize(NSGates);
	stream.Serialize(EWGates);
	stream.Serialize(GDIWallDefense);
	stream.Serialize(GDIWallDefenseCoefficient);
	stream.Serialize(NodBaseDefenseCoefficient);
	stream.Serialize(GDIBaseDefenseCoefficient);
	stream.Serialize(ComputerBaseDefenseResponse);
	stream.Serialize(AIDetectDisguise);
	stream.Serialize(MaximumBaseDefenseValue);
	stream.Serialize(BaseUnit);
	stream.Serialize(HarvesterUnit);
	stream.Serialize(PadAircraft);
	stream.Serialize(OnFire);
	stream.Serialize(TreeFire);
	stream.Serialize(Smoke1);
	stream.Serialize(Smoke2);
	stream.Serialize(FirestormActiveAnim);
	stream.Serialize(FirestormIdleAnim);
	stream.Serialize(FirestormAirAnim);
	stream.Serialize(FirestormGroundAnim);
	stream.Serialize(MoveFlash);
	stream.Serialize(BombParachute);
	stream.Serialize(Parachute);
	stream.Serialize(SplashList);
	stream.Serialize(SmallFire);
	stream.Serialize(LargeFire);
	stream.Serialize(Paratrooper);
	stream.Serialize(Disguise);
	stream.Serialize(Technician);
	stream.Serialize(Engineer);
	stream.Serialize(Pilot);
	stream.Serialize(Crew);
	stream.Serialize(FlameDamage);
	stream.Serialize(FlameDamage2);
	stream.Serialize(NukeWarhead);
	stream.Serialize(NukeProjectile);
	stream.Serialize(NukeDown);
	stream.Serialize(EMPulseWarhead);
	stream.Serialize(EMPulseProjectile);
	stream.Serialize(C4Warhead);
	stream.Serialize(IonCannonWarhead);
	stream.Serialize(FirestormWarhead);
	stream.Serialize(VeinholeWarhead);
	stream.Serialize(IonStormWarhead);
	stream.Serialize(VeinholeTypeClass);
	stream.Serialize(DefaultLargeGreySmokeSystem);
	stream.Serialize(DefaultSmallGreySmokeSystem);
	stream.Serialize(DefaultSparkSystem);
	stream.Serialize(DefaultLargeRedSmokeSystem);
	stream.Serialize(DefaultSmallRedSmokeSystem);
	stream.Serialize(DefaultDebrisSmokeSystem);
	stream.Serialize(DefaultFireStreamSystem);
	stream.Serialize(DefaultFirestormExplosionSystem);
	stream.Serialize(DefaultTestParticleSystem);
	stream.Serialize(DefaultRepairParticleSystem);
	stream.Serialize(MyEffectivenessCoefficientDefault);
	stream.Serialize(TargetEffectivenessCoefficientDefault);
	stream.Serialize(TargetSpecialThreatCoefficientDefault);
	stream.Serialize(TargetStrengthCoefficientDefault);
	stream.Serialize(TargetDistanceCoefficientDefault);
	stream.Serialize(DumbMyEffectivenessCoefficient);
	stream.Serialize(DumbTargetEffectivenessCoefficient);
	stream.Serialize(DumbTargetSpecialThreatCoefficient);
	stream.Serialize(DumbTargetStrengthCoefficient);
	stream.Serialize(DumbTargetDistanceCoefficient);
	stream.Serialize(EnemyHouseThreatBonus);
	stream.Serialize(HunterSeekerDetonateProximity);
	stream.Serialize(HunterSeekerDescendProximity);
	stream.Serialize(HunterSeekerDescentSpeed);
	stream.Serialize(HunterSeekerAscentSpeed);
	stream.Serialize(HunterSeekerEmergeSpeed);
	stream.Serialize(TurboBoost);
	stream.Serialize(AttackInterval);
	stream.Serialize(AttackDelay);
	stream.Serialize(PowerEmergencyFraction);
	stream.Serialize(AirstripRatio);
	stream.Serialize(AirstripLimit);
	stream.Serialize(HelipadRatio);
	stream.Serialize(HelipadLimit);
	stream.Serialize(TeslaRatio);
	stream.Serialize(TeslaLimit);
	stream.Serialize(AARatio);
	stream.Serialize(AALimit);
	stream.Serialize(DefenseRatio);
	stream.Serialize(DefenseLimit);
	stream.Serialize(WarRatio);
	stream.Serialize(WarLimit);
	stream.Serialize(BarracksRatio);
	stream.Serialize(BarracksLimit);
	stream.Serialize(RefineryLimit);
	stream.Serialize(RefineryRatio);
	stream.Serialize(BaseSizeAdd);
	stream.Serialize(PowerSurplus);
	stream.Serialize(InfantryReserve);
	stream.Serialize(InfantryBaseMult);
	stream.Serialize(SoloCrateMoney);
	stream.Serialize(TreeStrength);
	stream.Serialize(UnitCrateType);
	stream.Serialize(PatrolTime);
	stream.Serialize(TeamDelays);
	stream.Serialize(AIHateDelays);
	stream.Serialize(DissolveUnfilledTeamDelay);
	stream.Serialize(AIIonCannonConYardValue);
	stream.Serialize(AIIonCannonWarFactoryValue);
	stream.Serialize(AIIonCannonPowerValue);
	stream.Serialize(AIIonCannonEngineerValue);
	stream.Serialize(AIIonCannonThiefValue);
	stream.Serialize(AIIonCannonHarvesterValue);
	stream.Serialize(AIIonCannonMCVValue);
	stream.Serialize(AIIonCannonAPCValue);
	stream.Serialize(AIIonCannonBaseDefenseValue);
	stream.Serialize(AIIonCannonPlugValue);
	stream.Serialize(AIIonCannonHelipadValue);
	stream.Serialize(AIIonCannonTempleValue);
	stream.Serialize(AIAlternateProductionCreditCutoff);
	stream.Serialize(MultiplayerAICreditMultipliers);
	stream.Serialize(MinimumAIDefensiveTeams);
	stream.Serialize(MaximumAIDefensiveTeams);
	stream.Serialize(TotalAITeamCap);
	stream.Serialize(AIUseTurbineUpgradeChance);
	stream.Serialize(FillEarliestTeamProbability);
	stream.Serialize(CloakDelay);
	stream.Serialize(GameSpeedBias);
	stream.Serialize(NervousBias);
	stream.Serialize(ExplosionSpread);
	stream.Serialize(SupressRadius);
	stream.Serialize(MaxIQ);
	stream.Serialize(IQSuperWeapons);
	stream.Serialize(IQProduction);
	stream.Serialize(IQGuardArea);
	stream.Serialize(IQRepairSell);
	stream.Serialize(IQCrush);
	stream.Serialize(IQScatter);
	stream.Serialize(IQContentScan);
	stream.Serialize(IQAircraft);
	stream.Serialize(IQHarvester);
	stream.Serialize(IQSellBack);
	stream.Serialize(AIBaseSpacing);
	stream.Serialize(SilverCrate);
	stream.Serialize(WoodCrate);
	stream.Serialize(CrateMinimum);
	stream.Serialize(CrateMaximum);
	stream.Serialize(LZScanRadius);
	stream.Serialize(FlareAnim);
	stream.Serialize(MPMoney);
	stream.Serialize(MPMaxMoney);
	stream.Serialize(MPUnitCount);
	stream.Serialize(MPBuildLevel);
	stream.Serialize(DropZoneRadius);
	stream.Serialize(MessageDelay);
	stream.Serialize(SavourDelay);
	stream.Serialize(MaxPlayers);
	stream.Serialize(BaseDefenseDelay);
	stream.Serialize(SuspendPriority);
	stream.Serialize(SuspendDelay);
	stream.Serialize(SurvivorFraction);
	stream.Serialize(SurvivorDivisor);
	stream.Serialize(ReloadRate);
	stream.Serialize(AutocreateTime);
	stream.Serialize(BuildupTime);
	stream.Serialize(HarvesterLoadRate);
	stream.Serialize(HarvesterDumpRate);
	stream.Serialize(AtomDamage);
	stream.Serialize(Diff);
	stream.Serialize(QuakeDamagePercent);
	stream.Serialize(QuakeChance);
	stream.Serialize(GrowthRate);
	stream.Serialize(ShroudRate);
	stream.Serialize(FogRate);
	stream.Serialize(IceGrowthRate);
	stream.Serialize(VeinGrowthRate);
	stream.Serialize(IceSolidifyDelay);
	stream.Serialize(AmbientLightChangeRate);
	stream.Serialize(AmbientLightChangeStep);
	stream.Serialize(CrateTime);
	stream.Serialize(TimerWarning);
	stream.Serialize(TiberiumTransmogrify);
	stream.Serialize(NukeTime);
	stream.Serialize(EMPulseTime);
	stream.Serialize(IonCannonTime);
	stream.Serialize(FirestormTime);
	stream.Serialize(SpeakDelay);
	stream.Serialize(DamageDelay);
	stream.Serialize(Gravity);
	stream.Serialize(LeptonsPerSightIncrease);
	stream.Serialize(Incoming);
	stream.Serialize(MinDamage);
	stream.Serialize(MaxDamage);
	stream.Serialize(RepairStep);
	stream.Serialize(RepairPercent);
	stream.Serialize(IRepairStep);
	stream.Serialize(RepairRate);
	stream.Serialize(URepairRate);
	stream.Serialize(IRepairRate);
	stream.Serialize(ConditionGreen);
	stream.Serialize(ConditionYellow);
	stream.Serialize(ConditionRed);
	stream.Serialize(RandomAnimateTime);
	stream.Serialize(CloseEnoughDistance);
	stream.Serialize(StrayDistance);
	stream.Serialize(CrushDistance);
	stream.Serialize(CrateRadius);
	stream.Serialize(HomingScatter);
	stream.Serialize(BallisticScatter);
	stream.Serialize(RefundPercent);
	stream.Serialize(BridgeStrength);
	stream.Serialize(BuildSpeedBias);
	if (stream.Is_Loading()) {
		BuildSpeedPermille = (int)std::lround(BuildSpeedBias * 1000.0);
	}
	stream.Serialize(C4Delay);
	stream.Serialize(RepairThreshhold);
	stream.Serialize(PathDelay);
	stream.Serialize(BlockagePathDelay);
	stream.Serialize(MovieTime);
	stream.Serialize(TiberiumShortScan);
	stream.Serialize(TiberiumLongScan);
	stream.Serialize(LightningFrequency);
	stream.Serialize(LightningRandomness);
	stream.Serialize(LightningDamage);
	stream.Serialize(LightningDuration);
	stream.Serialize(LightningDeferment);
	stream.Serialize(CollapseChance);
	stream.Serialize(WeedCapacity);
	stream.Serialize(ExtraUnitLight);
	stream.Serialize(ExtraInfantryLight);
	stream.Serialize(ExtraAircraftLight);
	stream.Serialize(IsComputerParanoid);
	stream.Serialize(IsCurleyShuffle);
	stream.Serialize(IsBlendedFog);
	stream.Serialize(IsCompEasyBonus);
	stream.Serialize(IsFineDifficulty);
	stream.Serialize(IsExplosiveHarvester);
	stream.Serialize(IsHealthBar);
	stream.Serialize(IsAllyReveal);
	stream.Serialize(IsSeparate);
	stream.Serialize(IsTreeTarget);
	stream.Serialize(IsNamed);
	stream.Serialize(IsAutoCrush);
	stream.Serialize(IsSmartDefense);
	stream.Serialize(IsScatter);
	stream.Serialize(IsRevealByHeight);
	stream.Serialize(IsShroudedSubteranneanMovesAllowed);
	stream.Serialize(IsShroudGrow);
	stream.Serialize(IsMPShadowGrow);
	stream.Serialize(IsMPBasesOn);
	stream.Serialize(IsMPTiberiumGrow);
	stream.Serialize(IsMPCrates);
	stream.Serialize(IsMPAIPlayers);
	stream.Serialize(IsMPCaptureTheFlag);
	stream.Serialize(IsMPBridgeDestruction);
	stream.Serialize(NodAIBuildsWalls);
	stream.Serialize(AIBuildsWalls);
	stream.Serialize(UseMinDefenseRule);
	stream.Serialize(EMPulseSparkles);
	stream.Serialize(WebbedInfantry);
	stream.Serialize(JumpjetCloakDetectionRadius);
	stream.Serialize(DropPodInfantryMinimum);
	stream.Serialize(DropPodInfantryMaximum);
	stream.Serialize(TalkBubbleTime);
	stream.Serialize(PrerequisiteGDIFactory);
	stream.Serialize(PrerequisiteNodFactory);
	stream.Serialize(EngineerCaptureLevel);
	stream.Serialize(EngineerDamage);

	// An older save takes these from its ruleset once the load knows it (Get_All in saveload.cpp).
	if (stream.Version() >= 0x00020A) {
		stream.Serialize(AircraftGiveUpFrames);
		stream.Serialize(AircraftFireWhileMoving);
	}
	if (stream.Version() >= 0x00020E) {
		stream.Serialize(SpyEffects);
		stream.Serialize(SpyRadarBlackout);
		stream.Serialize(SpyPowerBlackout);
		stream.Serialize(SpyMoneyStealPercent);
		stream.Serialize(SpyMoneyStealMax);
	}
	if (stream.Version() >= 0x000210) {
		stream.Serialize(ApproachGiveUpFrames);
	}
	if (stream.Version() >= 0x000214) {
		stream.Serialize(GrantedVeterancyCap);
	}
	if (stream.Version() >= SaveStamps::Wave_2000) {
		stream.Serialize(HarvesterUnderAttackThrottleTime);
	} else if (stream.Is_Loading()) {
		HarvesterUnderAttackThrottleTime = 0.0;
	}
	if (stream.Version() >= SaveStamps::Issue_Keys) {
		stream.Serialize(PauseRepairs);
	} else if (stream.Is_Loading()) {
		PauseRepairs = true;
	}
	if (stream.Version() >= SaveStamps::Combat_Options) {
		stream.Serialize(BuildingFlameSpawnBlockFrames);
		stream.Serialize(ExplosionEdgeInclusive);
		stream.Serialize(AircraftExplosionHalfDistanceAirborneOnly);
		stream.Serialize(IceStrength);
	} else if (stream.Is_Loading()) {
		BuildingFlameSpawnBlockFrames = 0;
		ExplosionEdgeInclusive = false;
		AircraftExplosionHalfDistanceAirborneOnly = false;
		IceStrength = 0;
	}
	if (stream.Version() >= SaveStamps::Unit_And_Economy_Options) {
		stream.Serialize(EscortRange);
		stream.Serialize(AbandonTargetEscortRange);
		stream.Serialize(IsTiberiumStorage);
		stream.Serialize(IsPersistTagsOnAIDeploy);
	} else if (stream.Is_Loading()) {
		EscortRange = AreaGuardEscort::UNSET;
		AbandonTargetEscortRange = AreaGuardEscort::UNSET;
		IsTiberiumStorage = true;
		IsPersistTagsOnAIDeploy = false;
	}
	if (stream.Version() >= SaveStamps::Production_And_Trigger_Options) {
		stream.Serialize(HarvestersPerRefinery);
		stream.Serialize(IsAIOneHarvesterInSingleplayer);
		stream.Serialize(IsHasPlayerNormal);
		stream.Serialize(PlayerNormal);
	} else if (stream.Is_Loading()) {
		HarvestersPerRefinery.Clear();
		IsAIOneHarvesterInSingleplayer = true;
		IsHasPlayerNormal = false;
		PlayerNormal = Diff[DIFF_NORMAL];
	}
	if (stream.Version() >= SaveStamps::Extended_Vars_Prereqs_And_Bridges) {
		stream.Serialize(IsUseBridgeHealth);
		stream.Serialize(BridgeArmor);
		int group_count = static_cast<int>(CustomPrerequisiteGroups.size());
		stream.Serialize(group_count);
		if (stream.Is_Loading()) {
			CustomPrerequisiteGroups.clear();
			CustomPrerequisiteGroups.resize(static_cast<size_t>(std::max(0, group_count)));
		}
		for (auto & group : CustomPrerequisiteGroups) {
			stream.Serialize(group.Name);
			stream.Serialize(group.Buildings);
		}
	} else if (stream.Is_Loading()) {
		IsUseBridgeHealth = false;
		BridgeArmor = ARMOR_NONE;
		CustomPrerequisiteGroups.clear();
	}
	if (stream.Version() >= SaveStamps::IronCurtain_Side_Ambient_And_RunId) {
		stream.Serialize(IronCurtains);
		stream.Serialize(IronCurtainDuration);
		stream.Serialize(IronCurtainRechargeTime);
		stream.Serialize(IronCurtainFlashRate);
		stream.Serialize(IronCurtainFlashIntensityMultiplier);
		stream.Serialize(IronCurtainPulseTable);
		stream.Serialize(IronCurtainSound);
	} else if (stream.Is_Loading()) {
		IronCurtains.Clear();
		IronCurtainDuration = IronCurtain::DEFAULT_DURATION;
		IronCurtainRechargeTime = IronCurtain::DEFAULT_RECHARGE_FRAMES;
		IronCurtainFlashRate = IronCurtain::DEFAULT_FLASH_RATE;
		IronCurtainFlashIntensityMultiplier = IronCurtain::DEFAULT_INTENSITY_MULTIPLIER;
		IronCurtainPulseTable.Clear();
		for (int value : IronCurtain::DEFAULT_PULSE_TABLE) {
			IronCurtainPulseTable.Add(value);
		}
		IronCurtainSound = VOC_NONE;
	}
	if (stream.Version() >= SaveStamps::Armor_And_Eva_Registries) {
		int armor_count = ArmorTypes.Count();
		stream.Serialize(armor_count);
		if (stream.Is_Loading()) {
			if (armor_count < ArmorRegistry::BUILTIN_COUNT || armor_count > 1024) {
				ArmorTypes.Reset();
	RocketTypes.Reset();
			} else {
				ArmorTypes.Entries.resize(static_cast<size_t>(armor_count));
			}
		}
		for (auto & entry : ArmorTypes.Entries) {
			stream.Serialize(entry.Name);
			stream.Serialize(entry.DefaultModifier);
			stream.Serialize(entry.DefaultForceFire);
			stream.Serialize(entry.DefaultRetaliate);
			stream.Serialize(entry.DefaultPassiveAcquire);
			stream.Serialize(entry.BaseArmor);
		}
	} else if (stream.Is_Loading()) {
		ArmorTypes.Reset();
	RocketTypes.Reset();
	}
	if (stream.Version() >= SaveStamps::Storage_And_Harvester_Refinery) {
		stream.Serialize(IsHarvesterPreferLastRefinery);
	} else if (stream.Is_Loading()) {
		IsHarvesterPreferLastRefinery = false;
	}
	if (stream.Version() >= SaveStamps::AllyBuild_Sort_And_Silo_Phases) {
		stream.Serialize(IsSortSuperWeaponsByRecharge);
	} else if (stream.Is_Loading()) {
		IsSortSuperWeaponsByRecharge = false;
	}
	if (stream.Version() >= SaveStamps::Modern_Queues_And_Start_Options) {
		stream.Serialize(IsTiberiumModernQueues);
		stream.Serialize(IsRankedRandomStartPositions);
	} else if (stream.Is_Loading()) {
		IsTiberiumModernQueues = false;
		IsRankedRandomStartPositions = false;
	}
	if (stream.Version() >= SaveStamps::Infantry_Physics) {
		stream.Serialize(IsInfantryPhysics);
	} else if (stream.Is_Loading()) {
		IsInfantryPhysics = false;
	}
	if (stream.Version() >= SaveStamps::Flight_And_Vehicle_Dynamics) {
		stream.Serialize(IsFlightDynamics);
		stream.Serialize(IsVehicleDynamics);
	} else if (stream.Is_Loading()) {
		IsFlightDynamics = false;
		IsVehicleDynamics = false;
	}
	if (stream.Version() >= SaveStamps::Rocket_Spawner_And_Reveal) {
		int rocket_count = RocketTypes.Count();
		stream.Serialize(rocket_count);
		if (stream.Is_Loading()) {
			if (rocket_count < 0 || rocket_count > 1024) {
				RocketTypes.Reset();
				rocket_count = 0;
			} else {
				RocketTypes.Entries.resize(static_cast<size_t>(rocket_count));
			}
		}
		for (int i = 0; i < rocket_count; ++i) {
			RocketLogic::RocketTypeEntry & e = RocketTypes.Entries[static_cast<size_t>(i)];
			stream.Serialize(e.Name);
			stream.Serialize(e.AircraftName);
			stream.Serialize(e.PauseFrames);
			stream.Serialize(e.TiltFrames);
			stream.Serialize(e.PitchInitial);
			stream.Serialize(e.PitchFinal);
			stream.Serialize(e.TurnRate);
			stream.Serialize(e.RaiseRate);
			stream.Serialize(e.Acceleration);
			stream.Serialize(e.Altitude);
			stream.Serialize(e.Damage);
			stream.Serialize(e.EliteDamage);
			stream.Serialize(e.BodyLength);
			stream.Serialize(e.LazyCurve);
			stream.Serialize(e.CruiseMissile);
			stream.Serialize(e.CloseEnoughFactor);
			stream.Serialize(e.WarheadName);
			stream.Serialize(e.EliteWarheadName);
			stream.Serialize(e.TakeoffAnimName);
			stream.Serialize(e.TrailAnimName);
			stream.Serialize(e.TrailSpawnDelay);
			stream.Serialize(e.TrailAppearDelay);
			stream.Serialize(e.Inaccuracy);
		}
	} else if (stream.Is_Loading()) {
		RocketTypes.Reset();
	}
	if (stream.Version() >= SaveStamps::Upstream_Sync_1226) {
		stream.Serialize(IsAIRepairBaseNodes);
	} else if (stream.Is_Loading()) {
		IsAIRepairBaseNodes = false;
	}
	if (stream.Version() >= SaveStamps::Building_Level) {
		stream.Serialize(BuildingLevels);
		stream.Serialize(BuildingLevelCostPercent);
		stream.Serialize(BuildingLevelReach);
		stream.Serialize(BuildingLevelSlopeSpan);
	} else if (stream.Is_Loading()) {
		BuildingLevels = true;
		BuildingLevelCostPercent = BuildingLevel::DEFAULT_COST_PERCENT;
		BuildingLevelReach = BuildingLevel::DEFAULT_REACH;
		BuildingLevelSlopeSpan = BuildingLevel::DEFAULT_SLOPE_SPAN;
	}
}


bool RulesClass::Read_Rocket_Types(CCINIClass const & ini)
{
	static char const * const SECTION = "RocketTypes";
	int const entry_count = ini.Entry_Count(SECTION);
	for (int i = 0; i < entry_count; ++i) {
		char const * key = ini.Get_Entry(SECTION, i);
		if (key == NULL || key[0] == '\0') {
			continue;
		}
		std::string const name = ini.Get_String(SECTION, key, "");
		if (!name.empty()) {
			RocketTypes.Find_Or_Add(name);
		}
	}

	for (RocketLogic::RocketTypeEntry & e : RocketTypes.Entries) {
		char const * sec = e.Name.c_str();
		if (!ini.Is_Present(sec)) {
			continue;
		}
		e.PauseFrames = ini.Get_Int(sec, "PauseFrames", e.PauseFrames);
		e.TiltFrames = ini.Get_Int(sec, "TiltFrames", e.TiltFrames);
		e.PitchInitial = static_cast<float>(ini.Get_Float(sec, "PitchInitial", e.PitchInitial));
		e.PitchFinal = static_cast<float>(ini.Get_Float(sec, "PitchFinal", e.PitchFinal));
		e.TurnRate = static_cast<float>(ini.Get_Float(sec, "TurnRate", e.TurnRate));
		e.RaiseRate = ini.Get_Int(sec, "RaiseRate", e.RaiseRate);
		e.Acceleration = static_cast<float>(ini.Get_Float(sec, "Acceleration", e.Acceleration));
		e.Altitude = ini.Get_Int(sec, "Altitude", e.Altitude);
		e.Damage = ini.Get_Int(sec, "Damage", e.Damage);
		if (ini.Is_Present(sec, "EliteDamage")) {
			e.EliteDamage = ini.Get_Int(sec, "EliteDamage", e.EliteDamage);
		}
		e.BodyLength = ini.Get_Int(sec, "BodyLength", e.BodyLength);
		e.LazyCurve = ini.Get_Bool(sec, "LazyCurve", e.LazyCurve);
		e.CruiseMissile = ini.Get_Bool(sec, "CruiseMissile", e.CruiseMissile);
		e.CloseEnoughFactor = static_cast<float>(ini.Get_Float(sec, "CloseEnoughFactor", e.CloseEnoughFactor));
		if (ini.Is_Present(sec, "Type")) {
			e.AircraftName = ini.Get_String(sec, "Type", "");
		}
		if (ini.Is_Present(sec, "Warhead")) {
			e.WarheadName = ini.Get_String(sec, "Warhead", "");
		}
		if (ini.Is_Present(sec, "EliteWarhead")) {
			e.EliteWarheadName = ini.Get_String(sec, "EliteWarhead", "");
		}
		if (ini.Is_Present(sec, "TakeoffAnim")) {
			e.TakeoffAnimName = ini.Get_String(sec, "TakeoffAnim", "");
		}
		if (ini.Is_Present(sec, "TrailAnim")) {
			e.TrailAnimName = ini.Get_String(sec, "TrailAnim", "");
		}
		e.TrailSpawnDelay = ini.Get_Int(sec, "TrailSpawnDelay", e.TrailSpawnDelay);
		e.TrailAppearDelay = ini.Get_Int(sec, "TrailAppearDelay", e.TrailAppearDelay);
		e.Inaccuracy = ini.Get_Int(sec, "Inaccuracy", e.Inaccuracy);
		RocketLogic::Sanitize(e);
	}
	return(!RocketTypes.Entries.empty());
}


bool RulesClass::Read_Armor_Types(CCINIClass const & ini)
{
	static char const * const SECTION = "ArmorTypes";
	int const entry_count = ini.Entry_Count(SECTION);
	for (int i = 0; i < entry_count; ++i) {
		char const * key = ini.Get_Entry(SECTION, i);
		if (key == NULL || key[0] == '\0') {
			continue;
		}
		std::string const name = ini.Get_String(SECTION, key, "");
		if (!name.empty()) {
			ArmorTypes.Register(name);
		}
	}

	std::vector<std::string> pending_bases(ArmorTypes.Entries.size());
	for (size_t i = 0; i < ArmorTypes.Entries.size(); ++i) {
		char const * name = ArmorTypes.Entries[i].Name.c_str();
		if (!ini.Is_Present(name)) {
			continue;
		}
		if (ini.Is_Present(name, "Modifier")) {
			std::string const raw = ini.Get_String(name, "Modifier", "");
			ArmorTypes.Entries[i].DefaultModifier = ArmorRegistry::Parse_Modifier_Token(raw.c_str(), ArmorTypes.Entries[i].DefaultModifier);
		}
		if (ini.Is_Present(name, "ForceFire")) {
			ArmorTypes.Entries[i].DefaultForceFire = ini.Get_Bool(name, "ForceFire", ArmorTypes.Entries[i].DefaultForceFire);
		}
		if (ini.Is_Present(name, "Retaliate")) {
			ArmorTypes.Entries[i].DefaultRetaliate = ini.Get_Bool(name, "Retaliate", ArmorTypes.Entries[i].DefaultRetaliate);
		}
		if (ini.Is_Present(name, "PassiveAcquire")) {
			ArmorTypes.Entries[i].DefaultPassiveAcquire = ini.Get_Bool(name, "PassiveAcquire", ArmorTypes.Entries[i].DefaultPassiveAcquire);
		}
		if (ini.Is_Present(name, "BaseArmor")) {
			pending_bases[i] = ini.Get_String(name, "BaseArmor", "");
		}
	}

	for (size_t i = 0; i < pending_bases.size(); ++i) {
		if (pending_bases[i].empty()) {
			continue;
		}
		int const base_idx = ArmorTypes.Find(pending_bases[i].c_str());
		if (base_idx >= 0) {
			ArmorTypes.Set_Base_Armor(static_cast<int>(i), base_idx);
		}
	}

	return(entry_count > 0);
}


int RulesClass::Find_Custom_Prerequisite_Group(char const * name) const
{
	if (name == NULL || name[0] == '\0') {
		return(0);
	}
	return(PrereqGroups::Find_Custom_Group(CustomPrerequisiteGroups, name));
}


bool RulesClass::Read_Prerequisite_Groups(CCINIClass const & ini)
{
	static char const * const SECTION = "PrerequisiteGroups";
	int const count = ini.Entry_Count(SECTION);
	if (count <= 0) {
		return(false);
	}

	for (int i = 0; i < count; i++) {
		char const * entry = ini.Get_Entry(SECTION, i);
		if (entry == NULL || entry[0] == '\0') {
			continue;
		}
		std::string const raw = ini.Get_String(SECTION, entry);
		std::vector<int> parsed;
		size_t pos = 0;
		while (pos <= raw.size()) {
			size_t const comma = raw.find(',', pos);
			std::string_view part = (comma == std::string::npos) ? std::string_view(raw).substr(pos) : std::string_view(raw).substr(pos, comma - pos);
			while (!part.empty() && std::isspace(static_cast<unsigned char>(part.front()))) part.remove_prefix(1);
			while (!part.empty() && std::isspace(static_cast<unsigned char>(part.back()))) part.remove_suffix(1);
			if (!part.empty()) {
				std::string tok(part);
				int const bldg = BuildingTypeClass::From_Name(tok.c_str());
				if (bldg != STRUCT_NONE) {
					parsed.push_back(bldg);
				}
			}
			if (comma == std::string::npos) {
				break;
			}
			pos = comma + 1;
		}

		int const builtin = PrereqGroups::Find_Builtin_Group(entry);
		if (builtin != 0) {
			TypeList<int> * dst = NULL;
			switch (builtin) {
				case STRUCT_G_POWER: dst = &PrerequisitePower; break;
				case STRUCT_G_FACTORY: dst = &PrerequisiteFactory; break;
				case STRUCT_G_BARRACKS: dst = &PrerequisiteBarracks; break;
				case STRUCT_G_RADAR: dst = &PrerequisiteRadar; break;
				case STRUCT_G_TECH: dst = &PrerequisiteTech; break;
				case STRUCT_G_GDIFACTORY: dst = &PrerequisiteGDIFactory; break;
				case STRUCT_G_NODFACTORY: dst = &PrerequisiteNodFactory; break;
				default: break;
			}
			if (dst != NULL) {
				dst->Clear();
				for (int bldg : parsed) {
					dst->Add(bldg);
				}
			}
			continue;
		}

		int const existing = Find_Custom_Prerequisite_Group(entry);
		if (existing != 0) {
			int const idx = PrereqGroups::Decode_Custom_Group(existing);
			CustomPrerequisiteGroups[static_cast<size_t>(idx)].Buildings = std::move(parsed);
		} else {
			CustomPrerequisiteGroups.push_back(PrereqGroups::CustomGroup{std::string(entry), std::move(parsed)});
		}
	}
	return(true);
}


/// <summary>
/// Removes all references to the specified object from the rules.
/// The rules hold direct pointers to a great many object types and warheads, and keep
/// lists of others. This routine is called as part of the general detach process when an
/// object is about to be destroyed, so that no rule is left pointing at freed memory.
/// </summary>
void RulesClass::Detach(AbstractClass const * target, bool all)
{
	if (target == LargeVisceroid) {
		LargeVisceroid = NULL;
	}
	if (target == SmallVisceroid) {
		SmallVisceroid = NULL;
	}
	if (target == UnloadingHarvester) {
		UnloadingHarvester = NULL;
	}
	if (target == VeinAttack) {
		VeinAttack = NULL;
	}
	if (target == Wake) {
		Wake = NULL;
	}
	if (target == FlamingInfantry) {
		FlamingInfantry = NULL;
	}
	if (target == DropPodWeapon) {
		DropPodWeapon = NULL;
	}
	if (target == VehicleDropPodWeapon) {
		VehicleDropPodWeapon = NULL;
	}
	if (target == FlameDamage) {
		FlameDamage = NULL;
	}
	if (target == FlameDamage2) {
		FlameDamage2 = NULL;
	}
	if (target == NukeWarhead) {
		NukeWarhead = NULL;
	}
	if (target == EMPulseWarhead) {
		EMPulseWarhead = NULL;
	}
	if (target == C4Warhead) {
		C4Warhead = NULL;
	}
	if (target == IonCannonWarhead) {
		IonCannonWarhead = NULL;
	}
	if (target == FirestormWarhead) {
		FirestormWarhead = NULL;
	}
	if (target == EMPulseSparkles) {
		EMPulseSparkles = NULL;
	}
	if (target == VeinholeWarhead) {
		VeinholeWarhead = NULL;
	}
	if (target == DefaultFirestormExplosionSystem) {
		DefaultFirestormExplosionSystem = NULL;
	}
	if (target == DefaultLargeGreySmokeSystem) {
		DefaultLargeGreySmokeSystem = NULL;
	}
	if (target == DefaultSmallGreySmokeSystem) {
		DefaultSmallGreySmokeSystem = NULL;
	}
	if (target == DefaultSparkSystem) {
		DefaultSparkSystem = NULL;
	}
	if (target == DefaultLargeRedSmokeSystem) {
		DefaultLargeRedSmokeSystem = NULL;
	}
	if (target == DefaultSmallRedSmokeSystem) {
		DefaultSmallRedSmokeSystem = NULL;
	}
	if (target == DefaultDebrisSmokeSystem) {
		DefaultDebrisSmokeSystem = NULL;
	}
	if (target == DefaultFireStreamSystem) {
		DefaultFireStreamSystem = NULL;
	}
	if (target == DefaultTestParticleSystem) {
		DefaultTestParticleSystem = NULL;
	}
	if (target == DefaultRepairParticleSystem) {
		DefaultRepairParticleSystem = NULL;
	}
	if (target == VeinholeTypeClass) {
		VeinholeTypeClass = NULL;
	}
	if (target == Smoke1) {
		Smoke1 = NULL;
	}
	if (target == Smoke2) {
		Smoke2 = NULL;
	}
	if (target == MoveFlash) {
		MoveFlash = NULL;
	}
	if (target == BombParachute) {
		BombParachute = NULL;
	}
	if (target == Parachute) {
		Parachute = NULL;
	}
	if (target == SmallFire) {
		SmallFire = NULL;
	}
	if (target == LargeFire) {
		LargeFire = NULL;
	}
	if (target == FlareAnim) {
		FlareAnim = NULL;
	}
	if (target == BaseUnit) {
		BaseUnit = NULL;
	}
	if (target == UnitCrateType) {
		UnitCrateType = NULL;
	}
	if (target == Paratrooper) {
		Paratrooper = NULL;
	}
	if (target == Disguise) {
		Disguise = NULL;
	}
	if (target == Technician) {
		Technician = NULL;
	}
	if (target == Engineer) {
		Engineer = NULL;
	}
	if (target == Pilot) {
		Pilot = NULL;
	}
	if (target == Crew) {
		Crew = NULL;
	}
	if (target == RepairBay) {
		RepairBay = NULL;
	}
	if (target == GDIGateOne) {
		GDIGateOne = NULL;
	}
	if (target == GDIGateTwo) {
		GDIGateTwo = NULL;
	}
	if (target == NodGateOne) {
		NodGateOne = NULL;
	}
	if (target == NodGateTwo) {
		NodGateTwo = NULL;
	}
	if (target == WallTower) {
		WallTower = NULL;
	}
	if (target == GDIPowerPlant) {
		GDIPowerPlant = NULL;
	}
	if (target == GDIPowerTurbine) {
		GDIPowerTurbine = NULL;
	}
	if (target == NodRegularPower) {
		NodRegularPower = NULL;
	}
	if (target == NodAdvancedPower) {
		NodAdvancedPower = NULL;
	}
	if (target == GDIFirestormGenerator) {
		GDIFirestormGenerator = NULL;
	}
	if (target == GDIHunterSeeker) {
		GDIHunterSeeker = NULL;
	}
	if (target == NodHunterSeeker) {
		NodHunterSeeker = NULL;
	}
	if (target == NukeProjectile) {
		NukeProjectile = NULL;
	}
	if (target == NukeDown) {
		NukeDown = NULL;
	}
	if (target == EMPulseProjectile) {
		EMPulseProjectile = NULL;
	}
	if (target == TireVoxelDebris) {
		TireVoxelDebris = NULL;
	}
	if (target == ScrapVoxelDebris) {
		ScrapVoxelDebris = NULL;
	}
	if (target == AtmosphereEntry) {
		AtmosphereEntry = NULL;
	}
	if (target == InfantryExplode) {
		InfantryExplode = NULL;
	}
	if (target == IonBlast) {
		IonBlast = NULL;
	}
	if (target == IonBeam) {
		IonBeam = NULL;
	}
	if (target == Dig) {
		Dig = NULL;
	}
	if (target == FirestormIdleAnim) {
		FirestormIdleAnim = NULL;
	}
	if (target == FirestormAirAnim) {
		FirestormAirAnim = NULL;
	}
	if (target == FirestormActiveAnim) {
		FirestormActiveAnim = NULL;
	}
	if (target == FirestormGroundAnim) {
		FirestormGroundAnim = NULL;
	}
	if (target == BarrelExplode) {
		BarrelExplode = NULL;
	}
	if (target == BarrelParticle) {
		BarrelParticle = NULL;
	}
	if (target == DropPodPuff) {
		DropPodPuff = NULL;
	}
	if (target == VehicleDropPod) {
		VehicleDropPod = NULL;
	}
	if (target == IonStormWarhead) {
		IonStormWarhead = NULL;
	}
	if (target == WebbedInfantry) {
		WebbedInfantry = NULL;
	}

	BarrelDebris.Delete((VoxelAnimTypeClass const *)target);

	OnFire.Delete((AnimTypeClass const *)target);

	TreeFire.Delete((AnimTypeClass const *)target);

	SplashList.Delete((AnimTypeClass const *)target);

	Scorches.Delete((SmudgeTypeClass const *)target);
	Scorches1.Delete((SmudgeTypeClass const *)target);
	Scorches2.Delete((SmudgeTypeClass const *)target);
	Scorches3.Delete((SmudgeTypeClass const *)target);
	Scorches4.Delete((SmudgeTypeClass const *)target);

	Craters.Delete((SmudgeTypeClass const *)target);

	HarvesterUnit.Delete((UnitTypeClass const *)target);

	BuildConst.Delete((BuildingTypeClass const *)target);
	BuildPower.Delete((BuildingTypeClass const *)target);
	BuildRefinery.Delete((BuildingTypeClass const *)target);
	BuildBarracks.Delete((BuildingTypeClass const *)target);
	BuildTech.Delete((BuildingTypeClass const *)target);
	BuildWeapons.Delete((BuildingTypeClass const *)target);
	BuildDefense.Delete((BuildingTypeClass const *)target);
	BuildPDefense.Delete((BuildingTypeClass const *)target);
	BuildAA.Delete((BuildingTypeClass const *)target);
	BuildHelipad.Delete((BuildingTypeClass const *)target);
	BuildRadar.Delete((BuildingTypeClass const *)target);

	ConcreteWalls.Delete((BuildingTypeClass const *)target);

	NSGates.Delete((BuildingTypeClass const *)target);
	EWGates.Delete((BuildingTypeClass const *)target);

	PadAircraft.Delete((AircraftTypeClass const *)target);

	DeadBodies.Delete((AnimTypeClass const *)target);

	DropPod.Delete((AnimTypeClass const *)target);

	MetallicDebris.Delete((AnimTypeClass const *)target);

	BridgeExplosions.Delete((AnimTypeClass const *)target);

	HSBuilding.Delete((BuildingTypeClass const *)target);
	IronCurtains.Delete((BuildingTypeClass const *)target);
}


/***********************************************************************************************
 * RulesClass::Objects -- Fetch all the object characteristic values.                          *
 *                                                                                             *
 *    This will parse the specified INI database and fetch all the object characteristic       *
 *    values specified therein.                                                                *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the ini database to scan.                                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/10/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool RulesClass::Objects(CCINIClass const & ini)
{
	for (int anim = 0; anim < AnimTypes.Count(); anim++) {
		if (AnimTypes[anim]->LastArtGeneration != _ArtGeneration) {
			AnimTypes[anim]->Read_INI(ArtINI);
			AnimTypes[anim]->LastArtGeneration = _ArtGeneration;
		}
	}

	if (ini.Section_Count() == 0) {
		return(true);
	}

	/*
	**	Fetch the house attribute override values.
	*/
	for (int house = HOUSE_FIRST; house < HouseTypes.Count(); house++) {
		HouseTypes[house]->Read_INI(ini);
	}

	/*
	**	Fetch the game object values from the rules file.
	*/
	for (int index = 0; index < SuperWeaponTypes.Count(); index++) {
		SuperWeaponTypes[index]->Read_INI(ini);
	}

	bool building_touched = (&ini == RuleINI) || ini.Section_Present("AI") || ini.Section_Present("General");
	bool weapon_touched = (&ini == RuleINI);

	int bindex;
	for (bindex = 0; bindex < BuildingTypes.Count(); bindex++) {
		if (BuildingTypes[bindex]->Read_INI(ini)) {
			building_touched = true;
		}
	}

	for (int aindex = 0; aindex < AircraftTypes.Count(); aindex++) {
		AircraftTypes[aindex]->Read_INI(ini);
	}

	for (int uindex = 0; uindex < UnitTypes.Count(); uindex++) {
		UnitTypes[uindex]->Read_INI(ini);
	}

	for (int iindex = 0; iindex < InfantryTypes.Count(); iindex++) {
		stricmp(InfantryTypes[iindex]->IniName, "MUTANT"); /// the result of this comparison is discarded
		InfantryTypes[iindex]->Read_INI(ini);
	}

	int windex;
	for (windex = 0; windex < Weapons.Count(); windex++) {
		if (Weapons[windex]->Read_INI(ini)) {
			weapon_touched = true;
		}
	}

	for (int proj = 0; proj < BulletTypes.Count(); proj++) {
		if (BulletTypes[proj]->Read_INI(ini)) {
			weapon_touched = true;
		}
	}

	for (int whead = 0; whead < ::Warheads.Count(); whead++) {
		if (::Warheads[whead]->Read_INI(ini)) {
			building_touched = true;
		}
	}

	if (weapon_touched) {
		for (windex = 0; windex < Weapons.Count(); windex++) {
			Weapons[windex]->Init_Max_Speed();
		}
	}

	if (building_touched || weapon_touched) {
		for (bindex = 0; bindex < BuildingTypes.Count(); bindex++) {
			BuildingTypes[bindex]->Calculate_Base_Defense_Values();
		}
	}

	for (int tindex = 0; tindex < TerrainTypes.Count(); tindex++) {
		TerrainTypes[tindex]->Read_INI(ini);
	}

	for (int sindex = 0; sindex < SmudgeTypes.Count(); sindex++) {
		SmudgeTypes[sindex]->Read_INI(ini);
	}

	for (int oindex = 0; oindex < OverlayTypes.Count(); oindex++) {
		OverlayTypes[oindex]->Read_INI(ini);
	}

	for (int pindex = 0; pindex < ParticleTypes.Count(); pindex++) {
		ParticleTypes[pindex]->Read_INI(ini);
	}

	for (int psindex = 0; psindex < ParticleSystemTypes.Count(); psindex++) {
		ParticleSystemTypes[psindex]->Read_INI(ini);
	}

	for (int vindex = 0; vindex < VoxelAnimTypes.Count(); vindex++) {
		VoxelAnimTypes[vindex]->Read_INI(ini);
	}

	/*
	**	Fetch the mission control values.
	*/
	for (int mission = MISSION_FIRST; mission < MISSION_COUNT; mission++) {
		MissionControlClass * miss = &MissionControl[mission];
		miss->Mission = (MissionType)mission;
		miss->Read_INI(ini);
	}
	return(true);
}


/// <summary>
/// Fetches the identifying checksum of the main rule file.
/// This routine is used when comparing rule versions between machines, so that a
/// multiplayer game can be refused when the players are not running the same rules. The
/// Firestorm rule file is folded into the result whenever that addon is enabled.
/// </summary>
/// <returns>Returns with the unique ID of the rules currently in force.</returns>
int RulesClass::Get_Rule_Unique_ID(void)
{
	// Always the rules the game started with, so the answer does not depend on the ruleset of
	// the last match played.
	int id = Rulesets::Base_Rules()->Get_Unique_ID();
	if (Addon_Enabled(ADDON_FIRESTORM)) {
		id += FSRuleINI.Get_Unique_ID();
	}
	return(id);
}


/// <summary>
/// Fetches the identifying checksum of the art control file.
/// This routine serves the same purpose as its rule and AI counterparts -- it lets the
/// game tell whether two machines are working from the same art data. The Firestorm art
/// file is folded into the result whenever that addon is enabled.
/// </summary>
/// <returns>Returns with the unique ID of the art rules currently in force.</returns>
int RulesClass::Get_Art_Unique_ID(void)
{
	int id = ArtINI.Get_Unique_ID();
	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		CCFileClass artfs("ARTFS.INI");
		if (artfs.Is_Available() == true) {
			CCINIClass artfsini;
			artfsini.Load(artfs, false);
			id += artfsini.Get_Unique_ID();
		}
	}
	return(id);
}


/// <summary>
/// Fetches the identifying checksum of the AI control file.
/// This routine is used when comparing rule versions between machines, so that a
/// multiplayer game can be refused when the players are not running the same AI rules.
/// The Firestorm AI file is folded into the result whenever that addon is enabled.
/// </summary>
/// <returns>Returns with the unique ID of the AI rules currently in force.</returns>
int RulesClass::Get_AI_Unique_ID(void)
{
	int id = AIINI.Get_Unique_ID();
	if (Addon_Enabled(ADDON_FIRESTORM)) {
		id += FSAIINI.Get_Unique_ID();
	}
	return(id);
}


/// <summary>
/// Loads the art control file into the art database.
/// This routine throws away whatever art rules were previously loaded and reads ART.INI
/// afresh. The initialization pass calls it before any object type is created, since the
/// type objects take their imagery from this database.
/// </summary>
void RulesClass::Load_Art_INI(void)
{
	static std::unique_ptr<CCINIClass> _cached_art;
	if (!_cached_art) {
		std::unique_ptr<CCINIClass> base = std::make_unique<CCINIClass>();
		CCFileClass art("ART.INI");
		if (base->Load(art, false)) {
			_cached_art = std::move(base);
		}
	}
	if (_cached_art) {
		ArtINI.Copy_From(*_cached_art);
	} else {
		ArtINI.Clear();
		CCFileClass art("ART.INI");
		ArtINI.Load(art, false);
	}
	++_ArtGeneration;
}


unsigned RulesClass::Art_Generation(void)
{
	return(_ArtGeneration);
}


CCINIClass const * RulesClass::Cached_Overlay_INI(char const * primary, char const * fallback)
{
	return(Load_Cached_Overlay_INI(primary, fallback));
}


void RulesClass::Apply_Base_Art_Overlays(void)
{
	Load_Art_INI();
	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		if (CCINIClass const * artfs = Load_Cached_Overlay_INI("ARTFS.INI")) {
			ArtINI.Merge_From(*artfs, "ARTFS.INI");
			++_ArtGeneration;
		}
	}
}


void RulesClass::Apply_Match_Art_Overlays(void)
{
	Apply_Base_Art_Overlays();
	if (Rulesets::Is_Definitive()) {
		if (CCINIClass const * yrini = Load_Cached_Overlay_INI("YRPARITY.INI", "YRPARITY_COMPLETE.INI")) {
			ArtINI.Merge_From(*yrini, "YRPARITY.INI");
			++_ArtGeneration;
		}
		if (CCINIClass const * spikeini = Load_Cached_Overlay_INI("TSPIKE.INI")) {
			ArtINI.Merge_From(*spikeini, "TSPIKE.INI");
			++_ArtGeneration;
		}
		if (Session.Type == GAME_SKIRMISH && (Dev_Htol_Demo_Enabled() || Benchplay_Is_Htol_Test())) {
			if (CCINIClass const * htolini = Load_Cached_Overlay_INI("HTOL.INI")) {
				ArtINI.Merge_From(*htolini, "HTOL.INI");
				++_ArtGeneration;
			}
		}
	}
	if (GameModes::Art_Overlay(ArtINI)) {
		++_ArtGeneration;
	}
}


void RulesClass::Apply_Voxel_Light(void) const
{
	static VoxelLight::Params _applied{};
	VoxelLight::Params const wanted{VoxelLightAzimuth, VoxelLightElevation, VoxelShadowOffset};
	if (!VoxelLight::Params_Differ(wanted, _applied)) {
		return;
	}
	bool const elevation_changed = (wanted.ElevationDeg != _applied.ElevationDeg);
	_applied = wanted;
	Set_Voxel_Light_Direction(
		VoxelLight::Deg_To_Rad(wanted.AzimuthDeg),
		VoxelLight::Deg_To_Rad(wanted.ElevationDeg),
		wanted.ShadowOffset);
	if (elevation_changed) {
		Refresh_Voxel_Light_Vectors();
	}
	ObjectTypeClass::Clear_Voxel_Indexes();
	VoxelTcCache.Clear();
}


void RulesClass::Read_Local_Audio_Visual(CCINIClass const & ini)
{
	static char const * const AUDIOVISUAL = "AudioVisual";
	if (!ini.Is_Present(AUDIOVISUAL)) {
		return;
	}
	if (ini.Is_Present(AUDIOVISUAL, "MaxPips")) {
		TypeList<int> list = ini.Get_IntList(AUDIOVISUAL, "MaxPips", TypeList<int>());
		PipStyle::Apply_Global_Max_Pips(MaxPips, list.Count() > 0 ? &list[0] : nullptr, list.Count());
	}
	VoxelLightAzimuth = VoxelLight::Sanitize_Angle(
		static_cast<float>(ini.Get_Float(AUDIOVISUAL, "VoxelLightAzimuth", VoxelLightAzimuth)),
		VoxelLightAzimuth);
	VoxelLightElevation = VoxelLight::Sanitize_Angle(
		static_cast<float>(ini.Get_Float(AUDIOVISUAL, "VoxelLightElevation", VoxelLightElevation)),
		VoxelLightElevation);
	VoxelShadowOffset = VoxelLight::Sanitize_Shadow_Offset(
		static_cast<float>(ini.Get_Float(AUDIOVISUAL, "VoxelShadowOffset", VoxelShadowOffset)),
		VoxelShadowOffset);
	WeedPipIndex = ini.Get_Int(AUDIOVISUAL, "WeedPipIndex", WeedPipIndex);
}


void RulesClass::Restore_Local_Presentation(char const * scenario_name)
{
	for (int i = 0; i < VoxelAnimTypes.Count(); i++) {
		if (VoxelAnimTypes[i] != nullptr) {
			VoxelAnimTypes[i]->StopSound = VOC_NONE;
		}
	}
	for (int i = 0; i < Weapons.Count(); i++) {
		if (Weapons[i] != nullptr) {
			Weapons[i]->IsSingleBurstReport = false;
			Weapons[i]->IsElectricBolt = false;
			Weapons[i]->EBoltSegmentCount = EBoltStyle::DEFAULT_SEGMENT_COUNT;
			Weapons[i]->EBoltLifetime = EBoltStyle::DEFAULT_LIFETIME;
			Weapons[i]->EBoltIterations = EBoltStyle::DEFAULT_ITERATIONS;
			Weapons[i]->EBoltDeviation = EBoltStyle::DEFAULT_DEVIATION;
			Weapons[i]->EBoltColor1 = RGBClass(EBoltStyle::DEFAULT_COLOR1.R, EBoltStyle::DEFAULT_COLOR1.G, EBoltStyle::DEFAULT_COLOR1.B);
			Weapons[i]->EBoltColor2 = RGBClass(EBoltStyle::DEFAULT_COLOR2.R, EBoltStyle::DEFAULT_COLOR2.G, EBoltStyle::DEFAULT_COLOR2.B);
			Weapons[i]->EBoltColor3 = RGBClass(EBoltStyle::DEFAULT_COLOR3.R, EBoltStyle::DEFAULT_COLOR3.G, EBoltStyle::DEFAULT_COLOR3.B);
			Weapons[i]->CursorAttackName.clear();
			Weapons[i]->CursorStayAttackName.clear();
		}
	}
	for (int i = 0; i < ObjectTypeClass::ObjectTypes.Count(); i++) {
		if (ObjectTypeClass::ObjectTypes[i] != nullptr) {
			ObjectTypeClass::ObjectTypes[i]->IsWaterAlt = VoxelAlt::Default_Water_Alt(ObjectTypeClass::ObjectTypes[i]->IniName);
			ObjectTypeClass::ObjectTypes[i]->IsNoSpawnAlt = false;
		}
	}
	auto reset_techno_pips = [](auto & list) {
		for (int i = 0; i < list.Count(); i++) {
			if (list[i] != nullptr) {
				list[i]->SpecialPipIndex = -1;
				list[i]->MaxPips.reset();
				list[i]->IdleRate = 0;
				list[i]->IsFilterFromBandBoxSelection = false;
			}
		}
	};
	reset_techno_pips(UnitTypes);
	reset_techno_pips(InfantryTypes);
	reset_techno_pips(AircraftTypes);
	reset_techno_pips(BuildingTypes);
	for (int i = 0; i < UnitTypes.Count(); i++) {
		if (UnitTypes[i] != nullptr) {
			UnitTypes[i]->StartIdleFrame = -1;
			UnitTypes[i]->IdleFrames = 0;
			UnitTypes[i]->WakeAnim = nullptr;
			UnitTypes[i]->WakeAnimRate = WakeAnim::DEFAULT_WAKE_RATE;
			UnitTypes[i]->IdleWakeAnim = nullptr;
			UnitTypes[i]->HideWakeWhenCloaked = false;
		}
	}
	for (int i = 0; i < SuperWeaponTypes.Count(); i++) {
		if (SuperWeaponTypes[i] != nullptr) {
			SuperWeaponTypes[i]->ActionOutOfRange = ACTION_NONE;
			SuperWeaponTypes[i]->IsShowTimer = true;
		}
	}
	for (int i = 0; i < Warheads.Count(); i++) {
		if (Warheads[i] != nullptr) {
			Warheads[i]->CombatLightSize = 0.0;
			Warheads[i]->ShakeXlo = 0;
			Warheads[i]->ShakeXhi = 0;
			Warheads[i]->ShakeYlo = 0;
			Warheads[i]->ShakeYhi = 0;
		}
	}
	for (int i = 0; i < Tiberiums.Count(); i++) {
		if (Tiberiums[i] != nullptr) {
			Tiberiums[i]->PipIndex = ResourcePips::Default_Pip_Index(i);
			Tiberiums[i]->PipDrawOrder = ResourcePips::Default_Pip_Draw_Order(i);
		}
	}
	for (int i = 0; i < AnimTypes.Count(); i++) {
		if (AnimTypes[i] != nullptr) {
			AnimTypes[i]->ZAdjust = 0;
			AnimTypes[i]->Layer = LAYER_NONE;
			AnimTypes[i]->IsShadow = false;
		}
	}
	if (Rule != nullptr) {
		Rule->MaxPips = PipStyle::DEFAULT_GLOBAL_MAX_PIPS;
		Rule->WeedPipIndex = ResourcePips::DEFAULT_WEED_PIP_INDEX;
		Rule->VoxelLightAzimuth = VoxelLight::DEFAULT_AZIMUTH_DEG;
		Rule->VoxelLightElevation = VoxelLight::DEFAULT_ELEVATION_DEG;
		Rule->VoxelShadowOffset = VoxelLight::DEFAULT_SHADOW_OFFSET;
	}

	auto apply = [](CCINIClass const & ini) {
		if (Rule != nullptr) {
			Rule->Read_Local_Audio_Visual(ini);
		}
		for (int i = 0; i < VoxelAnimTypes.Count(); i++) {
			if (VoxelAnimTypes[i] != nullptr) {
				VoxelAnimTypes[i]->Read_Stop_Sound(ini);
			}
		}
		for (int i = 0; i < Weapons.Count(); i++) {
			if (Weapons[i] != nullptr) {
				Weapons[i]->Read_Single_Burst_Report(ini);
				Weapons[i]->Read_Local_Electric_Bolt(ini);
				Weapons[i]->Read_Local_Attack_Cursors(ini);
			}
		}
		for (int i = 0; i < ObjectTypeClass::ObjectTypes.Count(); i++) {
			if (ObjectTypeClass::ObjectTypes[i] != nullptr) {
				ObjectTypeClass::ObjectTypes[i]->Read_Local_Water_Alt(ini);
			}
		}
		auto read_techno_pips = [&ini](auto & list) {
			for (int i = 0; i < list.Count(); i++) {
				if (list[i] != nullptr) {
					list[i]->Read_Local_Pips(ini);
					list[i]->Read_Local_Idle_Rules(ini);
					list[i]->Read_Local_Band_Filter(ini);
				}
			}
		};
		read_techno_pips(UnitTypes);
		read_techno_pips(InfantryTypes);
		read_techno_pips(AircraftTypes);
		read_techno_pips(BuildingTypes);
		for (int i = 0; i < Warheads.Count(); i++) {
			if (Warheads[i] != nullptr) {
				Warheads[i]->Read_Local_Presentation(ini);
			}
		}
		for (int i = 0; i < Tiberiums.Count(); i++) {
			if (Tiberiums[i] != nullptr) {
				Tiberiums[i]->Read_Local_Pips(ini);
			}
		}
		for (int i = 0; i < SuperWeaponTypes.Count(); i++) {
			if (SuperWeaponTypes[i] != nullptr) {
				SuperWeaponTypes[i]->Read_Local_Presentation(ini);
			}
		}
	};

	if (RuleINI != nullptr) {
		apply(*RuleINI);
	}

	CCFileClass langfile("LANGRULE.INI");
	if (langfile.Is_Available()) {
		CCINIClass langini;
		if (langini.Load(langfile, false)) {
			apply(langini);
		}
	}

	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		apply(Rulesets::Firestorm_Rules());
	}

	if (CCINIClass const * langfs = Load_Cached_Overlay_INI("LANGFS.INI")) {
		apply(*langfs);
	}

	if (Rulesets::Is_Definitive()) {
		if (CCINIClass const * yrini = Load_Cached_Overlay_INI("YRPARITY.INI", "YRPARITY_COMPLETE.INI")) {
			apply(*yrini);
		}
		if (CCINIClass const * spikeini = Load_Cached_Overlay_INI("TSPIKE.INI")) {
			apply(*spikeini);
		}
		if (Session.Type == GAME_SKIRMISH && (Dev_Htol_Demo_Enabled() || Benchplay_Is_Htol_Test())) {
			if (CCINIClass const * htolini = Load_Cached_Overlay_INI("HTOL.INI")) {
				apply(*htolini);
			}
		}
	}

	CCINIClass modeini;
	if (GameModes::Rules_Overlay(modeini)) {
		apply(modeini);
	}

	if (scenario_name != nullptr && scenario_name[0] != '\0') {
		CCFileClass scen_file(scenario_name);
		if (scen_file.Is_Available()) {
			CCINIClass scen_ini;
			if (scen_ini.Load(scen_file, false)) {
				apply(scen_ini);
			}
		}

		if (Session.Type == GAME_NORMAL) {
			char stem[_MAX_FNAME] = {};
			_splitpath_s(scenario_name, nullptr, 0, nullptr, 0, stem, sizeof(stem), nullptr, 0);
			if (stem[0] != '\0') {
				char companion[_MAX_FNAME + 5] = {};
				std::snprintf(companion, sizeof(companion), "%s.INI", stem);
				if (_stricmp(companion, scenario_name) != 0) {
					CCFileClass comp_file(companion);
					if (comp_file.Is_Available()) {
						CCINIClass comp_ini;
						if (comp_ini.Load(comp_file, false)) {
							apply(comp_ini);
						}
					}
				}
			}
		}
	}

	if (Session.Type == GAME_SKIRMISH && Just4Fun) {
		CCFileClass j4f_file("TMCJ4F.INI");
		if (j4f_file.Is_Available()) {
			CCINIClass j4f_ini;
			if (j4f_ini.Load(j4f_file, false)) {
				apply(j4f_ini);
			}
		}
	}

	for (int i = 0; i < AnimTypes.Count(); i++) {
		if (AnimTypes[i] != nullptr) {
			AnimTypes[i]->Read_Local_Presentation(ArtINI);
		}
	}
	auto read_idle_art = [](auto & list) {
		for (int i = 0; i < list.Count(); i++) {
			if (list[i] != nullptr) {
				list[i]->Read_Local_Idle_Art(ArtINI);
			}
		}
	};
	read_idle_art(UnitTypes);
	read_idle_art(InfantryTypes);
	read_idle_art(AircraftTypes);
	read_idle_art(BuildingTypes);

	if (Rule != nullptr) {
		Rule->Apply_Voxel_Light();
	}
}
