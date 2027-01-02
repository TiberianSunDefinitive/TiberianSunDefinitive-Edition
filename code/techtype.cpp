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

#include "always.h"

#include "techtype.h"
#include "voxmeta.h"

#include "areaguardescort.h"
#include "buildtimemult.h"
#include "crewcount.h"
#include "factoryfilter.h"
#include "housefilter.h"
#include "jumpjetconfig.h"

#include "_map.h"
#include "_mixfile.h"
#include "_rules.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "classlist.h"
#include "combat.h"
#include "conquer.h"
#include "dbgprint.h"
#include "deployedvehicle.h"
#include "findmake.h"
#include "gamemode.h"
#include "globals.h"
#include "houstype.h"
#include "ilocos.h"
#include "locomotoraliases.h"
#include "infatype.h"
#include "maprules.h"
#include "mixfile.h"
#include "_pk.h"
#include "airctype.h"
#include "paveplan.h"
#include "pipstyle.h"
#include "psystype.h"
#include "rules.h"
#include "savestream.h"
#include "session.h"
#include "shapeset.h"
#include "shotline.h"
#include "tracker.h"
#include "unittype.h"
#include "vanimtype.h"
#include "savestamps.h"
#include "walkrate.h"
#include "weapon.h"
#include "tertiary.h"

#include "pip.hh"
#include "voc.hh"

#include <algorithm>
#include <climits>
#include <new.h>
#include <set>
#include <string>


static CLSID Own_Locomotor(AbstractTypeClass const & type, CLSID const & id, CLSID const & defvalue)
{
	if (ClassList::Contains_Locomotor(id)) {
		return(id);
	}
	static std::set<std::string> _reported;
	std::string const name(type.Name(), strnlen(type.Name(), type.IniName.capacity()));
	if (_reported.insert(name).second) {
		wchar_t text[40];
		StringFromGUID2(id, text, ARRAY_SIZE(text));
		DebugString("[%s] Locomotor=%ls is none of the game's locomotors, the default stays\n", name.c_str(), text);
	}
	return(defvalue);
}


static CLSID Parse_Locomotor_CLSID(AbstractTypeClass const & type, char const * buffer, CLSID defvalue)
{
	if (buffer == NULL || buffer[0] == '\0') {
		return(defvalue);
	}
	wchar_t olestr[128] = {};
	MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED, buffer, -1, olestr, ARRAY_SIZE(olestr));
	CLSID parsed = CLSID_NULL;
	// CLSIDFromString also looks names up in the registry, which differs between machines.
	if (SUCCEEDED(IIDFromString(olestr, &parsed))) {
		return(Own_Locomotor(type, parsed, defvalue));
	}
	switch (LocomotorAliases::Resolve_Alias(buffer)) {
		case LocomotorAliases::LocomotorKind::Drive: return(CLSID_DriveLocomotion);
		case LocomotorAliases::LocomotorKind::Wheeled: return(CLSID_WheeledLocomotion);
		case LocomotorAliases::LocomotorKind::Hover: return(CLSID_HoverLocomotion);
		case LocomotorAliases::LocomotorKind::Tunnel: return(CLSID_TunnelLocomotion);
		case LocomotorAliases::LocomotorKind::Walk: return(CLSID_WalkLocomotion);
		case LocomotorAliases::LocomotorKind::Ballistic: return(CLSID_BallisticLocomotion);
		case LocomotorAliases::LocomotorKind::Flyer: return(CLSID_FlyerLocomotion);
		case LocomotorAliases::LocomotorKind::Teleport: return(CLSID_TeleportLocomotion);
		case LocomotorAliases::LocomotorKind::Mech: return(CLSID_MechLocomotion);
		case LocomotorAliases::LocomotorKind::Jumpjet: return(CLSID_JumpjetLocomotion);
		case LocomotorAliases::LocomotorKind::Levitate: return(CLSID_LevitateLocomotion);
		case LocomotorAliases::LocomotorKind::Leap: return(CLSID_LeapLocomotion);
		case LocomotorAliases::LocomotorKind::Knockback: return(CLSID_KnockbackLocomotion);
		case LocomotorAliases::LocomotorKind::Ship: return(CLSID_ShipLocomotion);
		case LocomotorAliases::LocomotorKind::Rocket: return(CLSID_RocketLocomotion);
		case LocomotorAliases::LocomotorKind::None:
		default:
			return(defvalue);
	}
}


/***************************************************************************
**	These are the pointers to the special shape data that the units may need.
*/
void const * TechnoTypeClass::WakeShapes = NULL;


namespace {

/// <summary>
/// Fetches a cameo shape. The mounted side archive can hold an unrelated file of the same name:
/// the Nod sidebar archive's FIXICON.SHP is a 217 x 181 picture, so a Nod player building the
/// Service Depot got that in place of its 64 x 48 cameo. A shape that is not cameo sized is
/// then read from whichever side archive holds a cameo-sized copy.
/// </summary>
ShapeSet const * Retrieve_Cameo(char const * filename)
{
	ShapeSet const * shape = (ShapeSet const *)MFCD::Retrieve_Or_Loose(filename);
	if (shape == NULL || (shape->Get_Width() == 64 && shape->Get_Height() == 48)) {
		return(shape);
	}
	static char const * const _sides[] = {"SIDEC01.MIX", "SIDEC02.MIX"};
	for (char const * mix : _sides) {
		ShapeSet const * other = (ShapeSet const *)MFCD::Retrieve_From(mix, filename, &FastKey);
		if (other != NULL && other->Get_Width() == 64 && other->Get_Height() == 48) {
			return(other);
		}
	}
	return(shape);
}

}


//**********************************************************************************************
// MODULE SEPARATION -- TechnoTypeClass member functions follow.
//**********************************************************************************************


/***********************************************************************************************
 * TechnoTypeClass::TechnoTypeClass -- Constructor for techno type objects.                    *
 *                                                                                             *
 *    This is the normal constructor for techno type objects. It is called in the process of   *
 *    constructing all the object type (constant) data for the various techno type objects.    *
 *                                                                                             *
 * INPUT:   see below...                                                                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/19/1995 JLB : Created.                                                                 *
 *   05/11/1996 JLB : Moderated risk calc so range doesn't dominate.                           *
 *=============================================================================================*/
TechnoTypeClass::TechnoTypeClass(char const * ininame, SpeedType speed) :
	BASECLASS(ininame),
	IsDoubleOwned(false),
	IsInvisible(false),
	IsLeader(false),
	IsScanner(false),
	IsNominal(false),
	IsTurretEquipped(false),
	IsCrew(false),
	IsRepairable(true),
	IsRemappable(false),
	IsCloakable(false),
	IsSelfHealing(false),
	IsExploding(false),
	MZone(MZONE_NORMAL),
	ThreatRange(0),
	MaxPassengers(0),
	Size(1),
	SizeLimit(1),
	IsVehicleTransport(false),
	SightRange(0),
	Cost(0),
	Level(255),
	Prerequisite(),
	Risk(0),
	Reward(0),
	MaxSpeed(MPH_IMMOBILE),
	Speed(speed),
	MaxAmmo(-1),
	Ownable(0),
	CameoData(NULL),
	Rotation(0),
	ROT(0),
	Points(0),
	CollateralDamageCoefficient(1.0f),
	IsMZoneExplicit(false),
	IsSpeedTypeExplicit(false),
	WalkRate(1),
	SpecialThreatValue(0),
	MyEffectivenessCoefficient(0),
	TargetEffectivenessCoefficient(0),
	TargetSpecialThreatCoefficient(0),
	TargetStrengthCoefficient(0),
	TargetDistanceCoefficient(0),
	ThreatAvoidanceCoefficient(0),
	SlowdownDistance(500),
	DeaccelerationFactor(.002),
	AccelerationFactor(.03),
	CloakingSpeed(7),
	DebrisTypes(),
	DebrisMaximums(),
	Locomotor(CLSID_TeleportLocomotion),
	VoxelCenterY(0),
	VoxelCenterX(0),
	Weight(1),
	PhysicalSize(2),
	InitialMission(MISSION_HUNT),
	RollAngle(DEG_TO_RAD(30)),
	PitchSpeed(.25),
	PitchAngle(DEG_TO_RAD(20)),
	BuildLimit(0x7FFFFFFF),
	Category(CATEGORY_NONE),
	Unused2(0),
	DeployTime(0),
	FireAngle(8),
	PipScale(PIPSCALE_NONE),
	PipWrap(0),
	SpecialPipIndex(-1),
	MaxPips(std::nullopt),
	IdleRate(0),
	Dock(),
	DeploysInto(NULL),
	UndeploysInto(NULL),
	VoiceSelect(),
	VoiceMove(),
	VoiceAttack(),
	VoiceDie(),
	VoiceFeedback(),
	AuxSound1(VOC_NONE),
	AuxSound2(VOC_NONE),
	MaxDebris(0),
	FlightLevel(-1),
	IsAllowedToStartInMultiplayer(true),
	CameoFilename(""),
	TurretOffset(0),
	Explosion(),
	NaturalParticleSystem(NULL),
	NaturalParticleLocation(0,0,0),
	DamageParticleSystems(),
	DamageSmokeOffset(0,0,0),
	ShadowIndex(0),
	Capacity(0),
	TurretNotExportedOnGround(false),
	IsTertiaryIndependent(false),
	TertiaryArc(360),
	IsTertiaryWhileMoving(false),
	TertiaryChewsWalls(),
	IsTypeImmune(false),
	IsDetectDisguise(false),
	IsMoveToShroud(true),
	IsTrainable(true),
	IsDamageSparks(true),
	IsTargetLaser(false),
	IsImmuneToVeins(false),
	IsTiberiumHeal(false),
	IsCloakStop(false),
	IsTrain(false),
	IsDropship(false),
	IsToProtect(false),
	IsDisableable(true),
	IsUnbuildable(false),
	IsRadarVisible(false),
	IsNoAutoFire(false),
	IsRadarEquipped(false),
	IsRegulated(false),
	IsManualReload(false),
	IsVisibleLoad(false),
	IsLightningRod(false),
	IsHunterSeeker(false),
	IsCrusher(false),
	IsTiltsWhenCrushes(true),
	IsSubterranean(false),
	IsAutoCrush(false),
	IsAccelerates(true),
	ZFudgeCliff(10),
	ZFudgeColumn(5),
	ZFudgeTunnel(10),
	ZFudgeBridge(0),
	IsOccupier(false),
	OccupyWeapon(nullptr),
	EliteOccupyWeapon(nullptr),
	IsAssaulter(false),
	IFVMode(0),
	IsSeesOverWalls(false),
	IsGunner(false),
	TurretCount(1),
	IsOpenTopped(false),
	OpenToppedRangeBonus(0),
	IsAILegalTarget(true),
	IsCanPassiveAcquire(true),
	IsCanRetaliate(true),
	IsDecloakToFire(true),
	IsImmuneToEMP(),
	IsDontScore(false),
	IsOpportunityFire(false),
	IsIronCurtainPriorityTarget(false),
	Soylent(-1),
	CloakSound(VOC_NONE),
	UncloakSound(VOC_NONE),
	EnterTransportSound(VOC_NONE),
	LeaveTransportSound(VOC_NONE),
	IsSpawned(false),
	IsFilterFromBandBoxSelection(false),
	Spawns(NULL),
	SpawnsNumber(0),
	SpawnRegenRate(SpawnManager::DEFAULT_SPAWN_REGEN_RATE),
	SpawnReloadRate(SpawnManager::DEFAULT_SPAWN_RELOAD_RATE),
	MaxRandomSpawnOffset(0),
	SecondSpawnOffset(0, 0, 0),
	HasCameoSortOrder(false),
	CameoSortOrder(0),
	CanShakeScreen(true),
	BurrowTravelSpeed(-1),
	BurrowSpeedModifier(-1.0),
	VeteranSight(-1),
	EliteSight(-1),
	ShakeScreenMinX(DestructionShake::DEFAULT_MIN_X),
	ShakeScreenMaxX(DestructionShake::DEFAULT_MAX_X),
	ShakeScreenMinY(DestructionShake::DEFAULT_MIN_Y),
	ShakeScreenMaxY(DestructionShake::DEFAULT_MAX_Y),
	EscortRange(AreaGuardEscort::UNSET),
	AbandonTargetEscortRange(AreaGuardEscort::UNSET),
	JumpjetTurnRate(JumpjetConfig::UNSET_INT),
	JumpjetSpeed(JumpjetConfig::UNSET_INT),
	JumpjetClimb(JumpjetConfig::UNSET_DOUBLE),
	JumpjetCruiseHeight(JumpjetConfig::UNSET_INT),
	JumpjetAcceleration(JumpjetConfig::UNSET_DOUBLE),
	JumpjetWobblesPerSecond(JumpjetConfig::UNSET_DOUBLE),
	JumpjetWobbleDeviation(JumpjetConfig::UNSET_INT),
	JumpjetCloakDetectionRadius(JumpjetConfig::UNSET_INT),
	IsJumpjetNoWobbles(false),
	CrewCount(CrewCount::DEFAULT_COUNT),
	BuiltAt(),
	BuildTimeMultiplier(BuildTimeMult::DEFAULT_MULTIPLIER),
	RequiredHouses(),
	ForbiddenHouses()
{
	IsSentient = true;

	DebrisTypes.Clear();
	DebrisMaximums.Clear();
	Dock.Clear();

	for (int i = 0; i < WEAPON_SLOT_COUNT; i++) {
		Weapons[i].Weapon = NULL;
		Weapons[i].BarrelLength = 0;
		Weapons[i].BarrelThickness = 0;
		Weapons[i].FireFLH = Point3D(0,0,0);
	}

	AbstractTypePtrTracker.Add(this);
	TechnoTypes.Add(this);
}


