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

/* $Header: /CounterStrike/TECHNO.CPP 5     3/17/97 1:28a Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : BASE.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : May 8, 1994                                                  *
 *                                                                                             *
 *                  Last Update : November 1, 1996 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   TechnoClass::AI -- Handles AI processing for techno object.                               *
 *   TechnoClass::Anti_Air -- Determines the anti-aircraft strength of the object.             *
 *   TechnoClass::Anti_Armor -- Determines the anti-armor strength of the object.              *
 *   TechnoClass::Anti_Infantry -- Calculates the anti-infantry strength of this object.       *
 *   TechnoClass::Area_Modify -- Determine the area scan modifier for the cell.                *
 *   TechnoClass::Assign_Destination -- Assigns movement destination to the object.            *
 *   TechnoClass::Assign_Target -- Assigns the targeting computer with specified target.       *
 *   TechnoClass::Base_Is_Attacked -- Handle panic response to base being attacked.            *
 *   TechnoClass::Can_Fire -- Determines if this techno object can fire.                       *
 *   TechnoClass::Can_Player_Fire -- Determines if the player can give this object a fire order*
 *   TechnoClass::Can_Player_Move -- Determines if the object can move be moved by player.     *
 *   TechnoClass::Can_Repair -- Determines if the object can and should be repaired.           *
 *   TechnoClass::Can_Teleport_Here -- Checks cell to see if a valid teleport destination.     *
 *   TechnoClass::Captured -- Handles capturing this object.                                   *
 *   TechnoClass::Clicked_As_Target -- Sets the flash count for this techno object.            *
 *   TechnoClass::Cloaking_AI -- Perform the AI maintenance for a cloaking device.             *
 *   TechnoClass::Combat_Damage -- Fetch the amount of damage infliced by the specified weapon.*
 *   TechnoClass::Crew_Type -- Fetches the kind of crew this object contains.                  *
 *   TechnoClass::Debug_Dump -- Displays the base class data to the monochrome screen.         *
 *   TechnoClass::Desired_Load_Dir -- Fetches loading parameters for this object.              *
 *   TechnoClass::Detach -- Handles removal of target from tracking system.                    *
 *   TechnoClass::Do_Cloak -- Start the object into cloaking stage.                            *
 *   TechnoClass::Do_Shimmer -- Causes this object to shimmer if it is cloaked.                *
 *   TechnoClass::Do_Uncloak -- Cause the stealth tank to uncloak.                             *
 *   TechnoClass::Draw_It -- Draws the health bar (if necessary).                              *
 *   TechnoClass::Draw_Pips -- Draws the transport pips and other techno graphics.             *
 *   TechnoClass::Electric_Zap -- Fires electric zap at the target specified.                  *
 *   TechnoClass::Enter_Idle_Mode -- Object enters its default idle condition.                 *
 *   TechnoClass::Evaluate_Cell -- Determine the value and object of specified cell.           *
 *   TechnoClass::Evaluate_Just_Cell -- Evaluate a cell as a target by itself.                 *
 *   TechnoClass::Evaluate_Object -- Determines score value of specified object.               *
 *   TechnoClass::Exit_Object -- Causes specified object to leave this object.                 *
 *   TechnoClass::Find_Docking_Bay -- Searches for a close docking bay.                        *
 *   TechnoClass::Find_Exit_Cell -- Finds an appropriate exit cell for this object.            *
 *   TechnoClass::Fire_At -- Fires projectile at target specified.                             *
 *   TechnoClass::Fire_Coord -- Determine the coordinate where bullets appear.                 *
 *   TechnoClass::Fire_Direction -- Fetches the direction projectile fire will take.           *
 *   TechnoClass::Get_Ownable -- Fetches the ownable bits for this object.                     *
 *   TechnoClass::Greatest_Threat -- Determines best target given search criteria.             *
 *   TechnoClass::Hidden -- Returns the object back into the hidden state.                     *
 *   TechnoClass::How_Many_Survivors -- Determine the number of survivors to escape.           *
 *   TechnoClass::In_Range -- Determines if specified target is within weapon range.           *
 *   TechnoClass::In_Range -- Determines if specified target is within weapon range.           *
 *   TechnoClass::In_Range -- Determines if the specified coordinate is within range.          *
 *   TechnoClass::Is_Allowed_To_Recloak -- Can this object recloak?                            *
 *   TechnoClass::Is_Allowed_To_Retaliate -- Checks object to see if it can retaliate.         *
 *   TechnoClass::Is_In_Same_Zone -- Determine if specified cell is in same zone as object.    *
 *   TechnoClass::Is_Players_Army -- Determines if this object is part of the player's army.   *
 *   TechnoClass::Is_Ready_To_Cloak -- Determines if this object is ready to begin cloaking.   *
 *   TechnoClass::Is_Ready_To_Random_Animate -- Determines if the object should random animate.*
 *   TechnoClass::Is_Visible_On_Radar -- Is this object visible on player's radar screen?      *
 *   TechnoClass::Is_Weapon_Equipped -- Determines if this object has a combat weapon.         *
 *   TechnoClass::Kill_Cargo -- Destroys any cargo attached to this object.                    *
 *   TechnoClass::Look -- Performs a look around (map reveal) action.                          *
 *   TechnoClass::Mark -- Handles marking of techno objects.                                   *
 *   TechnoClass::Nearby_Location -- Radiates outward looking for clear cell nearby.           *
 *   TechnoClass::Owner -- Who is the owner of this object?                                    *
 *   TechnoClass::Per_Cell_Process -- Handles once-per-cell operations for techno type objects.*
 *   TechnoClass::Pip_Count -- Fetches the number of pips to display on this object.           *
 *   TechnoClass::Player_Assign_Mission -- Assigns a mission as result of player input.        *
 *   TechnoClass::Rearm_Delay -- Calculates the delay before firing can occur.                 *
 *   TechnoClass::Receive_Message -- Handles inbound message as appropriate.                   *
 *   TechnoClass::Record_The_Kill -- Records the death of this object.                         *
 *   TechnoClass::Refund_Amount -- Returns with the money to refund if this object is sold.    *
 *   TechnoClass::Remap_Table -- Fetches the appropriate remap table to use.                   *
 *   TechnoClass::Renovate -- Heal a building to maximum                                       *
 *   TechnoClass::Response_Attack -- Handles the voice response when given attack order.       *
 *   TechnoClass::Response_Move -- Handles the voice response to a movement request.           *
 *   TechnoClass::Response_Select -- Handles the voice response when selected.                 *
 *   TechnoClass::Revealed -- Handles revealing an object to the house specified.              *
 *   TechnoClass::Risk -- Fetches the risk associated with this object.                        *
 *   TechnoClass::Select -- Selects object and checks to see if can be selected.               *
 *   TechnoClass::Set_Mission -- Forced mission set (used by editor).                          *
 *   TechnoClass::Stun -- Prepares the object for removal from the game.                       *
 *   TechnoClass::Take_Damage -- Records damage assessed to this object.                       *
 *   TechnoClass::Target_Something_Nearby -- Handles finding and assigning a nearby target.    *
 *   TechnoClass::TechnoClass -- Constructor for techno type objects.                          *
 *   TechnoClass::Techno_Draw_Object -- General purpose draw object routine.                   *
 *   TechnoClass::Threat_Range -- Returns the range to scan based on threat control.           *
 *   TechnoClass::Tiberium_Load -- Fetches the current tiberium load percentage.               *
 *   TechnoClass::Time_To_Build -- Determines the time it would take to build this.            *
 *   TechnoClass::Unlimbo -- Performs unlimbo process for all techno type objects.             *
 *   TechnoClass::Value -- Fetches the target value for this object.                           *
 *   TechnoClass::Visual_Character -- Determine the visual character of the object.            *
 *   TechnoClass::Weapon_Range -- Determines the maximum range for the weapon.                 *
 *   TechnoClass::What_Action -- Determines action to perform if cell is clicked on.           *
 *   TechnoClass::What_Action -- Determines what action to perform if object is selected.      *
 *   TechnoClass::What_Weapon_Should_I_Use -- Determines what is the best weapon to use.       *
 *   TechnoTypeClass::Cost_Of -- Fetches the cost of this object type.                         *
 *   TechnoTypeClass::Get_Cameo_Data -- Fetches the cameo image for this object type.          *
 *   TechnoTypeClass::Get_Ownable -- Fetches the ownable bits for this object type.            *
 *   TechnoTypeClass::Is_Two_Shooter -- Determines if this object is a double shooter.         *
 *   TechnoTypeClass::Raw_Cost -- Fetches the raw (base) cost of the object.                   *
 *   TechnoTypeClass::Read_INI -- Reads the techno type data from the INI database.            *
 *   TechnoTypeClass::Repair_Cost -- Fetches the cost to repair one step.                      *
 *   TechnoTypeClass::Repair_Step -- Fetches the health to repair one step.                    *
 *   TechnoTypeClass::TechnoTypeClass -- Constructor for techno type objects.                  *
 *   TechnoTypeClass::Time_To_Build -- Fetches the time to build this object.                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"
#include "dontscoretally.h"
#include "firstwar.h"
#include "habitatmap.h"
#include "ironcurtain.h"
#include "maprules.h"
#include "walltarget.h"
#include "zerorangetarget.h"
#include "observerview.h"
#include "aiattackctl.h"
#include "aidefend.h"
#include "aidefence.h"
#include "aifix.h"
#include "ailog.h"
#include "aiopportunity.h"
#include "aitarget.h"
#include "aivision.h"
#include "autotarget.h"
#include "badlandsfloodruntime.h"
#include "burstsound.h"
#include "ebolt.h"
#include "pipstyle.h"
#include "renderinterp.h"
#include "reversemove.h"

#include "startdelivery.h"
#include "spawnreveal.h"
#include "rocketlogic.h"
#include "rocketloco.h"
#include "kamikazetracker.h"
#include "simcrowd.h"
#include "techno.h"

#include "accessoptions.h"
#include "ambience.h"
#include "_bench.h"
#include "_convert.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_uicontrol.h"
#include "achievements.h"
#include "actionline.h"
#include "actionspot.h"
#include "aircraft.h"
#include "airctype.h"
#include "airdeploy.h"
#include "buildtimemult.h"
#include "crewcount.h"
#include "harvesterquarry.h"
#include "unittransform.h"
#include "anim.h"
#include "barreltip.h"
#include "battleoverlay.h"
#include "bench.h"
#include "benchplay.h"
#include "bgfxbackend.h"
#include "blit.h"
#include "bsurface.h"
#include "building.h"
#include "builtype.h"
#include "buildqueue.h"
#include "defencetarget.h"
#include "explored.h"
#include "factory.h"
#include "wallcost.h"
#include "bullet.h"
#include "bullettype.h"
#include "torpedo.h"
#include "ccrand.h"
#include "cell.h"
#include "cliffjump.h"
#include "cheats.h"
#include "cloak.h"
#include "cloakrules.h"
#include "combat.h"
#include "data.h"
#include "dbgprint.h"
#include "deployedvehicle.h"
#include "dialog.h"
#include "draw.h"
#include "dsurface.h"
#include "fog.h"
#include "foot.h"
#include "globals.h"
#include "goptions.h"
#include "harvscatter.h"
#include "healertriage.h"
#include "savestamps.h"
#include "shotline.h"
#include "simcache.h"
#include "objective.h"
#include "stance.h"
#include "tertiary.h"
#include "horde.h"
#include "lifeformthreat.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "gpuvoxel.h"
#include "house.h"
#include "hudaudiologic.h"
#include "hud.h"
#include "ordermode.h"
#include "houstype.h"
#include "idleanim.h"
#include "infantryphysicsfx.h"
#include "leapfx.h"
#include "infantry.h"
#include "infantry3d.h"
#include "infantryframes.h"
#include "civpaint.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "weathersurface.h"
#include "isotile.h"
#include "isotype.h"
#include "language/language.h"
#include "laser.h"
#include "light.h"
#include "lightcon.h"
#include "mono.h"
#include "captureswap.h"
#include "musicalchairs.h"
#include "lowbridge.h"
#include "narrowhigh.h"
#include "tacitus.h"
#include "overtype.h"
#include "partsys.h"
#include "passengersize.h"
#include "pronepick.h"
#include "psystype.h"
#include "queue.h"
#include "revent.h"
#include "rulegate.h"
#include "super.h"
#include "rules.h"
#include "savestream.h"
#include "scheme.h"
#include "session.h"
#include "gamemode.h"
#include "shaderfx.h"
#include "sprite_replace.h"
#include "shapeset.h"
#include "spydisguise.h"
#include "stimer.h"
#include "sun.h"
#include "swizzle.h"
#include "syncrechook.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "trainheal.h"
#include "rollerfx.h"
#include "tunnel.h"
#include "tunnelroof.h"
#include "tag.h"
#include "script.h"
#include "team.h"
#include "techtype.h"
#include "damagekeys.h"
#include "friendlyfire.h"
#include "tibmix.h"
#include "tiberium.h"
#include "tracker.h"
#include "pipoffsets.h"
#include "resourcepips.h"
#include "uicontrol.h"
#include "unit.h"
#include "unitchatter.h"
#include "unittype.h"
#include "veteranlogic.h"
#include "vanim.h"
#include "building3d.h"
#include "gpumesh.h"
#include "gputerrain.h"
#include "lowbridge.h"
#include "meshbuilding.h"
#include "renderinterp.h"
#include "vehicle3d.h"
#include "vein.h"
#include "video.h"
#include "voc.h"
#include "vox.h"
#include "voxdrsys.h"
#include "voxtc.h"
#include "wallsight.h"
#include "warhead.h"
#include "wave.h"
#include "weapon.h"
#include "webtarget.h"

#include "bench.hh"
#include "tube.hh"
#include "spawner.h"
#include "unitind.h"
#include "zonemode.h"
#include "unitindlogic.h"
#include "turretsink.h"
#include "hitsparks.h"
#include "wildlife.h"
#include "wildlight.h"
#include "leaverubble.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <intrin.h>
#include <unordered_set>
#include <vector>

CDTimerClass<FrameTimerClass> TechnoClass::ActionLineTimer;
bool TechnoClass::ActionLines = true;

TalkType TechnoClass::TalkBubbleType = TALK_NONE;
TechnoClass * TechnoClass::TalkBubbleOwner = NULL;
CDTimerClass<SystemTimerClass> TechnoClass::TalkBubbleTimer;


/***********************************************************************************************
 * TechnoClass::TechnoClass -- Default constructor for techno objects.                         *
 *                                                                                             *
 *    This default constructor for techno objects is used to reset all internal variables to   *
 *    their default state.                                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/09/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
TechnoClass::TechnoClass(HouseClass * house) :
	BASECLASS(),
	IsUseless(false),
	IsTickedOff(false),
	IsCloakable(false),
	IsLeader(false),
	IsALoaner(false),
	IsLocked(false),
	IsInRecoilState(false),
	IsTethered(false),
	IsOwnedByPlayer(false),
	IsDiscoveredByPlayer(false),
	IsDiscoveredByComputer(false),
	IsALemon(false),
	ArmorBias(1),
	FirepowerBias(1),
	IdleTimer(0),
	SpiedBy(0),
	ArchivedTarget(NULL),
	House(house),
	Cloak(UNCLOAKED),
	TarCom(NULL),
	SuspendedTarCom(NULL),
	PrimaryFacing(),
	SecondaryFacing(),
	Arm(0),
	TertiaryArm(0),
	TertiaryTarget(NULL),
	TertiaryScan(0),
	Ammo(-1),
	PurchasePrice(0),
	ActLike(HOUSE_NONE),
	Cargo(),
	Veterancy(),
	RadarFlashTimer(),
	RadarPos(0,0),
	Group(-1),
	CloakingDevice(),
	CloakDelay(),
	PredatorOffset(0),
	PitchAngle(0),
	Wave(NULL),
	AngleRotatedSideways(0.0),
	AngleRotatedForwards(0.0),
	RockingSidewaysPerFrame(0.0),
	RockingForwardsPerFrame(0.0),
	EnteredByInfType(INFANTRY_NONE),
	Storage(),
	Door(),
	BarrelPitch(3),
	BurstIndex(0),
	IsBurstResetPending(false),
	BurstResetTimer(),
	TargetingLaserTimer(),
	SinkingYOffset(0),
	IsSinking(false),
	IsNeedingRescue(false),
	UnusedCooldown(0),
	Unused1(0),
	SightIncrease(0),
	IsTeamRecruitable(true),
	IsAutocreateRecruitable(true),
	IsRadarTracked(false),
	IsInTransport(false),
	IsRocking(false),
	IsOnPatrol(false),
	IsOnWaypointPatrol(false),
	NearbyObject(NULL),
	StunDuration(0),
	LimpetType(0),
	VoiceSeed(-1),
	IronCurtainFrames(0),
	SpawnTarget(NULL),
	SpawnLaunchCooldown(0),
	SpawnInitialized(false)
{
	if (house != NULL) {
		ActLike = house->ActLike;
		IsOwnedByPlayer = house->Is_Player_Control();
	}

	Technos.Add(this);
	SimCache::On_Techno_Added(this);
	HousePtrTracker.Add(this);

	for (int i = 0; i < ARRAY_SIZE(ParticleSystems); i++) {
		ParticleSystems[i] = NULL;
	}
	SoundRandomSeed = Scen->RandomNumber();
}


/// <summary>
/// Fetches the techno type class for this object.
/// Every ownable object's type derives from TechnoTypeClass, so this narrows the general type
/// pointer down to the one the combat and production logic works through.
/// </summary>
/// <returns>Returns with a pointer to this object's techno type class.</returns>
TechnoTypeClass const * TechnoClass::Techno_Type_Class(void) const
{
	return((TechnoTypeClass const *)Class_Of());
}


/// <summary>
/// Determines whether this object is allowed to scatter.
/// False while sleeping, sticky, or unloading, or if the type is a train.
/// </summary>
/// <returns>True if the object may scatter, false otherwise.</returns>
bool TechnoClass::Can_Scatter(void) const
{
	if (Mission != MISSION_SLEEP && Mission != MISSION_STICKY && Mission != MISSION_UNLOAD && Mission != MISSION_RETREAT && !TClass->IsTrain && (RTTI == RTTI_BUILDING || !SuperClass::Is_Support_Loaner(static_cast<FootClass const *>(this)))) {
		return(true);
	}

	return(false);
}


/***************************************************************************
**	Which shape to use depending on which facing is controlled by these arrays.
*/
int const TechnoClass::BodyShape[FACING_COUNT * 4] = {28,27,26,25,24,23,22,21,20,19,18,17,16,15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,31,30,29};


/***********************************************************************************************
 * TechnoClass::Is_Players_Army -- Determines if this object is part of the player's army.     *
 *                                                                                             *
 *    The player's army is considered to be all those mobile units that can be selected        *
 *    and controlled by the player (they may or may not have weapons in the traditional        *
 *    sense).                                                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is this object part of the player's selectable controllable army?            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/23/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Is_Players_Army(void) const
{
	/*
	**	An object that is dead (or about to be) is not considered part of
	**	the player's army.
	*/
	if (Strength <= 0) {
		return(false);
	}

	/*
	**	If the object is not yet on the map or is otherwise indisposed, then
	**	don't consider it.
	*/
	if (IsInLimbo || !IsLocked) {
		return(false);
	}

	/*
	**	Buildings, although sometimes serving a combat purpose, are not part
	**	of the player's army.
	*/
	if (RTTI == RTTI_BUILDING) {
		return(false);
	}

	/*
	**	If not discoverd by the player, then don't consider it part of the
	**	player's army (yet).
	*/
	if (!IsDiscoveredByPlayer) {
		return(false);
	}

	/*
	**	If not selectable, then not really part of the player's active army.
	*/
	if (!TClass->IsSelectable) {
		return(false);
	}

	/*
	**	If not under player control, then it isn't part of the player's army.
	*/
	if (!House->Is_Player_Control()) {
		return(false);
	}
	return(true);
}


/***********************************************************************************************
 * TechnoClass::What_Weapon_Should_I_Use -- Determines what is the best weapon to use.         *
 *                                                                                             *
 *    This routine will compare the weapons this object is equipped with verses the            *
 *    candidate target object. The best weapon to use against the target will be returned.     *
 *    Special emphasis is given to weapons that can fire on the target without requiring       *
 *    this object to move within range.                                                        *
 *                                                                                             *
 * INPUT:   target   -- The candidate target to determine which weapon is best against.        *
 *                                                                                             *
 * OUTPUT:  Returns with an identifier the specifies what weapon to use against the target.    *
 *          The return value will be "0" for the primary weapon and "1" for the secondary.     *
 *                                                                                             *
 * WARNINGS:   This routine is called very frequently. It should be as efficient as possible.  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/12/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::What_Weapon_Should_I_Use(AbstractClass * target) const
{
	if (target == NULL) return(0);

	bool webby1 = false;
	bool webby2 = false;

	/*
	**	Fetch the armor of the candidate target object. Presume that if the target
	**	is not an object, then its armor is equivalent to wood. Who knows why?
	*/
	ArmorType armor = ARMOR_NONE;
	ObjectClass const * object = target->As_ObjectClass();
	if (object != NULL) {
		armor = object->Class_Of()->Armor;
	}

	/*
	**	Get the value of the primary weapon verses the candidate target. Increase the
	**	value of the weapon if it happens to be in range.
	*/
	if (PrimaryWeapon != NULL && PrimaryWeapon->WarheadPtr != NULL) {
		webby1 = PrimaryWeapon->WarheadPtr->IsWebby;
	}
	if (SecondaryWeapon != NULL && SecondaryWeapon->WarheadPtr != NULL) {
		webby2 = SecondaryWeapon->WarheadPtr->IsWebby;
	}

	int w1 = 0;
	FireErrorType ok = Can_Fire(target, 0);
	FireErrorType const ok1 = ok;
	if (ok == FIRE_CANT || ok == FIRE_ILLEGAL || ok == FIRE_REARM) {
		w1 = 0;
	} else {
		WeaponTypeClass const * wptr = PrimaryWeapon;
		if (wptr != NULL) {
			if (wptr->WarheadPtr != NULL) {
				w1 = static_cast<int>(wptr->WarheadPtr->Armor_Modifier(armor) * 1000);
			}
			if (In_Range(target, 0)) w1 *= 2;
		}
	}


	/*
	**	Calculate a similar value for the secondary weapon.
	*/
	int w2 = 0;
	ok = Can_Fire(target, 1);
	if (ok == FIRE_CANT || ok == FIRE_ILLEGAL || ok == FIRE_REARM) {
		w2 = 0;
	} else {
		WeaponTypeClass const * wptr = SecondaryWeapon;
		if (wptr != NULL) {
			if (wptr->WarheadPtr != NULL) {
				w2 = static_cast<int>(wptr->WarheadPtr->Armor_Modifier(armor) * 1000);
			}
		}
		if (In_Range(target, 1)) w2 *= 2;
	}

	// A vehicle's tertiary weapon (tertiary.h) takes the target only when it is the better or only match;
	// it is weighed before the rearm rule below so it can fire while the others rearm.
	if (RTTI == RTTI_UNIT && TClass->Weapons[TertiaryWeapon::Slot].Weapon != NULL && !TClass->IsTertiaryIndependent && !webby1 && !webby2) {
		WeaponTypeClass const * tertiary = Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon;
		if (tertiary != NULL && tertiary->WarheadPtr != NULL && !tertiary->WarheadPtr->IsWebby) {
			FireErrorType const ok3 = Can_Fire(target, TertiaryWeapon::Slot);
			if (ok3 != FIRE_CANT && ok3 != FIRE_ILLEGAL && ok3 != FIRE_REARM) {
				bool const primary_able = ok1 != FIRE_CANT && ok1 != FIRE_ILLEGAL && PrimaryWeapon != NULL && PrimaryWeapon->WarheadPtr != NULL && PrimaryWeapon->WarheadPtr->Armor_Modifier(armor) > 0;
				bool const secondary_able = ok != FIRE_CANT && ok != FIRE_ILLEGAL && SecondaryWeapon != NULL && SecondaryWeapon->WarheadPtr != NULL && SecondaryWeapon->WarheadPtr->Armor_Modifier(armor) > 0;
				bool const in_range = In_Range(target, TertiaryWeapon::Slot);
				int const w3 = TertiaryWeapon::Weight(tertiary->WarheadPtr->Armor_Modifier(armor), in_range);
				if (TertiaryWeapon::Selected(std::max(w1, w2), w3, in_range, primary_able || secondary_able)) {
					return(TertiaryWeapon::Slot);
				}
			}
		}
	}

	/*
	**	Return with the weapon identifier that should be used to fire upon the
	**	candidate target.
	*/
	if (!webby1 && !webby2) {
		if (w2 > w1) return(1);
		if (w2 == w1 && ok == FIRE_REARM && (ok1 == FIRE_CANT || ok1 == FIRE_ILLEGAL)) {
			return(1);
		}
		return(0);
	}

	FootClass const * const self_foot = Is_Foot() ? static_cast<FootClass const *>(this) : NULL;
	bool const scripted_waypt = Session.Type == GAME_NORMAL
		&& House != NULL && !House->Is_Human_Player()
		&& self_foot != NULL && self_foot->Team != NULL
		&& self_foot->Team->Class != NULL && !self_foot->Team->Class->IsAutocreate
		&& self_foot->Team->Script != NULL
		&& self_foot->Team->Script->Get_Current_Mission().Mission == TMISSION_ATT_WAYPT;
	bool scripted_ground = false;
	if (scripted_waypt && object == NULL) {
		CellClass const * const cell = target->As_CellClass();
		if (cell != NULL) {
			bool const is_cliff = IsometricTileTypeClass::DestroyableCliffs >= ISOTILE_FIRST
				&& (cell->ITType == IsometricTileTypeClass::DestroyableCliffs
					|| cell->ITType == IsometricTileTypeClass::DestroyableCliffs + DESTROYABLE_CLIFFS_COUNT - 1);
			scripted_ground = !is_cliff && !cell->IsUnderBridge && !cell->Is_Overlay_Low_Bridge();
		}
	}
	InfantryClass const * inf = dynamic_cast<InfantryClass const *>(object);
	bool const is_web_target = WebTarget::Wanted(
		inf != NULL,
		object != NULL && House != NULL && House->Is_Ally(object),
		inf != NULL && inf->Is_Immobilized(),
		inf != NULL && inf->Class->IsWebImmune,
		scripted_ground,
		scripted_waypt);

	return(is_web_target == webby2);
}


bool TechnoClass::Weapon_May_Hit_Layer(AbstractClass const * target, int which) const
{
	if (target == NULL) {
		return(false);
	}
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
	return(WallTarget::Weapon_May_Hit_Layer(
		weapon != NULL,
		weapon != NULL && weapon->IsSpawner,
		weapon != NULL && weapon->Bullet != NULL,
		weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsAntiAircraft,
		weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsAntiGround,
		target->In_Air(),
		target->On_Ground(),
		target->What_Am_I() == RTTI_CELL));
}


bool TechnoClass::Has_Weapon_That_May_Hit_Layer(AbstractClass const * target) const
{
	if (target == NULL) {
		return(false);
	}
	if (Weapon_May_Hit_Layer(target, 0) || Weapon_May_Hit_Layer(target, 1)) {
		return(true);
	}
	if (RTTI == RTTI_UNIT && !TClass->IsTertiaryIndependent && Weapon_May_Hit_Layer(target, TertiaryWeapon::Slot)) {
		return(true);
	}
	return(false);
}


bool TechnoClass::May_Never_Hit_Target(AbstractClass const * target) const
{
	if (target == NULL) {
		return(false);
	}
	bool const check_tertiary = RTTI == RTTI_UNIT && !TClass->IsTertiaryIndependent;
	return(WallTarget::May_Never_Hit_Slots(
		TClass->IsHunterSeeker,
		Get_Class_Weapon_Data(0)->Weapon != NULL,
		Weapon_May_Hit_Layer(target, 0),
		Get_Class_Weapon_Data(1)->Weapon != NULL,
		Weapon_May_Hit_Layer(target, 1),
		check_tertiary,
		check_tertiary && Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon != NULL,
		check_tertiary && Weapon_May_Hit_Layer(target, TertiaryWeapon::Slot)));
}


/***********************************************************************************************
 * TechnoClass::How_Many_Survivors -- Determine the number of survivors to escape.             *
 *                                                                                             *
 *    This routine will determine the number of survivors that should run from this object     *
 *    when it is destroyed.                                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the maximum number of survivors that should run from this object      *
 *          when the object gets destroyed.                                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/04/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::How_Many_Survivors(void) const
{
	return(CrewCount::Survivor_Count(TClass->IsCrew, TClass->CrewCount));
}


/***********************************************************************************************
 * TechnoClass::Combat_Damage -- Fetch the amount of damage infliced by the specified weapon.  *
 *                                                                                             *
 *    This routine will examine the specified weapon of this object and determine how much     *
 *    damage it could inflict -- best case.                                                    *
 *                                                                                             *
 * INPUT:   which -- Which weapon to consider. If -1 is specified, then the average of both    *
 *                   weapon types (if present) is returned.                                    *
 *                                                                                             *
 * OUTPUT:  Returns with the combat damage that could be inflicted by the specified weapon.    *
 *                                                                                             *
 * WARNINGS:   This routine could return a negative number if a medic is scanned.              *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/16/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Combat_Damage(int which) const
{
	int divisor = 0;
	int value = 0;

	if (which == 0 || which == -1) {
		if (PrimaryWeapon != NULL) {
			value += PrimaryWeapon->Attack;
			value += PrimaryWeapon->AmbientDamage;
			divisor = 1;
		}
	}

	if (which == 1 || which == -1) {
		if (SecondaryWeapon != NULL) {
			value += SecondaryWeapon->Attack;
			value += SecondaryWeapon->AmbientDamage;
			divisor += 1;
		}
	}

	// The tertiary weapon is asked for by number only; the average of the first two is unchanged.
	if (which == TertiaryWeapon::Slot) {
		WeaponTypeClass const * tertiary = Get_Class_Weapon_Data(which)->Weapon;
		if (tertiary != NULL) {
			return(tertiary->Attack + tertiary->AmbientDamage);
		}
	}

	if (divisor > 1) {
		return(value / divisor);
	}
	return(value);
}


bool TechnoClass::Is_Tiberium_Healable(void) const
{
	return(TClass->IsTiberiumHeal || Has_Ability(ABILITY_TIBERIUM_HEAL));
}


bool TechnoClass::Is_Tiberium_Friendly(void) const
{
	if (TClass->IsTiberiumHeal || Has_Ability(ABILITY_TIBERIUM_HEAL) || Has_Ability(ABILITY_TIBERIUM_PROOF)) {
		return(true);
	}
	return(RTTI == RTTI_INFANTRY && ((InfantryClass const *)this)->Class->IsTiberiumProof);
}


bool TechnoClass::Is_Tiberium_Healer(void) const
{
	WeaponTypeClass const * weapon = PrimaryWeapon;
	return(weapon != NULL && weapon->Attack > 0 && weapon->WarheadPtr != NULL && weapon->WarheadPtr->TiberiumFriendlyHeal > 0);
}


unsigned char TechnoClass::Heal_Kind(int which) const
{
	if (Combat_Damage(which) >= 0) {
		return(HealerTriage::KIND_NONE);
	}
	WeaponTypeClass const * weapon = NULL;
	if (which >= 0) {
		weapon = Get_Class_Weapon_Data(which)->Weapon;
	} else {
		weapon = PrimaryWeapon != NULL ? PrimaryWeapon : SecondaryWeapon;
	}
	WarheadTypeClass const * wh = (weapon != NULL) ? weapon->WarheadPtr : NULL;
	return(HealerTriage::Classify(
		true,
		wh != NULL,
		wh != NULL && wh->Modifier[ARMOR_NONE] > 0.0,
		wh != NULL && wh->Modifier[ARMOR_STEEL] > 0.0,
		RTTI == RTTI_INFANTRY,
		wh != NULL && wh->IsTiberiumHealOnly));
}


bool TechnoClass::Can_Heal_Target(TechnoClass const * target, int which) const
{
	if (target == NULL || target == this || !target->IsActive || target->IsInLimbo || target->Strength <= 0) {
		return(false);
	}
	unsigned char const kind = Heal_Kind(which);
	if (kind == HealerTriage::KIND_NONE) {
		return(false);
	}
	bool const is_aircraft = (target->RTTI == RTTI_AIRCRAFT);
	bool const altitude_ok = is_aircraft
		&& CarryallRules::Allied_Healer_Altitude_OK(target->HeightAGL, static_cast<AircraftClass const *>(target)->Is_Low_Loaded_Carryall());
	bool const on_building = is_aircraft && Map[target->Center_Coord()].Cell_Building() != NULL;
	return(HealerTriage::Can_Treat_Kind(
		kind,
		target->RTTI == RTTI_INFANTRY,
		is_aircraft,
		target->Considered_Vehicle(),
		target->Not_Underground(),
		altitude_ok,
		on_building,
		target->Is_Tiberium_Healable()));
}


namespace
{
	HealerTriage::Patient Make_Patient_Info(TechnoClass const * healer, TechnoClass const * target, Coord const & from)
	{
		HealerTriage::Patient p;
		p.Strength = target->Strength;
		p.MaxStrength = std::max(1, (int)target->TClass->MaxStrength);
		p.DistanceLeptons = (from != COORD_NONE) ? from.Distance_To(target->Center_Coord()) : healer->Distance_To(target);
		p.WeaponRangeLeptons = std::max(healer->Weapon_Range(0), healer->Weapon_Range(1));
		p.Cost = target->TClass->Raw_Cost();
		p.VeteranRank = target->Veterancy.Is_Elite() ? 2 : (target->Veterancy.Is_Veteran() ? 1 : 0);
		p.IsConditionRed = target->HealthRatio <= Rule->ConditionRed;
		p.IsConditionYellow = target->HealthRatio <= Rule->ConditionYellow;
		p.Engaged = target->TarCom != NULL;
		if (!healer->Is_Tiberium_Friendly()) {
			CellClass const & cell = Map[target->Center_Coord()];
			p.OnDamagingHazard = cell.Tiberium_Type_Here() != TIBERIUM_NONE;
		}
		return(p);
	}
}


int TechnoClass::Patient_Triage_Score(TechnoClass const * target, Coord const & from) const
{
	if (target == NULL) {
		return(0);
	}
	return(HealerTriage::Patient_Score(Make_Patient_Info(this, target, from)));
}


// Unit_Draw_Voxel puts the turret pivot TurretOffset along the hull; only a unit with BarrelOffset= mounts its weapon to match, others keep the original turret-facing offset.
static int Hull_Turret_Offset(TechnoClass const * techno)
{
	UnitClass const * unit = (techno->RTTI == RTTI_UNIT) ? dynamic_cast<UnitClass const *>(techno) : NULL;
	if (unit == NULL || unit->Class == NULL) return(0);
	TPoint3D<int> const & root = unit->Class->BarrelOffset;
	return((root.X != 0 || root.Y != 0 || root.Z != 0) ? unit->Class->TurretOffset : 0);
}


// A sprite-bodied unit (the Titan) draws its voxel barrel with the tip at the FireFLH point, so the barrel length does not reach past it.
extern void Note_Twin_Rail(ParticleSystemClass const &, Coord const &);

static int Barrel_Reach(TechnoClass const * techno, WeaponDataStruct const * weapon)
{
	UnitClass const * unit = (techno->RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(techno) : NULL;
	if (unit != NULL && unit->Class != NULL && !unit->Class->IsVoxel) {
		return(0);
	}
	return(weapon->BarrelLength);
}


// A sprite-bodied unit's voxel barrel (the Titan): its muzzle in leptons of the barrel's draw frame (barreltip.h); false when there is none.
static bool Sprite_Barrel_Muzzle(TechnoClass const * techno, BarrelTip::Point & muzzle)
{
	UnitClass const * unit = (techno->RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(techno) : NULL;
	if (unit == NULL || unit->Class == NULL || unit->Class->IsVoxel || !unit->Class->IsTurretEquipped) {
		return(false);
	}
	VoxelDataStruct const & barrel = unit->Class->AuxVoxel2;
	if (barrel.VoxLib == NULL || barrel.MotLib == NULL || barrel.VoxLib->Load_Failed() || barrel.VoxLib->Get_Layer_Count() == 0
		|| barrel.MotLib->Get_Layer_Count() == 0 || barrel.MotLib->Get_Frame_Count() == 0) {
		return(false);
	}
	VoxelLibrary::LayerInfoStruct const & info = barrel.VoxLib->Get_Layer_Info(0, 0);
	Vector3 const & lo = info.BoxCorner[VOXEL_BOUNDS_BBL];
	Vector3 const & hi = info.BoxCorner[VOXEL_BOUNDS_TFR];
	Matrix3D const & motion = barrel.MotLib->Get_Layer_Matrix(0, 0);
	float m[3][4];
	for (int r = 0; r < 3; r++) {
		m[r][0] = motion[r].X;
		m[r][1] = motion[r].Y;
		m[r][2] = motion[r].Z;
		m[r][3] = motion[r].W;
	}
	muzzle = BarrelTip::Muzzle(BarrelTip::Point{ lo.X, lo.Y, lo.Z }, BarrelTip::Point{ hi.X, hi.Y, hi.Z }, m);
	return(true);
}


/***********************************************************************************************
 * TechnoClass::Fire_Coord -- Determine the coordinate where bullets appear.                   *
 *                                                                                             *
 *    This routine will determine the coordinate to use when this object fires. The coordinate *
 *    is the location where bullets appear (or fire effects appear) when the object fires      *
 *    its weapon.                                                                              *
 *                                                                                             *
 * INPUT:   which -- Which weapon is the coordinate to be calculated for? 0 means primary      *
 *                   weapon, 1 means secondary weapon.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with the coordinate that any bullets fired from the specified weapon       *
 *          should appear.                                                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
Coord TechnoClass::Fire_Coord(int which) const
{
	return(Fire_Coord_Internal(which, false));
}


/// <summary>
/// The same place with visual off. With it on, the tip of the barrel as it is drawn on this computer, for pictures only.
/// </summary>
Coord TechnoClass::Fire_Coord_Internal(int which, bool visual) const
{
	TechnoTypeClass const * tclass = TClass;
	WeaponDataStruct const * weapon = Get_Class_Weapon_Data(which);

	int flhx = weapon->FireFLH.X;
	int flhy = weapon->FireFLH.Y;
	int flhz = weapon->FireFLH.Z;

	int const hull_offset = Hull_Turret_Offset(this);

	Matrix3D matrix;
	matrix.Make_Identity();

	/*
	 * A sprite-bodied unit's voxel barrel (the Titan) is placed as Unit_Draw_Shape draws it: the turret
	 * pivot TurretOffset along the hull, the barrel model where its motion file puts it, raised about
	 * the FLH point (the draw's whole-unit FLH / 8). The muzzle is the model's far end, not FLH + length.
	 */
	BarrelTip::Point muzzle;
	if (visual && Sprite_Barrel_Muzzle(this, muzzle)) {
		float const pivot_x = static_cast<float>((flhx / BarrelTip::LEPTONS_PER_UNIT) * BarrelTip::LEPTONS_PER_UNIT);
		float const pivot_z = static_cast<float>((flhz / BarrelTip::LEPTONS_PER_UNIT) * BarrelTip::LEPTONS_PER_UNIT);
		BarrelTip::Point const reach = BarrelTip::From_Pivot(muzzle, pivot_x, pivot_z);
		matrix.Rotate_Z(PrimaryFacing.Current().As_Radian32());
		matrix.Translate_X(static_cast<float>((tclass->TurretOffset / BarrelTip::LEPTONS_PER_UNIT) * BarrelTip::LEPTONS_PER_UNIT));
		matrix.Rotate_Z(Turret_Facing().As_Radian32() - PrimaryFacing.Current().As_Radian32());
		matrix.Translate(pivot_x, 0.0f, pivot_z);
		matrix.Rotate_Y(-static_cast<UnitClass const *>(this)->Sprite_Barrel_Pitch().As_Radian32());
		matrix.Translate(reach.X, reach.Y, reach.Z);
		Vector3 const tipvec = matrix * Vector3(0, 0, 0);
		return(Coord(tipvec.X, -tipvec.Y, tipvec.Z) + Render_Coord());
	}

	if (hull_offset != 0) {
		matrix.Rotate_Z(PrimaryFacing.Current().As_Radian32());
		matrix.Translate_X(hull_offset);
		matrix.Rotate_Z(Turret_Facing().As_Radian32() - PrimaryFacing.Current().As_Radian32());
	} else {
		matrix.Rotate_Z(Turret_Facing().As_Radian32());
	}
	matrix.Translate(flhx + tclass->TurretOffset - hull_offset, flhy * (BurstIndex % 2 != 0 ? -1 : 1), flhz + weapon->BarrelThickness);
	matrix.Rotate_Y(-BarrelPitch.Current().As_Radian32());
	matrix.Translate(Barrel_Reach(this, weapon), 0, 0);

	Vector3 firevec = matrix * Vector3(0, 0, 0);
	Coord coord(firevec.X, -firevec.Y, firevec.Z);

	return(coord + Render_Coord());
}


/// <summary>
/// Fetches the coordinate that a weapon is mounted at.
/// This is where a projectile is created, and where a firing solution is measured from. The
/// barrel is deliberately not accounted for, so the coordinate holds still as the weapon
/// elevates -- unlike Fire_Coord, which follows the muzzle. A burst weapon alternates between
/// its left and right mounting on successive shots.
/// </summary>
/// <param name="which">Which of the object's weapons to fetch the mounting for.</param>
/// <returns>Returns with the coordinate the projectile should be created at.</returns>
Coord TechnoClass::Turret_Coord(int which) const
{
	TechnoTypeClass const * tclass = TClass;
	WeaponDataStruct const * weapon = Get_Class_Weapon_Data(which);

	int flhx = weapon->FireFLH.X;
	int flhy = weapon->FireFLH.Y;
	int flhz = weapon->FireFLH.Z;

	Matrix3D matrix;
	double angle = 0;
	FootClass const * foot = dynamic_cast<FootClass const *>(this);

	if (foot != NULL) {
		matrix = foot->Locomotion->Draw_Matrix(NULL);
		angle = PrimaryFacing.Current().As_Radian32();
	} else {
		matrix.Make_Identity();
	}

	int const hull_offset = Hull_Turret_Offset(this);
	if (hull_offset != 0) {
		matrix.Translate_X(hull_offset);
	}
	matrix.Rotate_Z(Turret_Facing().As_Radian32() - angle);
	matrix.Translate(flhx + tclass->TurretOffset - hull_offset, flhy * (BurstIndex % 2 != 0 ? -1 : 1), flhz);

	Vector3 firevec = matrix * Vector3(0, 0, 0);
	Coord coord(firevec.X, -firevec.Y, firevec.Z);

	return(Render_Coord() + coord);
}


#ifdef _DEBUG
/***********************************************************************************************
 * TechnoClass::Debug_Dump -- Displays the base class data to the monochrome screen.           *
 *                                                                                             *
 *    This routine is used to dump the status of the object class to the monochrome screen.    *
 *    This display can be used to track down or prevent bugs.                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Debug_Dump(MonoClass * mono) const
{
	mono->Set_Cursor(10, 7);mono->Printf("%2d", Fetch_Rate());
	mono->Set_Cursor(14, 7);mono->Printf("%2d", Fetch_Stage());
	mono->Set_Cursor(49, 1);mono->Printf("%3d", Ammo);
	mono->Set_Cursor(71, 1);mono->Printf("$%4d", PurchasePrice);
	mono->Set_Cursor(54, 1);mono->Printf("%3d", (int)Arm);
	if (Cargo.Is_Something_Attached()) {
		mono->Set_Cursor(1, 5);mono->Printf("%08X", Cargo.Attached_Object());
	}
	if (TarCom != NULL) {
		mono->Set_Cursor(29, 3);mono->Printf("%08X", TarCom);
	}
	if (SuspendedTarCom != NULL) {
		mono->Set_Cursor(38, 3);mono->Printf("%08X", SuspendedTarCom);
	}
	if (ArchiveTarget != NULL) {
		mono->Set_Cursor(69, 5);mono->Printf("%08X", ArchiveTarget);
	}
	mono->Set_Cursor(47, 3);mono->Printf("%02X:%02X", PrimaryFacing.Current(), PrimaryFacing.Desired());
	mono->Set_Cursor(64, 1);mono->Printf("%d(%d)", Cloak, CloakingDevice.Fetch_Stage());

	mono->Fill_Attrib(14, 15, 12, 1, IsUseless ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(14, 16, 12, 1, IsTickedOff ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(14, 17, 12, 1, IsCloakable ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(27, 13, 12, 1, IsLeader ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(27, 14, 12, 1, IsALoaner ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(27, 15, 12, 1, IsLocked ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(27, 16, 12, 1, IsInRecoilState ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(27, 17, 12, 1, IsTethered ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(40, 13, 12, 1, IsOwnedByPlayer ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(40, 14, 12, 1, IsDiscoveredByPlayer ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(40, 15, 12, 1, IsDiscoveredByComputer ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(40, 16, 12, 1, IsALemon ? MonoClass::INVERSE : MonoClass::NORMAL);

	BASECLASS::Debug_Dump(mono);
}
#endif


/// <summary>
/// Initializes owner-related state for the object.
/// Sets IsOwnedByPlayer from whether the object's house answers to the local player.
/// </summary>
void TechnoClass::Init(void)
{
	if (House != NULL) {
		IsOwnedByPlayer = House->Is_Player_Control();
	}
}


/// <summary>
/// Destroys the techno object and unlinks it from the game.
/// The object gives up its house and drops out of the global techno lists that were holding
/// it.
/// </summary>
TechnoClass::~TechnoClass(void)
{
	Release_Spawner_Aircraft(false);
	AIVision::Forget_Object(this);
	AIDefend::Forget(this);
	House=0;
	Technos.Delete(this);
	SimCache::On_Techno_Destroyed(this);
	HousePtrTracker.Delete(this);
}


/***********************************************************************************************
 * TechnoClass::Time_To_Build -- Determines the time it would take to build this.              *
 *                                                                                             *
 *    Use this routine to determine the amount of time it would take to build an object of     *
 *    this type.                                                                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the time it should take (unmodified by outside factors) to build      *
 *          this object. The time is expressed in game frames.                                 *
 *                                                                                             *
 * WARNINGS:   The time will usually be modified by power status and handicap rating for the   *
 *             owning house. The value returned is merely the raw unmodified time to build.    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *   09/27/1996 JLB : Takes into account the power availability.                               *
 *=============================================================================================*/
int TechnoClass::Time_To_Build(void) const
{
	return(Time_To_Build_For(*Techno_Type_Class(), *House));
}


/// <summary>
/// The time in game frames the house would take to build one object of the type now, as
/// TechnoClass::Time_To_Build gives it for an object the house owns: build speed bias, power,
/// factory count and the wall coefficient applied.
/// </summary>
int TechnoClass::Time_To_Build_For(TechnoTypeClass const & type, HouseClass const & house)
{
	int val = type.Time_To_Build();

	val *= house.BuildSpeedBias;
	val = BuildTimeMult::Apply(val, type.BuildTimeMultiplier);
	if (type.RTTI == RTTI_UNITTYPE) {
		val = BuildTimeMult::Apply(val, house.Unit_Build_Speed_Multiplier());
	}

	/*
	**	Adjust the time to build based on the power output of the owning house.
	*/
	double power = house.Power_Fraction();
	if (power > 1.0) power = 1.0;
	if (power < 1.0 && power > Rule->BestLowPowerBuildRateCoefficient) power = Rule->BestLowPowerBuildRateCoefficient;
	if (power < Rule->WorstLowPowerBuildRateCoefficient) power = Rule->WorstLowPowerBuildRateCoefficient;
	power = std::max(power, Rule->MinLowPowerProductionSpeed);
	val /= power;

	// Barracks and war factories each build in a queue of their own under the queue rule, side by side. Construction Yards and helipads share one queue each, which several of them speed up by the multiple factory bonus.
	bool const own_queue = house.Has_Build_Queues() && (type.RTTI == RTTI_INFANTRYTYPE || type.RTTI == RTTI_UNITTYPE);
	val *= BuildQueue::Time_Scale(own_queue ? 1 : house.Factory_Count(type.RTTI), Rule->MultipleFactory);
	if (type.RTTI == RTTI_BUILDINGTYPE && ((BuildingTypeClass const &)type).IsWall) {
		val *= Rule->WallBuildSpeedCoefficient;
	}

	// A human player buys a wall or pavement cell at a time under the Definitive rules, so the time is the cell's share of the purchase's.
	if (type.RTTI == RTTI_BUILDINGTYPE) {
		int const cells = ((BuildingTypeClass const &)type).Cells_Priced(&house);
		if (cells > 1) {
			val = WallCost::Cell_Build_Time(val, cells, FactoryClass::STEP_COUNT);
		}
	}
	return(val);
}


/***********************************************************************************************
 * TechnoClass::Revealed -- Handles revealing an object to the house specified.                *
 *                                                                                             *
 *    When a unit moves out from under the shroud or when it gets delivered into already       *
 *    explored terrain, then it must be "revealed". Objects that are revealed may be           *
 *    announced to the player. The discovered bit updated accordingly.                         *
 *                                                                                             *
 * INPUT:   house -- The house that this object is revealed to.                                *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1994 JLB : Created.                                                                 *
 *   12/27/1994 JLB : Discovered trigger event processing.                                     *
 *=============================================================================================*/
bool TechnoClass::Revealed(HouseClass * house)
{
	if (house == PlayerPtr && IsDiscoveredByPlayer) return(false);
	if (house != PlayerPtr) {
		if (IsDiscoveredByComputer) return(false);
		IsDiscoveredByComputer = true;
	}

	if (BASECLASS::Revealed(house)) {

		/*
		**	An enemy object that is discovered will go into hunt mode if
		**	its current mission is to ambush.
		*/
		if (!House->Is_Human_Player() && Mission == MISSION_AMBUSH) {
			Assign_Mission(MISSION_HUNT);
		}

		if (house == PlayerPtr) {
			IsDiscoveredByPlayer = true;
			// In a network match only a structure asks for a new count: it is revealed on every machine in the same frame.
			if (RTTI == RTTI_BUILDING || Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
				House->RecalcPower = true;
				House->RecalcRadar = true;
			}

			// Between machines only what a computer owns is announced, so that every machine answers alike.
			bool const is_own = (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) ? IsOwnedByPlayer : House->Is_Human_Player();
			if (!is_own) {

				/*
				**	If there is a trigger event associated with this object, then process
				**	it for discovery purposes.
				*/
				if (!ScenarioInit && Tag != NULL) {
					Tag->Spring(TEVENT_DISCOVERED, this);
				}

				/*
				**	Alert the enemy house to presence of the friendly side.
				*/
				House->IsDiscovered = true;
			}

			// Outside a campaign every object looks and Sight_From decides whose shroud
			// lifts, so an ally's placed structure reveals for the player; a campaign keeps
			// the look to the player's own objects so discovery does not chain through an
			// allied base.
			if (IsOwnedByPlayer || Session.Type != GAME_NORMAL) {
				Look();
			}
		} else {
			IsDiscoveredByComputer = true;
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * TechnoClass::Hidden -- Returns the object back into the hidden state.                       *
 *                                                                                             *
 *    This routine is called for every object that returns to the darkness shroud or when      *
 *    it gets destroyed. This also occurs when an object enters another (such as infantry      *
 *    entering a transport helicopter).                                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Hidden(void)
{
	if (!IsDiscoveredByPlayer) return;
	if (!House->Is_Human_Player()) {
		IsDiscoveredByPlayer = false;
	}
}


/***********************************************************************************************
 * TechnoClass::Mark -- Handles marking of techno objects.                                     *
 *                                                                                             *
 *    On the Techno-level, marking handles transmission of the redraw command to any object    *
 *    that it is 'connected' with. This only occurs during loading and unloading.              *
 *                                                                                             *
 * INPUT:   mark  -- The marking method. This routine just passes this on to base classes.     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Mark(MarkType mark)
{
	if (BASECLASS::Mark(mark)) {

		/*
		**	When redrawing an object, if there is another object tethered to this one,
		**	redraw it as well.
		*/
		if (IsTethered) {
			Transmit_Message(RADIO_REDRAW);
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * TechnoClass::Receive_Message -- Handles inbound message as appropriate.                     *
 *                                                                                             *
 *    This routine is used to handle inbound radio messages. It only handles those messages    *
 *    that deal with techno objects. Typically, these include loading and unloading.           *
 *                                                                                             *
 * INPUT:   from     -- Pointer to the originator of the radio message.                        *
 *                                                                                             *
 *          message  -- The inbound radio message.                                             *
 *                                                                                             *
 *          param    -- Reference to optional parameter that might be used to transfer         *
 *                      more information than is possible with the simple radio message        *
 *                      type.                                                                  *
 *                                                                                             *
 * OUTPUT:  Returns with the radio response.                                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *   06/17/1995 JLB : Handles tether contact messages.                                         *
 *=============================================================================================*/
RadioMessageType TechnoClass::Receive_Message(RadioClass * from, RadioMessageType message, intptr_t & param)
{
	switch (message) {

		/*
		**	Just received instructions to attack the specified target.
		*/
		case RADIO_ATTACK_THIS:
			if (PrimaryWeapon != NULL) {
				Assign_Target((AbstractClass *)param);
				Assign_Mission(MISSION_ATTACK);
				return(RADIO_ROGER);
			}
			break;

		/*
		**	Establish a tethered connection to the object in radio contact.
		*/
		case RADIO_TETHER:
			if (!IsTethered) {
				IsTethered = true;
				Transmit_Message(RADIO_TETHER, from);
				return(RADIO_ROGER);
			}
			break;

		/*
		**	Break the tethered connection to the object in radio contact.
		*/
		case RADIO_UNTETHER:
			if (IsTethered) {
				IsTethered = false;
				Transmit_Message(RADIO_UNTETHER, from);
				return(RADIO_ROGER);
			}
			break;

		/*
		**	A tethered unit has reached it's destination. All is
		**	clear, so radio contact can be broken.
		*/
		case RADIO_UNLOADED:
			Transmit_Message(RADIO_UNTETHER, from);
			return(Transmit_Message(RADIO_OVER_OUT, from));

		/*
		**	When this message is received, it means that the other object
		**	has already turned its radio off. Turn this radio off as well.
		*/
		case RADIO_OVER_OUT:
			Transmit_Message(RADIO_UNTETHER, from);
			BASECLASS::Receive_Message(from, message, param);
			return(RADIO_ROGER);

		/*
		**	Request to be informed when unloaded. This message is transmitted
		**	by the transport unit to the transported unit as it is about to be
		**	unloaded. It is saying, "All is clear. Drive off now."
		*/
		case RADIO_UNLOAD:
		case RADIO_BACKUP_NOW:
		case RADIO_HOLD_STILL:
			Transmit_Message(RADIO_TETHER, from);
			BASECLASS::Receive_Message(from, message, param);
			return(RADIO_ROGER);

		/*
		**	Handle reloading one ammo point for this unit.
		*/
		case RADIO_RELOAD:
			if (Ammo == TClass->MaxAmmo) return(RADIO_NEGATIVE);
			Ammo++;
			return(RADIO_ROGER);

		/*
		**	Handle repair of this unit.
		*/
		case RADIO_REPAIR:
			LimpetType = 0;
			LimpetSpeedFactor = 0;

			PrimaryFacing.Set_ROT(TClass->ROT);
			SecondaryFacing.Set_ROT(TClass->ROT);

			/*
			**	If it's a mine layer, re-arm him if he's empty. This always takes precedence
			**	over repair, since this operation is free. If it is still damaged, stay in
			**	repair so hull restoration follows rearming.
			*/
			if (TClass->IsManualReload && TClass->MaxAmmo > 0 && Ammo < TClass->MaxAmmo) {
				Ammo = TClass->MaxAmmo;
				return(HealthRatio < Rule->ConditionGreen ? RADIO_ROGER : RADIO_ALL_DONE);
			}

			/*
			**	Determine if this unit can be repaired becaause it is under strength. If so, then
			**	proceed with the repair process.
			*/
			if (HealthRatio < Rule->ConditionGreen) {
				int cost = TClass->Repair_Cost();
				int step = TClass->Repair_Step();
				step = std::max(step, 1);

				/*
				**	If there is sufficient money to repair the unit one step, then do so.
				**	Otherwise return with a "can't complete" radio response.
				*/
				if (House->Available_Money() >= cost) {
					if (cost != 0) {
						House->Spend_Money(cost);
					}
					Strength += step;

					if (HealthRatio > Rule->ConditionYellow || HeightAGL < -10) {
						if (ParticleSystems[ATTACHED_PARTICLE_DAMAGE]) {
							ParticleSystems[ATTACHED_PARTICLE_DAMAGE]->Delete_Me();
						}
					}

					/*
					**	Return with either an all ok or mission accomplished radio message. This
					**	lets the repairing object know if it should abort the repair control process
					**	or continue it.
					*/
					if (HealthRatio < Rule->ConditionGreen) {
						return(RADIO_ROGER);
					} else {
						Strength = TClass->MaxStrength;
						return(RADIO_ALL_DONE);
					}
				} else {
					return(RADIO_CANT);
				}
			}
			return(RADIO_NEGATIVE);

		default:
			break;
	}
	return(BASECLASS::Receive_Message(from, message, param));
}


/// <summary>
/// Cloaks this object if it is standing somewhere that will hide it.
/// This routine is called as the object settles into cloaking cover. Everything that was
/// shooting at it is told to re-acquire it afterwards, so that an attacker which can still
/// sense the object does not simply lose track of it.
/// </summary>
void TechnoClass::Try_To_Cloak(void)
{
	int i;

	CellClass & cell = Map[Center_Coord().As_Cell()];
	if (cell.Is_Cloaked(House->HeapID) && Is_Ready_To_Cloak()) {
		DynamicVectorClass<TechnoClass *> targeting_me;
		for (i = Technos.Count() - 1; i >= 0; i--) {
			TechnoClass * tech = Technos[i];
			if (tech->TarCom == this) {
				if (Map[Center_Coord()].Is_Sensed(tech->House->HeapID) || tech->House == House) {
					targeting_me.Add(tech);
				}
			}
		}
		Do_Cloak();
		for (i = targeting_me.Count() - 1; i >= 0; i--) {
			targeting_me[i]->Assign_Target(this);
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Per_Cell_Process -- Handles once-per-cell operations for techno type objects.  *
 *                                                                                             *
 *    This routine handles marking a game object as not a loaner. It is set only if the unit   *
 *    is not player owned and is on the regular map. This is necessary so that enemy objects   *
 *    can exist off-map but as soon as they move onto the map, are flagged so that can never   *
 *    leave it again.                                                                          *
 *                                                                                             *
 * INPUT:   why   -- Specifies the circumstances under which this routine was called.          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *   10/26/94   JLB : Handles scanner units.                                                   *
 *   12/27/1994 JLB : Checks for an processes any trigger in cell.                             *
 *=============================================================================================*/
void TechnoClass::Per_Cell_Process(PCPType why)
{
	if (why == PCP_END) {
		Cell cell = Center_Coord().As_Cell();

		Try_To_Cloak();

		if (Tag != NULL) {
			Tag->Spring(TEVENT_NEAR_WAYPOINT, this);
		}

		/*
		**	When enemy units enter the proper map area from off map, they are
		**	flagged so that they won't travel back off the map again.
		*/
		if (!IsLocked && Map.In_Local_Radar(cell)) {
	  		IsLocked = true;
		}

		/*
		**	If this object somehow moves into mapped terrain, but is not yet
		**	discovered, then flag it to be discovered.
		*/
		if (!IsDiscoveredByPlayer) {
			if (Session.Type == GAME_SKIRMISH && !RuleGate::Skirmish_Reveals_On_Move()) {
				if (Map[cell].IsVisible) {
					Revealed(PlayerPtr);
				}
			} else if (Session.Type != GAME_NORMAL) {
				Revealed(PlayerPtr);
			} else {
				Revealed_If_Seen_By_Player();
			}
		}

		Map[cell].Trigger_Veins();
	}
}


namespace {

// Set around the selection box calls while the HD indicators draw the brackets (unitind.h).
struct HdBracketType
{
	bool On = false;
	bool Rear = false;
	bool OnBridge = false;
	int BaseZ = 0;
	unsigned Rgb = 0xF4F8FC;
	float Alpha = 1.0f;
};
HdBracketType _HdBracket;

struct HdBracketScope
{
	HdBracketScope(int color, bool hd, bool rear, int base_z = 0, bool on_bridge = false)
	{
		_HdBracket.On = hd;
		_HdBracket.Rear = rear;
		_HdBracket.OnBridge = on_bridge;
		_HdBracket.BaseZ = base_z;
		_HdBracket.Rgb = (color == YELLOW) ? 0xFFE866 : (color == BLACK ? 0x4A5560 : 0xF4F8FC);
		_HdBracket.Alpha = (color == BLACK ? 0.6f : 1.0f) * (rear ? 0.6f : 1.0f);
	}
	~HdBracketScope() { _HdBracket.On = false; _HdBracket.Rear = false; _HdBracket.OnBridge = false; }
};

HudAudioLogic::BridgeDepthKind Bridge_Depth_At(Coord const & coord, bool on_bridge)
{
	Cell const cid = coord.As_Cell();
	if (!Map.Is_Valid(cid)) {
		return on_bridge ? HudAudioLogic::BRIDGE_DEPTH_ROAD : HudAudioLogic::BRIDGE_DEPTH_NONE;
	}
	CellClass const & cell = Map[cid];
	CellClass const * const deck = cell.Get_Bridge_Deck_CellClass();
	if (on_bridge && (cell.Is_Overlay_Elevated_Rail() || (deck != NULL && deck->Is_Overlay_Elevated_Rail()))) {
		return HudAudioLogic::BRIDGE_DEPTH_ELEVATED_RAIL;
	}
	auto const is_rail_head = [](CellClass const & c) {
		if (IsometricTileTypeClass::TrainBridgeSet != ISOTILE_INVALID) {
			int const n = int(c.ITType) - int(IsometricTileTypeClass::TrainBridgeSet);
			if (n >= 0 && n < 6) return true;
		}
		if (IsometricTileTypeClass::NarrowBridgeSet != ISOTILE_INVALID) {
			int const n = int(c.ITType) - int(IsometricTileTypeClass::NarrowBridgeSet);
			if (n >= 24 && n < 36) return true;
		}
		return false;
	};
	// Rail bridge bank heads carry a dipped 3D trough (-4.15); match only when on the bridge or on the landward approach (never under a span).
	if (is_rail_head(cell) && (on_bridge || (!cell.IsBridgeDeck && deck == NULL))) {
		return HudAudioLogic::BRIDGE_DEPTH_RAIL_TROUGH;
	}
	if (on_bridge) {
		return HudAudioLogic::BRIDGE_DEPTH_ROAD;
	}
	// 2D low bridges and LowBridge3D shore ends do not set IsOnBridge, yet write -2.0..-2.25 depth.
	if (Overlay_Is_Any_Low_Bridge(cell.Overlay) || Low_Bridge_End_Index(cell.Overlay) > 0) {
		return HudAudioLogic::BRIDGE_DEPTH_ROAD;
	}
	return HudAudioLogic::BRIDGE_DEPTH_NONE;
}

float Rear_Bracket_Depth(Coord const & coord, Point2D const & pt)
{
	float const ground_row0 = static_cast<float>(pt.Y + TacticalMap->Z_Lepton_To_Pixel(coord.Z));
	return(HudAudioLogic::Rear_Bracket_Depth_Code(_HdBracket.Rear, ground_row0, coord.Z, _HdBracket.BaseZ, Bridge_Depth_At(coord, _HdBracket.OnBridge)));
}

// Sets the object the HD indicators draw for, so its bar and pips take its opacity (unitind.h).
struct HdObjectScope
{
	HdObjectScope(void const * owner, bool selected, bool hovered) : On(UnitInd_Active())
	{
		if (On) UnitInd_Begin_Object(owner, selected, hovered);
	}
	~HdObjectScope() { if (On) UnitInd_End_Object(); }
	bool On;
};

// The HD pip kind for a stock pip frame number; the medic cross shares a number with the ammo pip.
int Hd_Pip(int pip)
{
	return (pip >= UNITIND_PIP_EMPTY && pip <= UNITIND_PIP_BLUE) ? pip : UNITIND_PIP_GREEN;
}

void Draw_Fallback_Pip_Shape(ShapeSet const * shapes, int frame, Point2D const & pos, Rect const & rect)
{
	if (UnitInd_Active()) {
		VideoUiScope scope;
		Video_Ui_Scope_Rect(rect.X + pos.X - 16, rect.Y + pos.Y - 16, 32, 32);
		Draw_Shape(*LogicalSurface, *NormalDrawer, shapes, frame, pos, rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
	} else {
		Draw_Shape(*LogicalSurface, *NormalDrawer, shapes, frame, pos, rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
	}
}

void Draw_Single_Resource_Pip(Point2D const & pos, Rect const & rect, ShapeSet const * pip_shapes, int raw_pip_index)
{
	int const frame_count = (pip_shapes != NULL) ? pip_shapes->Get_Count() : 0;
	ResourcePips::ResolvedPip const resolved = ResourcePips::Resolve_Pip_Frame(raw_pip_index, frame_count, UnitInd_Active());
	if (resolved.UseHd) {
		UnitInd_Pip(pos, resolved.Frame);
	} else if (pip_shapes != NULL && resolved.Frame >= 0) {
		Draw_Fallback_Pip_Shape(pip_shapes, resolved.Frame, pos, rect);
	}
}

void Draw_Resource_Pip_Row(Point2D const & xy, Point2D const & offset, Rect const & rect, ShapeSet const * pip_shapes, int max_pips, StorageClass const & storage, int total_pips, bool is_weeder)
{
	if (max_pips <= 0) {
		return;
	}
	int const filled = std::clamp(total_pips, 0, max_pips);
	int index = 0;
	if (is_weeder) {
		int const weed_pip = (Rule != NULL) ? Rule->WeedPipIndex : ResourcePips::DEFAULT_WEED_PIP_INDEX;
		for (; index < filled; index++) {
			Draw_Single_Resource_Pip(xy + offset * index, rect, pip_shapes, weed_pip);
		}
	} else {
		ResourcePips::TypeSlot slots[ResourcePips::MAX_STORAGE_SLOTS]{};
		int const slot_count = std::clamp(std::max(4, Tiberiums.Count()), 4, ResourcePips::MAX_STORAGE_SLOTS);
		for (int slot = 0; slot < slot_count; slot++) {
			TiberiumClass const * tib = (slot < Tiberiums.Count()) ? Tiberiums[slot] : NULL;
			slots[slot].Amount = storage.Get_Amount(slot);
			slots[slot].PipIndex = (tib != NULL) ? tib->PipIndex : ResourcePips::Default_Pip_Index(slot);
			slots[slot].DrawOrder = (tib != NULL) ? tib->PipDrawOrder : ResourcePips::Default_Pip_Draw_Order(slot);
		}
		ResourcePips::DrawPlan const plan = ResourcePips::Allocate_Pips(slots, slot_count, filled);
		for (int k = 0; k < plan.SlotCount; k++) {
			for (int n = 0; n < plan.PipCount[k] && index < max_pips; n++, index++) {
				Draw_Single_Resource_Pip(xy + offset * index, rect, pip_shapes, plan.PipIndex[k]);
			}
		}
	}
	for (; index < max_pips; index++) {
		Draw_Single_Resource_Pip(xy + offset * index, rect, pip_shapes, PIP_EMPTY);
	}
}

}


// The height a building's selection box and health bar use: a lowered laser turret's are lower (turretsink.h, render only).
static int Drawn_Height(TechnoClass const * techno, int height)
{
	if (techno->RTTI != RTTI_BUILDING) {
		return(height);
	}
	float const scale = TurretSink::Pose(static_cast<BuildingClass const *>(techno)).HeightScale;
	return(scale < 1.0f ? static_cast<int>(static_cast<float>(height) * scale) : height);
}

namespace {

// A structure's model has no bounds here: Floating_3D_Lift_Y asks for its outline.
bool Query_3D_Standing_In(TechnoClass const * techno, float (&lo)[3], float (&hi)[3], bool & have_bounds, bool & is_building_mesh)
{
	have_bounds = false;
	is_building_mesh = false;
	if (techno == nullptr || techno->TClass == nullptr) {
		return false;
	}
	if (techno->RTTI == RTTI_BUILDING) {
		BuildingClass const * b = static_cast<BuildingClass const *>(techno);
		if (Building3D::Stands_In(*b)) {
			is_building_mesh = true;
			return true;
		}
		if (Vehicle3D::Stands_In(*b)) {
			char const * const model = (b->Class->UndeploysInto != NULL)
				? Vehicle3D::Look(*b, b->Class->UndeploysInto->Graphic_Name())
				: "LANDMINE";
			have_bounds = (model != nullptr) && GpuMesh_Bounds(model, lo, hi);
			return true;
		}
		return false;
	}
	if (techno->RTTI == RTTI_UNIT || techno->RTTI == RTTI_AIRCRAFT) {
		FootClass const * f = static_cast<FootClass const *>(techno);
		char const * const model = Vehicle3D::Look(*techno, techno->TClass->Graphic_Name());
		if (model != nullptr && Vehicle3D::Stands_In(*f, model)) {
			have_bounds = GpuMesh_Bounds(model, lo, hi);
			return true;
		}
		if (techno->RTTI == RTTI_UNIT && GpuSprite_Skip_Cpu && GpuMesh_Available() && f->Visual_Character() != VISUAL_HIDDEN) {
			UnitClass const * u = static_cast<UnitClass const *>(techno);
			if (u->Class != NULL && u->Class->IsLimpetDrone) {
				char const * const limpet_model = Vehicle3D::Look(*techno, "LIMPED");
				char const * const key = (limpet_model != nullptr && GpuMesh_Has_Model(limpet_model)) ? limpet_model : "LIMPED";
				if (GpuMesh_Has_Model(key)) {
					have_bounds = GpuMesh_Bounds(key, lo, hi);
					return true;
				}
			}
			if (u->Class != NULL && u->Class->IsHunterSeeker && u->DeathCounter < 0) {
				char const * const hs_model = Vehicle3D::Look(*techno, "GGHUNT");
				char const * const key = (hs_model != nullptr && GpuMesh_Has_Model(hs_model)) ? hs_model : "GGHUNT";
				if (GpuMesh_Has_Model(key)) {
					have_bounds = GpuMesh_Bounds(key, lo, hi);
					return true;
				}
			}
			if (f->CurrentTube < 0 && u->DeathCounter < 0
				&& model != nullptr && GpuMeshPose::Is_Walker(GpuMesh_Rig(model))) {
				have_bounds = GpuMesh_Bounds(model, lo, hi);
				return true;
			}
		}
	}
	return false;
}

float Projected_3D_Top_Offset_Y(TechnoClass const * techno, float const lo[3], float const hi[3])
{
	float yaw_rad = 0.0f;
	if (techno->RTTI == RTTI_UNIT || techno->RTTI == RTTI_AIRCRAFT) {
		yaw_rad = (float)techno->PrimaryFacing.Current().As_Radian();		// From east towards north, as the model's axes run.
	}
	return UnitIndLogic::Projected_Top_Offset(lo, hi, yaw_rad);
}

int Floating_3D_Lift_Y(TechnoClass const * techno, Point2D const & xpoint)
{
	if (!UnitInd_Active() || techno == nullptr || techno->RTTI == RTTI_INFANTRY || techno->In_Which_Layer() == LAYER_UNDERGROUND) {
		return 0;
	}
	float lo[3] = {}, hi[3] = {};
	bool have_bounds = false, is_building_mesh = false;
	if (!Query_3D_Standing_In(techno, lo, hi, have_bounds, is_building_mesh)) {
		return 0;
	}
	float const mesh_top_dy = have_bounds ? Projected_3D_Top_Offset_Y(techno, lo, hi) : 0.0f;
	if (!is_building_mesh && !(mesh_top_dy < 0.0f)) {
		return 0;
	}
	int const viewport_top_y = (TacticalRect.Height > 0) ? 2 : 0;
	UnitClass const * unit = (techno->RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(techno) : nullptr;
	if (UnitIndLogic::Bar_Style(techno->RTTI == RTTI_BUILDING, unit != nullptr && unit->Class != NULL && unit->Class->IsCoreDefender) == UnitIndLogic::STYLE_BLOCKS) {
		Point3D dim = techno->TClass->Lepton_Dimensions();
		dim.Z = Drawn_Height(techno, dim.Z);
		Point3D const half(dim.X / 2, dim.Y / 2, dim.Z / 2);
		Coord coord = dim - half;
		coord.X = -coord.X;
		coord.Z = dim.Z;
		Point2D const p0 = TacticalMap->Coord_To_Pixel_Absolute(coord);
		coord.Y = -coord.Y;
		Point2D const p1 = TacticalMap->Coord_To_Pixel_Absolute(coord);
		int const barlen = (p0.Y - p1.Y) / 2;
		int const bar_count = UnitIndLogic::Block_Count(p0.Y - p1.Y);
		int const first_y = xpoint.Y + p0.Y + 4 - 2 * barlen;
		if (is_building_mesh) {
			// The bar keeps its place at the box's rear edge and rises only for what stands under it, not for the model's highest point.
			BuildingClass const & building = *static_cast<BuildingClass const *>(techno);
			int const first_x = xpoint.X + p0.X + 4 * barlen + 3;
			Point2D render_px;
			TacticalMap->Coord_To_Pixel(building.Render_Coord(), render_px);
			float line = 0.0f;
			if (!Building3D::Bar_Line(building, float(first_x - 4 * bar_count - render_px.X), float(first_x + 4 - render_px.X), line)) {
				return 0;
			}
			line += float(render_px.Y) + 0.5f * float(render_px.X);
			return UnitIndLogic::Block_Bar_Lift_Over(first_x, first_y, bar_count, line, UnitInd_Scale(), UnitInd_Is_Zoomed(), 4, viewport_top_y);
		}
		int const mesh_top_y = xpoint.Y + (int)std::floor(mesh_top_dy);
		return UnitIndLogic::Floating_Block_Bar_Lift(first_y, bar_count, mesh_top_y, UnitInd_Scale(), UnitInd_Is_Zoomed(), 4, viewport_top_y);
	}
	float const s = UnitInd_Scale();
	bool const zoomed = UnitInd_Is_Zoomed();
	int const bar_rows = zoomed ? 3 : std::max(3, (int)std::lround(2.6f * s));
	int const bar_edge = zoomed ? 1 : std::max(1, (int)std::lround(0.6f * s));
	int const bar_h = std::max(4, bar_rows + 2 * bar_edge);
	return UnitIndLogic::Floating_Unit_Center_Y(xpoint.Y, false, mesh_top_dy, bar_h, 4, viewport_top_y) - xpoint.Y;
}

// The box of a model lies on the ground, so all that stands on that ground covers it, first of all the model itself.
void Draw_3D_Ground_Brackets(Coord const (&corners)[4], unsigned ink, float alpha, bool on_bridge)
{
	Point2D points[4];
	float depths[4];
	for (int k = 0; k < 4; ++k) {
		TacticalMap->Coord_To_Pixel(corners[k], points[k]);
		HudAudioLogic::BridgeDepthKind const bridge = Bridge_Depth_At(corners[k], on_bridge);
		float const ground_row0 = static_cast<float>(points[k].Y + TacticalMap->Z_Lepton_To_Pixel(corners[k].Z))
			+ (on_bridge ? 0.0f : Drawn_Ground_Rise(corners[k]));
		depths[k] = HudAudioLogic::Rear_Bracket_Depth_Code(true, ground_row0, corners[k].Z, corners[k].Z, bridge);
	}
	UnitInd_Ground_Brackets(points, ink, alpha, depths);
}

// Half the side of a soldier's box in leptons: as wide on screen as the 18 pixels of his stock box, so five in a cell stay apart.
int const INFANTRY_BRACKET_HALF = 51;

void Draw_3D_Unit_Ground_Brackets(TechnoClass const * techno, bool powerup, bool limpet, float const lo[3], float const hi[3], bool have_bounds)
{
	Coord ground_center = techno->Center_Coord();
	ground_center.Z -= techno->HeightAGL;
	Coord const dim = techno->TClass->Lepton_Dimensions();
	int const half_lep = techno->RTTI == RTTI_INFANTRY ? INFANTRY_BRACKET_HALF
		: (have_bounds ? UnitIndLogic::Unit_Footprint_Half_Leptons(lo, hi) : std::max(dim.X / 2, 108));
	Coord corners[4] = {
		ground_center + Coord(-half_lep, -half_lep, 0),
		ground_center + Coord( half_lep, -half_lep, 0),
		ground_center + Coord( half_lep,  half_lep, 0),
		ground_center + Coord(-half_lep,  half_lep, 0)
	};
	if (!techno->IsOnBridge) {
		// On a slope the box lies along it, or the uphill side would be under the ground. A cliff beside the unit does not bend it.
		for (Coord & corner : corners) {
			int const ground = Map.Get_Height_GL(corner);
			if (std::abs(ground - ground_center.Z) <= LEVEL_LEPTON_H) {
				corner.Z = ground;
			}
		}
	}
	unsigned const ink = limpet ? 0xFF5A4Cu : (powerup ? 0xFFE866u : 0xF4F8FCu);
	Draw_3D_Ground_Brackets(corners, ink, 1.0f, techno->IsOnBridge);
}

// A structure, or a core defender that stands like one, keeps its brackets and block bar in every look.
bool Has_Block_Bar(TechnoClass const * techno)
{
	return techno->RTTI == RTTI_BUILDING || (techno->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(techno)->Class->IsCoreDefender);
}


// Is this object marked by Ring, Arrow or Outline (UnitInd_Add_Mark)?
bool Has_Look_Mark(TechnoClass const * techno)
{
	return UnitInd_Look() != UnitIndLogic::LOOK_CLASSIC && !Has_Block_Bar(techno);
}


// How far over the body's own point the arrow's tip stands, for a unit drawn from the original's voxels or sprites (measured from pictures).
float Arrow_Tip_Height(TechnoClass const * techno)
{
	if (techno->RTTI == RTTI_INFANTRY) return 23.0f;
	struct { char const * Name; float Pixels; } static const heights[] = {
		{"APC", 21.0f}, {"HVR", 25.0f}, {"SMECH", 26.0f}, {"SONIC", 26.0f}, {"HARV", 26.0f}, {"MMCH", 42.0f}
	};
	for (auto const & entry : heights) {
		if (_stricmp(techno->TClass->Graphic_Name(), entry.Name) == 0) return entry.Pixels;
	}
	return 28.0f;
}

}	// namespace


/// <summary>
/// Hands this object to the Ring, Arrow and Outline looks, which draw their marks once every unit of the frame is known.
/// What only its owner's side may know (rank, group, load, stun, shield, limpet) is left out for anyone else's.
/// </summary>
void TechnoClass::Add_Look_Mark(Point2D const & point, bool allied, bool show_bar) const
{
	UnitIndMark mark;
	mark.Owner = this;
	mark.Infantry = RTTI == RTTI_INFANTRY;
	mark.Aircraft = RTTI == RTTI_AIRCRAFT;
	mark.Flying = HeightAGL > 100;
	mark.Selected = IsSelected;
	mark.Hovered = Map.HoverObject == this;
	mark.ShowBar = show_bar;
	mark.Health = std::clamp((float)HealthRatio, 0.0f, 1.0f);
	mark.Yellow = (float)Rule->ConditionYellow;
	mark.Red = (float)Rule->ConditionRed;
	mark.MaxStrength = (int)TClass->MaxStrength;

	float lo[3] = {}, hi[3] = {};
	bool have_bounds = false, is_building_mesh = false;
	if (!mark.Infantry && Query_3D_Standing_In(this, lo, hi, have_bounds, is_building_mesh)) {
		have_bounds = have_bounds && Projected_3D_Top_Offset_Y(this, lo, hi) < 0.0f;
	}
	mark.Bar = point + Point2D(0, Floating_3D_Lift_Y(this, point));
	mark.TipY = (float)point.Y - (have_bounds ? hi[2] * 0.8660254f + 3.0f : Arrow_Tip_Height(this));	// A model's own middle: its box's rear corner lies well above it.

	Coord ground = Center_Coord();
	ground.Z -= HeightAGL;
	TacticalMap->Coord_To_Pixel(ground, mark.Ground);
	float const ground_row = float(mark.Ground.Y + TacticalMap->Z_Lepton_To_Pixel(ground.Z))
		+ (IsOnBridge ? 0.0f : Drawn_Ground_Rise(ground));
	mark.GroundDepth = HudAudioLogic::Rear_Bracket_Depth_Code(true, ground_row, ground.Z, ground.Z, Bridge_Depth_At(ground, IsOnBridge));
	bool const in_tube = Is_Foot() && static_cast<FootClass const *>(this)->CurrentTube >= TUBE_FIRST;
	mark.Unseen = In_Which_Layer() == LAYER_UNDERGROUND || (in_tube && !Options.ShowHiddenObjects);
	if (in_tube) mark.GroundDepth = 0.0f;	// The hill over a tunnel does not cover the ring.
	int const half = have_bounds ? UnitIndLogic::Unit_Footprint_Half_Leptons(lo, hi) : std::max(TClass->Lepton_Dimensions().X / 2, mark.Infantry ? 64 : 112);
	Point2D const east = TacticalMap->Coord_To_Pixel_Absolute(Coord(half, -half, 0)) - TacticalMap->Coord_To_Pixel_Absolute(Coord(0, 0, 0));
	mark.RingX = std::max((float)std::abs(east.X), mark.Infantry ? 11.0f : 19.0f);

	if (allied) {
		mark.Rank = Veterancy.Is_Elite() ? UNITIND_RANK_ELITE : (Veterancy.Is_Veteran() ? UNITIND_RANK_VETERAN : 0);
		mark.Group = (Group >= 0 && Group < 10) ? (Group + 1) % 10 : -1;
		mark.Stun = StunDuration > 0 ? std::clamp((float)StunDuration / 300.0f, 0.05f, 1.0f) : 0.0f;
		mark.Shield = IronCurtainFrames > 0 ? std::clamp((float)IronCurtainFrames / 450.0f, 0.05f, 1.0f) : 0.0f;
		mark.Limpet = LimpetType != 0;

		// The same choice of pips as Draw_Pips.
		auto slots = [&mark](int count, int most) {
			mark.SlotMax = std::max(most, 0);
			mark.SlotCount = std::clamp(count, 0, mark.SlotMax);
			for (int index = 0; index < UnitIndMark::SLOTS; index++) mark.Pips[index] = UNITIND_PIP_GREEN;
		};
		if (TClass->Max_Passengers() > 0) {
			int const most = std::clamp(Class_Of()->Max_Pips(), 0, UnitIndMark::SLOTS);
			mark.IsCrew = true;
			slots(0, most);
			ObjectClass const * object = Cargo.Attached_Object();
			int remaining = (object != NULL) ? object->TClass->Size : 0;
			for (int index = 0; index < most && object != NULL; index++) {
				mark.Pips[index] = (uint8_t)Hd_Pip(object->RTTI == RTTI_INFANTRY ? ((InfantryClass const *)object)->Class->Pip : PIP_GREEN);
				mark.SlotCount++;
				if (PassengerSize::Pip_Done(remaining)) {
					object = object->Next;
					remaining = (object != NULL) ? object->TClass->Size : 0;
				}
			}
		} else if (RTTI == RTTI_INFANTRY && ((InfantryClass const *)this)->Is_Mine_Layer()) {
			slots(((InfantryClass const *)this)->Mines, ((InfantryClass const *)this)->Class->MaxMines);
		} else if (Has_Spawner()) {
			SpawnManager::PipDisplay const disp = SpawnManager::Pip_Display(SpawnInitialized ? static_cast<int>(SpawnNodes.size()) : TClass->SpawnsNumber, Spawn_Docked_Count());
			slots(disp.FilledPips, disp.TotalPips);
		} else if (RTTI == RTTI_UNIT && TClass->PipScale == PIPSCALE_TIBERIUM && TClass->Capacity > 0) {
			mark.IsLoad = true;
			bool const weeds = ((UnitClass const *)this)->Class->IsToVeinHarvest;
			for (int slot = 0; slot < UnitIndMark::PARTS; slot++) {
				TiberiumClass const * tib = (slot < Tiberiums.Count()) ? Tiberiums[slot] : NULL;
				mark.Parts[slot] = (float)Storage.Get_Amount(slot) / (float)TClass->Capacity;
				mark.Pips[slot] = (uint8_t)Hd_Pip(weeds ? Rule->WeedPipIndex : (tib != NULL ? tib->PipIndex : ResourcePips::Default_Pip_Index(slot)));
			}
		} else if (TClass->PipScale == PIPSCALE_AMMO && TClass->MaxAmmo > 0) {
			mark.IsAmmo = true;
			slots(Ammo, TClass->MaxAmmo);
		} else if (TClass->PipScale == PIPSCALE_CHARGE) {
			slots(Pip_Count(), Class_Of()->Max_Pips());
		}
	}
	UnitInd_Add_Mark(mark);
}


/// <summary>
/// Draws the decorations that appear after the object's body.
/// A selected object, or a submerged one the player's sensors have picked up, gets its
/// selection box and its condition indicator drawn over it, plus its pips when the player
/// is allied to its owner or spying on that house. Without a selection, the object under
/// the mouse still shows its condition, and an allied or spied-on object still wears its
/// insignia. The talk bubble, when the object has something to say, is drawn whether the
/// object is selected or not.
/// </summary>
void TechnoClass::Draw_Post_Render(Point2D const & point, Rect const & cliprect) const
{
	if (Is_Firestorm_Wall_Section(this)) {
		return;
	}

	HdObjectScope const hd_object(this, IsSelected, Map.HoverObject == this);

	bool sensed_underground = false;
	if (!IsSelected) {
		CellClass * cell = Get_Cell_Ptr();
		if (HeightAGL < -20 && cell->Is_Sensed(PlayerPtr->HeapID)) {
			sensed_underground = true;
		}
	}

	bool allied = House->Shares_View_With(PlayerPtr) || (RTTI == RTTI_BUILDING && ((BuildingClass const *)this)->Is_Spied_By_Player());
	UnitClass const * const cd_unit = (RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(this) : NULL;
	UnitIndLogic::StyleType const bar_style = UnitIndLogic::Bar_Style(RTTI == RTTI_BUILDING, cd_unit != NULL && cd_unit->Class != NULL && cd_unit->Class->IsCoreDefender);
	int const lift_y = Floating_3D_Lift_Y(this, point);
	Point2D const stock_pip = Pip_Origin(point);
	int pip_y = stock_pip.Y;
	int center_y = point.Y;
	if (UnitInd_Active() && lift_y < 0) {
		int const viewport_top_y = (TacticalRect.Height > 0) ? 2 : 0;
		UnitIndLogic::Floating_Pip_And_Insignia_Y(bar_style, point.Y, stock_pip.Y, lift_y, pip_y, center_y, viewport_top_y);
	}
	Point2D const lifted_center(point.X, center_y);
	Point2D const pip_origin = (bar_style != UnitIndLogic::STYLE_BLOCKS && lift_y < 0 && UnitInd_Active())
		? Point2D(point.X - 11, pip_y)
		: Point2D(stock_pip.X, pip_y);
	bool const look_mark = Has_Look_Mark(this);

	if (IsSelected || sensed_underground) {

		UnitClass const * unit = (RTTI == RTTI_UNIT) ? dynamic_cast<UnitClass const *>(this) : NULL;
		if (RTTI == RTTI_BUILDING || (unit != NULL && unit->Class->IsCoreDefender)) {

			int color = WHITE;
			if (LimpetType > 0) {
				color = YELLOW;
			}
			if (HeightAGL < -4) {
				color = BLACK;
			}

			float lo[3] = {}, hi[3] = {};
			bool have_bounds = false, is_b3d = false;
			bool const grounded_3d = UnitInd_Look() != UnitIndLogic::LOOK_CLASSIC || (UnitInd_Active() && Query_3D_Standing_In(this, lo, hi, have_bounds, is_b3d));

			Coord dim = TClass->Lepton_Dimensions();
			dim.Z = Drawn_Height(this, dim.Z);
			int x = dim.X / 2;
			int y = dim.Y / 2;
			Coord center = Center_Coord();

			if (grounded_3d) {
				// Grounded isometric corner brackets ONLY on the ground footprint (no vertical/top wireframe box edges).
				Coord const corners[4] = {
					center + Coord(-x, -y, 0), center + Coord(x, -y, 0), center + Coord(x, y, 0), center + Coord(-x, y, 0)
				};
				HdBracketScope const hd_bracket(color, true, false);
				Draw_3D_Ground_Brackets(corners, _HdBracket.Rgb, _HdBracket.Alpha, IsOnBridge);
				if (Strength > 0 && (House->Is_Ally(PlayerPtr) || Rule->IsHealthBar)) {
					Draw_Health_Bar_Old(point, cliprect);
				}
			} else {
				HdBracketScope const hd_bracket(color, UnitInd_Active(), false);
				color = NormalDrawer->Convert_Pixel(color);

				if (RTTI != RTTI_INFANTRY) {
					Draw_Double_Selection_Bracket(center + Coord(x, y, 0), center + Coord(-x, y, 0), color);
					Draw_Double_Selection_Bracket(center + Coord(x, y, 0), center + Coord(x, -y, 0), color);
					Draw_Double_Selection_Bracket(center + Coord(-x, y, 0), center + Coord(-x, y, dim.Z), color);
					Draw_Double_Selection_Bracket(center + Coord(x, -y, 0), center + Coord(x, -y, dim.Z), color);
				}

				if (Strength > 0 && (House->Is_Ally(PlayerPtr) || Rule->IsHealthBar)) {
					Draw_Health_Bar_Old(point, cliprect);
				}

				if (RTTI != RTTI_INFANTRY) {
					Draw_Single_Selection_Bracket(center + Coord(x, y, 0), center + Coord(x, y, dim.Z), color);
					Draw_Single_Selection_Bracket(center + Coord(x, -y, dim.Z), center + Coord(x, y, dim.Z), color);
					Draw_Single_Selection_Bracket(center + Coord(-x, y, dim.Z), center + Coord(x, y, dim.Z), color);
				} else {
					Draw_Single_Selection_Bracket(center + Coord(-x, y, 0), center + Coord(x, y, 0), color);
					Draw_Single_Selection_Bracket(center + Coord(-x, y, 0), center + Coord(-x, y, dim.Z), color);
					Draw_Single_Selection_Bracket(center + Coord(x, -y, dim.Z), center + Coord(x, -y, 0), color);
					Draw_Single_Selection_Bracket(center + Coord(x, -y, dim.Z), center + Coord(-x, -y, dim.Z), color);
				}
			}
		}

		if (look_mark) {
			Add_Look_Mark(point, allied, true);
			if (allied) {
				Draw_Insignia(pip_origin, lifted_center, cliprect);
				Draw_Text_Overlay(pip_origin + Point2D(-10, 10), pip_origin, cliprect);
			}
		} else {
			Draw_Health_Bar(point, cliprect);
			if (allied) {
				Draw_Pips(pip_origin, lifted_center, cliprect);
			}
		}

	} else {

		bool const is_rubble = RTTI == RTTI_BUILDING && ((BuildingClass const *)this)->IsRubble;
		bool hovered = Map.HoverObject == this && Class_Of()->IsSelectable && !IsALoaner && LeaveRubble::Is_Interactive(is_rubble);

		/*
		**	A wounded friendly infantryman keeps showing his remaining health, selected or not,
		**	until he has been healed back to full strength.
		*/
		bool wounded_infantry = allied && RTTI == RTTI_INFANTRY && Strength > 0 && Strength < (int)TClass->MaxStrength;

		// A friendly vehicle or aircraft below 95 percent strength shows it too ([Options] DamagedHealthBars), only on the surface.
		bool wounded_vehicle = (Options.DamagedHealthBars || AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED) && allied && (RTTI == RTTI_UNIT || RTTI == RTTI_AIRCRAFT)
			&& Strength > 0 && Strength * 100 < (int)TClass->MaxStrength * 95 && HeightAGL >= -4;

		// The Accessibility page's Health bars row: wounded own or allied buildings too, or every visible object (local display only).
		bool wounded_building = AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED && allied && RTTI == RTTI_BUILDING
			&& Strength > 0 && Strength * 100 < (int)TClass->MaxStrength * 95;
		// Only on the surface: a bar must not follow an enemy unit that is travelling underground.
		bool every_object = AccessOptions.HealthBars == ACCESS_BARS_ALL && Strength > 0 && Class_Of()->IsSelectable && !IsALoaner && HeightAGL >= -4 && LeaveRubble::Is_Interactive(is_rubble);

		if ((hovered || allied || every_object) && Is_Decoration_Visible()) {
			bool const show_bar = hovered || wounded_infantry || wounded_vehicle || wounded_building || every_object;
			if (look_mark) {
				Add_Look_Mark(point, allied, show_bar);
			} else if (show_bar) {
				Draw_Health_Bar(point, cliprect);
			}
			if (allied) {
				Draw_Insignia(pip_origin, lifted_center, cliprect);
			}
		}

		// An own or allied harvester shows its load without being selected.
		if (!look_mark && allied && RTTI == RTTI_UNIT && TClass->PipScale == PIPSCALE_TIBERIUM && Storage.Get_Total_Amount() > 0 && HeightAGL >= -4 && Is_Decoration_Visible()) {
			// Over a model the row hangs from the left end of the health bar. Without the bar it stands in the middle over the vehicle.
			Point2D load_at = pip_origin;
			if (lift_y < 0 && bar_style != UnitIndLogic::STYLE_BLOCKS && UnitInd_Active()) {
				load_at.X = point.X + 4 - 2 * (Class_Of()->Max_Pips() - 1);
			}
			Draw_Load_Pips(load_at, cliprect);
		}

	}

	if (TalkBubbleOwner == this && TalkBubbleType > 0 && (int)TalkBubbleTimer > 0) {
		if (UnitInd_Active()) {
			UnitInd_Talk_Bubble(point + Point2D(4, lift_y - 24), TalkBubbleType);
		} else {
			Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)ObjectTypeClass::TalkBubbleShapes, TalkBubbleType - 1, point, cliprect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
		}
	}
}



/// <summary>
/// Draws one edge of a selection box as a pair of corner brackets.
/// Only the outer quarter at each end of the edge is drawn, so that a box assembled from
/// these is left open along its sides and does not fence in the object inside it.
/// </summary>
/// <param name="color">The color to draw the edge in. It must already be converted.</param>
void TechnoClass::Draw_Double_Selection_Bracket(Coord const & coord1, Coord const & coord2, int color)
{
	if (_HdBracket.On) {
		Point2D a, b;
		TacticalMap->Coord_To_Pixel(coord1, a);
		TacticalMap->Coord_To_Pixel(coord2, b);
		UnitInd_Bracket(a, b, true, _HdBracket.Rgb, _HdBracket.Alpha, Rear_Bracket_Depth(coord1, a), Rear_Bracket_Depth(coord2, b));
		return;
	}
	Coord c1 = (coord1 + coord1 + coord1 + coord2) / 4;
	Coord c2 = (coord2 + coord2 + coord2 + coord1) / 4;

	if (coord1.Z > c1.Z) {
		TacticalMap->Draw_3D_Line(coord1, c1, color, 0);
	} else {
		TacticalMap->Draw_3D_Line(c1, coord1, color, 0);
	}

	if (coord2.Z > c2.Z) {
		TacticalMap->Draw_3D_Line(coord2, c2, color, 0);
	} else {
		TacticalMap->Draw_3D_Line(c2, coord2, color, 0);
	}
}


/// <summary>
/// Static helper that draws only a single end-quarter tick of an edge (used for infantry).
/// Renders the outer one-quarter at the first endpoint only via the tactical map's 3D line routine.
/// </summary>
/// <param name="coord1">World coordinate of the endpoint where the tick is drawn.</param>
/// <param name="coord2">World coordinate of the far endpoint defining the edge direction.</param>
/// <param name="color">Converted pixel color used to draw the line.</param>
void TechnoClass::Draw_Single_Selection_Bracket(Coord const & coord1, Coord const & coord2, int color)
{
	if (_HdBracket.On) {
		Point2D a, b;
		TacticalMap->Coord_To_Pixel(coord1, a);
		TacticalMap->Coord_To_Pixel(coord2, b);
		UnitInd_Bracket(a, b, false, _HdBracket.Rgb, _HdBracket.Alpha, Rear_Bracket_Depth(coord1, a), Rear_Bracket_Depth(coord2, b));
		return;
	}
	Coord c1 = (coord1 + coord1 + coord1 + coord2) / 4;

	if (coord1.Z > c1.Z) {
		TacticalMap->Draw_3D_Line(coord1, c1, color, 0);
	} else {
		TacticalMap->Draw_3D_Line(c1, coord1, color, 0);
	}
}


/// <summary>
/// Draws the old style health bar.
/// Nothing is drawn. The routine survives only as the hook Draw_Post_Render still calls at
/// the point the older health bar used to occupy.
/// </summary>
void TechnoClass::Draw_Health_Bar_Old(Point2D const &, Rect const &) const
{
	// nothing
}


/// <summary>
/// Draws the rear portion of a selected building's three dimensional selection box.
/// Drawing these edges before the building body allows the body to sit between the rear
/// edges and the front edges drawn by Draw_Post_Render. The box turns yellow while a
/// limpet mine is attached and black while the building sits below ground.
/// The box on the ground alone, of a model or in the Ring, Arrow and Outline looks, is drawn whole by Draw_Post_Render.
/// </summary>
void TechnoClass::Draw_Pre_Render(Point2D const & point, Rect const & cliprect) const
{
	if (RTTI == RTTI_BUILDING && IsSelected && RTTI != RTTI_INFANTRY) {
		BuildingClass const * b = static_cast<BuildingClass const *>(this);
		if (UnitInd_Look() != UnitIndLogic::LOOK_CLASSIC || (UnitInd_Active() && (Building3D::Stands_In(*b) || Vehicle3D::Stands_In(*b)))) {
			return;
		}
		int color = WHITE;
		if (LimpetType > 0) {
			color = YELLOW;
		}
		if (HeightAGL < -4) {
			color = BLACK;
		}
		Coord dim = TClass->Lepton_Dimensions();
		dim.Z = Drawn_Height(this, dim.Z);
		dim.X /= 2;
		dim.Y /= 2;
		Coord center = Center_Coord();
		HdBracketScope const hd_bracket(color, UnitInd_Active(), true, center.Z, IsOnBridge);
		color = NormalDrawer->Convert_Pixel(color);
		Draw_Double_Selection_Bracket(center + Coord(-dim.X, -dim.Y, 0), center + Coord(-dim.X, -dim.Y, dim.Z), color);
		Draw_Double_Selection_Bracket(center + Coord(-dim.X, -dim.Y, 0), center + Coord(dim.X, -dim.Y, 0), color);
		Draw_Double_Selection_Bracket(center + Coord(-dim.X, -dim.Y, 0), center + Coord(-dim.X, dim.Y, 0), color);
		Draw_Double_Selection_Bracket(center + Coord(-dim.X, -dim.Y, dim.Z), center + Coord(-dim.X, dim.Y, dim.Z), color);
		Draw_Double_Selection_Bracket(center + Coord(-dim.X, -dim.Y, dim.Z), center + Coord(dim.X, -dim.Y, dim.Z), color);
	}
}


/// <summary>
/// Checks whether the player may be shown indicators drawn over this object.
/// This mirrors the entitlement the mouse applies when it resolves what it is pointing at, so
/// that an indicator drawn without a selection never reveals more than a selection would.
/// </summary>
bool TechnoClass::Is_Decoration_Visible(void) const
{
	if (!IsOwnedByPlayer) {
		if (Visual_Character() == VISUAL_HIDDEN || TClass->IsInvisible || Wildlife::Is_Hidden(this)) {
			return(false);
		}
	}

	if (Map.Is_Shrouded_Apparent(Center_Coord()) && MainWindow != NULL) {
		return(false);
	}

	if (RTTI == RTTI_BUILDING) {
		BuildingClass const * building = (BuildingClass const *)this;

		if (!IsOwnedByPlayer && ((building->TranslucencyLevel == 15 && !Is_Sensed_By_Player()) || building->Class->IsInvisibleInGame)) {
			return(false);
		}

		// Buildings reach the post render hook even while fogged, unlike the mobile objects the
		// renderer skips outright.
		if (Scen->Special.IsFogOfWar && building->IsFogged) {
			return(false);
		}
	}

	return(true);
}


/// <summary>
/// Returns the point this object's pips run from: the near corner of the footprint for a
/// building or core defender, and a fixed offset below the center for anything else.
/// </summary>
Point2D TechnoClass::Pip_Origin(Point2D const & point) const
{
	UnitClass const * unit = (RTTI == RTTI_UNIT) ? dynamic_cast<UnitClass const *>(this) : NULL;

	if (RTTI == RTTI_BUILDING || (unit != NULL && unit->Class->IsCoreDefender)) {
		Point3D dim = TClass->Lepton_Dimensions();
		Coord corner = dim - Point3D(dim.X / 2, dim.Y / 2, dim.Z / 2);
		corner.X = -corner.X;
		corner.Z = 0;
		return(point + TacticalMap->Coord_To_Pixel_Absolute(corner));
	}

	return(point + Point2D(-10, 10));
}


/// <summary>
/// Draws this object's condition indicator.
/// Buildings and core defenders get a pip bar laid along the near edge of their footprint;
/// everything else gets a row of health pips, framed by the familiar select box graphic
/// while the object is selected.
/// </summary>
void TechnoClass::Draw_Health_Bar(Point2D const & xpoint, Rect const & cliprect) const
{
	UnitClass const * unit = (RTTI == RTTI_UNIT) ? dynamic_cast<UnitClass const *>(this) : NULL;

	if (UnitIndLogic::Bar_Style(RTTI == RTTI_BUILDING, unit != NULL && unit->Class->IsCoreDefender) == UnitIndLogic::STYLE_BLOCKS) {

		/*
		 * Build the screen-space pip bar from the object's lepton dimensions.
		 */
		HeightAGL;

		Point3D dim = TClass->Lepton_Dimensions();
		dim.Z = Drawn_Height(this, dim.Z);

		Point3D half(dim.X / 2, dim.Y / 2, dim.Z / 2);

		/*
		 * The "dim - half" difference is computed for all three components and Z is
		 * then replaced with the full height, so the Z store below is dead.
		 */
		Coord coord = dim - half;
		coord.X = -coord.X;
		coord.Z = dim.Z;

		/*
		 * The X sign flips around the Y flips are redundant -- the paired negations
		 * are dead load/neg/neg/store sequences.
		 */
		Point2D p0 = TacticalMap->Coord_To_Pixel_Absolute(coord);
		coord.X = -coord.X;
		coord.Y = -coord.Y;
		coord.X = -coord.X;
		Point2D p1 = TacticalMap->Coord_To_Pixel_Absolute(coord);

		int barlen = (p0.Y - p1.Y) / 2;

		int n = (int)(HealthRatio * (double)barlen);
		if (n <= 1) {
			n = 1;
		}
		if (n >= barlen) {
			n = barlen;
		}

		int condcolor = 1;
		if (HealthRatio <= Rule->ConditionYellow) {
			condcolor = 2;
		}
		if (HealthRatio <= Rule->ConditionRed) {
			condcolor = 4;
		}

		int ybase = 2 - 2 * barlen;

		if (UnitInd_Active()) {
			int const lift_y = Floating_3D_Lift_Y(this, xpoint);
			Point2D const first(xpoint.X + p0.X + 4 * barlen + 3, xpoint.Y + p0.Y + ybase + 2 + lift_y);
			UnitInd_Block_Bar(this, first, UnitIndLogic::Block_Count(p0.Y - p1.Y), (float)HealthRatio, (float)Rule->ConditionYellow, (float)Rule->ConditionRed);
			return;
		}

		Point2D point;
		int index;

		int yoff = 0;
		int xoff = 0;
		for (index = 0; index < n; index++) {
			point.X = xpoint.X + p0.X + 4 * barlen + 3;
			point.Y = xpoint.Y + p0.Y + ybase + 2;
			point.X -= xoff;
			point.Y -= yoff;
			Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)ObjectTypeClass::PipShapes, condcolor, point, cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
			xoff += 4;
			yoff -= 2;
		}

		yoff = -2 * n;
		xoff = 4 * n;
		for (index = n; index < barlen; index++) {
			point.X = xpoint.X + p0.X + 4 * barlen + 3;
			point.Y = xpoint.Y + p0.Y + ybase + 2;
			point.X -= xoff;
			point.Y -= yoff;
			Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)ObjectTypeClass::PipShapes, 0, point, cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
			xoff += 4;
			yoff -= 2;
		}

	} else {

		bool powerup = false;
		if (ArmorBias > 1.0 || FirepowerBias > 1.0 || (Is_Foot() && ((FootClass *)this)->SpeedBias > 1.0)) {
			powerup = true;
		}

		Point2D offset;
		int health_bar_count;
		int bar_lift_y = 0;

		if (RTTI == RTTI_INFANTRY) {
			if (IsSelected && UnitInd_Active() && Infantry3D::Has_Resident_Model(*static_cast<InfantryClass const *>(this))) {
				float const none[3] = {};
				Draw_3D_Unit_Ground_Brackets(this, powerup, false, none, none, false);
			} else if (IsSelected && UnitInd_Active()) {
				UnitInd_Select_Box(xpoint, true, powerup, false);
			} else if (IsSelected) {
				Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)ObjectTypeClass::SelectShapes, powerup ? 6 : 2, xpoint, cliprect, ShapeFlags_Type(SHAPE_ALPHA|SHAPE_WIN_REL|SHAPE_CENTER));
			}
			offset = Point2D(-5, -24);
			health_bar_count = 8;
		} else {
			float lo[3] = {}, hi[3] = {};
			bool have_bounds = false, is_b3d = false;
			bool const is_3d_unit = UnitInd_Active() && Query_3D_Standing_In(this, lo, hi, have_bounds, is_b3d);
			if (is_3d_unit) {
				bar_lift_y = Floating_3D_Lift_Y(this, xpoint);
			}
			if (IsSelected && UnitInd_Active()) {
				if (is_3d_unit) {
					Draw_3D_Unit_Ground_Brackets(this, powerup, LimpetType != 0, lo, hi, have_bounds);
				} else {
					UnitInd_Select_Box(xpoint, false, powerup, LimpetType != 0);
				}
			} else if (IsSelected) {
				Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)ObjectTypeClass::SelectShapes, (LimpetType != 0 ? 8 : 0) + (powerup ? 4 : 0) + 3, xpoint, cliprect, ShapeFlags_Type(SHAPE_ALPHA|SHAPE_WIN_REL|SHAPE_CENTER));
			}
			offset = Point2D(-15, -25);
			health_bar_count = 17;
		}

		if (UnitInd_Active()) {
			Point2D const bar_center(xpoint.X, xpoint.Y + bar_lift_y);
			UnitInd_Health_Bar(this, bar_center, RTTI == RTTI_INFANTRY, (float)HealthRatio, (float)Rule->ConditionYellow, (float)Rule->ConditionRed, RTTI == RTTI_INFANTRY ? 2.2f : 2.6f);
			return;
		}

		int n = (int)(HealthRatio * (double)health_bar_count);
		if (n <= 1) {
			n = 1;
		}
		if (n >= health_bar_count) {
			n = health_bar_count;
		}

		int shapenum = 9;
		if (HealthRatio <= Rule->ConditionYellow) {
			shapenum = 10;
		}
		if (HealthRatio <= Rule->ConditionRed) {
			shapenum = 11;
		}

		Point2D point;
		for (int index = 0; index < n; index++) {
			point.X = xpoint.X + offset.X;
			point.Y = offset.Y + xpoint.Y;
			point.X += 2 * index;
			Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)ObjectTypeClass::PipShapes, shapenum, point, cliprect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
		}
	}
}


#if 0
/***********************************************************************************************
 * TechnoClass::Draw_It -- Draws the health bar (if necessary).                                *
 *                                                                                             *
 *    This routine will draw the common elements for techno type objects. This element is      *
 *    the health bar. The main game object has already been rendered by the time this          *
 *    routine is called.                                                                       *
 *                                                                                             *
 * INPUT:   x,y   -- The coordinate of the center of the unit.                                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *   10/26/94   JLB : Knows about radar scanned cells.                                         *
 *   12/13/1994 JLB : Clips health bar against map edge.                                       *
 *   01/23/1995 JLB : Dynamic selected object rectangle.                                       *
 *=============================================================================================*/
void TechnoClass::Draw_It(int x, int y, int /*WindowNumberType*/ window) const
{
	//assert(IsActive);

	/*
	**	Tells the door logic that it has been drawn.
	*/
	((TechnoClass *)this)->Clear_Redraw_Flag();

	if (IsSelected) {
		GraphicViewPortClass draw_window(	LogicPage->Get_Graphic_Buffer(),
														WindowList[window][WINDOWX] + LogicPage->Get_XPos(),
														WindowList[window][WINDOWY] + LogicPage->Get_YPos(),
														WindowList[window][WINDOWWIDTH],
														WindowList[window][WINDOWHEIGHT]);


		/*
		**	The infantry select box should be a bit higher than normal.
		*/
		if (RTTI == RTTI_INFANTRY) {
			y -= 6;
		}

		if (RTTI == RTTI_BUILDING && ((BuildingTypeClass const &)Class_Of()).Type == STRUCT_BARRACKS) {
			y -= 5;
		}

		/*
		**	Fetch the dimensions of the object. These dimensions will be used to draw
		**	the selection box and the health bar.
		*/
		int width,height;
		Class_Of().Dimensions(width, height);

		if (Strength && (House->Is_Ally(PlayerPtr) || Rule.IsHealthBar)) {
			fixed	ratio = Health_Ratio();
			int	pwidth;		// Pixel width of bar interior.
			int	color;		// The color to give the interior of the bargraph.

			int xx = x-width/2;
			int yy = y-(height/2);

			/*
			**	Draw the outline of the bargraph.
			*/
			draw_window.Remap(xx+1, yy+1, width-1, 3-1, Map.FadingShade);
			draw_window.Draw_Rect(xx, yy, xx+width-1, yy+3, BLACK);

			/*
			**	Determine the width of the interior strength
			**	graph.
			*/
			pwidth = (width-2) * ratio;

			pwidth = std::clamp(pwidth, 1, width-2);

			color = LTGREEN;
			if (ratio <= Rule->ConditionYellow) {
				color = YELLOW;
			}
			if (ratio <= Rule->ConditionRed) {
				color = RED;
			}
			draw_window.Fill_Rect(xx+1, yy+1, xx+pwidth, yy+(3-1), color);
		}

		/*
		**	Draw the selected object graphic.
		*/
		if (IsSelected) {
			int lx = width/2;
			int ly = height/2;
			int dx = width/5;
			int dy = height/5;
			int fudge = (House->Is_Ally(PlayerPtr) || Rule.IsHealthBar) ? 4 : 0;
			if (What_Am_I() == RTTI_VESSEL) {
				lx = width / 2;
			}

			// Upper left corner.
			draw_window.Draw_Line(x-lx, fudge+y-ly, x-lx+dx, fudge+y-ly, WHITE);
			draw_window.Draw_Line(x-lx, fudge+y-ly, x-lx, fudge+y-ly+dy, WHITE);

			// Upper right corner.
			draw_window.Draw_Line(x+lx, fudge+y-ly, x+lx-dx, fudge+y-ly, WHITE);
			draw_window.Draw_Line(x+lx, fudge+y-ly, x+lx, fudge+y-ly+dy, WHITE);

			// Lower right corner.
			draw_window.Draw_Line(x+lx, y+ly, x+lx-dx, y+ly, WHITE);
			draw_window.Draw_Line(x+lx, y+ly, x+lx, y+ly-dy, WHITE);

			// Lower left corner.
			draw_window.Draw_Line(x-lx, y+ly, x-lx+dx, y+ly, WHITE);
			draw_window.Draw_Line(x-lx, y+ly, x-lx, y+ly-dy, WHITE);
			if (House->Is_Ally(PlayerPtr) || (SpiedBy & (1<<(PlayerPtr->HeapID)))) {
				Draw_Pips((x-lx)+5, y+ly-3, window);
			}
		}
	}
}
#endif


/// <summary>
/// Performs the limbo process for a techno object.
/// This routine handles the bookkeeping an owned object must undo as it leaves the map. It
/// drops out of its house's active tracking, hands back the threat it was contributing to
/// the cell it occupied, and stops being tracked on radar.
/// </summary>
/// <returns>bool; Was the object limboed?</returns>
bool TechnoClass::Limbo(void)
{
	if (IsRadarTracked) {
		Radar_Untrack();
	}

	if (!IsInLimbo) {
		House->Tracking_Active_Remove(this, false);
		int risk = Risk();
		HousesType owner = Owner();
		if (risk > 0) {
			FootClass * foot = dynamic_cast<FootClass *>(this);
			if (foot) {
				Map[foot->LastAdjacencyCell].Adjust_Threat(owner, -risk);
			} else {
				Get_Cell_Ptr()->Adjust_Threat(owner, -risk);
			}
		}
	}
	bool const limboed = BASECLASS::Limbo();
	if (limboed) {
		if (Strength <= 0) {
			Release_Spawner_Aircraft(true);
		} else {
			Stop_Spawner();
		}
		SimCache::On_Techno_Limbo(this);
	}
	return(limboed);
}


/***********************************************************************************************
 * TechnoClass::Unlimbo -- Performs unlimbo process for all techno type objects.               *
 *                                                                                             *
 *    This routine handles the common operation between techno objects when they are           *
 *    unlimboed. This includes revealing the map.                                              *
 *                                                                                             *
 * INPUT:   coord    -- The coordinate to unlimbo object at.                                   *
 *                                                                                             *
 *          dir (optional) -- initial facing direction for this object                         *
 *                                                                                             *
 * OUTPUT:  bool; Was the unlimbo successful?                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/14/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Unlimbo(Coord const & coord, Dir256 dir)
{
	IsLocked = Map.In_Local_Radar(coord.As_Cell());

	if (BASECLASS::Unlimbo(coord, dir)) {
		SimCache::On_Techno_Unlimbo(this);

		if (!IsActive) {
			return(true);
		}

		House->Tracking_Active_Add(this, false);
		PrimaryFacing.Set(dir);
		BarrelPitch.Set(DIR_E << 8);
		Enter_Idle_Mode(true);
		if (Ready_To_Commence()) {
			Commence();
		}

		SightIncrease = Get_Sight_Bonus(PositionCoord);

		if (!Map.In_Local_Radar(coord.As_Cell())) {
			IsDiscoveredByPlayer = false;
		}

		int risk = Risk();
		HousesType owner = Owner();
		Get_Cell_Ptr()->Adjust_Threat(owner, risk);

		RadarPos = Map.Coord_To_Radar_Pixel(PositionCoord, true);

		if (ActLike == HOUSE_NONE) {
			ActLike = House->ActLike;
		}

		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the extra sight range earned by height.
/// An object raised off the ground can see further than one on it. This routine works out
/// how much further, and is used when the object is unlimboed onto the map.
/// </summary>
/// <param name="coord">The coordinate whose height the bonus is derived from.</param>
/// <returns>Returns with the amount to add to this object's sight range.</returns>
int TechnoClass::Get_Sight_Bonus(Coord const & coord)
{
	return(10 * (coord.Z / Rule->LeptonsPerSightIncrease));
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
bool TechnoClass::In_Range(AbstractClass * target, int which) const
{
	if (target == NULL) {
		return(true);
	}

	if (which == TertiaryWeapon::Slot && Has_Contact_Tertiary()) {
		return(Tertiary_Touches(target, false));
	}

	Coord coord = Center_Coord();
	if (In_Air()) {
		coord.Z = target->Center_Coord().Z;
	}

	return(TClass->In_Range(coord, target, Get_Class_Weapon_Data(which)->Weapon));
}


/***********************************************************************************************
 * TechnoClass::In_Range -- Determines if the specified coordinate is within range.            *
 *                                                                                             *
 *    Use this routine to determine if the specified coordinate is within weapon range.        *
 *                                                                                             *
 * INPUT:   coord    -- The coordinate to examine against the object to determine range.       *
 *                                                                                             *
 *          which    -- The weapon to consider when determining range. 0=primary, 1=secondary. *
 *                                                                                             *
 * OUTPUT:  bool; Is the weapon within range?                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/16/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::In_Range(Coord const & coord, int which) const
{
	return(In_Range(&Map[coord], which));
}


/***********************************************************************************************
 * TechnoClass::Area_Modify -- Determine the area scan modifier for the cell.                  *
 *                                                                                             *
 *    This routine scans around the cell specified and if there are any friendly buildings     *
 *    nearby, the multiplier return value will be reduced. If there are no friendly buildings  *
 *    nearby, then the return value will be 1. It checks to see if the primary weapon is       *
 *    supposed to perform this scan and if so, the scan will be performed. Otherwise the       *
 *    default value is quickly returned.                                                       *
 *                                                                                             *
 * INPUT:   cell  -- The cell where the potential target lies. An area around this cell will   *
 *                   be scanned for friendly buildings.                                        *
 *                                                                                             *
 * OUTPUT:  Returns with the multiplier to be multiplied by the potential target score value.  *
 *          For less opportune targets, the multiplier fraction will be less than one. For     *
 *          all other cases, it will return the default value of 1.                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/23/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
double TechnoClass::Area_Modify(Cell const & cell) const
{
//	assert(PrimaryWeapon != NULL);
	if (PrimaryWeapon == NULL || !PrimaryWeapon->IsSupressed) return(1);

	int crange = Rule->SupressRadius / CELL_LEPTON;
	double odds = 1;

	for (int radius = 1; radius < crange; radius++) {

		/*
		**	Scan the top and bottom rows of the "box".
		*/
		for (int x = -radius; x <= radius; x++) {
			Cell newcell;

			if (cell.X + x < Map.MapRect.X) continue;
			if (cell.X + x >= (Map.MapRect.X+Map.MapRect.Width)) continue;

			if ((cell.Y - radius) >= Map.MapRect.Y) {
				newcell = cell + Cell(x, -radius);
				BuildingClass const * building = Map[newcell].Cell_Building();
				if (building != NULL && House->Is_Ally(building)) {
					odds /= 2;
				}
			}

			if ((cell.Y + radius) < (Map.MapRect.Y+Map.MapRect.Height)) {
				newcell = cell + Cell(x, radius);
				BuildingClass const * building = Map[newcell].Cell_Building();
				if (building != NULL && House->Is_Ally(building)) {
					odds /= 2;
				}
			}
		}

		/*
		**	Scan the left and right columns of the "box".
		*/
		for (int y = -(radius-1); y < radius; y++) {
			Cell newcell;

			if ((cell.Y + y) < Map.MapRect.Y) continue;
			if ((cell.Y + y) >= (Map.MapRect.Y+Map.MapRect.Height)) continue;

			if ((cell.X - radius) >= Map.MapRect.X) {
				newcell = cell + Cell(-radius, y);
				BuildingClass const * building = Map[newcell].Cell_Building();
				if (building != NULL && House->Is_Ally(building)) {
					odds /= 2;
				}
			}

			if ((cell.X + radius) < (Map.MapRect.X+Map.MapRect.Width)) {
				newcell = cell + Cell(radius, y);
				BuildingClass const * building = Map[newcell].Cell_Building();
				if (building != NULL && House->Is_Ally(building)) {
					odds /= 2;
				}
			}
		}
	}
	return(odds);
}


// Whether the Prone order's hold keeps `object` out of an automatic scan by `scanner` with acquisition range `range`
// (0 = weapon range; negative = map-wide, never limited). A soldier inside the reload of its last shot is not kept out.
static bool Prone_Hold_Hides(TechnoClass const * scanner, TechnoClass const * object, int range)
{
	if (Rule->ProneHoldDetection >= 100 || range < 0 || object->RTTI != RTTI_INFANTRY || !((InfantryClass const *)object)->IsHoldingProne
			|| object->Arm != 0 || scanner->House->Is_Ally(object)) {
		return(false);
	}
	if (range == 0) {
		range = scanner->Is_Weapon_Equipped() ? scanner->Weapon_Range(scanner->What_Weapon_Should_I_Use((AbstractClass *)object)) : scanner->TClass->ThreatRange;
	}

	// Ground distance, so a scanner's altitude does not count; the floor reaches every spot in a touching cell.
	int const dist = Point2D(scanner->Center_Coord()).Distance_To(Point2D(object->Center_Coord()));
	return(dist > PronePick::Detection_Range(range, Rule->ProneHoldDetection, CELL_LEPTON * 9 / 4));
}


// Is `object` an armed Tiberium lifeform that a human player's units fight even though the player lists its owner as an
// ally or its owner is a passive house (lifeformthreat.h)?
static bool Hostile_Lifeform_To(HouseClass const * house, TechnoClass const * object)
{
	if (house == NULL || object == NULL || object->House == NULL || !house->Is_Human_Player()) {
		return(false);
	}
	bool lifeform = object->TClass->HabitatTerms.IsLocked;
	if (lifeform) {
		// Every animal bound to a habitat is one.
	} else if (object->RTTI == RTTI_UNIT) {
		UnitTypeClass const * type = ((UnitClass const *)object)->Class;
		lifeform = type->IsSmallVisceroid || type->IsLargeVisceroid || type->IsJellyfish;
	} else if (object->RTTI == RTTI_INFANTRY) {
		lifeform = ((InfantryClass const *)object)->Class->IsDoggie;
	}
	return(LifeformThreat::Is_Hostile(lifeform, object->Is_Weapon_Equipped() && object->Combat_Damage() > 0, object->House->Is_Ally(house)));
}


/***********************************************************************************************
 * TechnoClass::Evaluate_Object -- Determines score value of specified object.                 *
 *                                                                                             *
 *    This routine is used to determine the score value (value as a potential target) of the   *
 *    object specified. This routine will check the specified object for all the various       *
 *    legality checks that threat scanning requires. This is the main workhorse routine for    *
 *    target searching.                                                                        *
 *                                                                                             *
 * INPUT:   method   -- The threat method requested. This is a combined bitflag value that     *
 *                      not only specifies the kind of targets to consider, but how far away   *
 *                      they are allowed to be.                                                *
 *                                                                                             *
 *          mask     -- This is an RTTI mask to use for quickly eliminating object types.      *
 *                      The mask is created outside of this routine because this routine is    *
 *                      usually called from within a loop and this value is constant in that   *
 *                      context.                                                               *
 *                                                                                             *
 *          range    -- The range at which potential target objects are rejected.              *
 *                      0  = must be within weapon range.                                      *
 *                      >0 = must be within this lepton distance.                              *
 *                      <0 = range doesn't matter.                                             *
 *                                                                                             *
 *          object   -- Pointer to the object itself.                                          *
 *                                                                                             *
 *          value    -- Reference to the value variable that this routine will fill in. The    *
 *                      higher the value the more likely this object will be selected as best. *
 *                                                                                             *
 *          zone     -- The zone restriction if any. A -1 means no zone check required.        *
 *                                                                                             *
 * OUTPUT:  Did the target pass all legality checks? If this value is returned true, then the  *
 *          value parameter will be filled in correctly.                                       *
 *                                                                                             *
 * WARNINGS:   This routine is time consuming. Don't call unless necessary.                    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/30/1995 JLB : Created.                                                                 *
 *   07/14/1995 JLB : Forces SAM site to not fire on landed aircraft.                          *
 *   09/22/1995 JLB : Zone checking enabled.                                                   *
 *   10/05/1995 JLB : Gives greater weight to designated enemy house targets.                  *
 *   02/16/1996 JLB : Added additional threat checks.                                          *
 *=============================================================================================*/
bool TechnoClass::Evaluate_Object(ThreatType method, int mask, int range, TechnoClass const * object, int & value, int zone, Coord const & coord, bool tertiary) const
{
	assert(object != NULL);

	BStart(BENCH_EVAL_OBJECT);

	bool engineer = Is_Renovator();

	/*
	**	An object in limbo can never be a valid target.
	*/
	if (object == NULL || object->IsInLimbo || object->Strength == 0 || object->IsSinking) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	// An animal looks for prey in its own way, and a hidden one is nobody's prey (wildlife.h).
	if (TClass->WildTraits.Behavior != WildRules::BEHAVIOR_NONE || Wildlife::Is_Hidden(object)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (StartDelivery::Is_Carrier(object)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (!object->TClass->IsAILegalTarget && !House->Is_Human_Player()) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	A stealthed object is not a legal target for a house that neither owns it
	**	nor senses its cell.
	*/
	if (RuleGate::Stealth_By_Visual_Character()) {
		if (object->Visual_Character(true, House) == VISUAL_HIDDEN && House != object->House) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	} else if (object->Cloak == CLOAKED) {
		if (!Map[object->Center_Coord()].Is_Sensed(House->HeapID) && House != object->House) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	/*
	**	A computer controlled house only targets what it knows about: objects it has in
	**	sight, that attacked it, or structures it saw before.
	*/
	// A campaign mission's own trigger-made teams keep the full map knowledge their scripts were written for.
	bool const scripted = Session.Type == GAME_NORMAL && Is_Foot() && ((FootClass const *)this)->Team != NULL
		&& !((FootClass const *)this)->Team->Class->IsAutocreate;
	// Outside the campaign, a structure's own scan of its weapon range takes any unit or aircraft there, seen or not: its
	// weapon can reach past its sight (Component Tower: sight 4 cells, RPG upgrade 8, SAM upgrade 15). The house does not
	// come to know the object by it. A deployed vehicle counts as a unit here. A structure must have been seen: a computer
	// knows it, a human has explored its ground.
	// Units keep the knowledge rule.
	bool const structure_scan = Session.Type != GAME_NORMAL && RTTI == RTTI_BUILDING && (method & THREAT_RANGE) != 0;
	if (structure_scan) {
		bool const structure = object->RTTI == RTTI_BUILDING && !object->Considered_Vehicle();
		bool const seen = !structure || (House->Is_Human_Player() ? Explored::Has_Seen(House, (BuildingClass const *)object) : AIVision::Is_Known(object, House));
		if (!DefenceTarget::May_Take(structure, seen)) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	} else if (!scripted && !AIVision::Is_Known(object, House)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	A target this unit recently gave up on as unreachable is not picked straight back up.
	*/
	if (Is_Foot() && ((FootClass const *)this)->Recently_Unreachable(object)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (!object->IsLocked) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	If the object is in a "harmless" state, then don't bother to consider it
	**	a threat.
	*/
	if (object->Current_Mission_Control().IsNoThreat) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (object->HeightAGL < -20) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	If the object is not within the desired zone, then ignore it, but only if
	**	zone checking is desired.
	*/
	Coord objectcoord = object->Center_Coord();
	if (zone != -1 && Map.Get_Cell_Zone(objectcoord.As_Cell(), TClass->MZone, object->IsOnBridge) != zone) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	A fixed-gun vehicle that reverses or fires from its route cannot turn to a target, so it only
	**	takes one its gun bears on.
	*/
	if (Is_Foot() && !((FootClass const *)this)->Fixed_Gun_Bears(objectcoord, (method & THREAT_RANGE) != 0)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	A game mode's truce (gamemode.h): another player's units and structures are not targets
	**	until it ends.
	*/
	if (GameModes::Truce_Between(House, object->House)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	Friendly units are never considered a good target. Bail if this
	**	object is a friend.  Unless we're a medic, of course.  But then,
	**	only consider it a target if it's injured.
	*/
	bool const hostile_lifeform = Hostile_Lifeform_To(House, object);
	bool const ally = LifeformThreat::Counts_As_Ally(House->Is_Ally(object), hostile_lifeform);
	bool const tiberium_heal = Is_Tiberium_Healer() && object->Is_Tiberium_Friendly();
	if (tiberium_heal && !ally) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}
	if ((RTTI != RTTI_INFANTRY || !((InfantryClass *)this)->IsBerzerk) && ally) {
		if (Combat_Damage() < 0 || engineer || tiberium_heal) {
			if (object->HealthRatio >= Rule->ConditionGreen) {
				BEnd(BENCH_EVAL_OBJECT);
				return(false);
			}
			if (Combat_Damage() < 0 && !Can_Heal_Target(object)) {
				BEnd(BENCH_EVAL_OBJECT);
				return(false);
			}
			if (Rule->HealerEscort && !engineer && Is_Foot() && static_cast<FootClass const *>(this)->Recently_Unreachable(object)) {
				BEnd(BENCH_EVAL_OBJECT);
				return(false);
			}
		} else {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	if (Scen->Special.IsHarvesterImmune) {
		if (Rule->HarvesterUnit.Is_In_List((UnitTypeClass const *)object->Class_Of())) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	// An animal bound to a habitat never starts for prey it could not follow.
	if (!Habitat::Can_Hunt(*this, (TechnoClass *)object)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	If the object is further away than allowed, bail.
	*/
	int dist = Distance_To(object);
	if (range > 0 && dist > range) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (range == 0) {
		if (!Is_Weapon_Equipped()) {
			if (dist > TClass->ThreatRange) {
				BEnd(BENCH_EVAL_OBJECT);
				return(false);
			}
		} else {
			int primary = What_Weapon_Should_I_Use((AbstractClass *)object);
			if (!In_Range((TechnoClass *)object, primary)) {
				BEnd(BENCH_EVAL_OBJECT);
				return(false);
			}
		}
	}

	if (Prone_Hold_Hides(this, object, range)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	If the object is not visible, then bail. Human controlled units
	**	are always considered to be visible.
	*/
	if (House->Is_Player_Control() && !object->IsOwnedByPlayer && !object->IsDiscoveredByPlayer && Session.Type == GAME_NORMAL && object->RTTI != RTTI_AIRCRAFT) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (object->RTTI == RTTI_BUILDING && (((BuildingClass *)object)->Class->IsInvisibleInGame || ((BuildingClass *)object)->IsRubble)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	Quickly eliminate all unit types that are not allowed according to the mask
	**	value.
	*/
	RTTIType otype = object->RTTI;
	if (!((1 << otype) & mask) && (!(mask & 2) || !object->Considered_Vehicle())) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);		// Mask failure.
	}

	if (LifeformThreat::Passive_Owner_Skipped(object->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL, hostile_lifeform)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	Determine if the target is theoretically allowed to be a target. If
	**	not, then bail.
	*/
	TechnoTypeClass const * tclass = object->TClass;
	if (!tclass->IsLegalTarget && !SuperClass::Is_Borrowed_Dropship(object)) {
		bool const sam_site = RTTI == RTTI_BUILDING && PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && PrimaryWeapon->Bullet->IsAntiAircraft && !PrimaryWeapon->Bullet->IsAntiGround;

		// A dropship in a team is a scripted reinforcement and stays untargetable, as in the original.
		bool const free_dropship = tclass->IsDropship && object->In_Air() && object->Is_Foot() && ((FootClass const *)object)->Team == NULL;
		if (!RuleGate::SAM_Tracks_Dropships() || !sam_site || !free_dropship) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);		// Legality failure.
		}
	}

	if ((tclass->IsTrain || tclass->IsImmune) && RTTI == RTTI_INFANTRY && ((InfantryClass *)this)->Class->IsVehicleThief) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	// A disguise defeats the scan unless this type, or the rules for a computer house, see through it.
	if (otype == RTTI_INFANTRY && ((InfantryTypeClass const *)tclass)->IsDisguised) {
		if (!Techno_Type_Class()->IsDetectDisguise && (!Rule->AIDetectDisguise || House->Is_Human_Player())) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}
	}

	// An independent tertiary weapon scans for itself: its own reach decides, not that of the other two.
	if (tertiary ? !Weapon_May_Hit_Layer(object, TertiaryWeapon::Slot) : May_Never_Hit_Target(object)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	Special case so that SAM site doesn't fire on aircraft that are landed or low loaded carryalls.
	*/
	if (PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && !PrimaryWeapon->Bullet->IsAntiGround) {
		if (object->Height == 0 || (object->RTTI == RTTI_AIRCRAFT && ((AircraftClass const *)object)->Is_Low_Loaded_Carryall())) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	/*
	**	If only allowed to attack civilians, then eliminate all other types.
	*/
	if (method & THREAT_CIVILIANS) {
		object->Owner_HouseClass(); /// The result is unused.
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	If the scan is limited to capturable buildings only, then bail if the examined
	**	object isn't a capturable building.
	*/
	if ((method & THREAT_CAPTURE) && (otype != RTTI_BUILDING || !((BuildingTypeClass const *)tclass)->IsCaptureable)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (ZeroRangeTarget::Should_Skip_Auto_Target(
			otype == RTTI_BUILDING,
			object->Considered_Vehicle(),
			object->PrimaryWeapon != NULL,
			object->PrimaryWeapon != NULL ? object->PrimaryWeapon->Range : 0)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	SPECIAL CASE: Friendly units won't automatically fire on buildings
	**	if the building is not aggressive. That is, unless it is part of a team. A team
	**	is allowed to pick any target it so chooses.
	*/
	bool const hunts_in_sight = Is_Foot() && Stance::Hunts_In_Sight(((FootClass const *)this)->Stance);
	bool const engages_buildings = Is_Foot() && RTTI != RTTI_AIRCRAFT && Stance::Engages_Buildings(((FootClass const *)this)->Stance, Rulesets::Is_Definitive(), Session.Type == GAME_NORMAL);
	bool const ranks_targets = hunts_in_sight || engages_buildings;
	if ((!Is_Foot() || !((FootClass *)this)->Team != NULL) && !ranks_targets && !structure_scan &&
			House->Is_Human_Player() && !object->Considered_Vehicle() &&
			otype == RTTI_BUILDING && object->PrimaryWeapon == NULL) {

		if (!engineer) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	// A human's defences leave walls alone, and structures a map's trigger watches to direct orders, as units do.
	if (structure_scan && House->Is_Human_Player() && otype == RTTI_BUILDING && !object->Considered_Vehicle()) {
		BuildingTypeClass const * const btype = (BuildingTypeClass const *)tclass;
		if (btype->IsWall || btype->IsFirestormWall || btype->IsLaserFence || Objective::Is_Objective(object, House)) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	// Aggressive units and Definitive Guard/Hold Ground units leave mission objectives to direct orders (objective.h).
	if (ranks_targets && House->Is_Human_Player() && !House->Is_Ally(object->House) && Objective::Is_Objective(object, House)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	if (engineer) {
		if (object->RTTI != RTTI_BUILDING || (!House->Is_Ally(object->House) && Cheats::Spares(object)) || (House->Is_Ally(object->House) && (object->HealthRatio > Rule->ConditionRed || !((BuildingClass *)object)->Class->Cost_Of(House)))) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	if ((method & THREAT_CAPTURE) != 0 && !House->Is_Ally(object->House) && Cheats::Spares(object)) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	/*
	**	If the search is restricted to Tiberium processing objects, then
	**	perform the special qualification check now.
	*/
	if (method & THREAT_TIBERIUM) {
		if (tclass->Capacity == 0) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}
	if (method & THREAT_HARVESTERS) {
		bool const is_unit = (object->RTTI == RTTI_UNIT);
		bool const is_harv = is_unit && static_cast<UnitClass const *>(object)->Class->IsToHarvest;
		if (!HarvesterQuarry::Accepts_Target(is_unit, is_harv)) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	CellClass * cell_this = &Map[Get_Coord()];
	CellClass * cell_that = &Map[object->Get_Coord()];
	if (cell_this->IsUnderBridge && cell_that->IsUnderBridge && IsOnBridge != object->IsOnBridge) {
		BEnd(BENCH_EVAL_OBJECT);
		return(false);
	}

	bool webbysecondary = false;
	WarheadTypeClass const * wh = NULL;
	WeaponTypeClass const * secondary = SecondaryWeapon;
	if (secondary != NULL) {
		wh = secondary->WarheadPtr;
		if (wh != NULL && wh->IsWebby) {
			webbysecondary = true;
		}
	}

	if (!webbysecondary) {
		WeaponTypeClass const * primary = PrimaryWeapon;
		if (primary != NULL) {
			wh = primary->WarheadPtr;
		} else {
			wh = NULL;
		}
	}

	if (wh && wh->IsWebby) {
		if (object->RTTI == RTTI_INFANTRY) {
			InfantryClass const * infantry = dynamic_cast<const InfantryClass *>(object);
			if (infantry != NULL && infantry->ProneStruggleTimer > wh->WebDuration / 4) {
				BEnd(BENCH_EVAL_OBJECT);
				return(false);
			}
		}
	}


	{
		int const which = What_Weapon_Should_I_Use(const_cast<TechnoClass *>(object));
		WeaponTypeClass const * const chosen = (which >= 0) ? Get_Class_Weapon_Data(which)->Weapon : NULL;
		bool const in_team = Is_Foot() && ((FootClass const *)this)->Team != NULL;
		if (chosen != NULL && chosen->WarheadPtr != NULL && !chosen->WarheadPtr->Can_Passive_Acquire_Armor(object->TClass->Armor)) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
		if (chosen != NULL && chosen->Bullet != NULL
			&& !Torpedo::Allows_Auto_Target(chosen->Bullet->IsTorpedo, Map[object->Center_Coord()].Land_Type() == LAND_WATER, in_team)) {
			BEnd(BENCH_EVAL_OBJECT);
			return(false);
		}
	}

	/*
	**	If this target value is better than the previously recorded best
	**	target value then record this target for possible return as the
	**	best.
	*/
	if (Rule->HealerEscort && ally && (RTTI != RTTI_INFANTRY || !((InfantryClass *)this)->IsBerzerk)
		&& (Combat_Damage() < 0 || tiberium_heal)) {
		value = Patient_Triage_Score(object, coord);
		BEnd(BENCH_EVAL_OBJECT);
		return(value > 0);
	}

	value = Target_Threat((TechnoClass *)object, coord);

	/*
	**	If the candidate object is owned by the designated enemy of this house, then
	**	give it a higher value. This will tend to gravitate attacks toward the main
	**	antagonist of this house.
	*/
	if (House->IsAllToHunt && House->Enemy != HOUSE_NONE && object->House != Houses[House->Enemy]) {
		value = 1;
	}

	/*
	**	If power plants are to be considered a greater threat, then increase
	**	their value here. Buildings that produce no power are not considered
	**	a threat.
	*/
	if ((method & THREAT_POWER) && otype == RTTI_BUILDING) {
		if (((BuildingTypeClass const *)tclass)->Power > 0) {
			value += ((BuildingTypeClass const *)tclass)->Power * 1000;
		} else {
			value = 0;
		}
	}

	/*
	**	If factories are to be considered a greater threat, then don't
	**	consider any non-factory building.
	*/
	if ((method & THREAT_FACTORIES) && otype == RTTI_BUILDING) {
		if (((BuildingTypeClass const *)tclass)->ToBuild == RTTI_NONE) {
			value = 0;
		}
	}

	/*
	**	If base defensive structures are to be considered a greater threat, then
	**	don't consider an unarmed building to be a threat.
	*/
	if (method & THREAT_BASE_DEFENSE) {
		if (object->PrimaryWeapon == NULL) {
			value = 0;
		}
	}

	/*
	**	Possibly cause a reduction of the target's value if it is nearby friendly
	**	structures and the primary weapon of this object is flagged for
	**	friendly fire supression special check logic.
	*/
	double areamod = Area_Modify(object->Center_Coord().As_Cell());
	if (areamod != 1) {
		value = areamod * value;
	}

	/*
	**	Lessen threat as a factor of distance.
	*/
	if (value) {
		value = std::max(1, value);
		if (ranks_targets) {
			// The weapon the unit would use decides whether the target can be hurt at all.
			WeaponTypeClass const * const hunt_weapon = Get_Class_Weapon_Data(What_Weapon_Should_I_Use((AbstractClass *)object))->Weapon;
			bool const can_damage = hunt_weapon != NULL && hunt_weapon->WarheadPtr != NULL && hunt_weapon->WarheadPtr->Armor_Modifier(object->Class_Of()->Armor) != 0;
			value += Stance::Target_Tier_Bonus(Stance::Target_Tier(object->RTTI == RTTI_UNIT || object->RTTI == RTTI_AIRCRAFT || object->Considered_Vehicle(),
				object->RTTI == RTTI_INFANTRY, object->RTTI == RTTI_BUILDING && object->PrimaryWeapon != NULL, can_damage));
		}
		// Fixed-gun vehicles prefer comparable in-range threats already inside their firing cone
		// over forcing a hull turn toward targets off-nose.
		if (Rulesets::Is_Definitive() && RTTI == RTTI_UNIT) {
			UnitTypeClass const * ut = static_cast<UnitClass const *>(this)->Class;
			if (ut != NULL && (!ut->IsTurretEquipped || ut->IsLockTurret)) {
				int const cone = std::max(ReverseMove::Arc_From_Degrees(ut->TurretArc), (int)DIR_STEP_16);
				DirType const toward = ::Direction(coord, object->Center_Coord());
				if (ReverseMove::In_Arc(PrimaryFacing.Current().Facing, toward.Facing, cone)
					&& In_Range(const_cast<TechnoClass *>(object), What_Weapon_Should_I_Use(const_cast<TechnoClass *>(object)))) {
					value += std::max(value / 2, 250);
				}
			}
		}
		BEnd(BENCH_EVAL_OBJECT);
		return(true);
	}
	value = 0;
	BEnd(BENCH_EVAL_OBJECT);
	return(false);
}


/***********************************************************************************************
 * TechnoClass::Evaluate_Cell -- Determine the value and object of specified cell.             *
 *                                                                                             *
 *    This routine will examine the specified cell and return with the potential target        *
 *    object it contains and the value of it. Use this routine when searching for threats.     *
 *                                                                                             *
 * INPUT:   method   -- The scan method to use for target searching.                           *
 *                                                                                             *
 *          mask     -- Prebuilt mask of object RTTI types acceptable for scanning.            *
 *                                                                                             *
 *          range    -- Scan range limit to use for elimination purposes. This ensures that    *
 *                      objects in the "corner" of a square scan get properly discarded.       *
 *                                                                                             *
 *          object   -- Pointer to object pointer to be filled in with the object at this      *
 *                      cell as a valid target.                                                *
 *                                                                                             *
 *          value    -- Reference to the value of the object in this cell. It will be set      *
 *                      according to the object's value.                                       *
 *                                                                                             *
 *          zone     -- The zone restriction if any. A -1 means no zone check required.        *
 *                                                                                             *
 * OUTPUT:  Was a valid potential target found in this cell?                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/19/1995 JLB : Created.                                                                 *
 *   09/22/1995 JLB : Zone checking enabled.                                                   *
 *=============================================================================================*/
bool TechnoClass::Evaluate_Cell(ThreatType method, int mask, Cell const & cell, int range, TechnoClass const * * object, int & value, int zone, bool tertiary) const
{
	BStart(BENCH_EVAL_CELL);

	*object = NULL;
	value = 0;

	/*
	**	Fetch the techno object from the cell. If there is no
	**	techno object there, then bail.
	*/
	CellClass * cellptr = &Map[cell];

	/*
	**	Don't consider for evaluation a cell that is not within the same zone. Only
	**	perform this check if zone checking is required.
	*/
	if (zone != -1 && Map.Get_Cell_Zone(cell, TClass->MZone, true) != zone) {
		BEnd(BENCH_EVAL_CELL);
		return(false);
	}

	ObjectClass const * tentative = cellptr->Cell_Occupier(true);
	if (tentative == NULL) {
		tentative = cellptr->Cell_Occupier(false);
	}

	if (Combat_Damage() < 0 || (Rule->HealerEscort && Is_Tiberium_Healer())) {
		TechnoClass const * best_tech = NULL;
		int best_val = 0;
		while (tentative != NULL) {
			if (tentative != this) {
				TechnoClass * candidate = Dynamic_Cast<TechnoClass *>((ObjectClass *)tentative);
				if (candidate != NULL && !Prone_Hold_Hides(this, candidate, range)) {
					int cand_val = 0;
					if (Evaluate_Object(method, mask, range, candidate, cand_val, -1, COORD_NONE, tertiary) && (best_tech == NULL || cand_val > best_val)) {
						best_tech = candidate;
						best_val = cand_val;
					}
				}
			}
			tentative = tentative->Next;
		}
		if (best_tech != NULL) {
			*object = best_tech;
			value = best_val;
			BEnd(BENCH_EVAL_CELL);
			return(true);
		}
		BEnd(BENCH_EVAL_CELL);
		return(false);
	}

	TechnoClass * tech = NULL;
	while (tentative != NULL) {
		if (tentative != this) {
			TechnoClass * candidate = Dynamic_Cast<TechnoClass *>((ObjectClass *)tentative);

			// A soldier the scan cannot notice must not stand in for the others in its cell.
			if (candidate && !Prone_Hold_Hides(this, candidate, range)) {
				bool const ally = LifeformThreat::Counts_As_Ally(House->Is_Ally(candidate), Hostile_Lifeform_To(House, candidate));
				if (Is_Tiberium_Healer() && candidate->Is_Tiberium_Friendly()) {
					if (candidate->HealthRatio < Rule->ConditionGreen && ally) {
						tech = candidate;
						break;
					}
				} else {
					if (!ally
						|| (RTTI == RTTI_INFANTRY && ((InfantryClass*)this)->IsBerzerk)
						|| (Is_Renovator()
							&& CurrentMission == MISSION_GUARD_AREA
							&& candidate->HealthRatio <= Rule->ConditionRed
							&& candidate->RTTI == RTTI_BUILDING
							&& ((BuildingClass*)candidate)->Class->Cost_Of(candidate->House) > 0)) {

						tech = candidate;
						break;
					}
				}
			}
		}
		tentative = tentative->Next;
	}

	if (tech == NULL) {
		BEnd(BENCH_EVAL_CELL);
		return(false);
	}
	*object = tech;

	bool result = Evaluate_Object(method, mask, range, tech, value, -1, COORD_NONE, tertiary);

	BEnd(BENCH_EVAL_CELL);
	return(result);
}


/***********************************************************************************************
 * TechnoClass::Evaluate_Just_Cell -- Evaluate a cell as a target by itself.                   *
 *                                                                                             *
 *    This will examine the cell (as if it contained no sentient objects) and determine a      *
 *    target value to assign to it. Typically, this is only useful for wall destroyable        *
 *    weapons when dealing with enemy walls.                                                   *
 *                                                                                             *
 * INPUT:   cell  -- The cell to examine and evaluate.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with the target value to assign to this cell.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/10/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Evaluate_Just_Cell(Cell const & cell) const
{
	BStart(BENCH_EVAL_WALL);

	/*
	**	First, only computer objects are allowed to automatically scan for walls.
	*/
	if (House->Is_Human_Player()) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	Even then, if the difficulty indicates that it shouldn't search for wall
	**	targets, then don't allow it to do so.
	*/
	if (!Rule->Diff[House->Difficulty].IsWallDestroyer) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	Determine if, in fact, a wall is located at this cell location.
	*/
	CellClass const * cellptr = &Map[cell];
	if (cellptr->Overlay == OVERLAY_NONE || !OverlayTypes[cellptr->Overlay]->IsWall) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	As a convenience to the target scanning logic, don't consider any wall to be
	**	a target if it isn't in range of the primary weapon.
	*/
	int primary = What_Weapon_Should_I_Use(&Map[cell]);
	if (!In_Range(cell, primary)) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	See if the object has a weapon that can damage walls.
	*/
	if (PrimaryWeapon == NULL || PrimaryWeapon->WarheadPtr == NULL) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	If the weapon cannot deal with ground based targets, then don't consider
	**	this a valid cell target.
	*/
	if (PrimaryWeapon->Bullet != NULL && !PrimaryWeapon->Bullet->IsAntiGround) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	If the primary weapon cannot destroy a wall, then don't give the cell any
	**	value as a target.
	*/
	if (!PrimaryWeapon->WarheadPtr->IsWallDestroyer) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	If this is a friendly wall, then don't attack it.
	*/
	if (!WallTarget::Owner_Index_Valid((int)cellptr->Owner, Houses.Count()) || Houses[cellptr->Owner] == NULL || House->Is_Ally(Houses[cellptr->Owner])) {
		BEnd(BENCH_EVAL_WALL);
		return(0);
	}

	/*
	**	Since a wall was found, then return a value adjusted according to the range the wall
	**	is from the object. The greater the range, the lesser the value returned.
	*/
	BEnd(BENCH_EVAL_WALL);
	return(Weapon_Range(0) - Distance(cell));
}


/***********************************************************************************************
 * TechnoClass::Greatest_Threat -- Determines best target given search criteria.               *
 *                                                                                             *
 *    This routine will scan game objects looking for the best target. It is used by the       *
 *    general target searching processes. The type of target scan to perform is controlled     *
 *    by the method control parameter.                                                         *
 *                                                                                             *
 * INPUT:   method   -- The method control parameter is used to control the type of target     *
 *                      scan performed. It consists of a series of bit flags (see ThreatType)  *
 *                      that are combined to form the target scan desired.                     *
 *                                                                                             *
 * OUTPUT:  Returns the target value of a suitable target. If no target was found then the     *
 *          value TARGET_NONE is returned.                                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/14/1994 JLB : Created.                                                                 *
 *   06/20/1995 JLB : Greatly optimized scan method.                                           *
 *   09/22/1995 JLB : Takes into account the zone (if necessary).                              *
 *   05/30/1996 JLB : Tighter elimination mask checking.                                       *
 *=============================================================================================*/
extern bool Phase2_Optimisations;

static bool Has_Low_Loaded_Carryall(void)
{
	if (Phase2_Optimisations) {
		return(SimCache::Has_Low_Loaded_Carryall());
	}
	for (int index = 0; index < Aircraft.Count(); index++) {
		if (Aircraft[index] != NULL && Aircraft[index]->Is_Low_Loaded_Carryall()) {
			return(true);
		}
	}
	return(false);
}


bool TechnoClass::Is_First_Defence_Target(TechnoClass const * object)
{
	return(DefenceTarget::Is_First_Group(object->RTTI == RTTI_BUILDING, object->PrimaryWeapon != NULL, object->Considered_Vehicle()));
}


static bool Evaluate_Low_Loaded_Carryall(
	TechnoClass const * self,
	ThreatType method,
	int mask,
	int range,
	AircraftClass const * air,
	int & value,
	int zone,
	Coord const & coord,
	bool onlyenemy)
{
	if (air == NULL || air == (TechnoClass const *)self || !air->Is_Low_Loaded_Carryall()) {
		return(false);
	}
	if ((onlyenemy && air->House->HeapID != self->House->Enemy) ||
		((method & THREAT_ALLIES) && !self->House->Is_Ally(air->House))) {
		return(false);
	}
	Cell const air_cell = air->Center_Coord().As_Cell();
	if (!Map.In_Radar(air_cell)) {
		return(false);
	}
	if (zone != -1 && Map.Get_Cell_Zone(air_cell, self->TClass->MZone, true) != zone) {
		return(false);
	}
	bool const is_healer = (self->Heal_Kind() & HealerTriage::KIND_MECHANICAL) != 0;
	bool const is_tib_healer = self->Combat_Damage() >= 0 && self->Is_Tiberium_Healer();
	bool const is_berzerk = self->RTTI == RTTI_INFANTRY && ((InfantryClass const *)self)->IsBerzerk;
	if (!CarryallRules::Cell_Ally_Enemy_OK(
		is_healer,
		is_tib_healer,
		air->Is_Tiberium_Friendly(),
		air->HealthRatio < Rule->ConditionGreen,
		self->House->Is_Ally(air),
		is_berzerk)) {
		return(false);
	}
	return(self->Evaluate_Object(method, mask, range, air, value, -1, coord));
}


template<typename OnMatchFn>
static void Scan_Low_Loaded_Carryalls_At_Ring(
	TechnoClass const * self,
	ThreatType method,
	int mask,
	int range,
	int zone,
	Cell const & origin,
	int radius,
	bool onlyenemy,
	OnMatchFn on_match)
{
	if (Phase2_Optimisations) {
		std::vector<AircraftClass *> const & carryalls = SimCache::Carryall_Aircraft();
		for (size_t i = 0; i < carryalls.size(); i++) {
			AircraftClass const * air = carryalls[i];
			if (air == NULL || !air->Is_Low_Loaded_Carryall()) {
				continue;
			}
			Cell const air_cell = air->Center_Coord().As_Cell();
			if (std::max(std::abs(air_cell.X - origin.X), std::abs(air_cell.Y - origin.Y)) != radius) {
				continue;
			}
			int value = 0;
			if (Evaluate_Low_Loaded_Carryall(self, method, mask, range, air, value, zone, COORD_NONE, onlyenemy)) {
				on_match(air, value);
			}
		}
		return;
	}
	for (int index = 0; index < Aircraft.Count(); index++) {
		AircraftClass const * air = Aircraft[index];
		if (air == NULL || !air->Is_Low_Loaded_Carryall()) {
			continue;
		}
		Cell const air_cell = air->Center_Coord().As_Cell();
		if (std::max(std::abs(air_cell.X - origin.X), std::abs(air_cell.Y - origin.Y)) != radius) {
			continue;
		}
		int value = 0;
		if (Evaluate_Low_Loaded_Carryall(self, method, mask, range, air, value, zone, COORD_NONE, onlyenemy)) {
			on_match(air, value);
		}
	}
}


AbstractClass * TechnoClass::Greatest_Threat(ThreatType method, Coord const & coord, bool onlyenemy) const
{
	BStart(BENCH_GREATEST_THREAT);

	ObjectClass const * bestobject = NULL;
	int bestval = -1;
	int zone = -1;

	TargetScan++;

	if (TClass->IsNoAutoFire && (House->Is_Human_Player() || Rulesets::Is_Definitive())) {
		BEnd(BENCH_GREATEST_THREAT);
		return(NULL);
	}

	/*
	**	Determine the zone that the target must be in. For aircraft and gunboats, they
	**	ignore zones since they either can fly over any zone or are designed to fire into
	**	other zones. If scanning for targets that are within range, then zone checking need
	**	not be performed -- range checking is much more thorough and effective.
	*/
	if (!(method & THREAT_RANGE) &&
		RTTI != RTTI_BUILDING &&
		RTTI != RTTI_AIRCRAFT) {

		zone = Map.Get_Cell_Zone(Center_Coord().As_Cell(), TClass->MZone, true);
	}

	/*
	**	Hack for dogs, 'cause they can only consider infantrymen to be a
	**	threat.  Medics also.
	*/
	unsigned char const heal_kind = Heal_Kind();
	if (heal_kind != HealerTriage::KIND_NONE) {
		int heal_threats = THREAT_ALLIES | (method & (THREAT_RANGE | THREAT_AREA));
		if (HealerTriage::Treats_Infantry(heal_kind)) {
			heal_threats |= THREAT_INFANTRY;
		}
		if (heal_kind & HealerTriage::KIND_MECHANICAL) {
			heal_threats |= THREAT_VEHICLES;
		}
		method = ThreatType(heal_threats);
	} else if (RTTI == RTTI_INFANTRY && ((InfantryClass *)this)->Class->IsEngineer) {
		method = ThreatType(method & ~(THREAT_INFANTRY | THREAT_VEHICLES));
	} else if (RTTI == RTTI_UNIT) {
		if (Combat_Damage() < 0) {
			method = ThreatType(THREAT_VEHICLES|THREAT_ALLIES|(method & (THREAT_RANGE|THREAT_AREA)));
		} else if (Is_Renovator()) {
			method = ThreatType(method & ~(THREAT_INFANTRY|THREAT_VEHICLES));
		}
	}

	/*
	**	Build a quick elimination mask. If the RTTI of the object doesn't
	**	qualify with this mask, then we KNOW that it shouldn't be considered.
	*/
	int mask = 0;
	if (method & THREAT_CIVILIANS) mask |= ((1 << RTTI_BUILDING)|(1 << RTTI_INFANTRY)|(1 << RTTI_UNIT));
	if (method & THREAT_AIR) mask |= (1 << RTTI_AIRCRAFT);
	if (method & (THREAT_BUILDINGS|THREAT_FACTORIES|THREAT_POWER|THREAT_BASE_DEFENSE|THREAT_TIBERIUM|THREAT_CAPTURE)) mask |= (1 << RTTI_BUILDING);
	if (method & THREAT_INFANTRY) mask |= (1 << RTTI_INFANTRY);
	if (method & (THREAT_VEHICLES|THREAT_TIBERIUM|THREAT_HARVESTERS)) mask |= (1 << RTTI_UNIT);

	/*
	**	Limit area target scans use a method where the actual map cells are
	**	examined for occupants. The occupant is then examined in turn. The
	**	best target within the area is returned as a target.
	*/
	if (method & (THREAT_AREA|THREAT_RANGE)) {
		int range = 0;
		if (method & THREAT_RANGE) {
			range = Threat_Range(0);
		} else {
			if (method & THREAT_AREA) {
				if (CurrentMission == MISSION_PATROL) {
					range = Threat_Range(2);
				} else {
					range = Threat_Range(1);
				}
			}
		}


		/*
		**	BG: Miserable hack to get the stupid doctor to actually do area
		**	guarding.
		*/
		if (heal_kind != HealerTriage::KIND_NONE && (CurrentMission == MISSION_GUARD || (CurrentMission == MISSION_GUARD_AREA && TClass->ThreatRange == 0))) {
			/*
			**	Healers look for wounded allies within HealerGuardRange cells
			**	(original 2; the Definitive rules widen it).
			*/
			range = CELL_LEPTON * Rule->HealerGuardRange;
		}

		int crange = range / CELL_LEPTON;
		if (range == 0) {
			crange = std::max(Weapon_Range(0), Weapon_Range(1)) / CELL_LEPTON;
			crange++;
		}
		Cell cell = coord.As_Cell();

		/*
		**	If aircraft are a legal target, then scan through all of them at this time.
		**	Scanning by cell is not possible for aircraft since they are not recorded
		**	at the cell level.
		*/
		if (method & THREAT_AIR) {
			int _mask = mask|(1 << RTTI_INFANTRY);
			int value;
			int index;
			if (Phase2_Optimisations) {
				std::vector<TechnoClass *> const & top_technos = SimCache::Layer_Top_Technos();
				for (size_t ti = 0; ti < top_technos.size(); ti++) {
					TechnoClass * object = top_technos[ti];

					if (object->RTTI == RTTI_AIRCRAFT || (object->RTTI == RTTI_INFANTRY && ((InfantryClass *)object)->Class->IsJumpJet)) {
						if (object->RTTI == RTTI_AIRCRAFT && !CarryallRules::Air_Scan_Accepts(true, ((AircraftClass const *)object)->Is_Low_Loaded_Carryall())) {
							continue;
						}
						value = 0;
						if ((!(method & THREAT_ALLIES) || House->Is_Ally(object->House)) && object->IsDown &&
							object->In_Which_Layer() != LAYER_GROUND && (!onlyenemy || object->House->HeapID == House->Enemy) &&
							Evaluate_Object(method, _mask, range, object, value)) {

							if (value > bestval) {
								bestobject = object;
								bestval = value;
							}
						}
					}
				}

				std::vector<TechnoClass *> const & air_technos = SimCache::Layer_Air_Technos();
				for (size_t ai = 0; ai < air_technos.size(); ai++) {
					TechnoClass * object = air_technos[ai];

					if (object->RTTI == RTTI_INFANTRY) {
						value = 0;
						if ((!onlyenemy || object->House->HeapID == House->Enemy) &&
							(!(method & THREAT_ALLIES) || House->Is_Ally(object->House)) && object->IsDown &&
							object->In_Which_Layer() != LAYER_GROUND &&
							Evaluate_Object(method, _mask, range, object, value)) {

							if (value > bestval) {
								bestobject = object;
								bestval = value;
							}
						}
					}
				}
			} else {
				for (index = 0; index < Map.Layer[LAYER_TOP].Count(); index++) {
					TechnoClass * object = (TechnoClass *)Map.Layer[LAYER_TOP][index];

					if (object->RTTI == RTTI_AIRCRAFT || (object->RTTI == RTTI_INFANTRY && ((InfantryClass *)object)->Class->IsJumpJet)) {
						if (object->RTTI == RTTI_AIRCRAFT && !CarryallRules::Air_Scan_Accepts(true, ((AircraftClass const *)object)->Is_Low_Loaded_Carryall())) {
							continue;
						}
						value = 0;
						if ((!(method & THREAT_ALLIES) || House->Is_Ally(object->House)) && object->IsDown &&
							object->In_Which_Layer() != LAYER_GROUND && (!onlyenemy || object->House->HeapID == House->Enemy) &&
							Evaluate_Object(method, _mask, range, object, value)) {

							if (value > bestval) {
								bestobject = object;
								bestval = value;
							}
						}
					}
				}

				for (index = 0; index < Map.Layer[LAYER_AIR].Count(); index++) {
					TechnoClass * object = (TechnoClass *)Map.Layer[LAYER_AIR][index];

					if (object->RTTI == RTTI_INFANTRY) {
						value = 0;
						if ((!onlyenemy || object->House->HeapID == House->Enemy) &&
							(!(method & THREAT_ALLIES) || House->Is_Ally(object->House)) && object->IsDown &&
							object->In_Which_Layer() != LAYER_GROUND &&
							Evaluate_Object(method, _mask, range, object, value)) {

							if (value > bestval) {
								bestobject = object;
								bestval = value;
							}
						}
					}
				}
			}
		}

		/*
		**	When scanning the ground, always consider landed aircraft as a valid
		**	potential target. This is only true if vehicles are considered a
		**	valid target. A landed aircraft is considered a vehicle.
		*/
		if (method & THREAT_VEHICLES) {
			mask |= (1 << RTTI_AIRCRAFT);
		}

		bool const has_low_carryall = (method & THREAT_VEHICLES) && Has_Low_Loaded_Carryall();

		/*
		**	Radiate outward from the object's location, looking for the best
		**	target.
		*/
		Cell bestcell(0, 0);
		int bestcellvalue = 0;
		TechnoClass const * object;
		int value;

		// The original never recorded the score here, so the last candidate scanned won, not the best.
		// Units that rank targets by tier (Aggressive, or Definitive Guard/Hold Ground) scan every ring for the best score.
		bool const ranks_targets = Is_Foot() && (Stance::Hunts_In_Sight(((FootClass const *)this)->Stance)
			|| (RTTI != RTTI_AIRCRAFT && Stance::Engages_Buildings(((FootClass const *)this)->Stance, Rulesets::Is_Definitive(), Session.Type == GAME_NORMAL)));
		bool const healer_triage = Rule->HealerEscort && (heal_kind != HealerTriage::KIND_NONE || Is_Tiberium_Healer());
		bool const keep_best = AIFix::Ring_Scan_Keeps_Best() || ranks_targets || healer_triage;

		// A defence's scan outside the campaign keeps structures that are no defence themselves apart and takes one only
		// when it found nothing else, so the rest are compared as if such structures were not there (defencetarget.h).
		bool const defence_scan = Session.Type != GAME_NORMAL && RTTI == RTTI_BUILDING && (method & THREAT_RANGE) != 0;
		DefenceTarget::Spare<TechnoClass> spare;

		bool const can_prune_rings = Phase2_Optimisations && !(method & THREAT_CIVILIANS) && !healer_triage;
		int ring_effective_mask = 0;
		int ring_center_slack = 0;
		int ring_occ_slack = 0;
		SimOpt2::ThreatUpperBoundParams ring_bound_params;
		if (can_prune_rings) {
			ring_effective_mask = (mask & (1 << RTTI_UNIT)) ? (mask | (1 << RTTI_BUILDING) | (1 << RTTI_AIRCRAFT)) : mask;
			Coord const self_center = Center_Coord();
			Coord const ring_center = cell.As_Coord();
			ring_center_slack = std::max(std::abs(ring_center.X - self_center.X), std::abs(ring_center.Y - self_center.Y));
			ring_occ_slack = (ring_effective_mask & (1 << RTTI_BUILDING))
				? std::max(2 * CELL_LEPTON, (SimCache::Ensure_Global_Type_Bounds().MaxBuildingDimCells + 1) * CELL_LEPTON)
				: (2 * CELL_LEPTON);
			if (keep_best) {
				ring_bound_params = SimCache::Build_Threat_Bound_Params(this, method, ring_effective_mask, ranks_targets, false, true);
			}
		}

		for (int radius = 0; radius < crange; radius++) {

			/*
			**	Scan the top and bottom rows of the "box".
			*/
			for (int x = -radius; x <= radius; x++) {
				Cell newcell = cell + Cell(x, -radius);
				if (Map.In_Radar(newcell)) {
					if (Evaluate_Cell(method, mask, newcell, range, &object, value, zone)) {
						if (object != NULL && (!onlyenemy || object->House->HeapID == House->Enemy) &&
						(!(method & THREAT_ALLIES) || House->Is_Ally(object->House))) {
							if (defence_scan && !Is_First_Defence_Target(object)) {
								spare.Offer(object, value, keep_best);
							} else if (bestval < value) {
								bestobject = object;
								if (keep_best) {
									bestval = value;
								}
							}
						}
					}
					if (bestobject == NULL && spare.Object == NULL) {
						value = Evaluate_Just_Cell(newcell);
						if (bestcellvalue < value) {
							bestcellvalue = value;
							bestcell = newcell;
						}
					}
				}

				newcell = cell + Cell(x, radius);
				if (Map.In_Radar(newcell)) {
					if (Evaluate_Cell(method, mask, newcell, range, &object, value, zone)) {
						if (object != NULL && (!onlyenemy || object->House->HeapID == House->Enemy) &&
						(!(method & THREAT_ALLIES) || House->Is_Ally(object->House))) {
							if (defence_scan && !Is_First_Defence_Target(object)) {
								spare.Offer(object, value, keep_best);
							} else if (bestval < value) {
								bestobject = object;
								if (keep_best) {
									bestval = value;
								}
							}
						}
					}
					if (bestobject == NULL && spare.Object == NULL) {
						value = Evaluate_Just_Cell(newcell);
						if (bestcellvalue < value) {
							bestcellvalue = value;
							bestcell = newcell;
						}
					}
				}
			}

			/*
			**	Scan the left and right columns of the "box".
			*/
			for (int y = -(radius-1); y < radius; y++) {
				Cell newcell = cell + Cell(-radius, y);

				if (Map.In_Radar(newcell)) {
					if (Evaluate_Cell(method, mask, newcell, range, &object, value, zone)) {
						if (object != NULL && (!onlyenemy || object->House->HeapID == House->Enemy) &&
						(!(method & THREAT_ALLIES) || House->Is_Ally(object->House))) {
							if (defence_scan && !Is_First_Defence_Target(object)) {
								spare.Offer(object, value, keep_best);
							} else if (bestval < value) {
								bestobject = object;
								if (keep_best) {
									bestval = value;
								}
							}
						}
					}
					if (bestobject == NULL && spare.Object == NULL) {
						value = Evaluate_Just_Cell(newcell);
						if (bestcellvalue < value) {
							bestcellvalue = value;
							bestcell = newcell;
						}
					}
				}

				newcell = cell + Cell(radius, y);
				if (Map.In_Radar(newcell)) {
					if (Evaluate_Cell(method, mask, newcell, range, &object, value, zone)) {
						if (object != NULL && (!onlyenemy || object->House->HeapID == House->Enemy) &&
						(!(method & THREAT_ALLIES) || House->Is_Ally(object->House))) {
							if (defence_scan && !Is_First_Defence_Target(object)) {
								spare.Offer(object, value, keep_best);
							} else if (bestval < value) {
								bestobject = object;
								if (keep_best) {
									bestval = value;
								}
							}
						}
					}
					if (bestobject == NULL && spare.Object == NULL) {
						value = Evaluate_Just_Cell(newcell);
						if (bestcellvalue < value) {
							bestcellvalue = value;
							bestcell = newcell;
						}
					}
				}
			}

			if (has_low_carryall) {
				Scan_Low_Loaded_Carryalls_At_Ring(this, method, mask, range, zone, cell, radius, onlyenemy,
					[&](AircraftClass const * air, int air_value) {
						if (bestval < air_value) {
							bestobject = air;
							if (keep_best) {
								bestval = air_value;
							}
						}
					});
			}

			/*
			**	Bail early if a target has already been found and the range is at
			**	one of the breaking points (i.e., normal range or range * 2).
			*/
			if (bestobject != NULL && !ranks_targets && !healer_triage) {
				if (radius == crange/4) {
					return((ObjectClass *)bestobject);
				}
				if (radius == crange/2) {
					return((ObjectClass *)bestobject);
				}
			}
			if (bestcell != CELL_NONE) {
				return(&Map[bestcell]);
			}
			if (can_prune_rings && bestobject != NULL && radius + 1 < crange) {
				int const min_lepton_dist = std::max(0, (radius + 1) * CELL_LEPTON - ring_center_slack - ring_occ_slack);
				if (range > 0 && min_lepton_dist > range) {
					break;
				}
				if (keep_best && bestval >= SimOpt2::Compute_Threat_Upper_Bound(ring_bound_params, min_lepton_dist)) {
					break;
				}
			}
		}
		if (bestobject == NULL) {
			bestobject = spare.Object;
		}

	} else {
		/*
		**	A full map scan was requested. First scan through aircraft. The top map layer
		**	is NOT scanned since that layer will probably contain more bullets and animations
		**	than aircraft.
		*/
		int index;
		if (mask & (1L << RTTI_AIRCRAFT)) {
			for (index = 0; index < Aircraft.Count(); index++) {
				AircraftClass * object = Aircraft[index];
				if (object == NULL || !CarryallRules::Air_Scan_Accepts(true, object->Is_Low_Loaded_Carryall())) {
					continue;
				}

				int value = 0;
				if ((!onlyenemy || object->House->HeapID == House->Enemy) &&
					(!(method & THREAT_ALLIES) || House->Is_Ally(object->House)) &&
					Evaluate_Object(method, mask, -1, object, value)) {

					if (value > bestval) {
						bestobject = object;
						bestval = value;
					}
				}
			}
		}

		/*
		**	When scanning the ground, always consider landed aircraft as a valid
		**	potential target. This is only true if vehicles are considered a
		**	valid target. A landed aircraft is considered a vehicle.
		*/
		if (method & THREAT_VEHICLES) {
			mask |= (1 << RTTI_AIRCRAFT);
		}

		bool const has_low_carryall = (method & THREAT_VEHICLES) && Has_Low_Loaded_Carryall();

		/*
		**	Now scan through the entire ground layer. With Phase 2 enabled, expand outward
		**	through 16x16 sector buckets, pruning sectors whose proven mathematical upper
		**	bound cannot beat or tie-break against the best candidate found so far.
		*/
		bool const healer_hunt_triage = Rule->HealerEscort && (heal_kind != HealerTriage::KIND_NONE || Is_Tiberium_Healer());
		if (Phase2_Optimisations && !healer_hunt_triage) {
			SimCache::Ensure_Techno_Sectors();

			bool const in_cells = AIFix::Threat_Distance_In_Cells();
			bool const has_firing_coord = (coord != COORD_NONE);
			Coord const ref_coord = has_firing_coord ? coord : Center_Coord();
			int const effective_mask = (mask & (1 << RTTI_UNIT)) ? (mask | (1 << RTTI_BUILDING) | (1 << RTTI_AIRCRAFT)) : mask;
			bool const eval_ranks_targets = Is_Foot() && (Stance::Hunts_In_Sight(((FootClass const *)this)->Stance)
				|| (RTTI != RTTI_AIRCRAFT && Stance::Engages_Buildings(((FootClass const *)this)->Stance, Rulesets::Is_Definitive(), Session.Type == GAME_NORMAL)));

			SimOpt2::ThreatUpperBoundParams const global_params = SimCache::Build_Threat_Bound_Params(
				this, method, effective_mask, eval_ranks_targets, has_firing_coord, in_cells, nullptr);

			int best_dist = (bestobject != NULL && in_cells) ? coord.Distance_To(bestobject->Center_Coord()) : 0;
			int best_idx = -1;

			auto evaluate_bucket = [&](SimCache::TechnoSectorBucket const & bucket) {
				for (size_t e = 0; e < bucket.Entries.size(); e++) {
					TechnoClass * object = bucket.Entries[e].Object;
					int const tech_idx = bucket.Entries[e].TechnosIndex;
					int value = 0;
					if (object->Layer == LAYER_GROUND &&
						(!onlyenemy || object->House->HeapID == House->Enemy) &&
						(!(method & THREAT_ALLIES) || House->Is_Ally(object->House)) &&
						Evaluate_Object(method, mask, -1, object, value, zone, coord)) {

						int const cand_dist = in_cells ? coord.Distance_To(object->Center_Coord()) : 0;
						if (SimOpt2::Is_Better_Hunt_Candidate(value, cand_dist, tech_idx, bestobject != NULL, bestval, best_dist, best_idx, in_cells)) {
							bestobject = object;
							bestval = value;
							best_dist = cand_dist;
							best_idx = tech_idx;
						}
					}
				}
			};

			SimCache::TechnoSectorBucket const & oob_bucket = SimCache::Out_Of_Bounds_Bucket();
			if (!oob_bucket.Entries.empty()) {
				evaluate_bucket(oob_bucket);
			}

			Cell const origin_cell = ref_coord.As_Cell();
			int const across = SimCache::Sectors_Across();
			int const sx0 = std::clamp(origin_cell.X >> SimCache::SECTOR_SHIFT, 0, across - 1);
			int const sy0 = std::clamp(origin_cell.Y >> SimCache::SECTOR_SHIFT, 0, across - 1);
			int const max_srad = std::max({ sx0, across - 1 - sx0, sy0, across - 1 - sy0 });

			auto visit_sector = [&](int sx, int sy) {
				if ((unsigned)sx >= (unsigned)across || (unsigned)sy >= (unsigned)across) {
					return;
				}
				SimCache::TechnoSectorBucket const & bucket = SimCache::Sector_Bucket(sx, sy);
				if (bucket.Entries.empty() || (bucket.RTTIMask & (uint32_t)effective_mask) == 0) {
					return;
				}
				if (bestobject != NULL && !(method & THREAT_CIVILIANS)) {
					int const score_min_dist = SimOpt2::Sector_Min_Lepton_Distance(ref_coord.X, ref_coord.Y, sx, sy, SimCache::SECTOR_SHIFT);
					int const tie_min_dist = in_cells
						? (has_firing_coord ? score_min_dist : SimOpt2::Sector_Min_Lepton_Distance(coord.X, coord.Y, sx, sy, SimCache::SECTOR_SHIFT))
						: 0;
					int const min_idx = bucket.Entries[0].TechnosIndex;

					int const global_vmax = SimOpt2::Compute_Threat_Upper_Bound(global_params, score_min_dist);
					if (SimOpt2::Can_Prune_Hunt_Sector(global_vmax, tie_min_dist, min_idx, true, bestval, best_dist, best_idx, in_cells)) {
						return;
					}

					SimOpt2::ThreatUpperBoundParams const sec_params = SimCache::Build_Threat_Bound_Params(
						this, method, effective_mask, eval_ranks_targets, has_firing_coord, in_cells, &bucket);
					int const sec_vmax = SimOpt2::Compute_Threat_Upper_Bound(sec_params, score_min_dist);
					if (SimOpt2::Can_Prune_Hunt_Sector(sec_vmax, tie_min_dist, min_idx, true, bestval, best_dist, best_idx, in_cells)) {
						return;
					}
				}
				evaluate_bucket(bucket);
			};

			visit_sector(sx0, sy0);
			for (int srad = 1; srad <= max_srad; srad++) {
				for (int sx = sx0 - srad; sx <= sx0 + srad; sx++) {
					visit_sector(sx, sy0 - srad);
					visit_sector(sx, sy0 + srad);
				}
				for (int sy = sy0 - srad + 1; sy <= sy0 + srad - 1; sy++) {
					visit_sector(sx0 - srad, sy);
					visit_sector(sx0 + srad, sy);
				}
			}
		} else {
			for (index = 0; index < Technos.Count(); index++) {
					TechnoClass * object = Technos[index];

					int value = 0;
					if (object->Layer == LAYER_GROUND &&
						(!onlyenemy || object->House->HeapID == House->Enemy) &&
						(!(method & THREAT_ALLIES) || House->Is_Ally(object->House)) &&
						Evaluate_Object(method, mask, -1, object, value, zone, coord)) {

						if (value > bestval) {
							bestobject = object;
							bestval = value;
						} else if (value == bestval && bestobject != NULL && AIFix::Threat_Distance_In_Cells()
								&& coord.Distance_To(object->Center_Coord()) < coord.Distance_To(bestobject->Center_Coord())) {
							bestobject = object;
						}
					}
				}
		}

		if (has_low_carryall) {
			if (Phase2_Optimisations) {
				std::vector<AircraftClass *> const & carryalls = SimCache::Carryall_Aircraft();
				for (size_t ci = 0; ci < carryalls.size(); ci++) {
					AircraftClass const * air = carryalls[ci];
					int value = 0;
					if (Evaluate_Low_Loaded_Carryall(this, method, mask, -1, air, value, zone, coord, onlyenemy)) {
						if (value > bestval) {
							bestobject = air;
							bestval = value;
						} else if (value == bestval && bestobject != NULL && AIFix::Threat_Distance_In_Cells()
								&& coord.Distance_To(air->Center_Coord()) < coord.Distance_To(bestobject->Center_Coord())) {
							bestobject = air;
						}
					}
				}
			} else {
				for (index = 0; index < Aircraft.Count(); index++) {
					AircraftClass const * air = Aircraft[index];
					int value = 0;
					if (Evaluate_Low_Loaded_Carryall(this, method, mask, -1, air, value, zone, coord, onlyenemy)) {
						if (value > bestval) {
							bestobject = air;
							bestval = value;
						} else if (value == bestval && bestobject != NULL && AIFix::Threat_Distance_In_Cells()
								&& coord.Distance_To(air->Center_Coord()) < coord.Distance_To(bestobject->Center_Coord())) {
							bestobject = air;
						}
					}
				}
			}
		}
	}

	BEnd(BENCH_GREATEST_THREAT);

	/*
	**	If a good target object was found, then return with the target value
	**	of it.
	*/
	return((ObjectClass *)bestobject);
}


/***********************************************************************************************
 * TechnoClass::Owner -- Who is the owner of this object?                                      *
 *                                                                                             *
 *    Use this routine to examine this object and return who the owner is.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the house number of the owner of this object.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/09/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
HousesType TechnoClass::Owner(void) const
{
	return(House->HeapID);
}


/// <summary>
/// Returns the house that owns this techno object.
/// </summary>
/// <returns>HouseClass *; pointer to the owning house.</returns>
HouseClass * TechnoClass::Owner_HouseClass(void) const
{
	return(House);
}


/***********************************************************************************************
 * TechnoClass::Clicked_As_Target -- Sets the flash count for this techno object.              *
 *                                                                                             *
 *    Use this routine to set the flash count for the object. This flash count is the number   *
 *    of times the object will "flash". Typically it is called as a result of the player       *
 *    clicking on this object in order to make it the target of a move or attack.              *
 *                                                                                             *
 * INPUT:   count -- The number of times the object should flash.                              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/09/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Clicked_As_Target(int count)
{
	FlashCount = count;
}


/// <summary>
/// Determines whether this object's voxel library is loaded and usable.
/// Returns false if the voxel library is NULL or failed to load.
/// </summary>
/// <returns>bool; is the voxel library loaded successfully?</returns>
bool TechnoClass::Is_Voxel_Loaded(void) const
{
	if (TClass->Voxel.VoxLib == NULL) {
		return(false);
	}
	if (TClass->Voxel.VoxLib->Load_Failed()) {
		return(false);
	}
	return(true);
}


/***********************************************************************************************
 * TechnoClass::AI -- Handles AI processing for techno object.                                 *
 *                                                                                             *
 *    This routine handles AI processing for techno objects. Typically, this merely dispatches *
 *    to the appropriate AI routines for the base classes.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Make sure that this routine is only called ONCE per game tick.                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/09/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::AI(void)
{
	IronCurtainFrames = IronCurtain::Tick_Timer(IronCurtainFrames);
	if (Is_Voxel_Loaded()) {
		Rocking_AI();
		if (!IsActive) {
			return;
		}
	}

	// Asked afresh at each use: the mission run by BASECLASS::AI below can change the target.
	auto const tiberium_heal_target = [this]() {
		TechnoClass const * techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TarCom);
		return(techno != NULL && Is_Tiberium_Healer() && techno->Is_Tiberium_Friendly());
	};
	if (!House->Is_Human_Player() && TarCom != NULL && House->Is_Ally(TarCom) && Combat_Damage() >= 0 && !tiberium_heal_target()) {
		if (RTTI != RTTI_AIRCRAFT && !Is_Renovator()) {
			Assign_Target(NULL);
		}
	}

	/*
	**	Handle recoil recovery here.
	*/
	if (IsInRecoilState) {
		IsInRecoilState = false;
	}

	if (TarCom != NULL && PrimaryWeapon != NULL) {
		BarrelPitch.Set_Desired(Barrel_Pitch(TarCom));
		if (RTTI != RTTI_BUILDING || !PrimaryWeapon->IsLaser) {
			Coord coord = Predict_Target_Coord() - Turret_Coord();
			WeaponDataStruct const * wdata = Get_Class_Weapon_Data(0);
			WeaponTypeClass const * weapon = wdata->Weapon;
			double gravity = Rule->Gravity;
			BulletTypeClass const * bullet = weapon->Bullet;
			if (bullet != NULL && bullet->IsFloater) {
				gravity = Get_Floater_Gravity();
			}
			DirType dir;
			if (Calculate_Projectile_Pitch(Should_Use_High_Arc(0), weapon->MaxSpeed, std::sqrt(double(coord.X) * coord.X + double(coord.Y) * coord.Y), coord.Z, gravity, dir)) {
				BarrelPitch.Set_Desired(dir);
			} else {
				BarrelPitch.Set_Desired(DirType(DIR_E) - DirType(Dir256(TClass->FireAngle)));
			}
		}
	} else {
		if (RTTI != RTTI_BUILDING && Mission != MISSION_UNLOAD) {
			BarrelPitch.Set_Desired(DirType(DIR_E) - DirType(Dir256(TClass->FireAngle)));
		}
	}

	Door.AI();

	if (UnusedCooldown) {
		UnusedCooldown--;
	}

	Cargo.AI();

	if (IsBurstResetPending && BurstResetTimer == 0) {
		IsBurstResetPending = false;
		if (TarCom == NULL) {
			BurstIndex = 0;
		}
	}

	BASECLASS::AI();

	if (!IsActive) return;

	if (Has_Independent_Tertiary()) {
		Tertiary_AI();
	}

	if (TClass != NULL && TClass->Spawns != NULL && TClass->SpawnsNumber > 0) {
		Spawner_AI();
	}

	/*
	**	If this is a vehicle that heals itself (e.g., Mammoth Tank), then it will perform
	**	the heal logic here.
	*/
	if (Should_Self_Heal_Now()) {
		if (Strength < TClass->MaxStrength) {
			Strength++;
		}
		if (HealthRatio > Rule->ConditionYellow || HeightAGL < -10) {
			if (ParticleSystems[ATTACHED_PARTICLE_DAMAGE] != NULL) {
				ParticleSystems[ATTACHED_PARTICLE_DAMAGE]->Delete_Me();
			}
		}
	}

	/*
	**	Cloaking device processing.
	*/
	Cloaking_AI();

	if (Cloak == UNCLOAKED) {
		if (Map[Center_Coord()].Is_Cloaked(House->HeapID)) {
			Try_To_Cloak();
		}
	}

	if (Cloak == CLOAKED) {
		if (!RuleGate::Field_Uncloaks_Occupants()) {
			if (!Map[Center_Coord()].Is_Cloaked(House->HeapID)) {
				Try_To_Cloak();
			}
		} else if (!Map[Center_Coord()].Is_Cloaked(House->HeapID) && Should_Uncloak()) {
			Do_Uncloak();
		}
	}

	/*
	**	If for some strange reason, the computer is firing upon itself, then
	**	tell it not to.
	*/
	if (Session.Type == GAME_NORMAL && !House->Is_Player_Control() && TarCom != NULL) {
		if (House->Is_Ally(TarCom)) {
			if (Combat_Damage() > 0 && !tiberium_heal_target()) {
				Assign_Target(NULL);
			}
		} else if (Combat_Damage() < 0) {
			Assign_Target(NULL);
		}
	}

	if (TarCom != NULL && Session.Type != GAME_NORMAL && House->IsHuman) {
		if (Combat_Damage() < 0 && !House->Is_Ally(TarCom)) {
			Assign_Target(NULL);
		}
	}

	if (TarCom != NULL && TarCom->RTTI == RTTI_AIRCRAFT) {
		AircraftClass * tarcom = (AircraftClass *)TarCom;
		if (RTTI == RTTI_UNIT && Combat_Damage() < 0 && (tarcom->HeightAGL > 0 || Map[tarcom->Get_Coord()].Cell_Building() != NULL)) {
			Assign_Target(NULL);
		}
	}

	/*
	**	Perform a maintenance check to see that if somehow this object is trying to fire
	**	upon an object it can never hit (because it can't reach it), then abort the tarcom
	*/
	// Drop an attack target (including a player order) once it is in the air and no weapon can hit it.
	if (TarCom != NULL && TarCom->In_Air() && May_Never_Hit_Target(TarCom)) {
		Assign_Target(NULL);
	}

	bool player_attack = Keeps_Player_Attack();
	bool const exempt_mission = AutoTarget::Is_Exempt_Mission(
		CurrentMission == MISSION_CAPTURE || MissionQueue == MISSION_CAPTURE,
		CurrentMission == MISSION_SABOTAGE || MissionQueue == MISSION_SABOTAGE,
		CurrentMission == MISSION_UNLOAD || MissionQueue == MISSION_UNLOAD);
	if (AutoTarget::Should_Run_Periodic_Recheck(
			static_cast<unsigned>(Frame),
			Fetch_ID(),
			TarCom != NULL,
			player_attack,
			exempt_mission) && !Can_Retain_Auto_Target(false)) {
		Assign_Target(NULL);
	}
	// A vehicle sent at a veinhole while still in its factory stands in no zone yet: it keeps the target until it is out.
	bool const leaving_factory = RTTI == RTTI_UNIT && In_Radio_Contact() && AIOpportunity::On_Vein_Errand((FootClass const *)this);
	if (RTTI != RTTI_AIRCRAFT && TarCom != NULL && !Is_In_Team() && !player_attack && !leaving_factory) {
		FootClass * foot = NULL;
		if (Is_Foot()) foot = (FootClass *)this;
		if (foot == NULL || foot->NavCom == NULL) {
			if (!Is_In_Same_Zone_As((ObjectClass *)TarCom)) {
				if (Is_Foot()) {
					foot->Approach_Target();
				}
				if (foot == NULL || foot->NavCom == NULL) {
					int primary = What_Weapon_Should_I_Use(TarCom);
					if (!In_Range(TarCom, primary)) {
						Assign_Target(NULL);
					}
				}
			}
		}
	}

	/*
	**	Update the animation timer system. If the animation stage
	**	changes, then flag the object to be redrawn as well as determine
	**	if the current animation process needs to change.
	*/
	if (RTTI != RTTI_BUILDING) {
		if (RTTI == RTTI_INFANTRY && House != NULL && About_To_Change()) {
			auto & soldier = *static_cast<InfantryClass *>(this);
			if (soldier.Doing == DO_WALK || soldier.Doing == DO_CRAWL) {
				auto const timing = InfantryFrames::Walk_Timing(soldier.Doing, soldier.Current_Speed(), Get_Max_Speed(), Frame);
				Just_Set_Rate(timing.Delay);
				Set_Stage(Fetch_Stage() + timing.Advance - 1);
			}
		}
		StageClass::Graphic_Logic();
	}

	/*
	**	If the object is flashing and a change of flash state has occurred, then mark the
	**	object to be redrawn.
	*/
	unsigned int oldflash = FlashCount;
	bool was_flash_on = ((oldflash / 2) % 2) == 1;

	if (FlasherClass::Process()) {
		Mark(MARK_CHANGE);
	}

	if (oldflash != 0 && oldflash != FlashCount && RTTI == RTTI_BUILDING) {
		if (was_flash_on != (((FlashCount / 2) % 2) == 1)) {
			TacticalMap->Register_Dirty_Area(Get_Render_Rect(), false);
			((BuildingClass *)this)->Update_Anim_Appearance();
		}
	}

	TechnoTypeClass const * tclass = TClass;
	if (tclass->IsDamageSparks && HealthRatio < Rule->ConditionYellow && HeightAGL > -10) {
		DynamicVectorClass<ParticleSystemTypeClass const *> sparks;
		for (int i = 0; i < tclass->DamageParticleSystems.Count(); i++) {
			if (tclass->DamageParticleSystems[i]->BehavesLike == PSYS_BEHAVIOR_SPARK) {
				sparks.Add(tclass->DamageParticleSystems[i]);
			}
		}

		if (ParticleSystems[ATTACHED_PARTICLE_SPARK] == NULL && sparks.Count() > 0) {
			double probability = HealthRatio < Rule->ConditionRed ? Rule->ConditionRedSparkingProbability : Rule->ConditionYellowSparkingProbability;
			if (Random_Double(0.0, 1.0) < probability) {
				ParticleSystems[ATTACHED_PARTICLE_SPARK] = new ParticleSystemClass(sparks[Random_Pick(0, sparks.Count() - 1)], Center_Coord() + TClass->DamageSmokeOffset, NULL, this);
			}
		}
	}

	Update_Radar_Position();

	if (StunDuration > 0) {
		StunDuration--;
		if (StunDuration == 0) {
			if (RTTI == RTTI_BUILDING) {
				BuildingClass * building = (BuildingClass *)this;
				if (building != NULL && !building->Class->IsInvisibleInGame) {
					building->Power_On();
					if (building->Class->IsRadar) {
						building->House->RecalcRadar = true;
					}
				}
				for (int i = 0; i < Anims.Count(); i++) {
					AnimClass * anim = Anims[i];
					if (anim != NULL && anim->xObject == this && anim->Class == Rule->EMPulseSparkles) {
						anim->Loops = 0;
					}
				}
			} else if (Is_Foot()) {
				TechnoClass * foot = (TechnoClass *)this;
				if (((FootClass *)foot)->Locomotion != NULL) {
					((FootClass *)foot)->Locomotion->Power_On();
				}
				UnitClass * unit = dynamic_cast<UnitClass *>(foot);
				if (unit != NULL && unit->Mission != MISSION_UNLOAD) {
					if (Rule->HarvesterUnit.Is_In_List(unit->Class)) {
						unit->Assign_Destination(NULL);
						unit->Assign_Mission(MISSION_HARVEST);
					}
				}
				for (int i = 0; i < Anims.Count(); i++) {
					AnimClass * anim = Anims[i];
					if (anim != NULL && anim->xObject == this && anim->Class == Rule->EMPulseSparkles) {
						anim->Loops = 0;
					}
				}
				((FootClass *)foot)->Resume_Destination_After_Stun();
			}
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Cloaking_AI -- Perform the AI maintenance for a cloaking device.               *
 *                                                                                             *
 *    This routine handles the cloaking device logic for this object. It will handle the       *
 *    transition effects as the object cloaks or decloaks. It will also try to start an        *
 *    object to cloak if possible.                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/09/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Cloaking_AI(bool)
{
	/*
	**	If this object is uncloaked, but it can be cloaked and it thinks that it
	**	is a good time do so, then begin cloaking.
	*/
	if (Cloak == UNCLOAKED) {
		if ((Is_Allowed_To_Recloak() && !Is_Immobilized()) || Has_Ability(ABILITY_CLOAK)) {
			RadioClass * radio = Contact_With_Whom();
			if (radio == NULL || !(radio->RTTI == RTTI_BUILDING && ((BuildingClass *)radio)->Class->IsWeaponsFactory)) {
				CloakingDevice.Graphic_Logic();
				if (Is_Ready_To_Cloak()) {
					if (HealthRatio > Rule->ConditionRed) {
						Do_Cloak();
					} else {
						if (Percent_Chance(4)) {
							Do_Cloak();
						}
					}
				}
			}
		}
	} else {
		CloakingDevice.Graphic_Logic();
		if (CloakingDevice.Fetch_Stage() < 0) {
			CloakingDevice.Set_Stage(0);
		}
		switch (Cloak) {
			/*
			**	Handle the uncloaking process. Always mark to redraw
			**	the object and when cloaking is complete, stabilize into
			**	the normal uncloaked state.
			*/
			case UNCLOAKING:
			{
				Mark(MARK_CHANGE);
				switch (Visual_Character(true)) {
					case VISUAL_NORMAL:
						CloakingDevice.Set_Rate(0);
						CloakingDevice.Set_Stage(0);	// re-start the stage counter
						Cloak = UNCLOAKED;
						CloakDelay = Rule->CloakDelay * TICKS_PER_MINUTE;
						Mark(MARK_CHANGE);
						break;

					case VISUAL_INDISTINCT:
						if (Is_Ready_To_Cloak()) {
							Do_Cloak(true);
						}
				}
				break;
			}
			/*
			**	Handle the cloaking process. Always mark to redraw the object
			**	and when the cloaking process is complete, stabilize into the
			**	normal cloaked state.
			*/
			case CLOAKING:
				Mark(MARK_CHANGE);
				if (!CloakingDevice.Fetch_Rate()) {
					CloakingDevice.Set_Rate(1);
				}
				switch (Visual_Character(true)) {
					/*
					**	If badly damaged, then it can never fully cloak.
					*/
					case VISUAL_DARKEN:
						if (HealthRatio <= Rule->ConditionRed && Percent_Chance(10)) {
							Do_Uncloak(true);
						}
						break;
					case VISUAL_SHADOWY:
					case VISUAL_HIDDEN:
						Cloak = CLOAKED;
						CloakingDevice.Set_Rate(0);
						CloakingDevice.Set_Stage(0);
						Mark(MARK_CHANGE);
						/*
						**	Special check to ensure that if the unit is carrying a captured
						**	flag, it will never fully cloak.
						*/
						if (RTTI == RTTI_UNIT && ((UnitClass *)this)->Flagged != HOUSE_NONE) {
							Do_Shimmer();
						} else {
							int i;
							DynamicVectorClass<TechnoClass *> targeting_me;
							for (i = Technos.Count() - 1; i >= 0; i--) {
								TechnoClass * tech = Technos[i];
								if (tech->TarCom == this) {
									if (Map[Center_Coord()].Is_Sensed(tech->House->HeapID) || tech->House == House) {
										targeting_me.Add(tech);
									}
								}
							}
							Detach_All(false);
							for (i = targeting_me.Count() - 1; i >= 0; i--) {
								targeting_me[i]->Assign_Target(this);
							}
						}
						/*
						**	A computer controlled unit will try to scatter if possible so
						**	that it will be much harder to locate.
						*/
						if (RTTI == RTTI_UNIT && !House->Is_Human_Player()) {
							Scatter(COORD_NONE, true);
						}
						break;
				}
				break;
			/*
			**	A cloaked object will always be redrawn if it is owned by the
			**	player. This ensures that the shimmering effect will animate.
			*/
			case CLOAKED:
				if (Should_Uncloak()) {
					Do_Uncloak();
				}
				break;
		}
	}
}


/// <summary>
/// Should this object drop its cloak?
/// An object that has lost the right to stay hidden -- because it may no longer recloak, is
/// not a cloaking type at all, or has been immobilized -- must decloak, unless it carries
/// the cloak ability outright or is standing in cloaking cover.
/// </summary>
/// <returns>bool; Should the object uncloak now?</returns>
bool TechnoClass::Should_Uncloak(void) const
{
	bool cloaked = Map[Center_Coord().As_Cell()].Is_Cloaked(House->HeapID);
	// A cloakable mover with CloakStop must drop its cloak while it moves, which the IsCloakable test alone prevents.
	return(CloakRules::Techno_Should_Uncloak(Is_Allowed_To_Recloak(), Is_Immobilized(), Has_Ability(ABILITY_CLOAK), cloaked));
}


/***********************************************************************************************
 * TechnoClass::Is_Ready_To_Cloak -- Determines if this object is ready to begin cloaking.     *
 *                                                                                             *
 *    This routine will examine this object and determine if it can and is ready and able      *
 *    to begin cloaking. It will also check to make sure it appears to be a good time to cloak *
 *    as well.                                                                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is this unit ready and able to start cloaking?                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/09/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Is_Ready_To_Cloak(void) const
{
	/*
	**	If the object cannot recloak, then it certainly is not allowed to start.
	*/
	if (!Is_Allowed_To_Recloak() && !Has_Ability(ABILITY_CLOAK)) {
		if (!Map[Center_Coord().As_Cell()].Is_Cloaked(House->HeapID) && !IsCloakable) {
			return(false);
		}
	}

	/*
	**	If it is already cloaked or in the process of cloaking, then it can't start cloaking.
	*/
	if (Cloak == CLOAKED) {
		return(false);
	}

	// Under the Definitive rules an enemy sensor array covering the cell keeps a cloakable object from recloaking.
	if (Rulesets::Is_Definitive() && IsCloakable && !Has_Ability(ABILITY_CLOAK) && House != NULL && !IsInLimbo) {
		CellClass const & here = Map[Center_Coord().As_Cell()];
		if (!here.Is_Cloaked(House->HeapID)) {
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass const * other = Houses[index];
				if (other != House && !other->Is_Ally(House) && here.Is_Sensed(other->HeapID)) {
					return(false);
				}
			}
		}
	}

	// A Tacitus fragment carrier stays in sight (tacitus.h).
	if (Tacitus::Is_Carrier(this)) {
		return(false);
	}

	/*
	**	If the object is currently rearming, then don't begin to recloak.
	*/
	if (Arm != 0) {
		return(false);
	}

	/*
	**	If it seems like this object is about to fire on a target, then don't begin
	**	cloaking either.
	*/
	if (TarCom != NULL && In_Range(TarCom)) {
		return(false);
	}

	/*
	**	Recloaking can only begin if the cloaking device is not already operating.
	*/
	if (RTTI != RTTI_BUILDING && CloakingDevice.Fetch_Stage() != 0) {
		return(false);
	}

	/*
	**	If the arbitrary cloak delay value is still counting down, then don't
	**	allow recloaking just yet.
	*/
	if (CloakDelay != 0) {
		return(false);
	}

	/*
	**	All tests passed, so this object is allowed to begin cloaking.
	*/
	return(true);
}


/***********************************************************************************************
 * TechnoClass::Select -- Selects object and checks to see if can be selected.                 *
 *                                                                                             *
 *    This function checks to see if this techno object can be selected. If it can, then it    *
 *    is selected.                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/11/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Select(void)
{
	if (!IsDiscoveredByPlayer && !House->Is_Player_Control() && MainWindow) {
		return(false);
	}

	if (BASECLASS::Select()) {

		if (House != NULL && House->Is_Player_Control()) {
			TargetClass const self(this);
			// A selection happens on one machine, so in a network match it springs nothing.
			if (!Debug_Map && Tag != NULL && (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH)) {
				Tag->Spring(TEVENT_SELECTED, this);
			}
			if (AllowVoice && self.As_Techno() == this && IsActive && !IsInLimbo && IsSelected && House != NULL && House->Is_Player_Control()) {
				Response_Select();
			}
		}
		return(true);
	}
	return(false);
}


static bool Is_Spawn_Type_Ion_Sensitive(AircraftTypeClass const * spawns, WeaponTypeClass const * spawner_weapon)
{
	bool const spawner_w_ion = (spawner_weapon != NULL && spawner_weapon->IsIonSensitive);
	bool const spawn_w_ion = (spawns != NULL && spawns->Weapons[0].Weapon != NULL && spawns->Weapons[0].Weapon->IsIonSensitive);
	bool const loco_ion = (spawns != NULL) && (
		(spawns->Locomotor == CLSID_FlyerLocomotion && !spawns->IsHunterSeeker && !(spawns->IsDropship && RuleGate::Ion_Storm_Rules())) ||
		spawns->Locomotor == CLSID_HoverLocomotion ||
		spawns->Locomotor == CLSID_JumpjetLocomotion);
	return(SpawnManager::Is_Spawn_Ion_Sensitive(spawner_w_ion, spawn_w_ion, loco_ion));
}


/***********************************************************************************************
 * TechnoClass::Can_Fire -- Determines if this techno object can fire.                         *
 *                                                                                             *
 *    This performs a simple check to make sure that this techno object can fire. At this      *
 *    level, the only thing checked for is the rearming delay.                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the fire legality control code.                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/23/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
FireErrorType TechnoClass::Can_Fire(AbstractClass * target, int which) const
{
	/*
	**	Don't allow firing if the target is illegal.
	*/
	if (target == NULL) {
		return(FIRE_ILLEGAL);
	}

	if (IsSinking) {
		return(FIRE_ILLEGAL);
	}

	TechnoClass const * techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)target);
	if (techno != NULL && techno->IsSinking) {
		return(FIRE_ILLEGAL);
	}

	/*
	**	No firing on another player during a game mode's truce (gamemode.h), not even when forced.
	*/
	if (techno != NULL && GameModes::Truce_Between(House, techno->House)) {
		return(FIRE_ILLEGAL);
	}

	CellClass * cellptr = &Map[target->Center_Coord()];
	WeaponTypeClass const * weapon;
	WeaponTypeClass const * other_weapon;
	bool check_rearm;

	/*
	**	If the object is completely cloaked, then you can't fire on it.
	*/
	if (techno != NULL && techno->Visual_Character(true, House) == VISUAL_HIDDEN
		&& !cellptr->Is_Sensed(House->HeapID) && techno->House != House
		&& (Combat_Damage() > 0 || !techno->House->Is_Ally(House)))	{

		goto CANT_FIRE;
	}

	if (Wildlife::Is_Hidden(techno)) {
		goto CANT_FIRE;
	}

	/*
	**	A falling object is too busy falling to fire.
	*/
	if (IsFalling) {
		goto CANT_FIRE;
	}

	if (Is_Immobilized()) {
		if (RTTI != RTTI_UNIT) {
			goto CANT_FIRE;
		}
		if (!((UnitClass*)this)->Class->IsLargeVisceroid && !((UnitClass*)this)->Class->IsSmallVisceroid) {
			goto CANT_FIRE;
		}
	}

	/*
	**	If there is no weapon, then firing is not allowed.
	*/
	weapon = Get_Class_Weapon_Data(which)->Weapon;
	if (weapon == NULL) {
		goto CANT_FIRE;
	}

	if (techno != NULL && weapon->WarheadPtr != NULL && !weapon->WarheadPtr->Can_Force_Fire_Armor(techno->TClass->Armor)) {
		return(FIRE_ILLEGAL);
	}

	if (weapon->IsIonSensitive && IonStormClass::Is_Ion_Storm_Active()) {
		goto CANT_FIRE;
	}

	if (weapon->Bullet != NULL && !Torpedo::Can_Fire_At_Land(weapon->Bullet->IsTorpedo, cellptr->Land_Type() == LAND_WATER)) {
		goto CANT_FIRE;
	}

	if (weapon->IsSpawner) {
		bool const has_spawner_cfg = (TClass != NULL && TClass->Spawns != NULL && TClass->SpawnsNumber > 0);
		if (!SpawnManager::Can_Spawner_Weapon_Fire(
				true,
				true,
				has_spawner_cfg,
				IonStormClass::Is_Ion_Storm_Active(),
				has_spawner_cfg && Is_Spawn_Type_Ion_Sensitive(TClass->Spawns, weapon),
				true)) {
			goto CANT_FIRE;
		}
	}

	other_weapon = Get_Class_Weapon_Data(which == 0 ? 1 : 0)->Weapon;
	// A contact weapon works beside the main weapon's stream.
	if (other_weapon != NULL && !(which == TertiaryWeapon::Slot && Has_Contact_Tertiary())) {
		if ((other_weapon->UseFireParticles && ParticleSystems[ATTACHED_PARTICLE_FIRE])
			|| (other_weapon->IsRailgun && ParticleSystems[ATTACHED_PARTICLE_RAILGUN])
			|| (other_weapon->UseSparkParticles && ParticleSystems[ATTACHED_PARTICLE_SPARK])
			|| (other_weapon->IsSonic && Wave)) {

			goto CANT_FIRE;
		}
	}

	/*
	**	Can only fire anti-aircraft weapons against aircraft unless the aircraft is
	**	sitting on the ground.
	**	If the object is on the ground, then don't allow firing if it can't fire upon ground objects.
	*/
	if (!(weapon->IsSpawner && weapon->Bullet == NULL) && !WallTarget::Can_Fire_At_Layer(
		weapon != NULL,
		weapon->Bullet != NULL,
		weapon->Bullet != NULL && weapon->Bullet->IsAntiAircraft,
		weapon->Bullet != NULL && weapon->Bullet->IsAntiGround,
		target->In_Air(),
		WallTarget::Target_On_Ground(target->On_Ground(), target->What_Am_I() == RTTI_CELL))) {
		goto CANT_FIRE;
	}

	check_rearm = true;
	if (which != 1 && which != TertiaryWeapon::Slot && RTTI == RTTI_UNIT) {
		UnitClass const * unit = dynamic_cast<UnitClass const *>(this);
		if (unit != NULL) {
			int burst = unit->BurstIndex % weapon->Burst;
			if (burst < 2) {
				if (unit->Class->FiringSyncFrame[burst] != -1 && unit->FiringSyncDelay != -1) {
					if (unit->FiringSyncDelay != unit->Class->FiringSyncFrame[burst]) {
						return(FIRE_REARM);
					}

					check_rearm = false;
				}
			}
		}

	}

	/*
	**	Don't allow firing if still rearming.
	*/
	if (check_rearm && (which == TertiaryWeapon::Slot ? TertiaryArm != 0 : Arm != 0)) return(FIRE_REARM);

	if (weapon->UseFireParticles && ParticleSystems[ATTACHED_PARTICLE_FIRE]) return(FIRE_REARM);
	if (weapon->IsRailgun && ParticleSystems[ATTACHED_PARTICLE_RAILGUN]) return(FIRE_REARM);
	if (weapon->UseSparkParticles && ParticleSystems[ATTACHED_PARTICLE_SPARK]) return(FIRE_REARM);
	if (weapon->IsSonic && Wave) return(FIRE_REARM);

	/*
	**	The target must be within range in order to allow firing.
	*/
	if (!In_Range(target, which)) {
		return(FIRE_RANGE);
	}

	/*
	**	If there is no ammo left, then it can't fire.
	*/
	if (!Ammo) {
		return(FIRE_AMMO);
	}

	/*
	**	If cloaked, then firing is disabled.
	*/
	if (Cloak != UNCLOAKED && TClass->IsDecloakToFire) {
		if (RTTI != RTTI_AIRCRAFT || Cloak == CLOAKED) {
			return(FIRE_CLOAKED);
		}
	}

	if (TClass->IsHunterSeeker) {
		return(FIRE_RANGE);
	}
	return(FIRE_OK);

CANT_FIRE:
	return(FIRE_CANT);
}


/***********************************************************************************************
 * TechnoClass::Stun -- Prepares the object for removal from the game.                         *
 *                                                                                             *
 *    This routine handles cleaning up this techno object from the game system so that when    *
 *    it is subsequently removed, it doesn't leave any loose ends.                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/23/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Stun(void)
{
	Release_Spawner_Aircraft(false);
	Assign_Target(NULL);
	Assign_Destination(NULL);
	Transmit_Message(RADIO_OVER_OUT);
	Detach_All();
	Unselect();
}


/***********************************************************************************************
 * TechnoClass::Assign_Target -- Assigns the targeting computer with specified target.         *
 *                                                                                             *
 *    Use this routine to set the targeting computer for this object. It checks to make sure   *
 *    that targeting of itself is prohibited.                                                  *
 *                                                                                             *
 * INPUT:   target   -- The target for this object to attack.                                  *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/23/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Assign_Target(AbstractClass * target)
{
	// Infantry record their own assignment before calling here, and buildings are not recorded.
	RTTIType const rtti = Fetch_RTTI();
	if (rtti != RTTI_INFANTRY && rtti != RTTI_BUILDING) {
		Sync_Record_Target(*this, target, _ReturnAddress());
	}

	AbstractClass * old_target = TarCom;

	if (!Wildlife::May_Target(*this, target)) {
		target = NULL;
	}

	if (target == TarCom) return;

	if (target == NULL) {
		target = NULL;
	} else {

		/*
		**	Prevent targeting of self.
		*/
		if (target == this) {
			target = &Map[(Coord const &)PositionCoord];
		} else {

			/*
			**	Make sure that the target is not already dead.
			*/
			ObjectClass * object = As_Object(target);
			if (object != NULL && (object->IsActive == false || object->Strength == 0)) {
				target = NULL;
			} else if (object != NULL && object->Is_Foot() && static_cast<FootClass *>(object)->IsSinking) {
				target = NULL;
			}
			if (target != NULL && May_Never_Hit_Target(target)) {
				target = NULL;
			}
		}
	}

	/*
	**	Set the unit's targeting computer.
	*/
	TarCom = target;

	if (Has_Spawner()) {
		if (target == NULL) {
			Stop_Spawner();
		} else {
			SpawnTarget = target;
			for (SpawnNode & node : SpawnNodes) {
				if (node.Status == SpawnManager::NodeStatus::Attacking && node.Aircraft != NULL && node.Aircraft->IsActive && !node.Aircraft->IsInLimbo) {
					node.Aircraft->Assign_Target(target);
				}
			}
		}
	}

	if (target != NULL) {
		IsBurstResetPending = false;
		BurstResetTimer = 0;
	} else if (old_target != NULL) {
		IsBurstResetPending = false;
		BurstResetTimer = 0;

		if (BurstIndex != 0) {
			int which = What_Weapon_Should_I_Use(old_target);
			WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
			if (weapon != NULL && weapon->Burst > 1) {
				int old_burst_index = BurstIndex;
				BurstIndex = weapon->Burst;
				BurstResetTimer = Rearm_Delay(which);
				BurstIndex = old_burst_index;
				IsBurstResetPending = true;
			}
		}

		if (!IsBurstResetPending) {
		BurstIndex = 0;
	}
	} else if (!IsBurstResetPending) {
		BurstIndex = 0;
		BurstResetTimer = 0;
	}

	if (ParticleSystems[ATTACHED_PARTICLE_FIRE]) {
		if (!In_Range(target)) {
			ParticleSystems[ATTACHED_PARTICLE_FIRE]->Delete_Me();
			ParticleSystems[ATTACHED_PARTICLE_FIRE] = NULL;
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Rearm_Delay -- Calculates the delay before firing can occur.                   *
 *                                                                                             *
 *    This function calculates the delay between shots. It determines this from the standard   *
 *    rate of fire (ROF) of the base class and modifies it according to game speed and         *
 *    whether this is the first or second shot. All single shot attackers consider their       *
 *    shots to be "second" since the second shot is the one handled normally. The first shot   *
 *    usually gets assigned a much shorter delay time before the next shot can fire.           *
 *                                                                                             *
 * INPUT:   second   -- bool; Is this the second of a two shot salvo?                          *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before the next shot may fire.     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Rearm_Delay(int which) const
{
	if (RTTI == RTTI_BUILDING && Ammo > 1) {
		return(1);
	}

	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
	if (weapon == NULL) {
		return(1);
	}

	if (weapon->IsSonic
		|| (weapon->UseSparkParticles && ParticleSystems[ATTACHED_PARTICLE_SPARK])
		|| (weapon->UseFireParticles && ParticleSystems[ATTACHED_PARTICLE_FIRE])
		|| (weapon->IsRailgun && ParticleSystems[ATTACHED_PARTICLE_RAILGUN])) {

		return(weapon->ROF);
	}

	if (BurstIndex < weapon->Burst) {
		int delay = -1;
		if (BurstIndex > 0 && BurstIndex <= 4) {
			delay = weapon->BurstDelay[BurstIndex - 1];
		}
		if (delay == -1) delay = Random_Pick(3, 5);
		return(delay);

	} else {
		int const jitter = Random_Pick(0, 2);
		int delay = weapon->ROF * House->ROFBias + jitter;

		// A split warhead's gun fires every few frames, where whole frames would round the house
		// bias away: the bias scales the whole delay and its fraction is one more frame by chance.
		if (weapon->WarheadPtr != NULL && weapon->WarheadPtr->DamageSplit > 1) {
			double const exact = (weapon->ROF + jitter) * House->ROFBias;
			delay = (int)exact;
			int const permille = (int)((exact - delay) * 1000.0);
			if (permille > 0 && Random_Pick(0, 999) < permille) {
				delay++;
			}
		}

		if (Has_Ability(ABILITY_ROF)) {
			delay = VeteranLogic::Rof_Delay(delay, Rule->VeteranROF);
		}
		return(delay);
	}

	return(3);
}


/***********************************************************************************************
 * TechnoClass::Laser_Zap -- Fires laser zap at the target specified.                          *
 *                                                                                             *
 *    This routine is used to fire a laser zap at the target specified.                        *
 *                                                                                             *
 * INPUT:   target   -- The target to fire the zap at.                                         *
 *                                                                                             *
 *          which    -- Which weapon is this zap associated with (0=primary, 1=secondary).     *
 *                                                                                             *
 *          window      -- The clipping window to use when rendering.                          *
 *                                                                                             *
 *          source_coord   -- The coordinate that the zap is to originate from. This is an     *
 *                            override value and if not specifide, the normal fire coordinate  *
 *                            is used.                                                         *
 *                                                                                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/30/1996 BWG : Created.                                                                 *
 *   09/30/1996 JLB : Uses standard facing conversion and distance routines.                   *
 *=============================================================================================*/
void TechnoClass::Laser_Zap(AbstractClass * target, int which, WeaponTypeClass const * weapon, Coord const & source_coord)
{
	Coord source;
	Coord dest;
	int zadjust = 0;
	int duration = weapon->LaserDuration;

	if (source_coord != COORD_NONE) {
		source = source_coord;
	} else {
		source = Fire_Coord(which);
		if (source.Y != Render_Coord().Y) {
			Point2D p1 = TacticalMap->Coord_To_Pixel_Absolute(source);
			Point2D p2 = TacticalMap->Coord_To_Pixel_Absolute(Render_Coord());
			zadjust = p1.Y - p2.Y;
		}
	}

	ObjectClass *optr = target->As_ObjectClass();
	if (optr != NULL) {
		dest = optr->Target_Coord();
	} else {
		dest = target->Center_Coord();
	}

	if (RTTI == RTTI_BUILDING) {
		((BuildingClass *)this)->IsCharging = false;
	}

	LaserDrawClass * const laser_draw = new LaserDrawClass(source, dest, zadjust, true, weapon->LaserInnerColor, weapon->LaserOuterColor, weapon->LaserOuterSpread, duration, false, false, 1.0, 0.0);
	laser_draw->FxStyle = weapon->IsBigLaser ? LaserDrawClass::FX_BIG_LASER : LaserDrawClass::FX_LASER;	// Render-only (shaderfx.h).
	if (RTTI == RTTI_BUILDING && source_coord == COORD_NONE) {
		laser_draw->FxSource = ID;	// Render-only (turretsink.h).
	}
	new WaveClass(source, dest, this, weapon->IsBigLaser ? WAVE_BIG_LASER : WAVE_LASER, target);
}


/// <summary>
/// Fetches the barrel elevation needed to hit a target.
/// This routine is used when aiming a weapon that lobs its shot, solving the ballistic arc
/// to where the target is predicted to be by the time the shot arrives. When no arc will
/// reach, a fixed fallback pitch is used rather than aiming flat.
/// </summary>
/// <param name="target">The target to aim at. If NULL, the resting fire angle is used.</param>
/// <returns>Returns with the pitch to set the barrel to.</returns>
DirType TechnoClass::Barrel_Pitch(AbstractClass * target) const
{
	DirType pitch(Dir256(TClass->FireAngle));
	if (target != NULL) {
		Coord predicted = Predict_Target_Coord();
		Coord coord = predicted - Turret_Coord();
		WeaponTypeClass const * weapon = PrimaryWeapon;
		double gravity = Rule->Gravity;
		BulletTypeClass const * bullet = weapon->Bullet;
		if (bullet != NULL && bullet->IsFloater) {
			gravity = Get_Floater_Gravity();
		}
		if (!Calculate_Projectile_Pitch(Should_Use_High_Arc(0), weapon->MaxSpeed, std::sqrt(pow(coord.X, 2) + pow(coord.Y, 2)), coord.Z, gravity, pitch)) {
			pitch = DIR_NW;
		}
	}
	return(pitch);
}


/***********************************************************************************************
 * TechnoClass::Fire_At -- Fires projectile at target specified.                               *
 *                                                                                             *
 *    This is the main projectile firing code. Buildings, units, and infantry route fire       *
 *    requests through this function.                                                          *
 *                                                                                             *
 * INPUT:   target   -- The target that the projectile is to be fired at.                      *
 *                                                                                             *
 *          which    -- Which weapon to fire.                                                  *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the projectile object that was fired. If no projectile   *
 *          could be created or there was some other illegality detected, the return value     *
 *          will be NULL.                                                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/26/1994 JLB : Created.                                                                 *
 *   07/03/1995 JLB : Moving platforms fire inaccurate projectiles.                            *
 *   02/22/1996 JLB : Handles camera "weapon" case.                                            *
 *=============================================================================================*/
BulletClass * TechnoClass::Fire_At(AbstractClass * target, int which)
{
	BulletClass * bullet;            // Projectile.
	DirType dir;                     // The facing to impart upon the projectile.
	Coord target_coord;              // Coordinate of the target.
	Coord fire_coord;                // Coordinate of firing position.
	ObjectClass * object;
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;

	if (weapon != NULL && weapon->IsSpawner) {
		if (Debug_Map || target == NULL) {
			return(NULL);
		}
		Init_Spawner();
		SpawnTarget = target;
		Arm = Rearm_Delay(which);
		if (ObjectClass * obj = target->As_ObjectClass()) {
			HouseClass * tgt_owner = obj->Owner_HouseClass();
			if (SpawnReveal::Should_Reveal_Local_View(
					true,
					weapon->IsRevealOnFire,
					tgt_owner != NULL,
					tgt_owner != NULL && tgt_owner->Is_Player_Control(),
					IsOwnedByPlayer,
					IsDiscoveredByPlayer,
					Map.Is_Shrouded(Center_Coord()),
					Map.Is_Fogged(Center_Coord()),
					RTTI == RTTI_AIRCRAFT)) {
				Map.Sight_From(Center_Coord(), SpawnReveal::REVEAL_RADIUS, tgt_owner);
			}
			if (SpawnReveal::Should_Note_Explored_Shot(
					true,
					weapon->IsRevealOnFire,
					tgt_owner != NULL,
					tgt_owner != NULL && tgt_owner->Is_Human_Player())) {
				Explored::Note_Shot(Center_Coord(), tgt_owner);
			}
		}
		Spawner_AI();
		return(NULL);
	}

	/*
	**	If this object doesn't have a weapon, then it is obvious that firing
	**	cannot ever succeed. Return with failure flag.
	*/
	if (weapon == NULL || weapon->Bullet == NULL) return(NULL);

	BulletTypeClass const & btype = *weapon->Bullet;

	/*
	**	Perform a quick legality check to see if firing can occur.
	*/
	if (Debug_Map || target == NULL) {
		return(NULL);
	}

	// A ProximityMine limpet mine never shoots; Proximity_Mines_AI sets it off.
	if (RTTI == RTTI_BUILDING && ((BuildingClass *)this)->Class->IsLimpetMine && ((BuildingClass *)this)->Class->IsProximityMine) {
		return(NULL);
	}

	if (weapon->WarheadPtr != NULL && weapon->WarheadPtr->LimpetFactor > 0 && target->Is_Techno() == true) {
		TechnoClass * techno = (TechnoClass *)target;
		if ((techno->LimpetType & 1 << House->HeapID) == 0) {
			techno->LimpetType |= 1 << House->HeapID;
			techno->LimpetSpeedFactor = (double)(100 - weapon->WarheadPtr->LimpetFactor) / 100.0;
			PrimaryFacing.Set_ROT((int)((double)TClass->ROT * techno->LimpetSpeedFactor));
			SecondaryFacing.Set_ROT((int)((double)TClass->ROT * techno->LimpetSpeedFactor));
			if (weapon->Sound.Count() > 0) {
				Sound_Effect((VocType)weapon->Sound.Pick(SoundRandomSeed));
			}
			if (techno->Tag != NULL) {
				techno->Tag->Spring(TEVENT_LIMPED, techno);
			}
			DebugString("Limped %s\n", (char const *)techno->TClass->IniName);
			Delete_Me();
		}
		return(NULL);
	}

	if ((weapon->UseFireParticles && ParticleSystems[ATTACHED_PARTICLE_FIRE])
		|| (weapon->IsRailgun && ParticleSystems[ATTACHED_PARTICLE_RAILGUN])
		|| (weapon->UseSparkParticles && ParticleSystems[ATTACHED_PARTICLE_SPARK])
		|| (weapon->IsSonic && Wave)) {

		return(NULL);
	}

	/*
	**	Fetch the target coordinate for the target specified.
	*/
	object = target->As_ObjectClass();
	if (object != NULL) {
		target_coord = object->Target_Coord();
	} else {
		target_coord = target->As_Coord();
	}

	if (PrimaryWeapon != NULL) {
		BarrelPitch.Set_Desired(Barrel_Pitch(target));
	}

	/*
	**	Get the location where the projectile should appear.
	*/
	fire_coord = Turret_Coord(which);

	/*
	**	Create the projectile. Then process any special operations that
	**	need to be performed according to the style of projectile
	**	created.
	*/
	int firepower = weapon->Attack;
	/*
	**	A sonic wave does its damage along the wave, so its projectile carries none. A fire-particle
	**	weapon keeps its own Damage on the hit: the flame tank's FireballLauncher has Damage=0 (its
	**	particles burn instead), while the Chem Spray stream is purely visual and its hit does the work.
	*/
	if (weapon->IsSonic) {
		firepower = 0;
	}
	if (firepower > 0) {
		firepower = (int)(House->FirepowerBias * FirepowerBias * weapon->Attack);
		if (Has_Ability(ABILITY_FIREPOWER)) {
			firepower = VeteranLogic::Firepower(firepower, Rule->VeteranCombat);
		}

		/*
		**	Air-to-air fire (gunships such as the Orca Fighter and Harpy engaging other aircraft)
		**	is scaled by [CombatDamage] AirToAirDamage so that they stay weaker AA than SAMs.
		*/
		if (RTTI == RTTI_AIRCRAFT && target->In_Air() && Rule->AirToAirDamage != 100) {
			firepower = std::max(1, (firepower * Rule->AirToAirDamage) / 100);
		}
	}

	int max_speed = weapon->MaxSpeed;
	bullet = Create_Bullet(weapon->Bullet, target, this, firepower, weapon->WarheadPtr, max_speed, weapon->ProjectileRange, weapon->IsBright);

	if (bullet != NULL) {
		bullet->Limbo();

		/*
		**	If this is firing from a moving platform, then the projectile is inaccurate.
		*/
		if (Is_Foot()) {
			FootClass const * foot = static_cast<FootClass const *>(this);
			bool const stationary_pivot = foot->NavCom == NULL
				&& foot->Locomotion->Destination() == COORD_NONE
				&& foot->Locomotion->Head_To_Coord().As_Cell() == foot->PositionCoord.As_Cell();
			if (foot->Locomotion->Is_Moving() && !stationary_pivot) {
				bullet->IsInaccurate = true;
			}
		}

		Coord turret_coord = Turret_Coord(which);
		Coord displacement = Predict_Target_Coord() - turret_coord;

		if (bullet->Class->IsInaccurate && bullet->Class->IsArcing) {
			int spread = WallSight::Sensor_Aim(this, Scen->RandomNumber(Rule->BallisticScatter / 2, Rule->BallisticScatter));
			DirType dir(Random_Double(0.0, M_PI * 2));
			displacement = Move_Coord(displacement, dir, spread);
		}

		/*
		**	Night accuracy penalty (see BulletClass::Night_Aim_Offset). Visible projectiles are
		**	aimed off by the offset; an instant-hit shot hands it to Unlimbo as a miss.
		*/
		{
			Cell const tgt_cell = (target != NULL) ? target->Center_Coord().As_Cell() : Cell(-1, -1);
			Coord night_offset = BulletClass::Night_Aim_Offset(weapon, *bullet->Class, Map.Is_Valid(tgt_cell) ? &tgt_cell : nullptr);

			/*
			**	Fire on the move (RA2 style): a ground vehicle shooting while it drives suffers an
			**	extra, deterministic aim error (see BulletClass::Moving_Aim_Offset). It shares the
			**	night offset's delivery path, so the two penalties add up. It belongs to
			**	VehicleFireOnMove; without that key a moving vehicle's shot is aimed as in the original.
			*/
			if (Rule->VehicleFireOnMove && RTTI == RTTI_UNIT && bullet->IsInaccurate) {
				Coord const moving_offset = BulletClass::Moving_Aim_Offset(weapon, *bullet->Class);
				night_offset.X += moving_offset.X;
				night_offset.Y += moving_offset.Y;
			}

			// Blizzard scatter for airborne aircraft firing non-homing weapons.
			if (RTTI == RTTI_AIRCRAFT && HeightAGL > 0 && bullet->Class->ROT <= 0 && !bullet->Class->IsDropping
				&& Rule != NULL && Rule->BlizzardAirPenaltyPercent > 0
				&& Rulesets::Is_Definitive() && IonStormClass::Weather_Is_Active()) {
				int const bliz = IonStormClass::Sim_Blizzard_Level();
				if (bliz > 256) {
					int const reach = std::clamp((Rule->BlizzardAirPenaltyPercent * bliz * 16) / (60 * 1024) * 6, 8, 128);
					int const dist = Scen->RandomNumber(reach / 4, reach);
					static int const _bdx[16] = { 1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392, 0, 392, 724, 946 };
					static int const _bdy[16] = { 0, 392, 724, 946, 1024, 946, 724, 392, 0, -392, -724, -946, -1024, -946, -724, -392 };
					int const h = Scen->RandomNumber(0, 15);
					night_offset.X += (_bdx[h] * dist) / 1024;
					night_offset.Y += (_bdy[h] * dist) / 1024;
				}
			}

			night_offset.X = WallSight::Sensor_Aim(this, night_offset.X);
			night_offset.Y = WallSight::Sensor_Aim(this, night_offset.Y);

			// Crosswind ballistic drift on unguided arcing visible projectiles.
			if (bullet->Class->IsArcing && bullet->Class->ROT <= 0 && !bullet->Class->IsInvisible
				&& Rule != NULL && Rule->WindBallisticDrift > 0
				&& Rulesets::Is_Definitive() && IonStormClass::Weather_Is_Active()) {
				int const dist_lep = displacement.Length();
				int const flight_frames = std::clamp(dist_lep / std::max(static_cast<int>(max_speed), 1), 1, 90);
				int wdx = 0, wdy = 0;
				WeatherSurface::Wind_Arc_Drift(IonStormClass::Sim_Wind_Direction(), IonStormClass::Sim_Wind_Speed(),
					flight_frames, Rule->WindBallisticDrift, wdx, wdy);
				displacement.X += wdx;
				displacement.Y += wdy;
			}

			if (night_offset.X != 0 || night_offset.Y != 0) {
				if (bullet->Class->IsInvisible) {
					BulletClass::NightImpactOffset = night_offset;
				} else {
					displacement.X += night_offset.X;
					displacement.Y += night_offset.Y;
				}
			}
		}

		/*
		**	If the projectile is a homing type (such as a missile), then it will
		**	launch in the direction the turret is facing, NOT necessarily the same
		**	direction as the target.
		*/
		if (btype.ROT != 0 || btype.IsDropping) {
			dir = Fire_Direction();
			if (btype.IsDropping) {
				fire_coord = Center_Coord();
			}
		} else {
			dir = std::atan2((double)-displacement.Y, (double)displacement.X);
		}

		if (max_speed > displacement.Length() / 2) {
			max_speed = displacement.Length() / 2;
		}

		if (weapon->Bullet->ROT > 0) {
			bullet->MaxSpeed = weapon->MaxSpeed;
			max_speed = 1;
		}

		TVelocity3D<double> velocity;
		velocity.Set(0.0, 0.0, 0.0);
		velocity.Set_Yaw(dir);
		velocity.Set_Speed((double)max_speed);

		DirType pitch((DirType(DIR_E)-DirType(1)).As_Int());
		bool valid_arc = true;
		if (bullet->Class->IsArcing) {
			double gravity = Rule->Gravity;
			if (bullet->Class->IsFloater) {
				gravity = Get_Floater_Gravity();
			}

			bool const high_arc = Should_Use_High_Arc(which);
			int planar = Point2D(displacement).Length();
			valid_arc = Calculate_Projectile_Pitch(high_arc, max_speed, planar, displacement.Z, gravity, pitch);

			// If short-range speed clamping prevented solving an uphill ballistic arc, restore full weapon speed.
			if (!valid_arc && weapon->Bullet->ROT == 0 && max_speed < (int)weapon->MaxSpeed) {
				max_speed = (int)weapon->MaxSpeed;
				velocity.Set(0.0, 0.0, 0.0);
				velocity.Set_Yaw(dir);
				velocity.Set_Speed((double)max_speed);
				valid_arc = Calculate_Projectile_Pitch(high_arc, max_speed, planar, displacement.Z, gravity, pitch);
			}

			// In_Range verified the target itself is reachable, so scatter, wind drift, night aim error,
			// target lead, or barrel offset pushing planar past max ballistic reach clamps the launch
			// distance along the same scattered yaw instead of dropping the shot and stalling Arm.
			if (!valid_arc) {
				int const max_planar = ShotLine::Max_Ballistic_Planar(max_speed, displacement.Z, gravity);
				if (max_planar > 0 && planar > max_planar) {
					for (int step = 0; step < 4 && max_planar - step >= 1; ++step) {
						if (Calculate_Projectile_Pitch(high_arc, max_speed, max_planar - step, displacement.Z, gravity, pitch)) {
							valid_arc = true;
							break;
						}
					}
				}
			}
		} else if (bullet->Class->IsVoxel) {
			pitch = 0;
		} else {
			int abs_z = abs(displacement.Z);
			if (abs_z > 200) {
				double y = 20.0;
				BuildingClass * building = TarCom->As_BuildingClass();
				if (building != NULL) {
					displacement.Z = 200 * building->Class->ZHeight - turret_coord.Z;
					abs_z = abs((displacement.Z));
					if ((double)abs_z < y) {
						y = 0.0;
					}
				}

				double planar = Point2D(displacement).Length();
				if (planar < 0.05) {
					planar = 0.05;
				}
				double angle = std::atan2f((double)abs_z - y, planar);
				if (displacement.Z < 0) {
					angle = -angle;
				}
				pitch = angle;
			}
		}

		velocity.Set_Pitch(pitch);

		if (!valid_arc) {
			BulletClass::NightImpactOffset = Coord(0, 0, 0);	// No Unlimbo to consume it.
		}

		if (valid_arc) {
			if (!bullet->Unlimbo(turret_coord, velocity)) {
				bullet->Release();
				bullet = NULL;
			} else {

				if (bullet->Class->IsInvisible && object != NULL && object->IsOnBridge) {
					bullet->IsOnBridge = true;
				}

				if (Is_Turret_Equipped()) {
					IsInRecoilState = true;
				}

				if (Get_Class_Weapon_Data(which)->BarrelLength > 0 && !weapon->IsLaser) {
					if (weapon->Bullet == NULL || !weapon->Bullet->IsInvisible) {
						bullet->AI();
						if (bullet->IsActive) {
							bullet->AI();
						}
					}
				}

				// For the eye only: a machine or a soldier drawn as a 3D model shows its shots leaving the model's own muzzle (vehicle3d.h).
				Coord model_muzzle;
				bool from_model = Vehicle3D::Muzzle(*this, weapon->IsRailgun, which, BurstIndex, model_muzzle)
					|| (RTTI == RTTI_INFANTRY && Infantry3D::Muzzle(static_cast<InfantryClass const &>(*this), target, model_muzzle));
				// And one that is drawn beside its place or turned to its flight path, without a model, from where its muzzle is then.
				if (!from_model) {
					Coord place = Center_Coord();
					unsigned short heading = static_cast<unsigned short>(SecondaryFacing.Current().As_Int());
					unsigned short const sim_heading = heading;
					if (RenderInterp::Rolled_Aside(this, place, heading)) {
						Coord const off = Fire_Coord(which) - Center_Coord();
						double const delta = static_cast<double>(static_cast<short>(static_cast<unsigned short>(heading - sim_heading))) * (3.14159265358979323846 / 32768.0);
						double const c = std::cos(delta);
						double const s = std::sin(delta);
						int const rx = static_cast<int>(std::lround(double(off.X) * c - double(off.Y) * s));
						int const ry = static_cast<int>(std::lround(double(off.X) * s + double(off.Y) * c));
						model_muzzle = Coord(place.X + rx, place.Y + ry, place.Z + off.Z);
						from_model = true;
					}
				}
				BarrelTip::Point sprite_tip;
				bool const sprite_muzzle = !from_model && Sprite_Barrel_Muzzle(this, sprite_tip);
				Coord const shown = from_model ? model_muzzle : (sprite_muzzle ? Fire_Coord_Internal(which, true) : Fire_Coord(which));
				if (from_model && bullet->IsActive) {
					Vehicle3D::Note_Shot(*bullet, model_muzzle, target_coord);
				}

				if (weapon->UseFireParticles && ParticleSystems[ATTACHED_PARTICLE_FIRE] == NULL && weapon->AttachedParticleSystem != NULL) {
					ParticleSystems[ATTACHED_PARTICLE_FIRE] = new ParticleSystemClass(weapon->AttachedParticleSystem, Fire_Coord(which), target, this);
				}
				if (weapon->UseSparkParticles && ParticleSystems[ATTACHED_PARTICLE_SPARK] == NULL && weapon->AttachedParticleSystem != NULL) {
					ParticleSystems[ATTACHED_PARTICLE_SPARK] = new ParticleSystemClass(weapon->AttachedParticleSystem, Fire_Coord(which), target, this);
					if (from_model) {
						Vehicle3D::Note_Beam(Fire_Coord(which), target_coord, model_muzzle);		// The sparks fly from the tool it has as a model.
					}
				}
				Coord twin_rail;
				bool has_twin_rail = false;		// The Mk. II fires both rails at once.
				if (weapon->IsRailgun && ParticleSystems[ATTACHED_PARTICLE_RAILGUN] == NULL) {
					Coord start = Fire_Coord(which);
					Coord end = Railgun_Beam_Damage(start, target, (WeaponTypeClass *)weapon);
					if (weapon->AttachedParticleSystem != NULL) {
						ParticleSystems[ATTACHED_PARTICLE_RAILGUN] = new ParticleSystemClass(weapon->AttachedParticleSystem, start, NULL, this, end);
						bool const is_pair = RTTI == RTTI_UNIT && _stricmp(TClass->IniName, "HMEC") == 0;
						if (from_model || is_pair) {
							Vehicle3D::Note_Beam(start, end, from_model ? model_muzzle : start);
						}
						// One ballistic hit, one attached system. The other rail is only drawn.
						if (is_pair) {
							has_twin_rail = true;
							if (!from_model || !Vehicle3D::Muzzle(*this, true, which, BurstIndex ^ 1, twin_rail)) {
								int const lateral = Get_Class_Weapon_Data(which)->FireFLH.Y * ((BurstIndex & 1) ? -1 : 1);
								DirType const across(Dir256((int(Turret_Facing().As_Dir256()) + (lateral < 0 ? 192 : 64)) & 255));
								twin_rail = Move_Coord(start, across, lateral ? 2 * std::abs(lateral) : 128);
							}
							Vehicle3D::Note_Twin_Beam(twin_rail);
							if (ParticleSystems[ATTACHED_PARTICLE_RAILGUN] != NULL) {
								Note_Twin_Rail(*ParticleSystems[ATTACHED_PARTICLE_RAILGUN], twin_rail);
							}
						}
					}
				}

				int const pre_shot_burst_index = BurstIndex;
				if (which == TertiaryWeapon::Slot) {
					// A single shot on a timer of its own: the shared burst count stays with the other weapons.
					int const burst_index = BurstIndex;
					BurstIndex = weapon->Burst;
					TertiaryArm = Rearm_Delay(which);
					BurstIndex = burst_index;
				} else {
					BurstIndex++;
					Arm = Rearm_Delay(which);
					BurstIndex %= weapon->Burst;
				}

				/*
				**	Perform any animation effect for this weapon.
				*/
				AnimTypeClass const * a = NULL;
				if (weapon->Anim.Count() == 8) {
					a = weapon->Anim[(Fire_Direction().As_Dir8() + FACING_45) % FACING_COUNT];
				} else if (weapon->Anim.Count() > 0) {
					a = weapon->Anim[0];
				}

				/*
				**	Play any sound effect tied to this weapon type.
				*/
				if (weapon->Sound.Count() > 0 && BurstSound::Should_Play_Report(
					weapon->IsSingleBurstReport, weapon->Burst, pre_shot_burst_index, which == TertiaryWeapon::Slot)) {
					Sound_Effect((VocType)weapon->Sound.Pick(SoundRandomSeed), fire_coord, Ambience::Is_Lifeform(this) ? WORLD_LIFEFORM : WORLD_WEAPON, weapon->Name());
				}
				// Presentation only: a contact weapon bites several times a second and has its own look (rollerfx.h), so it is no
				// shot to the unit chatter, the muzzle glow or the muzzle smoke.
				bool const contact_bite = which == TertiaryWeapon::Slot && Has_Contact_Tertiary();
				if (!contact_bite) {
					UnitChatter::Note_Fire(this, target);	// Presentation only: records the shot, changes nothing the game reads.
				}
				if (weapon->IsRailgun) {
					Vehicle3D::Note_Railgun(*this, pre_shot_burst_index);	// Likewise: the barrel of its 3D model steps back.
				}

				/*
				**	If there is a special firing animation, then create and attach it
				**	now.
				*/
				AnimClass * fire_anim = NULL;
				if (a != NULL) {
					Coord anim_coord = Fire_Coord(which);
					AnimClass * anim = new AnimClass(a, anim_coord);
					if (RTTI == RTTI_BUILDING) {
						int zadjust = (anim_coord.Y - Render_Coord().Y) / -4;
						anim->ZAdjust = std::min(zadjust, 0);
					}
					if (anim != NULL && RTTI != RTTI_BUILDING) {
						anim->Attach_To(this);
					}
					fire_anim = anim;
					if (anim != NULL && (from_model || sprite_muzzle)) {
						Vehicle3D::Note_Flash(*anim, shown);
					}
				}

				bool const free_fall_bomb = weapon->Bullet != NULL && (weapon->Bullet->IsDropping
					|| SpriteReplace::Is_Free_Fall_Bomb_Bullet(weapon->Bullet->IniName));
				// Render-only muzzle glow, sized so infantry flashes stay small
				if (!free_fall_bomb && !contact_bite) {
					int flash_reach = CELL_LEPTON + CELL_LEPTON / 4;
					int flash_frames = 2;
					if (RTTI == RTTI_INFANTRY) {
						flash_reach = (CELL_LEPTON * 3) / 4;
					} else if (RTTI == RTTI_BUILDING || Is_Heavy_Vehicle(this)) {
						flash_reach = (CELL_LEPTON * 7) / 4;
						flash_frames = (weapon->Attack >= 60 && !weapon->IsLaser) ? 3 : 2;	// A heavy gun lights the ground a frame longer.
					}
					int flash_r = 1400;
					int flash_g = 1100;
					int flash_b = 600;
					WarheadTypeClass const * const wh = weapon->WarheadPtr;
					bool const is_chem = (weapon->AttachedParticleSystem != NULL && _stricmp(weapon->AttachedParticleSystem->IniName, "ChemSpraySys") == 0);
					bool const cyan_wh = (wh != NULL) && (wh->IsEMEffect || wh == Rule->IonCannonWarhead || wh == Rule->IonStormWarhead
						|| _stricmp(wh->IniName, "IonWH") == 0
						|| _stricmp(wh->IniName, "RailShot") == 0
						|| _stricmp(wh->IniName, "RailShot2") == 0
						|| _stricmp(wh->IniName, "SonicWarhead") == 0);
					bool const green_wh = (wh != NULL) && (wh->IsVeinhole
						|| _stricmp(wh->IniName, "Gas") == 0
						|| _stricmp(wh->IniName, "PlasmaWH") == 0
						|| _stricmp(wh->IniName, "Slimer") == 0
						|| _stricmp(wh->IniName, "TankOGas") == 0);
					if (weapon->IsSonic || weapon->IsRailgun || weapon->IsElectric || cyan_wh) {
						flash_r = 500;
						flash_g = 1100;
						flash_b = 1500;
					} else if (is_chem || green_wh
						|| _stricmp(weapon->IniName, "BansheePlasma") == 0
						|| _stricmp(weapon->IniName, "Proton") == 0) {
						flash_r = 450;
						flash_g = 1400;
						flash_b = 450;
					} else if (weapon->IsLaser) {
						if (weapon->LaserInnerColor.Get_Blue() > weapon->LaserInnerColor.Get_Red() + 40) {
							flash_r = 400;
							flash_g = 750;
							flash_b = 1500;
						} else {
							flash_r = 1500;
							flash_g = 350;
							flash_b = 280;
						}
					}
					LightSourceClass::Register_Muzzle_Flash(shown, flash_reach, flash_r, flash_g, flash_b, flash_frames);
				}
				// Render-only. GPU world view: the shader muzzle flash, tracers and barrel smoke
				// (shaderfx.h) replace the muzzle puffs for the weapon classes they cover.
				bool gpu_flash = false;
				// A laser turret's gun with a picture of its own glows at its lens instead (turretsink.h).
				bool const lens_glow = weapon->IsLaser && RTTI == RTTI_BUILDING && TurretSink::Has_Lens(ID);
				if (!free_fall_bomb && !contact_bite && !ShaderFX::Weapon_Fired(*this, *weapon, shown, target_coord + RenderInterp::Aside_Of(object), &gpu_flash) && !lens_glow) {
					Spawn_Muzzle_Particulates(shown, PrimaryFacing.Current().As_Dir256(), Is_Heavy_Vehicle(this));
					if (has_twin_rail) {
						Spawn_Muzzle_Particulates(twin_rail, PrimaryFacing.Current().As_Dir256(), Is_Heavy_Vehicle(this));
					}
				}
				// All firing flashes (GUNFIRE and 8-way MGUN) give way to the shader's directional flash on GPU frames.
				// Render only: the simulation animation object still exists and runs normally.
				if (gpu_flash && fire_anim != NULL) {
					fire_anim->Mark_Gpu_Muzzle();
				}

				if (weapon->IsSonic) {
					Wave = new WaveClass(Fire_Coord(which), target_coord, this, WAVE_SONIC, target);
				}

				if (TClass->IsTargetLaser) {
					TargetingLaserTimer = UIControls.TargetLaserTime;
				}

				/*
				 * Electric bolt or laser zap animation.
				 */
				if (weapon->IsElectricBolt) {
					Coord const source = Fire_Coord(which);
					int zadjust = 0;
					if (source.Y != Render_Coord().Y) {
						Point2D const p1 = TacticalMap->Coord_To_Pixel_Absolute(source);
						Point2D const p2 = TacticalMap->Coord_To_Pixel_Absolute(Render_Coord());
						zadjust = p1.Y - p2.Y;
					}
					ObjectClass * const optr = target->As_ObjectClass();
					Coord const dest = (optr != NULL) ? optr->Target_Coord() : target->Center_Coord();
					EBoltDrawClass::Create(source, dest, zadjust, *weapon);
				} else if (weapon->IsLaser) {
					BuildingClass * building = dynamic_cast<BuildingClass *>(this);
					Laser_Zap(target, which, weapon, COORD_NONE);
					if (building != NULL) {
						building->BuildingStage.Set_Stage(0);
						building->BuildingStage.Set_Rate(0);
					}
					if (Ammo <= 1 && RTTI == RTTI_BUILDING) {
						BuildingClass * discharge = dynamic_cast<BuildingClass *>(this);
						if (discharge != NULL) {
							discharge->Discharge_Turret();
						}
					}
				}

				/*
				**	Reduce ammunition for this object.
				*/
				Reduce_Ammunition();

				/*
				**	Firing will in all likelihood, require the unit to be redrawn. Flag it to be
				**	redrawn here.
				*/
				Mark(MARK_CHANGE);

				/*
				**	If a projectile was fired from a unit that is hidden in the darkness,
				**	reveal that unit and a little area around it.
				**	For multiplayer games, only reveal the unit if the target is the
				**	local player.
				*/
				if ((!IsOwnedByPlayer && !IsDiscoveredByPlayer) || ((Map.Is_Shrouded(Center_Coord()) || Map.Is_Fogged(Center_Coord())) && (RTTI != RTTI_AIRCRAFT || !IsOwnedByPlayer))) {
					ObjectClass * obj = target->As_ObjectClass();
					if (obj != NULL) {
						HouseClass * tgt_owner = obj->Owner_HouseClass();

						if (tgt_owner != NULL && tgt_owner->Is_Player_Control()) {
							Map.Sight_From(Center_Coord(), 2, tgt_owner);
						}
					}
				}
				// The same for every human player's house in the explored ground the simulation keeps (explored.h).
				if (ObjectClass const * const shot_at = target->As_ObjectClass()) {
					Explored::Note_Shot(Center_Coord(), shot_at->Owner_HouseClass());
				}
			}
		} else {
			bullet->Release();
			bullet = NULL;
		}
	}

	if (bullet != NULL && weapon->IsSuicide && IsActive && !IsInLimbo) {
		if (weapon->IsDeleteOnSuicide) {
			Delete_Me();
		} else {
			int damage = Strength;
			Take_Damage(damage, 0, weapon->WarheadPtr, NULL, true);
		}
	}

	return(bullet);
}


/// <summary>
/// Draws the targeting laser line from this object's firing coordinate to its current
/// target, styled by UI.INI.
/// </summary>
void TechnoClass::Draw_Target_Laser(void) const
{
	if (TarCom != NULL) {
		// A sprite-bodied unit's voxel barrel (the Titan): the line leaves the drawn muzzle, which its FLH does not describe.
		BarrelTip::Point muzzle;
		Coord const start = Sprite_Barrel_Muzzle(this, muzzle) ? Fire_Coord_Internal(0, true) : Turret_Coord(0);
		Draw_Action_Line_Segment(*LogicalSurface, Action_Spot_On(this, start), Action_Spot_Middle(TarCom, TarCom->As_Coord()), UIControls.Target_Laser_Style(), 2, 1, 0);
	}
}


/// <summary>
/// Draws the line from this object to whatever it is attacking, in its owner's colour, for a
/// player who is observing the match. Every side's attacks are shown at all times, with the
/// dash style of the ordinary target line. Nothing is drawn for an object the observer could
/// not see.
/// </summary>
void TechnoClass::Draw_Observer_Attack_Line(void) const
{
	if (TarCom == NULL || House == NULL || IsInLimbo || Strength <= 0) {
		return;
	}
	if (Visual_Character() == VISUAL_HIDDEN) {
		return;
	}

	UILineStyleType style = UIControls.Target_Line_Style();
	style.Color = House->RemapColorRGB;
	Draw_Action_Line_Segment(*CompositeSurface, Action_Spot_Middle(this, Turret_Coord()), Action_Spot_Middle(TarCom, TarCom->As_Coord()), style, 3, 4, 64);
}


/***********************************************************************************************
 * TechnoClass::Player_Assign_Mission -- Assigns a mission as result of player input.          *
 *                                                                                             *
 *    This routine is called when the mission for an object needs to change as a result of     *
 *    player input. The basic operation would be to queue the event and let the action         *
 *    occur at the frame dictated by the queuing system. However, if a voice response is       *
 *    indicated, then perform it at this time. This will give a greater illusion of            *
 *    immediate response.                                                                      *
 *                                                                                             *
 * INPUT:   mission     -- The mission order to assign to this object.                         *
 *                                                                                             *
 *          target      -- The target of this object. This will be used for combat and attack. *
 *                                                                                             *
 *          destination -- The movement destination for this object.                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/22/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Player_Assign_Mission(MissionType mission, AbstractClass * target, AbstractClass * destination)
{
	CliffJump::Other_Order(this, mission == MISSION_MOVE);
	UnitChatter::Note_Order(this, mission, target, destination);
	if (AllowVoice) {
		if (mission == MISSION_ATTACK) {
			Response_Attack();
		} else if (!Response_Order(mission)) {
			Response_Move();
		}
	}

	/*
	**	Cooerce the movement mission into a queued movement mission if the ALT key was
	**	held down.
	*/
	if (mission == MISSION_MOVE && (Keyboard->Down(Options.KeyQueueMove1) || Keyboard->Down(Options.KeyQueueMove2) || Hud_Queue_Move())) {
		mission = MISSION_QMOVE;
	}

	TargetClass dest(destination);
	TargetClass targ(target);
	Queue_Mission(TargetClass(this), mission, targ, dest);
}


/***********************************************************************************************
 * TechnoClass::What_Action -- Determines what action to perform if object is selected.        *
 *                                                                                             *
 *    This routine will examine the object specified and return with the action that will      *
 *    be performed if the mouse button were clicked over the object.                           *
 *                                                                                             *
 * INPUT:   object   -- The object that the mouse button might be clicked on.                  *
 *                                                                                             *
 * OUTPUT:  Returns with the action that will be performed if the object was clicked on.       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *   03/21/1995 JLB : Special target control for trees.                                        *
 *=============================================================================================*/
ActionType TechnoClass::What_Action(ObjectClass const * object, bool disallow_force) const
{
	if (object != NULL) {
		if (object->RTTI == RTTI_BUILDING && !LeaveRubble::Is_Interactive(((BuildingClass const *)object)->IsRubble)) {
			return(ACTION_NONE);
		}

		/*
		**	Return the ACTION_SELF flag if clicking on itself. However, if this
		**	object cannot do anything special with itself, then just return with
		**	the no action flag.
		*/
		if (object == this && CurrentObject.Count() == 1 && House->Is_Player_Control()) {
			return(ACTION_SELF);
		}

		if (object == this && CurrentObject.Count() == 1 && House->Is_Ally(PlayerPtr) && Session.Type == GAME_NORMAL) {
			UnitClass const * unit = dynamic_cast<UnitClass const *>(this);
			if (unit != NULL && unit->Class->Max_Passengers() > 0 && unit->Cargo.How_Many() > 0) {
				return(ACTION_SELF);
			}
			AircraftClass const * airc = dynamic_cast<AircraftClass const *>(this);
			if (airc != NULL && airc->Passenger) {
				return(ACTION_SELF);
			}
		}

		bool altdown = !disallow_force && (Keyboard->Down(Options.KeyForceMove1) || Keyboard->Down(Options.KeyForceMove2) || Hud_Force_Move());
		bool ctrldown = !disallow_force && (Keyboard->Down(Options.KeyForceAttack1) || Keyboard->Down(Options.KeyForceAttack2));
		bool shiftdown = !disallow_force && (Keyboard->Down(Options.KeySelect1) || Keyboard->Down(Options.KeySelect2));

		// While attack-move or reverse is latched (ordermode.h) a force-move key still held from its Alt chord does not turn a click on an object into a forced move.
		if (altdown && Order_Mode() != ORDER_MODE_NONE) {
			altdown = false;
		}

		/*
		**	Special guard area mission is possible if both the control and the
		**	alt keys are held down.
		*/
		if (House->Is_Player_Control() && ctrldown && altdown && Can_Player_Move()) {
			return(ACTION_GUARD_AREA);
		}

		/*
		**	Special override to force a move regardless of what is occupying the location.
		*/
		if (altdown) {
			if (House->Is_Player_Control() && Can_Player_Move()) {
				return(ACTION_MOVE);
			}
		}

		/*
		**	Override so that toggled select state can be performed while the <SHIFT> key
		**	is held down.
		*/
		if (shiftdown) {
			if (House->Is_Player_Control() && !IsALoaner) {
				return(ACTION_TOGGLE_SELECT);
			}
		}

		/*
		**	If firing is possible and legal, then return this action potential.
		*/
		TechnoTypeClass const * ttype = TClass;
		bool stealthed_from_house = object->Is_Techno() && ((TechnoClass const *)object)->Visual_Character(true, House) == VISUAL_HIDDEN;
		// An unarmed animal is never shot at unasked, but an order needs no forced fire.
		bool const hostile_lifeform = object->Is_Techno() && (Hostile_Lifeform_To(House, (TechnoClass const *)object)
			|| ((TechnoClass const *)object)->TClass->WildTraits.Behavior != WildRules::BEHAVIOR_NONE);
		HouseClass const * object_house = object->Owner_HouseClass();
		bool const passive_owner = object_house != NULL && object_house->Class != NULL && object_house->Class->IsMultiplayPassive;
		if (object->Not_Underground() && !stealthed_from_house && House->Is_Player_Control() && (ctrldown || !LifeformThreat::Counts_As_Neutral(House->Is_Ally(object), passive_owner, Session.Type == GAME_NORMAL, hostile_lifeform)) && (ctrldown || object->Class_Of()->IsLegalTarget || SuperClass::Is_Borrowed_Dropship(object) || (Rule->IsTreeTarget && object->RTTI == RTTI_TERRAIN))) {

			if ((Is_Weapon_Equipped() ||
					(RTTI == RTTI_INFANTRY &&
					(/// ((InfantryTypeClass const *)ttype)->IsBomber ||
					((InfantryTypeClass const *)ttype)->IsCapture)
					)) && !May_Never_Hit_Target(object)) {

				int primary = What_Weapon_Should_I_Use((ObjectClass *)object);

				/*
				**	A flying target can only be attacked with an anti-aircraft capable weapon
				**	(e.g. an Orca Fighter or Harpy against another aircraft); otherwise no attack
				**	cursor is offered.
				*/
				WeaponTypeClass const * air_weapon = Get_Class_Weapon_Data(primary)->Weapon;
				bool const air_ok = !object->In_Air() || (air_weapon != NULL && air_weapon->Bullet != NULL && air_weapon->Bullet->IsAntiAircraft);

				if (air_ok && (Can_Player_Move() || In_Range((ObjectClass *)object, primary))) {
					if (In_Range((ObjectClass *)object, primary) || (RTTI == RTTI_INFANTRY && ((InfantryClass *)this)->Class->IsCapture && object->RTTI == RTTI_BUILDING && ((BuildingClass *)object)->Class->IsCaptureable)) {
						return(ACTION_ATTACK);
					} else {
						if (!Can_Player_Move()) {
							return(ACTION_NONE);
						} else {
							return(ACTION_ATTACK);
						}
					}
				}
			}
		}

		/*
		**	Possibly try to select the specified object, if that is warranted.
		*/
		if (!Is_Weapon_Equipped() || !House->Is_Player_Control() || object->Owner() == Owner()) {
			if ((!IsALoaner || !IsOwnedByPlayer) && object->Class_Of()->IsSelectable && !object->IsSelected) {
				return(ACTION_SELECT);
			}
			return(ACTION_NONE);
		}
	}
	return(ACTION_NONE);
}


/***********************************************************************************************
 * TechnoClass::What_Action -- Determines action to perform if cell is clicked on.             *
 *                                                                                             *
 *    Use this routine to determine what action will be performed if the specified cell        *
 *    is clicked on. Usually this action is either a ACTION_MOVE or ACTION_NOMOVE. The action  *
 *    nomove is used to perform special case checking for nearby cells if in fact the mouse    *
 *    is clicked over the cell.                                                                *
 *                                                                                             *
 * INPUT:   cell  -- The cell to check for being clicked over.                                 *
 *                                                                                             *
 * OUTPUT:  Returns with the action that will occur if the cell is clicked on.                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *   07/10/1995 JLB : Force fire for buildings is explicitly disabled.                         *
 *=============================================================================================*/
ActionType TechnoClass::What_Action(Cell const & cell, bool check_fog, bool disallow_force) const
{
	CellClass const * cellptr = &Map[cell];
	OverlayTypeClass const * optr = NULL;

	bool ctrldown = !disallow_force && (Keyboard->Down(Options.KeyForceAttack1) || Keyboard->Down(Options.KeyForceAttack2));
	bool shiftdown = !disallow_force && (Keyboard->Down(Options.KeySelect1) || Keyboard->Down(Options.KeySelect2));
	bool altdown = !disallow_force && (Keyboard->Down(Options.KeyForceMove1) || Keyboard->Down(Options.KeyForceMove2) || Hud_Force_Move());

	/*
	 * When fog of war is enabled and the fogged imagery is being examined, then
	 * scan the cell's list of fogged objects for an overlay or a targetable
	 * enemy building. This lets the player target what they can still see under
	 * the fog rather than what is actually present.
	 */
	OverlayType overlay = OVERLAY_NONE;
	bool legal = false;
	if (Scen->Special.IsFogOfWar && check_fog) {
		if (cellptr->FoggedObjects != NULL) {
			for (int index = 0; index < cellptr->FoggedObjects->Count(); index++) {
				FoggedObjectClass * fogged = (*cellptr->FoggedObjects)[index];
				if (fogged->CanDraw) {
					if (fogged->RTTI == RTTI_OVERLAY) {
						overlay = fogged->Overlay;
					} else if (fogged->RTTI == RTTI_BUILDING && (fogged->House == NULL || !LifeformThreat::Counts_As_Neutral(PlayerPtr->Is_Ally(fogged->House), fogged->House->Class != NULL && fogged->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL, false)) && (fogged->Get_Head_Record_Object_Type() == NULL || fogged->Get_Head_Record_Object_Type()->IsLegalTarget)) {
						legal = true;
					}
				}
			}

			if (overlay != OVERLAY_NONE) {
				optr = OverlayTypes[overlay];
			}
		}
	}

	if (optr == NULL && cellptr->Overlay != OVERLAY_NONE) {
		optr = OverlayTypes[cellptr->Overlay];
	}

	/*
	 * Special guard area or waypoint patrol mission is possible if both the
	 * control and the alt keys are held down, or if this object is already on a
	 * waypoint patrol.
	 */
	// The command bar's attack-move latch (ordermode.h) takes priority over a force-move key still held from its Alt chord.
	if (!disallow_force && Order_Attack_Move() && Order_Can_Attack_Move(this)) {
		return(ACTION_PATROL_WAYPOINT);
	}

	bool renovator = Is_Renovator();
	if (House->Is_Player_Control() && ((ctrldown && altdown) || IsOnWaypointPatrol) && Can_Player_Move() && (Can_Player_Fire() || renovator)) {
		if (PlayerPtr->Waypoint_At(cell) != NULL || IsOnWaypointPatrol) {
			return(ACTION_PATROL_WAYPOINT);
		}
		return(ACTION_GUARD_AREA);
	}

	/*
	**	If firing is possible and legal, then return this action potential.
	*/
	WeaponTypeClass const * const wptr = Get_Class_Weapon_Data(0)->Weapon;
	if (House->Is_Player_Control() && wptr != NULL) {

		bool destroyable = Map[cell].Is_Tile_Destroyable_Cliff();
		if (destroyable && wptr->WarheadPtr != NULL && wptr->WarheadPtr->IsFire) {
			destroyable = false;
		}

		if (ctrldown || (optr != NULL && optr->IsLegalTarget) || destroyable || legal) {
			WarheadTypeClass const * warhead = wptr->WarheadPtr;
			bool const owner_valid = WallTarget::Owner_Index_Valid((int)cellptr->Owner, Houses.Count())
				&& Houses[cellptr->Owner] != NULL && Houses[cellptr->Owner]->Class != NULL;
			bool isally = owner_valid && !LifeformThreat::Counts_As_Neutral(Houses[cellptr->Owner]->Is_Ally(House), Houses[cellptr->Owner]->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL, false);

			VeinholeMonsterClass * monster = VeinholeMonsterClass::Get_Monster_At(cell);
			bool isvein = (monster != NULL && !monster->IsDead && monster->Strength > 0);

			if (WallTarget::Can_Target_Wall_Cell(
				ctrldown,
				optr != NULL,
				isvein,
				isally,
				optr != NULL && optr->IsWall,
				warhead != NULL,
				warhead != NULL && warhead->IsWallDestroyer,
				warhead != NULL && warhead->IsWoodDestroyer,
				optr != NULL && optr->Armor == ARMOR_WOOD) && !May_Never_Hit_Target(&Map[cell])) {
				int primary = What_Weapon_Should_I_Use(&Map[cell]);
				if (Can_Player_Move()) {
					return(ACTION_ATTACK);
				}
				if (In_Range(Coord(cell, 0), primary)) {
					return(ACTION_ATTACK);
				}
			}
		}
	}

	/*
	**	If the object can enter the cell specified, then allow
	**	movement to it.
	*/
	if (House->Is_Player_Control() && (Can_Player_Move() || Is_Move_Override())) {

		if (!Map.In_Local_Radar(cell, true)) {
			return(ACTION_NOMOVE);
		}

		if (shiftdown) {
			return(ACTION_MOVE);
		}

		if (Is_Move_Override()) {
			if (altdown) {
				return(ACTION_RALLY_TO_POINT);
			}
			if (!Can_Player_Move()) {
				return(ACTION_NONE);
			}
		}

		if (Can_Player_Move()) {
			if (Can_Enter_Cell(&Map[cell], FACING_NONE, -1, 0, true) <= MOVE_CLOAK) {
				return(ACTION_MOVE);
			}
			if (check_fog) {
				return(ACTION_MOVE);
			}
			if (Techno_Type_Class()->IsSubterranean) {
				if (Can_Enter_Cell(&Map[cell], FACING_NONE, -1, 0, false) <= MOVE_CLOAK) {
					return(ACTION_MOVE);
				}
			}
		}
		return(ACTION_NOMOVE);
	}

	return(ACTION_NONE);
}


/***********************************************************************************************
 * TechnoClass::Can_Player_Move -- Determines if the object can move be moved by player.       *
 *                                                                                             *
 *    Use this routine to determine whether a movement order can be given to this object.      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Can this object be given a movement order by the player?                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Can_Player_Move(void) const
{
	if (House->Is_Player_Control() && !Is_Immobilized()) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines whether this object is currently able to attack.
/// For units, returns false if it must deploy to fire while in a tube, or if it is immobilized.
/// </summary>
/// <returns>bool; can the object attack right now?</returns>
bool TechnoClass::Can_Attack_Now(void) const
{
	UnitClass const * unit = dynamic_cast<UnitClass const *>(this);
	if (unit != NULL) {
		if ((unit->CurrentTube >= TUBE_FIRST && unit->Deploy_To_Fire()) || unit->Is_Immobilized()) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Can this object deploy where it stands?
/// This routine is consulted before a deploy or undeploy order is accepted. A vehicle that
/// cannot move, that has nothing to deploy into, or that is riding a tunnel is refused, as
/// is a transport standing under a bridge. A building that is allowed to undeploy anywhere
/// overrides all of that, but nothing at all may deploy against a tunnel mouth.
/// </summary>
/// <returns>bool; Can the object deploy now?</returns>
bool TechnoClass::Can_Deploy_Now(void) const
{
	BuildingClass const * building = dynamic_cast<BuildingClass const *>(this);
	if (building != NULL) {
		return(building->Class->CanBeOccupied && building->Cargo.How_Many() > 0 && !Is_Immobilized());
	}

	UnitClass const * unit = dynamic_cast<UnitClass const *>(this);
	bool blocked = false;

	if (unit != NULL) {
		blocked = unit->Is_Immobilized() || unit->CurrentTube >= TUBE_FIRST;
		bool const has_capacity = unit->Class->Max_Passengers() > 0;
		bool const carries = has_capacity || unit->CommandeeredFrom != HOUSE_NONE;
		bool const transforms = UnitTransform::Uses_Transform(unit->Class->DeploysInto != NULL, unit->Class->TransformsInto != NULL);
		// Do_MISSION_UNLOAD only unloads a vehicle with passenger capacity, so an empty transport cannot deploy.
		if (has_capacity && unit->CommandeeredFrom == HOUSE_NONE && !unit->Cargo.Is_Something_Attached()) {
			blocked = true;
		}
		if (unit->Class->DeploysInto == NULL && !carries && !transforms && !unit->Class->IsMobileEMP) {
			blocked = true;
		}
		if (transforms && !carries && !UnitTransform::Has_Enough_Charge(unit->Class->IsTransformRequiresFullCharge, unit->Charge, unit->Class->MaxCharge)) {
			blocked = true;
		}
		// A hijacked vehicle that deploys into a building would slip out of a build limit, so it stays a vehicle.
		if (unit->EnteredByInfType != INFANTRY_NONE && unit->Class->DeploysInto != NULL
			&& unit->Class->BuildLimit != 0x7FFFFFFF) {
			blocked = true;
		}
		if (carries) {
			if (unit->IsOnBridge) {
				blocked = true;
			}
		}
		if (carries) {
			Cell cell = PositionCell;
			CellClass * cellptr = &Map[cell];
			if (cellptr != NULL) {
				CellClass * cellptr_s = &Map[Adjacent_Cell(cell, FACING_S)];
				CellClass * cellptr_n = &Map[Adjacent_Cell(cell, FACING_N)];
				CellClass * cellptr_e = &Map[Adjacent_Cell(cell, FACING_E)];
				CellClass * cellptr_w = &Map[Adjacent_Cell(cell, FACING_W)];

				if (cellptr->IsUnderBridge ||
					cellptr_s != NULL && cellptr_s->IsUnderBridge ||
					cellptr_w != NULL && cellptr_w->IsUnderBridge ||
					cellptr_e != NULL && cellptr_e->IsUnderBridge ||
					cellptr_n != NULL && cellptr_n->IsUnderBridge) {

					blocked = true;
				}
			}
		}
		if (!unit->IsOnBridge) {
			if ((unit->Class->DeploysInto != NULL || transforms) && BadlandsFlood::Is_Channel_Cell(PositionCell)) {
				blocked = true;
			}
			if ((carries || unit->Class->IsMobileEMP) && BadlandsFlood::Is_Closed(PositionCell)) {
				blocked = true;
			}
		}
	} else {
		blocked = true;
	}

	Cell cell = PositionCell;
	CellClass * cellptr = &Map[cell];
	if ((cellptr != NULL && cellptr->Is_Near_Tunnel_NW()) || blocked) {
		return(false);
	}
	return(true);
}


/***********************************************************************************************
 * TechnoClass::Can_Player_Fire -- Determines if the player can give this object a fire order. *
 *                                                                                             *
 *    Call this routine to determine if this object can be given a fire order by the player.   *
 *    Such objects will affect the mouse cursor accordingly -- usually causes the targeting    *
 *    cursor to appear.                                                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Can this object be given firing orders by the player?                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/23/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Can_Player_Fire(void) const
{
	if (House->Is_Player_Control() && PrimaryWeapon != NULL && !Is_Immobilized()) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines whether this object is immobilized.
/// Returns true while the stun duration is greater than zero.
/// </summary>
/// <returns>bool; is the object currently immobilized?</returns>
bool TechnoClass::Is_Immobilized(void) const
{
	return(StunDuration > 0);
}


/***********************************************************************************************
 * TechnoClass::Is_Weapon_Equipped -- Determines if this object has a combat weapon.           *
 *                                                                                             *
 *    Use this routine to determine if this object is equipped with a combat weapon. Such      *
 *    determination is used by the AI system to gauge the threat potential of the object.      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is this object equipped with a combat weapon?                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/23/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Is_Weapon_Equipped(void) const
{
	return(PrimaryWeapon != NULL);
}


/***********************************************************************************************
 * TechnoClass::Can_Repair -- Determines if the object can and should be repaired.             *
 *                                                                                             *
 *    Use this routine to determine if the specified object is a candidate for repair. In      *
 *    order to qualify, the object must be allowed to be repaired (in theory) and it must      *
 *    be below full strength. If these conditions are met, then it can be repaired.            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; May this unit be repaired? A return value of false may mean that the object  *
 *                is not allowed to be repaired, or it might be full strength already.         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/23/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Can_Repair(void) const
{
	/*
	**	Temporary hack to disable repair cursor over non-buildings.
	*/
	if (RTTI != RTTI_BUILDING) {
		return(false);
	}
	return(TClass->IsRepairable && Strength != Class_Of()->MaxStrength || LimpetType);
}


/***********************************************************************************************
 * TechnoClass::Weapon_Range -- Determines the maximum range for the weapon.                   *
 *                                                                                             *
 *    Use this routine to determine the maximum range for the weapon indicated.                *
 *                                                                                             *
 * INPUT:   which -- Which weapon to use when determining the range. 0=primary, 1=secondary.   *
 *                                                                                             *
 * OUTPUT:  Returns with the range of the weapon (in leptons).                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Weapon_Range(int which) const
{
	assert((unsigned)which < TechnoTypeClass::WEAPON_SLOT_COUNT);

	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;

	if (weapon != NULL) {
		return(weapon->Range);
	}
	return(0);
}

/***************************************************************************
 * TechnoClass::Override_Mission -- temporarily overrides a units mission  *
 *                                                                         *
 *                                                                         *
 *                                                                         *
 * INPUT:      MissionType mission - the mission we want to override       *
 *               TARGET      tarcom  - the new target we want to override  *
 *               TARGET      navcom  - the new navigation point to override*
 *                                                                         *
 * OUTPUT:      none                                                       *
 *                                                                         *
 * WARNINGS:   If a mission is already overridden, the current mission is  *
 *               just re-assigned.                                         *
 *                                                                         *
 * HISTORY:                                                                *
 *   04/28/1995 PWG : Created.                                             *
 *=========================================================================*/
void TechnoClass::Override_Mission(MissionType mission, AbstractClass * tarcom, AbstractClass * navcom)
{
	// Foot units record their own override before calling here.
	if (Fetch_RTTI() == RTTI_BUILDING) {
		Sync_Record_Mission(*this, CurrentMission, mission, SYNC_MISSION_OVERRIDE, _ReturnAddress());
	}

	SuspendedTarCom = TarCom;
	BASECLASS::Override_Mission(mission, tarcom, navcom);
	Assign_Target(tarcom);
}


/***************************************************************************
 * TechnoClass::Restore_Mission -- Restores an overridden mission          *
 *                                                                         *
 * INPUT:      none                                                        *
 *                                                                         *
 * OUTPUT:     none                                                        *
 *                                                                         *
 * WARNINGS:   none                                                        *
 *                                                                         *
 * HISTORY:                                                                *
 *   04/28/1995 PWG : Created.                                             *
 *=========================================================================*/
bool TechnoClass::Restore_Mission(void)
{
	if (BASECLASS::Restore_Mission()) {
		Assign_Target(SuspendedTarCom);
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * TechnoClass::Renovate -- Heal a building to maximum                                         *
 *                                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/15/1996 BWG : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Renovate(void)
{
	Mark(MARK_CHANGE);
	Strength = TClass->MaxStrength;
	if (RTTI == RTTI_BUILDING) {
		((BuildingClass *)this)->Repair(0);
		((BuildingClass *)this)->Set_Anim_Damage_State(HealthRatio <= Rule->ConditionYellow);
	}
}


/***********************************************************************************************
 * TechnoClass::Captured -- Handles capturing this object.                                     *
 *                                                                                             *
 *    This routine is called when this object gets captured by the house specified. It handles *
 *    removing this object from any targeting computers and then changes the ownership of      *
 *    the object to the new house.                                                             *
 *                                                                                             *
 * INPUT:   newowner -- Pointer to the house that is now the new owner.                        *
 *                                                                                             *
 * OUTPUT:  Was the object captured? Failure would mean that it is already under control of    *
 *          the house specified.                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/08/1995 JLB : Created.                                                                 *
 *   09/29/1995 JLB : Keeps track of quantity records.                                         *
 *=============================================================================================*/
bool TechnoClass::Captured(HouseClass * newowner)
{
	if (newowner != House) {

		Assign_Target(NULL);
		Assign_Destination(NULL);

		/*
		**	Capture attempt springs any "entered" trigger. The entered trigger
		**	occurs first since there may be a special trigger attached to this
		**	object that flags a capture as a win and a destroy as a loss. This
		**	order is necessary because the object is recorded as a kill as well.
		*/
		// A Musical Chairs swap is a change of hands, not a capture: no trigger, kill or score.
		bool const swap = CaptureSwap::Is_Silent_Transfer(MusicalChairs::Is_Swapping(), BuildingClass::Is_Garrison_Transfer(), Session.Type == GAME_NORMAL);
		if (Tag != NULL && !swap) {
			Tag->Spring(TEVENT_PLAYER_ENTERED, this);
		}

		House->Tracking_Active_Remove(this, false);

		/*
		**	Record this as a kill.
		*/
		if (!swap) {
			AI_Log_Capture(this);	// Log only ([Benchmark] AIWatch): the LOST line says "captured" (ailog.h).
			Record_The_Kill(NULL);
		}

		/*
		**	Special kill record logic for capture process.
		*/
		if (!swap) {
			newowner->PointTotal += TClass->Cost_Of(House);
		}
		House->Tracking_Remove(this);
		newowner->Tracking_Add(this);
		switch (swap ? RTTI_NONE : (RTTIType)RTTI) {
			case RTTI_BUILDING: {
				int const victim = (int)Owner();
				if (victim >= 0 && victim < (int)ARRAY_SIZE(newowner->BuildingsKilled)) {
					newowner->BuildingsKilled[victim]++;
				}
				break;
			}

			case RTTI_AIRCRAFT:
			case RTTI_INFANTRY:
			case RTTI_UNIT: {
				int const victim = (int)Owner();
				if (victim >= 0 && victim < (int)ARRAY_SIZE(newowner->UnitsKilled)) {
					newowner->UnitsKilled[victim]++;
				}
				break;
			}

			default:
				break;
		}
		if (!swap) {
			House->WhoLastHurtMe = newowner->Class->House;
		}

		if (!IsInLimbo) {
			Mark(MARK_UP);
		}

		/*
		**	Remove from targeting computers.
		*/
		Detach_All(false);

		if (!IsInLimbo) {
			Mark(MARK_DOWN_FORCED);
		}

		if (!IsInLimbo) {
			CellClass * cptr = !Is_Foot() ? &Map[Get_Coord()] : &Map[((FootClass *)this)->LastAdjacencyCell];
			cptr->Adjust_Threat(House->HeapID, -Risk());
			cptr->Adjust_Threat(newowner->HeapID, Risk());
		}

		// A control group is a number of one machine alone, so it does not go along to another house.
		if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH && House->Is_Human_Player()) {
			Group = -1;
		}

		/*
		**	Change ownership now.
		*/
		House = newowner;
		IsOwnedByPlayer = House->Is_Player_Control();

		SpawnTarget = NULL;
		for (SpawnNode & node : SpawnNodes) {
			if (node.Aircraft != NULL) {
				if (node.Aircraft->IsInLimbo) {
					node.Aircraft->House = newowner;
				} else {
					AircraftClass * air = node.Aircraft;
					node.Aircraft = NULL;
					air->SpawnOwner = NULL;
					air->Assign_Target(NULL);
					SpawnManager::SlotState slot{node.Status, node.Timer};
					SpawnManager::Mark_Destroyed(slot, TClass != NULL ? TClass->SpawnRegenRate : SpawnManager::DEFAULT_SPAWN_REGEN_RATE);
					node.Status = slot.Status;
					node.Timer = slot.Timer;
				}
			}
		}

		newowner->Tracking_Active_Add(this, true);

		if (!IsInLimbo) {
			if (RTTI != RTTI_BUILDING || CurrentMission != MISSION_UNLOAD || !((BuildingClass *)this)->Class->IsWeaponsFactory) {
				RadioClass * radio = Contact_With_Whom();
				if (radio == NULL || radio->RTTI != RTTI_BUILDING || !((BuildingClass *)radio)->Class->IsWeaponsFactory) {
					Enter_Idle_Mode();
				}
			}
			Radar_Untrack();
			Radar_Track();
		}

		return(true);
	}
	return(false);
}


/// <summary>
/// Reassigns this object to a new owning house.
/// Updates the player-ownership flag based on whether the new owner is the local player.
/// </summary>
/// <param name="newowner">The house that will now own this object.</param>
void TechnoClass::Set_Owner(HouseClass * newowner)
{
	House = newowner;
	IsOwnedByPlayer = newowner != NULL && newowner->Is_Player_Control();
}


/// <summary>
/// The lobby option "Friendly fire" (friendlyfire.h): whether this hit is turned away because its source
/// belongs to this object's house or to an ally of it. Every damage path ends in one of the Take_Damage
/// overrides, and the ones that act before TechnoClass::Take_Damage ask this first. A match started
/// from a mission or campaign never turns a hit away.
/// </summary>
bool TechnoClass::Friendly_Fire_Spares(int damage, WarheadTypeClass const * warhead, TechnoClass const * source, bool forced) const
{
	if (Session.Type == GAME_NORMAL || Session.Options.FriendlyFire || source == NULL || House == NULL) {
		return(false);
	}

	// A Tiberium-healing spray on an object Tiberium is kind to heals it (see Take_Damage): not damage.
	bool const heals = !forced && damage > 0 && warhead != NULL && warhead->TiberiumFriendlyHeal > 0 && Strength > 0 && Is_Tiberium_Friendly();
	HouseClass const * from = source->House;
	bool const spared = FriendlyFire::Spares(Session.Options.FriendlyFire, heals ? 0 : damage, from != NULL, source == this, from == House, House->Is_Ally(from));
	if (spared) {
		// Every machine counts the same hits at the same frames; a soak run compares the lines.
		static int turned_away = 0;
		turned_away++;
		if (turned_away <= 20 || turned_away % 100 == 0) {
			DebugString("FriendlyFire: hit %d turned away at frame %d, %d damage from house %d on house %d\n", turned_away, Frame, damage, from->HeapID, House->HeapID);
		}
	}
	return(spared);
}


/***********************************************************************************************
 * TechnoClass::Take_Damage -- Records damage assessed to this object.                         *
 *                                                                                             *
 *    This routine is called when this object has taken damage. It handles recording whether   *
 *    this object has been destroyed. If it has, then mark the appropriate kill records as     *
 *    necessary.                                                                               *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/20/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ResultType TechnoClass::Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced, bool no_crew)
{
	UnitClass const * unit = dynamic_cast<UnitClass const *>(this);
	if (unit != nullptr && unit->DeathCounter >= 0) {
		return(RESULT_NONE);
	}

	if (StartDelivery::Is_Shielded(House) || StartDelivery::Is_Carrier(this) || Friendly_Fire_Spares(damage, warhead, source, forced)) {
		damage = 0;
		return(RESULT_NONE);
	}

	/*
	 * A Tiberium-healing warhead (the chem spray) restores what it would have taken from an
	 * object Tiberium is kind to, with the usual armor and distance falloff.
	 */
	bool tiberium_heal = false;
	if (!forced && damage > 0 && warhead != NULL && warhead->TiberiumFriendlyHeal > 0 && Strength > 0 && Is_Tiberium_Friendly()) {
		int heal = (int)(Modify_Damage(damage, warhead, Class_Of()->Armor, distance) * warhead->TiberiumFriendlyHeal);
		if (heal <= 0) {
			damage = 0;
			return(RESULT_NONE);
		}
		damage = -heal;
		distance = 0;
		tiberium_heal = true;
	}

	bool negative = damage < 0;
	if (negative && warhead != NULL && warhead->IsTiberiumHealOnly && !Is_Tiberium_Healable()) {
		damage = 0;
		return(RESULT_NONE);
	}

	/*
	 * God mode (cheats.h): nothing hurts the house's objects except the forced damage the game
	 * deals without an enemy behind it (a crash, being stuck, the end of the match), which they
	 * need in order to leave the map.
	 */
	if (damage > 0 && Cheats::Turns_Away(Cheats::Is_On(House, CHEAT_GOD_MODE), damage, forced, source != NULL, source != NULL && source->House == House)) {
		damage = 0;
		return(RESULT_NONE);
	}

	if (IronCurtain::Should_Block_Damage(Is_Iron_Curtained(), damage, forced)) {
		damage = 0;
		return(RESULT_NONE);
	}

	if (!forced && damage > 0 && !Is_Iron_Curtained() && House != NULL && TClass != NULL && TClass->IsIronCurtainPriorityTarget && Rule != NULL) {
		int preview = (int)(1.0 / (House->ArmorBias * ArmorBias) * (double)damage);
		if (Has_Ability(ABILITY_STRONGER)) {
			preview = VeteranLogic::Armor_Damage(preview, Rule->VeteranArmor);
		}
		if (preview < 1) {
			preview = 1;
		}
		if (warhead != NULL && Class_Of() != NULL) {
			preview = Modify_Damage(preview, warhead, Class_Of()->Armor, distance);
		}
		bool const house_ready = House->Has_Iron_Curtain_Ready(false);
		if (IronCurtain::Should_Auto_Protect(true, false, preview, forced, Strength, TClass->MaxStrength, Rule->ConditionYellow, house_ready)) {
			Apply_Iron_Curtain(Rule->IronCurtainDuration, true);
			House->Restart_Iron_Curtain_Recharge();
			damage = 0;
			return(RESULT_NONE);
		}
	}

	/*
	 * If not a forced damage condition, adjust damage according to the house and
	 * object armor bias, veterancy armor bonus, and type-immunity.
	 */
	if (!forced && damage > 0) {
		damage = (int)(1.0 / (House->ArmorBias * ArmorBias) * (double)damage);

		if (Has_Ability(ABILITY_STRONGER)) {
			damage = VeteranLogic::Armor_Damage(damage, Rule->VeteranArmor);
		}

		if (damage < 1) {
			damage = 1;
		}

		/*
		 * Type-immune objects take no damage from another object of the same type
		 * owned by the same house.
		 */
		if (source != NULL) {
			if (TClass->IsTypeImmune) {
				if (TClass == source->TClass && House == source->House) {
					return(RESULT_NONE);
				}
			}

			/*
			 * A game mode's truce (gamemode.h): nothing one player does hurts another player
			 * (splash, a crush, a stray shot) until it ends.
			 */
			if (GameModes::Truce_Between(source->House, House)) {
				damage = 0;
				return(RESULT_NONE);
			}
		}
	}

	/*
	 * Negative damage (healing) resets the limpet drain effect and restores the
	 * normal rate of turn for the turret and body.
	 */
	if (negative == true) {
		LimpetType = 0;
		LimpetSpeedFactor = 0.0;
		PrimaryFacing.Set_ROT(TClass->ROT);
		SecondaryFacing.Set_ROT(TClass->ROT);
	}

	ResultType result = (ResultType)ObjectClass::Take_Damage(damage, distance, warhead, source, forced, no_crew);

	/*
	 * Inform the owning house of the anger level this damage produced. A chem spray heal is
	 * left out: its negative amount would let an enemy spray a computer house's anger away.
	 */
	if (source != NULL && !tiberium_heal) {
		int anger = (int)((double)TClass->Raw_Cost() * ((double)damage / (double)(int)TClass->MaxStrength));

		// A split hit is a point or two, too few for whole anger: its fraction counts by chance.
		if (damage > 0 && !forced && warhead != NULL && warhead->DamageSplit > 1) {
			double const exact = (double)TClass->Raw_Cost() * ((double)damage / (double)(int)TClass->MaxStrength);
			int const permille = (int)((exact - anger) * 1000.0);
			if (permille > 0 && Random_Pick(0, 999) < permille) {
				anger++;
			}
		}
		House->Add_Anger(anger, source->House);
		GameModes::Share_Anger(House, anger, source->House);
		if (damage > 0) {
			AIDefend::Note_Shot(source, House);	// Was the shooter seen before this hit marks it? (aidefend.h)
			AIVision::Note_Attacker(source, House);
			AI_Log_Hit(this, source);	// Log only ([Benchmark] AIWatch): first hits and harassment spans (ailog.h).
		}
	}

	if (result == RESULT_ALREADY_DESTROYED) {
		return(RESULT_ALREADY_DESTROYED);
	}

	/*
	 * Any damage that was actually registered flashes this object on the radar.
	 */
	if (result != RESULT_NONE) {
		RadarFlashTimer = Rule->RadarCombatFlashTime;

		/*
		 * Render-only: tells the directional threat indicator (battleoverlay.h) where one of
		 * the local player's own objects was hurt by an enemy. Nothing the simulation reads.
		 */
		if (!negative && source != NULL && House->Is_Player_Control() && !House->Is_Ally(source->House)) {
			BattleOverlay_Note_Attack(Center_Coord());
		}

		// Presentation only (unitchatter.h): queues a voice reaction, changes nothing the game reads.
		if (!negative && damage > 0) {
			UnitChatter::Note_Damage(this, source);
			if (Observer_View_Spectating()) {
				HouseClass const * attacker = source != nullptr ? source->House : GameModes::Kill_Credit_House();
				if (attacker != nullptr && House != nullptr && !House->Is_Ally(attacker)) {
					Observer_Hud_Damage(this, attacker, result == RESULT_DESTROYED || Strength == 0);
				}
			}
		}
	}

	/*
	 * If the object's strength has reached zero it is destroyed regardless of the
	 * result reported by the base class.
	 */
	if (Strength == 0) {
		result = RESULT_DESTROYED;
	}

	switch (result) {
		case RESULT_DESTROYED:

			/*
			 * Play the death voice response.
			 */
			{
				bool const lifeform = Ambience::Is_Lifeform(this);
				VocType const voc = TClass->VoiceDie.Count() > 0 ? (VocType)TClass->VoiceDie.Pick(NonCriticalRandomNumber()) : VOC_NONE;
				bool const handled = lifeform && Ambience::Lifeform_Death(TClass->Name(), Get_Coord());
				if (!handled && voc != VOC_NONE) {
					Sound_Effect(voc, Get_Coord(), lifeform ? WORLD_LIFEFORM : WORLD_OTHER);
				}
			}

			Transmit_Message(RADIO_OVER_OUT);
			Stun();

			/*
			 * Tiberium-healing objects spew tiberium into the adjacent cells when destroyed.
			 */
			if (TClass->IsTiberiumHeal && TClass->WildTraits.Behavior != WildRules::BEHAVIOR_DRIFT) {
				static FacingType _heal_facing[] = {FACING_NONE, FACING_N, FACING_E, FACING_S, FACING_W};

				Cell center = Center_Coord().As_Cell();
				for (int index = 0; index < ARRAY_SIZE(_heal_facing); index++) {
					Cell cell = Adjacent_Cell(center, _heal_facing[index]);
					CellClass * cellptr = &Map[cell];
					cellptr->Place_Tiberium(TIBERIUM_RIPARIUS, Scen->RandomNumber(0, 2));
				}
			}

			/*
			 * Clean up the primary attached particle system.
			 */
			if (ParticleSystems[0] != NULL) {
				ParticleSystems[0]->Delete_Me();
				ParticleSystems[0] = NULL;
			}

			/*
			 * If destroyed while in/near the water and flagged to explode, bail out so the
			 * splash logic (handled elsewhere) is not stomped by debris.
			 */
			if (HeightAGL <= 10) {
				if (IsToExplode) {
					if (Map[Get_Coord()].Land_Type() == LAND_WATER) {
						break;
					}
				}
			}

			/*
			 * Spawn destruction debris -- either the explicit voxel debris list (with
			 * per-type maximums) or generic metallic debris animations.
			 */
			if (TClass->MaxDebris > 0) {
				if (TClass->DebrisTypes.Count() > 0) {
					int remaining = TClass->MaxDebris;
					for (int index = 0; remaining > 0; index++) {
						if (index >= TClass->DebrisTypes.Count()) {
							break;
						}

						// A debris type the list gives no maximum for throws none.
						int const maximum = index < TClass->DebrisMaximums.Count() ? std::max(TClass->DebrisMaximums[index], 0) : 0;
						int count = abs(Scen->RandomNumber) % MapRules::Divisor(maximum + 1);
						if (count >= remaining) {
							count = remaining;
						}
						for (int j = 0; j < count; j++) {
							new VoxelAnimClass(TClass->DebrisTypes[index], Center_Coord(), House);
						}
						remaining -= count;
					}
				} else {
					int count = Scen->RandomNumber(0, TClass->MaxDebris);
					for (int index = 0; index < count && Rule->MetallicDebris.Count() > 0; index++) {
						new AnimClass(Rule->MetallicDebris[Scen->RandomNumber(0, Rule->MetallicDebris.Count() - 1)], Center_Coord() + Coord(0, 0, 20), 0, 1, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL), 0);
					}
				}
			}

			/*
			 * Determine whether this object performs a violent collateral explosion on death.
			 * Either the type is flagged exploding, or a veteran/elite has the explodes ability.
			 */
			if (!TClass->IsExploding && !Has_Ability(ABILITY_EXPLODES)) {
				break;
			}

			{
				/*
				**	The warhead to use is based on the weapon this object is equipped with.
				*/
				WarheadTypeClass const * wh = NULL;
				if (Get_Class_Weapon_Data(0)->Weapon != NULL) {
					wh = Get_Class_Weapon_Data(0)->Weapon->WarheadPtr;
				}

				int colat_damage = Get_Collateral_Damage();
				AnimTypeClass const * anim = Combat_Anim(colat_damage, wh, Map[Center_Coord()].Land_Type(), Get_Coord());
				Combat_Lighting(Center_Coord(), colat_damage, wh, false);
				if (anim != NULL) {
					new AnimClass(anim, Center_Coord(), 0, 1, ShapeFlags_Type(SHAPE_ZGRAD|SHAPE_WIN_REL|SHAPE_CENTER), Get_Explosion_Z(Center_Coord()));
				}

				int radius = (int)((double)(colat_damage / 100) / Rule->ExplosionSpread * CELL_LEPTON);
				if (radius >= 3 * CELL_LEPTON) {
					radius = 3 * CELL_LEPTON;
				} else if (radius <= 1) {
					radius = 1;
				}

				int cells = radius / CELL_LEPTON;
				if (cells < 1) {
					cells = 1;
				}
				Wide_Area_Damage(Center_Coord(), radius, colat_damage * cells, source, wh);

				/*
				 * A destroyed harvester scatters its tiberium cargo into the surrounding cells.
				 */
				if (Storage.Get_Total_Amount() <= 0 || Fetch_RTTI() == RTTI_BUILDING || Scen->Special.IsHarvesterImmune) {
					break;
				}

				static FacingType _scatter_facing[] = {FACING_NONE, FACING_E, FACING_NW, FACING_NE, FACING_S, FACING_SE, FACING_N, FACING_SW, FACING_W};

				int carried_amounts[HarvScatter::MAX_SLOTS]{};
				int const slot_count = std::clamp(Tiberiums.Count(), 0, HarvScatter::MAX_SLOTS);
				for (int slot = 0; slot < slot_count; ++slot) {
					carried_amounts[slot] = Storage.Get_Amount(slot);
				}
				HarvScatter::Plan const plan = HarvScatter::Build_Plan(carried_amounts, slot_count, TClass->Capacity);
				Cell center = Center_Coord().As_Cell();
				int const count = std::min(plan.Count, static_cast<int>(ARRAY_SIZE(_scatter_facing)));
				for (int index = 0; index < count; index++) {
					Cell cell = Adjacent_Cell(center, _scatter_facing[index]);
					CellClass * cellptr = &Map[cell];
					cellptr->Place_Tiberium(static_cast<TiberiumType>(plan.Cells[index]), Scen->RandomNumber(0, 2));
				}
				break;
			}

		case RESULT_HALF: {

			/*
			 * Half-strength transition may trigger a feedback voice response.
			 */
			TechnoTypeClass const * ttype = TClass;
			if (ttype->VoiceFeedback.Count() > 0 && Scen->RandomNumber(0, 99) < 30) {
				VocType voc = (VocType)ttype->VoiceFeedback.Pick(Scen->RandomNumber());
				Sound_Effect(voc, Center_Coord(), Ambience::Is_Lifeform(this) ? WORLD_LIFEFORM : WORLD_OTHER);
			}
			break;
		}

		case RESULT_NONE:
		case RESULT_MAJOR:
			break;

		default:

			/*
			 * Protected or rescue-needing AI objects notify their base when attacked.
			 */
			if ((TClass->IsToProtect || IsNeedingRescue) && !House->Is_Human_Player()) {
				if (source != NULL) {
					Base_Is_Attacked(source);
				}
			}
			break;
	}

	if (result != RESULT_DESTROYED) {
		/*
		**	If some damage was received and this object is cloaked, shimmer
		**	the cloak a bit.
		*/
		if (source != NULL) {
			if (!House->Is_Ally(source)) {
				IsTickedOff = true;
			}
		}
		Do_Shimmer();

		if (HealthRatio > Rule->ConditionYellow) {
			if (ParticleSystems[3] != NULL) {
				ParticleSystems[3]->Delete_Me();
			}
		} else {
			if (result == RESULT_HALF || result == RESULT_MAJOR) {
				DynamicVectorClass<ParticleSystemTypeClass const *> systems;
				systems.Set_Growth_Step(10);

				for (int index = TClass->DamageParticleSystems.Count() - 1; index >= 0; index--) {
					if (TClass->DamageParticleSystems[index]->Behaves_Like() == PSYS_BEHAVIOR_SMOKE) {
						systems.Add(TClass->DamageParticleSystems[index]);
					}
				}

				if (ParticleSystems[3] == NULL && systems.Count() > 0 && HeightAGL > -10) {
					Coord spawn = TClass->DamageSmokeOffset;
					ParticleSystems[3] = new ParticleSystemClass(systems[Scen->RandomNumber(0, systems.Count() - 1)], Get_Coord() + spawn, NULL, this, COORD_NONE);
				}
			}
		}

		if (!negative) {
			AbstractClass * target = source;

			if (Is_Allowed_To_Retaliate(source, warhead)) {

				if (source == NULL) {
					if (warhead->IsVeinhole) {
						target = VeinholeMonsterClass::Get_Vein_Owner_At(Destination_Coord().As_Cell());
					} else {
						target = NULL;
					}
				}

				if (target != NULL) {
					int which = What_Weapon_Should_I_Use(target);
					bool retaliate = In_Range(target, which);
					// A unit holding its place (hold ground, or a player's unit on the map's sticky mission) answers only a shooter in range.
					bool const sticky_post = Is_Foot() && ((FootClass const *)this)->On_Sticky_Post();
					bool const walks_to_shooter = !Is_Foot() || Stance::Walks_To_Shooter(((FootClass const *)this)->Stance, sticky_post);
					if (!retaliate && walks_to_shooter) {
						if (House->Is_Human_Player() && Is_Foot() && RTTI != RTTI_AIRCRAFT && RuleGate::Player_Answers_Fire()) {
							retaliate = true;
						} else if (House->Is_Human_Player()) {
							retaliate = ((double)(int)Distance(target->Center_Coord()) <= ((double)TClass->SightRange + 0.5) * CELL_LEPTON);
						} else if (RTTI == RTTI_BUILDING && AIFix::Artillery_Stays_Deployed() &&
								(((BuildingClass *)this)->Class->IsArtillary || ((BuildingClass *)this)->Class->IsTickTank || ((BuildingClass *)this)->Class->IsJuggernaut)) {
							// BuildingClass::Assign_Target packs a computer's deployed weapon up to chase a target out of range.
							retaliate = false;
						} else if (AIFix::Retaliation_Reach() && Is_Foot() && ((FootClass *)this)->Team != NULL &&
								AIDefence::Retaliation_Leashed(true, ((FootClass *)this)->Team->Class->IsAutocreate, TarCom != NULL || ((FootClass *)this)->NavCom != NULL)) {
							// A scripted team's member and one standing idle answer at any distance, as the original did.
							retaliate = (int)Distance(target->Center_Coord()) <= AIDefence::Retaliate_Reach(Weapon_Range(which), TClass->SightRange);
						} else {
							retaliate = true;
						}
					}
					if (retaliate) {
						// Answering fire is not an attack order, so a unit holding its place lets the shooter go once it leaves range.
						if (Is_Foot() && Stance::Holds_Place(((FootClass const *)this)->Stance, sticky_post)) {
							((FootClass *)this)->AttackOrderFrame = -1;
						}
						Override_Mission(MISSION_ATTACK, target, NULL);
						// A second answer overrides the attack itself; the post to return to stays the sticky mission.
						if (sticky_post && MissionQueue == MISSION_NONE) {
							SuspendedMission = MISSION_STICKY;
						}
					}
				}

				FootClass * foot = dynamic_cast<FootClass *>(this);
				if (foot != NULL) {
					if (TarCom == NULL && foot->NavCom == NULL && !Stance::Holds_Place(foot->Stance, foot->On_Sticky_Post())) {
						if (Rule->IsScatter || Has_Ability(ABILITY_SCATTER)) {
							Scatter(COORD_NONE, true, false);
						}
					}
				}

			} else {

				FootClass * foot = dynamic_cast<FootClass *>(this);
				if (foot != NULL) {
					if (Current_Mission_Control().IsScatter && !Stance::Stays_Put(foot->Stance)) {
						if (!IsTethered) {
							if (!foot->Locomotion->Is_Moving() && TarCom == NULL && foot->NavCom == NULL && Fetch_RTTI() != RTTI_AIRCRAFT) {
								if (!House->Is_Human_Player() || Rule->IsScatter || Has_Ability(ABILITY_SCATTER)) {
									Scatter(COORD_NONE, true, false);
								}
							}
						}
					}
				}
			}
		}
	}
	return(result);
}


/***********************************************************************************************
 * TechnoClass::Record_The_Kill -- Records the death of this object.                           *
 *                                                                                             *
 *    This routine is used to record the death of this object. It will handle updating the     *
 *    owner house with the kill record as well as springing any trigger events associated with *
 *    this object's death.                                                                     *
 *                                                                                             *
 * INPUT:   source   -- Pointer to the source of this object's death (if there is a source).   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1995 JLB : Created.                                                                 *
 *   08/23/1995 JLB : Building loss is only counted if it received damage.                     *
 *=============================================================================================*/
void TechnoClass::Record_The_Kill(TechnoClass * source)
{
	int total_recorded = 0;

	int points = TClass->Cost_Of(House);

	/*
	**	Handle any trigger event associated with this object.
	*/
	if (IsActive && Tag && source) Tag->Spring(TEVENT_ATTACKED, this);

	if (IsActive && Tag && source) Tag->Spring(TEVENT_DISCOVERED, this);

	if (IsActive && RTTI != RTTI_UNIT) {

		if (IsActive && Tag && source) Tag->Spring(TEVENT_DESTROYED, this);

		if (IsActive && Tag) Tag->Spring(TEVENT_DESTROYED_ANY, this);

		if (IsActive && Tag) Tag->Spring(TEVENT_DESTROYED_ANY_X, this);
	}

	if (source != NULL) {
		if (TClass->IsDontScore) {
			// A DontScore= type earns its killer neither experience nor score.
		} else if (source->TClass->IsTrainable && !House->Is_Ally(source)) {
			bool const was_veteran = source->Veterancy.Is_Veteran();
			bool const was_elite = source->Veterancy.Is_Elite();
			source->Veterancy.Made_A_Kill(source->TClass->Cost_Of(House), points);
			if (source->IsOwnedByPlayer && ((!was_veteran && !was_elite && source->Veterancy.Is_Veteran()) || (!was_elite && source->Veterancy.Is_Elite()))) {
				Speak(VOX_CRATE_VETERAN);
			}
		} else if (source->RTTI == RTTI_BUILDING && !House->Is_Ally(source)) {

			/*
			**	A kill made from a garrisoned civilian structure is credited to the soldiers
			**	inside it.
			*/
			((BuildingClass *)source)->Garrison_Credit_Kill(points, House);
		}

		House->WhoLastHurtMe = source->Owner();

		/*
		**	Add up the score for killing this unit
		*/
		// Where the score decides the match or raises support power levels, destroying its own side earns a house nothing.
		if (!TClass->IsDontScore && ((!GameModes::Is_Timed_Active() && !RuleGate::Support_Power_Upgrades()) || !House->Is_Ally(source))) {
			source->House->PointTotal += points;
		}
	}

	// A kill with no living killer (a super weapon, a gas cloud, a shot whose firer died) counts for the firing house.
	HouseClass * credited = NULL;
	if (source == NULL && (GameModes::Scores_Kills() || RuleGate::Credit_Kills_Without_Killer())) {
		credited = GameModes::Kill_Credit_House();
		if (credited != NULL && House->Is_Ally(credited)) {
			credited = NULL;
		}
		if (credited != NULL && !TClass->IsDontScore) {
			credited->PointTotal += points;
		}
	}

	DontScoreTally::KillAccounting const accounting = DontScoreTally::Evaluate(TClass->IsDontScore);
	if (!TClass->IsInsignificant && accounting.RecordKillerTally) {
		Achievements_Note_Kill(this, source);
	}
	GameModes::Arena_Note_Kill(this, source);
	Horde::Note_Kill(House, source != NULL ? source->House : NULL, points);
	UnitChatter::Note_Kill(this, source);	// Presentation only: queues a voice reaction.

	switch ((RTTIType)RTTI) {
		case RTTI_BUILDING:
			{
				if (!TClass->IsInsignificant) {
					if (accounting.RecordVictimLoss && ((BuildingClass *)this)->WhoLastHurtMe != HOUSE_NONE) {
						House->BuildingsLost++;
					}

					if (accounting.RecordKillerTally) {
						if (source != NULL) {
							if (source->House->DestroyedBuildings != NULL) {
								source->House->DestroyedBuildings->Increment_Unit_Total(((BuildingClass*)this)->Class->HeapID);
							}
							int const victim = (int)Owner();
							if (victim >= 0 && victim < (int)ARRAY_SIZE(source->House->BuildingsKilled)) {
								source->House->BuildingsKilled[victim]++;
							}
						} else if (credited != NULL) {
							int const victim = (int)Owner();
							if (victim >= 0 && victim < (int)ARRAY_SIZE(credited->BuildingsKilled)) {
								credited->BuildingsKilled[victim]++;
							}
						}
					}

					/*
					**	If the map is displaying the multiplayer player names & their
					** # of kills, tell it to redraw.
					*/
					if (Map.Is_Player_Names()) {
						Map.Redraw_Radar(false);
					}
				}
			}
			break;

		case RTTI_AIRCRAFT:
			if (accounting.RecordKillerTally && source != NULL && source->House->DestroyedAircraft != NULL) {
				source->House->DestroyedAircraft->Increment_Unit_Total(((AircraftClass*)this)->Class->HeapID);
				total_recorded++;
			}
			//Fall through.....
		case RTTI_INFANTRY:
			if (accounting.RecordKillerTally && source != NULL && !total_recorded && source->House->DestroyedInfantry != NULL) {
				source->House->DestroyedInfantry->Increment_Unit_Total(((InfantryClass*)this)->Class->HeapID);
				total_recorded++;
			}
			//Fall through.....
		case RTTI_UNIT:
			if (accounting.RecordKillerTally && source != NULL && !total_recorded && source->House->DestroyedUnits != NULL) {
				source->House->DestroyedUnits->Increment_Unit_Total(((UnitClass*)this)->Class->HeapID);
				total_recorded++;
			}


			if (accounting.RecordVictimLoss) {
				House->UnitsLost++;
			}
			if (accounting.RecordKillerTally) {
				int const victim = (int)Owner();
				if (source != NULL) {
					if (victim >= 0 && victim < (int)ARRAY_SIZE(source->House->UnitsKilled)) {
						source->House->UnitsKilled[victim]++;
					}
				} else if (credited != NULL) {
					if (victim >= 0 && victim < (int)ARRAY_SIZE(credited->UnitsKilled)) {
						credited->UnitsKilled[victim]++;
					}
				}
			}

			/*
			**	If the map is displaying the multiplayer player names & their
			** # of kills, tell it to redraw.
			*/
			if (Map.Is_Player_Names()) {
				Map.Redraw_Radar(false);
			}
			break;

		default:
			break;
	}

	/*
	**	Since we lost an object, we lose the associated points as well.
	*/
	//House->PointTotal -= points;

	AIAttackControl::Note_Kill(this, source);	// The value a "new" computer's team destroyed or lost (stage 3, aiattackctl.h).
	AI_Log_Loss(this, source);	// Log only ([Benchmark] AIWatch): one LOST line per object a computer house loses (ailog.h).
}


/***********************************************************************************************
 * TechnoClass::Nearby_Location -- Radiates outward looking for clear cell nearby.             *
 *                                                                                             *
 *    This routine is used to find a nearby location from center of this object. It can lean   *
 *    toward finding a location closest to an optional object.                                 *
 *                                                                                             *
 * INPUT:   object   -- Optional object that the finding algorithm will try to find a close    *
 *                      spot to.                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the cell that is closest to this object.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/06/1995 JLB : Created.                                                                 *
 *   09/28/1995 JLB : Uses map scan function.                                                  *
 *=============================================================================================*/
Cell TechnoClass::Nearby_Location(TechnoClass const * techno) const
{
	SpeedType speed = TClass->Speed;
	if (speed == SPEED_WINGED) {
		speed = SPEED_TRACK;
	}

	Cell cell;
	if (techno != NULL) {
		cell = techno->Center_Coord().As_Cell();
	} else {
		cell = Center_Coord().As_Cell();
	}

	MZoneType mzone = TClass->MZone;
	int zone = mzone != MZONE_NONE ? Map.Get_Cell_Zone(cell, mzone, IsOnBridge) : -1;
	return(Map.Nearby_Location(cell, speed, zone, mzone, IsOnBridge));
}


/***********************************************************************************************
 * TechnoClass::Do_Uncloak -- Cause the stealth tank to uncloak.                               *
 *                                                                                             *
 *    This routine will start the stealth tank to uncloak.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Do_Uncloak(bool silent)
{
	CloakDelay = Rule->CloakDelay * TICKS_PER_MINUTE;

	if (Cloak == CLOAKED || Cloak == CLOAKING) {
		Cloak = UNCLOAKING;
		CloakingDevice.Set_Stage(Rule->CloakingStages - 1);
		CloakingDevice.Set_Rate(TClass->CloakingSpeed);
		CloakingDevice.Set_Step(-1);
		if (!silent) {
			Sound_Effect(TClass->UncloakSound != VOC_NONE ? TClass->UncloakSound : Rule->CloakSound, PositionCoord);
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Do_Cloak -- Start the object into cloaking stage.                              *
 *                                                                                             *
 *    This routine will start the object into its cloaking state.                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Do_Cloak(bool silent)
{
	if (Cloak == UNCLOAKED || Cloak == UNCLOAKING) {
		Detach_All(false);
		Cloak = CLOAKING;
		CloakingDevice.Set_Stage(0);
		CloakingDevice.Set_Rate(TClass->CloakingSpeed);
		CloakingDevice.Set_Step(1);
		if (!silent) {
			Sound_Effect(TClass->CloakSound != VOC_NONE ? TClass->CloakSound : Rule->CloakSound, PositionCoord);
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Do_Shimmer -- Causes this object to shimmer if it is cloaked.                  *
 *                                                                                             *
 *    This routine is called when this object should shimmer. If the object is cloaked, then   *
 *    a shimmering effect (partial decloak) occurs. For objects that are not cloaked, no       *
 *    effect occurs.                                                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Do_Shimmer(void)
{
	Do_Uncloak();
}


/***********************************************************************************************
 * TechnoClass::Visual_Character -- Determine the visual character of the object.              *
 *                                                                                             *
 *    This routine will determine how this object should be drawn. Typically, this is the      *
 *    unmodified visible state, but cloaked objects have a different character.                *
 *                                                                                             *
 * INPUT:   raw   -- Should the check be based on the unmodified cloak condition of the        *
 *                   object? If false, then an object owned by the player will never become    *
 *                   completely invisible.                                                     *
 *                                                                                             *
 * OUTPUT:  Returns with the visual character to use when displaying this object.              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/07/1995 JLB : Created.                                                                 *
 *   05/27/1996 JLB : Knows about invisible objects.                                           *
 *=============================================================================================*/
VisualType TechnoClass::Visual_Character(bool raw, HouseClass const * house) const
{
	if (raw && Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		// The answer for a house steers its objects, so it must be the same on every machine of a match.
		if (TClass->IsInvisible && house != NULL) return(house == House ? VISUAL_NORMAL : VISUAL_HIDDEN);
	} else {
		if (TClass->IsInvisible && IsOwnedByPlayer) return(VISUAL_NORMAL);
		if (TClass->IsInvisible && !IsOwnedByPlayer && !Debug_Map) return(VISUAL_HIDDEN);
	}

	// It is still drawn, as the ripple or the lump it lies under.
	if (raw && Wildlife::Is_Hidden(this)) {
		return(VISUAL_HIDDEN);
	}

	if (!raw && Cloak == CLOAKED && !Is_Cloak_Visible_To_Local_Player()) {
		return(VISUAL_HIDDEN);
	}
	if (raw && Cloak == CLOAKED && Is_Stealth_Hidden_From(house)) {
		return(VISUAL_HIDDEN);
	}

	if (Cloak == UNCLOAKED || Debug_Map || RTTI == RTTI_BUILDING) return(VISUAL_NORMAL);

	if (Cloak == CLOAKED) {
		if (raw && house != NULL && (Map[Get_Coord().As_Cell()].Is_Sensed(house->HeapID))) return(VISUAL_SHADOWY);
		if (!raw && Is_Cloak_Visible_To_Local_Player()) return(VISUAL_SHADOWY);
		return(VISUAL_HIDDEN);
	}

	int stage = CloakingDevice.Fetch_Stage();
	if (stage <= 0) {
		return(VISUAL_NORMAL);
	}

	stage = double(stage) / Rule->CloakingStages * 256;

	if (stage < 0x0040) return(VISUAL_INDISTINCT);
	if (stage < 0x0080) return(VISUAL_DARKEN);
	if (stage < 0x00C0) return(VISUAL_SHADOWY);
	if (!raw && Is_Cloak_Visible_To_Local_Player()) return(VISUAL_SHADOWY);
	if (stage < 0x00FF) return(VISUAL_RIPPLE);
	return(VISUAL_HIDDEN);
}


/// <summary>
/// May the local player see this object while it is cloaked?
/// The owner always may, as may a house under the player's control and a
/// faction the player treats as allied. An unallied house does not.
/// </summary>
bool TechnoClass::Is_Cloak_Visible_To_Local_Player(void) const
{
	if (Debug_Map || IsOwnedByPlayer || House == PlayerPtr) {
		return(true);
	}
	if (House != NULL && House->Is_Player_Control()) {
		return(true);
	}
	if (Session.ObiWan) {
		return(true);
	}
	if (PlayerPtr != NULL && House != NULL && PlayerPtr->Is_Ally(House)) {
		return(true);
	}
	/*
	**	Sensor coverage reveals a cloaked object to the player whose sensors cover
	**	its cell (a deployed Mobile Sensor Array, or a structure with sensors), as
	**	the original Visual_Character did with Is_Sensed_By_Player().
	*/
	if (Is_Sensed_By_Player()) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Is this object currently fading or hidden?
/// Capability alone does not count. A cloakable object that has been forced
/// back into view is visible and can be fired on until it hides again.
/// </summary>
bool TechnoClass::Is_Using_Stealth(void) const
{
	if (Cloak != UNCLOAKED) {
		return(true);
	}
	if (RTTI == RTTI_BUILDING && ((BuildingClass const *)this)->TranslucencyLevel != 0) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Would this object stay hidden from the given house?
/// The owning house always sees it. Sensor coverage and a house that treats
/// the owner as allied also see it. The house pointer must be the observer; a
/// null pointer is the object's own fade measurement and never hides.
/// </summary>
bool TechnoClass::Is_Stealth_Hidden_From(HouseClass const * house) const
{
	if (!Is_Using_Stealth() || house == NULL || house == House) {
		return(false);
	}
	if (Map[Center_Coord()].Is_Sensed(house->HeapID)) {
		return(false);
	}
	if (house->Is_Ally(House)) {
		return(false);
	}
	return(true);
}


/// <summary>
/// The civilian colour key of an object ID (civpaint.h). The IDs the rules drew (every type, the
/// houses and their super weapons) are kept sorted and gathered again when a scenario starts or a
/// game loads, which changes the lists' sizes or their members' IDs. Presentation only.
/// </summary>
static int Civilian_Colour_Key(int id)
{
	static std::vector<int> type_ids;
	static std::vector<int> house_ids;
	static std::vector<int> super_ids;
	static int seen[6] = {-1, -1, -1, -1, -1, -1};

	int const now[6] = {
		AbstractTypes.Count(),
		Houses.Count(),
		SuperWeapons.Count(),
		Houses.Count() > 0 ? Houses[0]->Fetch_ID() : -1,
		Houses.Count() > 0 ? Houses[Houses.Count() - 1]->Fetch_ID() : -1,
		SuperWeapons.Count() > 0 ? SuperWeapons[SuperWeapons.Count() - 1]->Fetch_ID() : -1
	};
	if (!std::equal(now, now + 6, seen)) {
		std::copy(now, now + 6, seen);
		type_ids.clear();
		house_ids.clear();
		super_ids.clear();
		for (int i = 0; i < AbstractTypes.Count(); i++) {
			int const tid = AbstractTypes[i]->Fetch_ID();
			if (tid > 0) type_ids.push_back(tid);
		}
		for (int i = 0; i < Houses.Count(); i++) {
			house_ids.push_back(Houses[i]->Fetch_ID());
		}
		for (int i = 0; i < SuperWeapons.Count(); i++) {
			super_ids.push_back(SuperWeapons[i]->Fetch_ID());
		}
		std::sort(type_ids.begin(), type_ids.end());
		std::sort(house_ids.begin(), house_ids.end());
		std::sort(super_ids.begin(), super_ids.end());
		DebugString("CivilianPaint: %d type IDs, %d houses, %d super weapons\n", (int)type_ids.size(), (int)house_ids.size(), (int)super_ids.size());
	}
	return(CivilianPaint::Colour_Key(id, CivilianPaint::Count_Below(type_ids, id), CivilianPaint::Count_Below(house_ids, id), CivilianPaint::Count_Below(super_ids, id)));
}


/// <summary>
/// Fetches the converter this object should be drawn through.
/// Terrain-palette structures use the cell's ground drawer. Everything else
/// uses the house color remapped through the cell's lighting tint.
/// </summary>
ConvertClass * TechnoClass::Object_Converter(void) const
{
	if (RTTI == RTTI_BUILDING && ((BuildingClass const *)this)->Class->IsTerrainPalette) {
		CellClass * cptr = Get_Cell_Ptr();
		if (cptr->Drawer == NULL) {
			cptr->Init_Drawer();
		}
		if (GpuSprite_Light_Frame()) {
			LightConvertClass * base_drawer = NULL;
			int base_b, base_tb, base_ab, base_r, base_g, base_bl;
			cptr->Pick_Gpu_Base_Drawer(base_drawer, base_b, base_tb, base_ab, base_r, base_g, base_bl);
			if (base_drawer != NULL) {
				return(((BuildingClass const *)this)->Class->Ground_Drawer(base_drawer));
			}
		}
		if (cptr->Drawer != NULL) {
			return(((BuildingClass const *)this)->Class->Ground_Drawer(cptr->Drawer));
		}
	}

	ColorScheme * scheme = NULL;
	HouseClass const * viewer = NULL;
	if (RTTI == RTTI_INFANTRY && ((InfantryClass const *)this)->Is_Disguise_Shown()) {
		viewer = Disguise_Viewer_House();
	}
	if (viewer != NULL) {
		scheme = ColorSchemes[viewer->Scheme];
	} else if (House != NULL) {
		int schemeindex = House->Scheme;

		/*
		**	Unarmed civilian vehicles each get their own paint job rather than the neutral house
		**	grey/white. The list is a spread of well separated hues, and the stride through it is
		**	coprime with its length so that units created one after another never land on
		**	neighbouring colours. Only unarmed civilians are painted (see CivilianPaint).
		*/
			CivilianPaint::Keys paint;
			paint.Passive_House = House->Class->IsMultiplayPassive;
			paint.Infantry = (RTTI == RTTI_INFANTRY);
			paint.Unit = (RTTI == RTTI_UNIT);
			paint.Armed = Is_Weapon_Equipped();
			if (paint.Infantry) paint.Civilian_Infantry = ((InfantryClass const *)this)->Class->IsCivilian;
			if (paint.Unit) paint.Civilian_Vehicle = ((UnitClass const *)this)->Class->IsCommandeerable || ((UnitClass const *)this)->Class->IsTrain;
			if (CivilianPaint::Gets_Own_Colour(paint)) {
			// By name: Color_Schemes builds a flat (unlit) and a lit scheme per [Colors] entry, so a [Colors] position is not an index.
			static char const * const civ_names[11] = {"Red", "Cyan", "Gold", "LightPurple", "Green", "LightOrange", "Blue", "LightLime", "Grey", "Teal", "Peach"};
			static int civ_colors[11];
			static int civ_count = -1;
			static ColorScheme const * civ_first = NULL;
			if (civ_count != ColorSchemes.Count() || (civ_count > 0 && civ_first != ColorSchemes[0])) {
				civ_count = ColorSchemes.Count();
				civ_first = (civ_count > 0) ? ColorSchemes[0] : NULL;
				for (int c = 0; c < 11; c++) {
					civ_colors[c] = Fetch_Scheme_Index_By_Name(civ_names[c], NUM_INTENSITY_LEVELS);
				}
			}
			/*
			**	Every car of a train is painted like its locomotive, so the colour comes from the head of
			**	the chain (the car that nothing else is following).
			*/
			UnitClass const * head = NULL;
			if (RTTI == RTTI_UNIT && ((UnitClass *)this)->Class->IsTrain) {
				head = (UnitClass const *)this;
				for (int hops = 0; hops < Units.Count(); hops++) {
					UnitClass * prev = NULL;
					for (int i = 0; i < Units.Count(); i++) {
						if (Units[i]->FollowingMe == head) {
							prev = Units[i];
							break;
						}
					}
					if (prev == NULL) break;
					head = prev;
				}
			}
			int pick = civ_colors[CivilianPaint::Colour_Slot(Civilian_Colour_Key(head != NULL ? head->Fetch_ID() : Fetch_ID()))];
			if (pick >= 0 && pick < ColorSchemes.Count()) {
				schemeindex = pick;
			}
		}
		scheme = ColorSchemes[schemeindex];
	}
	if (scheme == NULL) {
		return(NULL);
	}

	CellClass * cell = Get_Cell_Ptr();
	int r_tint, g_tint, b_tint;
	cell->Display_Tint(r_tint, g_tint, b_tint);
	return(scheme->Converter_For_Tint(r_tint, g_tint, b_tint));
}


/// <summary>
/// Is this object under a bridge?
/// An object counts as under a bridge when its own cell is covered, or when it stands close
/// enough alongside one that the deck still passes over it. This routine feeds the draw
/// depth calculation, so that the object sorts beneath the deck. An object riding the
/// bridge itself never counts.
/// </summary>
/// <returns>bool; Is the object under a bridge?</returns>
bool TechnoClass::Is_Z_Fudge_Bridge(void) const
{
	Cell cell = Get_Cell();
	CellClass * cptr = &Map[cell];

	if (cptr != NULL && !IsOnBridge && !TClass->IsTrain) {
		CellClass * south = &Map[Adjacent_Cell(cell, FACING_S)];
		CellClass * north = &Map[Adjacent_Cell(cell, FACING_N)];
		CellClass * east = &Map[Adjacent_Cell(cell, FACING_E)];
		CellClass * west = &Map[Adjacent_Cell(cell, FACING_W)];

		if (cptr->IsUnderBridge ||
			(south != NULL && south->IsUnderBridge && south->IsBridgeEastWest) ||
			(west != NULL && west->IsUnderBridge && !west->IsBridgeEastWest) ||
			(east != NULL && east->IsUnderBridge && !east->IsBridgeEastWest) ||
			(north != NULL && north->IsUnderBridge && north->IsBridgeEastWest)) {

			return(true);
		}
	}

	return(false);
}


/// <summary>
/// Was this object under a bridge?
/// This is the previous frame companion to Is_Z_Fudge_Bridge, and the bridge column depth
/// fudge consults the two together. An object riding the bridge itself never counts.
/// </summary>
/// <returns>bool; Was the object under a bridge?</returns>
bool TechnoClass::Was_Z_Fudge_Bridge(void) const
{
	Cell cell = Get_Cell();
	CellClass * cptr = &Map[cell];

	if (cptr != NULL && !IsOnBridge && !TClass->IsTrain) {
		CellClass * south = &Map[Adjacent_Cell(cell, FACING_S)];
		CellClass * north = &Map[Adjacent_Cell(cell, FACING_N)];
		CellClass * east = &Map[Adjacent_Cell(cell, FACING_E)];
		CellClass * west = &Map[Adjacent_Cell(cell, FACING_W)];

		if (cptr->WasUnderBridge ||
			(south != NULL && south->WasUnderBridge && south->IsBridgeEastWest) ||
			(west != NULL && west->WasUnderBridge && !west->IsBridgeEastWest) ||
			(east != NULL && east->WasUnderBridge && !east->IsBridgeEastWest) ||
			(north != NULL && north->WasUnderBridge && north->IsBridgeEastWest)) {

			return(true);
		}
	}

	return(false);
}


/// <summary>
/// Determines how far a bridge column should bias this object's depth.
/// This routine feeds the draw depth calculation for an object that is, or has just been,
/// under a bridge, so that it sorts behind the support columns rather than in front of
/// them.
/// </summary>
/// <returns>Returns with the column fudge strength, or zero if no column is in the way.</returns>
int TechnoClass::Get_Z_Fudge_Column(void) const
{
	Cell cell = Get_Cell();
	int fudge = 0;
	CellClass * cptr = &Map[cell];

	if (cptr != NULL && (Is_Z_Fudge_Bridge() || Was_Z_Fudge_Bridge())) {
		CellClass * south = &Map[Adjacent_Cell(cell, FACING_S)];
		CellClass * east = &Map[Adjacent_Cell(cell, FACING_E)];
		CellClass * south_east = &Map[Adjacent_Cell(cell, FACING_SE)];

		if (south != NULL && east != NULL && south_east != NULL) {
			auto const is_narrow_pier = [](CellClass const & at) {
				NarrowHigh::PieceType const piece = NarrowHigh::Piece(at);
				return(piece == NarrowHigh::PIECE_PIER_EW || piece == NarrowHigh::PIECE_PIER_NS);
			};
			if (is_narrow_pier(*south) || is_narrow_pier(*east)) {
				fudge = 1;
			}
			if (is_narrow_pier(*south_east)) {
				fudge++;
			}
			if (south->ITType != TILE_NONE && south->ITType != ISOTILE_NONE_LEGACY) {
				int tile = south->ITType - IsometricTileTypeClass::BridgeSet + 1;
				if (tile >= 7 && tile <= BRIDGE_COUNT) {
					fudge = 1;
				}
			}
			if (east->ITType != TILE_NONE && east->ITType != ISOTILE_NONE_LEGACY) {
				int tile = east->ITType - IsometricTileTypeClass::BridgeSet + 1;
				if (tile >= 7 && tile <= BRIDGE_COUNT) {
					fudge = 1;
				}
			}
			if (south_east->ITType != TILE_NONE && south_east->ITType != ISOTILE_NONE_LEGACY) {
				int tile = south_east->ITType - IsometricTileTypeClass::BridgeSet + 1;
				if (tile >= 7 && tile <= BRIDGE_COUNT) {
					fudge++;
				}
			}
		}
	}

	return(fudge);
}


/// <summary>
/// Determines whether a tunnel mouth should bias this object's depth.
/// This routine feeds the draw depth calculation, so that an object standing at a tunnel
/// entrance sorts behind the tunnel art instead of in front of it. An object riding a
/// bridge is never fudged this way.
/// </summary>
/// <returns>Returns with one when the tunnel fudge applies, otherwise zero.</returns>
int TechnoClass::Get_Z_Fudge_Tunnel(void) const
{
	int fudge = 0;
	Cell cell = PositionCell;

	if (!IsOnBridge && Map.Is_Valid(cell)) {
		CellClass const * own = &Map[cell];
		auto is_tunnel_attr = [own_h = own->Height](Cell const & c, bool & is_tuntop) -> bool {
			is_tuntop = false;
			if (!Map.Is_Valid(c)) {
				return false;
			}
			CellClass const & cc = Map[c];
			// Never push a plateau unit standing above the tunnel behind the tunnel roof.
			if (own_h >= cc.Height + 2) {
				return false;
			}
			if (cc.Has_Tunnel() || cc.Land_Type() == LAND_TUNNEL) {
				return true;
			}
			if (cc.IsAnimAttached && cc.ITType != ISOTILE_NONE && int(cc.ITType) >= 0 && int(cc.ITType) < IsometricTileTypes.Count()) {
				IsometricTileTypeClass const * it = IsometricTileTypes[cc.ITType];
				if (it != NULL && it->Anim != ANIM_NONE && int(it->Anim) < AnimTypes.Count()) {
					AnimTypeClass const * at = AnimTypes[it->Anim];
					if (at != NULL && TunnelRoof::Is_Roof(at->Name())) {
						is_tuntop = true;
						return true;
					}
				}
			}
			return false;
		};

		// Isometric tunnel axes: screen-NE (0,-1) [FACING_N / DIR_N] and screen-NW (-1,0) [FACING_W / DIR_W].
		static Cell const _axes[2] = { Cell(0, -1), Cell(-1, 0) };
		Cell tuncell = CELL_NONE;
		bool tuntop = false;
		if (is_tunnel_attr(cell, tuntop)) {
			tuncell = cell;
		} else if (is_tunnel_attr(cell + _axes[0], tuntop)) {
			tuncell = cell + _axes[0];
		} else if (is_tunnel_attr(cell + _axes[1], tuntop)) {
			tuncell = cell + _axes[1];
		}

		if (tuncell != CELL_NONE) {
			CellClass const & tunnel = Map[tuncell];
			if (tuntop) {
				fudge = 1;
			} else if (IsometricTileTypeClass::Further_Set(tunnel.ITType) >= 0 && IsometricTileTypeClass::Tunnel_At(tunnel.ITType).Is_Floor()) {
				// A mouth of the further sets may have one lane. Only those that are seen from the front have a roof.
				fudge = TunnelSet::Shape::Is_Open_To_View(IsometricTileTypeClass::Tunnel_At(tunnel.ITType).Piece) ? 1 : 0;
			} else {
				static Cell const _mouth_siblings[4] = { Cell(0, -1), Cell(0, 1), Cell(-1, 0), Cell(1, 0) };
				for (Cell const & step : _mouth_siblings) {
					bool dummy = false;
					if (is_tunnel_attr(tuncell + step, dummy)) {
						fudge = 1;
						break;
					}
				}
				if (fudge == 0) {
					for (Cell const & step : _axes) {
						bool dummy = false;
						if (is_tunnel_attr(tuncell + step + step, dummy)) {
							fudge = 1;
							break;
						}
					}
				}
			}
		}
	}

	return(fudge);
}


/// <summary>
/// Determines how far a cliff should bias this object's depth.
/// This routine feeds the draw depth calculation, so that an object standing at the foot of
/// a cliff sorts behind it rather than through it. An object riding a bridge is never
/// fudged this way.
/// </summary>
/// <returns>Returns with the cliff fudge strength, or zero if no cliff is in the way.</returns>
int TechnoClass::Get_Z_Fudge_Cliff(void) const
{
	int fudge = 0;
	Cell cell = Get_Cell();
	if (!IsOnBridge && Map.Is_Valid(cell)) {
		CellClass const * cptr = &Map[cell];
		if (cptr->Ramp != 0) {
			return(0);
		}
		// Only check straight screen-south (+1,+1, FACING_SE) where CliffBackImpassability overhangs low ground,
		// skipping ramp cells so units climbing beside a cliff never sink into their own ramp tile.
		Cell const c1 = cell + Cell(1, 1);
		if (Map.Is_Valid(c1) && Map[c1].Ramp == 0) {
			if (Map[c1].Height - cptr->Height >= 4) {
				fudge = 2;
			} else {
				Cell const c2 = c1 + Cell(1, 1);
				if (Map.Is_Valid(c2) && Map[c2].Ramp == 0 && Map[c2].Height - cptr->Height >= 4) {
					fudge = 1;
				}
			}
		}
	}

	return(fudge);
}


/// <summary>
/// Fetches this object's draw depth adjustment.
/// This routine biases the object's depth so that it sorts sensibly against whatever it is
/// standing on or next to -- a harvester backed into a refinery, a vehicle on or beside a
/// ramp, a rock or a tall tile in the way. FootClass::Get_Z_Adjust combines this with the
/// locomotor's own bias and with any bridge, tunnel or cliff fudge that applies.
/// </summary>
/// <returns>Returns with the amount to bias this object's depth by when it is drawn.</returns>
int TechnoClass::Get_Z_Adjust(void) const
{
	static int _techno_zadj_ramp1 = -1;
	static int _techno_zadj_ramp2 = -1;
	static int _techno_zadj_rock = 3;

	CellClass *cptrs[3];
	int width;
	int height;

	int z = -TacticalMap->Z_Lepton_To_Pixel(Get_Height()) + RenderInterp::DrawZAdjust;
	int zadjust2 = z;
	int zadjust = z;
	Cell cell = PositionCell;
	CellClass *cptr = &Map[cell];
	UnitClass *unit = (UnitClass *)this;

	if (unit->RTTI == RTTI_UNIT) {
		if (unit->IsTethered) {
			BuildingClass *building = (BuildingClass *)unit->Contact_With_Whom();
			if (building->RTTI == RTTI_BUILDING && building->Mission == MISSION_UNLOAD) {
				return(zadjust2 - 3);
			}
		}
		if (unit->Class->IsToHarvest) {
			BuildingClass *building = Get_Cell_Ptr()->Cell_Building();
			// The bay of a refinery's picture is one flat card, that of its model is not.
			if (building != NULL && building->Class->IsRefinery && !Building3D::Stands_In(*building)) {
				return(zadjust2 - 14);
			}
		}
	}

	if (cptr->Ramp) {
		CellClass *cell_s = &Map[Adjacent_Cell(cell, FACING_S)];
		CellClass *cell_e = &Map[Adjacent_Cell(cell, FACING_E)];
		CellClass *cell_se = &Map[Adjacent_Cell(cell, FACING_SE)];

		if (cell_s != NULL && cell_e != NULL && cell_se != NULL) {

			if (cell_s->Overlay != OVERLAY_NONE) {
				if (OverlayTypes[cell_s->Overlay]->IsARock) {
					return(_techno_zadj_rock + zadjust2 - 1);
				}
			}
			else if (cell_e->Overlay != OVERLAY_NONE) {
				if (OverlayTypes[cell_e->Overlay]->IsARock) {
					return(_techno_zadj_rock + zadjust2 - 1);
				}
			}
			else if (cell_se->Overlay != OVERLAY_NONE) {
				if (OverlayTypes[cell_se->Overlay]->IsARock) {
					return(_techno_zadj_rock + zadjust2 - 1);
				}
			}
		}
	}

	CellClass *ahead_right = &Map[Adjacent_Cell(cell, Facing_Add(PrimaryFacing.Current().As_Dir8(), FACING_45))];
	CellClass *ahead_left = &Map[Adjacent_Cell(cell, Facing_Sub(PrimaryFacing.Current().As_Dir8(), FACING_45))];

	CellClass *ahead = &Map[Adjacent_Cell(cell, Facing_Add(PrimaryFacing.Current().As_Dir8(), FACING_0))];
	CellClass *behind = &Map[Adjacent_Cell(cell, Facing_Sub(PrimaryFacing.Current().As_Dir8(), FACING_180))];

	CellClass *behind_right = &Map[Adjacent_Cell(cell, Facing_Add(PrimaryFacing.Current().As_Dir8(), FACING_135))];
	CellClass *behind_left = &Map[Adjacent_Cell(cell, Facing_Sub(PrimaryFacing.Current().As_Dir8(), FACING_135))];

	if (ahead_right != NULL && ahead_left != NULL && ahead != NULL) {

		if (ahead_right->Ramp == 0 && ahead_left->Ramp == 0 && ahead->Ramp == 0) {

			if (behind != NULL && behind_right != NULL && behind_left != NULL) {

				if (behind->Ramp == 0 && behind_right->Ramp == 0 && behind_left->Ramp == 0) {

					if ( cptr->Ramp )
					{
						return(zadjust + _techno_zadj_ramp1);
					}

					if (PrimaryFacing.Current().As_Dir8() == FACING_W || PrimaryFacing.Current().As_Dir8() == FACING_N) {
						cptrs[0] = behind;
						cptrs[1] = behind_right;
						cptrs[2] = behind_left;
					}
					else if (PrimaryFacing.Current().As_Dir8() == FACING_S || PrimaryFacing.Current().As_Dir8() == FACING_E) {
						cptrs[0] = ahead_right;
						cptrs[1] = ahead_left;
						cptrs[2] = ahead;
					} else {
						return(zadjust - 1);
					}

					if (!cptr->IsOvershadowed) {
						for (int i = 0; i < ARRAY_SIZE(cptrs); i++) {
							if (cptrs[i]->IsOvershadowed) {
								return(zadjust - 1);
							}
						}

						for (int j = 0; j < ARRAY_SIZE(cptrs); j++) {
							IsometricTileType ittype = cptrs[j]->ITType;

							int subtile;
							IsometricTileTypeClass *iptr;

							if (ittype == ISOTILE_NONE || ittype == ISOTILE_NONE_LEGACY) {
								subtile = 0;
								iptr = IsometricTileTypes[TILE_CLEAR];
							} else {
								iptr = IsometricTileTypes[ittype];
								subtile = cptrs[j]->SubTile;
							}

							iptr->Get_Tile_Pixel_Dimensions(subtile, width, height);
							if (height > 36) {
								return(zadjust - 2);
							}
						}
					}
					//return zadjust - 1;
				} else {
					return(_techno_zadj_ramp2 + zadjust);
				}
			}
		} else {
			return(_techno_zadj_ramp2 + zadjust);
		}
	}

	return(zadjust - 1);

	#if 0
	index = 0;
	for ( i = cptrs; ; ++i )
	{
		ittype = (*i)->ITType;
		if ( ittype == ISOTILE_NONE || ittype == TILE_UNKNOWN_BRIDGE_INDEX )
		{
			subtile = 0;
			iptr = IsometricTileTypes.Vector[TILE_CLEAR];
		}
		else
		{
			iptr = IsometricTileTypes.Vector[ittype];
			subtile = (*i)->SubTile;
		}
		IsometricTileTypeClass::Get_Tile_Pixel_Dimensions(iptr, subtile, &width, &height);
		if ( height > 36 )
		{
			break;
		}
		if ( ++index >= 3 )
		{
			return(zadjust - 1);
		}
	}
	#endif
	return(zadjust - 2);
}


// Sets the quad that draws a leaping sprite vehicle's frame lower or taller about its feet (leapfx.h); true when one is
// set, for the caller to clear.
static bool Bend_Leaper(TechnoClass const * techno, ShapeSet const * shapefile, int shapenum)
{
	if (techno->RTTI != RTTI_UNIT || !GpuSprite_Skip_Cpu || LogicalSurface != CompositeSurface) {
		return(false);
	}
	float const height = LeapFX::Sprite_Height(*static_cast<UnitClass const *>(techno));
	Rect const image = shapefile->Get_Rect(shapenum);
	if (std::fabs(height - 1.0f) < 0.004f || image.Width <= 0 || image.Height <= 0) {
		return(false);
	}
	float const w = static_cast<float>(image.Width);
	float const h = static_cast<float>(image.Height);
	float const top = h * (1.0f - height);
	float const screen[8] = { 0.0f, top, w, top, w, h, 0.0f, h };
	float const local[8] = { 0.0f, 0.0f, w, 0.0f, w, h, 0.0f, h };
	GpuSprite_Set_Warp(screen, local);
	return(true);
}


/***********************************************************************************************
 * TechnoClass::Techno_Draw_Object -- General purpose draw object routine.                     *
 *                                                                                             *
 *    This routine is used to draw the object. It will handle any remapping or cloaking        *
 *    effects required. This logic is isolated here since all techno object share the same     *
 *    render logic when it comes to remapping and cloaking.                                    *
 *                                                                                             *
 * INPUT:   shapefile   -- Pointer to the shape file that the shape will be drawn from.        *
 *                                                                                             *
 *          shapenum    -- The shape number of the object in the file to use.                  *
 *                                                                                             *
 *          x,y         -- Center pixel coordinate to use for rendering this object.           *
 *                                                                                             *
 *          window      -- The clipping window to use when rendering.                          *
 *                                                                                             *
 *          rotation    -- The rotation of the object.                                         *
 *                                                                                             *
 *          scale       -- The scaling factor to use (24.8 fixed point).                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1995 JLB : Created.                                                                 *
 *   01/11/1996 JLB : Added rotation and scaling.                                              *
 *=============================================================================================*/
static void Gpu_Cloak_Tag_Shape(TechnoClass const * tech, Rect const & rect, Point2D const & drawpoint, ShapeSet const * shapefile);

void TechnoClass::Techno_Draw_Object(ShapeSet const * shapefile, int shapenum, Point2D const & xdrawpoint, Rect const & rect, Dir256 rotation, int scale, int xzadjust, ZGradientType zgrad, bool zwrite, int brightness, ShapeSet const * zshapefile, int zshapenum, Point2D zoff, ShapeFlags_Type negflags, ShapeFlags_Type addflags) const
{
	if (shapefile != NULL) {
		bool shadow = DrawShapeShadows;
		VisualType visual = Visual_Character();

		ShapeFlags_Type flags = SHAPE_NORMAL;
		if (negflags == SHAPE_NORMAL) {
			bool visible = false;
			bool shadowy = true;
			switch (visual) {
				case VISUAL_DARKEN:
				case VISUAL_SHADOWY:
					visible = true;
					shadowy = false;
					break;

				case VISUAL_HIDDEN:
					return;

				case VISUAL_RIPPLE:
					visible = true;
					if (CloakingDevice.Fetch_Stage()) {
						shadowy = false;
					}
					break;

				case VISUAL_INDISTINCT:
					visible = true;
					break;
			}
			if (visible) {
				if (shadowy) {
					flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT25);
				} else {
					flags = ShapeFlags_Type(flags|SHAPE_TRANSLUCENT50);
				}
			}
		}

		ConvertClass * converter;
		if (RTTI == RTTI_BUILDING && ((BuildingClass *)this)->Class->IsTerrainPalette) {
			converter = Object_Converter();
			if (converter == NULL) return;
			brightness = Get_Cell_Ptr()->Display_Object_Brightness();
		} else if (RTTI == RTTI_UNIT && ((UnitClass const *)this)->IsCompositingToEightBitSurface) {
			converter = EightBitDrawer;
		} else {
			converter = Object_Converter();
			if (converter == NULL) return;
		}

		Point2D drawpoint = xdrawpoint;
		int zadjust = xzadjust;
		int idle_lift = 0;

		// An animal's shadow comes from its own frames; an original creature's only with a true-colour picture of both.
		bool const sidecar_off = RTTI == RTTI_INFANTRY && (((InfantryClass const *)this)->Sidecar_Flags(shapefile) & SHAPE_NO_TC32) != 0;
		bool const own_shadow = TClass->HabitatTerms.IsLocked || (!sidecar_off && WildLight::Is_Original(*this) && Tc32_Will_Draw(converter, shapefile, shapenum, false)
			&& Tc32_Will_Draw(converter, shapefile, shapenum + shapefile->Get_Count() / 2, true));

		switch ((RTTIType)RTTI) {
			case RTTI_UNIT:
				if (((UnitClass *)this)->Class->IsSmallVisceroid || ((UnitClass *)this)->Class->IsLargeVisceroid) {
					shadow = shadow && own_shadow;
				}
				if (HeightAGL == 0) {
					zadjust += Get_Z_Adjust();
				} else {
					zadjust += -TacticalMap->Z_Lepton_To_Pixel(Height) + RenderInterp::DrawZAdjust;
				}
				break;

			case RTTI_AIRCRAFT:
				drawpoint.Y -= TacticalMap->Z_Lepton_To_Pixel(Height);
				zadjust += -TacticalMap->Z_Lepton_To_Pixel(Height) + RenderInterp::DrawZAdjust;
				break;

			case RTTI_INFANTRY:
				if (HeightAGL == 0) {
					zadjust += Get_Z_Adjust();
					idle_lift = IdleAnim::Infantry_Draw_Lift(*(InfantryClass const *)this);
				} else {
					zadjust += -TacticalMap->Z_Lepton_To_Pixel(Height) + RenderInterp::DrawZAdjust;
					shadow = false;
				}
				break;
		}

		if (zgrad != ZGRAD_NONE) flags = ShapeFlags_Type(flags|SHAPE_ZGRAD);
		if (zwrite) flags = ShapeFlags_Type(flags|SHAPE_ZWRITE);
		flags = ShapeFlags_Type(flags|SHAPE_ALPHA);

		if (RTTI == RTTI_UNIT && ((UnitClass const *)this)->IsCompositingToEightBitSurface) {
			flags = ShapeFlags_Type(flags|SHAPE_NOTRANS);
			shadow = false;
		}

		flags = ShapeFlags_Type((flags & ~negflags) | addflags);

		if (RTTI == RTTI_INFANTRY) {
			flags = ShapeFlags_Type(flags | ((InfantryClass const *)this)->Sidecar_Flags(shapefile));
		}

		if (RTTI == RTTI_UNIT && ((UnitClass const *)this)->IsCompositingToEightBitSurface) {
			Rect shaperect = shapefile->Get_Rect(shapenum);
			Rect drawrect;
			drawrect.X = shaperect.X + drawpoint.X - shapefile->Get_Width() / 2;
			drawrect.Y = shaperect.Y + drawpoint.Y - shapefile->Get_Height() / 2;
			drawrect.Width = shaperect.Width;
			drawrect.Height = shaperect.Height;
			UnitCompositeDirtyRect = Union(UnitCompositeDirtyRect, drawrect);
		}

		brightness = Apparent_Brightness(brightness);

		bool const proj_infantry_shadow = (RTTI == RTTI_INFANTRY && HeightAGL == 0 && (!own_shadow || TClass->HabitatTerms.IsLocked) && GpuSprite_Skip_Cpu
			&& GpuSprite_Ui_Depth == 0);
		// A sheet with its own shadows: the body picture stood on edge is wrong for a man lying down, and a muzzle flash throws one.
		bool const sheet_shadow = (RTTI == RTTI_INFANTRY && ((InfantryClass const *)this)->Has_Own_Shadows(shapefile));
		auto draw_shadow = [&](Point2D shadow_point, ShapeFlags_Type shadow_flags) {
			int shadow_zadjust = -2 - TacticalMap->Z_Lepton_To_Pixel(Height) + RenderInterp::DrawZAdjust;
			// A floating animal is drawn at its height; its shadow stays on the ground.
			if (RTTI == RTTI_UNIT && HeightAGL > 0 && own_shadow) {
				shadow_point.Y += TacticalMap->Z_Lepton_To_Pixel(HeightAGL);
				shadow_zadjust += TacticalMap->Z_Lepton_To_Pixel(HeightAGL);
			}
			if (proj_infantry_shadow && !IsOnBridge) {
				Cell const c = Get_Cell();
				if (Map.In_Radar(c)) {
					bool has_ramp = (Map[c].Ramp != 0);
					if (!has_ramp) {
						FacingType const dirs[3] = { FACING_E, FACING_NE, FACING_N };
						for (FacingType d : dirs) {
							Cell const nc = ::Adjacent_Cell(c, d);
							if (Map.In_Radar(nc) && Map[nc].Ramp != 0) {
								has_ramp = true;
								break;
							}
						}
					}
					if (has_ramp) {
						shadow_zadjust -= 12;	// 1 elevation level of ramp headroom so shadows drape uphill along (+0.96, -0.28).
					}
				}
			}
			// Only under a carrier: a unit dropped off by a scripted transport can keep the flag on the map.
			if (IsInTransport && IsInLimbo) {
				shadow_point.Y -= 14;
			}
			ProjectedShadowScope proj_scope(shapefile, shapenum, proj_infantry_shadow && !sheet_shadow);
			GpuSprite_Set_Alpha_Shadow(own_shadow);
			Draw_Shape(*LogicalSurface, *converter, shapefile, shapenum + shapefile->Get_Count() / 2, shadow_point, rect, ShapeFlags_Type(shadow_flags|SHAPE_DARKEN|SHAPE_CENTER|SHAPE_WIN_REL), NULL, shadow_zadjust - 2);
			GpuSprite_Set_Alpha_Shadow(false);
		};
		// An animal's shadow lies under its body as well, not over it.
		bool const shadow_first = proj_infantry_shadow || own_shadow || sheet_shadow;

		WildLight::Begin_Body(*this);
		switch (visual) {
			case VISUAL_NORMAL:
				// Modern HD infantry shadows are anchored at the boots and drawn before the body so the body sits cleanly on top.
				if (shadow && shadow_first) {
					draw_shadow(drawpoint, flags);
				}
				// The idle weight shift raises the body and leaves the shadow, drawn below, in place.
				{
					bool const bent = Bend_Leaper(this, shapefile, shapenum) || InfantryPhysicsFX::Apply_Live_Warp(this, shapefile, shapenum);
					Draw_Shape(*LogicalSurface, *converter, shapefile, shapenum, Point2D(drawpoint.X, drawpoint.Y - idle_lift), rect, ShapeFlags_Type(flags|SHAPE_CENTER|SHAPE_WIN_REL), NULL, zadjust - 2, zgrad, brightness, zshapefile, zshapenum, zoff);
					if (bent) {
						GpuSprite_Clear_Warp();
					}
				}
				if (shadow && !shadow_first) {
					draw_shadow(drawpoint, flags);
				}
				break;

			case VISUAL_INDISTINCT:
				if (DrawShapeShadows && shadow_first) {
					draw_shadow(drawpoint, ShapeFlags_Type(flags & ~SHAPE_TRANSLUCENT75));
				}
				Draw_Shape(*LogicalSurface, *converter, shapefile, shapenum, drawpoint, rect, ShapeFlags_Type(flags|SHAPE_CENTER|SHAPE_WIN_REL), NULL, zadjust - 2, zgrad, brightness, zshapefile, zshapenum, zoff);
				Gpu_Cloak_Tag_Shape(this, rect, drawpoint, shapefile);
				if (DrawShapeShadows && !shadow_first) {
					draw_shadow(drawpoint, ShapeFlags_Type(flags & ~SHAPE_TRANSLUCENT75));
				}
				break;

			case VISUAL_DARKEN:
			case VISUAL_RIPPLE:
				Draw_Shape(*LogicalSurface, *converter, shapefile, shapenum, drawpoint, rect, ShapeFlags_Type(flags|SHAPE_CENTER|SHAPE_WIN_REL), NULL, zadjust - 2, zgrad, brightness, zshapefile, zshapenum, zoff);
				Gpu_Cloak_Tag_Shape(this, rect, drawpoint, shapefile);
				break;

			case VISUAL_SHADOWY:
				Draw_Shape(*LogicalSurface, *converter, shapefile, shapenum, drawpoint, rect, ShapeFlags_Type(flags|SHAPE_CENTER|SHAPE_WIN_REL), NULL, zadjust - 2, zgrad, brightness, zshapefile, zshapenum, zoff);
				Gpu_Cloak_Tag_Shape(this, rect, drawpoint, shapefile);
				break;
		}
		WildLight::End_Body();
	}
}


static void Draw_Optical_Camouflage_If_Visible(TechnoClass const * tech, Rect const & cliprect, Point2D const & point, Rect const & bounds)
{
	if (tech->Cloak == UNCLOAKED) {
		return;
	}
	// GPU world view: a building's stealth is drawn as one silhouette by its group (cloak.h
	// Gpu_Building_Group_Begin), never per image. View off: unchanged.
	if (GpuSprite_Skip_Cpu && tech->RTTI == RTTI_BUILDING) {
		return;
	}
	if (!tech->Is_Cloak_Visible_To_Local_Player()) {
		if (tech->Visual_Character() == VISUAL_HIDDEN || Map.Is_Shrouded_Apparent(tech->PositionCoord) || Map.Is_Fogged_Apparent(tech->PositionCoord)) {
			return;
		}
	}
	OpticalCamouflageParams camo_params = StealthEngineClass::Evaluate_Camouflage(tech, PlayerPtr);
	StealthEngineClass::Render_Optical_Camouflage(*LogicalSurface, cliprect, point, bounds, camo_params);
}


/*
 * Stealth shader for shape-drawn objects (cloaked infantry and the like) in the GPU world view
 * (docs/gpu_water_stealth.md section 2): the frame just drawn is handed to the same visibility
 * tests and silhouette refraction as voxel units. Only on frames the GPU draws the world, so
 * normal play and compare frames are unchanged.
 */
static void Gpu_Cloak_Tag_Shape(TechnoClass const * tech, Rect const & rect, Point2D const & drawpoint, ShapeSet const * shapefile)
{
	if (!GpuSprite_Skip_Cpu || tech == NULL || shapefile == NULL || tech->Cloak == UNCLOAKED || !GpuPost_Fx_Scene_Recording()) {
		return;
	}
	Rect const bounds(drawpoint.X - shapefile->Get_Width() / 2, drawpoint.Y - shapefile->Get_Height() / 2, shapefile->Get_Width(), shapefile->Get_Height());
	Draw_Optical_Camouflage_If_Visible(tech, rect, drawpoint, bounds);
}


/*
 * True-colour voxel images for the GPU world view (voxtc.h, stbuffer.h VoxelTcCache,
 * gpusprite.h GpuSprite_Voxel_Tc_Next). Everything here runs only while VoxelTc::Wanted(),
 * i.e. while the view draws true-colour frames; the CPU's own voxel images are never changed.
 */
static std::vector<uint16_t> _VoxTcPixels;			// True-colour image of the cached entry being drawn.
static std::vector<uint8_t> _VoxTcNormals;			// Its per-pixel view-space normals (voxtc.h NormalViewCode).
static std::vector<unsigned char> _VoxTcPixels8;	// Its 8-bit twin (cache entry decoded).
static bool _VoxTcCompose = false;					// Techno_Blit_Voxel keeps _VoxTcPixels for the compositor.
static std::unordered_set<uint64_t> _VoxTcRefused;	// Keys whose re-render did not match the cached image.


static unsigned char const * Voxel_Tc_Xlat(ConvertClass const * convert)
{
	if (convert == NULL || convert->Bytes_Per_Pixel() != 1) {
		return NULL;
	}
	return static_cast<unsigned char const *>(convert->Plain_Translator());
}


/// <summary>
/// Renders a voxel object into the voxel draw buffer only: the render half of
/// Techno_Render_Voxel_Object, without its blit.
/// </summary>
static SurfaceRegion Voxel_Tc_Render(VoxelDataStruct const & voxeldata, Matrix3D const & matrix, int frame)
{
	Matrix3D mtx = matrix;
	Matrix3D mtx2 = matrix;

	VoxelLibrary * voxlib = voxeldata.VoxLib;
	MotionLibrary * motlib = voxeldata.MotLib;

	VoxelDrawSystem::Precalculate_Light(voxlib, 0, 0, mtx2, VoxelLightSource);
	VoxelDrawSystem::Reset();

	for (unsigned layer = 0; layer < voxlib->Get_Layer_Count(); layer++) {
		if (motlib != NULL) {
			Matrix3D mtx3 = motlib->Get_Layer_Matrix(layer, frame);
			mtx = mtx2 * mtx3;
		}
		VoxelDrawSystem::Prep_For_Object(voxlib, layer, 0, VoxelCameraMatrix * mtx);
	}

	return(VoxelDrawSystem::Render());
}


/// <summary>
/// Gets the true-colour twin of a cached voxel image ready for Techno_Blit_Voxel: already on
/// the GPU page, else from VoxelTcCache, else rendered once more (the view just came on, or the
/// image was dropped) and kept. A re-render is used only if its 8-bit image is the cached one
/// pixel for pixel. compose: the image goes onto the turret compositor's surface.
/// </summary>
/// <returns>Returns with whether a true-colour image was made ready.</returns>
static bool Voxel_Tc_Prepare(VoxelDataStruct const & voxeldata, Matrix3D const & matrix, int frame, VoxelIndexClass const * cache, int key, StaticBufferClass::Entry const & entry, bool compose)
{
	uint64_t const tc_key = VoxelTc::Key(cache, key, &entry, VoxelStaticBuffer.Get_Generation());
	if (!compose && GpuSprite_Voxel_Tc_Next(tc_key, NULL, entry.Width, entry.Height)) {
		return(true);
	}

	size_t const count = size_t(entry.Width) * size_t(entry.Height);
	if (count == 0) {
		return(false);
	}
	_VoxTcPixels.resize(count);
	_VoxTcNormals.resize(count);
	_VoxTcPixels8.resize(count);
	VoxelTc::Decode_Rle(entry.Data, entry.Width, entry.Height, _VoxTcPixels8.data());

	VoxelTcCacheClass::Entry const * kept = VoxelTcCache.Find(tc_key);
	if (kept != NULL && kept->Width == entry.Width && kept->Height == entry.Height) {
		VoxelTcCacheClass::Decode(*kept, _VoxTcPixels.data(), _VoxTcNormals.data());
	} else {
		/*
		 * A key whose re-render did not give the cached image back is not tried again (it would
		 * cost a render every frame); it keeps its 8-bit image in the view.
		 */
		if (voxeldata.VoxLib == NULL || voxeldata.VoxLib->Load_Failed() || _VoxTcRefused.count(tc_key) != 0) {
			return(false);
		}
		SurfaceRegion const region = Voxel_Tc_Render(voxeldata, matrix, frame);
		bool same = VoxelTc::Valid && region.Bounds.Width == entry.Width && region.Bounds.Height == entry.Height && region.Point.X == entry.X && region.Point.Y == entry.Y;
		unsigned char const * buffer = VoxelDrawSystem::Get_Surface_Buffer();
		for (int y = 0; same && y < entry.Height; y++) {
			same = memcmp(buffer + size_t(region.Bounds.Y + y) * VOXEL_BITMAP_WIDTH + size_t(region.Bounds.X), _VoxTcPixels8.data() + size_t(y) * entry.Width, entry.Width) == 0;
		}
		if (!same || !VoxelTc::Build_Image(*VoxelDrawSystem::Get_Surface(), region.Bounds, _VoxTcPixels.data(), _VoxTcNormals.data())) {
			if (_VoxTcRefused.size() >= 4096) {
				_VoxTcRefused.clear();
			}
			_VoxTcRefused.insert(tc_key);
			return(false);
		}
		VoxelTcCache.Add(tc_key, entry.X, entry.Y, entry.Width, entry.Height, _VoxTcPixels.data(), _VoxTcNormals.data());
	}

	if (compose) {
		_VoxTcCompose = true;
		return(true);
	}
	return(GpuSprite_Voxel_Tc_Next(tc_key, _VoxTcPixels.data(), entry.Width, entry.Height, _VoxTcNormals.data()));
}


/// <summary>
/// Keeps the true-colour twin of an image just rendered and added to the voxel cache.
/// </summary>
static void Voxel_Tc_Keep(VoxelIndexClass const * cache, int key, StaticBufferClass::Entry const & entry, SurfaceRegion const & region)
{
	if (!VoxelTc::Valid || region.Bounds.Width != entry.Width || region.Bounds.Height != entry.Height) {
		return;
	}
	_VoxTcPixels.resize(size_t(entry.Width) * size_t(entry.Height));
	_VoxTcNormals.resize(size_t(entry.Width) * size_t(entry.Height));
	if (VoxelTc::Build_Image(*VoxelDrawSystem::Get_Surface(), region.Bounds, _VoxTcPixels.data(), _VoxTcNormals.data())) {
		VoxelTcCache.Add(VoxelTc::Key(cache, key, &entry, VoxelStaticBuffer.Get_Generation()), entry.X, entry.Y, entry.Width, entry.Height, _VoxTcPixels.data(), _VoxTcNormals.data());
	}
}


/// <summary>
/// Draws this object's voxel image.
/// This routine picks the shape flags that suit the object's current visual character --
/// a cloaked object ripples, a shrouded one fades -- and then draws from the voxel index
/// cache when the caller offers a key, rendering and caching the image if it is not there
/// yet. An object that is hidden outright draws nothing.
/// </summary>
/// <param name="voxeldata">The voxel and motion libraries to render from.</param>
/// <param name="key">The cache slot to draw from, or -1 to render without caching.</param>
/// <param name="cache">The voxel index cache to look the image up in and store it back to.</param>
/// <param name="negflags">Shape flags to suppress. Pass SHAPE_NORMAL to let the visual
/// character choose the flags.</param>
void TechnoClass::Draw_Voxel(VoxelDataStruct const & voxeldata, int frame, int key, VoxelIndexClass * cache, Rect const & xcliprect, Point2D const & point, Matrix3D const & matrix, int brightness, ShapeFlags_Type negflags) const
{
	ShapeFlags_Type flags = SHAPE_ZGRAD;
	if (negflags == SHAPE_NORMAL) {
		bool visible = false;
		bool shadowy = true;
		bool predator = false;
		switch (Visual_Character()) {
			case VISUAL_RIPPLE:
				{
					int stage = CloakingDevice.Fetch_Stage();
					visible = true;
					predator = true;
					if (stage == 0) {
						flags = ShapeFlags_Type(SHAPE_TRANSLUCENT25|SHAPE_PREDATOR|SHAPE_ZGRAD);
					} else if (stage == 1) {
						flags = ShapeFlags_Type(SHAPE_TRANSLUCENT50|SHAPE_PREDATOR|SHAPE_ZGRAD);
					} else {
						flags = ShapeFlags_Type(SHAPE_TRANSLUCENT50|SHAPE_PREDATOR|SHAPE_ZGRAD);
					}
				}
				break;

			case VISUAL_INDISTINCT:
				visible = true;
				break;

			case VISUAL_DARKEN:
			case VISUAL_SHADOWY:
				visible = true;
				shadowy = false;
				break;

			case VISUAL_HIDDEN:
				return;
		}
		if (visible) {
			if (predator) {
			} else {
				if (shadowy) {
					flags = ShapeFlags_Type(SHAPE_TRANSLUCENT25|SHAPE_ZGRAD);
				} else {
					flags = ShapeFlags_Type(SHAPE_TRANSLUCENT50|SHAPE_ZGRAD);
				}
			}
		}
	}

	flags = ShapeFlags_Type(~negflags & (flags|SHAPE_ALPHA));

	Rect cliprect = xcliprect;

	if (RTTI == RTTI_UNIT && ((UnitClass const *)this)->IsCompositingToEightBitSurface && key != -1) {
		flags = ShapeFlags_Type(flags|SHAPE_NOTRANS);
	}

	brightness = Apparent_Brightness(brightness);

	/*
	 * GPU voxels (gpuvoxel.h, docs/gpu_voxels.md): inside an open job (opened only for uncloaked,
	 * normally seen vehicles on true-colour frames of the GPU world view) nothing is rasterised
	 * or cached here. The render is prepared as VoxelDrawSystem::Render would prepare it, without
	 * walking a voxel, and handed to the job; drawn straight to the view, the blit the CPU makes
	 * in steady state (the cached image's RLE_Blit, or Blit_Block when not cached) is recorded
	 * from the job instead. Any refusal fails the job and the caller draws the object again on
	 * the CPU. Render-only.
	 */
	int const gpu_job = GpuVoxel_Capture_Job();
	if (gpu_job >= 0) {
		VoxelLibrary * voxlib = voxeldata.VoxLib;
		MotionLibrary * motlib = voxeldata.MotLib;
		if (voxlib == NULL || voxlib->Load_Failed()) {
			GpuVoxel_Capture_Fail();
			return;
		}
		Matrix3D mtx = matrix;
		Matrix3D mtx2 = matrix;
		VoxelDrawSystem::Precalculate_Light(voxlib, 0, 0, mtx2, VoxelLightSource);
		VoxelDrawSystem::Reset_Gpu();
		for (unsigned layer = 0; layer < voxlib->Get_Layer_Count(); layer++) {
			if (motlib != NULL) {
				Matrix3D mtx3 = motlib->Get_Layer_Matrix(layer, frame);
				mtx = mtx2 * mtx3;
			}
			VoxelDrawSystem::Prep_For_Object(voxlib, layer, 0, VoxelCameraMatrix * mtx);
		}
		static VoxelGpuRender render;
		if (!VoxelDrawSystem::Render_Gpu(render)) {
			GpuVoxel_Capture_Fail();
			return;
		}
		Rect const placed(render.PointX + point.X, render.PointY + point.Y, render.Width, render.Height);
		UnitCompositeDirtyRect = Union(UnitCompositeDirtyRect, placed);

		if (LogicalSurface == EightBitSurface) {
			// The turret compositor: the image takes its place on the compose surface (job space).
			GpuVoxel_Add_Component(gpu_job, render, placed.X, placed.Y);
			return;
		}

		ConvertClass * converter = Object_Converter();
		if (converter == NULL) {
			return;		// The CPU draws nothing either.
		}
		flags = ShapeFlags_Type(flags & ~SHAPE_REMAP);
		int const image_job = GpuVoxel_Sub_Job();	// Each draw straight to the view is an image of its own.
		bool recorded = false;
		if (key != -1) {
			// Techno_Blit_Voxel: RLE_Blit of the cached image at its region's point; job space is the image.
			recorded = GpuVoxel_Add_Component(image_job, render, 0, 0)
				&& GpuSprite_Record_Gpu_Voxel_Rle(image_job, *LogicalSurface, *converter, (unsigned int)flags, render.Width, render.Height, cliprect, placed, Get_Z_Adjust(), (int)Get_Z_Gradient(), brightness);
		} else {
			// Techno_Render_Voxel_Object: Blit_Block of the region of the draw buffer; job space is the buffer.
			converter->Set_Remap(NULL);
			recorded = GpuVoxel_Add_Component(image_job, render, render.BoundsX, render.BoundsY)
				&& GpuSprite_Record_Gpu_Voxel_Blit(image_job, *LogicalSurface, *converter, converter->Blitter_From_Flags(flags), cliprect, placed,
					Rect(0, 0, VOXEL_BITMAP_WIDTH, VOXEL_BITMAP_HEIGHT), Rect(render.BoundsX, render.BoundsY, render.Width, render.Height), Get_Z_Adjust(), (int)Get_Z_Gradient(), brightness);
		}
		if (!recorded) {
			GpuVoxel_Capture_Fail();
		}
		return;
	}

	if (key != -1) {
		StaticBufferClass::Entry * entry = (*cache)[key];
		if (entry != NULL) {
			/*
			 * GPU world view, true colour: the cached image's true-colour twin goes with it
			 * (to the sprite pass, or onto the turret compositor's surface).
			 */
			bool const compose = (LogicalSurface == EightBitSurface);
			bool const tc = VoxelTc::Wanted() && (compose || GpuSprite_Active) && Voxel_Tc_Prepare(voxeldata, matrix, frame, cache, key, *entry, compose);
			Techno_Blit_Voxel(*entry, point, cliprect, flags, brightness);
			if (tc) {
				_VoxTcCompose = false;
				GpuSprite_Voxel_Tc_Next(0, NULL, 0, 0);
			}
			return;
		}
	}

	SurfaceRegion region = Techno_Render_Voxel_Object(voxeldata, matrix, point, cliprect, frame, flags, brightness);
	UnitCompositeDirtyRect = Union(UnitCompositeDirtyRect, Rect(region.Point.X + point.X, region.Point.Y + point.Y, region.Bounds.Width, region.Bounds.Height));

	Rect bounds(region.Point.X + point.X, region.Point.Y + point.Y, region.Bounds.Width, region.Bounds.Height);
	// It re-reads the composite under the object, which holds no world while the GPU view draws it:
	// on those frames it is handed to the GPU scene list instead (cloak.cpp).
	if (!GpuSprite_Skip_Cpu || GpuPost_Fx_Scene_Recording()) {
		Draw_Optical_Camouflage_If_Visible(this, cliprect, point, bounds);
	}

	if (key == -1) return;

	StaticBufferClass::Entry * data = VoxelStaticBuffer.Add(*VoxelDrawSystem::Get_Surface(), region);
	if (data == NULL || !cache->Add_Index(key, data)) {
		Class_Of()->Clear_Voxel_Indexes();
		if (data == NULL) {
			data = VoxelStaticBuffer.Add(*VoxelDrawSystem::Get_Surface(), region);
		}
		cache->Add_Index(key, data);
	}

	/// GPU world view, true colour: keep the new image's true-colour twin under the same key.
	if (VoxelTc::Wanted() && data != NULL) {
		Voxel_Tc_Keep(cache, key, *data, region);
	}
}


/// <summary>
/// GPU voxels (gpuvoxel.h, docs/gpu_voxels.md): whether this draw of the object may make its
/// voxel image on the GPU. Only on true-colour frames of the GPU world view, only for an object
/// the player sees normally (uncloaked, not translucent, not hidden), not sinking, with the CPU
/// voxel drawer the GPU reproduces (lit, no depth buffer), and not while unit shadows from
/// lights are recorded for it (their outline is read from the 8-bit atlas). Everything else, and
/// anything the job later refuses, is drawn on the CPU path exactly as before. Render-only.
/// </summary>
bool TechnoClass::Gpu_Voxel_Eligible(void) const
{
	if (!GpuSprite_Active || !GpuSprite_Skip_Cpu || !VoxelTc::Wanted() || GpuVoxel_Capture_Job() >= 0) {
		return false;
	}
	if (Cloak != UNCLOAKED || Visual_Character() != VISUAL_NORMAL || IsSinking || SinkingYOffset != 0) {
		return false;
	}
	if (!VoxelDrawSystem::EnableLighting || VoxelDrawSystem::EnableZBuffer || GpuSprite_Casters_Active()) {
		return false;
	}
	return GpuVoxel_Available();
}


/// <summary>
/// Draws the voxel shadow for this object, honoring the cache key when present.
/// Skips drawing entirely if cloaked, mid-flash, or the voxel library failed to load.
/// Renders and caches the shadow when uncached, then redraws from cache.
/// </summary>
/// <param name="voxeldata">Voxel/motion library data for the object.</param>
/// <param name="layer_index">Voxel layer to render the shadow for.</param>
/// <param name="key">Cache key; -1 means do not use the cache.</param>
/// <param name="cache">Voxel index cache for the shadow entry.</param>
/// <param name="cliprect">Clipping rectangle for the shadow blit.</param>
/// <param name="point">Screen position to draw the shadow at.</param>
/// <param name="matrix">Transform matrix for the shadow.</param>
/// <param name="force_cache">Force rendering even when a cache key is supplied.</param>
void TechnoClass::Techno_Draw_Voxel_Shadow(VoxelDataStruct const & voxeldata, int layer_index, int key, VoxelIndexClass * cache, Rect const & cliprect, Point2D const & point, Matrix3D const & matrix, bool force_cache) const
{
	if (Cloak != UNCLOAKED || voxeldata.VoxLib->Load_Failed()) {
		return;
	}

	if (key != -1) {
		StaticBufferClass::Entry * entry = (*cache)[key];
		if (entry != NULL) {
			Techno_Blit_Voxel(*entry, point, cliprect, ShapeFlags_Type(SHAPE_DARKEN|SHAPE_ZGRAD), NORMAL_LIGHT);
			return;
		}
	}

	if (key == -1 || force_cache) {
		SurfaceRegion region = Techno_Render_Voxel_Shadow(voxeldata, matrix, point, cliprect, layer_index, ShapeFlags_Type(SHAPE_DARKEN|SHAPE_ZGRAD), key != -1);
		if (key != -1) {
			bool added = true;
			StaticBufferClass::Entry * data = VoxelStaticBuffer.Add(*VoxelDrawSystem::Get_Surface(), region);
			if (data == NULL || !cache->Add_Index(key, data)) {
				added = false;
				Class_Of()->Clear_Voxel_Indexes();
				if (data == NULL) {
					data = VoxelStaticBuffer.Add(*VoxelDrawSystem::Get_Surface(), region);
				}
			}
			if (!added) {
				cache->Add_Index(key, data);
			}

			Techno_Draw_Voxel_Shadow(voxeldata, layer_index, key, cache, cliprect, point, matrix, false);
		}
	}
}


/// <summary>
/// Renders a voxel object and blits the result to the screen.
/// This is the low level voxel routine that Draw_Voxel falls back on when there is no
/// cached image to use. The owning house's color scheme, the sinking clip and the predator
/// offset are all applied here, and the region returned is what the caller hands on to the
/// voxel cache.
/// </summary>
/// <param name="voxeldata">The voxel and motion libraries to render from.</param>
/// <returns>Returns with the surface region the object was rendered into.</returns>
SurfaceRegion TechnoClass::Techno_Render_Voxel_Object(VoxelDataStruct const & voxeldata, Matrix3D const & matrix, Point2D const & point, Rect const & xcliprect, int frame, ShapeFlags_Type flags, int brightness) const
{
	Matrix3D mtx = matrix;
	Matrix3D mtx2 = matrix;

	VoxelLibrary * voxlib = voxeldata.VoxLib;
	MotionLibrary * motlib = voxeldata.MotLib;

	VoxelDrawSystem::Precalculate_Light(voxlib, 0, 0, mtx2, VoxelLightSource);
	VoxelDrawSystem::Reset();

	for (unsigned layer = 0; layer < voxlib->Get_Layer_Count(); layer++) {
		if (motlib != NULL) {
			Matrix3D mtx3 = motlib->Get_Layer_Matrix(layer, frame);
			mtx = mtx2 * mtx3;
		}
		VoxelDrawSystem::Prep_For_Object(voxlib, layer, 0, VoxelCameraMatrix * mtx);
	}

	SurfaceRegion region = VoxelDrawSystem::Render();
	Rect cliprect = xcliprect;

	if (LogicalSurface != EightBitSurface) {
		if (SinkingYOffset > 0) {
			cliprect = Intersect(cliprect, Rect(0, 0, TacticalRect.Width, SinkingYOffset - TacticalMap->TacPixelY));
		} else if (IsSinking) {
			((TechnoClass *)this)->Calculate_Sinking_Offset(region.Bounds.Height, point.Y);
		}
	}

	flags = ShapeFlags_Type(flags & ~SHAPE_REMAP);
	ConvertClass * converter = NULL;
	if (RTTI == RTTI_UNIT && ((UnitClass const *)this)->IsCompositingToEightBitSurface) {
		converter = EightBitDrawer;
	} else {
		converter = Object_Converter();
	}
	if (converter == NULL) {
		return(region);
	}

	int predoffset = 0;
	if (flags & SHAPE_PREDATOR) {
		predoffset = Get_Predator_Offset();
	}

	Blit_Block(*LogicalSurface, *converter, *VoxelDrawSystem::Get_Surface(), region.Bounds, region.Point + point, cliprect, NULL, converter->Blitter_From_Flags(flags), Get_Z_Adjust(), Get_Z_Gradient(), brightness, predoffset);

	/// GPU world view, true colour: the turret compositor keeps the true-colour pixels too.
	if (LogicalSurface == EightBitSurface && VoxelTc::Wanted()) {
		Point2D const at = region.Point + point;
		VoxelTc::Composite_Plane(*LogicalSurface, Voxel_Tc_Xlat(converter), cliprect, Rect(at.X, at.Y, region.Bounds.Width, region.Bounds.Height), region.Bounds);
	}

	return(region);
}


/// <summary>
/// Draws the shadow cast by one layer of a voxel object.
/// This routine serves the voxel drawing pass, which works through an object's layers and
/// asks each of them in turn for its shadow. A caller that is filling the voxel cache takes
/// the rendered region away instead and does its own drawing from it later.
/// </summary>
/// <param name="voxeldata">The voxel and motion libraries for this object.</param>
/// <param name="point">The screen position to draw the shadow at.</param>
/// <param name="layer_index">Which of the object's layers to cast the shadow for.</param>
/// <param name="cached">Is the caller keeping the shadow rather than drawing it now?</param>
/// <returns>Returns with the surface region the shadow was rendered into.</returns>
SurfaceRegion TechnoClass::Techno_Render_Voxel_Shadow(VoxelDataStruct const & voxeldata, Matrix3D const & matrix, Point2D const & point, Rect const & cliprect, int layer_index, ShapeFlags_Type flags, bool cached) const
{
	Matrix3D mtx = voxeldata.MotLib->Get_Layer_Matrix(layer_index, 0);
	Matrix3D mtx2 = matrix * mtx;
	Matrix3D mtx3;
	mtx3.Make_Identity();

	VoxelDrawSystem::Reset();
	VoxelDrawSystem::Prep_For_Shadow(voxeldata.VoxLib, layer_index, 0, VoxelCameraMatrix * mtx3, mtx2, VoxelShadowLightVector);
	SurfaceRegion region = VoxelDrawSystem::Render();

	if (!cached) {
		Rect r = VoxelDrawSystem::Get_Surface()->Get_Rect(); /// The result is unused.
		Blit_Block(*LogicalSurface, *NormalDrawer, *VoxelDrawSystem::Get_Surface(), region.Bounds, region.Point + point, cliprect, NULL, NormalDrawer->Blitter_From_Flags(flags), Get_Z_Adjust());
	}

	return(region);
}


/// <summary>
/// Draws a voxel image that was rendered earlier and kept.
/// This is the cheap path for an object whose appearance has not changed since the last
/// time it was drawn -- the rendering was paid for once and this routine merely puts the
/// finished image back on the screen.
/// </summary>
/// <param name="entry">The cached voxel image to draw.</param>
/// <param name="point">The screen position to draw it at.</param>
/// <param name="brightness">The brightness to draw the image with.</param>
void TechnoClass::Techno_Blit_Voxel(StaticBufferClass::Entry const & entry, Point2D const & point, Rect const & cliprect, ShapeFlags_Type flags, int brightness) const
{
	BSurface bsurface(entry.Width, entry.Height, 1, entry.Data);
	flags = ShapeFlags_Type(flags & ~SHAPE_REMAP);

	ConvertClass * converter = NULL;
	if (RTTI == RTTI_UNIT && ((UnitClass const *)this)->IsCompositingToEightBitSurface) {
		converter = EightBitDrawer;
	} else {
		converter = Object_Converter();
	}
	if (converter == NULL) {
		return;
	}

	RLEBlitter const * blitter = converter->RLEBlitter_From_Flags(flags);

	int predoffset = 0;
	if (flags & SHAPE_PREDATOR) {
		predoffset = Get_Predator_Offset();
	}

	if (RTTI == RTTI_UNIT) {
		Rect r = Rect(Point2D(entry.X, entry.Y) + point, entry.Width, entry.Height);
		UnitCompositeDirtyRect = Union(UnitCompositeDirtyRect, r);
	}

	if (blitter != NULL) {
		/*
		 * GPU world view, slice 2: a cached voxel image the GPU shows is not blitted, and the
		 * optical camouflage (which re-reads the pixels just drawn) goes to the GPU scene list.
		 */
		bool gpu_shown = false;
		if (GpuSprite_Active) {
			gpu_shown = GpuSprite_Record_Rle(*LogicalSurface, *converter, (unsigned int)flags, entry.Data, entry.Width, entry.Height, cliprect, Rect(Point2D(entry.X, entry.Y) + point, entry.Width, entry.Height), Get_Z_Adjust(), (int)Get_Z_Gradient(), brightness);
		}
		if (!gpu_shown) {
			RLE_Blit(*LogicalSurface, cliprect, Rect(Point2D(entry.X, entry.Y) + point, entry.Width, entry.Height), bsurface, bsurface.Get_Rect(), bsurface.Get_Rect(), *blitter, Get_Z_Adjust(), Get_Z_Gradient(), brightness, predoffset, NULL, Point2D());
			/// GPU world view, true colour: the turret compositor keeps the true-colour pixels too.
			if (_VoxTcCompose && LogicalSurface == EightBitSurface && _VoxTcPixels.size() == size_t(entry.Width) * size_t(entry.Height)) {
				VoxelTc::Composite_Image(*LogicalSurface, Voxel_Tc_Xlat(converter), cliprect, Rect(Point2D(entry.X, entry.Y) + point, entry.Width, entry.Height), _VoxTcPixels.data(), _VoxTcPixels8.data(), entry.Width, entry.Height,
					(_VoxTcNormals.size() == _VoxTcPixels.size()) ? _VoxTcNormals.data() : NULL);
			}
			Rect bounds(entry.X + point.X, entry.Y + point.Y, entry.Width, entry.Height);
			Draw_Optical_Camouflage_If_Visible(this, cliprect, point, bounds);
		} else if (GpuSprite_Skip_Cpu && GpuPost_Fx_Scene_Recording()) {
			// The GPU shows the image; the camouflage goes to the GPU scene list (cloak.cpp).
			Rect bounds(entry.X + point.X, entry.Y + point.Y, entry.Width, entry.Height);
			Draw_Optical_Camouflage_If_Visible(this, cliprect, point, bounds);
		}
	}
}


/// <summary>
/// Determines where a sinking object should be clipped off.
/// This routine works out the screen row below which the object is no longer to be drawn,
/// so that it appears to slide beneath the surface rather than simply vanish. A few facings
/// need the waterline nudged up before they look right.
/// </summary>
/// <param name="height">Pixel height of the object's drawn image.</param>
/// <param name="y">The screen row the object is being drawn at.</param>
void TechnoClass::Calculate_Sinking_Offset(short height, int y)
{
	SinkingYOffset = TacticalMap->TacPixelY + height + y - 10;
	FacingType dir = PrimaryFacing.Current().As_Dir8();
	if (dir == FACING_N || dir == FACING_W) {
		SinkingYOffset -= 8;
	} else if (dir == FACING_NW) {
		SinkingYOffset -= 12;
	}
}


/***********************************************************************************************
 * TechnoClass::Detach -- Handles removal of target from tracking system.                      *
 *                                                                                             *
 *    This routine is called when the specified object is about to be removed from the game    *
 *    system. The target object is removed from any tracking computers that this object may    *
 *    have.                                                                                    *
 *                                                                                             *
 * INPUT:   target   -- The target object (as a target value) that is being removed from the   *
 *                      game.                                                                  *
 *                                                                                             *
 *          all      -- Is the target about to die? A false value might indicate that the      *
 *                      object is merely cloaking. In such a case, radio contact will not      *
 *                      be affected.                                                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/

// While an independent tertiary shot is fired (Tertiary_AI), TarCom holds the turret's target and the
// order target waits here, so a kill inside the shot cannot restore a detached pointer or end a mission.
static TechnoClass const * TertiaryShooter = NULL;
static AbstractClass * TertiaryHeldTarCom = NULL;
static bool TertiaryHeldDetached = false;

void TechnoClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);

	if (all) {
		Cargo.Detach((FootClass *)target);
	}

	bool clear_target = true;

	if (!all && target->Is_Techno()) {
		CellClass * cptr = &Map[target->Center_Coord()];
		if (cptr->Is_Sensed(House->HeapID)) {
			clear_target = false;
		}
	}

	/*
	**	If the targeting computer is assigned to the target, then the targeting
	**	computer must be cleared.
	*/
	if (TertiaryShooter == this) {
		if (TertiaryHeldTarCom == target && clear_target && (all || target->Owner_HouseClass() != House)) {
			TertiaryHeldTarCom = NULL;
			TertiaryHeldDetached = true;
		}
	} else if (TarCom == target && clear_target && (all || target->Owner_HouseClass() != House)) {
		Assign_Target(NULL);
		if (!ScenarioInit && Has_Suspended_Mission()) {
			Restore_Mission();
			if (RTTI == RTTI_AIRCRAFT && CurrentMission == MISSION_PATROL) {
				Status = 0;
				((AircraftClass *)this)->IsLockedStraight = false;
			}
		}
	}

	if (SuspendedTarCom == target && clear_target) {
		SuspendedTarCom = NULL;
	}

	if (TertiaryTarget == target) {
		TertiaryTarget = NULL;
	}

	if (SpawnTarget == target) {
		Stop_Spawner();
	}

	for (SpawnNode & node : SpawnNodes) {
		if (node.Aircraft == target) {
			node.Aircraft = NULL;
			if (node.Status != SpawnManager::NodeStatus::Dead) {
				SpawnManager::SlotState slot{node.Status, node.Timer};
				SpawnManager::Mark_Destroyed(slot, TClass != NULL ? TClass->SpawnRegenRate : SpawnManager::DEFAULT_SPAWN_REGEN_RATE);
				node.Status = slot.Status;
				node.Timer = slot.Timer;
			}
		}
	}

	if (House == target) {
		House = NULL;
	}

	for (int i = 0; i < ATTACHED_PARTICLE_COUNT; i++) {
		if (ParticleSystems[i] == target) {
			ParticleSystems[i] = NULL;
		}
	}

	if (Wave == target) {
		Wave = NULL;
	}

	if (all) {
		if (NearbyObject == target) {
			NearbyObject = NULL;
		}
		if (ArchiveTarget == target) {
			ArchiveTarget = NULL;
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Kill_Cargo -- Destroys any cargo attached to this object.                      *
 *                                                                                             *
 *    This routine handles the destruction of any cargo this object may contain. Typical of    *
 *    this would be when a transport helicopter gets destroyed.                                *
 *                                                                                             *
 * INPUT:   source   -- The source of the destruction of the cargo.                            *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Kill_Cargo(TechnoClass * source)
{
	while (Cargo.Is_Something_Attached()) {
		Cargo.Attached_Object()->Remove_From_Team();
		FootClass * foot = Cargo.Detach_Object();
		if (foot != NULL) {
			foot->Record_The_Kill(source);
			delete foot;
		}
	}
}


/// <summary>
/// Whether this object takes vehicles aboard as passengers: a vehicle whose type has
/// IsVehicleTransport. An aircraft never does, whatever its type says. A vehicle cannot
/// drive onto the cell an aircraft has landed on, so it could be ordered in and never arrive.
/// </summary>
bool TechnoClass::Carries_Vehicles(void) const
{
	return(RTTI == RTTI_UNIT && TClass->IsVehicleTransport);
}


/// <summary>
/// Whether this transport accepts the passenger: its kind against IsVehicleTransport, and
/// its Size against both the room left in the hold and this transport's SizeLimit.
/// The routes that ask before boarding consult this: the cursor, the radio and the check on
/// arrival. Loaders that fill a hold directly (deliveries, reinforcements, a commandeering
/// driver, a carryall's load, garrisons) must not, since they are not bound by the capacity.
/// </summary>
/// <param name="passenger">The object that wants to board.</param>
bool TechnoClass::Can_Fit_Passenger(ObjectClass const * passenger) const
{
	if (passenger == NULL) return(false);

	TechnoTypeClass const * ptype = passenger->TClass;
	if (ptype == NULL) return(false);

	return(PassengerSize::Fits(
		passenger->RTTI == RTTI_UNIT,
		ptype->Size,
		Carries_Vehicles(),
		TClass->SizeLimit,
		Cargo.Total_Size(),
		TClass->Max_Passengers()));
}


/// <summary>
/// The room a transport reports to a passenger docking by radio. A vehicle heading for a
/// transport that does not carry vehicles keeps the head count it was always answered
/// with, because a team's load script sends its vehicles too; everything else is asked
/// through Can_Fit_Passenger.
/// </summary>
/// <param name="passenger">The object that is docking.</param>
bool TechnoClass::Has_Docking_Room(ObjectClass const * passenger) const
{
	if (passenger != NULL && passenger->RTTI == RTTI_UNIT && !Carries_Vehicles()) {
		return(Cargo.How_Many() < TClass->Max_Passengers());
	}
	return(Can_Fit_Passenger(passenger));
}


/***********************************************************************************************
 * TechnoClass::Crew_Type -- Fetches the kind of crew this object contains.                    *
 *                                                                                             *
 *    This routine is called when generating survivors to this object. This routine returns    *
 *    the type of survivor to generate.                                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the infantry type of a survivor.                                           *
 *                                                                                             *
 * WARNINGS:   This routine is designed to be called repeatedly. Once for each survivor to     *
 *             generate.                                                                       *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
InfantryTypeClass const * TechnoClass::Crew_Type(void) const
{
	/*
	**	If this object contains no crew, then there can be no
	**	crew inside, duh... return this news.
	*/
	if (!TClass->IsCrew) {
		return(NULL);
	}

	/*
	**	The normal infantry survivor is the standard issue
	**	minigunner. Certain buildings, especially neutral ones, tend to have
	**	civilians exit them instead.
	*/
	InfantryTypeClass const * infantry = Rule->Crew;
	if (House->Class->Side != SIDE_NONE) {
		if (Is_Weapon_Equipped() && Percent_Chance(15)) {
			infantry = Rule->Technician;
		}
	} else {
		infantry = Rule->Technician;
	}
	return(infantry);
}


/***********************************************************************************************
 * TechnoClass::Value -- Fetches the target value for this object.                             *
 *                                                                                             *
 *    This routine is used to fetch the target value for this object. The greater the value    *
 *    returned, the better this object is as a target.                                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the target value for this object.                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *   08/16/1995 JLB : Adjusted for early mission lame-out.                                     *
 *=============================================================================================*/
int TechnoClass::Value(void) const
{
	int value = 0;

	/*
	**	In early missions, contents of transports are not figured
	**	into the total value.
	*/
	if (Rule->Diff[House->Difficulty].IsContentScan || House->IQ >= Rule->IQContentScan) {
		if (Cargo.Is_Something_Attached()) {
			FootClass * object = Cargo.Attached_Object();

			while (object != NULL) {
				value += object->Value();
				object = (FootClass *)(ObjectClass *)object->Next;
			}
		}
	}

	return(Risk() + TClass->Reward + value);
}


/***********************************************************************************************
 * TechnoClass::Threat_Range -- Returns the range to scan based on threat control.             *
 *                                                                                             *
 *    This routine will return the range to scan based on the control value specified. The     *
 *    value returned by this routine is typically used when scanning for enemies.              *
 *                                                                                             *
 * INPUT:   control  -- The range control parameter.                                           *
 *                      0  = Use weapon range (zero is returned in this special case).         *
 *                      -1 = Scan without range restrictions (-1 is returned in this case).    *
 *                      1  = Scan up to twice weapon range.                                    *
 *                                                                                             *
 * OUTPUT:  Returns with a range (or special value) that can be used in the threat scan        *
 *          process. If zero is returned, then always check threat against In_Range(). If      *
 *          -1 is returned, then no range limitation restriction exists.                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Threat_Range(int control) const
{
	/*
	**	Threat range means nothing if scanning the whole map. In such a case, just
	**	return with the same control flag specified.
	*/
	if (control == -1) return(-1);

	/*
	**	If simple guard range is requested, then return "0" since
	**	this is a special control value that is calculated as the object's
	**	weapon range.
	*/
	if (control == 0) {
		/*
		**	For normal guard mode or for area guard mode, use the override
		**	threat range value as specified by the object's type class.
		*/
		bool is_renovator = Is_Renovator();
		if (TClass->ThreatRange != 0 && !is_renovator) {
			return(TClass->ThreatRange);
		}
		return(0);
	}

	/*
	**	Area guard range is specified, so figure twice the weapon range of the
	**	longest range weapon this object is equipped with.
	*/
	int range = TClass->ThreatRange;
	if (range == 0) {
		range = std::max(Weapon_Range(0), Weapon_Range(1));
	}

	range *= 2;
	if (Is_Foot()) {
		range = Stance::Scan_Range(((FootClass const *)this)->Stance, range, TClass->SightRange * CELL_LEPTON);
	}
	if (control == 2) {
		range = std::clamp(range, 7 * CELL_LEPTON, 16 * CELL_LEPTON);
	} else {
		range = std::clamp(range, 0, 16 * CELL_LEPTON);
	}

	return(range);
}


/***********************************************************************************************
 * TechnoClass::Is_In_Same_Zone -- Determine if specified cell is in same zone as object.      *
 *                                                                                             *
 *    This will examine the specified cell to determine if it is in the same zone as this      *
 *    object's location.                                                                       *
 *                                                                                             *
 * INPUT:   cell  -- The cell that is to be checked against this object's current location.    *
 *                                                                                             *
 * OUTPUT:  bool; Is the specified cell in the same zone as this object is?                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/06/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Is_In_Same_Zone(Coord const & coord) const
{
	MZoneType zone = TClass->MZone;

	if (zone != MZONE_NONE) {
		if (coord != COORD_NONE) {
			Cell cell1 = coord.As_Cell();
			Cell cell2 = Destination_Coord().As_Cell();
			bool const to_bridge = !Uses_Water_Surface_Only() && Map[cell1].IsUnderBridge;

			return(Map.Is_Same_Cell_Zone(cell2, cell1, zone, ((ObjectClass *)this)->Is_Moving_Onto_Bridge(), to_bridge, Is_Allowed_To_Leave_Map()));
		}
		/// FootClass::Is_In_Same_Zone reports false for a coordinate it cannot resolve;
		/// this version falls through and reports the same zone instead.
	}
	return(true);
}


static bool Can_Answer_Aircraft(TechnoClass const * defender, TechnoClass const * enemy)
{
	WeaponTypeClass const * weapon = defender->Get_Class_Weapon_Data(defender->What_Weapon_Should_I_Use((AbstractClass *)enemy))->Weapon;
	return(weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsAntiAircraft);
}


/***********************************************************************************************
 * TechnoClass::Base_Is_Attacked -- Handle panic response to base being attacked.              *
 *                                                                                             *
 *    This routine is called when the base is being attacked. It will pull units off of the    *
 *    field and send them back to defend the base. This routine will make taking an enemy      *
 *    base much more difficult.                                                                *
 *                                                                                             *
 * INPUT:   enemy -- Pointer to the enemy object that did the damage on the base.              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine can drastically affect the game play. The computer will probably   *
 *             call off its attacks as a result.                                               *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Commented.                                                               *
 *   10/15/1996 JLB : Alternates between guard area and attack.                                *
 *   11/01/1996 JLB : Allow recruit of guard area units in multiplay.                          *
 *=============================================================================================*/
void TechnoClass::Base_Is_Attacked(TechnoClass const * enemy)
{
	FootClass * defender[6];
	memset(defender, '\0', sizeof(defender));

	int value[ARRAY_SIZE(defender)];
	memset(value, '\0', sizeof(value));

	int count = 0;
	int weakest = 0;
	int desired = enemy->Risk() * Rule->ComputerBaseDefenseResponse;
	int risktotal = 0;

	/*
	**	Humans have to deal with their own base is attacked problems.
	*/
	if (enemy == NULL || House->Is_Ally(enemy) || House->Is_Human_Player()) {
		return;
	}

	/*
	**	Don't overreact if this building can defend itself.
	*/
	if (Session.Type == GAME_NORMAL && Is_Weapon_Equipped()) return;

	/*
	**	If the enemy is not an infantry or a unit there is not much we can
	**	do about it.
	*/
	bool const air = enemy->RTTI == RTTI_AIRCRAFT && AIFix::Base_Defence_Air();
	if (enemy->RTTI != RTTI_INFANTRY && enemy->RTTI != RTTI_UNIT && !air) {
		return;
	}

	// A harvester or other unit outside the base draws defenders only from near it, and never all of them.
	bool const outside = Is_Foot() && AIFix::Base_Defence_Reach();
	int able = 0;
	int sent = 0;

	/*
	**	If we are a certain type of building, such as a barrel or land mine,
	**	ignore the attack.
	*/
	if (TClass->IsInsignificant) {
		return;
	}

	// A "new" computer answers attacks on its base as one incident (aidefend.h); units outside the base and
	// aircraft still get the answer below.
	if (RTTI == RTTI_BUILDING && !air && AIFix::New_Defence(House) && AIDefend::Base_Attacked((BuildingClass *)this, enemy)) {
		return;
	}
	// Its harvesters flee and draw a small escort instead (UnitClass::Take_Damage, AIDefend::Harvester_Hit).
	if (!air && AIDefend::Harvester_Answers(this)) {
		return;
	}
	// Hits on its other units within the base go into the incident too; while one is open, nothing below runs.
	if (RTTI != RTTI_BUILDING && Is_Foot() && AIFix::New_Defence(House) && AIDefend::Unit_Attacked((FootClass *)this, enemy)) {
		return;
	}

	/*
	**	If the threat has already been dealt with then we don't need to do
	**	any work. Check for that here.
	*/
	if (enemy->Is_Foot() && ((FootClass *)enemy)->BaseAttackTimer != 0) {
		return;
	}

	/*
	**	We will need units to defend our base.  We need to suspend teams until
	**	the situation has been dealt with.
	*/
	// A "new" computer keeps its teams on their way to an attack and never drafts its hunters (aidefend.h).
	bool const exempt = AIFix::New_Defence(House);
	TeamClass::Suspend_Teams(Rule->SuspendPriority, House, exempt);

	/*
	**	Loop through the infantry looking for those who are capable of going
	**	on a rescue mission.
	*/
	int index;
	for (index = 0; index < Infantry.Count() && desired > 0; index++) {
	 	InfantryClass * infantry = Infantry[index];
		if (infantry != NULL && infantry->IsActive && infantry->Owner() == Owner()) {

			/*
			**	Never recruit sticky guard units to defend a base.
			*/
			bool basedefense = infantry->Team != NULL && infantry->Team->Class->IsBaseDefense;
			if (infantry->Team != NULL && !basedefense) {
				continue;
			}

			if (!infantry->IsTeamRecruitable || !infantry->Is_Weapon_Equipped() || !infantry->IsAutocreateRecruitable ||
					(!infantry->Current_Mission_Control().IsRecruitable && Session.Type == GAME_NORMAL)) continue;
			if (exempt && infantry->Mission == MISSION_HUNT) continue;

			/*
			**	Don't allow a response if it doesn't have a weapon that will affect the
			**	enemy object.
			*/
			WarheadTypeClass const * warhead = infantry->Get_Class_Weapon_Data(0)->Weapon->WarheadPtr;
			if (warhead == NULL || warhead->Armor_Modifier(enemy->TClass->Armor) == 0) {
				continue;
			}
			if (infantry->May_Never_Hit_Target(enemy)) continue;
			if (air && !Can_Answer_Aircraft(infantry, enemy)) continue;
			if (outside && Distance(infantry) > AIDefence::RESCUE_REACH_CELLS * CELL_LEPTON) continue;

			/*
			**	Don't try to help if the building is on another planet.
			*/
			if (!Map.Is_Same_Cell_Zone(infantry->Destination_Coord().As_Cell(), Destination_Coord().As_Cell(), infantry->Class->MZone, infantry->Is_Moving_Onto_Bridge(), false, false)) continue;

			/*
			**	Find the amount of threat that this unit can apply to the
			**	enemy.
			*/
			int threat = infantry->Rescue_Mission((AbstractClass *)enemy);

			/*
			**	If it can't apply any threat then do just skip it and do not
			**	add it to the list.
			*/
			if (!threat) {
				continue;
			}

			/*
			**	Greatly increase the threat value if this unit is already assigned to protect
			**	the target.
			*/
			if (ArchiveTarget == this) {
				threat *= 100;
			}

			/*
			**	If the value returned is negative then this unit is already
			**	assigned to fighting the enemy, so subtract its value from
			**	the enemy's desired value.
			*/
			if (threat < 0) {
				desired += threat;
				continue;
			}

			able++;
			if (count < ARRAY_SIZE(defender)) {
				defender[count] = infantry;
				value[count] = threat;
				count++;
				continue;
			}

			if (threat > weakest) {
				int newweakest = threat;

				for (int lp = 0; lp < count; lp++) {
					if (value[lp] == weakest) {
						value[lp] = threat;
						defender[lp] = (FootClass *) infantry;
						continue;
					}
					if (value[lp] < newweakest) {
						newweakest = value[lp];
					}
				}
				weakest = newweakest;
			}
		}
	}

	/*
	**	Loop through the units looking for those who are capable of going
	**	on a rescue mission.
	*/
	for (index = 0; index < Units.Count() && desired > 0; index++) {
	 	UnitClass * unit = Units[index];
		if (unit != NULL && unit->IsActive && unit->Owner() == Owner()) {

			/*
			**	Never recruit sticky guard units to defend a base.
			*/
			bool basedefense = unit->Team != NULL && unit->Team->Class->IsBaseDefense;
			if (unit->Team != NULL && !basedefense) {
				continue;
			}

			if (!unit->IsTeamRecruitable || !unit->Is_Weapon_Equipped() || !unit->IsAutocreateRecruitable ||
					(!unit->Current_Mission_Control().IsRecruitable && Session.Type == GAME_NORMAL)) continue;
			if (exempt && unit->Mission == MISSION_HUNT) continue;

			/*
			**	Don't allow a response if it doesn't have a weapon that will affect the
			**	enemy object.
			*/
			WarheadTypeClass const * warhead = unit->Get_Class_Weapon_Data(0)->Weapon->WarheadPtr;
			if (warhead == NULL || warhead->Armor_Modifier(enemy->TClass->Armor) == 0) {
				continue;
			}
			if (unit->May_Never_Hit_Target(enemy)) continue;
			if (air && !Can_Answer_Aircraft(unit, enemy)) continue;
			if (outside && Distance(unit) > AIDefence::RESCUE_REACH_CELLS * CELL_LEPTON) continue;

			/*
			**	Don't try to help if the building is on another planet.
			*/
			if (!Map.Is_Same_Cell_Zone(unit->Destination_Coord().As_Cell(), Destination_Coord().As_Cell(), unit->Class->MZone, unit->Is_Moving_Onto_Bridge(), false, false)) continue;

			/*
			**	Find the amount of threat that this unit can apply to the
			**	enemy.
			*/
			int threat = unit->Rescue_Mission((AbstractClass *)enemy);

			/*
			**	If it can't apply any threat then do just skip it and do not
			**	add it to the list.
			*/
			if (!threat) {
				continue;
			}

			/*
			**	Greatly increase the threat value if this unit is already assigned to protect
			**	the target.
			*/
			if (threat > 0 && ArchiveTarget == this) {
				threat *= 10;
			}

			/*
			**	If the value returned is negative then this unit is already
			**	assigned to fighting the enemy, so subtract its value from
			**	the enemy's desired value.
			*/
			if (threat < 0) {
				desired += threat;
				continue;
			}

			able++;
			if (count < ARRAY_SIZE(defender)) {
				defender[count] = unit;
				value[count] = threat;
				count++;
				continue;
			}
			if (threat > weakest) {
				int newweakest = threat;

				for (int lp = 0; lp < count; lp ++) {
					if (value[lp] == weakest) {
						value[lp] = threat;
						defender[lp] = (FootClass *) unit;
						continue;
					}
					if (value[lp] < newweakest) {
//					if (value[count] < newweakest) {
						newweakest = value[lp];
					}
				}
				weakest = newweakest;
			}
		}
	}

	if (desired > 0) {

		/*
		**	Sort the defenders by value, this doesn't take very long and will
		**	help the closest defenders to respond.
		*/
		int lp;
		for (lp = 0; lp < count - 1; lp ++) {
			for (int lp2 = lp + 1; lp2 < count; lp2++) {
				if (value[lp] < value[lp2]) {

					value[lp] 	^= value[lp2];
					value[lp2]	^= value[lp];
					value[lp]	^= value[lp2];

					FootClass *temp;
					temp				= defender[lp];
					defender[lp]	= defender[lp2];
					defender[lp2]  = temp;
				}
			}
		}

		int const limit = outside ? AIDefence::Rescue_Limit(able) : count;
		for (lp = 0; lp < count && lp < limit; lp ++) {
			bool basedefense = defender[lp]->Team != NULL && defender[lp]->Team->Class->IsBaseDefense;
			if (air) {
				// Guard area keeps them tethered here rather than chasing the aircraft home.
				defender[lp]->Assign_Mission(MISSION_GUARD_AREA);
				defender[lp]->ArchiveTarget = this;
			} else if (Percent_Chance(66) && !basedefense) {
				defender[lp]->Assign_Mission(MISSION_RESCUE);
				defender[lp]->ArchiveTarget = this;
			} else {
				defender[lp]->Assign_Mission(MISSION_GUARD_AREA);
				defender[lp]->ArchiveTarget = this;
			}
			defender[lp]->Assign_Target((AbstractClass *)enemy);
			risktotal += defender[lp]->Risk();
			sent++;
			if (risktotal > desired) {
				break;
			}
		}
	}

	// Outside the base the half sent is the whole answer; asking again on the next hit would send the rest.
	if ((risktotal > desired || (outside && sent > 0)) && enemy->Is_Foot()) {
		((FootClass *)enemy)->BaseAttackTimer = TICKS_PER_MINUTE * Rule->BaseDefenseDelay;
		if (sent > 0) {
			AI_Log(House, "base defence: %d of %d able sent at %s%s, %d cells away", sent, able,
				enemy->TClass->Name(), air ? " (aircraft)" : "", Distance(enemy) / CELL_LEPTON);
		}
	} else if (sent > 0) {
		// Output only: the calls that fell short of the wanted strength, which set no pause and so repeat.
		AI_Log(House, "base defence: %d of %d able sent at %s%s, %d cells away, short of the wanted strength", sent, able,
			enemy->TClass->Name(), air ? " (aircraft)" : "", Distance(enemy) / CELL_LEPTON);
	} else if (exempt) {
		// Output only: a "new" computer logs every call, also one that sends nobody.
		AI_Log(House, "base defence: 0 of %d able sent at %s%s, %d cells away", able, enemy->TClass->Name(), air ? " (aircraft)" : "",
			Distance(enemy) / CELL_LEPTON);
	}
}


/***********************************************************************************************
 * TechnoClass::Is_Allowed_To_Retaliate -- Checks object to see if it can retaliate.           *
 *                                                                                             *
 *    This routine is called when this object has suffered some damage and it needs to know    *
 *    if it should fight back. The object that caused the damage is specifed as a parameter.   *
 *                                                                                             *
 * INPUT:   source   -- The points to the object that was the source of the damage applied     *
 *                      to this object.                                                        *
 *                                                                                             *
 * OUTPUT:  bool; Should retaliation occur?                                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/19/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Is_Allowed_To_Retaliate(TechnoClass const * source, WarheadTypeClass const * warhead) const
{
	if (!TClass->IsCanRetaliate) return(false);

	bool const player_rules = House->Is_Human_Player() && Is_Foot() && RTTI != RTTI_AIRCRAFT && RuleGate::Player_Answers_Fire();
	if (player_rules) {
		FootClass const * foot = (FootClass const *)this;
		MissionType const mission = CurrentMission;
		bool const ordered = Stance::Is_Ordered_Attack(foot->AttackOrderFrame >= 0, mission == MISSION_ATTACK);
		bool const guarding = mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || mission == MISSION_PATROL ||
			mission == MISSION_STICKY || mission == MISSION_AMBUSH || (mission == MISSION_ATTACK && !ordered);
		bool const move_ended = mission == MISSION_MOVE && foot->NavCom == NULL && !foot->Locomotion->Is_Moving();
		bool const engaged = TarCom != NULL && (ordered || In_Range(TarCom, What_Weapon_Should_I_Use(TarCom)));
		if (!Stance::Free_To_Answer(guarding, move_ended, TarCom != NULL, engaged)) return(false);
	} else if (House->Is_Human_Player() && TarCom != NULL) {
		return(false);
	}

	bool has_navqueue = Is_Foot() && ((FootClass const *)this)->NavCom != NULL;
	if (warhead != NULL && warhead->IsVeinhole && (!has_navqueue || !House->Is_Human_Player())) {
		return(true);
	}

	/*
	**	If there is no source of the damage, then retaliation cannot occur.
	*/
	if (source == NULL) return(false);

	// Chasing an attacker this unit recently gave up on as unreachable would only restart the chase.
	if (Is_Foot() && ((FootClass const *)this)->Recently_Unreachable(source)) return(false);

	/*
	**	If the mission precludes retaliation, then don't retaliate.
	*/
	if (!Current_Mission_Control().IsRetaliate) return(false);

	if (Is_Foot() && !Stance::Answers_Fire(((FootClass const *)this)->Stance, true)) return(false);

	/*
	**	If the source of the damage is an ally, then retaliation shouldn't
	**	occur either.
	*/
	if (LifeformThreat::Counts_As_Ally(House->Is_Ally(source), Hostile_Lifeform_To(House, source))) return(false);

	/*
	**	Only objects that have a damaging weapon are allowed to retaliate.
	*/
	if (Combat_Damage() <= 0 || !Is_Weapon_Equipped()) return(false);

	if (!Has_Weapon_That_May_Hit_Layer(source)) return(false);

	// Spraying back would only heal it.
	if (Is_Tiberium_Healer() && source->Is_Tiberium_Friendly()) return(false);

	/*
	**	If this is not equipped with a weapon that can attack the molester, then
	**	don't allow retaliation.
	*/
	TechnoTypeClass const * ttype = TClass;
	int which = What_Weapon_Should_I_Use((AbstractClass *)source);
	WeaponDataStruct const * wdata = Get_Class_Weapon_Data(which);
	if (wdata->Weapon == NULL) return(false);
	if (wdata->Weapon->WarheadPtr != NULL &&
		(wdata->Weapon->WarheadPtr->Armor_Modifier(source->TClass->Armor) == 0 ||
		 !wdata->Weapon->WarheadPtr->Can_Retaliate_Armor(source->TClass->Armor))) {
			return(false);
	}

	/*
	**	Tanya is not allowed to retaliate against buildings in the normal sense while in guard mode. That
	**	is, unless it is owned by the computer. Normally, Tanya can't do anything substantial to a building
	**	except to blow it up.
	*/
	if (House->Is_Human_Player() && source->RTTI == RTTI_BUILDING &&
			(RTTI == RTTI_INFANTRY && ((InfantryTypeClass const *)ttype)->IsBomber || Has_Ability(ABILITY_C4))) {
		return(false);
	}

	if (House->Is_Human_Player() && RTTI == RTTI_UNIT) {
		BuildingTypeClass const * deploys_into = ((UnitClass const *)this)->Class->DeploysInto;
		if (deploys_into != NULL && deploys_into->IsArtillary) {
			return(false);
		}
	}

	/*
	**	If a human house is not allowed to retaliate automatically, then don't
	*/
	if (House->Is_Human_Player() && !Rule->IsSmartDefense && RTTI != RTTI_BUILDING && !player_rules) {
		if (CurrentMission != MISSION_GUARD_AREA && CurrentMission != MISSION_GUARD && CurrentMission != MISSION_PATROL) {
			return(false);
		}
	}

	/*
	**	If this object is part of a team that prevents retaliation then don't allow retaliation.
	*/
	if (Is_Foot() && ((FootClass *)this)->Team != NULL && ((FootClass *)this)->Team->Class->IsSuicide) {
		return(false);
	}

	/*
	**	Compare potential threat of the current target and the potential new target. Don't retaliate
	**	if it is currently attacking the greater threat.
	*/
	if (!House->Is_Human_Player() && TarCom != NULL && TarCom->As_ObjectClass() != NULL) {
		if (Rulesets::Is_Definitive()) {
			if (TarCom == source) {
				return(false);
			}
			double cur_threat = Target_Threat((TechnoClass *)TarCom);
			double const src_threat = Target_Threat((TechnoClass *)source);
			if (In_Range(TarCom, What_Weapon_Should_I_Use(TarCom))) {
				cur_threat *= 1.35;
				if (RTTI == RTTI_UNIT) {
					UnitClass const * self_unit = static_cast<UnitClass const *>(this);
					UnitTypeClass const * ut = self_unit->Class;
					if (ut != NULL && (!ut->IsTurretEquipped || ut->IsLockTurret)) {
						int const cone = std::max(ReverseMove::Arc_From_Degrees(ut->TurretArc), (int)DIR_STEP_16);
						DirType const toward = ::Direction(Center_Coord(), TarCom->Center_Coord());
						if (ReverseMove::In_Arc(PrimaryFacing.Current().Facing, toward.Facing, cone)
							|| (self_unit->Locomotion != NULL && self_unit->Locomotion->Is_Moving())) {
							cur_threat *= 1.35;
						}
					}
				}
				if (cur_threat >= src_threat) {
					return(false);
				}
			} else if (cur_threat > src_threat) {
				return(false);
			}
		} else if (Target_Threat((TechnoClass *)TarCom) > Target_Threat((TechnoClass *)source)) {
			return(false);
		}
	}

	/*
	**	All checks passed, so return that retaliation is allowed.
	*/
	return(true);
}


/***********************************************************************************************
 * TechnoClass::Get_Ownable -- Fetches the ownable bits for this object.                       *
 *                                                                                             *
 *    This routine will return the ownable bits for this object. The ownable bits represent    *
 *    the houses that are allowed to own this object.                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the ownable bits for this object.                                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Get_Ownable(void) const
{
	return(TClass->Get_Ownable());
}


/***********************************************************************************************
 * TechnoClass::Risk -- Fetches the risk associated with this object.                          *
 *                                                                                             *
 *    This routine is called when the risk value for this object needs to be determined.       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the risk value for this object.                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Risk(void) const
{
	TechnoTypeClass const *ttptr = TClass;
	if (ttptr != NULL) {
		return(ttptr->Risk);
	}

	return(0);
}


/***********************************************************************************************
 * TechnoClass::Tiberium_Load -- Fetches the current tiberium load percentage.                 *
 *                                                                                             *
 *    This routine will return the current Tiberium load (expressed as a fixed point fraction) *
 *    that this object currently contains. Typical implementor of this function would be       *
 *    the harvester. Any object that can return a non-zero value should derive from this       *
 *    function in order to return the appropriate value.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the current Tiberium load expressed as a fixed point number.          *
 *          0x0000   = empty                                                                   *
 *          0x0080   = half full                                                               *
 *          0x0100   = full                                                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
double TechnoClass::Tiberium_Load(void) const
{
	return(0.0);
}


/***********************************************************************************************
 * TechnoClass::Desired_Load_Dir -- Fetches loading parameters for this object.                *
 *                                                                                             *
 *    This routine is called when an object desires to load up on this object. The object      *
 *    desiring to load is specified. The cell that the loading object should move to is        *
 *    determined. The direction that this object should face is also calculated. This routine  *
 *    will be overridden by those objects that can actually load up passengers.                *
 *                                                                                             *
 * INPUT:   object   -- The object that is desiring to load up.                                *
 *                                                                                             *
 *          moveto   -- Reference to the cell that the loading object should move to before    *
 *                      the final load process occurs (this value will be filled in).          *
 *                                                                                             *
 * OUTPUT:  Returns with the direction that the transport object should face.                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
FacingType TechnoClass::Desired_Load_Dir(ObjectClass * , Cell & moveto) const
{
	moveto = CELL_NONE;
	return(FACING_N);
}


/***********************************************************************************************
 * TechnoClass::Pip_Count -- Fetches the number of pips to display on this object.             *
 *                                                                                             *
 *    This routine will return the number of pips to display on this object when the object    *
 *    is selected. The default condition is to return no pips at all. This routine is          *
 *    derived for those objects that can have pips.                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of pips to display on this object when selected.           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Pip_Count(void) const
{
	bool valid = false;
	double maximum, current;
	switch (TClass->PipScale) {

		case PIPSCALE_PASSENGERS:
			current = Cargo.Total_Size();
			maximum = TClass->Max_Passengers();
			valid = true;
			break;

		case PIPSCALE_AMMO:
			current = Ammo;
			maximum = TClass->MaxAmmo;
			valid = true;
			break;

		default:
			return(0);
	}

	if (valid) {
		int retval = TClass->Max_Pips() * (current / maximum) + 0.5;
		if (!retval && current > 0) retval = 1;
		return(retval);
	}

	return(0);
}


/***********************************************************************************************
 * TechnoClass::Fire_Direction -- Fetches the direction projectile fire will take.             *
 *                                                                                             *
 *    This routine will fetch the direction that a fired projectile will take. This is         *
 *    usually the facing of the object's weapon. This routine will be derived for the objects  *
 *    that have their weapon barrel facing a different direction than the body.                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the direction a fired projectile will take.                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
DirType TechnoClass::Fire_Direction(void) const
{
	return(Turret_Facing());
}


/***********************************************************************************************
 * TechnoClass::Response_Select -- Handles the voice response when selected.                   *
 *                                                                                             *
 *    This routine is called when a voice response to a select action is desired. This routine *
 *    should be overridden for any object that actually has a voice response.                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine can generate an audio response.                                    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
// Buildings (other than deployed vehicles) and civilians do not answer over the radio, so an ion storm leaves them clean.
static void Response_Voice(TechnoClass const * techno, VocType voc)
{
	bool radio = techno->What_Am_I() != RTTI_BUILDING || techno->Considered_Vehicle();
	if (radio && techno->What_Am_I() == RTTI_INFANTRY && static_cast<InfantryClass const *>(techno)->Class->IsCivilian) {
		radio = false;
	}
	if (radio) {
		Radio_Sound_Effect(voc);
	} else {
		Sound_Effect(voc);
	}
}


static TypeList<int> const & Response_Voice_List(TechnoClass const * techno, TypeList<int> const TechnoTypeClass::* member)
{
	if (techno->What_Am_I() == RTTI_BUILDING) {
		BuildingTypeClass const * btype = static_cast<BuildingClass const *>(techno)->Class;
		if (btype != NULL && DeployedVehicle::Is_Deployed_Vehicle_Flags(true, btype->UndeploysInto != NULL, btype->IsConstructionYard)) {
			return(btype->UndeploysInto->*member);
		}
	}
	return(techno->TClass->*member);
}


void TechnoClass::Response_Select(void)
{
	if (AllowVoice) UnitChatter::Building_Select(this);
	if (AllowVoice && UnitChatter::Response(this, UnitChatter::RESPONSE_SELECT)) {
		return;
	}
	TypeList<int> const & voices = Response_Voice_List(this, &TechnoTypeClass::VoiceSelect);
	if (AllowVoice && voices.Count()) {
		Response_Voice(this, (VocType)voices.Pick(NonCriticalRandomNumber));
	}
}


/***********************************************************************************************
 * TechnoClass::Response_Move -- Handles the voice response to a movement request.             *
 *                                                                                             *
 *    This routine is called when a voice response to a movement order is desired. This        *
 *    routine should be overridden for any object that actually has a voice response.          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This can generate an audio response.                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Response_Move(void)
{
	if (AllowVoice && UnitChatter::Response(this, UnitChatter::RESPONSE_MOVE)) {
		return;
	}
	TypeList<int> const & voices = Response_Voice_List(this, &TechnoTypeClass::VoiceMove);
	if (AllowVoice && voices.Count()) {
		Response_Voice(this, (VocType)voices.Pick(NonCriticalRandomNumber));
	}
}


/// <summary>
/// Plays the type's own voice for a capture, enter, deploy or harvest order.
/// </summary>
/// <returns>bool; Was the order answered? If not, the move voice answers it.</returns>
bool TechnoClass::Response_Order(MissionType mission)
{
	TypeList<int> const TechnoTypeClass::* member = NULL;
	switch (mission) {
		case MISSION_CAPTURE: member = &TechnoTypeClass::VoiceCapture; break;
		case MISSION_ENTER: member = &TechnoTypeClass::VoiceEnter; break;
		case MISSION_UNLOAD: member = &TechnoTypeClass::VoiceDeploy; break;
		case MISSION_HARVEST: member = &TechnoTypeClass::VoiceHarvest; break;
		default: return(false);
	}

	TypeList<int> const & voices = Response_Voice_List(this, member);
	if (!AllowVoice || voices.Count() == 0) {
		return(false);
	}
	Response_Voice(this, (VocType)voices.Pick(NonCriticalRandomNumber));
	return(true);
}


/***********************************************************************************************
 * TechnoClass::Response_Attack -- Handles the voice response when given attack order.         *
 *                                                                                             *
 *    This routine is called when a voice response to an attack order is desired. This routine *
 *    should be overridden for any object that actually have a voice response.                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This can generate an audio response.                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Response_Attack(void)
{
	if (AllowVoice && UnitChatter::Response(this, UnitChatter::RESPONSE_ATTACK)) {
		return;
	}
	TypeList<int> const & voices = Response_Voice_List(this, &TechnoTypeClass::VoiceAttack);
	if (AllowVoice && voices.Count()) {
		Response_Voice(this, (VocType)voices.Pick(NonCriticalRandomNumber));
	}
}


bool TechnoClass::Keeps_Player_Attack(void) const
{
	return(Rule->PlayerAttackKeepsTarget && House->Is_Human_Player() && (CurrentMission == MISSION_ATTACK || MissionQueue == MISSION_ATTACK));
}


bool TechnoClass::Can_Retain_Auto_Target(bool require_range) const
{
	if (TarCom == NULL || Keeps_Player_Attack()) {
		return(TarCom != NULL);
	}
	TechnoClass const * tar_techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TarCom);
	CellClass const * tar_cell = &Map[TarCom->Center_Coord()];

	bool healed_friendly = false;
	if (Combat_Damage() < 0) {
		healed_friendly = (!Can_Heal_Target(tar_techno) || tar_techno->HealthRatio >= Rule->ConditionGreen);
	}
	if (!healed_friendly && RTTI == RTTI_INFANTRY && Is_Tiberium_Healer()) {
		if (tar_techno != NULL && tar_techno->Is_Tiberium_Friendly() && House->Is_Ally(tar_techno) && tar_techno->HealthRatio >= Rule->ConditionGreen) {
			healed_friendly = true;
		}
	}

	auto make_slot = [&](int which) {
		AutoTarget::SlotState state;
		WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
		if (weapon != NULL) {
			state.Equipped = true;
			if (weapon->Bullet != NULL) {
				state.AntiAir = weapon->Bullet->IsAntiAircraft;
				state.AntiGround = weapon->Bullet->IsAntiGround;
			}
			state.IonSensitive = weapon->IsIonSensitive;
			state.InRange = In_Range(TarCom, which);
		}
		return state;
	};

	AutoTarget::TargetContext ctx;
	ctx.KeepsPlayerAttack = false;
	ctx.HasTarget = true;
	ctx.Truce = (tar_techno != NULL && GameModes::Truce_Between(House, tar_techno->House));
	ctx.UnsensedCloak = (tar_techno != NULL && tar_techno->Visual_Character(true, House) == VISUAL_HIDDEN
		&& !tar_cell->Is_Sensed(House->HeapID) && tar_techno->House != House
		&& (Combat_Damage() > 0 || !tar_techno->House->Is_Ally(House)));
	ctx.HealedFriendly = healed_friendly;
	ctx.TargetInAir = TarCom->In_Air();
	ctx.TargetOnGround = WallTarget::Target_On_Ground(TarCom->On_Ground(), TarCom->What_Am_I() == RTTI_CELL);
	ctx.IonStormActive = IonStormClass::Is_Ion_Storm_Active();
	ctx.RequireRange = require_range;
	ctx.Primary = make_slot(0);
	ctx.Secondary = make_slot(1);
	ctx.CheckTertiary = (RTTI == RTTI_UNIT && !TClass->IsTertiaryIndependent);
	if (ctx.CheckTertiary) {
		ctx.Tertiary = make_slot(TertiaryWeapon::Slot);
	}
	return AutoTarget::Can_Retain_Auto_Target(ctx);
}


/***********************************************************************************************
 * TechnoClass::Target_Something_Nearby -- Handles finding and assigning a nearby target.      *
 *                                                                                             *
 *    This routine will search for a nearby target and assign it to this object's TarCom.      *
 *    The method to use when scanning for a target is controlled by the parameter passed.      *
 *                                                                                             *
 * INPUT:   threat   -- The threat control parameter used to control the range searched. The   *
 *                      only values recognized are THREAT_RANGE and THREAT_AREA.               *
 *                                                                                             *
 * OUTPUT:  Was a suitable target acquired and assigned to the TarCom?                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Target_Something_Nearby(Coord const & coord, ThreatType threat)
{
	threat = ThreatType(threat & (THREAT_RANGE|THREAT_AREA));

	/*
	**	Determine that if there is an existing target it is still legal
	**	and within range.
	*/
	/*
	**	A target the player ordered attacked is kept even while out of range. The attack
	**	order waits in the mission queue until the unit is ready to take it (it is still
	**	braking, or finishing a shot), and the old mission must not clear the target in the
	**	meantime, or the attack starts with nothing to attack.
	*/
	bool player_attack = Keeps_Player_Attack();
	if (TarCom != NULL && !player_attack) {
		TechnoClass const * tar_techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TarCom);
		CellClass const * tar_cell = &Map[TarCom->Center_Coord()];

		bool healed_friendly = false;
		if (Combat_Damage() < 0) {
			healed_friendly = (!Can_Heal_Target(tar_techno) || tar_techno->HealthRatio >= Rule->ConditionGreen);
		}
		if (!healed_friendly && RTTI == RTTI_INFANTRY && Is_Tiberium_Healer()) {
			if (tar_techno != NULL && tar_techno->Is_Tiberium_Friendly() && House->Is_Ally(tar_techno) && tar_techno->HealthRatio >= Rule->ConditionGreen) {
				healed_friendly = true;
			}
		}

		bool const guard_healer_range = (Heal_Kind() != HealerTriage::KIND_NONE && CurrentMission == MISSION_GUARD
			&& Distance_To(TarCom) <= CELL_LEPTON * Rule->HealerGuardRange);

		auto make_slot = [&](int which) {
			AutoTarget::SlotState state;
			WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
			if (weapon != NULL) {
				state.Equipped = true;
				if (weapon->Bullet != NULL) {
					state.AntiAir = weapon->Bullet->IsAntiAircraft;
					state.AntiGround = weapon->Bullet->IsAntiGround;
				}
				state.IonSensitive = weapon->IsIonSensitive;
				state.InRange = In_Range(TarCom, which) || guard_healer_range;
			}
			return state;
		};

		AutoTarget::TargetContext ctx;
		ctx.KeepsPlayerAttack = player_attack;
		ctx.HasTarget = true;
		ctx.Truce = (tar_techno != NULL && GameModes::Truce_Between(House, tar_techno->House));
		ctx.UnsensedCloak = (tar_techno != NULL && tar_techno->Visual_Character(true, House) == VISUAL_HIDDEN
			&& !tar_cell->Is_Sensed(House->HeapID) && tar_techno->House != House
			&& (Combat_Damage() > 0 || !tar_techno->House->Is_Ally(House)));
		ctx.HealedFriendly = healed_friendly;
		ctx.TargetInAir = TarCom->In_Air();
		ctx.TargetOnGround = WallTarget::Target_On_Ground(TarCom->On_Ground(), TarCom->What_Am_I() == RTTI_CELL);
		ctx.IonStormActive = IonStormClass::Is_Ion_Storm_Active();
		ctx.RequireRange = (threat & THREAT_RANGE) != 0;
		ctx.Primary = make_slot(0);
		ctx.Secondary = make_slot(1);
		ctx.CheckTertiary = (RTTI == RTTI_UNIT && !TClass->IsTertiaryIndependent);
		if (ctx.CheckTertiary) {
			ctx.Tertiary = make_slot(TertiaryWeapon::Slot);
		}
		if (!AutoTarget::Can_Retain_Auto_Target(ctx)) {
			Assign_Target(NULL);
		} else if (Rule->HealerEscort && tar_techno != NULL && House->Is_Ally(tar_techno)
			&& (Combat_Damage() < 0 || (Is_Tiberium_Healer() && tar_techno->Is_Tiberium_Friendly()))) {
			if (Is_Foot() && static_cast<FootClass const *>(this)->Recently_Unreachable(TarCom)) {
				Assign_Target(NULL);
			} else if (tar_techno->HealthRatio > Rule->ConditionRed && TClass->IsCanPassiveAcquire) {
				AbstractClass * candidate = Greatest_Threat(threat, coord, false);
				TechnoClass const * challenger = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)candidate);
				if (challenger != NULL && challenger != tar_techno && House->Is_Ally(challenger)) {
					HealerTriage::Patient const cur_info = Make_Patient_Info(this, tar_techno, coord);
					HealerTriage::Patient const chal_info = Make_Patient_Info(this, challenger, coord);
					if (HealerTriage::Should_Preempt(cur_info, HealerTriage::Patient_Score(cur_info), chal_info, HealerTriage::Patient_Score(chal_info))) {
						Assign_Target(candidate);
					}
				}
			}
		}
	}

	/*
	**	If there is no target, then try to find one and assign it as
	**	the target for this unit.
	*/
	if (TarCom == NULL && TClass->IsCanPassiveAcquire) {
		Assign_Target(Greatest_Threat(threat, coord, false));
	}

	/*
	**	Return with answer to question: Does this unit now have a target?
	*/
	return(TarCom != NULL);
}


// A vehicle whose tertiary weapon works as an automated turret (TertiaryIndependent=, tertiary.h).
bool TechnoClass::Has_Independent_Tertiary(void) const
{
	return(RTTI == RTTI_UNIT && TClass->IsTertiaryIndependent && Rule != NULL && Rule->TertiaryWeapons
		&& Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon != NULL);
}


// Could the tertiary weapon engage this object now, apart from rearming: its projectile can hit it, its
// warhead hurts its armour, it is in range, not hidden by a cloak, and inside the arc the weapon covers.
bool TechnoClass::Tertiary_Can_Hit(TechnoClass const * target) const
{
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon;
	if (weapon == NULL || weapon->WarheadPtr == NULL || target == NULL) {
		return(false);
	}
	if (weapon->WarheadPtr->Armor_Modifier(target->Class_Of()->Armor) <= 0) {
		return(false);
	}
	FireErrorType const fire = TechnoClass::Can_Fire((AbstractClass *)target, TertiaryWeapon::Slot);
	if (fire == FIRE_CANT || fire == FIRE_ILLEGAL || fire == FIRE_RANGE) {
		return(false);
	}
	if (Has_Contact_Tertiary()) {
		return(!Contact_Weapon_Spares(target) && Tertiary_Touches(target, true));
	}
	return(TertiaryWeapon::In_Arc((int)PrimaryFacing.Current().As_Dir256(), (int)Direction((AbstractClass const *)target).As_Dir256(), TClass->TertiaryArc, weapon->IsOmniFire));
}


// A vehicle whose independent tertiary weapon is a contact weapon on its nose (TertiaryWhileMoving=, tertiary.h).
bool TechnoClass::Has_Contact_Tertiary(void) const
{
	return(TClass->IsTertiaryWhileMoving && Has_Independent_Tertiary());
}


// Is a hit of this vehicle's with this warhead one of its contact weapon's?
bool TechnoClass::Is_Contact_Bite(WarheadTypeClass const * warhead) const
{
	return(warhead != NULL && Has_Contact_Tertiary() && Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon->WarheadPtr == warhead);
}


// The structures a contact weapon never harms: laser fences, their posts and firestorm wall sections (tertiary.h Wall_Part).
bool TechnoClass::Contact_Weapon_Spares(ObjectClass const * object)
{
	if (object == NULL || object->RTTI != RTTI_BUILDING) {
		return(false);
	}
	BuildingTypeClass const * type = static_cast<BuildingClass const *>(object)->Class;
	return(TertiaryWeapon::Wall_Part(type->IsLaserFence, type->IsLaserFencePost, type->IsFirestormWall));
}


bool TechnoClass::Tertiary_Contact_Ready(void) const
{
	FootClass const * foot = (FootClass const *)this;
	TunnelLocomotionClass const * tunnel = dynamic_cast<TunnelLocomotionClass const *>(foot->Locomotion.GetInterfacePtr());
	return(!IsFalling && TertiaryWeapon::Contact_Ready(foot->Locomotion->Can_Fire() == FIRE_OK,
		tunnel != NULL && tunnel->Is_Emerging(), Cloak != UNCLOAKED && TClass->IsDecloakToFire));
}


// Does the contact weapon reach the target, a structure by any cell of its footprint? With `in_arc` the same
// point must also lie inside the weapon's arc. `where` receives the point, a structure's nearest such cell.
bool TechnoClass::Tertiary_Touches(AbstractClass const * target, bool in_arc, Coord * where) const
{
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon;
	if (weapon == NULL || target == NULL) {
		return(false);
	}
	int const reach = TertiaryWeapon::Contact_Reach(weapon->Range);
	int const facing = (int)PrimaryFacing.Current().As_Dir256();
	Coord const center = Center_Coord();
	auto touches = [&](Coord const & at) {
		return(TertiaryWeapon::Within_Contact(at.X - center.X, at.Y - center.Y, at.Z - center.Z, reach)
			&& (!in_arc || TertiaryWeapon::In_Arc(facing, (int)::Direction(center, at).As_Dir256(), TClass->TertiaryArc, weapon->IsOmniFire)));
	};

	BuildingClass const * building = target->RTTI == RTTI_BUILDING ? static_cast<BuildingClass const *>(target) : NULL;
	if (building == NULL) {
		if (where != NULL) {
			*where = target->Center_Coord();
		}
		return(touches(target->Center_Coord()));
	}
	int best = INT_MAX;
	for (Cell const * list = building->Occupy_List(); list != NULL && *list != REFRESH_EOL; list++) {
		Coord at = Cell(building->PositionCell + *list).As_Coord();
		at.Z = building->PositionCoord.Z;
		if (!touches(at)) {
			continue;
		}
		if (where == NULL) {
			return(true);
		}
		int const distance = (at.X - center.X) * (at.X - center.X) + (at.Y - center.Y) * (at.Y - center.Y);
		if (distance < best) {
			best = distance;
			*where = at;
		}
	}
	return(best != INT_MAX);
}


// May the contact weapon work on the wall in this cell now: of a kind it is made for, an enemy's, in reach and inside the arc.
bool TechnoClass::Tertiary_Chews(CellClass const * cell) const
{
	if (cell == NULL || cell->Overlay == OVERLAY_NONE) {
		return(false);
	}
	bool const has_owner = WallTarget::Owner_Index_Valid((int)cell->Owner, Houses.Count()) && Houses[cell->Owner] != NULL;
	HouseClass const * owner = has_owner ? Houses[cell->Owner] : NULL;
	return(TertiaryWeapon::Chews_Wall(OverlayTypes[cell->Overlay]->IsWall, TClass->TertiaryChewsWalls.Is_In_List((int)cell->Overlay), has_owner,
			has_owner && House->Is_Ally(owner),
			has_owner && LifeformThreat::Passive_Owner_Skipped(owner->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL, false),
			has_owner && GameModes::Truce_Between(House, owner))
		&& Tertiary_Touches(cell, true));
}


// What the contact weapon should work on: the vehicle's own order target when it is an enemy in the bite, else the
// best enemy there by the engine's target evaluation, else the enemy wall of a kind in TertiaryChewsWalls= most nearly ahead.
AbstractClass * TechnoClass::Tertiary_Contact_Threat(void) const
{
	TechnoClass const * ordered = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TarCom);
	if (ordered != NULL && ordered != this && ordered->IsActive && !ordered->IsInLimbo && ordered->Strength > 0
		&& !LifeformThreat::Counts_As_Ally(House->Is_Ally(ordered), Hostile_Lifeform_To(House, ordered)) && Tertiary_Can_Hit(ordered)) {
		return((AbstractClass *)ordered);
	}
	if (TClass->IsNoAutoFire && (House->Is_Human_Player() || Rulesets::Is_Definitive())) {
		return(NULL);
	}

	ThreatType const method = ThreatType(THREAT_RANGE | THREAT_INFANTRY | THREAT_VEHICLES | THREAT_BUILDINGS);
	int const mask = (1 << RTTI_BUILDING) | (1 << RTTI_INFANTRY) | (1 << RTTI_UNIT) | (1 << RTTI_AIRCRAFT);
	int const facing = (int)PrimaryFacing.Current().As_Dir256();
	Coord const center = Center_Coord();
	Cell const origin = center.As_Cell();
	int const radius_max = std::max(0, TertiaryWeapon::Contact_Reach(Weapon_Range(TertiaryWeapon::Slot))) / CELL_LEPTON + 1;

	TechnoClass const * best = NULL;
	int best_value = -1;
	CellClass const * wall = NULL;
	int wall_off = INT_MAX;
	for (int radius = 0; radius <= radius_max; radius++) {
		for (int y = -radius; y <= radius; y++) {
			for (int x = -radius; x <= radius; x++) {
				Cell const cell = origin + Cell(x, y);
				if (std::max(std::abs(x), std::abs(y)) != radius || !Map.In_Radar(cell)) {
					continue;
				}
				CellClass const * cellptr = &Map[cell];
				for (int deck = 0; deck < 2; deck++) {
					for (ObjectClass const * object = cellptr->Cell_Occupier(deck != 0); object != NULL; object = object->Next) {
						TechnoClass const * techno = object != this ? Dynamic_Cast<TechnoClass const *>(object) : NULL;
						int value = 0;
						// The reach test is this weapon's own, so the evaluation is asked without a range.
						if (techno != NULL && Tertiary_Can_Hit(techno) && Evaluate_Object(method, mask, -1, techno, value, -1, COORD_NONE, true)
							&& TertiaryWeapon::Better_Candidate(value, best_value)) {
							best = techno;
							best_value = value;
						}
					}
				}
				if (Tertiary_Chews(cellptr)) {
					int const off = TertiaryWeapon::Bearing_Off(facing, (int)::Direction(center, cellptr->Center_Coord()).As_Dir256());
					if (off < wall_off) {
						wall = cellptr;
						wall_off = off;
					}
				}
			}
		}
	}
	return(best != NULL ? (AbstractClass *)best : (AbstractClass *)wall);
}


// One bite at a wall, through the damage the engine gives a wall hit. The warhead needs no Wall=yes, which would
// also make the weapon damage the bridge it fights on.
void TechnoClass::Tertiary_Chew_Wall(CellClass * cell)
{
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon;
	int strength = (int)(House->FirepowerBias * FirepowerBias * weapon->Attack);
	if (Has_Ability(ABILITY_FIREPOWER)) {
		strength = VeteranLogic::Firepower(strength, Rule->VeteranCombat);
	}

	int const burst_index = BurstIndex;
	BurstIndex = weapon->Burst;
	TertiaryArm = Rearm_Delay(TertiaryWeapon::Slot);
	BurstIndex = burst_index;

	Coord const at = cell->Center_Coord();
	if (weapon->Sound.Count() > 0) {
		Sound_Effect((VocType)weapon->Sound.Pick(SoundRandomSeed), at, WORLD_WEAPON, weapon->Name());
	}
	RollerFX::Bite(*this, cell);	// Render-only.
	cell->Reduce_Wall(TertiaryWeapon::Wall_Bite(strength));
	if (cell->Overlay == OVERLAY_NONE) {
		TertiaryTarget = NULL;
		TechnoClass::Remove_Target(cell);
	}
}


// The best enemy the independent tertiary weapon can engage, by the engine's own target evaluation
// (Evaluate_Cell and Evaluate_Object) limited to the weapon's range. Equal candidates keep the nearest.
AbstractClass * TechnoClass::Tertiary_Threat(void) const
{
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon;
	if (weapon == NULL || weapon->Bullet == NULL || weapon->WarheadPtr == NULL) {
		return(NULL);
	}
	if (TClass->IsNoAutoFire && (House->Is_Human_Player() || Rulesets::Is_Definitive())) {
		return(NULL);
	}

	int const range = Weapon_Range(TertiaryWeapon::Slot);
	if (range <= 0) {
		return(NULL);
	}

	int method_bits = THREAT_RANGE;
	int mask = 0;
	if (weapon->Bullet->IsAntiGround) {
		method_bits |= THREAT_INFANTRY | THREAT_VEHICLES | THREAT_BUILDINGS;
		mask |= (1 << RTTI_BUILDING) | (1 << RTTI_INFANTRY) | (1 << RTTI_UNIT) | (1 << RTTI_AIRCRAFT);
	}
	if (weapon->Bullet->IsAntiAircraft) {
		method_bits |= THREAT_AIR;
	}
	ThreatType const method = ThreatType(method_bits);

	TechnoClass const * best = NULL;
	int best_value = -1;
	auto consider = [&](TechnoClass const * object, int value) {
		if (object != NULL && TertiaryWeapon::Better_Candidate(value, best_value) && Tertiary_Can_Hit(object)) {
			best = object;
			best_value = value;
		}
	};

	if (method & THREAT_AIR) {
		int const air_mask = (1 << RTTI_AIRCRAFT) | (1 << RTTI_INFANTRY);
		if (Phase2_Optimisations) {
			for (int layer = 0; layer < 2; layer++) {
				std::vector<TechnoClass *> const & technos = (layer == 0) ? SimCache::Layer_Top_Technos() : SimCache::Layer_Air_Technos();
				for (size_t ti = 0; ti < technos.size(); ti++) {
					TechnoClass const * object = technos[ti];
					if (object == NULL || object == this) {
						continue;
					}
					bool const jumper = object->RTTI == RTTI_INFANTRY && ((InfantryClass const *)object)->Class->IsJumpJet;
					if (object->RTTI != RTTI_AIRCRAFT && !jumper) {
						continue;
					}
					if (object->RTTI == RTTI_AIRCRAFT && !CarryallRules::Air_Scan_Accepts(true, ((AircraftClass const *)object)->Is_Low_Loaded_Carryall())) {
						continue;
					}
					int value = 0;
					if (object->IsDown && object->In_Which_Layer() != LAYER_GROUND && Evaluate_Object(method, air_mask, range, object, value, -1, COORD_NONE, true)) {
						consider(object, value);
					}
				}
			}
		} else {
			for (int layer = 0; layer < 2; layer++) {
				DynamicVectorClass<ObjectClass *> const & objects = Map.Layer[layer == 0 ? LAYER_TOP : LAYER_AIR];
				for (int index = 0; index < objects.Count(); index++) {
					TechnoClass const * object = Dynamic_Cast<TechnoClass *>(objects[index]);
					if (object == NULL || object == this) {
						continue;
					}
					bool const jumper = object->RTTI == RTTI_INFANTRY && ((InfantryClass const *)object)->Class->IsJumpJet;
					if (object->RTTI != RTTI_AIRCRAFT && !jumper) {
						continue;
					}
					if (object->RTTI == RTTI_AIRCRAFT && !CarryallRules::Air_Scan_Accepts(true, ((AircraftClass const *)object)->Is_Low_Loaded_Carryall())) {
						continue;
					}
					int value = 0;
					if (object->IsDown && object->In_Which_Layer() != LAYER_GROUND && Evaluate_Object(method, air_mask, range, object, value, -1, COORD_NONE, true)) {
						consider(object, value);
					}
				}
			}
		}
	}

	if (mask != 0) {
		bool const has_low_carryall = (mask & (1 << RTTI_AIRCRAFT)) && Has_Low_Loaded_Carryall();

		Cell const origin = Center_Coord().As_Cell();
		int const radius_max = range / CELL_LEPTON + 1;
		for (int radius = 0; radius <= radius_max; radius++) {
			for (int y = -radius; y <= radius; y++) {
				for (int x = -radius; x <= radius; x++) {
					if (std::max(std::abs(x), std::abs(y)) != radius) {
						continue;
					}
					Cell const cell = origin + Cell(x, y);
					if (!Map.In_Radar(cell)) {
						continue;
					}
					TechnoClass const * object = NULL;
					int value = 0;
					if (Evaluate_Cell(method, mask, cell, range, &object, value, -1, true)) {
						consider(object, value);
					}
				}
			}
			if (has_low_carryall) {
				Scan_Low_Loaded_Carryalls_At_Ring(this, method, mask, range, -1, origin, radius, false,
					[&](AircraftClass const * air, int value) {
						consider(air, value);
					});
			}
		}
	}

	return((AbstractClass *)best);
}


// The automated turret of an independent tertiary weapon. It keeps its own target, never touches TarCom,
// the mission or the destination, and uses its own rearm timer. Everything it reads is synced state.
void TechnoClass::Tertiary_AI(void)
{
	FootClass const * foot = (FootClass const *)this;
	bool const disabled = IsInLimbo || IsInTransport || Strength == 0 || Is_Immobilized() || foot->IsDeploying || foot->CurrentTube >= TUBE_FIRST
		|| !foot->Locomotion->Is_Powered();
	bool const contact = Has_Contact_Tertiary();
	if (!TertiaryWeapon::Operational(foot->Stance, disabled) || (contact && !Tertiary_Contact_Ready())) {
		TertiaryTarget = NULL;
		return;
	}

	CellClass * wall = contact && Is_Target_Cell(TertiaryTarget) ? static_cast<CellClass *>(TertiaryTarget) : NULL;
	if (wall != NULL) {
		if (!Tertiary_Chews(wall)) {
			TertiaryTarget = NULL;
			wall = NULL;
		}
	} else if (TertiaryTarget != NULL) {
		TechnoClass const * target = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TertiaryTarget);
		bool const alive = target != NULL && target->IsActive && !target->IsInLimbo && target->Strength > 0;
		bool const ally = alive && LifeformThreat::Counts_As_Ally(House->Is_Ally(target), Hostile_Lifeform_To(House, target));
		bool const hidden = alive && target->Visual_Character(true, House) == VISUAL_HIDDEN
			&& !Map[target->Center_Coord()].Is_Sensed(House->HeapID) && target->House != House;
		bool const in_range = alive && In_Range(TertiaryTarget, TertiaryWeapon::Slot);
		if (!TertiaryWeapon::Keeps_Target(alive, ally, hidden, in_range, alive && Tertiary_Can_Hit(target))) {
			TertiaryTarget = NULL;
		}
	}

	// A contact weapon goes on looking while it works on anything but the vehicle's own order target.
	bool const settled = TertiaryTarget != NULL && (!contact || TertiaryTarget == TarCom);
	if (TertiaryWeapon::Scan_Due(settled, TertiaryScan)) {
		TertiaryScan = TertiaryWeapon::Scan_Delay(Fetch_ID());
		AbstractClass * const found = contact ? Tertiary_Contact_Threat() : Tertiary_Threat();
		if (TertiaryTarget == NULL || TertiaryWeapon::Contact_Switches(wall != NULL, TertiaryTarget->RTTI == RTTI_BUILDING,
				TertiaryTarget == TarCom, found != NULL && found == TarCom,
				found != NULL && !Is_Target_Cell(found) && found->RTTI != RTTI_BUILDING)) {
			TertiaryTarget = found;
		}
	}

	if (TertiaryTarget == NULL || TertiaryArm != 0 || (!contact && foot->Locomotion->Can_Fire() != FIRE_OK)) {
		return;
	}
	if (TechnoClass::Can_Fire(TertiaryTarget, TertiaryWeapon::Slot) != FIRE_OK) {
		return;
	}
	if (contact) {
		Benchplay_Bite(*this, TertiaryTarget);
	}
	if (Is_Target_Cell(TertiaryTarget)) {
		Tertiary_Chew_Wall(static_cast<CellClass *>(TertiaryTarget));
		return;
	}

	if (contact) {
		RollerFX::Bite(*this, TertiaryTarget);	// Render-only, while the target still stands.
	}

	// Fire_At aims by TarCom; the order target is put back at once, with the main barrel's aim and recoil.
	DirType const pitch = BarrelPitch.Desired();
	bool const recoil = IsInRecoilState;
	TertiaryShooter = this;
	TertiaryHeldTarCom = TarCom;
	TertiaryHeldDetached = false;
	TarCom = TertiaryTarget;
	TechnoClass::Fire_At(TertiaryTarget, TertiaryWeapon::Slot);
	AbstractClass * const order_target = TertiaryHeldTarCom;
	bool const order_detached = TertiaryHeldDetached;
	TertiaryShooter = NULL;
	TertiaryHeldTarCom = NULL;
	TertiaryHeldDetached = false;
	TarCom = order_target;
	if (IsActive) {
		BarrelPitch.Set_Desired(pitch);
		IsInRecoilState = recoil;
		if (order_detached) {
			Assign_Target(NULL);
			if (Has_Suspended_Mission()) {
				Restore_Mission();
			}
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Exit_Object -- Causes specified object to leave this object.                   *
 *                                                                                             *
 *    This routine is called when there is an attached object that should detach and leave     *
 *    this object. Typical of this would be the refinery and APC.                              *
 *                                                                                             *
 * INPUT:   object   -- The object that is trying to leave this object.                        *
 *                                                                                             *
 * OUTPUT:  Was the object successfully launched from this object? Failure might indicate that *
 *          there is insufficient room to detach the specified object.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/24/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Exit_Object(TechnoClass *)
{
	return(0);
}


/***********************************************************************************************
 * TechnoClass::Is_Ready_To_Random_Animate -- Determines if the object should random animate.  *
 *                                                                                             *
 *    This will examine this object to determine if it is time and ready to perform some       *
 *    kind of random animation.                                                                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is it time to perform an random animation?                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/19/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Is_Ready_To_Random_Animate(void) const
{
	return(IdleTimer == 0);
}


/***********************************************************************************************
 * TechnoClass::Assign_Destination -- Assigns movement destination to the object.              *
 *                                                                                             *
 *    This routine is called when the object needs to have a new movement destination          *
 *    assigned. This routine must be overridden since at this level, movement is not allowed.  *
 *                                                                                             *
 * INPUT:   destination -- The destination to assign to this object.                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/24/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Assign_Destination(AbstractClass *, bool)
{
}


/***********************************************************************************************
 * TechnoClass::Enter_Idle_Mode -- Object enters its default idle condition.                   *
 *                                                                                             *
 *    This routine is called when the object should intelligently revert to an idle state.     *
 *    Typically this routine is called after some mission has completed. This routine must     *
 *    be overridden by the various object types. It is located at this level merely to provide *
 *    a virtual function entry point.                                                          *
 *                                                                                             *
 * INPUT:   initial  -- Is this called when the unit just leaves a factory or is initially     *
 *                      or is initially placed on the map?                                     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/24/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Enter_Idle_Mode(bool, bool)
{
	return(false);
}


/// <summary>
/// Draws the marks that stand for what the object is rather than what state it is in: the
/// cross worn by a healer and the insignia of a veteran or an elite. These are drawn whether
/// or not the object is selected, so the caller is responsible for testing that the player is
/// allied to its owner and may see it.
/// </summary>
/// <param name="bottomleft">The point the cargo pips would run from.</param>
/// <param name="center">The point the insignia is placed beside.</param>
void TechnoClass::Draw_Insignia(Point2D const & bottomleft, Point2D const & center, Rect const & rect) const
{
	ShapeSet const * pips1 = (ShapeSet const *)Class_Of()->PipShapes;
	int const pip_count = (pips1 != NULL) ? pips1->Get_Count() : 0;
	PipStyle::SpecialPipChoice const special = PipStyle::Resolve_Special_Pip(
		TClass->SpecialPipIndex, RTTI == RTTI_INFANTRY, Combat_Damage(), pip_count, UnitInd_Active());
	// Ring, Arrow and Outline draw the rank with their own marks, and in a larger group leave a soldier's trade and stance to the pointer.
	bool const look_mark = Has_Look_Mark(this);
	bool const details = !look_mark || !IsSelected || UnitInd_Close_Up(true, Map.HoverObject == this);
	if (special.Draw && details) {
		Point2D const xy = (RTTI == RTTI_BUILDING) ? (bottomleft + Point2D(6, -1)) : (bottomleft + Point2D(-5, 0));
		Point2D const draw_pos = xy + UIControls.Special_Pip_Offset(RTTI);
		if (special.UseHdMedic) {
			UnitInd_Medic(draw_pos, 1.0f);
		} else if (UnitInd_Active() && special.Frame >= PIP_EMPTY && special.Frame <= PIP_BLUE) {
			UnitInd_Pip(draw_pos, Hd_Pip(special.Frame));
		} else if (UnitInd_Active() && (special.Frame == PIP_VETERAN || special.Frame == PIP_ELITE || special.Frame == PIP_COUNT)) {
			UnitInd_Rank(draw_pos, special.Frame == PIP_COUNT ? UNITIND_RANK_DUMBASS : (special.Frame == PIP_ELITE ? UNITIND_RANK_ELITE : UNITIND_RANK_VETERAN));
		} else if (pips1 != NULL) {
			Draw_Fallback_Pip_Shape(pips1, special.Frame, draw_pos, rect);
		}
	}

	PipEnum veterancy_shape = PIP_NONE;
	if (Veterancy.Is_Veteran()) {
		veterancy_shape = PIP_VETERAN;
	}
	if (Veterancy.Is_Elite()) {
		veterancy_shape = PIP_ELITE;
	}
	if (Veterancy.Is_Dumbass()) {
		veterancy_shape = PIP_COUNT;
	}
	if (veterancy_shape != PIP_NONE && !look_mark) {
		Point2D drawpoint = center + UIControls.Veterancy_Pip_Offset(RTTI);
		if (UnitInd_Active()) {
			UnitInd_Rank(drawpoint, veterancy_shape == PIP_COUNT ? UNITIND_RANK_DUMBASS : (veterancy_shape == PIP_ELITE ? UNITIND_RANK_ELITE : UNITIND_RANK_VETERAN));
		} else {
			Draw_Shape(*LogicalSurface, *NormalDrawer, pips1, veterancy_shape, drawpoint, rect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
		}
	}

	/*
	**	RA2-style tech structure feedback (render only): an injured soldier being healed by its
	**	house's captured Tech Hospital wears the medic red cross (PIPS.SHP), pulsing, opposite
	**	the veterancy insignia; a damaged vehicle being repaired by a captured Tech Mech Bay
	**	shows the turning repair wrench used on buildings (WRENCH.SHP).
	*/
	char const stance_mark = (Is_Foot() ? Stance::Mark(((FootClass const *)this)->Stance) : 0) != 0 ? Stance::Mark(((FootClass const *)this)->Stance) : ((CurrentMission == MISSION_STICKY || (Is_Foot() && ((FootClass const *)this)->On_Sticky_Post())) ? 'H' : 0);
	if (details && Stance::Shows_Mark(stance_mark, House == PlayerPtr && RTTI != RTTI_BUILDING, Strength > 0, HeightAGL >= -4)) {
		char const text[2] = {stance_mark, 0};
		if (!(UnitInd_Active() && UnitInd_Text(center + Point2D(0, 20), text, stance_mark == 'F' ? 0xF4F8FC : 0xFFE866, 9.0f, 1))) {
			Plain_Text_Print(text, *LogicalSurface, rect, center + Point2D(0, 14), stance_mark == 'F' ? WHITE : YELLOW, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT), 0, 1);
		}
	}

	int const techheal = Tech_Heal_Indicator(this);
	if (techheal == 1) {
		if ((Frame % 30) < 22) {
			if (UnitInd_Active()) {
				UnitInd_Medic(center + Point2D(-6, 2), 1.0f);
			} else {
				Draw_Shape(*LogicalSurface, *NormalDrawer, pips1, PIP_MEDIC, center + Point2D(-6, 2), rect, ShapeFlags_Type(SHAPE_WIN_REL|SHAPE_CENTER));
			}
		}
	} else if (techheal == 2 && UnitInd_Active()) {
		UnitInd_Wrench(center + Point2D(-12, -2), Spawner_Render_Clock_Ms(), true);
	} else if (techheal == 2 && BuildingTypeClass::WrenchShapes != NULL) {
		int frame = Options.Normalize_Delay(14) / 4;
		if (frame < 2) frame = 2;
		Draw_Shape(*LogicalSurface, *MouseDrawer, (ShapeSet const *)BuildingTypeClass::WrenchShapes, 6 * (Frame % frame) / (frame - 1), center + Point2D(-12, -2), rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA));
	}

	// Sole Survivor's shrinking zone: the seconds left before an object outside the zone is destroyed (display only).
	int zone_seconds = 0;
	if (Strength > 0 && ZoneMode::Exposed_Seconds(this, zone_seconds)) {
		char zone_text[12];
		sprintf(zone_text, "!%d", zone_seconds);
		if (!(UnitInd_Active() && UnitInd_Text(center + Point2D(0, -20), zone_text, 0xFF6858, 10.0f, 1))) {
			Plain_Text_Print(zone_text, *LogicalSurface, rect, center + Point2D(0, -26), RED, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT), 0, 1);
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Draw_Pips -- Draws the transport pips and other techno graphics.               *
 *                                                                                             *
 *    This routine is used to render the small transportation pip (occupant feedback graphic)  *
 *    used for transporter object. It will also display if the techno object is "primary"      *
 *    if necessary.                                                                            *
 *                                                                                             *
 * INPUT:   x,y   -- The pixel coordinate for the center of the first pip. Subsequent pips     *
 *                   are drawn rightward.                                                      *
 *                                                                                             *
 *          window-- The window that pip clipping is relative to.                              *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/08/1995 JLB : Created.                                                                 *
 *   10/06/1995 JLB : Displays the team group number.                                          *
 *   09/10/1996 JLB : Medic hack for red pip.                                                  *
 *=============================================================================================*/
void TechnoClass::Draw_Pips(Point2D const & bottomleft, Point2D const & center, Rect const & rect) const
{
	Point2D offset(4, 2);
	Point2D xy = bottomleft + Point2D(6, -1);

	ShapeSet const * pip_shapes = (ShapeSet const *)Class_Of()->PipShapes;
	ShapeSet const * pips2 = (ShapeSet const *)Class_Of()->Pip2Shapes;

	if (RTTI != RTTI_BUILDING) {
		xy = bottomleft + Point2D(-5, 0);
		offset = Point2D(4, 0);
		pip_shapes = pips2;
	}

	/*
	**	Transporter type objects have a different graphic representation for the pips. The
	**	pip color represents the type of occupant.
	*/
	if (TClass->Max_Passengers() > 0) {
		ObjectClass const * object = Cargo.Attached_Object();
		int remaining = (object != NULL) ? object->TClass->Size : 0;

		for (int index = 0; index < Class_Of()->Max_Pips(); index++) {
			PipEnum pip = PIP_EMPTY;

			if (object != NULL) {
				pip = PIP_GREEN;
				if (object->RTTI == RTTI_INFANTRY) {
					pip = ((InfantryClass *)object)->Class->Pip;
				}

				// A passenger claims as many pips as it claims hold space.
				if (PassengerSize::Pip_Done(remaining)) {
					object = object->Next;
					remaining = (object != NULL) ? object->TClass->Size : 0;
				}
			}
			if (UnitInd_Active()) {
				UnitInd_Pip(xy + offset * index, Hd_Pip(pip));
			} else {
				Draw_Shape(*LogicalSurface, *NormalDrawer, pip_shapes, pip, xy + offset * index, rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
			}
		}

	} else if (RTTI == RTTI_INFANTRY && ((InfantryClass const *)this)->Is_Mine_Layer()) {
		// The mines a soldier still carries.
		InfantryClass const * infantry = (InfantryClass const *)this;
		for (int index = 0; index < infantry->Class->MaxMines; index++) {
			PipEnum const pip = (index < infantry->Mines) ? PIP_GREEN : PIP_EMPTY;
			if (UnitInd_Active()) {
				UnitInd_Pip(xy + offset * index, Hd_Pip(pip));
			} else {
				Draw_Shape(*LogicalSurface, *NormalDrawer, pip_shapes, pip, xy + offset * index, rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
			}
		}

	} else if (Has_Spawner()) {
		int const total_slots = SpawnInitialized ? static_cast<int>(SpawnNodes.size()) : ((TClass != NULL) ? TClass->SpawnsNumber : 0);
		SpawnManager::PipDisplay const disp = SpawnManager::Pip_Display(total_slots, Spawn_Docked_Count());
		for (int index = 0; index < disp.TotalPips; index++) {
			PipEnum const pip = (index < disp.FilledPips) ? PIP_GREEN : PIP_EMPTY;
			if (UnitInd_Active()) {
				UnitInd_Pip(xy + offset * index, Hd_Pip(pip));
			} else {
				Draw_Shape(*LogicalSurface, *NormalDrawer, pip_shapes, pip, xy + offset * index, rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
			}
		}

	} else {

		/*
		**	Display number of how many attached objects there are. This is also used
		**	to display the fullness rating for a harvester.
		*/
		int pips = Pip_Count();

		/*
		**	Check if it's a harvester, to show the right type of pips for the
		**	various minerals it could have harvested.
		*/
		if (RTTI == RTTI_UNIT && TClass->PipScale == PIPSCALE_TIBERIUM) {
			Draw_Load_Pips(bottomleft, rect);
		}

		/*
		**
		*/
		else if (TClass->PipScale == PIPSCALE_AMMO) {
			int const wrap = TClass->PipWrap;
			int const visible = (wrap > 0) ? std::min(pips, wrap) : std::min(pips, Class_Of()->Max_Pips());
			for (int index = 0; index < visible; index++) {
				int const level = (wrap > 0) ? ((pips - 1 - index) / wrap) : 0;
				if (UnitInd_Active()) {
					UnitInd_Pip(xy + offset * index - Point2D(0, 3), UNITIND_PIP_AMMO + level);
				} else if (pips2 != NULL && pips2->Get_Count() > 0) {
					int const frame = std::clamp(static_cast<int>(PIP2_AMMO) + level, 0, pips2->Get_Count() - 1);
					Draw_Shape(*LogicalSurface, *NormalDrawer, pips2, frame, xy + offset * index - Point2D(0, 3), rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
				}
			}

		}
		/*
		**
		*/
		else if (RTTI == RTTI_BUILDING && TClass->PipScale == PIPSCALE_TIBERIUM) {
			StorageClass const & held = (TClass->Capacity > 0) ? Storage : House->Tiberium;
			Draw_Resource_Pip_Row(xy, offset, rect, pip_shapes, Class_Of()->Max_Pips(), held, pips, ((BuildingClass const *)this)->Class->IsWeeder);
		}

		/*
		**
		*/
		else if (TClass->PipScale == PIPSCALE_CHARGE) {
			for (int index = 0; index < Class_Of()->Max_Pips(); index++) {
				if (UnitInd_Active()) {
					UnitInd_Pip(xy + offset * index, index < pips ? UNITIND_PIP_GREEN : UNITIND_PIP_EMPTY);
				} else {
					Draw_Shape(*LogicalSurface, *NormalDrawer, pip_shapes, index < pips ? 1 : 0, xy + offset * index, rect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL));
				}
			}
		}
	}

	Draw_Insignia(bottomleft, center, rect);

	/*
	**	Display whether this unit is a leader unit or not.
	*/
	if (RTTI != RTTI_BUILDING) {
		Draw_Text_Overlay(bottomleft + Point2D(-10, 10), bottomleft, rect);
	}

	/*
	**	Display what group this unit belongs to. This corresponds to the team
	**	number assigned with the <CTRL> key.
	*/
	if (Group >= 0 && Group < 10) {
		int group = Group + 1;
		bool const has_pips = Class_Of()->Max_Pips() || (RTTI == RTTI_INFANTRY && ((InfantryClass const *)this)->Is_Mine_Layer()) || Has_Spawner();
		if (group == 10) group = 0;

		char group_text[12];
		sprintf(group_text, "%d", group < 10 ? group : 0);

		Point2D const group_offset = UIControls.Group_Number_Offset(RTTI, has_pips);
		if (!(UnitInd_Active() && UnitInd_Text(bottomleft + PipOffsets::Hd_Group_Text_Offset(group_offset), group_text, 0xF4F8FC, 9.0f, 1))) {
			Plain_Text_Print(group_text, *LogicalSurface, rect, bottomleft + group_offset, WHITE, TBLACK, TextPrintType(TPF_FULLSHADOW|TPF_EFNT), 0, 1);
		}
	}
}


/// <summary>
/// Draws a harvester's load as its row of pips, blue for the share of blue Tiberium, from the
/// pip origin Draw_Pips uses for a unit.
/// </summary>
void TechnoClass::Draw_Load_Pips(Point2D const & bottomleft, Rect const & rect) const
{
	if (TClass->Capacity <= 0) {
		return;
	}
	ShapeSet const * pip_shapes = (ShapeSet const *)Class_Of()->Pip2Shapes;
	Point2D const xy = bottomleft + Point2D(-5, 0);
	Point2D const offset(4, 0);
	bool const is_weeder = (RTTI == RTTI_UNIT && ((UnitClass const *)this)->Class->IsToVeinHarvest);
	int const max_pips = Class_Of()->Max_Pips();
	int const total_pips = ResourcePips::Compute_Total_Pips(Storage.Get_Total_Amount(), TClass->Capacity, max_pips);
	Draw_Resource_Pip_Row(xy, offset, rect, pip_shapes, max_pips, Storage, total_pips, is_weeder);
}


/// <summary>
/// Draws the text that is overlaid on top of the object.
/// This routine handles the power output and drain figures shown against a building that
/// generates power, and the "Primary" tag worn by a leader object. The tag is abbreviated
/// when the building is too narrow to carry the whole word.
/// </summary>
/// <param name="point2">The point the text is centered on.</param>
void TechnoClass::Draw_Text_Overlay(Point2D const & point1, Point2D const & point2, Rect const & cliprect) const
{
	if (RTTI == RTTI_BUILDING && ((BuildingClass*)this)->Class->Power > 0) {
		char buffer[128];
		sprintf(buffer, Fetch_String(TXT_POWER_DRAIN), House->Power_Output(), House->Power_Drain());
		bool const low = House->Power_Drain() > House->Power_Output();
		bool drawn = false;
		if (UnitInd_Active()) {
			// Two centred lines under the footprint's near corner, clear of the building's body and the brackets.
			std::string readout;
			int start = 0, length = 0;
			for (int line = 0; UnitIndLogic::Line_Of(buffer, line, start, length); line++) {
				if (line > 0) readout += '\n';
				readout += UnitIndLogic::Tidy_Readout(std::string(buffer + start, (size_t)length));
			}
			drawn = UnitInd_Text(((BuildingClass const *)this)->Readout_Point(point2), readout.c_str(), low ? 0xFF6858 : 0xF4F8FC, BuildingClass::READOUT_TEXT_SIZE, 1);
		}
		if (!drawn) {
			Plain_Text_Print(buffer, *LogicalSurface, cliprect, point2, WHITE, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT), 0, 1);
		}
	}

	/*
	**	Display whether this unit is a leader unit or not.
	*/
	if (IsLeader) {
		int pritext = TXT_PRIMARY;

		if (RTTI == RTTI_BUILDING) {
			if (((BuildingClass *)this)->Class->Width() == 1) {
				pritext = TXT_PRI;
			}
		}
		if (!(UnitInd_Active() && UnitInd_Text(point2 + Point2D(0, 6), Fetch_String(pritext), 0xFFE866, 9.5f, 1))) {
			Plain_Text_Print(pritext, *LogicalSurface, cliprect, point2, WHITE, TBLACK, TextPrintType(TPF_CENTER|TPF_FULLSHADOW|TPF_EFNT), 0, 1);
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Find_Docking_Bay -- Searches for a close docking bay.                          *
 *                                                                                             *
 *    This routine will be used to find a building that can serve as a docking bay. The        *
 *    closest building that qualifies will be returned. If no building could be found then     *
 *    return with NULL.                                                                        *
 *                                                                                             *
 * INPUT:   b  -- The structure type to look for.                                              *
 *                                                                                             *
 *          friendly -- Allow searching for allied buildings as well.                          *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the building that can serve as the best docking bay.     *
 *                                                                                             *
 * WARNINGS:   This routine might return NULL even if there are buildings of the specified     *
 *             type available. This is the case when the building(s) are currently busy and    *
 *             cannot serve as a docking bay at the moment.                                    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1995 JLB : Created.                                                                 *
 *   08/13/1995 JLB : Recognizes the "IsLeader" method of building preference.                 *
 *=============================================================================================*/
BuildingClass * TechnoClass::Find_Docking_Bay(BuildingTypeClass const * b, bool friendly, bool evenoccupied) const
{
	BuildingClass * best = 0;

	bool const civ_aerial_harv = (RTTI == RTTI_UNIT
		&& static_cast<UnitClass const *>(this)->Class->IsAerialHarvester
		&& House != NULL && House->Class != NULL && House->Class->IsMultiplayPassive
		&& b != NULL && b->IsAerialRefinery);

	/*
	**	First check to see if there are ANY buildings of the specified
	**	type in this house's inventory (or skip when allied bays or civilian aerial docks are allowed).
	*/
	if (friendly || civ_aerial_harv || House->BQuantity.Value(b->HeapID) != 0) {
		long long bestval = -1;

		/*
		**	Loop through all the buildings and find the one that matches the specification
		**	and is willing to dock with this object.
		*/
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];

			/*
			**	Check to see if the building qualifies (preliminary scan).
			*/
			bool const owner_ok = civ_aerial_harv
				? true
				: (friendly ? building->House->Is_Ally(this) : building->House == House);
			if (building != NULL &&
				owner_ok &&
				!building->IsInLimbo &&
				building->Class == b &&
				(!evenoccupied || building->Has_Free_Dock(const_cast<TechnoClass *>(this))) &&
				(RTTI == RTTI_AIRCRAFT || civ_aerial_harv || Map.Is_Same_Cell_Zone(Destination_Coord().As_Cell(), building->Center_Coord().As_Cell(), TClass->MZone, Is_Moving_Onto_Bridge(), false, false)) &&
				((TechnoClass *)this)->Transmit_Message(RADIO_CAN_LOAD, building) == RADIO_ROGER) {

				/*
				**	If the building qualifies and this building is better than the
				**	last qualifying building (as rated by distance), then record
				**	this building and keep scanning.
				*/
				// Squared lepton distance overflows an int past about 181 cells.
				Coord here = Center_Coord();
				Coord there = building->Center_Coord();
				long long dx = here.X - there.X;
				long long dy = here.Y - there.Y;
				long long dist = (dx * dx) + (dy * dy);
				if (bestval == -1 || dist < bestval || building->IsLeader) {
					best = building;
					bestval = dist;
				}
			}
		}
	}
	return(best);
}


/***********************************************************************************************
 * TechnoClass::Find_Exit_Cell -- Finds an appropriate exit cell for this object.              *
 *                                                                                             *
 *    This routine is called when an object would like to exit from this (presumed) transport. *
 *    A suitable cell should be returned by this routine. The specified object will probably   *
 *    be unloaded at that cell.                                                                *
 *                                                                                             *
 * INPUT:   techno   -- Pointer to the object that would like to unload. This is used to       *
 *                      determine suitability for placement.                                   *
 *                                                                                             *
 * OUTPUT:  Returns with the cell that is recommended for object exit.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/12/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
Cell TechnoClass::Find_Exit_Cell(TechnoClass const *) const
{
	return(Docking_Coord().As_Cell());
}


/***********************************************************************************************
 * TechnoClass::Refund_Amount -- Returns with the money to refund if this object is sold.      *
 *                                                                                             *
 *    This routine is used by the selling back mechanism in order to credit the owning house   *
 *    with some refund credits. The value returned is the credits to refund to the owner.      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the credits to refund to the owner.                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/13/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Refund_Amount(void) const
{
	int cost = TClass->Cost_Of(House);

	if (House->Is_Human_Player()) {
		cost = cost * Rule->RefundPercent;
	}
	return(DamageKeys::Refund_Or_Default(TClass->Soylent, cost));
}


/***********************************************************************************************
 * TechnoClass::Anti_Air -- Determines the anti-aircraft strength of the object.               *
 *                                                                                             *
 *    This routine will calculate and return the anti-aircraft strength of this object.        *
 *    Typical users of this strength value is the base defense expert system AI.               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the anti-aircraft defense value of this object. The value returned    *
 *          is an abstract number to be used for relative comparisons only.                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/02/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Anti_Air(void) const
{
	if (Is_Weapon_Equipped()) {

		WeaponTypeClass const * weapon = PrimaryWeapon;
		if (AIFix::Anti_Air_Secondary() && Rule->AIAntiAirSecondWeapon && (weapon->Bullet == NULL || !weapon->Bullet->IsAntiAircraft) && SecondaryWeapon != NULL) {
			weapon = SecondaryWeapon;
		}
		BulletTypeClass const * bullet = weapon->Bullet;
		WarheadTypeClass const * warhead = weapon->WarheadPtr;

		if (bullet != NULL && warhead != NULL && bullet->IsAntiAircraft && weapon->ROF > 0) {
			int value = ((weapon->Attack * warhead->Modifier[ARMOR_ALUMINUM]) * weapon->Range) / weapon->ROF;

			if (TClass->Is_Two_Shooter()) {
				value *= 2;
			}
			return(value/50);
		}
	}
	return(0);
}


/***********************************************************************************************
 * TechnoClass::Anti_Armor -- Determines the anti-armor strength of the object.                *
 *                                                                                             *
 *    This routine is used to examine and calculate the anti-armor strength of this object.    *
 *    Typical user user of this would be the expert system base defense AI.                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the relative anti-armor combat value for this object. The value       *
 *          is abstract and is only to be used in relative comparisons.                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/02/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Anti_Armor(void) const
{
	if (Is_Weapon_Equipped()) {
		WeaponTypeClass const * weapon = PrimaryWeapon;
		if (!WallTarget::Can_Evaluate_Anti_Value(
			weapon != NULL,
			weapon != NULL && weapon->Bullet != NULL,
			weapon != NULL && weapon->WarheadPtr != NULL,
			weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsAntiGround,
			weapon != NULL ? weapon->ROF : 0)) {
			return(0);
		}

		BulletTypeClass const * bullet = weapon->Bullet;
		WarheadTypeClass const * warhead = weapon->WarheadPtr;
		int mrange = std::min(weapon->Range, 4 * CELL_LEPTON);

		int value = ((weapon->Attack * warhead->Modifier[ARMOR_STEEL]) * mrange * warhead->SpreadFactor) / weapon->ROF;
		if (TClass->Is_Two_Shooter()) {
			value *= 2;
		}
		if (bullet->IsInaccurate) {
			value /= 2;
		}
		return(value/50);
	}
	return(0);
}


/***********************************************************************************************
 * TechnoClass::Anti_Infantry -- Calculates the anti-infantry strength of this object.         *
 *                                                                                             *
 *    This routine is used to determine the anti-infantry strength of this object. The         *
 *    typical user of this routine is the expert system base defense AI.                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the anti-infantry strength of this object. The value returned is      *
 *          abstract and should only be used for relative comparisons.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/02/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int TechnoClass::Anti_Infantry(void) const
{
	if (Is_Weapon_Equipped()) {
		WeaponTypeClass const * weapon = PrimaryWeapon;
		if (!WallTarget::Can_Evaluate_Anti_Value(
			weapon != NULL,
			weapon != NULL && weapon->Bullet != NULL,
			weapon != NULL && weapon->WarheadPtr != NULL,
			weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsAntiGround,
			weapon != NULL ? weapon->ROF : 0)) {
			return(0);
		}

		BulletTypeClass const * bullet = weapon->Bullet;
		WarheadTypeClass const * warhead = weapon->WarheadPtr;
		int mrange = std::min(weapon->Range, 4 * CELL_LEPTON);

		int value = ((weapon->Attack * warhead->Modifier[ARMOR_NONE]) * mrange * warhead->SpreadFactor) / weapon->ROF;
		if (TClass->Is_Two_Shooter()) {
			value *= 2;
		}
		if (bullet->IsInaccurate) {
			value /= 2;
		}
		return(value/50);
	}
	return(0);
}


static bool Looks_For_Local_Player(TechnoClass const * looker)
{
	if (looker == NULL || looker->House == NULL || PlayerPtr == NULL) {
		return(false);
	}
	if (looker->House->Is_Player_Control()) {
		return(true);
	}
	if (((1 << PlayerPtr->HeapID) & looker->LimpetType) != 0) {
		return(true);
	}
	if ((looker->House->RadarSpied & (1 << PlayerPtr->HeapID)) != 0) {
		return(true);
	}
	return(looker->House->Is_Ally(PlayerPtr) && Rule->IsAllyReveal);
}


/// <summary>
/// Fetches the sight range this object's type gives it at its rank, before any bonus.
/// </summary>
/// <returns>Returns with the sight range in cells.</returns>
int TechnoClass::Rank_Sight_Range(void) const
{
	return(VeteranLogic::Rank_Sight(TClass->SightRange, TClass->VeteranSight, TClass->EliteSight, Veterancy.Is_Veteran(), Veterancy.Is_Elite()));
}


int TechnoClass::Look_Range(void) const
{
	int sight_increase = 10 * (Get_Coord().Z / Rule->LeptonsPerSightIncrease);
	int sight_range = Rank_Sight_Range() * (sight_increase * 0.01 + 1.0);
	if (Has_Ability(ABILITY_SIGHT) && Rule->VeteranSight != 0.0) {
		sight_range = VeteranLogic::Sight_Range(sight_range, Rule->VeteranSight);
	}
	return(IonStormClass::Sim_Sight_Range(std::min(sight_range, 10)));
}


void TechnoClass::Discover_Seen_Objects(int sight_range)
{
	if (ScenarioInit || Session.Type != GAME_NORMAL || PlayerPtr == NULL) {
		return;
	}
	if (RTTI != RTTI_AIRCRAFT && !IsLocked) {
		return;
	}
	if (!Looks_For_Local_Player(this)) {
		return;
	}
	if (sight_range <= 0) {
		return;
	}
	sight_range = std::min(sight_range, 10);

	Cell here = Center_Coord().As_Cell();
	if (Phase2_Optimisations) {
		SimCache::Ensure_Techno_Sectors();
		bool any_new_seen = false;
		auto bucket_has_unseen = [&](SimCache::TechnoSectorBucket const & bucket) {
			for (size_t e = 0; e < bucket.Entries.size(); e++) {
				TechnoClass * techno = bucket.Entries[e].Object;
				if (techno == NULL || techno == this || !techno->IsActive || techno->IsInLimbo || techno->IsOwnedByPlayer || techno->IsDiscoveredByPlayer) {
					continue;
				}
				if (::Distance(here, techno->Center_Coord().As_Cell()) <= sight_range) {
					return(true);
				}
			}
			return(false);
		};

		int const x0 = here.X - sight_range;
		int const x1 = here.X + sight_range;
		int const y0 = here.Y - sight_range;
		int const y1 = here.Y + sight_range;

		int const across = SimCache::Sectors_Across();
		if (x0 < 0 || x1 >= across << SimCache::SECTOR_SHIFT || y0 < 0 || y1 >= across << SimCache::SECTOR_SHIFT) {
			any_new_seen = bucket_has_unseen(SimCache::Out_Of_Bounds_Bucket());
		}
		if (!any_new_seen) {
			int const sx0 = std::max(0, x0 >> SimCache::SECTOR_SHIFT);
			int const sx1 = std::min(across - 1, x1 >> SimCache::SECTOR_SHIFT);
			int const sy0 = std::max(0, y0 >> SimCache::SECTOR_SHIFT);
			int const sy1 = std::min(across - 1, y1 >> SimCache::SECTOR_SHIFT);
			for (int sy = sy0; sy <= sy1 && !any_new_seen; sy++) {
				for (int sx = sx0; sx <= sx1; sx++) {
					if (bucket_has_unseen(SimCache::Sector_Bucket(sx, sy))) {
						any_new_seen = true;
						break;
					}
				}
			}
		}
		if (!any_new_seen) {
			return;
		}
	}
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * techno = Technos[index];
		if (techno == NULL || techno == this || !techno->IsActive || techno->IsInLimbo || techno->IsOwnedByPlayer || techno->IsDiscoveredByPlayer) {
			continue;
		}
		if (::Distance(here, techno->Center_Coord().As_Cell()) <= sight_range) {
			techno->Revealed(PlayerPtr);
		}
	}
}


void TechnoClass::Revealed_If_Seen_By_Player(void)
{
	if (IsDiscoveredByPlayer || IsOwnedByPlayer || ScenarioInit || Session.Type != GAME_NORMAL || PlayerPtr == NULL) {
		return;
	}

	Cell here = Center_Coord().As_Cell();
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * looker = Technos[index];
		if (looker == NULL || looker == this || !looker->IsActive || looker->IsInLimbo) {
			continue;
		}
		if (looker->RTTI != RTTI_AIRCRAFT && !looker->IsLocked) {
			continue;
		}
		if (!Looks_For_Local_Player(looker)) {
			continue;
		}
		int range = looker->Look_Range();
		if (range > 0 && ::Distance(here, looker->Center_Coord().As_Cell()) <= range) {
			Revealed(PlayerPtr);
			return;
		}
	}
}


/***********************************************************************************************
 * TechnoClass::Look -- Performs a look around (map reveal) action.                            *
 *                                                                                             *
 *    This routine will reveal the map around this object.                                     *
 *                                                                                             *
 * INPUT:   incremental -- This parameter can enable a more efficient map reveal logic.        *
 *                         If it is absolutely known that the object has only moved one        *
 *                         cell from its previous location that it performed a Look() at,      *
 *                         then set this parameter to TRUE. It will only perform the look      *
 *                         check on the perimeter cells.                                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine is slow, try to call it only when necessary.                       *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/14/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void TechnoClass::Look(bool incremental, bool dontmap)
{
	if (IsInLimbo) {
		return;
	}

	if (IsLocked && (!House->Class->IsMultiplayPassive || Session.Type == GAME_NORMAL)) {
		int sight_increase = 10 * (Get_Coord().Z / Rule->LeptonsPerSightIncrease);
		if (sight_increase > SightIncrease) {
			incremental = false;
		}
		SightIncrease = sight_increase;

		int sight_range = Rank_Sight_Range() * (SightIncrease * 0.01 + 1.0);
		if (Has_Ability(ABILITY_SIGHT) && Rule->VeteranSight != 0.0) {
			sight_range = VeteranLogic::Sight_Range(sight_range, Rule->VeteranSight);
		}

		/*
		**	Dust storms cut sight (the same reduction Look_Range reports).
		*/
		sight_range = IonStormClass::Sim_Sight_Range(std::min(sight_range, 10));

		if (sight_range) {
			HouseClass * house = House;
			bool limpet_seen = ((1 << PlayerPtr->HeapID) & LimpetType) != 0;
			if (!limpet_seen && Session.Type != GAME_NORMAL && Rule->IsAllyReveal && LimpetType != 0) {
				for (int i = 0; i < Houses.Count(); i++) {
					if (Houses[i] != NULL && Houses[i]->Is_Ally(PlayerPtr) && ((1 << Houses[i]->HeapID) & LimpetType) != 0) {
						limpet_seen = true;
						break;
					}
				}
			}
			if (limpet_seen) {
				house = PlayerPtr;
			}
			Map.Sight_From(PositionCoord, sight_range, house, incremental, dontmap, false, true, this);
			Discover_Seen_Objects(sight_range);
		}
	}
}


/// <summary>
/// Rocks the object in reaction to a nearby jolt.
/// This routine is called when something goes off near a voxel object, and it works out
/// how hard and in which direction the object should tip. A heavy object shrugs the jolt
/// off, and one far enough away is not disturbed at all.
/// </summary>
/// <param name="coord">Where the jolt came from.</param>
/// <param name="force">How violent the jolt was.</param>
void TechnoClass::Rock(Coord const & coord, float force)
{
	if (TClass->Voxel.VoxLib != NULL && !TClass->Voxel.VoxLib->Load_Failed()) {
		Coord pos = PositionCoord;
		Vector3 vec1;
		vec1.X = pos.X - coord.X;
		vec1.Y = coord.Y - pos.Y;
		vec1.Z = pos.Z - coord.Z;
		Vector3 vec2 = vec1;

		float theta = PrimaryFacing.Current().As_Radian();
		double sangle = std::sin(theta);
		double cangle = std::cos(theta);

		float dist1 = vec1.Length();

		float scale = (float)((0.04f - (double)dist1 * 0.000025f) * force / TClass->Weight);

		if (fabs(dist1) >= 0.00002 && scale >= 0.01f) {
			if (scale > 0.05f) {
				scale = 0.05f;
			}

			vec2.Z = 0.0;
			vec1 = Normalize(vec2);

			dist1 = (float)(vec1.X * cangle + vec1.Y * sangle);
			vec2.X = (float)-(vec1.Z * sangle);
			vec2.Y = (float)+(vec1.Z * cangle);
			vec2.Z = (float)((vec1.X * sangle) - (vec1.Y * cangle));
			float dist2 = vec2.Length();
			// This flips the sign of dist2, so it decides which way the object
			// rocks, and that reaches the multiplayer checksum.
			if (fabs(cangle * dist1 - sangle * dist2 - vec1.X) > 0.0002 || fabs(cangle * dist2 + sangle * dist1 - vec1.Y) > 0.0002) {
				dist2 = -dist2;
			}
			RockingForwardsPerFrame = (float)((double)dist1 * scale / 2.0);
			RockingSidewaysPerFrame = (float)-((double)dist2 * scale);
		}
	}
}


/// <summary>
/// Handles the rocking of the object for one frame.
/// This routine tips the object a little further along whatever rocking motion it was
/// given, holds it back from tipping over entirely, and then eases it toward level again
/// so the disturbance dies away. An object that is sinking ignores all of this and simply
/// keels forward.
/// </summary>
void TechnoClass::Rocking_AI(void)
{
	bool sideways_was_positive = AngleRotatedSideways > 0.00002;
	bool sideways_was_negative = AngleRotatedSideways < -0.00002;

	if (IsSinking) {
		if (AngleRotatedForwards < (float)DEG_TO_RAD(45)) {
			AngleRotatedForwards += 0.03;
		}
		return;
	}

	if (IsRocking) {
		AngleRotatedForwards += RockingForwardsPerFrame;
		AngleRotatedSideways += RockingSidewaysPerFrame;
		return;
	}

	if (RockingSidewaysPerFrame != 0.0f) {

		AngleRotatedSideways += RockingSidewaysPerFrame;

		float angle = (float)DEG_TO_RAD(45);

		if (AngleRotatedSideways > angle) {
			AngleRotatedSideways = angle;
			RockingSidewaysPerFrame = 0.0f;
		} else if (AngleRotatedSideways < -angle) {
			AngleRotatedSideways = -angle;
			RockingSidewaysPerFrame = 0.0f;
		}

		if (sideways_was_positive) {
			if (RockingSidewaysPerFrame > 0.0f) {
				RockingSidewaysPerFrame -= 0.002f;
			} else {
				RockingSidewaysPerFrame -= 0.0050000002374872565;
			}
		} else {
			if (RockingSidewaysPerFrame < 0.0f) {
				RockingSidewaysPerFrame += 0.002f;
			} else {
				RockingSidewaysPerFrame += 0.0050000002374872565;
			}
		}

	} else {
		AngleRotatedSideways = 0.0f;
	}

	if ((sideways_was_positive && AngleRotatedSideways < 0.00002) || (sideways_was_negative && AngleRotatedSideways > -0.00002)) {
		RockingSidewaysPerFrame = 0.0f;
		AngleRotatedSideways = 0.0f;
	}

	bool forwards_was_positive = AngleRotatedForwards > 0.00002;
	bool forwards_was_negative = AngleRotatedForwards < -0.00002;

	if (RockingForwardsPerFrame != 0.0f) {

		AngleRotatedForwards += RockingForwardsPerFrame;

		float angle = (float)DEG_TO_RAD(45);

		FootClass *foot = dynamic_cast<FootClass *>(this);
		if (foot != NULL && ((FootClass *)this)->IsCrushing) {
			angle = (float)DEG_TO_RAD(18);
		}

		if (AngleRotatedForwards > angle) {
			AngleRotatedForwards = angle;
			RockingForwardsPerFrame = 0.0f;
		} else if (AngleRotatedForwards < -angle) {
			AngleRotatedForwards = -angle;
			RockingForwardsPerFrame = 0.0f;
		}

		if (forwards_was_positive) {
			if (RockingForwardsPerFrame > 0.0f) {
				RockingForwardsPerFrame -= 0.002f;
			} else {
				RockingForwardsPerFrame -= 0.0050000002374872565;
			}
		} else {
			if (RockingForwardsPerFrame < 0.0f) {
				RockingForwardsPerFrame += 0.002f;
			} else {
				RockingForwardsPerFrame += 0.0050000002374872565;
			}
		}
	} else {
		AngleRotatedForwards = 0.0f;
	}

	if ((forwards_was_positive && AngleRotatedForwards < 0.00002) || (forwards_was_negative && AngleRotatedForwards > -0.00002)) {
		RockingForwardsPerFrame = 0.0f;
		AngleRotatedForwards = 0.0f;
	}
}


/// <summary>
/// Fetches the point to aim at in order to lead the target.
/// Firing at where a moving target stands is a good way to miss it. This routine guesses
/// where the target will have got to by the time the shot arrives, so that the weapon can
/// be aimed ahead of it instead. A target that is standing still needs no such courtesy.
/// </summary>
/// <returns>Returns with the coordinate to aim at. If there is no target at all, COORD_NONE
/// is returned.</returns>
Coord TechnoClass::Predict_Target_Coord(void) const
{
	Coord coord = COORD_NONE;

	if (TarCom != NULL) {
		coord = TarCom->As_Coord();
		if (TarCom != NULL && TarCom->RTTI == RTTI_UNIT) {
			UnitClass * unit = (UnitClass *)TarCom;
			if (unit != NULL && unit->Locomotion->Is_Moving()) {
				int speed = unit->Current_Speed();
				int distance = Distance(TarCom);
				WeaponTypeClass const * weapon = PrimaryWeapon;
				if (weapon != NULL) {
					int travel = (distance / (weapon->MaxSpeed * 0.9) * speed);
					double dir = unit->Travel_Facing().As_Radian();
					coord.Y -= std::sin(dir) * travel;
					coord.X += std::cos(dir) * travel;
				}
			}
		}
	}
	return(coord);
}


/// <summary>
/// Returns a per-object cloaking/predator animation offset.
/// Computed as (object ID + PredatorOffset) modulo 400.
/// </summary>
/// <returns>Predator effect offset in the range 0-399.</returns>
int TechnoClass::Get_Predator_Offset(void) const
{
	return((Fetch_ID() + (int)PredatorOffset) % 400);
}


/// <summary>
/// Should this object mend a little of its damage now?
/// Only objects that can heal themselves qualify, whether by their nature or by the grace
/// of veterancy, and only while they are hurt badly enough to be in the yellow. The healing
/// is doled out on a slow tick, so this routine says no far more often than it says yes.
/// </summary>
/// <returns>bool; Should the object self heal this frame?</returns>
bool TechnoClass::Should_Self_Heal_Now(void) const
{
	return(TechnoSelfHeal::Should_Heal_Now(
		TClass->IsTrain,
		TClass->IsSelfHealing,
		Has_Ability(ABILITY_SELF_HEAL),
		Strength,
		TClass->MaxStrength,
		HealthRatio,
		Rule->ConditionYellow,
		Frame,
		Rule->RepairRate,
		TICKS_PER_MINUTE));
}


/// <summary>
/// Lists the members every techno object carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void TechnoClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);
	FlasherClass::Serialize(stream);
	StageClass::Serialize(stream);

	stream.Serialize(ActLike);
	stream.Serialize(Cargo);
	stream.Serialize(Veterancy);
	stream.Serialize(ArmorBias);
	stream.Serialize(FirepowerBias);
	stream.Serialize(IdleTimer);
	stream.Serialize(RadarFlashTimer);
	stream.Serialize(RadarPos);
	stream.Serialize(SpiedBy);
	stream.Serialize(Group);
	stream.Serialize(ArchivedTarget);
	stream.Serialize(House);
	stream.Serialize(Cloak);
	stream.Serialize(CloakingDevice);
	stream.Serialize(CloakDelay);
	stream.Serialize(PredatorOffset);
	stream.Serialize(TarCom);
	stream.Serialize(SuspendedTarCom);
	stream.Serialize(PitchAngle);
	stream.Serialize(Arm);
	stream.Serialize(Ammo);
	stream.Serialize(PurchasePrice);
	stream.Serialize(ParticleSystems);
	stream.Serialize(Wave);
	stream.Serialize(AngleRotatedSideways);
	stream.Serialize(AngleRotatedForwards);
	stream.Serialize(RockingSidewaysPerFrame);
	stream.Serialize(RockingForwardsPerFrame);
	stream.Serialize(EnteredByInfType);
	stream.Serialize(Storage);
	stream.Serialize(Door);
	stream.Serialize(BarrelPitch);
	stream.Serialize(PrimaryFacing);
	stream.Serialize(SecondaryFacing);
	stream.Serialize(BurstIndex);
	stream.Serialize(IsBurstResetPending);
	stream.Serialize(BurstResetTimer);
	stream.Serialize(TargetingLaserTimer);
	stream.Serialize(SoundRandomSeed);
	short legacy_sink_offset = 0;	// A place on the screen of whoever saved; it is worked out anew here.
	stream.Serialize(legacy_sink_offset);
	if (stream.Is_Loading()) SinkingYOffset = 0;
	stream.Serialize(IsSinking);
	stream.Serialize(IsNeedingRescue);
	stream.Serialize(IsUseless);
	stream.Serialize(IsTickedOff);
	stream.Serialize(IsCloakable);
	stream.Serialize(IsLeader);
	stream.Serialize(IsALoaner);
	stream.Serialize(IsLocked);
	stream.Serialize(IsInRecoilState);
	stream.Serialize(IsTethered);
	stream.Serialize(IsOwnedByPlayer);
	stream.Serialize(IsDiscoveredByPlayer);
	stream.Serialize(IsDiscoveredByComputer);
	stream.Serialize(IsALemon);
	stream.Serialize(UnusedCooldown);
	stream.Serialize(Unused1);
	// One byte in the saves before the stamp.
	if (stream.Version() >= SaveStamps::Wide_Tube_Sight) {
		stream.Serialize(SightIncrease);
	} else {
		signed char narrow = (signed char)SightIncrease;
		stream.Serialize(narrow);
		if (stream.Is_Loading()) {
			SightIncrease = narrow;
		}
	}
	stream.Serialize(IsTeamRecruitable);
	stream.Serialize(IsAutocreateRecruitable);
	stream.Serialize(IsRadarTracked);
	stream.Serialize(IsInTransport);
	stream.Serialize(IsRocking);
	stream.Serialize(IsOnPatrol);
	stream.Serialize(IsOnWaypointPatrol);
	stream.Serialize(NearbyObject);
	stream.Serialize(StunDuration);
	stream.Serialize(LimpetType);
	stream.Serialize(LimpetSpeedFactor);
	if (stream.Version() >= SaveStamps::Tertiary_Weapon) {
		stream.Serialize(TertiaryArm);
		stream.Serialize(TertiaryTarget);
		stream.Serialize(TertiaryScan);
	} else if (stream.Is_Loading()) {
		TertiaryArm = 0;
		TertiaryTarget = NULL;
		TertiaryScan = 0;
	}
	if (stream.Version() >= SaveStamps::Voice_Seed) {
		stream.Serialize(VoiceSeed);
	} else if (stream.Is_Loading()) {
		VoiceSeed = -1;
	}
	if (stream.Version() >= SaveStamps::IronCurtain_Side_Ambient_And_RunId) {
		stream.Serialize(IronCurtainFrames);
	} else if (stream.Is_Loading()) {
		IronCurtainFrames = 0;
	}
	if (stream.Version() >= SaveStamps::Aircraft_Spawner_Lifecycle) {
		stream.Serialize(SpawnInitialized);
		stream.Serialize(SpawnLaunchCooldown);
		stream.Serialize(SpawnTarget);
		int node_count = static_cast<int>(SpawnNodes.size());
		stream.Serialize(node_count);
		if (stream.Is_Loading()) {
			if (node_count < 0 || node_count > SpawnManager::MAX_SPAWN_COUNT) {
				stream.Fail();
				return;
			}
			SpawnNodes.clear();
			SpawnNodes.resize(static_cast<size_t>(node_count));
		}
		for (int i = 0; i < node_count; ++i) {
			SpawnNode & node = SpawnNodes[static_cast<size_t>(i)];
			stream.Serialize(node.Aircraft);
			uint8_t status_byte = static_cast<uint8_t>(node.Status);
			stream.Serialize(status_byte);
			if (stream.Is_Loading()) {
				node.Status = (status_byte <= static_cast<uint8_t>(SpawnManager::NodeStatus::Dead))
					? static_cast<SpawnManager::NodeStatus>(status_byte)
					: SpawnManager::NodeStatus::Dead;
			}
			stream.Serialize(node.Timer);
		}
	} else if (stream.Is_Loading()) {
		SpawnNodes.clear();
		SpawnTarget = NULL;
		SpawnLaunchCooldown = 0;
		SpawnInitialized = false;
	}
	// ActionLineTimer -- static, shared by every object rather than owned by one.
	// ActionLines
	// TalkBubbleType
	// TalkBubbleOwner
	// TalkBubbleTimer
	// BodyShape
}


/// <summary>
/// Adds this object's state to the running game CRC.
/// This routine serves the multiplayer sync check. Every value that must agree between the
/// machines playing the game is folded in, so that a desynchronization is caught on the
/// frame it happens rather than long afterwards.
/// </summary>
void TechnoClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(Group);
	crc(ActLike);
	crc(ArmorBias);
	crc(FirepowerBias);
	crc((int)IdleTimer);
	crc((int)SpiedBy);
	crc(Cloak);
	crc((int)CloakDelay);
	crc(PredatorOffset);
	crc(PitchAngle);
	crc((int)Arm);
	if (TertiaryArm != 0) crc((int)TertiaryArm);
	if (TertiaryTarget != NULL) {
		crc((int)TertiaryTarget->Fetch_RTTI());
		crc(TertiaryTarget->Fetch_ID());
	}
	if (TertiaryScan != 0) crc((int)TertiaryScan);
	crc(Ammo);
	crc(PurchasePrice);
	crc(BurstIndex);
	crc(IsBurstResetPending);
	crc((int)BurstResetTimer);
	crc(AngleRotatedSideways);
	crc(AngleRotatedForwards);
	crc(RockingSidewaysPerFrame);
	crc(RockingForwardsPerFrame);
	crc(static_cast<short>(0));		// Was the row of the drawn waterline, which each player's view places elsewhere.
	crc(IsSinking);
	crc(IsNeedingRescue);
	crc(IsUseless);
	crc(IsTickedOff);
	crc(IsCloakable);
	crc(IsLeader);
	crc(IsALoaner);
	crc(IsLocked);
	crc(IsInRecoilState);
	crc(IsTethered);
	if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
		crc(IsOwnedByPlayer);
		crc(IsDiscoveredByPlayer);
		crc(IsDiscoveredByComputer);
	}
	crc(IsALemon);
	crc(StunDuration);
	crc(UnusedCooldown);
	crc(Unused1);
	crc(SightIncrease);
	crc((int)LimpetType);
	if (IronCurtainFrames != 0) {
		crc(IronCurtainFrames);
	}
	if (Has_Spawner()) {
		crc(SpawnInitialized);
		crc(SpawnLaunchCooldown);
		if (SpawnTarget != NULL) {
			crc((int)SpawnTarget->Fetch_RTTI());
			crc(SpawnTarget->Fetch_ID());
		}
		crc(static_cast<int>(SpawnNodes.size()));
		for (SpawnNode const & node : SpawnNodes) {
			crc(static_cast<int>(node.Status));
			crc(node.Timer);
			if (node.Aircraft != NULL) {
				crc(node.Aircraft->Fetch_ID());
			}
		}
	}
}

void TechnoClass::Apply_Iron_Curtain(int duration_frames, bool play_sound)
{
	IronCurtainFrames = IronCurtain::Activate_Duration(IronCurtainFrames, duration_frames);
	if (play_sound && Rule != NULL && Rule->IronCurtainSound != VOC_NONE) {
		Sound_Effect(Rule->IronCurtainSound, Center_Coord());
	}
}

void TechnoClass::Init_Spawner(void)
{
	if (SpawnInitialized || TClass == NULL) {
		return;
	}
	SpawnManager::Config raw{};
	raw.HasSpawnType = (TClass->Spawns != NULL);
	raw.SpawnCount = TClass->SpawnsNumber;
	raw.RegenRate = TClass->SpawnRegenRate;
	raw.ReloadRate = TClass->SpawnReloadRate;
	raw.MaxRandomOffset = TClass->MaxRandomSpawnOffset;
	SpawnManager::ValidatedConfig const cfg = SpawnManager::Validate_Config(raw);
	SpawnInitialized = true;
	if (!cfg.Active) {
		return;
	}
	SpawnNodes.clear();
	SpawnNodes.resize(static_cast<size_t>(cfg.SpawnCount));
}

void TechnoClass::Stop_Spawner(void)
{
	SpawnTarget = NULL;
	for (SpawnNode & node : SpawnNodes) {
		SpawnManager::SlotState slot{node.Status, node.Timer};
		if (SpawnManager::Recall_On_Stop(slot)) {
			node.Status = slot.Status;
			node.Timer = slot.Timer;
			if (node.Aircraft != NULL && node.Aircraft->IsActive && !node.Aircraft->IsInLimbo) {
				node.Aircraft->Assign_Target(NULL);
				node.Aircraft->Assign_Mission(MISSION_MOVE);
				node.Aircraft->Assign_Destination(this);
			}
		}
	}
}

void TechnoClass::Release_Spawner_Aircraft(bool destroy_limbo)
{
	SpawnTarget = NULL;
	for (SpawnNode & node : SpawnNodes) {
		if (AircraftClass * air = node.Aircraft) {
			node.Aircraft = NULL;
			air->SpawnOwner = NULL;
			if (destroy_limbo && air->IsInLimbo) {
				air->Delete_Me();
			}
		}
		node.Status = SpawnManager::NodeStatus::Dead;
		node.Timer = 0;
	}
}

void TechnoClass::Spawner_AI(void)
{
	if (ScenarioInit || !IsActive || IsInLimbo || TClass == NULL || TClass->Spawns == NULL || TClass->SpawnsNumber <= 0) {
		return;
	}

	// A craft whose own craft lead back to it launches none.
	auto const craft = [](TechnoTypeClass const * type) -> TechnoTypeClass const * {
		return(type->SpawnsNumber > 0 ? type->Spawns : NULL);
	};
	if (MapRules::Chain_Reaches(craft(TClass), (TechnoTypeClass const *)TClass, AircraftTypes.Count(), craft)) {
		return;
	}

	Init_Spawner();
	if (SpawnNodes.empty()) {
		return;
	}
	if (SpawnTarget != NULL) {
		ObjectClass * obj = As_Object(SpawnTarget);
		if (obj != NULL && (!obj->IsActive || obj->IsInLimbo || obj->Strength <= 0)) {
			Stop_Spawner();
		}
	}

	SpawnManager::Config raw{};
	raw.HasSpawnType = (TClass->Spawns != NULL);
	raw.SpawnCount = TClass->SpawnsNumber;
	raw.RegenRate = TClass->SpawnRegenRate;
	raw.ReloadRate = TClass->SpawnReloadRate;
	raw.MaxRandomOffset = TClass->MaxRandomSpawnOffset;
	SpawnManager::ValidatedConfig const cfg = SpawnManager::Validate_Config(raw);
	if (!cfg.Active) {
		return;
	}

	if (SpawnLaunchCooldown > 0) {
		--SpawnLaunchCooldown;
	}

	bool const immobilized = Is_Immobilized();
	int const node_count = static_cast<int>(SpawnNodes.size());
	for (int i = 0; i < node_count; ++i) {
		SpawnNode & node = SpawnNodes[static_cast<size_t>(i)];
		bool const air_alive = (node.Aircraft != NULL && node.Aircraft->IsActive && node.Aircraft->Strength > 0);
		bool const air_in_limbo = (air_alive && node.Aircraft->IsInLimbo);
		bool const air_out_of_ammo = (air_alive && node.Aircraft->Class != NULL && node.Aircraft->Class->MaxAmmo > 0 && node.Aircraft->Ammo <= 0);
		bool const in_dock = (air_alive && !air_in_limbo && Distance(node.Aircraft) <= SpawnManager::DEFAULT_DOCK_DISTANCE);

		SpawnManager::SlotState slot{node.Status, node.Timer};
		SpawnManager::SlotAction const action = SpawnManager::Tick_Slot(
			slot,
			cfg.RegenRate,
			cfg.ReloadRate,
			air_alive,
			air_in_limbo,
			SpawnTarget != NULL,
			air_out_of_ammo,
			in_dock,
			immobilized);
		node.Status = slot.Status;
		node.Timer = slot.Timer;

		switch (action) {
			case SpawnManager::SlotAction::MarkedDead:
				node.Aircraft = NULL;
				break;

			case SpawnManager::SlotAction::OrderReturn:
				if (air_alive && !air_in_limbo) {
					node.Aircraft->Assign_Target(NULL);
					node.Aircraft->Assign_Mission(MISSION_MOVE);
					node.Aircraft->Assign_Destination(this);
				}
				break;

			case SpawnManager::SlotAction::DockNow:
				if (air_alive && !air_in_limbo) {
					node.Aircraft->Assign_Target(NULL);
					node.Aircraft->Assign_Destination(NULL);
					node.Aircraft->Limbo();
				}
				break;

			case SpawnManager::SlotAction::ReloadComplete:
				if (air_alive && node.Aircraft->Class != NULL) {
					node.Aircraft->Ammo = node.Aircraft->Class->MaxAmmo;
					node.Aircraft->Strength = node.Aircraft->Class->MaxStrength;
				}
				break;

			default:
				break;
		}
	}

	if (!SpawnManager::Can_Launch_Now(
			SpawnTarget != NULL,
			IsActive,
			IsInLimbo,
			immobilized,
			IonStormClass::Is_Ion_Storm_Active(),
			Is_Spawn_Type_Ion_Sensitive(TClass->Spawns, PrimaryWeapon),
			SpawnLaunchCooldown)) {
		return;
	}

	bool const is_missile = TClass->Spawns->IsMissileSpawn;
	FootClass * const self_foot = As_FootClass();
	bool const owner_moving = (self_foot != NULL && self_foot->Locomotion != NULL && self_foot->Locomotion->Is_Moving());
	if (!RocketLogic::Can_Launch_Missile_Spawner(owner_moving, is_missile)) {
		return;
	}

	int launch_idx = -1;
	for (int i = 0; i < node_count; ++i) {
		if (SpawnNodes[static_cast<size_t>(i)].Status == SpawnManager::NodeStatus::Idle) {
			launch_idx = i;
			break;
		}
	}
	if (launch_idx < 0) {
		return;
	}

	SpawnNode & node = SpawnNodes[static_cast<size_t>(launch_idx)];
	bool const created = (node.Aircraft == NULL);
	AircraftClass * air = created ? new AircraftClass(TClass->Spawns, House) : node.Aircraft;
	if (air == NULL) {
		return;
	}

	air->SpawnOwner = this;
	air->IsALoaner = false;
	air->IsKamikaze = is_missile;
	air->Ammo = TClass->Spawns->MaxAmmo;
	air->Strength = TClass->Spawns->MaxStrength;

	Coord launch_coord = is_missile ? Fire_Coord(0) : Center_Coord();
	if (is_missile) {
		RocketLogic::LaunchCoordOffset const alt_off = RocketLogic::Compute_Alternating_Spawn_Offset(
			launch_idx,
			PrimaryWeapon != NULL ? PrimaryWeapon->Burst : 1,
			TClass->SecondSpawnOffset.X,
			TClass->SecondSpawnOffset.Y,
			TClass->SecondSpawnOffset.Z);
		launch_coord.X += alt_off.DX;
		launch_coord.Y += alt_off.DY;
		launch_coord.Z += alt_off.DZ;
	} else {
		launch_coord.Z += 64;
	}
	if (cfg.MaxRandomOffset > 0) {
		int const rx = Scen->RandomNumber();
		int const ry = Scen->RandomNumber();
		SpawnManager::LaunchOffset const off = SpawnManager::Compute_Launch_Offset(cfg.MaxRandomOffset, rx, ry);
		launch_coord.X += off.DX;
		launch_coord.Y += off.DY;
	}

	Coord aim_coord = SpawnTarget->Center_Coord();
	if (is_missile) {
		RocketLogic::RocketTypeEntry const * rcfg = (Rule != NULL)
			? Rule->RocketTypes.Find_For_Aircraft(TClass->Spawns->Name())
			: NULL;
		if (rcfg != NULL && rcfg->Inaccuracy > 0) {
			int const rx = Scen->RandomNumber();
			int const ry = Scen->RandomNumber();
			RocketLogic::ScatterOffset const sc = RocketLogic::Compute_Inaccuracy_Offset(rcfg->Inaccuracy, rx, ry);
			aim_coord.X += sc.DX;
			aim_coord.Y += sc.DY;
		}
	}

	if (air->Unlimbo(launch_coord, PrimaryFacing.Current().As_Dir256())) {
		node.Aircraft = air;
		node.Status = SpawnManager::NodeStatus::Attacking;
		node.Timer = 0;
		if (is_missile) {
			if (RocketLocomotionClass * rloco = dynamic_cast<RocketLocomotionClass *>(air->Locomotion.GetInterfacePtr())) {
				rloco->Set_Elite_Launcher(Veterancy.Is_Elite());
				rloco->Move_To(aim_coord);
			}
			KamikazeTracker::Add(air, SpawnTarget, aim_coord);
		} else {
			air->Assign_Mission(MISSION_ATTACK);
			air->Assign_Target(SpawnTarget);
			air->Commence();
		}
		SpawnLaunchCooldown = SpawnManager::DEFAULT_LAUNCH_COOLDOWN;
	} else if (created) {
		air->SpawnOwner = NULL;
		delete air;
	}
}


/***********************************************************************************************
 * TechnoClass::Is_Allowed_To_Recloak -- Can this object recloak?                              *
 *                                                                                             *
 *    Determine is this object can recloak now and returns that info. Usually the answer is    *
 *    yes, but it can be overridden be derived classes.                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Can this object recloak now? (presumes it has the ability to cloak)          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool TechnoClass::Is_Allowed_To_Recloak(void) const
{
	if (!IsCloakable) {
		return(false);
	}
	if (!IsInLimbo) {
		Cell const cell = Center_Coord().As_Cell();
		for (int face = FACING_N; face < FACING_COUNT; face++) {
			Cell const adj = Adjacent_Cell(cell, (FacingType)face);
			if (Map.In_Radar(adj)) {
				TechnoClass const * techno = Map[adj].Cell_Techno();
				if (CloakRules::Adjacent_Sensor_Blocks_Recloak(
					techno != NULL,
					techno != NULL && techno->House != NULL,
					techno != NULL && techno->House != NULL && techno->House->Is_Ally(this),
					techno != NULL && techno->TClass != NULL && techno->TClass->IsScanner,
					techno != NULL && techno->Has_Ability(ABILITY_SENSORS))) {
					return(false);
				}
			}
		}
	}
	return(true);
}


/// <summary>
/// Sets the object's archived (saved/secondary) target.
/// </summary>
/// <param name="target">Object to store as the archived target.</param>
void TechnoClass::Assign_Archive_Target(AbstractClass * target)
{
	ArchivedTarget = target;
}


/// <summary>
/// Is this object standing on raised ground?
/// An object up a hill or on a bridge is drawn higher up the screen than its own cell, so
/// it appears to be standing in a different cell than the one it really occupies.
/// </summary>
/// <returns>bool; Is the object on raised ground?</returns>
bool TechnoClass::Is_On_Elevation(void) const
{
	Cell cell = TacticalMap->Coord_To_Cell(Get_Coord());
	return(cell != Get_Cell());
}


/// <summary>
/// Returns the object's current weed (tiberium weed) load.
/// Base implementation always returns 0; overridden by derived classes that carry weed.
/// </summary>
/// <returns>Current weed load (always 0.0 in this base implementation).</returns>
double TechnoClass::Weed_Load(void) const
{
	return(0.0);
}


/// <summary>
/// Damages everything a railgun beam passes through.
/// A railgun does not merely hit what it was aimed at -- it punches a line clean through
/// the world, and anything standing close enough to that line takes the weapon's ambient
/// damage as well. The beam is stopped by the first ground high enough to be in its way,
/// and it may bring a fragile cliff down where it strikes.
/// </summary>
/// <param name="coord">Where the beam is fired from.</param>
/// <param name="abstract">What is being fired at. The beam ends at its center and it always
/// takes damage, whether or not the beam actually passed over it.</param>
/// <param name="weapon">The weapon supplying the ambient damage and the warhead.</param>
/// <returns>Returns with the point the beam came to rest at -- the blocking ground, or the
/// target's own center if nothing got in the way.</returns>
Coord TechnoClass::Railgun_Beam_Damage(Coord & coord, AbstractClass *abstract, WeaponTypeClass *weapon)
{
	Coord center = abstract->Center_Coord();

	bool target_found = false;

	Cell final_cell = coord.As_Cell();
	Vector3 start(coord.X, coord.Y, coord.Z);
	Vector3 end(center.X, center.Y, center.Z);

	Coord final_impact = coord;

	Vector3 delta = end - start;
	DynamicVectorClass<ObjectClass *> targets;

	/*
	 * Only ground that rises above both ends of the shot can stop the beam. A straight line from a
	 * shooter on a cliff to a target below dips under the plateau it is fired across, and a shot up
	 * a slope grazes the rise in front of the target; neither is in the way of a beam fired over the
	 * edge, so those shots used to stop short and hit nothing. Half a level absorbs slope rounding.
	 */
	int const block_height = std::max(Map.Get_Height_GL(coord), Map.Get_Height_GL(center)) + LEVEL_LEPTON_H / 2;

	for (int i = 0; i < RAILGUN_STEPS; i++) {
		final_impact = Lerp(coord, center, i * (1.0f / (RAILGUN_STEPS - 1)));

		if (final_impact.As_Cell() != final_cell) {
			final_cell = final_impact.As_Cell();
			CellClass *cptr = &Map[final_cell];

			TechnoClass *optr = (TechnoClass *)cptr->Cell_Occupier(cptr->IsUnderBridge && final_impact.Z >= LEVEL_LEPTON_H * (cptr->Height + BRIDGE_CELL_HEIGHT));

			while (optr != NULL) {
				if (optr != this) {
					if (optr == abstract) {
						target_found = true;
					}
					if (optr->Is_Techno()) {
						float distance = 0.0f;
						if (optr->RTTI != RTTI_BUILDING) {
							/*
							 * Measure the perpendicular distance from the object to the beam
							 * line: cross the offset to the object with the beam direction,
							 * cross the result back with the beam direction to get a vector
							 * perpendicular to the beam, then project the offset onto it
							 * and normalize.
							 */
							Coord obj_coord = optr->PositionCoord;
							Vector3 obj(obj_coord.X, obj_coord.Y, obj_coord.Z);
							Vector3 off = obj - start;
							Vector3 cross = Vector3::Cross_Product(off, delta);
							Vector3 perp = Vector3::Cross_Product(cross, delta);
							float dot = perp * off;
							distance = fabs(dot / perp.Length());
						}

						if (distance < Rule->RailgunDamageRadius || optr == abstract) {
							if (targets.Count() == 0 || targets.ID(optr) == -1) {
								targets.Add(optr);
							}
						}
					}
				}
				optr = (TechnoClass *)optr->Next;
			}

			/// We hit a cell higher than the impact point, halt gathering targets.
			int const ground = Map.Get_Height_GL(final_impact);
			if (ground > final_impact.Z && ground > block_height) {
				/// If the impact was a cell and contains a collapseable cliff, try to collapse it.
				if (Map[final_impact].Is_Tile_Destroyable_Cliff()) {
					if (Percent_Chance(Rule->CollapseChance)) {
						Map.Collapse_Cliff(&Map[final_impact]);
					}
				}
				int crowd_damage = weapon->AmbientDamage;
				if (crowd_damage > 0) {
					crowd_damage = (int)(House->FirepowerBias * FirepowerBias * crowd_damage);
					if (Has_Ability(ABILITY_FIREPOWER)) {
						crowd_damage = VeteranLogic::Firepower(crowd_damage, Rule->VeteranCombat);
					}
					SimCrowd::On_Beam_Damage(coord, final_impact, crowd_damage, this, weapon->WarheadPtr, Rule->RailgunDamageRadius);
				}
				return(final_impact);
			}
		}
	}

	CellClass *cptr = (CellClass *)abstract;

	if (!target_found) {
		ObjectClass *obj = dynamic_cast<ObjectClass *>(abstract);

		if (obj != NULL) {
			if (targets.Count() == 0 || targets.ID(obj) == -1) {
				targets.Add(obj);
			}
		}
	}

	for (int j = 0; j < targets.Count(); j++) {
		int damage = weapon->AmbientDamage;
		if (damage > 0) {
			damage = (int)(House->FirepowerBias * FirepowerBias * damage);
			if (Has_Ability(ABILITY_FIREPOWER)) {
				damage = VeteranLogic::Firepower(damage, Rule->VeteranCombat);
			}
		}
		HitSparks::Struck_Direct(*targets[j], coord, weapon, weapon->WarheadPtr);	// Render-only.
		targets[j]->Take_Damage(damage, 0, weapon->WarheadPtr, this);
	}

	int crowd_damage = weapon->AmbientDamage;
	if (crowd_damage > 0) {
		crowd_damage = (int)(House->FirepowerBias * FirepowerBias * crowd_damage);
		if (Has_Ability(ABILITY_FIREPOWER)) {
			crowd_damage = VeteranLogic::Firepower(crowd_damage, Rule->VeteranCombat);
		}
		SimCrowd::On_Beam_Damage(coord, center, crowd_damage, this, weapon->WarheadPtr, Rule->RailgunDamageRadius);
	}

	/// If the impact was a cell and contains a collapseable cliff, try to collapse it.
	if (cptr->RTTI == RTTI_CELL && cptr->Is_Tile_Destroyable_Cliff()) {
		if (Percent_Chance(Rule->CollapseChance)) {
			Map.Collapse_Cliff(cptr);
		}
	}

	return(center);
}


/// <summary>
/// Adds this object to the radar's tracking list.
/// This routine is used so that the radar can tell what is standing at any given radar
/// pixel without having to search every object in the game.
/// </summary>
void TechnoClass::Radar_Track(void)
{
	Map.Radar_Track(this, RadarPos);
	IsRadarTracked = true;
}


/// <summary>
/// Removes this object from the radar's tracking list.
/// </summary>
void TechnoClass::Radar_Untrack(void)
{
	Map.Radar_Untrack(this, RadarPos);
	IsRadarTracked = false;
}


/// <summary>
/// Draws this object's radar pixel on the map at its radar position.
/// </summary>
void TechnoClass::Plot_On_Radar(void) const
{
	Map.Radar_Pixel(RadarPos);
}


/// <summary>
/// Scores how worthwhile it would be to attack the given target.
/// This routine is the heart of automatic target selection. It weighs the harm the target
/// could do to this object against the harm this object could do to it, how badly hurt the
/// target already is, whether it belongs to the house's declared enemy, and how far out of
/// range the shot would be. Whether the careful per-type weights or the crude house-wide
/// ones are used depends on the house having a threat rating node.
/// </summary>
/// <param name="target">The candidate target to weigh up.</param>
/// <param name="firing_coord">The position the shot would be taken from. Pass COORD_NONE to
/// measure the range from this object's own center.</param>
/// <returns>Returns with the threat score. A target with no type at all scores zero, and
/// every real target scores above that.</returns>
double TechnoClass::Target_Threat(TechnoClass * target, Coord const & firing_coord) const
{
	double target_effectiveness_coefficient;
	double target_special_threat_coefficient;
	double my_effectiveness_coefficient;
	double target_strength_coefficient;
	double target_distance_coefficient;

	TechnoTypeClass const * ttype = TClass;

	if (target->Class_Of() == NULL) {
		return(0);
	}

	if (House->IsThreatRatingNodeActive) {
		my_effectiveness_coefficient = ttype->MyEffectivenessCoefficient;
		target_effectiveness_coefficient = ttype->TargetEffectivenessCoefficient;
		target_special_threat_coefficient = ttype->TargetSpecialThreatCoefficient;
		target_strength_coefficient = ttype->TargetStrengthCoefficient;
		target_distance_coefficient = ttype->TargetDistanceCoefficient;
	} else {
		my_effectiveness_coefficient = Rule->DumbMyEffectivenessCoefficient;
		target_effectiveness_coefficient = Rule->DumbTargetEffectivenessCoefficient;
		target_special_threat_coefficient = Rule->DumbTargetSpecialThreatCoefficient;
		target_strength_coefficient = Rule->DumbTargetStrengthCoefficient;
		target_distance_coefficient = Rule->DumbTargetDistanceCoefficient;
	}

	int my_weapon_index = What_Weapon_Should_I_Use(target);
	WeaponTypeClass const * my_weapon = Get_Class_Weapon_Data(my_weapon_index)->Weapon;
	double threat = 0.0;
	RTTIType target_rtti = target->RTTI;

	if (target_rtti == RTTI_BUILDING || target_rtti == RTTI_INFANTRY || target_rtti == RTTI_UNIT || target_rtti == RTTI_AIRCRAFT) {
		if (target != NULL) {
			int target_weapon_index = target->What_Weapon_Should_I_Use((AbstractClass *)this);
			WeaponTypeClass const * target_weapon = target->Get_Class_Weapon_Data(target_weapon_index)->Weapon;
			WarheadTypeClass const * target_warhead = target_weapon != NULL ? target_weapon->WarheadPtr : NULL;
			if (target_warhead != NULL) {
				if (target->TarCom == (AbstractClass *)this) {
					threat = -target_effectiveness_coefficient * target_warhead->Armor_Modifier(ttype->Armor);
				} else {
					threat = target_effectiveness_coefficient * target_warhead->Armor_Modifier(ttype->Armor);
				}
			}

			threat += target_special_threat_coefficient * target->TClass->SpecialThreatValue;

			if (House->Enemy != HOUSE_NONE && House->Enemy == target->House->HeapID) {
				threat += Rule->EnemyHouseThreatBonus;
			}
		}
	}

	if (my_weapon && my_weapon->WarheadPtr) {
		threat += my_effectiveness_coefficient * my_weapon->WarheadPtr->Armor_Modifier(target->Class_Of()->Armor);
	}

	threat += target->HealthRatio * target_strength_coefficient;

	int range = my_weapon != NULL ? my_weapon->Range : TClass->ThreatRange;
	range /= CELL_LEPTON;

	int dist;
	if (firing_coord != COORD_NONE) {
		static_assert(AITarget::LEPTONS_PER_CELL == CELL_LEPTON);
		dist = AITarget::Threat_Distance(firing_coord.Distance_To(target->Center_Coord()), AIFix::Threat_Distance_In_Cells());
	} else {
		dist = Center_Coord().Distance_To(target->Center_Coord()) / CELL_LEPTON;
	}

	threat += std::max(0, dist - range) * target_distance_coefficient;

	return(threat + 100000.0);
}


/// <summary>
/// Checks whether this veteran or elite unit has the given ability.
/// Veterans use VeteranAbilities; elites use either VeteranAbilities or EliteAbilities.
/// </summary>
/// <param name="ability">The ability to test for.</param>
/// <returns>True if the unit's veterancy grants the ability, false otherwise.</returns>
bool TechnoClass::Has_Ability(AbilityType ability) const
{
	TechnoTypeClass const * ttype = TClass;
	return(VeteranLogic::Rank_Has(Veterancy.Is_Veteran(), Veterancy.Is_Elite(), ttype->VeteranAbilities[ability], ttype->EliteAbilities[ability]));
}


/// <summary>
/// Resets the action line display timer to 25.
/// </summary>
void TechnoClass::Reset_Action_Line_Timer(void)
{
	ActionLineTimer = 25;
}


/// <summary>
/// Sets whether action lines are drawn for this object.
/// </summary>
/// <param name="on">True to enable action lines, false to disable.</param>
void TechnoClass::Set_Action_Lines(bool on)
{
	ActionLines = on;
}


/// <summary>
/// Fetches the brightness this object should be drawn at.
/// This routine is what makes a flashing object flash. While the flash is on, the object
/// is drawn at the opposite extreme of its usual brightness, so a dark object glares and
/// a bright one goes dim.
/// </summary>
/// <param name="brightness">The brightness the object would normally be drawn at.</param>
/// <returns>Returns with the brightness to actually draw with.</returns>
int TechnoClass::Apparent_Brightness(int brightness) const
{
	brightness = IonStormClass::Night_Object_Brightness(brightness);
	if (IronCurtainFrames > 0 && Rule != NULL) {
		int const * pulse = Rule->IronCurtainPulseTable.Count() > 0 ? &Rule->IronCurtainPulseTable[0] : nullptr;
		brightness = IronCurtain::Apply_Pulse_Brightness(
			brightness,
			IronCurtainFrames,
			Rule->IronCurtainFlashRate,
			Rule->IronCurtainFlashIntensityMultiplier,
			pulse,
			Rule->IronCurtainPulseTable.Count());
	}
	if (((FlashCount / 2) % 2) == 1) {
		return(brightness > 1500 ? 500 : 2000);
	} else {
		return(brightness);
	}
}


bool TechnoClass::Is_Radar_Jammed(void) const
{
	if ((RTTI != RTTI_UNIT && RTTI != RTTI_INFANTRY) || !Rulesets::Is_Definitive() || !PlayerPtr || !House
		|| PlayerPtr->IsObserver || Session.ObiWan || House == PlayerPtr || HeightAGL > 0) {
		return false;
	}

	// Only retain indices between contact checks. A unit can leave the table during the frame.
	static std::vector<int> jammers;
	static int last_frame = -1;
	static int last_count = -1;
	if (last_frame != Frame || last_count != Units.Count()) {
		last_frame = Frame;
		last_count = Units.Count();
		jammers.clear();
		for (int i = 0; i < Units.Count(); ++i) {
			if (Units[i] && Units[i]->Class->IniName == "MRJ") {
				jammers.push_back(i);
			}
		}
	}
	for (int i : jammers) {
		UnitClass const * jammer = Units[i];
		if (!jammer || !jammer->IsActive || jammer->IsInLimbo || !jammer->IsDown || !jammer->House || jammer->Strength <= 0
			|| jammer->Class->IniName != "MRJ" || jammer->CurrentTube >= TUBE_FIRST || jammer->HeightAGL != 0) {
			continue;
		}
		HouseClass const * owner = jammer->House;
		Coord const at = Center_Coord();
		Coord const origin = jammer->Center_Coord();
		if (FirstWar::Masks_Contact(PlayerPtr->Is_Ally(House) && House->Is_Ally(PlayerPtr),
			owner->Is_Ally(House) && House->Is_Ally(owner), !jammer->Is_Immobilized() && !owner->Is_Ally(PlayerPtr),
			at.X - origin.X, at.Y - origin.Y, CELL_LEPTON_W)) {
			return true;
		}
	}
	return false;
}


/// <summary>
/// Should this object show up on the radar?
/// This routine gathers up every reason an object might stay hidden -- shroud, fog, cloak,
/// being underground, or simply never having been discovered -- and decides whether the
/// radar may draw it. An object the player has merely sensed rather than seen also reports
/// how it gave itself away, so that the radar can announce it.
/// </summary>
/// <param name="detected">Set to how the object was detected when it is only showing
/// because the player sensed it.</param>
/// <returns>bool; Should the object appear on the radar?</returns>
bool TechnoClass::Is_Radar_Visible(DetectedType & detected) const
{
	if (Is_Radar_Jammed()) {
		return false;
	}
	TechnoTypeClass const * ttype = TClass;
	if (!ttype->IsInvisible && !IsSinking) {
		if (ttype->IsRadarVisible) {
			return(true);
		}

		if (House->Is_Player_Control()) {
			return(IsDiscoveredByPlayer ? true : false);
		}

		int height = HeightAGL;
		bool ability_radar_invisible = Has_Ability(ABILITY_RADAR_INVISIBLE);
		bool is_shrouded = Map.Is_Shrouded_Apparent(Get_Coord()) && MainWindow;
		bool is_fogged = Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(Get_Coord());

		if (!is_fogged && Visual_Character() != VISUAL_HIDDEN && !Wildlife::Is_Hidden(this) && height >= -20 && !ability_radar_invisible && !is_shrouded) {
			return(true);
		}

		if (!Is_Sensed_By_Player()) {
			return(false);
		}

		if (!PlayerPtr->Shares_View_With(House) && !ability_radar_invisible && !is_fogged && !is_shrouded && !IsSinking) {
			detected = (height < -20) ? DETECTED_SUBTERRANEAN : DETECTED_CLOAKED;
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Checks whether the cell at this object's center is sensed by the local player.
/// </summary>
/// <returns>True if the player senses the object's cell, false if there is no player.</returns>
bool TechnoClass::Is_Sensed_By_Player(void) const
{
	if (PlayerPtr != NULL) {
		// A player given the whole map senses every cell, so hidden objects show as their owners see them.
		if (Session.ObiWan) {
			return(true);
		}
		CellClass * cptr = &Map[Center_Coord()];
		return(cptr->Is_Sensed(PlayerPtr->HeapID));
	}
	return(false);
}


/// <summary>
/// Checks whether the cell at this object's center is sensed by the given house.
/// </summary>
/// <param name="house">The house to test sensing for.</param>
/// <returns>True if the house senses the object's cell, false if house is NULL.</returns>
bool TechnoClass::Is_Sensed_By_House(HouseClass const * house) const
{
	if (house != NULL) {
		CellClass * cptr = &Map[Center_Coord()];
		return(cptr->Is_Sensed(house->HeapID));
	}
	return(false);
}


/// <summary>
/// Scrubs a departing target from everything that was aiming at it.
/// This routine is called when a target is about to cease to exist. Anything attacking it
/// falls back to whatever mission it was on beforehand, and any team that was built around
/// it is left without one, rather than being left holding a pointer to something that is
/// no longer there.
/// </summary>
/// <param name="target">The target that is going away.</param>
void TechnoClass::Remove_Target(AbstractClass * target)
{
	for (int i = Technos.Count() - 1; i >= 0; i--) {
		TechnoClass * techno = Technos[i];
		if (techno->TarCom == target) {
			techno->Restore_Mission();
			if (techno->Fetch_RTTI() == RTTI_AIRCRAFT && techno->CurrentMission == MISSION_PATROL) {
				techno->Status = 0;
				((AircraftClass*)techno)->IsLockedStraight = false;
			}
			if (techno->TarCom == target) {
				techno->Assign_Target(NULL);
			}
		}
	}
	for (int j = Teams.Count() - 1; j >= 0; j--) {
		TeamClass * team = Teams[j];
		if (team->MissionTarget == target) {
			team->MissionTarget = NULL;
		}
		if (team->Target == target) {
			team->Target = NULL;
		}
	}
}


/// <summary>
/// Should this weapon lob its shot rather than fire flat?
/// Some weapons always arc their shots. The rest will arc anyway when the target is high
/// enough overhead that a flat shot would only bury itself in the hillside between them.
/// </summary>
/// <param name="which">Which of this object's weapons is being fired.</param>
/// <returns>bool; Should the shot be lobbed? An object with no weapon in that slot answers
/// yes.</returns>
bool TechnoClass::Should_Use_High_Arc(int which) const
{
	WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
	if (weapon == NULL) {
		return(true);
	}

	bool result = weapon->IsLobber;

	if (!result) {
		if (TarCom != NULL) {
			int dz = TarCom->Center_Coord().Z - Get_Coord().Z;
			if (dz > 0) {
				if (Point2D(Get_Coord()).Distance_To(Point2D(TarCom->Center_Coord())) < dz) {
					result = true;
				}
			}
		}
	}

	return(result);
}


/// <summary>
/// Decrements the ammunition counter by one if any ammo remains.
/// </summary>
void TechnoClass::Reduce_Ammunition(void)
{
	if (Ammo > 0) {
		Ammo--;
	}
}


/// <summary>
/// Fetches the damage this object does to its surroundings when it dies.
/// The figure is a fraction of the object's own toughness, so a heavier object makes a
/// correspondingly bigger mess of whatever was standing next to it.
/// </summary>
/// <returns>Returns with the collateral damage figure.</returns>
int TechnoClass::Get_Collateral_Damage(void) const
{
	return(int((float)TClass->MaxStrength * TClass->CollateralDamageCoefficient));
}


/// <summary>
/// Removes the damage smoke when the object no longer warrants it.
/// This routine is called as the object's condition is re-examined. A repaired object
/// stops smoking, and so does one that has gone below ground where nobody can see it.
/// </summary>
void TechnoClass::Remove_Damage_Particle(void)
{
	if (HealthRatio > Rule->ConditionYellow || HeightAGL < -10) {
		if (ParticleSystems[ATTACHED_PARTICLE_DAMAGE]) {
			ParticleSystems[ATTACHED_PARTICLE_DAMAGE]->Delete_Me();
		}
	}
}


/// <summary>
/// Sends this object into the building or vehicle transport it was waiting to enter.
/// A unit that is sent to a repair bay or to a transport that carries vehicles, or an
/// aircraft sent to a helipad, remembers what it wants to enter and asks again until that
/// object answers. This routine makes those attempts. An aircraft that only needs rearming
/// settles for docking instead. A building that has been destroyed in the meantime is simply
/// forgotten, and so is a transport that was carried off or has no room for this object.
/// </summary>
/// <returns>bool; Was the enter mission assigned?</returns>
bool TechnoClass::Enter_Object_Nearby(void)
{
	if (NearbyObject != NULL) {
		if (NearbyObject->IsActive) {
			TechnoClass * techno = NearbyObject->As_TechnoClass();
			if (techno != NULL) {
				if (techno->RTTI == RTTI_BUILDING && (!techno->IsActive || techno->IsInLimbo || techno->Get_Mission() == MISSION_DECONSTRUCTION)) {
					NearbyObject = NULL;
					return(false);
				}
				// A transport lifted by a carryall or taken into another hold is off the map and cannot be boarded.
				if (techno->RTTI != RTTI_BUILDING && techno->IsInLimbo) {
					NearbyObject = NULL;
					return(false);
				}
				// Vehicles waiting at a service depot take the pad in line order (unit.h).
				if (RTTI == RTTI_UNIT && techno->RTTI == RTTI_BUILDING && ((BuildingClass const *)techno)->Class->IsCanUnitRepair
					&& !((UnitClass const *)this)->Depot_Has_Turn((BuildingClass const *)techno)) {
					return(false);
				}
				// Hold the queue position without grabbing radio if the depot/pad is offline, stunned, or busy.
				if (techno->RTTI == RTTI_BUILDING && Transmit_Message(RADIO_CAN_LOAD, techno) != RADIO_ROGER) {
					// This call tells a craft on the pad to leave. A person's craft waits until the pad is free instead.
					if (RTTI == RTTI_AIRCRAFT && !House->Is_Human_Player() && ((BuildingClass *)techno)->Class->IsCanUnitReload && !((BuildingClass *)techno)->Class->IsCanUnitRepair) {
						Transmit_Message(RADIO_DOCKING, techno);
					}
					return(false);
				}
				// A hello first hangs up on whoever this object is talking to. None is sent to a
				// transport busy with another passenger, nor while something else holds this radio.
				if (techno->RTTI != RTTI_BUILDING && ((techno->In_Radio_Contact() && techno->Contact_With_Whom() != this)
					|| (In_Radio_Contact() && Contact_With_Whom() != techno))) {
					return(false);
				}
				if (Transmit_Message(RADIO_HELLO, techno) == RADIO_ROGER) {

					// A transport without room for this object, or one that filled up while it waited,
					// turns it away. Forgetting the transport keeps a later order from being pulled back here.
					if (techno->RTTI != RTTI_BUILDING && Transmit_Message(RADIO_CAN_LOAD, techno) != RADIO_ROGER) {
						Transmit_Message(RADIO_OVER_OUT, techno);
						NearbyObject = NULL;
						Assign_Destination(NULL);
						Enter_Idle_Mode();
						return(true);
					}

					Assign_Mission(MISSION_ENTER);
					Assign_Destination(techno);
					NearbyObject = NULL;
					return(true);
				}
				if (techno->RTTI == RTTI_BUILDING && RTTI == RTTI_AIRCRAFT && !House->Is_Human_Player()) {
					if (((BuildingClass*)techno)->Class->IsCanUnitReload && !((BuildingClass*)techno)->Class->IsCanUnitRepair) {
						Transmit_Message(RADIO_DOCKING, techno);
						return(false);
					}
				}
			}
		} else {
			NearbyObject = NULL;
		}
	}
	return(false);
}


/// <summary>
/// Assigns a MISSION_MOVE toward a cell near the cached nearby object.
/// Clears the nearby object reference if it is no longer active.
/// </summary>
/// <returns>True if a move mission was assigned; false otherwise.</returns>
bool TechnoClass::Move_To_Object_Nearby(void)
{
	if (NearbyObject != NULL) {
		if (NearbyObject->IsActive) {
			TechnoClass * techno = NearbyObject->As_TechnoClass();
			if (techno != NULL) {
				Cell spot = CELL_NONE;
				if (RTTI == RTTI_UNIT && techno->RTTI == RTTI_BUILDING && ((BuildingClass const *)techno)->Class->IsCanUnitRepair) {
					spot = ((UnitClass *)this)->Depot_Wait_Cell((BuildingClass const *)techno);
				}
				Assign_Destination(&Map[spot != CELL_NONE ? spot : Nearby_Location(techno)]);
				Assign_Mission(MISSION_MOVE);
				return(true);
			}
		} else {
			NearbyObject = NULL;
		}
	}
	return(false);
}


/// <summary>
/// Scatters any infantry that were heading into this object.
/// The base object never receives infantry, so the routine does nothing here. Objects
/// that infantry can be sent into override it.
/// </summary>
void TechnoClass::Scatter_Incoming_Infantry(void) const
{

}


bool TechnoClass::Has_Passenger(FootClass const * passenger) const
{
	if (passenger == NULL) {
		return(false);
	}
	FootClass const * node = Cargo.Attached_Object();
	for (int guard = 0; node != NULL && guard < 128; guard++) {
		if (node == passenger) {
			return(true);
		}
		node = (node->Next != NULL && node->Next->Is_Foot()) ? static_cast<FootClass const *>(node->Next) : NULL;
	}
	return(false);
}


bool TechnoClass::Eject_Passenger(FootClass * passenger)
{
	(void)passenger;
	return(false);
}


/// <summary>
/// Keeps this object's blip in the right place on the radar.
/// This routine is called as the object moves about. It works out where the object now
/// belongs on the radar and moves its tracking entry to suit, announcing the first
/// sighting of a cloaked or subterranean enemy as it does so. An object that has come
/// out from under the shroud is marked as discovered while it is at it.
/// </summary>
/// <param name="force_update">Should the radar position be recomputed even for a building?</param>
void TechnoClass::Update_Radar_Position(bool force_update)
{
	if (IsInLimbo) {
		if (IsRadarTracked) {
			Radar_Untrack();
		}
		return;
	}

	if (!IsDiscoveredByPlayer && Session.Type == GAME_NORMAL && Debug_Map) {
		IsDiscoveredByPlayer = !Map.Is_Shrouded(Center_Coord());
	}

	Point2D point;
	if (RTTI != RTTI_BUILDING || force_update) {
		point = Map.Coord_To_Radar_Pixel(PositionCoord, false);
	} else {
		point = RadarPos;
	}

	DetectedType detected = DETECTED_NONE;
	bool visible = Is_Radar_Visible(detected);
	Rect radar_rect = Map.RadarSurface->Get_Rect();

	if (detected != DETECTED_NONE) {
		if (visible && (!Is_Foot() || ((FootClass *)this)->CurrentTube < TUBE_FIRST)) {
			if (Submit_Radar_Event(RADAREVENT_ENEMY_SENSED, Get_Coord().As_Cell())) {
				if (detected == DETECTED_CLOAKED) {
					Speak(VOX_CLOAKED_DETECTED);
				} else if (detected == DETECTED_SUBTERRANEAN) {
					Speak(VOX_SUBTERRANEAN_DETECTED);
				}
			}
		}
	}

	if (!radar_rect.Is_Point_Within(point)) {
		if (visible) {
			visible = Map.In_Local_Radar(Get_Target_Cell_Ptr());
			if (visible) {
				point = Map.Coord_To_Radar_Pixel(Get_Coord(), true);
			}
		}
	}

	if (IsRadarTracked) {
		if (point != RadarPos || !visible) {
			Radar_Untrack();
		}
	}

	RadarPos = point;

	if (!IsRadarTracked && visible) {
		Radar_Track();
	}

	if (House == PlayerPtr && RadarFlashTimer > 0) {
		if (((int)RadarFlashTimer) % Rule->FlashFrameTime == 0) {
			Plot_On_Radar();
		}
	}
}


/// <summary>
/// Returns the maximum speed from the techno type class, or 0 if the type is NULL.
/// </summary>
/// <returns>The type's MaxSpeed, or 0 when no type is present.</returns>
int TechnoClass::Get_Max_Speed(void) const
{
	TechnoTypeClass const * ttype = TClass;
	if (ttype) {
		return(ttype->MaxSpeed);
	}
	return(0);
}


/// <summary>
/// Sets the object that is speaking through the talk bubble.
/// This routine is used by trigger actions and team missions to put a bubble over a
/// character for a while and to take it away again afterwards. Giving the bubble to
/// someone also lifts the shroud around them, so the player can see who is talking.
/// </summary>
/// <param name="techno">The object doing the talking. Pass NULL to clear the bubble.</param>
/// <param name="bubble">The bubble to display. TALK_NONE clears it.</param>
void TechnoClass::Set_Talker(TechnoClass * techno, TalkType bubble)
{
	if (techno != NULL && bubble != TALK_NONE) {
		TalkBubbleType = bubble;
		TalkBubbleOwner = techno;
		TalkBubbleTimer = Rule->TalkBubbleTime;
		Map.Sight_From(techno->Center_Coord(), 2, PlayerPtr);
	} else {
		TalkBubbleType = TALK_NONE;
		TalkBubbleOwner = NULL;
		TalkBubbleTimer = 0;
	}
}


/// <summary>
/// Plays the boarding or unloading sound effect at a transport vehicle or aircraft when a unit or
/// soldier enters or exits it. Checks per-type EnterTransportSound/LeaveTransportSound overrides
/// first, then [AudioVisual] TransportEnterSound/TransportLeaveSound, then stock fallbacks so
/// campaigns also play the cue without altering simulation state.
/// </summary>
void TechnoClass::Play_Transport_Sound(TechnoClass const * transport, bool entering)
{
	if (transport == NULL || ScenarioInit > 0 || transport->TClass == NULL) {
		return;
	}
	Coord const where = transport->Center_Coord();
	if (Map.Is_Shrouded_Apparent(where)) {
		return;
	}
	if (Scen != NULL && Scen->Special.IsFogOfWar && Map[where].IsFogged
		&& (PlayerPtr == NULL || transport->House == NULL || !transport->House->Is_Ally(PlayerPtr))) {
		return;
	}

	bool const is_carryall = (transport->RTTI == RTTI_AIRCRAFT && ((AircraftTypeClass const *)transport->TClass)->IsCarryall);
	char const * context = is_carryall
		? (entering ? "CarryallPickup" : "CarryallDrop")
		: (entering ? "TransportEnter" : "TransportLeave");

	VocType voc = entering ? transport->TClass->EnterTransportSound : transport->TClass->LeaveTransportSound;
	if (voc == VOC_NONE && RuleINI != NULL) {
		voc = RuleINI->Get_VocType("AudioVisual", entering ? "TransportEnterSound" : "TransportLeaveSound", VOC_NONE);
	}
	if (voc == VOC_NONE) {
		voc = VocClass::From_Name(is_carryall
			? (entering ? "GATEUP1" : "GATEDWN1")
			: (entering ? "SANDBAG1" : "GATEDWN1"));
	}
	if (voc != VOC_NONE) {
		Sound_Effect(voc, where, WORLD_OTHER, context);
	}
}