/// <summary>
/// Destroys the object type.
/// The type removes itself from the master type lists so that nothing can look it up
/// after it is gone.
/// </summary>
TechnoTypeClass::~TechnoTypeClass(void)
{
	AbstractTypePtrTracker.Delete(this);
	TechnoTypes.Delete(this);
}


/***********************************************************************************************
 * TechnoTypeClass::Raw_Cost -- Fetches the raw (base) cost of the object.                     *
 *                                                                                             *
 *    This routine is used to find the underlying cost for this object. The underlying cost    *
 *    does not include any free items that normally come with the object when purchased        *
 *    directly. Example: The raw cost of a refinery is the normal cost minus the cost of a     *
 *    harvester.                                                                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the credit cost of the base object type.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/13/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoTypeClass::Raw_Cost(void) const
{
	return(Cost);
}


/***********************************************************************************************
 * TechnoTypeClass::Get_Ownable -- Fetches the ownable bits for this object type.              *
 *                                                                                             *
 *    This routine will return the ownable bits for this object type. The ownable bits are     *
 *    a bitflag composite of the houses that can own (build) this object type.                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the ownable bits for this object type.                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoTypeClass::Get_Ownable(void) const
{
	if (IsDoubleOwned && Session.Type != GAME_NORMAL) {
		return(0x7FFFFFFF);
	}
	return(Ownable);
}


/***********************************************************************************************
 * TechnoTypeClass::Time_To_Build -- Fetches the time to build this object.                    *
 *                                                                                             *
 *    This routine will return the time it takes to construct this object. Usually the time    *
 *    to produce is directly related to cost.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the time to produce this object type. The time is expressed in the    *
 *          form of game ticks.                                                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoTypeClass::Time_To_Build(void) const
{
	return(Cost * Rule->BuildSpeedBias * (TICKS_PER_MINUTE / 1000.));
}


/***********************************************************************************************
 * TechnoTypeClass::Cost_Of -- Fetches the cost of this object type.                           *
 *                                                                                             *
 *    This routine will return the cost to produce an object of this type.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the cost to produce one object of this type.                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoTypeClass::Cost_Of(HouseClass * house) const
{
	if (house != NULL) {
		return(Raw_Cost() * house->CostBias);
	}
	return(Raw_Cost());
}


/***********************************************************************************************
 * TechnoTypeClass::Get_Cameo_Data -- Fetches the cameo image for this object type.            *
 *                                                                                             *
 *    This routine will fetch the cameo (sidebar small image) shape of this object type.       *
 *    If there is no cameo data available (typical for non-produceable units), then NULL will  *
 *    be returned.                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the cameo data for this object type if present.          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
TechnoTypeClass const * TechnoTypeClass::Effective_Cameo_Type(void) const
{
	if (What_Am_I() == RTTI_BUILDINGTYPE) {
		BuildingTypeClass const * btype = static_cast<BuildingTypeClass const *>(this);
		if (DeployedVehicle::Should_Use_Originator_Cameo(true, btype->UndeploysInto != NULL, btype->IsConstructionYard, (char const *)CameoFilename)) {
			return(btype->UndeploysInto);
		}
	}
	return(this);
}


void const * TechnoTypeClass::Get_Cameo_Data(void) const
{
	TechnoTypeClass const * src = Effective_Cameo_Type();
	if (src != this) {
		return(src->Get_Cameo_Data());
	}
	return(CameoData);
}


/***********************************************************************************************
 * TechnoTypeClass::Repair_Cost -- Fetches the cost to repair one step.                        *
 *                                                                                             *
 *    This routine will return the cost to repair one step. At the TechnoTypeClass level,      *
 *    this merely serves as a placeholder function. The derived classes will provide a         *
 *    functional version of this routine.                                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the cost to repair one step.                                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoTypeClass::Repair_Cost(void) const
{
	int cost = (Raw_Cost()/MapRules::Divisor(MaxStrength/MapRules::Divisor(Rule->RepairStep))) * Rule->RepairPercent;
	return(std::max(cost, 1));
}


/***********************************************************************************************
 * TechnoTypeClass::Repair_Step -- Fetches the health to repair one step.                      *
 *                                                                                             *
 *    This routine merely serves as placeholder virtual function. The various type classes     *
 *    will override this routine to return the number of health points to repair in one        *
 *    "step".                                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of health points to repair in one step.                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoTypeClass::Repair_Step(void) const
{
	return(Rule->RepairStep);
}


/***********************************************************************************************
 * TechnoTypeClass::Is_Two_Shooter -- Determines if this object is a double shooter.           *
 *                                                                                             *
 *    Some objects fire two shots in quick succession. If this is true for this object, then   *
 *    a 'true' value will be returned from this routine.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is this object a two shooter?                                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoTypeClass::Is_Two_Shooter(void) const
{
	WeaponTypeClass *pri = Get_Weapon(0)->Weapon;

	if (pri != NULL) {
		WeaponTypeClass *sec = Get_Weapon(1)->Weapon;

		if (pri == sec || pri->Burst > 1) {
				return(true);
		}

		if (sec != NULL && sec->Burst > 1) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Does an EM pulse leave this type alone? Unset, it is not immune.
/// </summary>
bool TechnoTypeClass::Is_Immune_To_EMP(void) const
{
	return(EMPImmunity::Resolve(IsImmuneToEMP, false));
}


/***********************************************************************************************
 * _Scale_To_256 --Scales a 1..100 number into a 1..255 number.                               *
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
	val = std::min(val, 100);
	val = std::max(val, 0);
	val = ((val * (MPH_LIGHT_SPEED + 1)) / 100);
	val = std::min<int>(val, MPH_LIGHT_SPEED);
	return(val);
}


/***********************************************************************************************
 * TechnoTypeClass::Read_INI -- Reads the techno type data from the INI database.              *
 *                                                                                             *
 *    Use this routine to fill in the data for this techno type class object from the          *
 *    database specified. Typical use of this is for the rules parsing.                        *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database that the information will be lifted from.   *
 *                                                                                             *
 * OUTPUT:  bool; Was the database used to extract information? A failure (false) response     *
 *                would mean that the database didn't contain a section that applies to this   *
 *                techno class object.                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoTypeClass::Read_INI(CCINIClass const & ini)
{
	if (BASECLASS::Read_INI(ini)) {

		IsTypeImmune = ini.Get_Bool(Name(), "TypeImmune", IsTypeImmune);
		IsDetectDisguise = ini.Get_Bool(Name(), "DetectDisguise", IsDetectDisguise);
		WalkRate = WalkRateLogic::Sanitize_Walk_Rate(ini.Get_Int(Name(), "WalkRate", WalkRate), WalkRate);
		IdleRate = ini.Get_Int(Name(), "IdleRate", IdleRate);
		IsMoveToShroud = ini.Get_Bool(Name(), "MoveToShroud", IsMoveToShroud);
		IsTrain = ini.Get_Bool(Name(), "IsTrain", IsTrain);
		IsDoubleOwned = ini.Get_Bool(Name(), "DoubleOwned", IsDoubleOwned);
		ThreatRange = ini.Get_Lepton(Name(), "GuardRange", ThreatRange);

		// The rules file starts over; a map section read afterwards keeps what the rules gave.
		if (&ini == RuleINI) {
			IsMZoneExplicit = false;
			IsSpeedTypeExplicit = false;
			CollateralDamageCoefficient = (RTTI == RTTI_INFANTRYTYPE) ? 0.66f : 1.0f;
		}
		CollateralDamageCoefficient = ini.Get_Float(Name(), "CollateralDamageCoefficient", CollateralDamageCoefficient);

		if (&ini == RuleINI && !Rulesets::Is_Definitive() && (strcmp(Name(), "GAFSDF") == 0 || strcmp(Name(), "GAWALL") == 0 || strcmp(Name(), "NAWALL") == 0)) {
			ThreatRange = (CELL_LEPTON*5); /// 1280
		}

		IsExploding = ini.Get_Bool(Name(), "Explodes", IsExploding);
		if (&ini == RuleINI && !Rulesets::Is_Definitive() && stricmp(Name(), "E2") == 0) {
			IsExploding = true;
		}

		FlightLevel = ini.Get_Int(Name(), "FlightLevel", FlightLevel);
		IsDropship = ini.Get_Bool(Name(), "IsDropship", IsDropship);

		double pitch_angle = ini.Get_Float(Name(), "PitchAngle", -1);
		if (pitch_angle != -1) {
			PitchAngle = DEG_TO_RAD(pitch_angle);
		}
		double roll_angle = ini.Get_Float(Name(), "RollAngle", -1);
		if (roll_angle != -1) {
			RollAngle = DEG_TO_RAD(roll_angle);
		}

		PitchSpeed = ini.Get_Float(Name(), "PitchSpeed", PitchSpeed);
		{
			char loco_buf[128] = {};
			if (ini.Get_String(IniName, "Locomotor", "", loco_buf, sizeof(loco_buf))) {
				Locomotor = Parse_Locomotor_CLSID(*this, loco_buf, Locomotor);
			}
		}
		CloakingSpeed = ini.Get_Int(Name(), "CloakingSpeed", CloakingSpeed);
		ThreatAvoidanceCoefficient = ini.Get_Float(Name(), "ThreatAvoidanceCoefficient", ThreatAvoidanceCoefficient);
		SlowdownDistance = ini.Get_Int(Name(), "SlowdownDistance", SlowdownDistance);
		DeaccelerationFactor = ini.Get_Float(Name(), "DeaccelerationFactor", DeaccelerationFactor);
		AccelerationFactor = ini.Get_Float(Name(), "AccelerationFactor", AccelerationFactor);
		Weight = ini.Get_Float(Name(), "Weight", Weight);
		PhysicalSize = ini.Get_Float(Name(), "PhysicalSize", PhysicalSize);
		MaxDebris = ini.Get_Int(Name(), "MaxDebris", MaxDebris);
		DebrisTypes = TGet_TypeList<VoxelAnimTypeClass>(ini, IniName, "DebrisTypes", DebrisTypes);
		DebrisMaximums = ini.Get_IntList(IniName, "DebrisMaximums", DebrisMaximums);
		Weapons[0].Weapon = TGet_Class(ini, Name(), "Primary", Weapons[0].Weapon);
		Weapons[1].Weapon = TGet_Class(ini, Name(), "Secondary", Weapons[1].Weapon);
		Weapons[2].Weapon = TGet_Class(ini, Name(), "Elite", Weapons[2].Weapon);
		Weapons[3].Weapon = TGet_Class(ini, Name(), "Tertiary", Weapons[3].Weapon);
		IsTertiaryIndependent = ini.Get_Bool(Name(), "TertiaryIndependent", IsTertiaryIndependent);
		TertiaryArc = std::clamp(ini.Get_Int(Name(), "TertiaryArc", TertiaryArc), 1, 360);
		IsTertiaryWhileMoving = ini.Get_Bool(Name(), "TertiaryWhileMoving", IsTertiaryWhileMoving);
		TertiaryChewsWalls = CCINIClass::Get_OverlayType_List(ini, Name(), "TertiaryChewsWalls", TertiaryChewsWalls);
		VoiceMove = ini.Get_VocType_List(ini, IniName, "VoiceMove", VoiceMove);
		VoiceSelect = ini.Get_VocType_List(ini, IniName, "VoiceSelect", VoiceSelect);
		VoiceAttack = ini.Get_VocType_List(ini, IniName, "VoiceAttack", VoiceAttack);
		VoiceDie = ini.Get_VocType_List(ini, IniName, "VoiceDie", VoiceDie);
		VoiceFeedback = ini.Get_VocType_List(ini, IniName, "VoiceFeedback", VoiceFeedback);
		VoiceCapture = ini.Get_VocType_List(ini, IniName, "VoiceCapture", VoiceCapture);
		VoiceEnter = ini.Get_VocType_List(ini, IniName, "VoiceEnter", VoiceEnter);
		VoiceDeploy = ini.Get_VocType_List(ini, IniName, "VoiceDeploy", VoiceDeploy);
		VoiceHarvest = ini.Get_VocType_List(ini, IniName, "VoiceHarvest", VoiceHarvest);
		AuxSound1 = ini.Get_VocType(Name(), "AuxSound1", AuxSound1);
		AuxSound2 = ini.Get_VocType(Name(), "AuxSound2", AuxSound2);
		IsCloakStop = ini.Get_Bool(Name(), "CloakStop", IsCloakStop);
		Capacity = ini.Get_Int(Name(), "Storage", Capacity);
		BuildLimit = ini.Get_Int(Name(), "BuildLimit", BuildLimit);
		Category = ini.Get_CategoryType(Name(), "Category", Category);
		Dock = TGet_TypeList<BuildingTypeClass>(ini, Name(), "Dock", Dock);
		DeploysInto = TGet_Class(ini, Name(), "DeploysInto", DeploysInto);
		UndeploysInto = TGet_Class(ini, Name(), "UndeploysInto", UndeploysInto);
		IsLightningRod = ini.Get_Bool(Name(), "LightningRod", IsLightningRod);
		IsManualReload = ini.Get_Bool(Name(), "ManualReload", IsManualReload);
		IsRadarEquipped = ini.Get_Bool(Name(), "TurretSpins", IsRadarEquipped);
		IsTurretEquipped = ini.Get_Bool(Name(), "Turret", IsTurretEquipped);
		Explosion = TGet_TypeList<AnimTypeClass>(ini, Name(), "Explosion", Explosion);
		NaturalParticleSystem = TGet_Class(ini, Name(), "NaturalParticleSystem", NaturalParticleSystem);
		NaturalParticleLocation = ini.Get_Offset(Name(), "NaturalParticleLocation", NaturalParticleLocation);
		DamageParticleSystems = TGet_TypeList<ParticleSystemTypeClass>(ini, Name(), "DamageParticleSystems", DamageParticleSystems);
		DamageSmokeOffset = ini.Get_Offset(Name(), "DamageSmokeOffset", DamageSmokeOffset);
		IsNominal = ini.Get_Bool(Name(), "Nominal", IsNominal);
		IsCloakable = ini.Get_Bool(Name(), "Cloakable", IsCloakable);
		IsScanner = ini.Get_Bool(Name(), "Sensors", IsScanner);
		PipScale = ini.Get_PipScaleType(Name(), "PipScale", PipScale);
		PipWrap = std::clamp(ini.Get_Int(Name(), "PipWrap", PipWrap), 0, 100);
		SpecialPipIndex = ini.Get_Int(Name(), "SpecialPipIndex", SpecialPipIndex);
		if (ini.Is_Present(Name(), "MaxPips")) {
			MaxPips = PipStyle::Parse_Type_Max_Pips(ini.Get_Int(Name(), "MaxPips", -1));
		}
		Prerequisite = ini.Get_BuildingType_List(ini, IniName, "Prerequisite", Prerequisite);
		SightRange = ini.Get_Int(Name(), "Sight", SightRange);
		Level = ini.Get_Int(Name(), "TechLevel", Level);
		int maxspeed = ini.Get_Int(Name(), "Speed", -1);
		if (maxspeed != -1) {
			MaxSpeed = MPHType(_Scale_To_256(maxspeed));
		}
		int burrow = ini.Get_Int(Name(), "BurrowSpeed", -1);
		if (burrow != -1) {
			BurrowTravelSpeed = _Scale_To_256(burrow);
		}
		BurrowSpeedModifier = ini.Get_Float(Name(), "BurrowSpeedModifier", BurrowSpeedModifier);
		VeteranSight = ini.Get_Int(Name(), "VeteranSight", VeteranSight);
		EliteSight = ini.Get_Int(Name(), "EliteSight", EliteSight);
		Cost = ini.Get_Int(Name(), "Cost", Cost);
		if (&ini == RuleINI && !Rulesets::Is_Definitive() && (strcmp(Name(), "GAFSDF") == 0 || strcmp(Name(), "GAWALL") == 0 || strcmp(Name(), "NAWALL") == 0)) {
			Cost = 250;
		}
		MaxAmmo = ini.Get_Int(Name(), "Ammo", MaxAmmo);
		Reward = Points = ini.Get_Int(Name(), "Points", Points);
		Risk = ini.Get_Int(Name(), "ThreatPosed", Risk);
		Ownable = ini.Get_Owners(Name(), "Owner", Ownable);
		IsTrainable = ini.Get_Bool(Name(), "Trainable", IsTrainable);
		IsCrew = ini.Get_Bool(Name(), "Crewed", IsCrew);
		IsRepairable = ini.Get_Bool(Name(), "Repairable", IsRepairable);
		IsInvisible = ini.Get_Bool(Name(), "Invisible", IsInvisible);
		IsRadarVisible = ini.Get_Bool(Name(), "RadarVisible", IsRadarVisible);
		IsSelfHealing = ini.Get_Bool(Name(), "SelfHealing", IsSelfHealing);
		IsNoAutoFire = ini.Get_Bool(Name(), "NoAutoFire", IsNoAutoFire);
		ROT = ini.Get_Int(Name(), "ROT", ROT);
		MaxPassengers = ini.Get_Int(Name(), "Passengers", MaxPassengers);
		Size = ini.Get_Int(Name(), "Size", Size);
		SizeLimit = ini.Get_Int(Name(), "SizeLimit", SizeLimit);
		IsVehicleTransport = ini.Get_Bool(Name(), "IsVehicleTransport", IsVehicleTransport);
		EscortRange = AreaGuardEscort::Cells_To_Leptons(ini.Get_Int(Name(), "EscortRange", AreaGuardEscort::Leptons_To_Cells(EscortRange)));
		AbandonTargetEscortRange = AreaGuardEscort::Cells_To_Leptons(ini.Get_Int(Name(), "AbandonTargetEscortRange", AreaGuardEscort::Leptons_To_Cells(AbandonTargetEscortRange)));
		JumpjetTurnRate = ini.Get_Int(Name(), "JumpjetTurnRate", JumpjetTurnRate);
		JumpjetSpeed = ini.Get_Int(Name(), "JumpjetSpeed", JumpjetSpeed);
		JumpjetClimb = ini.Get_Float(Name(), "JumpjetClimb", JumpjetClimb);
		JumpjetCruiseHeight = ini.Get_Int(Name(), "JumpjetCruiseHeight", JumpjetCruiseHeight);
		JumpjetAcceleration = ini.Get_Float(Name(), "JumpjetAcceleration", JumpjetAcceleration);
		JumpjetWobblesPerSecond = ini.Get_Float(Name(), "JumpjetWobblesPerSecond", JumpjetWobblesPerSecond);
		JumpjetWobbleDeviation = ini.Get_Int(Name(), "JumpjetWobbleDeviation", JumpjetWobbleDeviation);
		JumpjetCloakDetectionRadius = ini.Get_Int(Name(), "JumpjetCloakDetectionRadius", JumpjetCloakDetectionRadius);
		IsJumpjetNoWobbles = ini.Get_Bool(Name(), "JumpjetNoWobbles", IsJumpjetNoWobbles);
		CrewCount = CrewCount::Sanitize(ini.Get_Int(Name(), "CrewCount", CrewCount));
		BuiltAt = TGet_TypeList<BuildingTypeClass>(ini, Name(), "BuiltAt", BuiltAt);
		BuildTimeMultiplier = BuildTimeMult::Sanitize(ini.Get_Float(Name(), "BuildTimeMultiplier", BuildTimeMultiplier));
		if (ini.Is_Present(Name(), "RequiredHouses")) {
			char house_buf[512];
			RequiredHouses.Clear();
			if (ini.Get_String(Name(), "RequiredHouses", "", house_buf, sizeof(house_buf)) > 0) {
				for (char * tok = strtok(house_buf, ","); tok != NULL; tok = strtok(NULL, ",")) {
					while (*tok == ' ' || *tok == '\t') tok++;
					char * end = tok + strlen(tok);
					while (end > tok && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
					HousesType const h = HouseTypeClass::From_Name(tok);
					if (h != HOUSE_NONE) {
						RequiredHouses.Add((int)h);
					}
				}
			}
		}
		if (ini.Is_Present(Name(), "ForbiddenHouses")) {
			char house_buf[512];
			ForbiddenHouses.Clear();
			if (ini.Get_String(Name(), "ForbiddenHouses", "", house_buf, sizeof(house_buf)) > 0) {
				for (char * tok = strtok(house_buf, ","); tok != NULL; tok = strtok(NULL, ",")) {
					while (*tok == ' ' || *tok == '\t') tok++;
					char * end = tok + strlen(tok);
					while (end > tok && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';
					HousesType const h = HouseTypeClass::From_Name(tok);
					if (h != HOUSE_NONE) {
						ForbiddenHouses.Add((int)h);
					}
				}
			}
		}
		FireAngle = ini.Get_Int(Name(), "FireAngle", FireAngle);
		DeployTime = ini.Get_Float(Name(), "DeployTime", DeployTime);
		IsDisableable = ini.Get_Bool(Name(), "Disableable", IsDisableable);
		IsToProtect = ini.Get_Bool(Name(), "ToProtect", IsToProtect);
		IsTiberiumHeal = ini.Get_Bool(Name(), "TiberiumHeal", IsTiberiumHeal);
		IsImmuneToVeins = ini.Get_Bool(Name(), "ImmuneToVeins", IsImmuneToVeins);
		IsAllowedToStartInMultiplayer = ini.Get_Bool(Name(), "AllowedToStartInMultiplayer", IsAllowedToStartInMultiplayer);
		IsTargetLaser = ini.Get_Bool(Name(), "TargetLaser", IsTargetLaser);
		IsHunterSeeker = ini.Get_Bool(Name(), "HunterSeeker", IsHunterSeeker);
		IsCrusher = ini.Get_Bool(Name(), "Crusher", IsCrusher);
		IsAutoCrush = ini.Get_Bool(Name(), "AutoCrush", IsAutoCrush);
		IsTiltsWhenCrushes = ini.Get_Bool(Name(), "TiltsWhenCrushes", IsTiltsWhenCrushes);
		IsAccelerates = ini.Get_Bool(Name(), "Accelerates", IsAccelerates);
		ZFudgeCliff = ini.Get_Int(Name(), "ZFudgeCliff", ZFudgeCliff);
		ZFudgeColumn = ini.Get_Int(Name(), "ZFudgeColumn", ZFudgeColumn);
		ZFudgeTunnel = ini.Get_Int(Name(), "ZFudgeTunnel", ZFudgeTunnel);
		ZFudgeBridge = ini.Get_Int(Name(), "ZFudgeBridge", ZFudgeBridge);
		IsOccupier = ini.Get_Bool(Name(), "Occupier", IsOccupier);
		OccupyWeapon = TGet_Class(ini, Name(), "OccupyWeapon", OccupyWeapon);
		EliteOccupyWeapon = TGet_Class(ini, Name(), "EliteOccupyWeapon", EliteOccupyWeapon);
		IsAssaulter = ini.Get_Bool(Name(), "Assaulter", IsAssaulter);
		IsSeesOverWalls = ini.Get_Bool(Name(), "SeesOverWalls", IsSeesOverWalls);
		IFVMode = (uint8_t)ini.Get_Int(Name(), "IFVMode", IFVMode);
		IsGunner = ini.Get_Bool(Name(), "Gunner", IsGunner);
		TurretCount = ini.Get_Int(Name(), "TurretCount", TurretCount);
		IsOpenTopped = ini.Get_Bool(Name(), "OpenTopped", IsOpenTopped);
		OpenToppedRangeBonus = ini.Get_Int(Name(), "OpenToppedRangeBonus", OpenToppedRangeBonus);
		IsAILegalTarget = ini.Get_Bool(Name(), "AILegalTarget", IsAILegalTarget);
		IsCanPassiveAcquire = ini.Get_Bool(Name(), "CanPassiveAcquire", IsCanPassiveAcquire);
		IsCanRetaliate = ini.Get_Bool(Name(), "CanRetaliate", IsCanRetaliate);
		IsDecloakToFire = ini.Get_Bool(Name(), "DecloakToFire", IsDecloakToFire);
		if (ini.Is_Present(Name(), "ImmuneToEMP")) {
			IsImmuneToEMP = ini.Get_Bool(Name(), "ImmuneToEMP", IsImmuneToEMP.value_or(false));
		}
		IsDontScore = ini.Get_Bool(Name(), "DontScore", IsDontScore);
		IsFilterFromBandBoxSelection = ini.Get_Bool(Name(), "FilterFromBandBoxSelection", IsFilterFromBandBoxSelection);
		IsOpportunityFire = ini.Get_Bool(Name(), "OpportunityFire", IsOpportunityFire);
		IsIronCurtainPriorityTarget = ini.Get_Bool(Name(), "IronCurtainPriorityTarget", IsIronCurtainPriorityTarget);
		IsSpawned = ini.Get_Bool(Name(), "Spawned", IsSpawned);
		if (ini.Is_Present(Name(), "CameoSortOrder")) {
			HasCameoSortOrder = true;
			CameoSortOrder = ini.Get_Int(Name(), "CameoSortOrder", CameoSortOrder);
		}
		Spawns = TGet_Class(ini, Name(), "Spawns", Spawns);
		SpawnsNumber = ini.Get_Int(Name(), "SpawnsNumber", SpawnsNumber);
		SpawnRegenRate = ini.Get_Int(Name(), "SpawnRegenRate", SpawnRegenRate);
		SpawnReloadRate = ini.Get_Int(Name(), "SpawnReloadRate", SpawnReloadRate);
		MaxRandomSpawnOffset = ini.Get_Int(Name(), "MaxRandomSpawnOffset", MaxRandomSpawnOffset);
		{
			SpawnManager::Config raw_spawn{};
			raw_spawn.HasSpawnType = (Spawns != NULL);
			raw_spawn.SpawnCount = SpawnsNumber;
			raw_spawn.RegenRate = SpawnRegenRate;
			raw_spawn.ReloadRate = SpawnReloadRate;
			raw_spawn.MaxRandomOffset = MaxRandomSpawnOffset;
			SpawnManager::ValidatedConfig const validated = SpawnManager::Validate_Config(raw_spawn);
			if (validated.WarnMissingType) {
				DebugString("Spawner warning [%s]: SpawnsNumber=%d without valid Spawns= aircraft type.\n", Name(), SpawnsNumber);
			}
			if (validated.WarnNonPositiveCount) {
				DebugString("Spawner warning [%s]: SpawnsNumber=%d must be positive.\n", Name(), SpawnsNumber);
			}
			if (validated.WarnCountClamped) {
				DebugString("Spawner warning [%s]: SpawnsNumber=%d clamped to %d.\n", Name(), SpawnsNumber, SpawnManager::MAX_SPAWN_COUNT);
			}
			if (validated.WarnBadRegen) {
				DebugString("Spawner warning [%s]: SpawnRegenRate=%d replaced with default %d.\n", Name(), SpawnRegenRate, SpawnManager::DEFAULT_SPAWN_REGEN_RATE);
			}
			if (validated.WarnBadReload) {
				DebugString("Spawner warning [%s]: SpawnReloadRate=%d replaced with default %d.\n", Name(), SpawnReloadRate, SpawnManager::DEFAULT_SPAWN_RELOAD_RATE);
			}
			if (validated.WarnNegativeOffset) {
				DebugString("Spawner warning [%s]: MaxRandomSpawnOffset=%d clamped to 0.\n", Name(), MaxRandomSpawnOffset);
			}
		}
		Soylent = ini.Get_Int(Name(), "Soylent", Soylent);
		CloakSound = ini.Get_VocType(Name(), "CloakSound", CloakSound);
		UncloakSound = ini.Get_VocType(Name(), "UncloakSound", UncloakSound);
		EnterTransportSound = ini.Get_VocType(Name(), "EnterTransportSound", EnterTransportSound);
		LeaveTransportSound = ini.Get_VocType(Name(), "LeaveTransportSound", LeaveTransportSound);
		VeteranAbilities = ini.Get_Abilities(Name(), "VeteranAbilities", VeteranAbilities);
		EliteAbilities = ini.Get_Abilities(Name(), "EliteAbilities", EliteAbilities);
		if (ini.Is_Present(Name(), "VeteranBonuses")) {
			VeteranBonuses = ini.Get_Abilities(Name(), "VeteranBonuses", AbilityFlagsType());
			IsVeteranBonusesSet = true;
		}
		if (ini.Is_Present(Name(), "EliteBonuses")) {
			EliteBonuses = ini.Get_Abilities(Name(), "EliteBonuses", AbilityFlagsType());
			IsEliteBonusesSet = true;
		}
		MyEffectivenessCoefficient = ini.Get_Float(Name(), "MyEffectivenessCoefficient", MyEffectivenessCoefficient == 0 ? Rule->MyEffectivenessCoefficientDefault : MyEffectivenessCoefficient);
		TargetEffectivenessCoefficient = ini.Get_Float(Name(), "TargetEffectivenessCoefficient", TargetEffectivenessCoefficient == 0 ? Rule->TargetEffectivenessCoefficientDefault : TargetEffectivenessCoefficient);
		TargetSpecialThreatCoefficient = ini.Get_Float(Name(), "TargetSpecialThreatCoefficient", TargetSpecialThreatCoefficient == 0 ? Rule->TargetSpecialThreatCoefficientDefault : TargetSpecialThreatCoefficient);
		TargetStrengthCoefficient = ini.Get_Float(Name(), "TargetStrengthCoefficient", TargetStrengthCoefficient == 0 ? Rule->TargetStrengthCoefficientDefault : TargetStrengthCoefficient);
		TargetDistanceCoefficient = ini.Get_Float(Name(), "TargetDistanceCoefficient", TargetDistanceCoefficient == 0 ? Rule->TargetDistanceCoefficientDefault : TargetDistanceCoefficient);
		SpecialThreatValue = ini.Get_Float(Name(), "SpecialThreatValue", SpecialThreatValue);

		IsLeader = false;
		if (Weapons[0].Weapon != NULL && Weapons[0].Weapon->Attack > 0) {
			IsLeader = true;
		}

		char filename[512];
		_makepath(filename, NULL, NULL, Graphic_Name(), ".SHP");
		/*
		**	Loose-file fallback (MFCD::Retrieve only sees cached mixfiles): the Chem Spray
		**	trooper's WEEDGUY.SHP is a loose file and was drawing as nothing. Buildings keep the
		**	mixfile-only lookup because their art can be released as demand loaded.
		*/
		ImageData = (What_Am_I() == RTTI_BUILDINGTYPE) ? MFCD::Retrieve(filename) : MFCD::Retrieve_Or_Loose(filename);

		FireAngle = ArtINI.Get_Angle(Graphic_Name(), "FireAngle", FireAngle);
		TurretOffset = ArtINI.Get_Int(Graphic_Name(), "TurretOffset", TurretOffset);
		Rotation = ArtINI.Get_Int(Graphic_Name(), "RotCount", Rotation);
		IsRemappable = ArtINI.Get_Bool(Graphic_Name(), "Remapable", IsRemappable);
		IsRegulated = ArtINI.Get_Bool(Graphic_Name(), "Normalized", IsRegulated);
		IsVisibleLoad = ArtINI.Get_Bool(Graphic_Name(), "VisibleLoad", IsVisibleLoad);
		ShadowIndex = ArtINI.Get_Int(Graphic_Name(), "ShadowIndex", ShadowIndex);

		TStringID<24> cameo;
		if (ArtINI.Get_String(Graphic_Name(), "Cameo", "", cameo) > 0) {
			CameoFilename = cameo;
			_makepath(filename, NULL, NULL, CameoFilename, ".SHP");
			CameoData = Retrieve_Cameo(filename);
		}
		if (CameoData == NULL) {
			CameoData = (ShapeSet const *)MFCD::Retrieve("XXICON.SHP");
		}

		Weapons[0].FireFLH = ArtINI.Get_Point(Graphic_Name(), "PrimaryFireFLH", Weapons[0].FireFLH);
		Weapons[0].BarrelLength = ArtINI.Get_Int(Graphic_Name(), "PBarrelLength", Weapons[0].BarrelLength);
		Weapons[0].BarrelThickness = ArtINI.Get_Int(Graphic_Name(), "PBarrelThickness", Weapons[0].BarrelThickness);
		Weapons[1].FireFLH = ArtINI.Get_Point(Graphic_Name(), "SecondaryFireFLH", Weapons[1].FireFLH);
		Weapons[1].BarrelLength = ArtINI.Get_Int(Graphic_Name(), "SBarrelLength", Weapons[1].BarrelLength);
		Weapons[1].BarrelThickness = ArtINI.Get_Int(Graphic_Name(), "SBarrelThickness", Weapons[1].BarrelThickness);
		Weapons[2].FireFLH = ArtINI.Get_Point(Graphic_Name(), "PrimaryFireFLH", Weapons[2].FireFLH);
		Weapons[2].BarrelLength = ArtINI.Get_Int(Graphic_Name(), "PBarrelLength", Weapons[2].BarrelLength);
		Weapons[2].BarrelThickness = ArtINI.Get_Int(Graphic_Name(), "PBarrelThickness", Weapons[2].BarrelThickness);
		Weapons[3].FireFLH = ArtINI.Get_Point(Graphic_Name(), "TertiaryFireFLH", Weapons[3].FireFLH);
		Weapons[3].BarrelLength = ArtINI.Get_Int(Graphic_Name(), "TBarrelLength", Weapons[3].BarrelLength);
		Weapons[3].BarrelThickness = ArtINI.Get_Int(Graphic_Name(), "TBarrelThickness", Weapons[3].BarrelThickness);
		SecondSpawnOffset = ArtINI.Get_Point(Graphic_Name(), "SecondSpawnOffset", SecondSpawnOffset);

		TurretNotExportedOnGround = ArtINI.Get_Bool(Graphic_Name(), "TurretNotExportedOnGround", TurretNotExportedOnGround);
		IdleRate = ArtINI.Get_Int(Graphic_Name(), "IdleRate", IdleRate);
		if (ArtINI.Is_Present(Graphic_Name(), "WalkRate")) {
			WalkRate = WalkRateLogic::Apply_Art_Override(WalkRate, true, ArtINI.Get_Int(Graphic_Name(), "WalkRate", WalkRate));
		}

		/*
		**	Check to see what zone this object should recognize.
		*/
		if (ini.Is_Present(Name(), "MovementZone")) {
			IsMZoneExplicit = true;
		}
		MZone = ini.Get_MZoneType(Name(), "MovementZone", MZone);
		if (!IsMZoneExplicit && Locomotor == CLSID_ShipLocomotion) {
			MZone = MZONE_WATER;
		}
		IsSubterranean = MZone == MZONE_SUBTERANNEAN;

		if (RTTI == RTTI_UNITTYPE || RTTI == RTTI_INFANTRYTYPE) {
			if (ini.Is_Present(Name(), "Habitat")) {
				int unknown = 0;
				Habitat::Terms const old = HabitatTerms;
				HabitatTerms = Habitat::Parse(ini.Get_String(Name(), "Habitat", "").c_str(), &unknown);
				HabitatTerms.Range = old.Range;
				HabitatTerms.IsStormOnly = old.IsStormOnly;
				if (unknown > 0) {
					DebugString("[%s] Habitat= names %d unknown kinds\n", Name(), unknown);
				}
			}
			HabitatTerms.Range = Habitat::Clamp_Range(ini.Get_Int(Name(), "HabitatRange", HabitatTerms.Range));
			HabitatTerms.IsStormOnly = ini.Get_Bool(Name(), "HabitatStorm", HabitatTerms.IsStormOnly);
			if (HabitatTerms.IsLocked) {
				// What the animal does and how many of it the director places (wildrules.h).
				if (ini.Is_Present(Name(), "WildBehavior")) {
					WildTraits.Behavior = WildRules::Parse_Behavior(ini.Get_String(Name(), "WildBehavior", "").c_str());
				}
				if (ini.Is_Present(Name(), "WildHunts")) {
					WildTraits.IsWaterHunter = Habitat::Same_Word(ini.Get_String(Name(), "WildHunts", "").c_str(), "WaterVehicles");
				}
				WildTraits.Sense = std::clamp(ini.Get_Int(Name(), "WildSense", WildTraits.Sense), 0, 15);
				WildTraits.Quiet = std::clamp(ini.Get_Int(Name(), "WildQuiet", WildTraits.Quiet), 0, 600);
				WildTraits.Slow = std::clamp(ini.Get_Int(Name(), "WildSlow", WildTraits.Slow), 0, 100);
				WildTraits.SlowTime = std::clamp(ini.Get_Int(Name(), "WildSlowTime", WildTraits.SlowTime), 0, 60);
				WildTraits.Heal = std::clamp(ini.Get_Int(Name(), "WildHeal", WildTraits.Heal), 0, 1000);
				WildTraits.Flee = std::clamp(ini.Get_Int(Name(), "WildFlee", WildTraits.Flee), 0, 100);
				WildTraits.GrowAge = std::clamp(ini.Get_Int(Name(), "WildGrowAge", WildTraits.GrowAge), 0, 1000);
				WildTraits.GrowMax = std::clamp(ini.Get_Int(Name(), "WildGrowMax", WildTraits.GrowMax), 0, 100);
				WildTraits.GasPuffs = std::clamp(ini.Get_Int(Name(), "WildGas", WildTraits.GasPuffs), 0, 20);
				WildTraits.SeedChance = std::clamp(ini.Get_Int(Name(), "WildSeedChance", WildTraits.SeedChance), 0, 100);
				WildTraits.RodRange = std::clamp(ini.Get_Int(Name(), "WildRodRange", WildTraits.RodRange), 0, 30);
				WildTraits.RodStrikes = std::clamp(ini.Get_Int(Name(), "WildRodStrikes", WildTraits.RodStrikes), 0, 100);
				WildTraits.Height = std::clamp(ini.Get_Int(Name(), "WildHeight", WildTraits.Height), 0, 1000);
				WildTraits.Max = std::clamp(ini.Get_Int(Name(), "WildlifeMax", WildTraits.Max), 0, (int)WildRules::MAX_ANIMALS);
				WildTraits.CellsPer = std::clamp(ini.Get_Int(Name(), "WildlifeCells", WildTraits.CellsPer), 0, 100000);
				if (ini.Is_Present(Name(), "WildGrowsInto")) {
					WildTraits.GrowsInto = (int)UnitTypeClass::From_Name(ini.Get_String(Name(), "WildGrowsInto", "").c_str());
				}
				if (ini.Is_Present(Name(), "WildlifePack")) {
					int low = 1;
					int high = 1;
					int const read = sscanf(ini.Get_String(Name(), "WildlifePack", "").c_str(), "%d,%d", &low, &high);
					WildTraits.PackLow = std::clamp(low, 1, WildRules::MAX_ANIMALS);
					WildTraits.PackHigh = std::clamp(read < 2 ? WildTraits.PackLow : high, WildTraits.PackLow, WildRules::MAX_ANIMALS);
				}
			}
		}

		VoxelLibrary const * const old_models[] = {Voxel.VoxLib, AuxVoxel.VoxLib, AuxVoxel2.VoxLib};
		if (IsVoxel) {
			Fetch_Voxel_Image();
		} else if (IsTurretEquipped) {
			Fetch_Aux_Voxel_Image();
		}
		VoxelAnimTypeClass::Follow_Source(*this, old_models);

		if (Voxel.VoxLib != NULL && !Voxel.VoxLib->Load_Failed()) {
			VoxelCenterY = Voxel.VoxLib->Get_Layer_Info(0, 0).YSize * 0.5f + 0.5;
			VoxelCenterX = Voxel.VoxLib->Get_Layer_Info(0, 0).XSize * 0.5f;
		} else if (IsVoxel) {
			float cx = 0.0f;
			float cy = 0.0f;
			if (VoxMeta::Resolve_Center(false, 0.0f, 0.0f, VoxMeta::Global().Find(Graphic_Name()), cx, cy)) {
				VoxelCenterX = cx;
				VoxelCenterY = cy;
			}
		}

		CanShakeScreen = ini.Get_Bool(Name(), "CanShakeScreen", CanShakeScreen);
		ShakeScreenMinX = ini.Get_Int(Name(), "ShakeScreenMinX", ShakeScreenMinX);
		ShakeScreenMaxX = ini.Get_Int(Name(), "ShakeScreenMaxX", ShakeScreenMaxX);
		ShakeScreenMinY = ini.Get_Int(Name(), "ShakeScreenMinY", ShakeScreenMinY);
		ShakeScreenMaxY = ini.Get_Int(Name(), "ShakeScreenMaxY", ShakeScreenMaxY);
		DestructionShake::Normalize_Bounds(ShakeScreenMinX, ShakeScreenMaxX);
		DestructionShake::Normalize_Bounds(ShakeScreenMinY, ShakeScreenMaxY);

		return(true);
	}
	return(false);
}


/// <summary>
/// Determines if this object type may legally be placed at the specified location.
/// Every square of the object's foundation is examined for obstacles -- buildings are
/// weighed against the house's own build restrictions, everything else merely has to fit.
/// A building that paves what it covers is more forgiving, since it only needs one square
/// of the foundation to be free.
/// </summary>
/// <param name="pos">The cell to anchor the object's foundation at.</param>
/// <param name="house">The house that wishes to do the placing.</param>
/// <returns>bool; May the object be placed at this location?</returns>
bool TechnoTypeClass::Legal_Placement(Cell const & pos, HouseClass * house) const
{
	if (pos == CELL_NONE) return(0);

	/*
	**	Normal buildings must check to see that every foundation square is free of
	**	obstacles. If this check passes for all foundation squares, only then does the
	**	routine return that it is legal to place.
	*/
	Cell const * offset = Occupy_List(true);
	bool build = (RTTI == RTTI_BUILDINGTYPE);
	bool any_blocked = false;
	bool any_clear = false;

	BuildingTypeClass * bptr = (BuildingTypeClass *)this;

	while (offset != NULL && *offset != REFRESH_EOL) {
		Cell cell = pos + *offset++;

		if (build) {
			if (!Map[cell].Is_Clear_To_Build(bptr->Speed, bptr, house)
					&& !(bptr->ToTile != NULL && PavePlan::Under_Ok(house, bptr, Map[cell]))) {
				any_blocked = true;
			} else {
				any_clear = true;
			}
		} else {
			if (!Map[cell].Is_Clear_To_Move(Speed, false, false)) {
				any_blocked = true;
			} else {
				any_clear = true;
			}
		}
	}

	if (build && bptr->ToTile != NULL) {
		return(any_clear);
	}
	return(any_blocked == 0);
}


/// <summary>
/// Fetches the number of pips this object type displays.
/// The pip scale assigned in the rules decides both what the pips stand for -- ammo,
/// passengers, tiberium, power or charge -- and how many of them there can be.
/// </summary>
/// <returns>Returns with the maximum pip count, or zero if this object type shows none.</returns>
int TechnoTypeClass::Max_Pips(void) const
{
	if (Spawns != NULL && SpawnsNumber > 0 && MaxPips < 0 && PipScale == PIPSCALE_NONE && MaxPassengers == 0) {
		return(std::min(SpawnsNumber, SpawnManager::MAX_SPAWN_COUNT));
	}
	PipStyle::GlobalMaxPips const & global = (Rule != nullptr) ? Rule->MaxPips : PipStyle::DEFAULT_GLOBAL_MAX_PIPS;
	return(PipStyle::Resolve_Techno_Max_Pips(PipScale, MaxPips, global, MaxAmmo, MaxPassengers, PipWrap));
}


void TechnoTypeClass::Read_Local_Pips(CCINIClass const & ini)
{
	if (ini.Is_Present(Name())) {
		SpecialPipIndex = ini.Get_Int(Name(), "SpecialPipIndex", SpecialPipIndex);
		if (ini.Is_Present(Name(), "MaxPips")) {
			MaxPips = PipStyle::Parse_Type_Max_Pips(ini.Get_Int(Name(), "MaxPips", -1));
		}
	}
}


void TechnoTypeClass::Read_Local_Idle_Rules(CCINIClass const & ini)
{
	if (ini.Is_Present(Name())) {
		IdleRate = ini.Get_Int(Name(), "IdleRate", IdleRate);
	}
}


void TechnoTypeClass::Read_Local_Idle_Art(CCINIClass const & art_ini)
{
	if (art_ini.Is_Present(Graphic_Name())) {
		IdleRate = art_ini.Get_Int(Graphic_Name(), "IdleRate", IdleRate);
	}
}


void TechnoTypeClass::Read_Local_Band_Filter(CCINIClass const & ini)
{
	if (ini.Is_Present(Name())) {
	}
}


// Does this weapon's shot fly the straight line from muzzle to target over this flat distance, and so stop where
// ShotLine::Line_Blocked says? A rate of turn above 1 lets a homing projectile climb over the ground beyond three
// cells (six for a very high one), and always for an airburst one (Projectile_Motion).
static bool Straight_Shot_Is_Tested(WeaponTypeClass const * weapon, int flat)
{
	if (weapon->IsRailgun) {
		return(true);
	}
	BulletTypeClass const * bullet = weapon->Bullet;
	if (bullet == NULL || bullet->ROT <= 0 || bullet->IsInvisible || bullet->IsArcing || bullet->IsDropping) {
		return(false);
	}
	if (bullet->ROT == 1) {
		return(true);
	}
	return(!bullet->IsAirburst && flat <= (bullet->IsVeryHigh ? 6 : 3) * CELL_LEPTON);
}


/***********************************************************************************************
 * TechnoClass::In_Range -- Determines if specified target is within weapon range.             *
 *                                                                                             *
 *    This routine is used to compare the distance to the specified target with the range      *
 *    of the weapon. If the target is outside of weapon range, then false is returned.         *
 *                                                                                             *
 * INPUT:   target   -- The target to check if it is within weapon range.                      *
 *                                                                                             *
 *          which    -- Which weapon to use in determining range. 0=primary, 1=secondary.      *
 *                                                                                             *
 * OUTPUT:  bool; Is the specified target within weapon range?                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/14/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoTypeClass::In_Range(Coord const & coord, AbstractClass * target, WeaponTypeClass * weapon) const
{
//	//assert(IsActive);

	bool is_within_ground_firing_angle;

	if (target != NULL && weapon != NULL) {
		int range = weapon->Range - CELL_LEPTON / 3;
		Coord tcoord = target->Center_Coord();
		int minrange = weapon->MinimumRange;

		if (minrange && (coord - tcoord).Length() < minrange) {
			return(false);
		}

		if (weapon->Bullet != NULL && weapon->Bullet->IsArcing) {
			int dist = (Point2D(coord) - Point2D(tcoord)).Length();
			int height = tcoord.Z - coord.Z;
			double gravity = weapon->Bullet->IsFloater ? Get_Floater_Gravity() : Rule->Gravity;
			if (!Is_Projectile_Trajectory_Valid(weapon->MaxSpeed, dist, height, gravity) || (Map[tcoord].IsUnderBridge && tcoord.Z - coord.Z >= 3 * LEVEL_LEPTON_H)) {
				return(false);
			}
			Coord dist2d = Coord(coord.X - tcoord.X, coord.Y - tcoord.Y, 0);
			is_within_ground_firing_angle = coord.Z - tcoord.Z < dist2d.Length();
		} else {

			BuildingClass const * building = target->As_BuildingClass();
			if (building != NULL) {
				range += ((building->Class->Width() + building->Class->Height()) * (CELL_LEPTON_W / 4));
			}

			int cdist;
			if (RTTI != RTTI_AIRCRAFTTYPE) {
				cdist = (coord - tcoord).Length();
			} else {
				cdist = (Coord(Point2D(coord) - Point2D(tcoord), 0)).Length();
			}

			if (cdist > range) {
				return(false);
			}

			if (Map[coord].IsUnderBridge) {
				int height = BRIDGE_LEPTON_HEIGHT + Map.Get_Height_GL(coord);
				if (coord.Z < height && tcoord.Z >= height) {
					return(false);
				}
			}

			/*
			 * A ground weapon cannot hit a target that is too high above it -- the
			 * target must be no higher than the horizontal distance to it.
			 */
			Coord coord1 = coord;
			Coord coord2 = tcoord;
			if (weapon->Bullet != NULL && !weapon->Bullet->IsAntiAircraft) {
				Point2D dist2d = Point2D(coord1 - coord2);
				if (tcoord.Z - coord.Z >= dist2d.Length()) {
					return(false);
				}
			}

			/*
			 * A stream weapon (flame, chemical spray) fires a jet that dies the moment the
			 * ground rises in front of it. From the foot of a cliff or ridge it cannot reach
			 * what stands above, so the target counts as out of range from there and the
			 * attacker looks for ground the jet can cross. The line runs from the muzzle to
			 * the target; it is blocked where the ground along it climbs above the line.
			 * StreamNeedsClearGround switches it on; the original has no such test.
			 */
			if (Rule->StreamNeedsClearGround && weapon->UseFireParticles && weapon->Bullet != NULL && !weapon->Bullet->IsAntiAircraft && !target->In_Air()) {
				/*
				 * The jet leaves the nozzle about 60 leptons up and only dies on ground a full
				 * height level above its line, so a slope below a crest does not block it.
				 */
				int const muzzle_height = 60;
				int const clearance = LEVEL_LEPTON_H;
				int const start_z = coord1.Z + muzzle_height;
				Point2D flat = Point2D(coord2 - coord1);
				int const flat_length = flat.Length();
				int const steps = flat_length / (CELL_LEPTON / 2);
				for (int step = 1; step < steps; step++) {
					Coord sample;
					sample.X = coord1.X + (int)((long long)(coord2.X - coord1.X) * step / steps);
					sample.Y = coord1.Y + (int)((long long)(coord2.Y - coord1.Y) * step / steps);
					sample.Z = start_z + (int)((long long)(coord2.Z - start_z) * step / steps);
					if (!Map.In_Radar(sample.As_Cell())) {
						break;
					}
					if (Map.Get_Height_GL(sample) > sample.Z + clearance) {
						return(false);
					}
				}
			}

			/*
			 * A railgun beam, and a homing projectile on its direct leg, stop on ground that rises above both ends
			 * of the shot (shotline.h). Behind such a ridge the target counts as out of range, so the attacker moves
			 * to a clear shot instead of firing into the rock.
			 */
			if (RTTI != RTTI_AIRCRAFTTYPE && !target->In_Air() && Straight_Shot_Is_Tested(weapon, Point2D(coord1 - coord2).Length())) {
				auto ground = [](int x, int y) {
					Coord const point(x, y, 0);
					return(Map.In_Radar(point.As_Cell()) ? Map.Get_Height_GL(point) : INT_MIN);
				};
				if (ShotLine::Line_Blocked(coord1.X, coord1.Y, coord1.Z, coord2.X, coord2.Y, coord2.Z, LEVEL_LEPTON_H, CELL_LEPTON / 2, ground)) {
					return(false);
				}
			}

			Point2D dist2d = Point2D(coord1 - coord2);
			is_within_ground_firing_angle = coord.Z - tcoord.Z < dist2d.Length();
		}

		if (!is_within_ground_firing_angle) {
			int hoffset = Map[coord].IsUnderBridge ? BRIDGE_LEPTON_HEIGHT : 0;
			if (coord.Z <= hoffset + Map.Get_Height_GL(coord)) {
				return(false);
			}
		}
		return(true);
	}

	return(false);
}


/// <summary>
/// Re-attaches the artwork this techno type names.
/// Artwork is never written to a save game, so the shape and the sidebar cameo are
/// re-fetched from the mix files once the members have been read.
/// </summary>
void TechnoTypeClass::Reload_Cameo(void)
{
	char buffer[256];
	char fname[_MAX_PATH];

	ArtINI.Get_String((const char *)GraphicName, "Cameo", "XXICON", buffer, sizeof(buffer));
	if (stricmp(buffer, "XXICON") == 0) {
		ArtINI.Get_String((const char *)IniName, "Cameo", "XXICON", buffer, sizeof(buffer));
	}
	if (stricmp(buffer, "XXICON") == 0 && !CameoFilename.empty()) {
		_makepath(fname, NULL, NULL, (const char *)CameoFilename, ".SHP");
	} else {
		_makepath(fname, NULL, NULL, buffer, ".SHP");
	}
	CameoData = Retrieve_Cameo(fname);
	if (CameoData == NULL) {
		CameoData = (ShapeSet const *)MFCD::Retrieve("XXICON.SHP");
	}
}


void TechnoTypeClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	char fname[_MAX_PATH];

	_makepath(fname, NULL, NULL, (const char *)GraphicName, ".SHP");
	ImageData = (What_Am_I() == RTTI_BUILDINGTYPE) ? MFCD::Retrieve(fname) : MFCD::Retrieve_Or_Loose(fname);
	Reload_Cameo();
}


/// <summary>
/// Lists the members every techno type carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void TechnoTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(CollateralDamageCoefficient);
	stream.Serialize(Unused1);
	stream.Serialize(WalkRate);
	stream.Serialize(VeteranAbilities);
	stream.Serialize(EliteAbilities);
	stream.Serialize(SpecialThreatValue);
	stream.Serialize(MyEffectivenessCoefficient);
	stream.Serialize(TargetEffectivenessCoefficient);
	stream.Serialize(TargetSpecialThreatCoefficient);
	stream.Serialize(TargetStrengthCoefficient);
	stream.Serialize(TargetDistanceCoefficient);
	stream.Serialize(ThreatAvoidanceCoefficient);
	stream.Serialize(SlowdownDistance);
	stream.Serialize(DeaccelerationFactor);
	stream.Serialize(AccelerationFactor);
	stream.Serialize(CloakingSpeed);
	stream.Serialize(DebrisTypes);
	stream.Serialize(DebrisMaximums);

	/*
	 * A class identifier is a plain sixteen byte value from the Windows SDK with no member
	 * of its own to describe, so it travels as its raw image.
	 */
	CLSID locomotor = Locomotor;
	stream.Serialize_Bytes(&locomotor, sizeof(locomotor));
	if (stream.Is_Loading()) {
		Locomotor = Own_Locomotor(*this, locomotor, Locomotor);
	}

	stream.Serialize(VoxelCenterY);
	stream.Serialize(VoxelCenterX);
	stream.Serialize(Weight);
	stream.Serialize(PhysicalSize);
	stream.Serialize(InitialMission);
	stream.Serialize(RollAngle);
	stream.Serialize(PitchSpeed);
	stream.Serialize(PitchAngle);
	stream.Serialize(BuildLimit);
	stream.Serialize(Category);
	stream.Serialize(Unused2);
	stream.Serialize(DeployTime);
	stream.Serialize(FireAngle);
	stream.Serialize(PipScale);
	stream.Serialize(Dock);
	stream.Serialize(DeploysInto);
	stream.Serialize(UndeploysInto);
	stream.Serialize(VoiceSelect);
	stream.Serialize(VoiceMove);
	stream.Serialize(VoiceAttack);
	stream.Serialize(VoiceDie);
	stream.Serialize(VoiceFeedback);
	stream.Serialize(AuxSound1);
	stream.Serialize(AuxSound2);
	stream.Serialize(MZone);
	stream.Serialize(ThreatRange);
	stream.Serialize(MaxDebris);
	stream.Serialize(MaxPassengers);
	stream.Serialize(SightRange);
	stream.Serialize(Cost);
	stream.Serialize(FlightLevel);
	stream.Serialize(Level);
	stream.Serialize(Prerequisite);
	stream.Serialize(Risk);
	stream.Serialize(Reward);
	stream.Serialize(MaxSpeed);
	stream.Serialize(Speed);
	stream.Serialize(MaxAmmo);
	stream.Serialize(Ownable);
	stream.Serialize(IsAllowedToStartInMultiplayer);
	stream.Serialize(CameoFilename);
	// CameoData -- artwork, fetched from the mix files again as this loads.
	stream.Serialize(Rotation);
	stream.Serialize(ROT);
	stream.Serialize(TurretOffset);
	stream.Serialize(Points);
	stream.Serialize(Explosion);
	stream.Serialize(NaturalParticleSystem);
	stream.Serialize(NaturalParticleLocation);
	stream.Serialize(DamageParticleSystems);
	stream.Serialize(DamageSmokeOffset);
	stream.Serialize(ShadowIndex);
	stream.Serialize(Capacity);
	stream.Serialize(TurretNotExportedOnGround);
	// Saves before the tertiary slot carry three weapon slots.
	for (int index = 0; index < WEAPON_SLOT_COUNT; index++) {
		if (index != TertiaryWeapon::Slot || stream.Version() >= SaveStamps::Tertiary_Weapon) {
			stream.Serialize(Weapons[index]);
		}
	}
	if (stream.Version() >= SaveStamps::Tertiary_Weapon) {
		stream.Serialize(IsTertiaryIndependent);
		stream.Serialize(TertiaryArc);
	} else if (stream.Is_Loading()) {
		IsTertiaryIndependent = false;
		TertiaryArc = 360;
	}
	stream.Serialize(IsTypeImmune);
	stream.Serialize(IsDetectDisguise);
	stream.Serialize(IsMoveToShroud);
	stream.Serialize(IsTrainable);
	stream.Serialize(IsDamageSparks);
	stream.Serialize(IsTargetLaser);
	stream.Serialize(IsImmuneToVeins);
	stream.Serialize(IsTiberiumHeal);
	stream.Serialize(IsCloakStop);
	stream.Serialize(IsTrain);
	stream.Serialize(IsDropship);
	stream.Serialize(IsToProtect);
	stream.Serialize(IsDisableable);
	stream.Serialize(IsUnbuildable);
	stream.Serialize(IsDoubleOwned);
	stream.Serialize(IsInvisible);
	stream.Serialize(IsRadarVisible);
	stream.Serialize(IsLeader);
	stream.Serialize(IsScanner);
	stream.Serialize(IsNominal);
	stream.Serialize(IsTurretEquipped);
	stream.Serialize(IsRepairable);
	stream.Serialize(IsCrew);
	stream.Serialize(IsRemappable);
	stream.Serialize(IsCloakable);
	stream.Serialize(IsSelfHealing);
	stream.Serialize(IsExploding);
	stream.Serialize(IsNoAutoFire);
	stream.Serialize(IsRadarEquipped);
	stream.Serialize(IsRegulated);
	stream.Serialize(IsManualReload);
	stream.Serialize(IsVisibleLoad);
	stream.Serialize(IsLightningRod);
	stream.Serialize(IsHunterSeeker);
	stream.Serialize(IsCrusher);
	stream.Serialize(IsTiltsWhenCrushes);
	stream.Serialize(IsSubterranean);
	stream.Serialize(IsAutoCrush);
	stream.Serialize(IsAccelerates);
	stream.Serialize(ZFudgeCliff);
	stream.Serialize(ZFudgeColumn);
	stream.Serialize(ZFudgeTunnel);
	stream.Serialize(ZFudgeBridge);
	if (stream.Version() >= 0x000235) {
		stream.Serialize(IsAILegalTarget);
		stream.Serialize(IsCanPassiveAcquire);
		stream.Serialize(IsCanRetaliate);
		stream.Serialize(IsDecloakToFire);
		if (stream.Is_Loading() && stream.Version() < SaveStamps::Immunity_Tristate) {
			bool flag = false;
			stream.Serialize(flag);
			IsImmuneToEMP = EMPImmunity::From_Legacy_Flag(flag);
		} else {
			stream.Serialize(IsImmuneToEMP);
		}
		stream.Serialize(IsDontScore);
		stream.Serialize(Soylent);
		stream.Serialize(CloakSound);
		stream.Serialize(UncloakSound);
		stream.Serialize(EnterTransportSound);
		stream.Serialize(LeaveTransportSound);
	}
	if (stream.Version() >= SaveStamps::Wave_2000) {
		stream.Serialize(PipWrap);
		stream.Serialize(IsSpawned);
		stream.Serialize(CanShakeScreen);
		stream.Serialize(ShakeScreenMinX);
		stream.Serialize(ShakeScreenMaxX);
		stream.Serialize(ShakeScreenMinY);
		stream.Serialize(ShakeScreenMaxY);
		if (stream.Is_Loading()) {
			DestructionShake::Normalize_Bounds(ShakeScreenMinX, ShakeScreenMaxX);
			DestructionShake::Normalize_Bounds(ShakeScreenMinY, ShakeScreenMaxY);
		}
	} else if (stream.Is_Loading()) {
		PipWrap = 0;
		IsSpawned = false;
		CanShakeScreen = true;
		ShakeScreenMinX = DestructionShake::DEFAULT_MIN_X;
		ShakeScreenMaxX = DestructionShake::DEFAULT_MAX_X;
		ShakeScreenMinY = DestructionShake::DEFAULT_MIN_Y;
		ShakeScreenMaxY = DestructionShake::DEFAULT_MAX_Y;
	}
	if (stream.Version() >= SaveStamps::Combat_And_Trigger_Refinements) {
		stream.Serialize(IsOpportunityFire);
	} else if (stream.Is_Loading()) {
		IsOpportunityFire = false;
	}
	if (stream.Version() >= SaveStamps::IronCurtain_Side_Ambient_And_RunId) {
		stream.Serialize(IsIronCurtainPriorityTarget);
	} else if (stream.Is_Loading()) {
		IsIronCurtainPriorityTarget = false;
	}
	if (stream.Version() >= SaveStamps::Aircraft_Spawner_Lifecycle) {
		stream.Serialize(Spawns);
		stream.Serialize(SpawnsNumber);
		stream.Serialize(SpawnRegenRate);
		stream.Serialize(SpawnReloadRate);
		stream.Serialize(MaxRandomSpawnOffset);
	} else if (stream.Is_Loading()) {
		Spawns = NULL;
		SpawnsNumber = 0;
		SpawnRegenRate = SpawnManager::DEFAULT_SPAWN_REGEN_RATE;
		SpawnReloadRate = SpawnManager::DEFAULT_SPAWN_RELOAD_RATE;
		MaxRandomSpawnOffset = 0;
	}
	if (stream.Version() >= SaveStamps::Rocket_Spawner_And_Reveal) {
		stream.Serialize(SecondSpawnOffset.X);
		stream.Serialize(SecondSpawnOffset.Y);
		stream.Serialize(SecondSpawnOffset.Z);
	} else if (stream.Is_Loading()) {
		SecondSpawnOffset = Point3D(0, 0, 0);
	}
	if (stream.Version() >= SaveStamps::AllyBuild_Sort_And_Silo_Phases) {
		stream.Serialize(HasCameoSortOrder);
		stream.Serialize(CameoSortOrder);
	} else if (stream.Is_Loading()) {
		HasCameoSortOrder = false;
		CameoSortOrder = 0;
	}
	if (stream.Version() >= SaveStamps::Issue_Keys) {
		stream.Serialize(VoiceCapture);
		stream.Serialize(VoiceEnter);
		stream.Serialize(VoiceDeploy);
		stream.Serialize(VoiceHarvest);
		stream.Serialize(BurrowTravelSpeed);
		stream.Serialize(BurrowSpeedModifier);
	}
	if (stream.Version() >= SaveStamps::Parity3_Keys) {
		stream.Serialize(VeteranSight);
		stream.Serialize(EliteSight);
	}
	if (stream.Version() >= SaveStamps::Passenger_Size) {
		stream.Serialize(Size);
		stream.Serialize(SizeLimit);
		stream.Serialize(IsVehicleTransport);
	} else if (stream.Is_Loading()) {
		Size = 1;
		SizeLimit = 1;
		IsVehicleTransport = false;
	}
	if (stream.Version() >= SaveStamps::Band_Box_Filter) {
		stream.Serialize(IsFilterFromBandBoxSelection);
	} else if (stream.Is_Loading()) {
		IsFilterFromBandBoxSelection = false;
	}
	if (stream.Version() >= SaveStamps::Unit_And_Economy_Options) {
		stream.Serialize(EscortRange);
		stream.Serialize(AbandonTargetEscortRange);
		stream.Serialize(JumpjetTurnRate);
		stream.Serialize(JumpjetSpeed);
		stream.Serialize(JumpjetClimb);
		stream.Serialize(JumpjetCruiseHeight);
		stream.Serialize(JumpjetAcceleration);
		stream.Serialize(JumpjetWobblesPerSecond);
		stream.Serialize(JumpjetWobbleDeviation);
		stream.Serialize(JumpjetCloakDetectionRadius);
		stream.Serialize(IsJumpjetNoWobbles);
		stream.Serialize(CrewCount);
		if (stream.Is_Loading()) {
			CrewCount = CrewCount::Sanitize(CrewCount);
		}
	} else if (stream.Is_Loading()) {
		EscortRange = AreaGuardEscort::UNSET;
		AbandonTargetEscortRange = AreaGuardEscort::UNSET;
		JumpjetTurnRate = JumpjetConfig::UNSET_INT;
		JumpjetSpeed = JumpjetConfig::UNSET_INT;
		JumpjetClimb = JumpjetConfig::UNSET_DOUBLE;
		JumpjetCruiseHeight = JumpjetConfig::UNSET_INT;
		JumpjetAcceleration = JumpjetConfig::UNSET_DOUBLE;
		JumpjetWobblesPerSecond = JumpjetConfig::UNSET_DOUBLE;
		JumpjetWobbleDeviation = JumpjetConfig::UNSET_INT;
		JumpjetCloakDetectionRadius = JumpjetConfig::UNSET_INT;
		IsJumpjetNoWobbles = false;
		CrewCount = CrewCount::DEFAULT_COUNT;
	}
	if (stream.Version() >= SaveStamps::Production_And_Trigger_Options) {
		stream.Serialize(BuiltAt);
		stream.Serialize(BuildTimeMultiplier);
		stream.Serialize(RequiredHouses);
		stream.Serialize(ForbiddenHouses);
		if (stream.Is_Loading()) {
			BuildTimeMultiplier = BuildTimeMult::Sanitize(BuildTimeMultiplier);
		}
	} else if (stream.Is_Loading()) {
		BuiltAt.Clear();
		BuildTimeMultiplier = BuildTimeMult::DEFAULT_MULTIPLIER;
		RequiredHouses.Clear();
		ForbiddenHouses.Clear();
	}
	if (stream.Version() >= SaveStamps::Audit_State_And_CRC) {
		stream.Serialize(IsOccupier);
		stream.Serialize(OccupyWeapon);
		stream.Serialize(EliteOccupyWeapon);
		stream.Serialize(IsAssaulter);
		stream.Serialize(IFVMode);
		stream.Serialize(IsGunner);
		stream.Serialize(TurretCount);
		stream.Serialize(IsOpenTopped);
		stream.Serialize(OpenToppedRangeBonus);
	} else if (stream.Is_Loading()) {
		IsOccupier = false;
		OccupyWeapon = nullptr;
		EliteOccupyWeapon = nullptr;
		IsAssaulter = false;
		IFVMode = 0;
		IsGunner = false;
		TurretCount = 1;
		IsOpenTopped = false;
		OpenToppedRangeBonus = 0;
	}
	if (stream.Version() >= SaveStamps::Tertiary_Contact) {
		stream.Serialize(IsTertiaryWhileMoving);
		stream.Serialize(TertiaryChewsWalls);
	} else if (stream.Is_Loading()) {
		IsTertiaryWhileMoving = false;
		TertiaryChewsWalls.Clear();
	}
	if (stream.Version() >= SaveStamps::Habitats) {
		stream.Serialize(HabitatTerms.IsLocked);
		stream.Serialize(HabitatTerms.IsStormOnly);
		stream.Serialize(HabitatTerms.Kinds);
		stream.Serialize(HabitatTerms.Range);
		stream.Serialize(WildTraits.Behavior);
		stream.Serialize(WildTraits.IsWaterHunter);
		for (int * const value : { &WildTraits.Sense, &WildTraits.Quiet, &WildTraits.Slow, &WildTraits.SlowTime, &WildTraits.Heal, &WildTraits.Flee,
				&WildTraits.GrowsInto, &WildTraits.GrowAge, &WildTraits.GrowMax, &WildTraits.GasPuffs, &WildTraits.SeedChance, &WildTraits.RodRange,
				&WildTraits.RodStrikes, &WildTraits.Height, &WildTraits.Max, &WildTraits.CellsPer, &WildTraits.PackLow, &WildTraits.PackHigh }) {
			stream.Serialize(*value);
		}
	} else if (stream.Is_Loading()) {
		HabitatTerms = Habitat::Terms();
		WildTraits = WildRules::Traits();
	}
}


/// <summary>
/// Adds this object type's rule data to a running checksum.
/// This routine is used by the multiplayer sync check to prove that every machine in the
/// game is playing by the same rules.
/// </summary>
void TechnoTypeClass::Compute_CRC(class CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(ThreatAvoidanceCoefficient);
	crc(SlowdownDistance);
	crc(DeaccelerationFactor);
	crc(AccelerationFactor);
	crc(CloakingSpeed);
	crc(DebrisTypes.Count());
	crc(Dock.Count());
	crc(DebrisMaximums.Count());
	crc((char*)&Locomotor, sizeof(Locomotor));
	crc(VoxelCenterY);
	crc(VoxelCenterX);
	crc(Weight);
	crc(PhysicalSize);
	crc(InitialMission);
	crc(IsImmuneToVeins);
	crc(IsTiberiumHeal);
	crc(IsTargetLaser);
	crc(RollAngle);
	crc(PitchAngle);
	crc(PitchSpeed);
	crc(FlightLevel);
	crc(BuildLimit);
	if (BurrowTravelSpeed > 0 || BurrowSpeedModifier > 0.0) {
		crc(BurrowTravelSpeed);
		crc(BurrowSpeedModifier);
	}
	if (VeteranSight > 0 || EliteSight > 0) {
		crc(VeteranSight);
		crc(EliteSight);
	}
	crc(Category);
	crc(DeployTime);
	crc(FireAngle);
	crc(PipScale);
	crc(VoiceSelect.Count());
	crc(VoiceMove.Count());
	crc(VoiceAttack.Count());
	crc(VoiceDie.Count());
	crc(VoiceFeedback.Count());
	crc(DamageParticleSystems.Count());
	crc(MZone);
	crc(ThreatRange);
	crc(MaxDebris);
	crc(MaxPassengers);
	crc(Size);
	crc(SizeLimit);
	crc(IsVehicleTransport);
	crc(SightRange);
	crc(Cost);
	crc(Level);
	crc(Prerequisite.Count());
	crc(Risk);
	crc(Reward);
	crc(MaxSpeed);
	crc(Speed);
	crc(MaxAmmo);
	crc((int)Ownable);
	crc(Rotation);
	crc(ROT);
	crc(TurretOffset);
	crc(Points);
	crc(Explosion.Count());
	crc(ShadowIndex);
	crc(Capacity);
	crc(IsTrain);
	crc(IsDetectDisguise);
	if (IsTertiaryIndependent) {
		crc(IsTertiaryIndependent);
		crc(TertiaryArc);
		if (IsTertiaryWhileMoving) {
			crc(IsTertiaryWhileMoving);
			for (int index = 0; index < TertiaryChewsWalls.Count(); index++) {
				crc(TertiaryChewsWalls[index]);
			}
		}
	}
	if (HabitatTerms.IsLocked) {
		crc(HabitatTerms.IsStormOnly);
		crc((int)HabitatTerms.Kinds);
		crc((int)HabitatTerms.Range);
		crc((int)WildTraits.Behavior);
		crc((int)WildTraits.IsWaterHunter);
		for (int const value : { WildTraits.Sense, WildTraits.Quiet, WildTraits.Slow, WildTraits.SlowTime, WildTraits.Heal, WildTraits.Flee,
				WildTraits.GrowsInto, WildTraits.GrowAge, WildTraits.GrowMax, WildTraits.GasPuffs, WildTraits.SeedChance, WildTraits.RodRange,
				WildTraits.RodStrikes, WildTraits.Height, WildTraits.Max, WildTraits.CellsPer, WildTraits.PackLow, WildTraits.PackHigh }) {
			crc(value);
		}
	}
	crc(IsDropship);
	crc(IsToProtect);
	crc(IsDisableable);
	crc(IsUnbuildable);
	crc(IsDoubleOwned);
	crc(IsInvisible);
	crc(IsRadarVisible);
	crc(IsLeader);
	crc(IsScanner);
	crc(IsNominal);
	crc(IsTurretEquipped);
	crc(IsRepairable);
	crc(IsCrew);
	crc(IsRemappable);
	crc(IsCloakable);
	crc(IsSelfHealing);
	crc(IsExploding);
	crc(IsNoAutoFire);
	crc(IsRadarEquipped);
	crc(IsRegulated);
	crc(IsManualReload);
	crc(IsVisibleLoad);
	crc(IsLightningRod);
	// Written only when a key is set, so a ruleset that sets none keeps its checksum.
	if (Has_Parity_Keys()) {
		crc(IsAILegalTarget);
		crc(IsCanPassiveAcquire);
		crc(IsCanRetaliate);
		crc(IsDecloakToFire);
		crc(IsImmuneToEMP.has_value() ? (IsImmuneToEMP.value() ? 1 : 2) : 0);
		crc(IsDontScore);
		crc(Soylent);
	}
	if (PipWrap > 0) {
		crc(PipWrap);
	}
	if (IsSpawned) {
		crc(IsSpawned);
	}
	if (IsFilterFromBandBoxSelection) {
		crc(IsFilterFromBandBoxSelection);
	}
	if (Spawns != NULL || SpawnsNumber != 0) {
		crc(Spawns != NULL ? Spawns->Fetch_ID() : -1);
		crc(SpawnsNumber);
		crc(SpawnRegenRate);
		crc(SpawnReloadRate);
		crc(MaxRandomSpawnOffset);
	}
	if (SecondSpawnOffset.X != 0 || SecondSpawnOffset.Y != 0 || SecondSpawnOffset.Z != 0) {
		crc(SecondSpawnOffset.X);
		crc(SecondSpawnOffset.Y);
		crc(SecondSpawnOffset.Z);
	}
	if (IsOpportunityFire) {
		crc(IsOpportunityFire);
	}
	if (Has_Destruction_Shake_Keys()) {
		crc(CanShakeScreen);
		crc(ShakeScreenMinX);
		crc(ShakeScreenMaxX);
		crc(ShakeScreenMinY);
		crc(ShakeScreenMaxY);
	}
	if (EscortRange != AreaGuardEscort::UNSET) {
		crc(EscortRange);
	}
	if (AbandonTargetEscortRange != AreaGuardEscort::UNSET) {
		crc(AbandonTargetEscortRange);
	}
	if (JumpjetTurnRate != JumpjetConfig::UNSET_INT) {
		crc(JumpjetTurnRate);
	}
	if (JumpjetSpeed != JumpjetConfig::UNSET_INT) {
		crc(JumpjetSpeed);
	}
	if (JumpjetClimb != JumpjetConfig::UNSET_DOUBLE) {
		crc(JumpjetClimb);
	}
	if (JumpjetCruiseHeight != JumpjetConfig::UNSET_INT) {
		crc(JumpjetCruiseHeight);
	}
	if (JumpjetAcceleration != JumpjetConfig::UNSET_DOUBLE) {
		crc(JumpjetAcceleration);
	}
	if (JumpjetWobblesPerSecond != JumpjetConfig::UNSET_DOUBLE) {
		crc(JumpjetWobblesPerSecond);
	}
	if (JumpjetWobbleDeviation != JumpjetConfig::UNSET_INT) {
		crc(JumpjetWobbleDeviation);
	}
	if (JumpjetCloakDetectionRadius != JumpjetConfig::UNSET_INT) {
		crc(JumpjetCloakDetectionRadius);
	}
	if (IsJumpjetNoWobbles) {
		crc(IsJumpjetNoWobbles);
	}
	if (CrewCount != CrewCount::DEFAULT_COUNT) {
		crc(CrewCount);
	}
	if (BuiltAt.Count() > 0) {
		crc(BuiltAt.Count());
		for (int i = 0; i < BuiltAt.Count(); i++) {
			crc(BuiltAt[i] != NULL ? BuiltAt[i]->Fetch_Heap_ID() : -1);
		}
	}
	if (BuildTimeMultiplier != BuildTimeMult::DEFAULT_MULTIPLIER) {
		crc(BuildTimeMultiplier);
	}
	if (RequiredHouses.Count() > 0) {
		crc(RequiredHouses.Count());
		for (int i = 0; i < RequiredHouses.Count(); i++) {
			crc(RequiredHouses[i]);
		}
	}
	if (ForbiddenHouses.Count() > 0) {
		crc(ForbiddenHouses.Count());
		for (int i = 0; i < ForbiddenHouses.Count(); i++) {
			crc(ForbiddenHouses[i]);
		}
	}
	crc(IsOccupier);
	crc(OccupyWeapon != nullptr ? OccupyWeapon->Fetch_ID() : -1);
	crc(EliteOccupyWeapon != nullptr ? EliteOccupyWeapon->Fetch_ID() : -1);
	crc(IsAssaulter);
	crc(IFVMode);
	crc(IsGunner);
	crc(TurretCount);
	crc(IsOpenTopped);
	crc(OpenToppedRangeBonus);
}

void TechnoTypeClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (Spawns == target) {
		Spawns = NULL;
	}
	if (OccupyWeapon == target) {
		OccupyWeapon = nullptr;
	}
	if (EliteOccupyWeapon == target) {
		EliteOccupyWeapon = nullptr;
	}
	if (all) {
		for (int i = BuiltAt.Count() - 1; i >= 0; i--) {
			if (BuiltAt[i] == target) {
				BuiltAt.Delete_Index(i);
			}
		}
	}
}

bool TechnoTypeClass::Is_Allowed_At_Factory(BuildingTypeClass const * factory) const
{
	if (factory == NULL) {
		return(false);
	}
	return(FactoryFilter::Allows_Factory(
		factory->IsExclusiveFactory,
		BuiltAt.Count() > 0,
		BuiltAt.Is_In_List(factory)));
}

bool TechnoTypeClass::Is_Allowed_For_House(HousesType act_like) const
{
	return(HouseFilter::Is_House_Allowed(
		(int)act_like,
		RequiredHouses.Count() > 0 ? &RequiredHouses[0] : NULL,
		RequiredHouses.Count(),
		ForbiddenHouses.Count() > 0 ? &ForbiddenHouses[0] : NULL,
		ForbiddenHouses.Count()));
}


bool TechnoTypeClass::Has_Parity_Keys(void) const
{
	return(!IsAILegalTarget || !IsCanPassiveAcquire || !IsCanRetaliate || !IsDecloakToFire || IsImmuneToEMP.has_value() || IsDontScore || Soylent >= 0);
}


bool TechnoTypeClass::Has_Destruction_Shake_Keys(void) const
{
	return(!CanShakeScreen
		|| ShakeScreenMinX != DestructionShake::DEFAULT_MIN_X
		|| ShakeScreenMaxX != DestructionShake::DEFAULT_MAX_X
		|| ShakeScreenMinY != DestructionShake::DEFAULT_MIN_Y
		|| ShakeScreenMaxY != DestructionShake::DEFAULT_MAX_Y);
}


/// <summary>
/// Fetches the weapon data for one of this object type's weapon slots.
/// An object type that was never given an elite weapon quietly serves up its primary
/// instead, so a veteran object may ask for its elite armament without checking first.
/// </summary>
/// <param name="which">The weapon slot desired.</param>
/// <returns>Returns with a pointer to the weapon data for that slot.</returns>
WeaponDataStruct const * TechnoTypeClass::Get_Weapon(int which) const
{
	if (which == 2 && Weapons[which].Weapon == NULL) {
		which = 0;
	}
	if (which == TertiaryWeapon::Slot && !(Rule != NULL && Rule->TertiaryWeapons)) {
		static WeaponDataStruct const none = {};
		return(&none);
	}
	return(&Weapons[which]);
}


/// <summary>
/// Sets one of this object type's weapon slots.
/// </summary>
/// <param name="which">The weapon slot to fill in.</param>
void TechnoTypeClass::Set_Weapon(WeaponDataStruct const & weapon, int which)
{
	Weapons[which] = weapon;
}


/// <summary>
/// Fetches the altitude that this object type travels at.
/// An object type that does not name a flight level of its own falls back on the global
/// rule, so most flying objects share one cruising height.
/// </summary>
/// <returns>Returns with the height above ground that this object type should fly at.</returns>
int TechnoTypeClass::Flight_Level(void) const
{
	if (FlightLevel == -1) {
		return(Rule->FlightLevel);
	}
	return(FlightLevel);
}
