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

/* $Header: /CounterStrike/UNIT.CPP 1     3/03/97 10:26a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : UNIT.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : September 10, 1993                                           *
 *                                                                                             *
 *                  Last Update : November 3, 1996 [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Recoil_Adjust -- Adjust pixel values in direction specified.                              *
 *   UnitClass::AI -- AI processing for the unit.                                              *
 *   UnitClass::APC_Close_Door -- Closes an APC door.                                          *
 *   UnitClass::APC_Open_Door -- Opens an APC door.                                            *
 *   UnitClass::Active_Click_With -- Intercepts the active click to see if deployment is possib*
 *   UnitClass::Active_Click_With -- Performs specified action on specified cell.              *
 *   UnitClass::Approach_Target -- Handles approaching the target in order to attack it.       *
 *   UnitClass::Assign_Destination -- Assign a destination to a unit.                          *
 *   UnitClass::Blocking_Object -- Determines how a object blocks a unit                       *
 *   UnitClass::Can_Enter_Cell -- Determines cell entry legality.                              *
 *   UnitClass::Can_Fire -- Determines if turret can fire upon target.                         *
 *   UnitClass::Click_With -- Handles player map clicking while this unit is selected.         *
 *   UnitClass::Credit_Load -- Fetch the full credit value of cargo carried.                   *
 *   UnitClass::Crew_Type -- Fetches the kind of crew that this object produces.               *
 *   UnitClass::Debug_Dump -- Displays the status of the unit to the mono monitor.             *
 *   UnitClass::Desired_Load_Dir -- Determines the best cell and facing for loading.           *
 *   UnitClass::Draw_It -- Draws a unit object.                                                *
 *   UnitClass::Edge_Of_World_AI -- Check for falling off the edge of the world.               *
 *   UnitClass::Enter_Idle_Mode -- Unit enters idle mode state.                                *
 *   UnitClass::Fire_Direction -- Determines the direction of firing.                          *
 *   UnitClass::Firing_AI -- Handle firing logic for this unit.                                *
 *   UnitClass::Flag_Attach -- Attaches a house flag to this unit.                             *
 *   UnitClass::Flag_Remove -- Removes the house flag from this unit.                          *
 *   UnitClass::Goto_Clear_Spot -- Finds a clear spot to deploy.                               *
 *   UnitClass::Goto_Tiberium -- Search for and head toward nearest available Tiberium patch.  *
 *   UnitClass::Greatest_Threat -- Fetches the greatest threat for this unit.                  *
 *   UnitClass::Harvesting -- Harvests tiberium at the current location.                       *
 *   UnitClass::Init -- Clears all units for scenario preparation.                             *
 *   UnitClass::Limbo -- Limbo this unit.                                                      *
 *   UnitClass::Mission_Guard -- Special guard mission override processor.                     *
 *   UnitClass::Mission_Guard_Area -- Guard area logic for units.                              *
 *   UnitClass::Mission_Harvest -- Handles the harvesting process used by harvesters.          *
 *   UnitClass::Mission_Hunt -- This is the AI process for aggressive enemy units.             *
 *   UnitClass::Mission_Move -- Handles special move mission overrides.                        *
 *   UnitClass::Mission_Repair -- Handles finding and proceeding on a repair mission.          *
 *   UnitClass::Mission_Unload -- Handles unloading cargo.                                     *
 *   UnitClass::Offload_Tiberium_Bail -- Offloads one Tiberium quantum from the object.        *
 *   UnitClass::Ok_To_Move -- Queries whether the vehicle can move.                            *
 *   UnitClass::Overlap_List -- Determines overlap list for units.                             *
 *   UnitClass::Overrun_Square -- Handles vehicle overrun of a cell.                           *
 *   UnitClass::Per_Cell_Process -- Performs operations necessary on a per cell basis.         *
 *   UnitClass::Pip_Count -- Fetches the number of pips to display on unit.                    *
 *   UnitClass::Random_Animate -- Handles random idle animation for the unit.                  *
 *   UnitClass::Read_INI -- Reads units from scenario INI file.                                *
 *   UnitClass::Receive_Message -- Handles receiving a radio message.                          *
 *   UnitClass::Reload_AI -- Perform reload logic for this unit.                               *
 *   UnitClass::Rotation_AI -- Process any turret or body rotation.                            *
 *   UnitClass::Scatter -- Causes the unit to scatter to a nearby location.                    *
 *   UnitClass::Set_Speed -- Initiate unit movement physics.                                   *
 *   UnitClass::Shape_Number -- Fetch the shape number to use for this unit.                   *
 *   UnitClass::Should_Crush_It -- Determines if this unit should crush an object.             *
 *   UnitClass::Sort_Y -- Give Y coordinate sort value for unit.                               *
 *   UnitClass::Start_Driver -- Starts driving and reserves destination cell.                  *
 *   UnitClass::Take_Damage -- Inflicts damage points on a unit.                               *
 *   UnitClass::Tiberium_Check -- Search for and head toward nearest available Tiberium patch. *
 *   UnitClass::Tiberium_Load -- Determine the Tiberium load as a percentage.                  *
 *   UnitClass::Try_To_Deploy -- The unit attempts to "deploy" at current location.            *
 *   UnitClass::UnitClass -- Constructor for units.                                            *
 *   UnitClass::Unlimbo -- Removes unit from stasis.                                           *
 *   UnitClass::What_Action -- Determines action to perform on specified cell.                 *
 *   UnitClass::What_Action -- Determines what action would occur if clicked on object.        *
 *   UnitClass::Write_INI -- Store the units to the INI database.                              *
 *   UnitClass::delete -- Deletion operator for units.                                         *
 *   UnitClass::new -- Allocate a unit slot and adjust access arrays.                          *
 *   UnitClass::~UnitClass -- Destructor for unit objects.                                     *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"
#include "badlandsfloodruntime.h"
#include "habitatmap.h"
#include "healersupport.h"
#include "maprules.h"
#include "omnifireturret.h"
#include "opportunityfire.h"
#include "walltarget.h"

#include "unit.h"
#include "roadtraffic.h"
#include "simcrowd.h"
#include "unitidle.h"
#include "wakeanim.h"

#include "_bench.h"
#include "_convert.h"
#include "_map.h"
#include "_mixfile.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "aidefend.h"
#include "_weapon.h"
#include "achievements.h"
#include "actionspot.h"
#include "aifix.h"
#include "aiknowctl.h"	// know-2430
#include "aiopportunity.h"
#include "airclear.h"
#include "airharv.h"
#include "airharvloco.h"
#include "amphibfx.h"
#include "gputerrain.h"
#include "softterrain.h"
#include "rulegate.h"
#include "transportexit.h"
#include "aibasectl.h"
#include "aircraft.h"
#include "airctype.h"
#include "anim.h"
#include "artfile.h"
#include "astar.h"
#include "bench.h"
#include "blit.h"
#include "building.h"
#include "foundryart.h"
#include "foundrylogic.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "ccfile.h"
#include "ccrand.h"
#include "cell.h"
#include "cheats.h"
#include "classlist.h"
#include "collapsefx.h"
#include "combat.h"
#include "commandeerpick.h"
#include "conquer.h"
#include "creature3d.h"
#include "crewcount.h"
#include "damagefx.h"
#include "deployedvehicle.h"
#include "deploytag.h"
#include "draw.h"
#include "elevrail.h"
#include "engineermulti.h"
#include "fog.h"
#include "gpusprite.h"
#include "cloak.h"
#include "gpumesh.h"
#include "mechprint.h"
#include "voxdrsys.h"
#include "building3d.h"
#include "vehicle3d.h"
#include "voxmeta.h"
#include "voxelalt.h"
#include "depotwait.h"
#include "bluetibmath.h"
#include "harvesterexit.h"
#include "harvesterretry.h"
#include "harvscatter.h"
#include "harvwait.h"
#include "harvwarn.h"
#include "hdpictures.h"
#include "house.h"
#include "horde.h"
#include "houstype.h"
#include "hoverfx.h"
#include "hovertilt.h"
#include "hullground.h"
#include "idleanim.h"
#include "leapfx.h"
#include "leapfxmath.h"
#include "ilocos.h"
#include "incdec.h"
#include "firstwar.h"
#include "infantry.h"
#include "infantryphysics.h"
#include "infantryphysicsfx.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "ipiggy.h"
#include "isotype.h"
#include "lifeformthreat.h"
#include "lightcon.h"
#include "meshclip.h"
#include "mixfile.h"
#include "mono.h"
#include "narrowhigh.h"
#include "overlay.h"
#include "overtype.h"
#include "partsys.h"
#include "passengersize.h"
#include "revent.h"
#include "reversemove.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shotline.h"
#include "simcache.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "suprtype.h"
#include "super.h"
#include "spatialaudio.h"
#include "sun.h"
#include "swizzle.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "tag.h"
#include "tagtype.h"
#include "gamemode.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "terrain.h"
#include "tertiary.h"
#include "tiberium.h"
#include "tibstorage.h"
#include "tracker.h"
#include "tube.h"
#include "tunnel.h"
#include "tunneltraffic.h"
#include "unitactivity.h"
#include "unitengineer.h"
#include "unittransform.h"
#include "unittype.h"
#include "voc.h"
#include "vox.h"
#include "warhead.h"
#include "weapon.h"
#include "wildframes.h"

#include "bench.hh"
#include "color.hh"
#include "tube.hh"

#include "spritefx.h"
#include "unitchatter.h"
#include "ship.h"
#include "voxel.h"
#include "bgfxbackend.h"
#include "framesmooth.h"
#include "goptions.h"
#include "renderinterp.h"
#include "rollerfx.h"
#include "rollerfxmath.h"
#include "spawner.h"
#include "wheelspin.h"
#include "bodylean.h"
#include "vehicleattitude.h"
#include "vehicledynamics.h"
#include "walkfeet.h"
#include "wheel.h"
#include "wheelturn.h"
#include "wildlife.h"
#include "wildlight.h"
#include "railtraffic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

bool UnitClass::Is_Mine_Layer(void) const
{
	return Class->IniName == "MNLY" && RuleGate::Infantry_Mines() && CommandeeredFrom == HOUSE_NONE;
}


bool UnitClass::Can_Deploy_Now(void) const
{
	if (!Is_Mine_Layer()) {
		return TechnoClass::Can_Deploy_Now();
	}
	if (Ammo <= 0 || !House || !IsActive || IsInLimbo || !IsDown || IsOnBridge || IsTethered
		|| Is_Immobilized() || CurrentTube >= TUBE_FIRST || HeightAGL > 0) {
		return false;
	}
	Cell const cell = PositionCoord.As_Cell();
	StructType const type = BuildingTypeClass::From_Name("ATMINE");
	if (!Map.In_Radar(cell) || BadlandsFlood::Is_Channel_Cell(cell) || type == STRUCT_NONE || !BuildingTypes[type]->IsLandmine) {
		return false;
	}
	CellClass const & ground = Map[cell];
	return !ground.Cell_Building() && ground.Ramp == 0 && !ground.IsUnderBridge && ground.Tube == TUBE_NONE
		&& Ground[ground.Land_Type()].Build && !ground.Is_Tile_Closed_To_Building();
}


// Can a crusher not drive over this object: a horde soldier the mode keeps, or anything God mode covers?
static bool Is_Uncrushable_Here(ObjectClass const * object)
{
	return(Horde::Is_Uncrushable(object) || Cheats::Spares(object));
}


// Render-only lean of a car-mode wheeled vehicle in a turn (bodylean.h); 0 when it does not apply.
static float Body_Lean(UnitClass const & unit)
{
	if (!Options.SmoothTurning || Spawner_Frame_Checksum()) {
		return(0.0f);
	}
	if (!Is_Wheeled_Locomotion(unit.Class->Locomotor) || !WheeledLocomotionClass::Car_Mode_Allowed()) {
		return(0.0f);
	}
	if (unit.HeightAGL > 0 || unit.IsFalling || unit.IsSinking || unit.CurrentTube >= 0 || unit.IsInLimbo) {
		return(0.0f);
	}
	double speed = 0.0;
	double yaw16 = 0.0;
	if (!RenderInterp::Turn_Motion(&unit, speed, yaw16)) {
		return(0.0f);
	}

	// Backing up swings the hull the other way for the same heading change.
	if (unit.IsReverseDriving) {
		yaw16 = -yaw16;
	}
	double const max_speed = WheeledTurn::Car_Max_Step_Leptons(unit.Get_Max_Speed());
	float const roll = BodyLean::Roll(speed, yaw16, max_speed, unit.Class->Locomotor == CLSID_MotorcycleLocomotion);

	// A lean too small to see would only cost the unit its cached pose. BodyLean means a lean to the left by a positive roll; the
	// drawing's turn about the length of the hull raises the left side with it.
	return(std::fabs(roll) < 0.003f ? 0.0f : -roll);
}


/*
 * The ground under a hovering craft where it is drawn (hovertilt.h) and how much of its slope the hull leans, 0 .. 1. False where both
 * the ground and the locomotor's matrix are level, and for one on a bridge, in a tunnel or off the map.
 */
static bool Hover_Ground(UnitClass const & unit, HoverTilt::Slope & slope, float & share)
{
	if (unit.Class->Locomotor != CLSID_HoverLocomotion || unit.IsOnBridge || unit.IsInLimbo || unit.CurrentTube >= 0) {
		return(false);
	}
	Coord drawn = unit.Center_Coord();
	RenderInterp::Lerp(&unit, drawn);
	share = HoverTilt::Share(float(drawn.Z - Map.Get_Height_GL(drawn)));
	Coord const east(HoverTilt::PROBE, 0, 0);
	Coord const south(0, HoverTilt::PROBE, 0);
	slope = HoverTilt::Of_Ground(Map.Get_Height_GL(drawn + east) - Map.Get_Height_GL(drawn - east), Map.Get_Height_GL(drawn + south) - Map.Get_Height_GL(drawn - south));
	return(slope.Angle > 0.0f || Map[unit.PositionCoord].Ramp != 0);
}


static Matrix3D Leant(HoverTilt::Slope const & slope, float share)
{
	Matrix3D lean(true);
	lean.Rotate_Z(slope.Toward);
	lean.Rotate_Y(slope.Angle * share);
	lean.Rotate_Z(-slope.Toward);
	return(lean);
}


/*
 * The hull of a hovering craft over or on a slope. The locomotor has it either level or at the slope's full tilt, with nothing between;
 * drawn, it leans over as it comes down. Its shots go on starting from the locomotor's matrix.
 */
static void Hover_Hull(UnitClass const & unit, Matrix3D & hull, int & key)
{
	HoverTilt::Slope slope;
	float share = 0.0f;
	if (!Hover_Ground(unit, slope, share) || (share <= 0.0f && Map[unit.PositionCoord].Ramp == 0)) {
		return;		// Level either way, and its picture may come from the cache.
	}
	key = -1;
	int body_key = -1;
	hull = Leant(slope, share);
	hull.Rotate_Z(float(VoxelFacing::Apply(&unit, false, unit.PrimaryFacing.Current(), &body_key)));
}


// The hull of a vehicle on its wheels or tracks, on the ground it is drawn on. Its shots, too, go on starting from the locomotor's matrix.
static void Ground_Hull(UnitClass const & unit, HullGround::Stand const & stand, Matrix3D & hull, int & key)
{
	if (!stand.Applies || (stand.Level && hull[2].Z > 0.99999f)) {
		return;
	}
	key = -1;
	Matrix3D ground(true);
	ground.Translate_Z(stand.Rise);
	ground = ground * stand.Ground;
	if (DriveLocomotionClass * const drive = dynamic_cast<DriveLocomotionClass *>(unit.Locomotion.GetInterfacePtr())) {
		hull = drive->Draw_On(ground, &key);
	} else {
		int body_key = -1;
		hull = ground;
		hull.Rotate_Z(float(VoxelFacing::Apply(&unit, false, unit.PrimaryFacing.Current(), &body_key)));
	}
}


char const * const UnitClass::INI_NAME = "Units";

Rect UnitCompositeDirtyRect(RECT_NONE);


int UnitClass::Visceroid_Fire_List[FACING_COUNT] = { 100, 105, 110, 115, 120, 125, 90, 95 };


/*
**	This is the list of animation stages to use when the harvester
**	is to dump its load into the refinery. The offsets are based from the
**	start of the dump animation.
*/
int UnitClass::Harvester_Load_List[FACING_COUNT] = {4, 5, 6, 7, 0, 1, 2, 3};


/***********************************************************************************************
 * UnitClass::UnitClass -- Constructor for units.                                              *
 *                                                                                             *
 *    This constructor for units will initialize the unit into the game                        *
 *    system. It will be placed in all necessary tracking lists. The initial condition will    *
 *    be in a state of limbo.                                                                  *
 *                                                                                             *
 * INPUT:   classid  -- The type of unit to create.                                            *
 *                                                                                             *
 *          house -- The house owner of this unit.                                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/21/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
UnitClass::UnitClass(UnitTypeClass const * type, HouseClass * house) :
	BASECLASS(house),
	Class((UnitTypeClass *)type),
	Flagged(HOUSE_NONE),
	IsDumping(false),
	IsHarvesting(false),
	Reload(0),
	FiringSyncDelay(-1),
	VisceroidFacing(FACING_NONE),
	DeathCounter(-1),
	IdleWake(NULL),
	HarvesterDockID(0),
	LastRefinery(NULL),
	CommandeeredFrom(HOUSE_NONE),
	DepotLineFrame(0),
	FollowingMe(NULL),
	IsFollowing(false),
	IsCompositingToEightBitSurface(false),
	Charge(0),
	IFVMode(0),
	TurretIndex(0)
{
	Create_ID();
	if (house != NULL) {
		ActLike = ProductionFaction::House_Origin(house);
	}
	Units.Add(this);
	SimCache::On_Unit_Added(this);
	SecondaryFacing.Set(PrimaryFacing.Current());

	if (Class != NULL) {
		Locomotion = Create_Locomotor(Class->Locomotor);
		Locomotion->Link_To_Object(this);
	}

	if (Class != NULL) {
		PrimaryFacing.Set_ROT(Class->ROT);
		SecondaryFacing.Set_ROT(Class->ROT);
		Ammo = Class->MaxAmmo;
		IsCloakable = Class->IsCloakable;
		Strength = Class->MaxStrength;
	}

	Reload = 0;

	if (Class != NULL) {
		Charge = Class->StartCharge;
	}

	if (House != NULL) {
		House->Tracking_Add(this);
	}

	// It may unfold with no notice, and its build-up is drawn in the next picture.
	if (Class != NULL && Class->DeploysInto != NULL) {
		HdPictures::Read_Buildup(*Class->DeploysInto);
	}

	Init();

	TargetTracker.Add_Index(Fetch_ID(), this);
}


/***********************************************************************************************
 * UnitClass::~UnitClass -- Destructor for unit objects.                                       *
 *                                                                                             *
 *    This destructor will lower the unit count for the owning house as well as inform any     *
 *    other units in communication, that this unit is about to leave reality.                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/15/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
UnitClass::~UnitClass(void)
{
	if (IdleWake != NULL) {
		if (IdleWake->IsActive) {
			IdleWake->Delete_Me();
		}
		IdleWake = NULL;
	}

	if (GameActive && Class != NULL && House != NULL) {

		if (House->Can_Build(Class, false, false) == -1) {
			House->IsRecalcNeeded = true;
		}

		/*
		**	Remove this member from any team it may be associated with. This must occur at the
		**	top most level of the inheritance hierarchy because it may call virtual functions.
		*/
		if (Team != NULL) {
			Team->Remove(this);
			Team = NULL;
		}

		House->Tracking_Remove(this);

		/*
		**	If there are any cargo members, delete them.
		*/
		while (Cargo.Is_Something_Attached()) {
			delete Cargo.Detach_Object();
		}

		Limbo();
	}

	if (GameActive && Class != NULL && Class->IsTrain) {
		RailTraffic::On_Unit_Removed(this);
	}
	Detach_This_From_All(this);
	Units.Delete(this);
	SimCache::On_Unit_Removed(this);
	TargetTracker.Remove_Index(Fetch_ID());
	IsActive = false;
}


#ifdef _DEBUG
/***********************************************************************************************
 * UnitClass::Debug_Dump -- Displays the status of the unit to the mono monitor.               *
 *                                                                                             *
 *    This displays the current status of the unit class to the mono monitor. By this display  *
 *    bugs may be tracked down or prevented.                                                   *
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
void UnitClass::Debug_Dump(MonoClass * mono) const
{
	mono->Set_Cursor(0, 0);
	mono->Set_Cursor(47, 5);mono->Printf("%02X:%02X", SecondaryFacing.Current(), SecondaryFacing.Desired());

	mono->Set_Cursor(1, 11);mono->Printf("%3d", Storage.Get_Total_Amount());
	mono->Set_Cursor(7, 11);mono->Printf("%5d", Storage.Get_Total_Value());

	mono->Fill_Attrib(66, 13, 12, 1, IsDumping ? MonoClass::INVERSE : MonoClass::NORMAL);

	BASECLASS::Debug_Dump(mono);
}
#endif


/// <summary>
/// Handles a unit's passage through a tunnel.
/// This routine walks the vehicle along the segments of the tube it entered, following the
/// tunnel's slope, and hands it back to the map at the far mouth. If the exit cell is
/// already spoken for the unit waits underground, first shooing any idle occupier away.
/// </summary>
void UnitClass::Tunnel_AI(void)
{
	TubeClass * tube = Tubes[CurrentTube];
	FacingType active_dir = tube->Dirs[CurrentTubeDir];
	bool finished = (active_dir == FACING_NONE);
	if (!finished) {
		int const distance = Distance(LastTubeCoord);
		Get_Coord();	/// Result discarded.

		DirType const direction = DirType().Direction(Center_Coord(), LastTubeCoord);
		int speed = static_cast<int>(static_cast<int>(Class->MaxSpeed) * 1.5);
		if (Class->IsTrain && RuleGate::Train_Cars_Follow_Route()) {
			UnitClass const * head = this;
			for (int step = 0; step < Units.Count() && head->IsFollowing; step++) {
				UnitClass const * prev = NULL;
				for (int i = 0; i < Units.Count(); i++) {
					if (Units[i] != NULL && Units[i]->FollowingMe == head) {
						prev = Units[i];
						break;
					}
				}
				if (prev == NULL || prev == head) break;
				head = prev;
			}
			int min_speed = static_cast<int>(head->Class->MaxSpeed);
			UnitClass const * car = head->FollowingMe;
			for (int step = 0; car != NULL && step < Units.Count(); step++) {
				min_speed = std::min(min_speed, static_cast<int>(car->Class->MaxSpeed));
				if (car == car->FollowingMe) break;
				car = car->FollowingMe;
			}
			speed = std::max(1, min_speed);
		}

		Coord exit(tube->Exit);
		Coord enter(tube->Enter);
		int const total_steps = std::max(1, tube->Count);
		int const enter_height = Map.Get_Height_GL(enter);
		int const height_step = (Map.Get_Height_GL(exit) - enter_height) / total_steps;

		if (distance <= speed) {
			CurrentTubeDir++;
			active_dir = tube->Dirs[CurrentTubeDir];
			finished = (active_dir == FACING_NONE);
			PositionCoord = LastTubeCoord;

			if (!finished) {
				Coord const coord = Adjacent_Cell(LastTubeCoord, active_dir);
				Coord const delta = Map[coord].Cell_Coord() - Map[LastTubeCoord].Cell_Coord();
				LastTubeCoord += Coord(delta.X, delta.Y, 0);
				LastTubeCoord.Z += height_step;

				DirType const dir = DirType().Direction(Center_Coord(), LastTubeCoord);
				Coord new_coord = Move_Coord(PositionCoord, dir, speed - distance);
				double const divisor = (active_dir % 2) ? (CELL_LEPTON_H * M_SQRT2) : CELL_LEPTON_H;
				new_coord.Z += (speed - distance) / divisor * height_step;
				PositionCoord = new_coord;
			}
		} else {
			Coord new_coord = Move_Coord(Get_Coord(), direction, speed);
			double const divisor = (active_dir % 2) ? (CELL_LEPTON_H * M_SQRT2) : CELL_LEPTON_H;
			new_coord.Z += speed / divisor * height_step;
			PositionCoord = new_coord;
		}

		if (TunnelTraffic::Should_Advance_Tunnel_Anim(finished, active_dir >= FACING_FIRST && active_dir < FACING_COUNT)) {
			PrimaryFacing.Set_Desired(DirType(active_dir));
			if (Class->ROT <= 0) {
				PrimaryFacing.Set(DirType(active_dir));
			}
			Set_Speed(1);
			if ((Frame % std::max(1, Class->WalkRate)) == 0) {
				TotalFramesWalked++;
			}
			return;
		}
	}

	if (finished) {
		CellClass * cellptr = &Map[Get_Coord()];
		auto check_exit_clear = [&](CellClass const * cptr, bool & out_was_marked) {
			out_was_marked = true;
			bool clear = !(cptr->Flag.Occupy.Vehicle || cptr->Cell_Building() != NULL);
			for (ObjectClass * occupier = cptr->Cell_Occupier(); occupier != NULL; occupier = occupier->Next) {
				if (occupier == this) {
					out_was_marked = false;
				} else if (occupier->RTTI == RTTI_UNIT || occupier->RTTI == RTTI_INFANTRY || occupier->RTTI == RTTI_BUILDING) {
					clear = false;
				}
			}
			return(clear);
		};

		bool was_marked = true;
		bool was_down = check_exit_clear(cellptr, was_marked);
		if (!was_down) {
			for (ObjectClass * occupier = cellptr->Cell_Occupier(); occupier != NULL; ) {
				ObjectClass * next = occupier->Next;
				if (occupier != this && occupier->Is_Foot()) {
					FootClass * foot_occ = static_cast<FootClass *>(occupier);
					if (!foot_occ->Locomotion->Is_Moving() || (Map[Get_Coord()].Has_Tunnel() && !foot_occ->Locomotion->Is_Really_Moving_Now())) {
						TubeClass::Clear_Tunnel_Mouth(foot_occ, Get_Cell(), PrimaryFacing.Current().As_Dir8());
					}
				}
				occupier = next;
			}
			was_down = check_exit_clear(cellptr, was_marked);
		}

		if (!was_down) {
			TubeType const sibling = TubeClass::Find_Free_Sibling_Exit(CurrentTube, this);
			if (sibling >= TUBE_FIRST) {
				CurrentTube = sibling;
				tube = Tubes[sibling];
				Cell const sib_exit = tube->Exit;
				Coord sib_coord = sib_exit.As_Coord();
				sib_coord.Z = Map.Get_Height_GL(sib_coord);
				PositionCoord = sib_coord;
				LastTubeCoord = sib_coord;
				LastPathingCell = sib_exit;
				cellptr = &Map[sib_exit];
				was_down = check_exit_clear(cellptr, was_marked);
			}
		}

		if (was_down) {
			Cell const exit_cell = tube->Exit;
			Coord exit_coord(exit_cell, LastTubeCoord.Z);
			if (Class->IsTrain) {
				CellClass const & exit_map_cell = Map[exit_cell];
				bool const exit_on_elev = exit_map_cell.Is_Overlay_Elevated_Rail();
				IsOnBridge = exit_on_elev;
				if (exit_on_elev) {
					exit_coord.Z = Map.Get_Height_GL(exit_coord) + exit_map_cell.Bridge_Height_Leptons(exit_coord);
				}
			}
			PositionCoord = exit_coord;
			bool const clear_exit = (NavCom == cellptr || NavCom == NULL);
			CurrentTube = TUBE_NONE;
			Locomotion->Force_Immediate_Destination(COORD_NONE);

			if (was_marked) Mark(MARK_DOWN);

			IsPlanningToLook = true;
			Per_Cell_Process(PCP_END);
			if (!IsActive || IsInLimbo || IsFalling) {
				return;
			}
			Set_Speed(1);

			TubeClass * tube_here = Map[Get_Coord()].Get_Tunnel();
			if (tube_here != NULL) {
				PrimaryFacing.Set(DirType(DirType(tube_here->EnterDir).As_Int() - DirType(FACING_135).As_Int() - 1).Snap_To_8());
			}
			if ((clear_exit || NavCom == NULL) && RouteQueue.Count() == 0 && !In_Radio_Contact() && Map[Get_Coord()].Land_Type() == LAND_TUNNEL) {
				TubeClass::Clear_Tunnel_Mouth(this, Get_Cell(), PrimaryFacing.Current().As_Dir8());
			}
		} else {
			Set_Speed(0);
		}
	}
}


/***********************************************************************************************
 * UnitClass::AI -- AI processing for the unit.                                                *
 *                                                                                             *
 *    This routine will perform the AI processing necessary for the unit. These are non-       *
 *    graphic related operations.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::AI(void)
{
	if (DeathCounter != -1) {
		if (DeathCounter++ >= Class->MaxDeathCounter) {
			Explode();
			Mark(MARK_UP);
			Delete_Me();
			return;
		}
	}

	if (Charge < Class->MaxCharge && !Is_Immobilized()) {
		Charge++;
	}
	HideDepth = WildFrames::Next_Depth(HideDepth, IsToHide, (unsigned)Frame, Class->HideFrames);

	if (CurrentTube >= TUBE_FIRST) {
		Tunnel_AI();
		Update_Radar_Position();
		return;
	}

	FiringSyncDelay = std::max(-1, FiringSyncDelay - 1);

	if (Class->DeploysInto == Rule->BuildConst[0]) {
		if (House->IsBaseBuilding && !House->Is_Human_Player()) {
			if (Session.Type != GAME_NORMAL && House->ConYards.Count() == 0) {
				if (CurrentMission != MISSION_HUNT && CurrentMission != MISSION_UNLOAD) {
					Assign_Mission(MISSION_HUNT);
				}
			}
		}
	}

	/*
	**	Act on new orders if the unit is at a good position to do so.
	*/
	if (Ready_To_Commence()) {
//		if (MissionQueue == MISSION_NONE) Enter_Idle_Mode();
		Commence();
	}
	BASECLASS::AI();
	if (IsActive) {
		Process_Infantry_Collisions();
	}

	if (Class != NULL && (Class->IdleWakeAnim != NULL || IdleWake != NULL)) {
		bool const want_idle = WakeAnim::Should_Show_Idle_Wake(
			IsActive, IsInLimbo, Locomotion != NULL && Locomotion->Is_Moving_Now(),
			IsOnBridge, !IsInLimbo && Get_Cell_Ptr()->Land_Type() == LAND_WATER,
			Cloak == CLOAKED || Cloak == CLOAKING, Class->HideWakeWhenCloaked,
			Class->IdleWakeAnim != NULL, HeightAGL);
		if (want_idle) {
			if (IdleWake != NULL && (!IdleWake->IsActive || IdleWake->Class != Class->IdleWakeAnim)) {
				if (IdleWake->IsActive) {
					IdleWake->Delete_Me();
				}
				IdleWake = NULL;
			}
			if (IdleWake == NULL) {
				for (int i = 0; i < Anims.Count(); i++) {
					AnimClass * existing = Anims[i];
					if (existing != NULL && existing->IsActive && existing->xObject == this && existing->Class == Class->IdleWakeAnim) {
						IdleWake = existing;
						break;
					}
				}
				if (IdleWake == NULL) {
					AnimClass * created = new AnimClass(Class->IdleWakeAnim, PositionCoord);
					if (created != NULL) {
						created->Attach_To(this);
						IdleWake = created;
					}
				}
			}
		} else if (IdleWake != NULL) {
			if (IdleWake->IsActive) {
				IdleWake->Delete_Me();
			}
			IdleWake = NULL;
		}
	}

	if (Class != NULL && (Class->IsGunner || Class->IFVMode != 0 || Class->IniName == "FV")) {
		Update_Gunner_Weapon();
	}

	if (IsSinking) {
		static Coord _sink_coords[] = {
			Coord( 0, -1, 0),
			Coord( 1, -1, 0),
			Coord( 1,  0, 0),
			Coord( 1,  1, 0),
			Coord( 0,  1, 0),
			Coord(-1,  1, 0),
			Coord(-1,  0, 0),
			Coord( 0,  0, 0)
		};

		Coord coord = PositionCoord;
		coord += _sink_coords[PrimaryFacing.Current().As_Dir8()] * 3;
		PositionCoord = coord - Coord(0, 0, 9);

		if (HeightAGL < -400) {
			CollapseFX::Unit_Sinking_Ended(*this);
			Record_The_Kill(NULL);
			Delete_Me();
			return;
		}
	}

	if (!IsActive) {
		return;
	}

	if (Class != NULL && (Class->IsToHarvest || Class->IsToVeinHarvest)
		&& !IsInLimbo && !IsFalling && CurrentTube < TUBE_FIRST && Locomotion != NULL
		&& (NavCom != NULL || Locomotion->Is_Moving())) {
		Cell step_cell = Center_Coord().As_Cell();
		bool const on_bridge = Is_Moving_Onto_Bridge();
		for (int step = 0; step < 2; step++) {
			FacingType const face = Path[step];
			if (face < FACING_FIRST || face >= FACING_COUNT) {
				break;
			}
			step_cell = Adjacent_Cell(step_cell, face);
			if (Map.In_Local_Radar(step_cell)) {
				Request_Priority_Yield_At(step_cell, on_bridge);
			}
		}
	}

	if (SuperClass::Support_Loaner_AI(this)) {
		return;
	}

	/*
	**	Hack check to ensure that a harvester won't harvest if it is not harvesting.
	*/
	if (Mission != MISSION_HARVEST) {
		IsHarvesting = false;
	}

	/*
	**	Handle combat logic for this unit. It will determine if it has a target and
	**	if so, if conditions are favorable for firing. When conditions permit, the
	**	unit will fire upon its target.
	*/
	if (!Class->IsJellyfish && Wildlife::May_Fire(*this)) {
		Firing_AI();
	}

	/*
	**	Turret rotation processing. Handles rotating radar dish
	**	as well as conventional turrets if present. If no turret present, but
	**	it decides that the body should face its target, then body rotation
	**	would occur by this process as well.
	*/
	Rotation_AI();

	/*
	**	Delete this unit if it finds itself off the edge of the map and it is in
	**	guard or other static mission mode.
	*/
	if (Edge_Of_World_AI()) {
		return;
	}

	if (Class->IsSmallVisceroid || Class->IsLargeVisceroid) {
		Visceroid_AI();
	}

	if (Class->IsJellyfish)	{
		Jellyfish_AI();
	}

	if (Class->IsLimpetDrone && Fetch_Stage() >= 10) {
		Set_Stage(0);
	}

	/*
	**	Units will reload every so often if they are under the burden of
	**	being required to reload between shots.
	*/
	Reload_AI();

	/*
	**	Transporters require special logic handled here since there isn't a MISSION_WAIT_FOR_PASSENGERS
	**	mission that they can follow. Passenger loading is merely a part of their normal operation.
	*/
	if (Class->Max_Passengers() > 0) {

		/*
		**	Double check that there is a passenger that is trying to load or unload.
		**	If not, then close the door.
		*/
		if (!Door.Is_Door_Closed() && Mission != MISSION_UNLOAD && Transmit_Message(RADIO_TRYING_TO_LOAD) != RADIO_ROGER) {
			APC_Close_Door();
		}
	}

	/*
	**	Don't start a new mission unless the vehicle is in the center of
	**	a cell (not driving) and the door (if any) is closed.
	*/
	if (Ready_To_Commence()) {
		Commence();
	}

	/*
	**	A cloaked object that is carrying the flag will always shimmer.
	*/
	if (Cloak == CLOAKED && Flagged != HOUSE_NONE) {
		Do_Shimmer();
	}

	if ((unsigned)Frame % 16 == 0) {
		if ((CurrentMission == MISSION_GUARD_AREA || CurrentMission ==  MISSION_GUARD) && !House->Is_Human_Player() && MissionQueue == MISSION_NONE) {
			if (Strength < Class->MaxStrength && (ArchiveTarget == NULL || CurrentMission == MISSION_GUARD_AREA) && !Class->IsToHarvest && !Class->IsToVeinHarvest && !IsHoldingHill) {
				BuildingClass * repair = Find_Unit_Repair_Facility(House, this);
				if (repair != NULL) {
					if (ArchiveTarget == NULL) {
						ArchiveTarget = &Map[Get_Coord()];
					}
					Assign_Mission(MISSION_ENTER);
					Assign_Target(NULL);
					Assign_Destination(repair);
				}
			}
		}
	}
}


/***********************************************************************************************
 * UnitClass::Rotation_AI -- Process any turret or body rotation.                              *
 *                                                                                             *
 *    This routine will handle the rotation logic for the unit's turret (if it has one) as     *
 *    well as its normal body shape.                                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Rotation_AI(void)
{
	// A locked turret (LockTurret=yes) is drawn over the hull and turns only with it; it aims as a vehicle without a turret does.
	bool const free_turret = Class->IsTurretEquipped && !Class->IsLockTurret;
	bool omni_target_weapon = false;
	bool crane_repair = false;
	if (TarCom != NULL) {
		int const widx = What_Weapon_Should_I_Use(TarCom);
		WeaponDataStruct const * const wd = Class->Get_Weapon(widx);
		crane_repair = (wd != NULL && wd->Weapon != NULL)
			&& HealerSupport::Is_Crane_Repairer(true, Class->IsTurretEquipped, Combat_Damage(widx) < 0, wd->Weapon->UseSparkParticles);
		omni_target_weapon = crane_repair || (wd != NULL && wd->Weapon != NULL && wd->Weapon->IsOmniFire);
	}

	if (crane_repair && TarCom != NULL && Class->Speed == SPEED_TRACK && NavCom == NULL
		&& !Locomotion->Is_Moving() && !PrimaryFacing.Is_Rotating() && In_Range(TarCom, What_Weapon_Should_I_Use(TarCom))) {
		std::int16_t desired_raw = 0;
		if (HealerSupport::Crane_Hull_Desired_Facing(PrimaryFacing.Current().Facing, Direction(TarCom).Facing, Distance(TarCom), desired_raw)) {
			PrimaryFacing.Set_Desired(DirType(static_cast<int>(desired_raw)));
		}
	}

	if (TarCom != NULL && !IsRotating && OmniFireTurret::Should_Rotate_For_Target(omni_target_weapon)) {
		DirType dir = Direction(TarCom);

		if (free_turret) {
			SecondaryFacing.Set_Desired(dir);
		} else {

			/*
			**	Non turret equipped vehicles will rotate their body to face the target only
			**	if the vehicle isn't currently moving or facing the correct direction. This
			**	applies only to tracked vehicles. Wheeled vehicles never rotate to face the
			**	target, since they aren't maneuverable enough.
			*/
			if (Class->Speed == SPEED_TRACK && NavCom == NULL && !Locomotion->Is_Moving() && PrimaryFacing.Current() == dir) {
				PrimaryFacing.Set_Desired(dir);
			}
		}
	}

	if (Class->IsRadarEquipped) {
		SecondaryFacing.Set((Dir256)(SecondaryFacing.Current().As_Dir256() + DIR_STEP_32));
	} else {

		IsRotating = false;
		if (Class->IsTurretEquipped && !free_turret) {
			SecondaryFacing.Set_Desired(PrimaryFacing.Current());
			SecondaryFacing.Set(PrimaryFacing.Current());
		} else if (Class->IsTurretEquipped) {

			if (SecondaryFacing.Is_Rotating()) {

				/*
				**	If no further rotation is necessary, flag that the rotation
				**	has stopped.
				*/
				if (!Class->IsRadarEquipped) {
					IsRotating = SecondaryFacing.Is_Rotating();
				}
			} else {
				if (!OmniFireTurret::Should_Hold_Turret_On_Target(TarCom != NULL, omni_target_weapon)) {
					// A reversing unit keeps its turret over the hull, toward what it backs away from.
					if (NavCom == NULL || Is_Reversing() || Backs_To_Its_Goal()) {
						SecondaryFacing.Set_Desired(PrimaryFacing.Current());
					} else {
						SecondaryFacing.Set_Desired(Direction(NavCom));
					}
				}
			}
		}
	}

	// TurretArc: the turret stays within its arc of the hull and is carried round when the hull turns past it.
	if (Class->TurretArc > 0 && free_turret && !Class->IsRadarEquipped) {
		int const arc = ReverseMove::Arc_From_Degrees(Class->TurretArc);
		int const hull = PrimaryFacing.Current().Facing;
		int const want = std::clamp<int>(static_cast<short>(SecondaryFacing.Desired().Facing - hull), -arc, arc);
		int const now = static_cast<short>(SecondaryFacing.Current().Facing - hull);
		if (now > arc || now < -arc) {
			SecondaryFacing.Set(DirType(hull + std::clamp(now, -arc, arc)));
		}
		if (static_cast<short>(SecondaryFacing.Desired().Facing - hull) != want) {
			SecondaryFacing.Set_Desired(DirType(hull + want));
		}
	}
}


/***********************************************************************************************
 * UnitClass::Edge_Of_World_AI -- Check for falling off the edge of the world.                 *
 *                                                                                             *
 *    When a unit leaves the map it will be eliminated. This routine checks for this case      *
 *    and eliminates the unit accordingly.                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the unit eliminated by this routine?                                     *
 *                                                                                             *
 * WARNINGS:   Be sure to check for the return value and if 'true' abort any further processing*
 *             of the unit since it is dead. Only call this routine once per unit per          *
 *             game logic loop.                                                                *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Edge_Of_World_AI(void)
{
	if (Mission == MISSION_GUARD && !Map.In_Radar(Get_Coord()) && IsLocked) {
		if (Team != NULL) Team->IsLeaveMap = true;
		Stun();
		Delete_Me();
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * UnitClass::Reload_AI -- Perform reload logic for this unit.                                 *
 *                                                                                             *
 *    Some units require special reload logic. The V2 rocket launcher in particular. Perform   *
 *    this reload logic with this routine.                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this routine once per unit per game logic loop.                       *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Reload_AI(void)
{
	if (Class->IniName == "TRUK" && RuleGate::Infantry_Mines() && (int)Frame % (2 * TICKS_PER_SECOND) == 0
		&& !Locomotion->Is_Moving() && !Is_Immobilized() && !IsInLimbo && IsDown && HeightAGL <= 0 && House != nullptr) {
		auto const can_refill = [this](FootClass const * target, int carried, int capacity) {
			if (!target->IsActive || target->IsInLimbo || !target->IsDown || target->House == nullptr || target->Strength <= 0) {
				return false;
			}
			Coord const at = target->Center_Coord();
			Coord const here = Center_Coord();
			return FirstWar::Can_Supply(House->Is_Ally(target->House) && target->House->Is_Ally(House),
				target->IsOnBridge == IsOnBridge && target->HeightAGL <= 0 && target->CurrentTube < TUBE_FIRST,
				carried, capacity, at.X - here.X, at.Y - here.Y, CELL_LEPTON_W);
		};
		for (int i = 0; i < Infantry.Count(); ++i) {
			InfantryClass * soldier = Infantry[i];
			if (soldier && soldier->Is_Mine_Layer() && can_refill(soldier, soldier->Mines, soldier->Class->MaxMines)) {
				++soldier->Mines;
				soldier->Mark(MARK_CHANGE);
			}
		}
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass * layer = Units[i];
			if (layer && layer->Is_Mine_Layer() && can_refill(layer, layer->Ammo, layer->Class->MaxAmmo)) {
				++layer->Ammo;
				layer->Mark(MARK_CHANGE);
			}
		}
	}

	if (Class->MaxAmmo != -1 && Class->IsNoFireWhileMoving && Ammo < Class->MaxAmmo) {
		if (Locomotion->Is_Moving()) {
			Reload = Reload + 1;
		} else {
			if (Reload == 0) {
				Ammo++;
				if (Ammo < Class->MaxAmmo) {
					Reload = TICKS_PER_SECOND*30;
				}
				Mark(MARK_CHANGE);
			}
		}
	}
}


/// <summary>
/// Should this unit deploy in order to attack?
/// This routine is used to decide whether a deployable vehicle such as the tick tank is
/// better off digging in before it opens fire. A computer controlled tick tank only
/// bothers when its target warrants it and there is somewhere legal to set down.
/// </summary>
/// <returns>bool; Should the unit deploy before firing?</returns>
bool UnitClass::Deploy_To_Fire(void) const
{
	if (Class->IsDeployToFire) {
		return(true);
	}

	if (Class->DeploysInto != NULL && Class->DeploysInto->IsTickTank) {
		if (!House->Is_Human_Player() && TarCom != NULL) {
			switch (TarCom->What_Am_I()) {
				case RTTI_INFANTRY:
					return(false);

				case RTTI_UNIT:
					if (Map[Get_Coord()].Can_Build_Here()) {
						return(true);
					}
					return(false);

				case RTTI_BUILDING:
					return(false);
			}
		}
	}
	return(false);
}


/***********************************************************************************************
 * UnitClass::Firing_AI -- Handle firing logic for this unit.                                  *
 *                                                                                             *
 *    This routine wil check for and perform any firing logic required of this unit.           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This should be called only once per unit per game logic loop.                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Firing_AI(void)
{
	if (TarCom != NULL && PrimaryWeapon != NULL) {

		/*
		**	Determine which weapon can fire. First check for the primary weapon. If that weapon
		**	cannot fire, then check any secondary weapon. If neither weapon can fire, then the
		**	failure code returned is that from the primary weapon.
		*/
		int primary = What_Weapon_Should_I_Use(TarCom);
		FireErrorType ok = Can_Fire(TarCom, primary);
		WeaponTypeClass const * weapon = Get_Class_Weapon_Data(primary)->Weapon;

		if (weapon) {
			WarheadTypeClass const * warhead = weapon->WarheadPtr;
			if (warhead && warhead->IsWebby && TarCom->RTTI == RTTI_INFANTRY) {
				InfantryClass * inf = dynamic_cast<InfantryClass*>(TarCom);
				if (inf && inf->ProneStruggleTimer > warhead->WebDuration / 4) {
					Assign_Target(NULL);
					Assign_Mission(MISSION_GUARD);
					ok = FIRE_CANT;
				}
			}
		}

		if ((ok == FIRE_OK || ok == FIRE_FACING) && Deploy_To_Fire()) {
			Assign_Mission(MISSION_UNLOAD);
			return;
		}


		switch (ok) {
			case FIRE_ILLEGAL:
				if (Combat_Damage(primary) < 0) {
					TechnoClass const * obj = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)TarCom);
					if (!Can_Heal_Target(obj, primary) || obj->HealthRatio >= Rule->ConditionGreen) {
						Assign_Target(NULL);
					}
				}
				break;

			case FIRE_OK:
				if (!Class->IsFireAnim) {
					IsFiring = false;
				}

				if (Class->IsLargeVisceroid || Class->IsSmallVisceroid) {
					Set_Stage(UnitClass::Visceroid_Fire_List[Direction(TarCom).As_Dir8()]);
					Set_Rate(5);
				}

				if (primary != 1 && primary != TertiaryWeapon::Slot) {
					WeaponTypeClass const * weap = Get_Class_Weapon_Data(primary)->Weapon;
					if (weap != NULL) {
						int burst = BurstIndex % weap->Burst;
						if (burst < 2) {
							if (Class->FiringSyncFrame[burst] != -1) {
								bool is_firing_frame;
								if (FiringSyncDelay == -1) {
									FiringSyncDelay = 2 * Class->FiringFrames - 1;
									is_firing_frame = true;
								} else {
									is_firing_frame = FiringSyncDelay == Class->FiringSyncFrame[burst];
								}
								if (!is_firing_frame) {
									break;
								}
							}
						}
					}
				}

				Fire_At(TarCom, primary);
				break;

			case FIRE_FACING:
				if (Class->IsLockTurret || !Class->IsTurretEquipped) {
					if (NavCom == NULL && !Locomotion->Is_Moving()) {
						// A car-mode wheeled vehicle drives the turn (a pivot about its front wheels) from this tick on.
						if (Is_Wheeled_Locomotion(Class->Locomotor) && WheeledLocomotionClass::Car_Mode_Allowed()) {
							Locomotion->Do_Turn(Direction(TarCom));
						} else {
							PrimaryFacing.Set_Desired(Direction(TarCom));
						}
						SecondaryFacing.Set_Desired(PrimaryFacing.Desired());
					} else if (Is_Reversing() || Fires_On_Route()) {
						// A fixed gun on a reverse or a route never turns to its target, so one that left the arc is dropped for another.
						IsFiring = false;
						Assign_Target(NULL);
					}
				} else if (Class->TurretArc > 0 && !ReverseMove::In_Arc(PrimaryFacing.Current().Facing, Direction(TarCom).Facing, ReverseMove::Arc_From_Degrees(Class->TurretArc))) {
					// Outside the turret's arc: a stopped vehicle turns its hull; one on a route drops the target, as a fixed gun does.
					SecondaryFacing.Set_Desired(Direction(TarCom));
					if (NavCom == NULL && !Locomotion->Is_Moving()) {
						PrimaryFacing.Set_Desired(Direction(TarCom));
					} else if (Is_Reversing() || Fires_On_Route()) {
						IsFiring = false;
						Assign_Target(NULL);
					}
				} else {
					SecondaryFacing.Set_Desired(Direction(TarCom));
				}
				break;

			case FIRE_CLOAKED:
				IsFiring = false;
				Do_Uncloak();
				break;

			case FIRE_RANGE:
				/*
				**	MoveDropsTarget (Definitive rules): a player's vehicle on a move order only shoots
				**	at targets of opportunity; once the target is out of range it is dropped instead
				**	of chased, so the move order is never hijacked.
				*/
				if ((Rule->MoveDropsTarget && Mission == MISSION_MOVE && House->Is_Human_Player() && MissionQueue != MISSION_ATTACK)
					|| (Mission != MISSION_MOVE && Fires_On_Route())
					|| (Class->IsTrain && IsFollowing && RuleGate::Train_Cars_Follow_Route())) {
					IsFiring = false;
					Assign_Target(NULL);
					break;
				}
				[[fallthrough]];

			case FIRE_MUST_DEPLOY:
				IsFiring = false;
				Approach_Target();
				break;
		}
	}
}


/// <summary>
/// Handles the per frame logic for a visceroid.
/// This routine drives the creature's aimless wandering, sends a small visceroid off to
/// merge with any neighbor it stumbles across, and steers a wounded one onto Tiberium so
/// that it can heal.
/// </summary>
void UnitClass::Visceroid_AI(void)
{
	Cell cell = PositionCell;
	int stage = Fetch_Stage();

	if (stage >= 90) {
		if (stage % 5 == 4) {
			Set_Stage(TICKS_PER_SECOND * 2 * Random_Pick(0, 2));
			Set_Rate(1);
		}
		return;
	}

	if (stage % 30 == 29) {
		Set_Stage(TICKS_PER_SECOND * 2 * Random_Pick(0, 2));
	}
	Set_Rate(1);

	if (!Locomotion->Is_Moving()) {
		if (Class->IsSmallVisceroid) {
			FacingType facing = FACING_NW;
			for (int i = 0; i < FACING_COUNT; i++) {
				facing = FacingType(unsigned(facing + FACING_45) % FACING_COUNT);
				Cell adjacent = Adjacent_Cell(cell, facing);
				CellClass * cellptr = &Map[adjacent];
				ObjectClass * occupier = cellptr->Cell_Occupier();
				if (occupier != NULL && occupier->RTTI == RTTI_UNIT && ((UnitClass *)occupier)->Class->IsSmallVisceroid) {
					UnitClass * visceroid = (UnitClass *)occupier;
					if (visceroid->NavCom == NULL && visceroid->TarCom == NULL) {
						visceroid->Assign_Destination(this);
						VisceroidFacing = FACING_NONE;
					}
					return;
				}
			}
		}

		bool is_healing = false;
		if (HealthRatio < Rule->ConditionYellow) {
			if (Map[Center_Coord()].Land_Type() != LAND_TIBERIUM) {
				Goto_Tiberium(16, false);
				if (NavCom != NULL) {
					return;
				}
				VisceroidFacing = FACING_NONE;
			} else {
				VisceroidFacing = FACING_NONE;
				is_healing = true;
			}
		}

		if ((CurrentMission == MISSION_NONE || CurrentMission == MISSION_GUARD) && NavCom == NULL && TarCom == NULL) {
			FacingType dir;
			if (VisceroidFacing != FACING_NONE && Random_Pick(0, 2) != 0) {
				dir = VisceroidFacing;
			} else {
				dir = Random_Pick(FACING_FIRST, FacingType(FACING_COUNT - 1));
				VisceroidFacing = dir;
			}
			Cell adjacent = Adjacent_Cell(cell, dir);
			CellClass * cellptr = &Map[adjacent];
			if (Can_Enter_Cell(cellptr, dir, Get_Cell_Height(), &Map[cell]) == MOVE_OK && (!is_healing || cellptr->Land_Type() == LAND_TIBERIUM)) {
				Assign_Destination(cellptr);
			} else {
				VisceroidFacing = FACING_NONE;
			}
		}
	}
}


/// <summary>
/// Handles the per frame logic for a jellyfish.
/// This routine lets the jellyfish sting anything hostile that drifts into the cells
/// around it, and drives its animation between the idle and stinging states.
/// </summary>
void UnitClass::Jellyfish_AI(void)
{
	Cell pos = PositionCell;
	WeaponTypeClass const * weapon = Class->Get_Weapon(0)->Weapon;
	WarheadTypeClass const * warhead = weapon ? weapon->WarheadPtr : NULL;
	int stage = Fetch_Stage();

	bool time_to_attack = (stage % 8 == 0) || stage == 32;
	bool attacked = false;
	bool sound_played = false;

	if (warhead != NULL && time_to_attack) {
		Cell cell = (Cell)Center_Coord();
		CellClass * cellptr = &Map[cell];
		for (int x = -1; x <= 1; x++) {
			for (int y = -1; y <= 1; y++) {
				Cell newcell = cell + Cell(x, y);
				CellClass * newcellptr = &Map[newcell];
				if (newcellptr != NULL) {
					Coord cell_crd = newcellptr->Cell_Coord();
					if (abs(cell_crd.Z - PositionCoord.Z) < 3.0 * CELL_LEPTON / 2.0) {
						bool const occ_bridge = newcellptr->IsUnderBridge && !newcellptr->Is_Overlay_Elevated_Rail()
							&& (!cellptr->IsUnderBridge || IsOnBridge);
						ObjectClass * occupier = newcellptr->Cell_Occupier(occ_bridge);
						while (occupier != NULL) {
							ObjectClass * next = occupier->Next;
							if (occupier->IsActive && occupier->IsDown && !occupier->IsInLimbo && occupier->Is_Techno() && occupier != this) {
								TechnoClass * techno = dynamic_cast<TechnoClass *>(occupier);
								if (techno != NULL && techno != this && techno->Strength > 0) {
									UnitClass * unit = dynamic_cast<UnitClass *>(techno);
									bool visceroid = (unit != NULL && (unit->Class->IsSmallVisceroid || unit->Class->IsLargeVisceroid));

									bool invisible;
									if (unit == NULL) {
										BuildingClass * building = dynamic_cast<BuildingClass *>(techno);
										invisible = (building != NULL && (building->Class->IsInvisibleInGame));
									} else {
										invisible = false;
									}

									if (!visceroid && !invisible && !House->Is_Ally(techno)) {
										int damage = static_cast<int>(weapon->Attack * warhead->Armor_Modifier(techno->TClass->Armor));
										techno->Take_Damage(damage, 0, warhead, this);
										attacked = true;
									}
								}
							}
							occupier = next;
						}
					}
					if (attacked) {
						VocType const voc = (VocType)weapon->Sound.Pick(Scen->RandomNumber);
						if (!sound_played) {
							Sound_Effect(voc, Center_Coord(), WORLD_LIFEFORM);
							sound_played = true;
						}
					}
				}
			}
		}
	}

	switch (stage - 1) {

		case 15:
			if (attacked) {
				Set_Stage(16);
				Just_Set_Rate(3);
			} else {
				Set_Stage(0);
				Just_Set_Rate(1);
			}
			break;

		case 31:
			if (!time_to_attack || attacked) {
				Set_Stage(16);
				Just_Set_Rate(3);
			}
			break;

		case 32:
			if (time_to_attack && attacked) {
				Set_Stage(16);
				Just_Set_Rate(3);
			} else {
				Set_Stage(0);
				Just_Set_Rate(1);
			}
			break;

		default:
			if (stage >= 32 || stage < 0) {
				if (attacked) {
					Set_Stage(16);
					Just_Set_Rate(3);
				} else {
					Set_Stage(0);
					Just_Set_Rate(1);
				}
			}
			break;
	}

	Locomotion->Is_Moving();
}


/***********************************************************************************************
 * UnitClass::Receive_Message -- Handles receiving a radio message.                            *
 *                                                                                             *
 *    This is the handler function for when a unit receives a radio                            *
 *    message. Typical use of this is when a unit unloads from a hover                         *
 *    class so that clearing of the transport is successful.                                   *
 *                                                                                             *
 * INPUT:   from     -- Pointer to the originator of the message.                              *
 *                                                                                             *
 *          message  -- The radio message received.                                            *
 *                                                                                             *
 *          param    -- Reference to an optional parameter the might be needed to return       *
 *                      information back to the originator of the message.                     *
 *                                                                                             *
 * OUTPUT:  Returns with the radio message response.                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/22/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
RadioMessageType UnitClass::Receive_Message(RadioClass * from, RadioMessageType message, intptr_t & param)
{
	switch (message) {

		case RADIO_HELLO:
			if (Is_Aerial_Harvester() && Strength > 0 && from != NULL && from->RTTI == RTTI_BUILDING) {
				BuildingClass const * b = static_cast<BuildingClass const *>(from);
				bool const self_passive = House != NULL && House->Class != NULL && House->Class->IsMultiplayPassive;
				if (AirHarv::Can_Dock_At_Aerial_Refinery(true, self_passive, b->Class->IsAerialRefinery, Class->Dock.Is_In_List(b->Class), House->Is_Ally(b->House))) {
					if (Contact_With_Whom() == NULL || Contact_With_Whom() == from) {
						Set_Radio_Contact(from);
						return(RADIO_ROGER);
					}
					return(RADIO_NEGATIVE);
				}
			}
			break;

		/*
		**	Red Alert 2 style: a harvester set down by a carryall goes back to work by itself.
		*/
		case RADIO_UNTETHER:
			if (Rule->IsHarvesterAutoSeek && Class->IsToHarvest && !IsInLimbo && from != NULL &&
				(Mission == MISSION_SLEEP || MissionQueue == MISSION_SLEEP)) {
				AircraftClass * carrier = dynamic_cast<AircraftClass *>(from);
				if (carrier != NULL && carrier->Class->IsCarryall) {
					RadioMessageType result = BASECLASS::Receive_Message(from, message, param);
					Assign_Destination(NULL);
					Assign_Mission(MISSION_HARVEST);
					Commence();
					return(result);
				}
			}
			break;

		case RADIO_WANT_RIDE:
		{
			CellClass const & dest_cell = Map[Destination_Coord()];
			bool const under_bridge_not_on_bridge = dest_cell.IsUnderBridge && !Is_Moving_Onto_Bridge();
			Cell const pos_cell = PositionCell;
			BuildingClass const * bldg = (pos_cell != CELL_NONE && Map.In_Radar(pos_cell)) ? Map[pos_cell].Cell_Building() : NULL;
			bool const on_wf = (bldg != NULL && bldg->Class->IsWeaponsFactory);
			if (!CarryallRules::Can_Tote_Unit(
				true,
				Class->HabitatTerms.IsLocked,
				IsSinking,
				IsFalling,
				CurrentTube != TUBE_NONE,
				on_wf,
				under_bridge_not_on_bridge,
				true,
				Class->Is_Naval_Water_Only())) {
				return(RADIO_NEGATIVE);
			}
			if (Mission == MISSION_UNLOAD || IsTethered) {
				return(RADIO_NEGATIVE);
			}
			return(RADIO_ROGER);
		}

		case RADIO_HOLD_STILL:
			BASECLASS::Receive_Message(from, message, param);
			Assign_Destination(NULL);
			Assign_Target(NULL);
			Assign_Mission(MISSION_SLEEP);
			Clear_Navigation_List();
			if (!IsTethered || !In_Radio_Contact()) {
				Transmit_Message(RADIO_HELLO, from);
				Transmit_Message(RADIO_TETHER);
			}
			return(RADIO_ROGER);

		/*
		**	Asks if the passenger can load on this transport.
		*/
		case RADIO_CAN_LOAD:
			if (Class->Max_Passengers() == 0 || from == NULL || !House->Is_Ally(from)) return(RADIO_STATIC);
			// No transport carries an animal out of its habitat.
			if (from->Is_Foot() && static_cast<FootClass *>(from)->TClass->HabitatTerms.IsLocked) return(RADIO_STATIC);
			if (from->RTTI == RTTI_UNIT && !Class->IsVehicleTransport) return(RADIO_STATIC);
			if (Can_Fit_Passenger(from)) {
				Cell cell = PositionCell;
				CellClass * cellptr = &Map[cell];
				if (!cellptr->Is_Tile_With_Water() && !cellptr->Is_Tile_Shore()) {
					return(RADIO_ROGER);
				}
			}
			return(RADIO_NEGATIVE);

		/*
		**	Aerial harvesters dock at an offshore rig's elevated helipad (Docking_Coord),
		**	not its 2D footprint center. Handle RADIO_MOVE_HERE here so cruising over the
		**	rig's center cell at altitude never fires FootClass's 2D arrival check early.
		*/
		case RADIO_MOVE_HERE:
			if (Is_Aerial_Harvester()) {
				ObjectClass * object = (ObjectClass *)param;
				if (object != NULL && object->RTTI == RTTI_BUILDING) {
					BuildingClass * dock = static_cast<BuildingClass *>(object);
					if (dock->Class != NULL && dock->Class->IsAerialRefinery) {
						if (Is_Aerial_Perched() && Point2D(PositionCoord).Distance_To(Point2D(dock->Docking_Coord())) <= 48) {
							Transmit_Message(RADIO_IM_IN, dock);
							return(RADIO_YEA_NOW_WHAT);
						}
						if (Mission == MISSION_GUARD && MissionQueue == MISSION_NONE) {
							Assign_Mission(MISSION_MOVE);
						}
						if (MissionQueue == MISSION_ENTER && Ready_To_Commence()) {
							Commence();
						}
						Assign_Destination(dock);
						Shorten_Mission_Timer();
						return(RADIO_ROGER);
					}
				}
			}
			break;

		/*
		**	The refinery has told this harvester that it should begin the backup procedure
		**	so that proper unloading may take place.
		*/
		case RADIO_BACKUP_NOW:
			BASECLASS::Receive_Message(from, message, param);
			if (!IsRotating && PrimaryFacing.Current() != DIR_E) {
				Locomotion->Do_Turn(DirType(DIR_E));
			} else {
				if (!Locomotion->Is_Moving()) {
					TechnoClass	* whom = Contact_With_Whom();
					if (IsTethered && whom != NULL) {
						if (whom->RTTI == RTTI_BUILDING && Mission == MISSION_ENTER) {
							if (Transmit_Message(RADIO_IM_IN, whom) == RADIO_ROGER) {
								//Transmit_Message(RADIO_UNLOADED, whom);
							}
						}
					}
				}
			}
			return(RADIO_ROGER);

		/*
		**	This message is sent by the passenger when it determines that it has
		**	entered the transport.
		*/
		case RADIO_IM_IN:
			if (!ScenarioInit && from != NULL && from->RTTI == RTTI_INFANTRY) {
				Vehicle3D::Note_Transport_Board(*this, *static_cast<InfantryClass const *>(from));
			}
			if (PassengerSize::Hold_Full(Cargo.Total_Size(), Class->Max_Passengers())) {
				APC_Close_Door();
			}
			Update_Gunner_Weapon();
			return(RADIO_ATTACH);

		/*
		**	Docking maintenance message received. Check to see if new orders should be given
		**	to the impatient unit.
		*/
		case RADIO_DOCKING:

			/*
			**	If this transport is moving, then always abort the docking request.
			*/
			if (Locomotion->Is_Moving() || NavCom != NULL) {
				return(RADIO_NEGATIVE);
			}

			/*
			**	Check for the case of a docking message arriving from a unit that does not
			**	have formal radio contact established. This might be a unit that is standing
			**	by. If this transport is free to proceed with normal docking operation, then
			**	establish formal contact now. If the transport is completely full, then break
			**	off contact. In all other cases, just tell the pending unit to stand by.
			*/
			if (Contact_With_Whom() != from) {

				/*
				**	Can't ever load up so tell the passenger to bug off.
				*/
				if (!Has_Docking_Room(from)) {
					return(RADIO_NEGATIVE);
				}

				/*
				**	Establish contact and let the loading process proceed normally.
				*/
				if (!In_Radio_Contact()) {
					Transmit_Message(RADIO_HELLO, from);
				} else {

					/*
					**	This causes the potential passenger to think that all is ok and to
					**	hold on for a bit.
					*/
					//return(RADIO_ROGER);
				}
			}

			if (Class->Max_Passengers() > 0 && Has_Docking_Room(from)) {
				BASECLASS::Receive_Message(from, message, param);

				if (!Locomotion->Is_Moving() && !IsRotating && !IsTethered) {

					/*
					**	If the potential passenger needs someplace to go, then figure out a good
					**	spot and tell it to go.
					*/
					if (Transmit_Message(RADIO_NEED_TO_MOVE, from) == RADIO_ROGER) {

						/*
						**	Tell the potential passenger where it should go. If the passenger is
						**	already at the staging location, then tell it to move onto the transport
						**	directly.
						*/
						param = (intptr_t)this;
						if (Transmit_Message(RADIO_MOVE_HERE, param, from) != RADIO_ROGER) {
							Transmit_Message(RADIO_OVER_OUT, from);
						}

					}
				}
				return(RADIO_ROGER);
			}
			break;

		/*
		**	Something bad has happened to the object in contact with. Abort any coordinated
		**	activity with this object. Basically, ... run away! Run away!
		*/
		case RADIO_RUN_AWAY:
			if (Class->IsToHarvest || Class->IsToVeinHarvest) {
				if (IsDumping) {
					IsDumping = false;
					Scatter(COORD_NONE, true);
					Assign_Mission(MISSION_HARVEST);
					if (Ready_To_Commence()) {
						Commence();
					}
				}
			}
			break;


		/*
		**	When this message is received, it means that the other object
		**	has already turned its radio off. Turn this radio off as well.
		*/
		case RADIO_OVER_OUT:
			if (Mission == MISSION_RETURN) {
				Assign_Mission(MISSION_GUARD);
			}
			BASECLASS::Receive_Message(from, message, param);
			return(RADIO_ROGER);

	}
	return(BASECLASS::Receive_Message(from, message, param));
}


/***********************************************************************************************
 * UnitClass::Unlimbo -- Removes unit from stasis.                                             *
 *                                                                                             *
 *    This routine will place a unit into the game and out of its limbo                        *
 *    state. This occurs whenever a unit is unloaded from a transport.                         *
 *                                                                                             *
 * INPUT:   coord    -- The coordinate to make the unit appear.                                *
 *                                                                                             *
 *          dir      -- The initial facing to impart upon the unit.                            *
 *                                                                                             *
 * OUTPUT:  bool; Was the unit unlimboed successfully?  If the desired                         *
 *                coordinate is illegal, then this might very well return                      *
 *                false.                                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/22/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Unlimbo(Coord const & coord, Dir256 dir)
{
	if (BASECLASS::Unlimbo(coord, dir)) {

		SecondaryFacing.Set(dir);

		/*
		**	If it starts off the edge of the map, then it already starts cloaked.
		*/
		if (IsCloakable && !IsLocked) Cloak = CLOAKED;

		/*
		**	Units default to no special animation.
		*/
		if (Class->IsSmallVisceroid || Class->IsLargeVisceroid) {
			Set_Stage(Random_Pick(0, 29));
			Set_Rate(1);
		} else if (Class->IsJellyfish || Class->IsLimpetDrone) {
			Set_Stage(0);
			Set_Rate(1);
		} else {
			Set_Stage(0);
			Set_Rate(0);
		}

		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * UnitClass::Take_Damage -- Inflicts damage points on a unit.                                 *
 *                                                                                             *
 *    This routine will inflict the specified number of damage points on                       *
 *    the given unit. If the unit is destroyed, then this routine will                         *
 *    remove the unit cleanly from the game. The return value indicates                        *
 *    whether the unit was destroyed. This will allow appropriate death                        *
 *    animation or whatever.                                                                   *
 *                                                                                             *
 * INPUT:   damage-- The number of damage points to inflict.                                   *
 *                                                                                             *
 *          distance -- The distance from the damage center point to the object's center point.*
 *                                                                                             *
 *          warhead--The type of damage to inflict.                                            *
 *                                                                                             *
 *          source   -- Who is responsible for this damage?                                    *
 *                                                                                             *
 * OUTPUT:  Returns the result of the damage process. This can range from RESULT_NONE up to    *
 *          RESULT_DESTROYED.                                                                  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/30/1991 JLB : Created.                                                                 *
 *   07/12/1991 JLB : Script initiated by unit destruction.                                    *
 *   04/15/1994 JLB : Converted to member function.                                            *
 *   04/16/1994 JLB : Warhead modifier.                                                        *
 *   06/03/1994 JLB : Added the source of the damage target value.                             *
 *   06/20/1994 JLB : Source is a base class pointer.                                          *
 *   11/22/1994 JLB : Shares base damage handler for techno objects.                           *
 *   06/30/1995 JLB : Lasers do maximum damage against gunboat.                                *
 *   08/16/1995 JLB : Harvester crushing doesn't occur on early missions.                      *
 *=============================================================================================*/
ResultType UnitClass::Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced, bool no_crew)
{
	if (AirHarv::Is_Indestructible_Aerial_Harvester(Class->IsAerialHarvester, Class->IsImmune)) {
		damage = 0;
		return(RESULT_NONE);
	}

	if (Wildlife::Is_Unhurt(*this, source)) {
		return(RESULT_NONE);
	}

	if (Scen->Special.IsHarvesterImmune) {
		if (Rule->HarvesterUnit.Is_In_List(Class)) {
			if (warhead != NULL && warhead->LimpetFactor <= 0.0) {
				return(RESULT_NONE);
			}
		}
	}

	ResultType res = RESULT_NONE;

	/*
	**	Remember if this object was selected. If it was and it gets destroyed and it has
	**	passengers that pop out, then the passengers will inherit the select state.
	*/
	bool select = (IsSelected && House->Is_Player_Control());

	/*
	**	In order for a this to be damaged, it must either be a unit
	**	with a crew or a sandworm.
	*/
	res = BASECLASS::Take_Damage(damage, distance, warhead, source, forced, no_crew);

	if (res == RESULT_ALREADY_DESTROYED) {
		return(res);
	}

	if (res != RESULT_NONE && (damage > 0 || res == RESULT_DESTROYED) && source != NULL) {
		int const uid = Fetch_ID();
		if (RoadTraffic::Is_Managed_Ambient_Unit(uid)) {
			SimCrowd::On_Civilian_Attacked(Get_Coord(), source, res == RESULT_DESTROYED);
		} else if (RoadTraffic::Is_Managed_Unit(uid) && source->House != NULL
			&& source->House->Class != NULL && !source->House->Class->IsMultiplayPassive) {
			RoadTraffic::Report_Incident(SimCrowdMath::INC_INJURY, Get_Coord(), static_cast<int>(source->House->HeapID), source);
		}
	}
	if (res != RESULT_NONE && (damage > 0 || res == RESULT_DESTROYED) && Class->IsTrain) {
		RailTraffic::On_Train_Damaged(Fetch_ID(), damage);
	}

	if (res == RESULT_DESTROYED) {
		if (Class->WildTraits.Behavior != WildRules::BEHAVIOR_NONE) {
			Wildlife::On_Killed(*this);
		}
		if (Class->DeathFrames > 0) {
			if (DeathCounter == -1) {
				DeathCounter = 0;
			}
			Strength = 1;
			IsActive = true;
		} else {
			Death_Announcement(source);
			if (warhead == Rule->FirestormWarhead) {
				int count = 7 + abs(Scen->RandomNumber % 3);
				while (count > 0 && Rule->DefaultFirestormExplosionSystem != NULL) {
					ParticleSystemClass * partsys = new ParticleSystemClass(Rule->DefaultFirestormExplosionSystem, Center_Coord(), NULL, this);
					partsys->Sparks_To_Use_Random_Direction();
					count--;
				} ;
			} else if (HeightAGL <= 10 && IsToExplode && (Map[Get_Coord()].Land_Type() == LAND_WATER || (!IsOnBridge && BadlandsFlood::Is_Closed(PositionCell)))) {
				static VocType const splash_vocs[3] = { VOC_SSPLASH1, VOC_SSPLASH2, VOC_SSPLASH3 };
				unsigned const sidx = (static_cast<unsigned>(Frame) * 19u + static_cast<unsigned>(ID) * 13u + static_cast<unsigned>(PositionCoord.X) + static_cast<unsigned>(PositionCoord.Y)) % 3u;
				Sound_Effect(splash_vocs[sidx], PositionCoord);
				if (Rule->Wake != NULL) {
					new AnimClass(Rule->Wake, PositionCoord);
				}
				if (Rule->SplashList.Count() > 0 && Rule->SplashList.Pick(Rule->SplashList.Count() - 1) != NULL) {
					new AnimClass(Rule->SplashList.Pick(Rule->SplashList.Count() - 1), PositionCoord + Coord(0, 0, 5));
				}
			} else {
				Explode();
			}

			if (Class->IsTrain) {
				if (IsFollowing) {
					for (int i = 0; i < Units.Count(); i++) {
						if (Units[i]->FollowingMe == this) {
							Units[i]->FollowingMe = NULL;
						}
					}
					IsFollowing = false;
				}
				UnitClass * tmp = FollowingMe;
				FollowingMe = NULL;

				for (int step = 0; tmp != NULL && step < Units.Count(); step++) {
					UnitClass * next_car = (tmp->FollowingMe == tmp) ? NULL : tmp->FollowingMe;
					if (tmp->NavCom != NULL) {
						tmp->Locomotion->Stop_Moving();
						if (RuleGate::Train_Cars_Follow_Route()) {
							tmp->Assign_Destination(NULL);
						}
					}
					if (RuleGate::Train_Cars_Follow_Route()) {
						tmp->IsFollowing = false;
						tmp->FollowingMe = NULL;
					} else if (tmp == tmp->FollowingMe) {
						tmp->FollowingMe = NULL;
						break;
					}
					tmp = next_car;
				}
			}

			CollapseFX::Unit_Removed(*this, warhead, source);
			Mark(MARK_UP);
			Stop_Driver();
			if (Locomotion != NULL) {
				Locomotion->Mark_All_Occupation_Bits(MARK_UP);
			}

			// A passenger who can fire from inside may be the one whose shot this is, so his memory stays to the end of the frame.
			bool const armed = Class->IsOpenTopped
				&& (PrimaryWeapon != NULL || SecondaryWeapon != NULL || Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon != NULL);
			while (Cargo.Is_Something_Attached()) {
				FootClass * object = Cargo.Detach_Object();

				if (object == NULL) break;		// How can this happen?

				ScenarioInit++;
				object->IsOnBridge = IsOnBridge;

				/*
				**	Only infantry can run from a destroyed vehicle. Even then, it is not a sure
				**	thing.
				*/
				bool escaped;
				if (Class->IsVehicleTransport) {

					// A transport that carries vehicles lets any passenger out. One that already
					// escaped is driving off the cell, and that does not stop the next. They come
					// out on the ground the transport stood on, facing its way.
					Coord coord = PositionCoord;
					if (!IsOnBridge) {
						coord.Z = Get_Cell_Ptr()->Center_Coord().Z;
					}

					MoveType const move = (!forced && !IsToExplode) ? object->Can_Enter_Cell(&Map[Get_Coord()]) : MOVE_NO;
					escaped = (move == MOVE_OK || move == MOVE_MOVING_BLOCK) && object->Unlimbo(coord, PrimaryFacing.Current().As_Dir256());
				} else {
					escaped = object->Is_Infantry() && !forced && !IsToExplode && object->Can_Enter_Cell(&Map[Get_Coord()]) == MOVE_OK && object->Unlimbo(PositionCoord, DIR_N);
				}

				if (escaped) {
					object->Scatter(COORD_NONE, true);
					if (Class->IsVehicleTransport) {

						// The mark of a delivery's passenger is otherwise only taken off by unloading,
						// and an object carrying it counts as disabled.
						object->IsInTransport = false;

						// A computer's passenger is not left standing where it got out.
						if (!House->Is_Human_Player()) {
							if (Team != NULL) {
								Team->Add(object);
							} else {
								object->Assign_Mission(MISSION_HUNT);
							}
						}
					}
					if (select) object->Select();
				} else {
					object->Record_The_Kill(source);
					if (armed) {
						object->Delete_Me();
					} else {
						delete object;
					}
				}

				ScenarioInit--;
			}

			/*
			**	Possibly have the crew member run away.
			*/
			bool make_crew = false;
			bool make_infiltrator = false;
			InfantryClass * i = NULL;

			if (EnteredByInfType == INFANTRY_NONE) {
				// A commandeered vehicle's only crew is the driver in its cargo hold, who has got out or died above.
				if (!no_crew && Class->IsCrew && Class->Max_Passengers() == 0 && CommandeeredFrom == HOUSE_NONE) {
					if (Rule->CrewEscape > Random_Double(0.0, 1.0)) {
						if (EnteredByInfType != INFANTRY_NONE) {
							make_infiltrator = true;
						} else {
							make_crew = true;
						}
					}
				}
			} else {
				make_infiltrator = true;
			}

			if (make_infiltrator) {
				i = new InfantryClass(InfantryTypes[EnteredByInfType], House);
				if (i != NULL) {
					i->IsOnBridge = IsOnBridge;
					if (i->Unlimbo(PositionCoord, DIR_N)) {
						i->Strength = Random_Pick(5, (int)i->Class->MaxStrength/2);
						i->Scatter(COORD_NONE, true);
						if (!House->Is_Human_Player()) {
							i->Assign_Mission(MISSION_HUNT);
						} else {
							i->Assign_Mission(MISSION_GUARD);
						}
						if (select) i->Select();
						if (Tag != NULL && Tag->Is_To_Inherit()) i->Attach_Tag(Tag);
					} else {
						delete i;
					}
				}
			}

			if (make_crew) {
				int const survivor_count = How_Many_Survivors();
				for (int c = 0; c < survivor_count; c++) {
					InfantryTypeClass const * crew = Crew_Type();
					if (crew != NULL) {
						InfantryClass * survivor = new InfantryClass(crew, House);
						if (survivor != NULL) {
							survivor->IsOnBridge = IsOnBridge;
							if (survivor->Unlimbo(PositionCoord, DIR_N)) {
								survivor->Strength = Random_Pick(5, (int)survivor->Class->MaxStrength/2);
								survivor->Scatter(COORD_NONE, true);
								if (!House->Is_Human_Player()) {
									survivor->Assign_Mission(MISSION_HUNT);
								} else {
									survivor->Assign_Mission(MISSION_GUARD);
								}
								if (select) survivor->Select();
								if (Tag != NULL && Tag->Is_To_Inherit()) survivor->Attach_Tag(Tag);
							} else {
								delete survivor;
							}
						}
					}
				}
			}

			/*
			**	If this is a truck, there is a possibility that a crate will drop out
			**	if the scenario so indicates and there is room.
			*/
			bool const is_managed_train = Class->IsTrain && RailTraffic::Is_Managed_Unit(Fetch_ID());
			if (Class->IsCarriesCrate && ((Scen->IsTruckCrate && !Class->IsTrain)
				|| (Class->IsTrain && (is_managed_train ? RailTraffic::Allow_Cargo_Crate(this) : Scen->IsTrainCargo)))) {
				Cell cell = Map.Nearby_Location(PositionCell, SPEED_TRACK, -1, MZONE_NORMAL, false, Point2D(1,1), true);
				if (cell != CELL_NONE && Rule->WoodCrateImg != NULL) {
					new OverlayClass(Rule->WoodCrateImg, cell);
					Map[cell].Register_For_Redraw();
					if (ScenarioInit == 0 && Frame > 0 && Cell_Has_Crate(cell)) {
						SpriteFx_Crate_Appear(cell);
						ShaderFX::Crate_Appear(Map[cell].Cell_Coord(), cell);
					}
				}
			}

			if (Class->IsTrain) {
				RailTraffic::On_Unit_Destroyed(this);
			}

			/*
			**	Finally, delete the vehicle.
			*/
			Delete_Me();
		}

	} else {

		if (UnitEngineer::Should_AI_Hunt_When_Damaged(House->Is_Human_Player(), Class->IsEngineer, Mission == MISSION_GUARD || Mission == MISSION_GUARD_AREA)) {
			Assign_Mission(MISSION_HUNT);
		}

		if (res != RESULT_NONE && source != NULL) {
			if (Class->IsToHarvest && House == PlayerPtr) {
				if (HarvesterWarning::Should_Alert(Frame, Rule->HarvesterUnderAttackThrottleTime)
					&& Submit_Radar_Event(RADAREVENT_HARVESTER_ATTACKED, Destination_Coord().As_Cell())) {
					Speak(VOX_HARVESTER_UNDER_ATTACK);
					HarvesterWarning::Record_Alert(Frame);
				}
			}
		}

		/*
		**	Try to crush anyone that fires on this unit if possible. The harvester
		**	typically is the only one that will qualify here.
		*/
		if (Team == NULL && source != NULL && !IsTethered && !House->Is_Ally(source) && !House->Is_Human_Player()) {

			/*
			**	Try to crush the attacker if it can be crushed by this unit and this unit is
			**	not equipped with a flame type weapon. If this unit has a weapon and the target
			**	is not very close, then fire on it instead. In easy mode, they never run over the
			**	player. In hard mode, they always do. In normal mode, they only overrun past
			**	mission #8.
			*/
			bool const crush = Should_Crush_It(source);
			if (crush) {
				Assign_Destination(source);
				Assign_Mission(MISSION_MOVE);
			}
			// A "new" computer's harvester flees home and draws an escort (aidefend.h).
			bool const answered = AIDefend::Harvester_Answers(this) && AIDefend::Harvester_Hit(this, source, !crush);
			if (!crush && !answered) {

				/*
				**	Try to return to base if possible.
				*/
				BuildingClass * building = NULL;
				if ((Class->IsToHarvest || Class->IsToVeinHarvest) && Pip_Count() > 0 && HealthRatio <= Rule->ConditionYellow) {

					/*
					**	Find nearby refinery and head to it?
					*/
					for (int i = 0; i < Class->Dock.Count(); i++) {
						building = Find_Docking_Bay(Class->Dock[i], false);
						if (building != NULL) {
							break;
						}
					}

					/*
					**	Since the refinery said it was ok to load, establish radio
					**	contact with the refinery and then await docking orders.
					*/
					if (building != NULL && Transmit_Message(RADIO_HELLO, building) == RADIO_ROGER) {
						Assign_Mission(MISSION_ENTER);
					}
				}
			}
		}
	}
	return(res);
}


/***********************************************************************************************
 * UnitClass::Active_Click_With -- Intercepts the active click to see if deployment is possible*
 *                                                                                             *
 *    This routine intercepts the active click operation. It check to see if this is a self    *
 *    deployment request (MCV's have this ability). If it is, then the object is initiated     *
 *    to self deploy. In the other cases, it passes the operation down to the lower            *
 *    classes for processing.                                                                  *
 *                                                                                             *
 * INPUT:   action   -- The action requested of the unit.                                      *
 *                                                                                             *
 *          object   -- The object that the mouse pointer is over.                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/10/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Active_Click_With(ActionType action, ObjectClass * object, bool is_waypoint)
{
	if (Class->IsEngineer) {
		action = What_Action(object, is_waypoint);
		if (UnitEngineer::Maps_Click_To_Capture(true, action == ACTION_GREPAIR, action == ACTION_DAMAGE, action == ACTION_CAPTURE)) {
			action = ACTION_CAPTURE;
		}
		if (object == this && action == ACTION_NOMOVE) {
			return(false);
		}
		return(BASECLASS::Active_Click_With(action, object, is_waypoint));
	}

	if (action != What_Action(object, is_waypoint)) {
		action = What_Action(object, is_waypoint);
		switch (action) {
			case ACTION_SABOTAGE:
			case ACTION_CAPTURE:
				action = ACTION_ATTACK;
				break;

			case ACTION_ENTER:
				if (object == NULL || object->RTTI != RTTI_BUILDING || !House->Is_Ally(object->Owner_HouseClass())) {
					action = ACTION_MOVE;
				} else {
					BuildingClass const * b = static_cast<BuildingClass const *>(object);
					if (!b->Class->IsCanUnitRepair && !(Class->IsAerialHarvester && b->Class->IsAerialRefinery && Class->Dock.Is_In_List(b->Class))) {
						action = ACTION_MOVE;
					}
				}
				break;

			default:
				break;
		}
	}

	if (action == ACTION_HEAL || action == ACTION_GREPAIR) {
		action = ACTION_ATTACK;
	}

	/*
	**	Short circuit out if trying to tell a unit to "nomove" to itself. This bypass of the
	**	normal active click with logic prevents any disturbance to the vehicle's state. Without
	**	this bypass, a unit on a repair bay would stop repairing because it would break radio
	**	contact.
	*/
	if (object == this && action == ACTION_NOMOVE) {
		return(false);
	}

	return(BASECLASS::Active_Click_With(action, object, is_waypoint));
}


/***********************************************************************************************
 * UnitClass::Active_Click_With -- Performs specified action on specified cell.                *
 *                                                                                             *
 *    This routine is called when the mouse has been clicked over a cell and this unit must    *
 *    now respond. Notice that this is merely a placeholder function that exists because there *
 *    is another function of the same name that needs to be overloaded. C++ has scoping        *
 *    restrictions when there are two identically named functions that are overridden in       *
 *    different classes -- it handles it badly, hence the existence of this routine.           *
 *                                                                                             *
 * INPUT:   action   -- The action to perform on the cell specified.                           *
 *                                                                                             *
 *          cell     -- The cell that the action is to be performed on.                        *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/21/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Active_Click_With(ActionType action, Cell const & cell, bool is_waypoint)
{
	if (Class->IsEngineer && action == ACTION_GREPAIR) {
		action = ACTION_CAPTURE;
	}
	return(BASECLASS::Active_Click_With(action, cell, is_waypoint));
}


/***********************************************************************************************
 * UnitClass::Enter_Idle_Mode -- Unit enters idle mode state.                                  *
 *                                                                                             *
 *    This routine is called when the unit completes one mission but does not have a clear     *
 *    follow up mission to perform. In such a case, the unit should enter a default idle       *
 *    state. This idle state varies depending on what the current internal computer            *
 *    settings of the unit is as well as what kind of unit it is.                              *
 *                                                                                             *
 * INPUT:   initial  -- Is this called when the unit just leaves a factory or is initially     *
 *                      or is initially placed on the map?                                     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *   06/03/1994 JLB : Fixed to handle non-combat vehicles.                                     *
 *   06/18/1995 JLB : Allows a harvester to stop harvesting.                                   *
 *=============================================================================================*/
static bool Harvester_Is_Dock_Type(UnitClass const * unit, BuildingTypeClass const * type);

bool UnitClass::Enter_Idle_Mode(bool initial, bool resume_waypoint)
{
	MissionType	order = MISSION_GUARD;

	bool res = BASECLASS::Enter_Idle_Mode(initial, resume_waypoint);

	/*
	**	A movement mission without a NavCom would be pointless to have a radio contact since
	**	no radio coordination occurs on a just a simple movement mission.
	*/
	if (Mission == MISSION_MOVE && NavCom == NULL && PositionCoord == PositionCell.As_Coord()) {
		Transmit_Message(RADIO_OVER_OUT);
	}

	/*
	**	A harvester whose attempt to dock at a refinery failed (the refinery lost power, was
	**	sold or destroyed, or would not take it) goes back to the harvest mission, which picks
	**	a dock again and queues for it, instead of driving on to its last waypoint (the dock
	**	pad or its waiting spot) and then standing guard there. Only an enter mission aimed
	**	at a refinery counts, so moves ordered by the player are unaffected.
	*/
	if ((Class->IsToHarvest || Class->IsToVeinHarvest) && Mission == MISSION_ENTER && MissionQueue == MISSION_NONE &&
		!In_Radio_Contact() && (Rule->IsHarvesterAutoSeek || Rule->HarvesterQueuePenalty > 0)) {
		/*
		**	The building being entered is the one the harvester is heading for (or onto), or
		**	the one it was told to wait for. Without either, the refinery it chose to dock at
		**	(HarvesterDockID) says this was a refinery approach. Any other building (a repair
		**	depot, say) keeps the normal idle handling.
		*/
		BuildingClass * target = NULL;
		if (NavCom != NULL) {
			target = dynamic_cast<BuildingClass *>(NavCom);
			if (target == NULL && Is_Target_Cell(NavCom) && NavCom != &BlubCell) {
				target = static_cast<CellClass *>(NavCom)->Cell_Building();
			}
		}
		if (target == NULL && ArchiveTarget != NULL) {
			target = dynamic_cast<BuildingClass *>(ArchiveTarget);
		}
		bool dock_target;
		if (target != NULL) {
			dock_target = (target->Class != NULL && Harvester_Is_Dock_Type(this, target->Class));
		} else {
			dock_target = (HarvesterDockID != 0);
		}
		if (dock_target) {
			if (dynamic_cast<BuildingClass *>(ArchiveTarget) != NULL) {
				ArchiveTarget = NULL;
			}
			Assign_Target(NULL);
			Assign_Destination(NULL);
			Assign_Mission(MISSION_HARVEST);
			return(res);
		}
	}

	Handle_Navigation_List();
	if (NavCom != NULL) {
		order = (Class->IsEngineer && Mission == MISSION_CAPTURE) ? MISSION_CAPTURE : MISSION_MOVE;
	} else {
		if (Class->IsEngineer && TarCom != NULL && Mission == MISSION_CAPTURE) {
			order = MISSION_CAPTURE;
		} else if (!Class->IsMobileEMP || Mission != MISSION_UNLOAD) {
			if (!Is_Weapon_Equipped()) {
				if (Class->IsToHarvest || Class->IsToVeinHarvest) {
					if (!In_Radio_Contact() && Mission != MISSION_HARVEST && MissionQueue != MISSION_HARVEST) {
						/*
						**	A harvester that lost its refinery while docking or unloading goes
						**	back to work by itself (Red Alert 2 style) instead of standing guard.
						*/
						bool lost_dock = Rule->IsHarvesterAutoSeek && (Mission == MISSION_ENTER || Mission == MISSION_UNLOAD);
						if (initial || lost_dock || !House->Is_Human_Player() || Map[Get_Coord()].Land_Type() == (Class->IsToHarvest ? LAND_TIBERIUM : LAND_WEEDS)) {
							order = MISSION_HARVEST;
						} else {
							order = MISSION_GUARD;
						}
						Assign_Target(NULL);
						Assign_Destination(NULL);
					} else {
						return(res);
					}
				} else {
					if (IsALoaner && Class->Max_Passengers() > 0 && Cargo.Is_Something_Attached() && Team == NULL) {
						order = MISSION_UNLOAD;
					} else if (IsALoaner && Team == NULL && (SuperWeaponTypeClass::Is_Support_Aircraft(Class) || SuperClass::Is_Support_Loaner(this))) {
						order = MISSION_RETREAT;
					} else {
						if (!IsDeploying && (CurrentMission != MISSION_UNLOAD || (Class->DeploysInto == NULL && Class->TransformsInto == NULL)) && CurrentMission != MISSION_GUARD_AREA) {
							order = MISSION_GUARD;
							Assign_Target(NULL);
							Assign_Destination(NULL);
						} else {
							return(res);
						}
					}
				}
			} else {

				if (Mission == MISSION_GUARD || Mission == MISSION_GUARD_AREA || (Mission != MISSION_NONE && (Current_Mission_Control().IsParalyzed || Current_Mission_Control().IsZombie))) {
					return(res);
				}

				// The end of a track calls for idle (FootClass::Is_Docked_For_Repair) just as a player's deploy order given on the move starts, and the guard order below would replace it; a deploy that was tried and refused still ends in guard.
				if (RuleGate::Deploy_Survives_Halt() && House->Is_Human_Player() && (Class->DeploysInto != NULL || Class->TransformsInto != NULL)
					&& (MissionQueue == MISSION_UNLOAD || (CurrentMission == MISSION_UNLOAD && (Status < 2 || IsDeploying)))) {
					return(res);
				}

				if (House->IQ < Rule->IQGuardArea && !Has_Ability(ABILITY_GUARD_AREA) || Team != NULL || IsHoldingHill) {
					order = MISSION_GUARD;
				} else {
					order = MISSION_GUARD_AREA;
				}
			}
		} else {
			return(res);
		}
	}
	if (CurrentMission != MISSION_PATROL && CurrentMission != MISSION_GUARD_AREA) {
		Assign_Mission(order);
	}
	return(res);
}


/***********************************************************************************************
 * UnitClass::Goto_Clear_Spot -- Finds a clear spot to deploy.                                 *
 *                                                                                             *
 *    This routine is used by the MCV to find a clear spot to deploy. If a clear spot          *
 *    is found, then the MCV will assign that location to its navigation computer. This only   *
 *    occurs if the MCV isn't already heading toward a spot.                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool;  Is the located at a spot where it can deploy?                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Goto_Clear_Spot(void)
{
	if (!Class->DeploysInto) {
		return(true);
	}

	Mark(MARK_UP);
	if (NavCom == NULL && Class->DeploysInto->Legal_Placement(Adjacent_Cell(Center_Coord().As_Cell(), FACING_NW), NULL)) {
		Mark(MARK_DOWN);
		return(true);
	}

	if (NavCom == NULL) {
		/*
		**	This scan table is skewed to north scanning only. This should
		**	probably be converted to a more flexible method.
		*/
		static Cell _offsets[] = {
			Cell(+0, -1),
			Cell(+0, -2),
			Cell(+1, -2),
			Cell(-1, -2),
			Cell(+0, -3),
			Cell(+1, -3),
			Cell(-1, -3),
			Cell(+2, -3),
			Cell(-2, -3),
			Cell(+0, -4),
			Cell(+1, -4),
			Cell(-1, -4),
			Cell(+2, -4),
			Cell(-2, -4),
//BG: Added south scanning
			Cell(+0, +1),
			Cell(+0, +2),
			Cell(+1, +2),
			Cell(-1, +2),
			Cell(+0, +3),
			Cell(+1, +3),
			Cell(-1, +3),
			Cell(+2, +3),
			Cell(-2, +3),
			Cell(+0, +4),
			Cell(+1, +4),
			Cell(-1, +4),
			Cell(+2, +4),
			Cell(-2, +4),

//BG: Added some token east/west scanning
			Cell(-1, +0),Cell(-2, +0),Cell(-3, +0),Cell(-4, +0),

			Cell(+1, +0),Cell(+2, +0),Cell(+3, +0),Cell(+4, +0)
		};

		for (int i = 0; i < ARRAY_SIZE(_offsets); i++) {
			Cell	cell(Get_Cell()+_offsets[i]);
			Cell	check_cell = Adjacent_Cell(cell, FACING_NW);
			if (Class->DeploysInto->Legal_Placement(check_cell, NULL)) {
				Assign_Destination(&Map[cell]);
				break;
			}
		}
	}
	Mark(MARK_DOWN);

	/*
	**	If we couldn't find a destination to go to, let's try random movement
	**	to see if that brings us to a better spot.
	*/
	if (NavCom == NULL && !House->Is_Human_Player()) {
		Scatter(COORD_NONE);
	}

	return(false);
}


/***********************************************************************************************
 * UnitClass::Try_To_Deploy -- The unit attempts to "deploy" at current location.              *
 *                                                                                             *
 *    Certain units have the ability to deploy into a building. When this routine is called    *
 *    for one of those units, it will attempt to deploy at its current location. If the unit   *
 *    is in motion to a destination or it isn't one of the special units that can deploy or    *
 *    it isn't allowed to deploy at this location for some reason it won't deploy. In all      *
 *    other cases, it will begin to deploy and once it begins only a player abort action will  *
 *    stop it.                                                                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was deployment begun?                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Try_To_Deploy(void)
{
	bool const flood_deploy_block = !IsOnBridge && (
		BadlandsFlood::Is_Closed(PositionCell)
		|| ((Class->DeploysInto != NULL || UnitTransform::Uses_Transform(Class->DeploysInto != NULL, Class->TransformsInto != NULL))
			&& BadlandsFlood::Is_Channel_Cell(PositionCell)));
	if (flood_deploy_block) {
		IsDeploying = false;
		return(false);
	}
	if (NavCom == NULL && !Locomotion->Is_Moving()) {
		if (Class->DeploysInto != NULL && Can_Deploy_Now()) {

			/*
			**	Determine if it is legal to deploy at this location. If not, tell the
			**	player.
			*/
			Mark(MARK_UP);
			Locomotion->Mark_All_Occupation_Bits(MARK_UP);
			Cell cell;
			Cell ncell = PositionCell;
			if (Class->DeploysInto->Is_Mobile_Deployer()) {
				cell = ncell;
			} else {
				cell = Adjacent_Cell(ncell, FACING_NW);
			}
			if (!Class->DeploysInto->Legal_Placement(cell, NULL)) {
				if (House->Is_Player_Control()) {
					Speak(VOX_DEPLOY);
				}
				if (!House->Is_Human_Player()) {
					Class->DeploysInto->Flush_For_Placement(cell, House);
				}
				Locomotion->Mark_All_Occupation_Bits(MARK_DOWN);
				Mark(MARK_DOWN);
				IsDeploying = false;
				return(false);
			}
			Locomotion->Mark_All_Occupation_Bits(MARK_DOWN);
			Mark(MARK_DOWN);

			/*
			**	If the unit is not facing the correct direction, then start it rotating
			**	toward the right facing, but still flag it as if it had deployed. This is
			**	because it will deploy as soon as it reaches the correct facing.
			*/
			Dir256 dfacing = Class->DeploysInto->Deploy_Facing();
			if (PrimaryFacing.Current().As_Dir256() != dfacing) {
				if (!Locomotion->Is_Moving_Now()) {
					Locomotion->Do_Turn(DirType(dfacing));
				}
				Transmit_Message(RADIO_OVER_OUT);
				IsDeploying = true;
				return(true);
			}

			bool selected = IsSelected;

			/*
			**	Since the unit is already facing the correct direction, actually do the
			**	deploy logic. If for some reason this cannot occur, then don't delete the
			**	unit, just mark it as not deploying.
			*/
			Mark(MARK_UP);
			Locomotion->Mark_All_Occupation_Bits(MARK_UP);
			BuildingClass * building = new BuildingClass(Class->DeploysInto, House);
			if (building != NULL) {
				building->Assign_Mission(MISSION_CONSTRUCTION);
				if (building->Unlimbo(cell)) {

					Transmit_Message(RADIO_OVER_OUT);

					for (int i = 0; i < Technos.Count(); i++) {
						TechnoClass * techno = Technos[i];
						if (techno->TarCom != NULL && techno->TarCom->RTTI == RTTI_UNIT && techno->TarCom == this) {
							if (techno->IsActive && techno != this && techno != building) {
								if ((building->Class->IsMobileWar || building->Class->IsConstructionYard) && techno->RTTI == RTTI_INFANTRY && ((InfantryTypeClass *)techno->TClass)->IsVehicleThief) {
									techno->Assign_Target(NULL);
								} else {
									techno->Assign_Target(building);
								}
							}
						}
					}

					building->ActLike = ActLike;
					building->Group = Group;
					building->Veterancy = Veterancy;
					building->LimpetType = LimpetType;
					building->LimpetSpeedFactor = LimpetSpeedFactor;
					building->VoiceSeed = DeployedVehicle::Carry_Voice_Seed(VoiceSeed, ID);

					/*
					**	Play the buildup sound for the player if this is the players
					**	MCV.
					*/
					if (building->House->Is_Player_Control()) {
						Sound_Effect(Rule->BuildingDrop, Center_Coord());
					} else {
						building->IsToRebuild = true;
						building->IsToRepair = true;
					}

					if (building->Class->IsArtillary || building->Class->IsTickTank) {
						building->BarrelPitch.Set(DIR_E);
					}

					building->Assign_Target(TarCom);
					// Deployed to carry out an attack order: the order goes with it.
					building->IsTargetOrdered = Session.Type != GAME_NORMAL && House->Is_Human_Player() && AttackOrderFrame >= 0 && building->TarCom != NULL;

					/*
					**	Always reveal the construction yard to the player that owned the
					**	mobile construction vehicle.
					*/
					building->Revealed(House);

					building->IsReadyToCommence = true;

					/*
					**	When the MCV deploys, always consider production to have started
					**	for the owning house. This ensures that in multiplay, computer
					**	opponents will begin construction as soon as they start their
					**	base.
					*/
					if (!House->Is_Human_Player() && building->Class->IsConstructionYard && Session.Type != GAME_NORMAL) {
						Cell center = building->PositionCoord.As_Cell();
						House->Center = center;
						House->Begin_Construction(center);
						House->IsStarted = true;
						House->IsAITriggersOn = true;
						House->IsBaseBuilding = true;
					}

					/*
					**	Force the newly placed construction yard to be in the same strength
					**	ratio as the MCV that deployed into it.
					*/
					building->Strength = HealthRatio * building->Class->MaxStrength;
					building->Strength = std::max(building->Strength, 1);

					if (selected) building->Select();

					/*
					**	Force the MCV to drop any flag it was carrying.  This will also set
					**	the owner house's flag home cell (since the house's FlagHome is
					**	presumably 0 at this point).
					*/
					if (DeployTag::Transfer_Before_Stun(Rule->IsPersistTagsOnAIDeploy || Session.Type == GAME_NORMAL) && Tag != NULL) {
						building->Attach_Tag(Tag);
						Tag->AttachCount--;
						Tag = NULL;
					}

					Stun();

					if (Tag != NULL) {
						building->Attach_Tag(Tag);
						Tag->AttachCount--;
						Tag = NULL;
					}

					Delete_Me();
					return(true);
				} else {

					/*
					**	Could not deploy the construction yard at this location! Just revert
					**	back to normal "just sitting there" mode and await further instructions.
					*/
					delete building;
				}
			}
			Locomotion->Mark_All_Occupation_Bits(MARK_DOWN);
			Mark(MARK_DOWN);
			IsDeploying = false;
		} else if (UnitTransform::Uses_Transform(Class->DeploysInto != NULL, Class->TransformsInto != NULL) && Can_Deploy_Now()) {
			bool const selected = IsSelected;
			AbstractClass * const prev_target = TarCom;
			Coord const pos = PositionCoord;
			Dir256 const dir = PrimaryFacing.Current().As_Dir256();

			Mark(MARK_UP);
			Locomotion->Mark_All_Occupation_Bits(MARK_UP);
			UnitClass * newunit = static_cast<UnitClass *>(Class->TransformsInto->Create_One_Of(House));
			if (newunit != NULL) {
				newunit->ActLike = ActLike;
				newunit->Group = Group;
				newunit->Veterancy = Veterancy;
				newunit->LimpetType = LimpetType;
				newunit->LimpetSpeedFactor = LimpetSpeedFactor;
				newunit->ArmorBias = ArmorBias;
				newunit->FirepowerBias = FirepowerBias;
				newunit->SpeedBias = SpeedBias;
				newunit->StunDuration = StunDuration;
				newunit->VoiceSeed = DeployedVehicle::Carry_Voice_Seed(VoiceSeed, ID);
				newunit->EnteredByInfType = EnteredByInfType;
				newunit->IsOnBridge = IsOnBridge;
				newunit->Ammo = UnitTransform::Transferred_Ammo(Ammo, newunit->Class->MaxAmmo);
				newunit->Strength = UnitTransform::Transferred_Strength(HealthRatio, newunit->Class->MaxStrength);
				newunit->PositionCoord = pos;
				newunit->PrimaryFacing.Set(PrimaryFacing.Current());
				newunit->PrimaryFacing.Set_Desired(PrimaryFacing.Desired());
				newunit->SecondaryFacing.Set(SecondaryFacing.Current());
				newunit->SecondaryFacing.Set_Desired(SecondaryFacing.Desired());
				newunit->BarrelPitch.Set(BarrelPitch.Current());
				newunit->BarrelPitch.Set_Desired(BarrelPitch.Desired());

				if (newunit->Unlimbo(pos, dir)) {
					Transmit_Message(RADIO_OVER_OUT);
					newunit->PrimaryFacing.Set(PrimaryFacing.Current());
					newunit->PrimaryFacing.Set_Desired(PrimaryFacing.Desired());
					newunit->SecondaryFacing.Set(SecondaryFacing.Current());
					newunit->SecondaryFacing.Set_Desired(SecondaryFacing.Desired());
					newunit->BarrelPitch.Set(BarrelPitch.Current());
					newunit->BarrelPitch.Set_Desired(BarrelPitch.Desired());

					for (int i = 0; i < Technos.Count(); i++) {
						TechnoClass * techno = Technos[i];
						if (techno->TarCom == this && techno->IsActive && techno != this && techno != newunit) {
							techno->Assign_Target(newunit);
						}
					}

					if (selected && newunit->House->Is_Player_Control()) {
						newunit->Select();
					}

					if (prev_target != NULL && newunit->Is_Weapon_Equipped()) {
						ObjectClass const * const tobj = prev_target->As_ObjectClass();
						bool const target_active = (tobj != NULL) ? tobj->IsActive : (prev_target->RTTI == RTTI_CELL);
						bool const target_limbo = (tobj != NULL) ? tobj->IsInLimbo : false;
						int const w = newunit->What_Weapon_Should_I_Use(prev_target);
						bool const legal = target_active && !target_limbo
							&& newunit->Get_Class_Weapon_Data(w)->Weapon != NULL
							&& newunit->Can_Fire(prev_target, w) != FIRE_ILLEGAL;
						if (UnitTransform::Should_Carry_Target(true, target_active, target_limbo, true, legal)) {
							newunit->Assign_Target(prev_target);
							newunit->Assign_Mission(MISSION_ATTACK);
							newunit->Commence();
						}
					}

					if (Tag != NULL) {
						newunit->Attach_Tag(Tag);
						Tag->AttachCount--;
						Tag = NULL;
					}

					Stun();
					Delete_Me();
					return(true);
				} else {
					delete newunit;
				}
			}
			Locomotion->Mark_All_Occupation_Bits(MARK_DOWN);
			Mark(MARK_DOWN);
			IsDeploying = false;
		}
	}
	return(false);
}


// Under the Definitive rules whoever was attacking an absorbed small visceroid turns on the merged adult.
static inline bool Merged_Visceroid_Keeps_Attackers(void) { return(Rulesets::Is_Definitive()); }


/***********************************************************************************************
 * UnitClass::Per_Cell_Process -- Performs operations necessary on a per cell basis.           *
 *                                                                                             *
 *    This routine will perform the operations necessary that occur when a unit is at the      *
 *    center of a cell. These operations could entail deploying into a construction yard,      *
 *    radioing a transport unit, and looking around for the enemy.                             *
 *                                                                                             *
 * INPUT:   why   -- Specifies the circumstances under which this routine was called.          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/18/1994 JLB : Created.                                                                 *
 *   06/17/1995 JLB : Handles case when building says "NO!"                                    *
 *   06/30/1995 JLB : Gunboats head back and forth now.                                        *
 *=============================================================================================*/
void UnitClass::Per_Cell_Process(PCPType why)
{
	Cell	cell = PositionCell;

	if (why == PCP_END || why == PCP_ROTATION) {
		/*
		**	Check to see if this is merely the end of a rotation for the MCV as it is
		**	preparing to deploy. In this case, it should begin its deploy process.
		*/
		if (IsDeploying) {
			Try_To_Deploy();
			if (!IsActive) return;			// Unit no longer exists -- bail.
		}
	}

	BStart(BENCH_PCP);
	if (why == PCP_END) {

		if (Class->IsSmallVisceroid && Rule->LargeVisceroid != NULL) {
			if (NavCom != NULL && NavCom->RTTI == RTTI_UNIT) {
				UnitClass * unit = static_cast<UnitClass*>(NavCom);
				if (unit->Class->IsSmallVisceroid) {
					if (Center_Coord().As_Cell() == NavCom->Center_Coord().As_Cell()) {
						unit->Class = const_cast<UnitTypeClass *>(Rule->LargeVisceroid);
						SimCache::On_Unit_Class_Changed();
						unit->Strength = unit->Class->MaxStrength;
						Achievements_Note_Visceroid(unit->Center_Coord());
						Map[unit->LastAdjacencyCell].Adjust_Threat(unit->Owner(), unit->Risk());
						// Attackers of the absorbed visceroid carry on against the merged adult.
						for (int i = 0; Merged_Visceroid_Keeps_Attackers() && i < Technos.Count(); i++) {
							if (Technos[i]->TarCom == this && Technos[i] != unit) {
								Technos[i]->Assign_Target(unit);
							}
						}
						Delete_Me();
						BEnd(BENCH_PCP);
						return;
					}
				}
			}
		}

		if (Class->IsEngineer) {
			BuildingClass * tech = Map[cell].Cell_Building();
			if (tech != NULL && (tech == NavCom || tech == TarCom)) {
				if (tech->Tag) {
					tech->Tag->Spring(TEVENT_PLAYER_ENTERED, this);
				}

				bool const capture_ally = tech->Is_Engineer_Capturable_Ally(House);
				bool const is_capturable = tech->Class->Is_Captureable_Here();
				bool const multi_damage = EngineerMulti::Should_Damage(
					Session.Type != GAME_NORMAL && Session.Options.CrapEngineers,
					tech->Class->IsIndestructible,
					tech->HealthRatio,
					Rule->EngineerCaptureLevel);
				UnitEngineer::EntryPlan const plan = UnitEngineer::Resolve_Entry(
					tech->Class->IsBridgeRepairHut,
					House->Is_Ally(tech),
					capture_ally,
					Cheats::Spares(tech),
					multi_damage,
					is_capturable);

				if (plan.RepairBridge) {
					if (House->Is_Player_Control()) {
						Speak(VOX_BRIDGE_REPAIRED);
					}
					bool train = false;
					for (int y = -2; y < 3; y++) {
						for (int x = -2; x < 3; x++) {
							Cell check_cell = (Cell)Cell(PositionCell + Cell(x, y));
							IsometricTileType ittype = Map[check_cell].ITType;
							if (ittype >= IsometricTileTypeClass::TrainBridgeSet && ittype < IsometricTileTypeClass::TrainBridgeSet + TRAIN_BRIDGE_COUNT) {
								train = true;
							}
						}
					}
					if (train) {
						Map.Repair_Train_Bridge(PositionCell);
					} else {
						Map.Repair_Bridge(PositionCell);
					}
					for (int i = Infantry.Count() - 1; i >= 0; i--) {
						Infantry[i]->Detach(tech, false);
					}
					for (int i = Units.Count() - 1; i >= 0; i--) {
						if (Units[i] != NULL && Units[i]->Class->IsEngineer) {
							Units[i]->Detach(tech, false);
						}
					}
					tech->Scatter_Incoming_Infantry();
				}

				switch (plan.BuildingAction) {
					case UnitEngineer::EntryOutcome::Renovate:
						tech->Renovate();
						break;

					case UnitEngineer::EntryOutcome::SparedAbort:
						Assign_Target(NULL);
						Assign_Destination(NULL);
						Enter_Idle_Mode();
						tech->Scatter_Incoming_Infantry();
						BEnd(BENCH_PCP);
						return;

					case UnitEngineer::EntryOutcome::MultiEngineerDamage: {
						int damage = EngineerMulti::Damage_Amount(tech->Strength, tech->TClass->MaxStrength, Rule->EngineerCaptureLevel, Rule->EngineerDamage);
						tech->Take_Damage(damage, 0, Rule->C4Warhead, this, true);
						break;
					}

					case UnitEngineer::EntryOutcome::Capture:
						tech->House->IsThieved = true;
						if (Tag && Tag->Is_To_Inherit()) {
							tech->Attach_Tag(Tag);
						}
						tech->Detach_All(false);
						tech->Captured(House);
						tech->Scatter_Incoming_Infantry();
						break;

					default:
						break;
				}

				if (plan.ConsumeUnit) {
					if (Tag) {
						Tag->Spring(TEVENT_DESTROYED_ANY, this);
					}
					Delete_Me();
					BEnd(BENCH_PCP);
					return;
				}
			}
		}

		TechnoClass	* whom = Contact_With_Whom();
		if ((Mission == MISSION_ENTER || Mission == MISSION_PATROL) && whom != NULL) {
			Cell center = Center_Coord();
			Cell whom_center = whom->Center_Coord();
			if (Center_Coord().As_Cell() == whom->Center_Coord().As_Cell() && whom->RTTI == RTTI_BUILDING) {
				IPersistPtr persist(Locomotion);
				CLSID clsid;
				persist->GetClassID(&clsid);
				if (clsid == CLSID_HoverLocomotion && static_cast<BuildingClass *>(whom)->Class->IsCanUnitRepair && NavCom == NULL) {
					NavCom = whom;
				}
				if (whom == NavCom) {
					BASECLASS::Per_Cell_Process(PCP_END);
					Transmit_Message(RADIO_IM_IN);
					Locomotion->Power_Off();
					BEnd(BENCH_PCP);
					return;
				}
			}
		}

		/*
		**	If this is a unit that is driving onto a building then the unit must enter
		**	the building as the final step.
		*/
		if (IsTethered && whom != NULL) {
			if (whom->RTTI == RTTI_BUILDING && Mission == MISSION_ENTER) {
				if (whom == Map[cell - Cell(0, 1)].Cell_Building()) {
					switch (Transmit_Message(RADIO_IM_IN, whom)) {
						case RADIO_ROGER:
							break;

						case RADIO_ATTACH:
							break;

						default:
							Scatter(COORD_NONE, true);
							break;
					}
				}
			}
		}

		TechnoClass * techno = Contact_With_Whom();

		/*
		**	Unit entering a transport vehicle will break radio contact
		**	and attach itself to the transporter.
		*/
		// A transport that carries vehicles is known by the radio contact alone, since this
		// vehicle's NavCom can be gone by the time it arrives. It must be on the map and on
		// this level of the cell; the ground under the deck it stands on is not an arrival.
		// Any other transport keeps the NavCom test it always had.
		bool const vehicle_hold = techno != NULL && techno->Carries_Vehicles() && techno->TClass->Max_Passengers() > 0 &&
			!techno->IsInLimbo && IsOnBridge == techno->IsOnBridge;

		if (Mission == MISSION_ENTER && techno && PositionCell == techno->PositionCell &&
			(vehicle_hold || (techno == NavCom && !techno->Carries_Vehicles()))) {
			BASECLASS::Per_Cell_Process(PCP_END);

			// RADIO_IM_IN is answered with RADIO_ATTACH even by a full transport, so the room
			// in a hold that carries vehicles is checked here as well.
			if ((!vehicle_hold || techno->Can_Fit_Passenger(this)) && Transmit_Message(RADIO_IM_IN) == RADIO_ATTACH) {
				Limbo();

				// Unloading never places a passenger on a bridge, and one still flagged as on a
				// bridge is destroyed when it walks or drives into its next cell. Cleared once it is
				// off the map, which takes it off the deck by this flag.
				IsOnBridge = false;
				techno->Cargo.Attach(this);
				TechnoClass::Play_Transport_Sound(techno, true);
				Hidden();
			} else if (vehicle_hold) {

				// The hold filled up on the way here, so drive off the transport's cell.
				Transmit_Message(RADIO_OVER_OUT, techno);
				Assign_Destination(NULL);
				Assign_Mission(MISSION_GUARD);
				Scatter(COORD_NONE, true, true);
			}
			BEnd(BENCH_PCP);
			return;
		}

		/*
		**	When breaking away from a transport object or building, possibly
		**	scatter or otherwise begin normal unit operations.
		*/
		if (IsTethered && (Mission != MISSION_ENTER ||
				(Dynamic_Cast<TechnoClass *>(NavCom) != NULL && Contact_With_Whom() != NavCom)
				) &&
				Mission != MISSION_UNLOAD) {

			bool arrived = NavCom == NULL || (!Locomotion->Is_Moving() && Map[(Coord const &)PositionCoord].Cell_Building() != Contact_With_Whom());
			if (Is_Target_Cell(NavCom)) {
				CellClass *cptr = static_cast<CellClass *>(NavCom);
				if (cptr->CellID == PositionCoord.As_Cell()) {
					arrived = true;
				}
			}

			/*
			**	Special hack check to make sure that even though it has moved one
			**	cell, if it is still on the building (e.g., service depot), have
			**	it scatter again.
			*/
			if (Map[(Coord const &)PositionCoord].Cell_Building() == NULL || arrived) {
				TechnoClass * contact = Contact_With_Whom();
				if (arrived || contact == NULL || contact->RTTI != RTTI_BUILDING || !static_cast<BuildingClass *>(contact)->Class->IsWeaponsFactory || Map[(Coord const &)PositionCoord].Cell_Building() != contact) {
					RadioMessageType response = Transmit_Message(RADIO_UNLOADED);
					BuildingClass * exitfactory = dynamic_cast<BuildingClass *>(contact);
					if (HarvesterExit::Should_Auto_Harvest_On_Factory_Exit(
							response != RADIO_NEGATIVE,
							Rule->IsHarvesterAutoSeek,
							Class->IsToHarvest,
							Class->IsToVeinHarvest,
							House->Is_Human_Player(),
							exitfactory != NULL && exitfactory->Class->IsWeaponsFactory)) {

						/*
						**	Red Alert 2 style: a freshly built harvester goes straight to work for
						**	the player too. A rally point on matching resource becomes its target;
						**	any other rally point is ignored.
						*/
						AbstractClass * rally = ArchiveTarget;
						ArchiveTarget = NULL;
						NavQueue.Clear();
						AbstractClass * harvest_dest = NULL;
						if (rally != NULL && Is_Target_Cell(rally) && rally != &BlubCell) {
							CellClass * rally_cell = static_cast<CellClass *>(rally);
							if (HarvesterExit::Matches_Resource_Rally(
									Class->IsToHarvest,
									Class->IsToVeinHarvest,
									rally_cell->Land_Type() == LAND_TIBERIUM,
									rally_cell->Land_Type() == LAND_WEEDS)) {
								if (Class->IsToHarvest) {
									Set_Harvest_Field(rally_cell->CellID);
								} else {
									harvest_dest = rally;
								}
							}
						}
						Assign_Destination(harvest_dest);
						Assign_Mission(MISSION_HARVEST);
						Commence();
					} else if (response == RADIO_RUN_AWAY) {
						if (NavCom != NULL && NavCom != Get_Cell_Ptr()) {

							/*
							**	Special case hack to allow automatic transition to loading
							**	onto a transport (or other situation) if the destination
							**	so indicates.
							*/
							TechnoClass * techno = Dynamic_Cast<TechnoClass *>(NavCom);
							if (techno != NULL) {
								Transmit_Message(RADIO_DOCKING, techno);
							}
						} else {
							BuildingClass * building = dynamic_cast<BuildingClass *>(contact);
							if (AIOpportunity::On_Vein_Errand(this)) {
								// Sent at a veinhole while it was coming out: it takes up the attack instead of a post.
								Assign_Mission(MISSION_ATTACK);
							} else if (!House->Is_Human_Player() && building != NULL && building->Class->IsWeaponsFactory) {
								Cell where = House->Where_To_Go(this);
								if (where != CELL_NONE) {
									Assign_Mission(MISSION_MOVE);
									Assign_Destination(&Map[where]);
									Commence();
									ArchiveTarget = &Map[where];
									Assign_Mission(MISSION_GUARD_AREA);
								} else {
									ArchiveTarget = NULL;
								}
							} else {
								AbstractClass * target = ArchiveTarget;
								if (target != NULL && target != NavCom) {
									Assign_Destination(target);
								} else {
									NavCom = NULL;
									Scatter(COORD_NONE, true);
								}
							}
						}

					} else {
						if (response != RADIO_NEGATIVE && (Class->IsToHarvest || Class->IsToVeinHarvest)) {
							if (ArchiveTarget != NULL) {
								Assign_Mission(MISSION_HARVEST);
								Assign_Destination(ArchiveTarget);
								ArchiveTarget = NULL;
							} else {

								/*
								**	Since there is no place to go, move away to clear
								**	the pad for another harvester.
								*/
								if (NavCom == NULL) {
									Scatter(COORD_NONE, true);
								}
							}
						}
					}
				}
			}

			if (Map[(Coord const &)PositionCoord].Cell_Building() && NavCom == NULL && NavQueue.Count() == 0 && RouteQueue.Count() == 0) {
				Scatter(COORD_NONE, true, true);
			}
		}

		/*
		**	If this is a loaner unit and is is off the edge of the
		**	map, then it gets eliminated. That is, unless it is carrying cargo. This means that
		**	it is probably carrying an incoming reinforcement and it should not be eliminated.
		*/
		if (Edge_Of_World_AI()) {
			BEnd(BENCH_PCP);
			return;
		}

		/*
		**	The unit performs looking around at this time. If the
		**	unit moved further than one square during the last track
		**	move, don't do an incremental look. Do a full look around
		**	instead.
		*/
		if (IsPlanningToLook) {
			IsPlanningToLook = false;
			Look(false);
		} else {
			Look(true);
		}

		bool const was_sinking = IsSinking;
		bool broke_ice = false;
		if (Scen->Theater == THEATER_SNOW) {
			Map.DirtyIceCells.Clear();
			float eff_weight = Class->Weight;
			if (Rule != NULL && Rule->IsVehicleDynamics) {
				int const base_w_q8 = static_cast<int>(std::lround(static_cast<double>(Class->Weight) * VehicleDynamics::Q8));
				int cargo_fill_q8 = 0;
				if (Class->IsToHarvest && Class->Capacity > 0) {
					cargo_fill_q8 = std::clamp((Storage.Get_Total_Amount() * VehicleDynamics::Q8) / Class->Capacity, 0, VehicleDynamics::Q8);
				} else if (Class->Max_Passengers() > 0) {
					cargo_fill_q8 = std::clamp((Cargo.Total_Size() * VehicleDynamics::Q8) / Class->Max_Passengers(), 0, VehicleDynamics::Q8);
				}
				int const eff_w_q8 = VehicleDynamics::Effective_Weight_Q8(
					base_w_q8, cargo_fill_q8, Class->IsToHarvest, Class->Max_Passengers() > 0);
				eff_weight = static_cast<float>(eff_w_q8) / static_cast<float>(VehicleDynamics::Q8);
			}
			if (eff_weight >= Rule->IceBreakingWeight) {
				broke_ice = Map.Break_Ice(&Map[(Coord const &)PositionCoord], this);
			} else if (eff_weight >= Rule->IceCrackingWeight) {
				broke_ice = Map.Crack_Ice(&Map[(Coord const &)PositionCoord], this);
			}
			bool const sunk_in_break = !was_sinking && IsSinking;
			if (broke_ice) {
				if (!was_sinking && !sunk_in_break) {
					static VocType const splash_vocs[3] = { VOC_SSPLASH1, VOC_SSPLASH2, VOC_SSPLASH3 };
					unsigned const sidx = (static_cast<unsigned>(Frame) * 19u + static_cast<unsigned>(ID) * 13u + static_cast<unsigned>(PositionCoord.X) + static_cast<unsigned>(PositionCoord.Y)) % 3u;
					Sound_Effect(splash_vocs[sidx], PositionCoord);
					if (Rule->SplashList.Count() > 0) {
						new AnimClass(Rule->SplashList[0], PositionCoord + Coord(0, 0, 3));
					}
				}
				IsSinking = true;
				CollapseFX::Note_Live_Sinking(*this);
				Stun();
				Map.Recalc_Ice_Cells();
			}
		}

		/*
		**	Act on new orders if the unit is at a good position to do so.
		*/
		if (!IsDumping && Ready_To_Commence()) {
			Commence();
		}

		if (Class->IsToHarvest && Mission != MISSION_UNLOAD && CurrentMission != MISSION_ENTER && MissionQueue != MISSION_ENTER && !IsDumping) {
			RadioClass * radio = Contact_With_Whom();
			if (radio != NULL && radio->What_Am_I() == RTTI_BUILDING) {
				BuildingTypeClass const * btype = static_cast<BuildingClass *>(radio)->Class;
				if (btype->IsRefinery || btype->IsAerialRefinery) {
					Transmit_Message(RADIO_OVER_OUT);
				}
			}
		}

		if (Class->IsToVeinHarvest && Mission != MISSION_UNLOAD && CurrentMission != MISSION_ENTER && MissionQueue != MISSION_ENTER && !IsDumping) {
			RadioClass * radio = Contact_With_Whom();
			if (radio != NULL && radio->What_Am_I() == RTTI_BUILDING && static_cast<BuildingClass *>(radio)->Class->IsWeeder) {
				Transmit_Message(RADIO_OVER_OUT);
			}
		}

		/*
		**	Certain units require some setup time after they come to a halt.
		*/
		if (NavCom == NULL && Path[0] == FACING_NONE) {
			if (Class->IsNoFireWhileMoving) {
				Arm = Rearm_Delay(true)/4;
			}
		}

		/*
		**	If after all is said and done, the unit finishes its move on an impassable cell, then
		**	it must presume that it is in the case of a unit driving onto a bridge that blows up
		**	before the unit completes it's move. In such a case the unit should have been destroyed
		**	anyway, so blow it up now.
		*/
		CellClass * cellptr = &Map[(Coord const &)PositionCoord];
		LandType land = cellptr->Land_Type();
		if (!Locomotion->Is_Moving() && !Is_Aerial_Flight_Active() && !In_Air() && !BadlandsFlood::Is_Closed(cellptr->CellID)
			&& Can_Enter_Cell(cellptr) == MOVE_NO && (!IsOnBridge || !cellptr->IsUnderBridge) && !IsSinking) {

			// A vehicle blocked by a structure, such as a service depot it lost contact with, is sent off the cell instead.
			if (cellptr->Cell_Building() != NULL) {
				Scatter(COORD_NONE, true, true);
			} else {
				if (AnimTypeClass const * anim = Combat_Anim(Strength, Rule->C4Warhead, land, PositionCoord)) {
					new AnimClass(anim, PositionCoord, 0, 1, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ZGRAD), Get_Explosion_Z(PositionCoord));
				}
				int damage = Strength;
				Combat_Lighting(Center_Coord(), damage, Rule->C4Warhead, false);
				Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
				BEnd(BENCH_PCP);
				return;
			}
		}
	}

	/*
	**	Destroy any crushable wall that is driven over by a tracked vehicle.
	*/
	CellClass * cellptr = &Map[cell];
	if ((Class->IsCrusher || Has_Ability(ABILITY_CRUSHER)) && cellptr->Overlay != OVERLAY_NONE) {
		OverlayTypeClass const * optr = OverlayTypes[cellptr->Overlay];

		if (optr->IsCrushable) {
			Sound_Effect(optr->CrushSound, Center_Coord());
			cellptr->Reduce_Wall(-1);
			IsCrushing = false;
			RockingForwardsPerFrame += 0.02f;
		}
	}

	/*
	**	Check to see if crushing of any unfortunate infantry is warranted.
	*/
	Overrun_Square(PositionCell, false);

	if (!IsActive) {
		BEnd(BENCH_PCP);
		return;
	}
	BASECLASS::Per_Cell_Process(why);
	BEnd(BENCH_PCP);
}


/// <summary>
/// Determines if this unit should be rendered, and marks it for redraw if so.
/// A vehicle still being disgorged by a building is held back until the building's door
/// says it may be seen, so that it does not appear before it has been let out.
/// </summary>
/// <param name="rect">The rectangle to record the unit's dirty area within.</param>
/// <param name="forced">Is this redraw forced by outside circumstances?</param>
/// <returns>bool; Was the unit rendered?</returns>
bool UnitClass::Render(Rect & rect, bool forced, bool extras_only) const
{
	if (IsTethered) {
		TechnoClass * radio = Contact_With_Whom();
		if (radio->RTTI == RTTI_BUILDING) {
			if (radio->Mission == MISSION_UNLOAD || radio->MissionQueue == MISSION_UNLOAD) {
				if (!radio->Door.Is_Ready_To_Close()) {
					return(false);
				}
			}
		}
	}
	/*
	 * Units have no extras pass (only buildings do), so always render the body.
	 */
	return(BASECLASS::Render(rect, forced, false));
}


/// <summary>
/// Transfers the composed unit image to the destination surface.
/// This routine is the last step of drawing a turreted vehicle. The image built up on the
/// scratch surface is blitted out with whatever cloaking or translucency effect the unit's
/// visual character calls for. A vehicle too tall to fit under a bridge goes across in two
/// pieces, so that its upper half sorts above the bridge deck.
/// </summary>
/// <param name="surface">The surface to blit the composed unit onto.</param>
/// <param name="drawpoint">The pixel position to center the unit upon.</param>
/// <param name="cliprect">The clipping rectangle to draw within.</param>
/// <param name="brightness">The lighting level to blit the unit at.</param>
void UnitClass::Unit_Blit_Voxel(Surface & surface, Point2D drawpoint, Rect cliprect, int brightness) const
{
	bool fudge = false;
	Point2D pt;
	pt.Y = (2 * (80 - UnitCompositeDirtyRect.Y) - UnitCompositeDirtyRect.Height) / 2;
	pt.X = (2 * (80 - UnitCompositeDirtyRect.X) - UnitCompositeDirtyRect.Width) / 2;

	if (Class->IsTooBigToFitUnderBridge) {
		if (Is_Z_Fudge_Bridge() && Get_Z_Fudge_Column() == 0) {
			fudge = true;
		} else {
			RadioClass * radio = Contact_With_Whom();
			if (NavCom != NULL) {
				if (radio != NULL && radio->RTTI == RTTI_BUILDING && ((BuildingClass *)radio)->Class->IsWeaponsFactory) {
					fudge = true;
				}
			}
		}
	}

	if (Visual_Character() == VISUAL_HIDDEN) {
		return;
	}

	ConvertClass * converter = Object_Converter();
	if (converter == NULL) {
		return;
	}

	Blitter const * blitter = NULL;
	int predoffset = 0;

	switch (Visual_Character()) {

	case VISUAL_INDISTINCT:
		blitter = converter->Blitter_From_Flags(ShapeFlags_Type(SHAPE_ALPHA | SHAPE_TRANSLUCENT25 | SHAPE_ZGRAD));
		break;

	case VISUAL_DARKEN:
		blitter = converter->Blitter_From_Flags(ShapeFlags_Type(SHAPE_ALPHA | SHAPE_TRANSLUCENT50 | SHAPE_ZGRAD));
		break;

	case VISUAL_SHADOWY:
		blitter = converter->Blitter_From_Flags(ShapeFlags_Type(SHAPE_ALPHA | SHAPE_TRANSLUCENT50 | SHAPE_ZGRAD));
		break;

	case VISUAL_RIPPLE: {
		int stage = CloakingDevice.Fetch_Stage();
		if (stage == 0) {
			blitter = converter->Blitter_From_Flags(ShapeFlags_Type(SHAPE_ALPHA | SHAPE_TRANSLUCENT25 | SHAPE_PREDATOR | SHAPE_ZGRAD));
		} else if (stage == 1) {
			blitter = converter->Blitter_From_Flags(ShapeFlags_Type(SHAPE_ALPHA | SHAPE_TRANSLUCENT50 | SHAPE_PREDATOR | SHAPE_ZGRAD));
		} else {
			blitter = converter->Blitter_From_Flags(ShapeFlags_Type(SHAPE_ALPHA | SHAPE_TRANSLUCENT50 | SHAPE_PREDATOR | SHAPE_ZGRAD));
		}

		predoffset = Get_Predator_Offset();
		break;
	}

	case VISUAL_HIDDEN:
		break;

	default:
		blitter = converter->Blitter_From_Flags(ShapeFlags_Type(SHAPE_ALPHA | SHAPE_ZGRAD));
		break;
	}

	int width = UnitCompositeDirtyRect.Width;
	Rect rect(drawpoint.X - width / 2 - pt.X,
		drawpoint.Y - UnitCompositeDirtyRect.Height / 2 - pt.Y,
		width,
		UnitCompositeDirtyRect.Height);

	if (IsSinking && SinkingYOffset == 0) {
		((UnitClass *)this)->Calculate_Sinking_Offset(rect.Y + cliprect.Y, UnitCompositeDirtyRect.Height);
	}

	if (fudge) {
		Rect source_rect;
		rect.Height = 32;
		source_rect = UnitCompositeDirtyRect;
		source_rect.Height = 32;
		// Shadow-mode GPU sprite pass: off unless a compare is asked for (see gpusprite.h).
		// GPU world view, slice 2: what the GPU shows is not blitted by the CPU.
		if (!(GpuSprite_Active && GpuSprite_Record_Bit_Blit(surface, *converter, blitter, NULL, cliprect, rect, *LogicalSurface, LogicalSurface->Get_Rect(), source_rect, Get_Z_Adjust() - (UnitCompositeDirtyRect.Height - 32) / 3, (int)ZGRAD_GROUND, brightness))) {
			Bit_Blit(surface, cliprect, rect, *LogicalSurface, LogicalSurface->Get_Rect(), source_rect, *blitter, Get_Z_Adjust() - (UnitCompositeDirtyRect.Height - 32) / 3, ZGRAD_GROUND, brightness, predoffset);
		}
		rect.Y += 32;
		rect.Height = UnitCompositeDirtyRect.Height - 32;
		source_rect = Rect(UnitCompositeDirtyRect.X, UnitCompositeDirtyRect.Y + 32, UnitCompositeDirtyRect.Width, UnitCompositeDirtyRect.Height);
		source_rect.Height -= 32;
		if (!(GpuSprite_Active && GpuSprite_Record_Bit_Blit(surface, *converter, blitter, NULL, cliprect, rect, *LogicalSurface, LogicalSurface->Get_Rect(), source_rect, Get_Z_Adjust(), (int)ZGRAD_90DEG, brightness))) {
			Bit_Blit(surface, cliprect, rect, *LogicalSurface, LogicalSurface->Get_Rect(), source_rect, *blitter, Get_Z_Adjust(), ZGRAD_90DEG, brightness, predoffset);
		}
	} else {
		if (!(GpuSprite_Active && GpuSprite_Record_Bit_Blit(surface, *converter, blitter, NULL, cliprect, rect, *LogicalSurface, LogicalSurface->Get_Rect(), UnitCompositeDirtyRect, Get_Z_Adjust(), (int)Get_Z_Gradient(), brightness))) {
			Bit_Blit(surface, cliprect, rect, *LogicalSurface, LogicalSurface->Get_Rect(), UnitCompositeDirtyRect, *blitter, Get_Z_Adjust(), Get_Z_Gradient(), brightness, predoffset);
		}
	}


}


namespace {
	struct WheelSet
	{
		VoxelLibrary const * Base = nullptr;	// The type's own model the variants were loaded beside.
		double Radius = 0.0;
		bool IsDrums = false;	// Crusher drums (rollerfx.h): variant k at index k, as the grooved variant 0 stands for the type's own at rest too.
		std::vector<std::unique_ptr<VoxelDataStruct>> Variants;	// Wheels: variant k at index k - 1; variant 0 is the type's own.
	};

	struct WheelRoll
	{
		UnitClass const * Owner = nullptr;
		Coord Last;
		unsigned Clock = 0;
		bool HasLast = false;
		double Rolled = 0.0;
	};

	std::unordered_map<int, WheelSet> _WheelSets;	// By type heap id.
	std::unordered_map<int, WheelRoll> _WheelRolls;

	// The turned-wheel (wheelspin.h) or turned-drum (rollerfxmath.h) variants of a type, loaded on first use; empty for a type without them.
	WheelSet const & Wheel_Set(UnitTypeClass const & type)
	{
		WheelSet & set = _WheelSets[type.HeapID];
		if (set.Base == type.Voxel.VoxLib) {
			return(set);
		}
		set = WheelSet();
		set.Base = type.Voxel.VoxLib;
		set.Radius = WheelSpin::Radius_Leptons(type.Graphic_Name());
		set.IsDrums = RollerFXMath::Has_Drums(type.Graphic_Name());
		if ((set.Radius <= 0.0 && !set.IsDrums) || set.Base == nullptr || type.Voxel.MotLib == nullptr || type.Voxel.MotLib->Get_Frame_Count() != 1) {
			return(set);
		}
		for (int k = set.IsDrums ? 0 : 1; k < WheelSpin::MAX_VARIANTS - (set.IsDrums ? 1 : 0); k++) {
			char name[64];
			std::snprintf(name, sizeof(name), "%sWH%02d.VXL", type.Graphic_Name(), k);
			ArtFileClass vxl(name);
			if (!vxl.Is_Available()) {
				break;
			}
			std::snprintf(name, sizeof(name), "%s.HVA", type.Graphic_Name());
			ArtFileClass hva(name);
			auto data = std::make_unique<VoxelDataStruct>();
			data->VoxLib = new VoxelLibrary(vxl);
			data->MotLib = new MotionLibrary(hva);
			if (data->VoxLib->Load_Failed() || data->MotLib->Load_Failed()
				|| data->VoxLib->Get_Layer_Count() != set.Base->Get_Layer_Count() || data->MotLib->Get_Frame_Count() != 1) {
				set.Variants.clear();
				break;
			}
			data->MotLib->Scale(data->VoxLib->Get_Layer_Info(0, 0).Scale);
			set.Variants.push_back(std::move(data));
		}
		DebugString("Wheels: %s turns its %s with %d variants\n", type.Graphic_Name(), set.IsDrums ? "drums" : "wheels", (int)set.Variants.size() + (set.IsDrums ? 0 : 1));
		return(set);
	}

	/*
	 * The variant a wheeled vehicle is drawn with, from the distance its drawn position has rolled (backwards
	 * while reversing). Render-only memory, never saved, checksummed or read by the simulation.
	 */
	int Wheel_Variant(UnitClass const & unit, WheelSet const & set)
	{
		if (_WheelRolls.size() > 2048) {
			_WheelRolls.clear();
		}
		WheelRoll & roll = _WheelRolls[unit.ID];
		if (roll.Owner != &unit) {
			roll = WheelRoll();
			roll.Owner = &unit;
		}
		unsigned const clock = Spawner_Render_Clock_Ms();
		if (!roll.HasLast || clock != roll.Clock) {
			Coord at = unit.Center_Coord();
			RenderInterp::Lerp(&unit, at);
			if (roll.HasLast) {
				double const dx = double(at.X - roll.Last.X);
				double const dy = double(at.Y - roll.Last.Y);
				double const step = std::hypot(dx, dy);
				if (step <= double(CELL_LEPTON_W)) {
					double const rad = unit.PrimaryFacing.Current().As_Radian();
					// World Coord Y increases south while DirType::As_Radian() maps North to +pi/2.
					double const dot = dx * std::cos(rad) - dy * std::sin(rad);
					roll.Rolled += (dot < 0.0) ? -step : step;
				}
			}
			roll.Last = at;
			roll.Clock = clock;
			roll.HasLast = true;
		}
		return(WheelSpin::Variant(roll.Rolled, set.Radius, int(set.Variants.size()) + 1));
	}

	// The depth keys by which a machine that tunnels or leaps from a cliff lies lower than the place it is drawn at: its locomotor lets the ground
	// swallow the voxel, and the rules have it farther down than the picture. For one that sinks in water HullGround::Cut_At_Water sees to that.
	int Sunk_Rows(UnitClass const & unit)
	{
		ILocomotion * const locomotor = unit.Locomotion.GetInterfacePtr();
		if (unit.IsSinking || (dynamic_cast<TunnelLocomotionClass const *>(locomotor) == NULL && !LeapFX::Tilts(unit))) {
			return(0);
		}
		Coord drawn = unit.Center_Coord();
		RenderInterp::Lerp(&unit, drawn);
		return(locomotor->Z_Adjust() + Tactical::Z_Lepton_To_Pixel(drawn.Z) - Tactical::Z_Lepton_To_Pixel(unit.Get_Height()));
	}


	// The last row the voxel's picture has under the draw point, from its box (live voxel, .TSM, or VOXMETA).
	int Picture_Last_Row(VoxelDataStruct const & voxel, int frame, Matrix3D const & hull, char const * model_name = nullptr)
	{
		float top = 1.0e9f;
		float bottom = -1.0e9f;
		if (voxel.VoxLib != nullptr && !voxel.VoxLib->Load_Failed()) {
			for (int layer = 0; layer < int(voxel.VoxLib->Get_Layer_Count()); layer++) {
				Matrix3D at = Get_Isometric_View_Matrix() * hull;
				if (voxel.MotLib != nullptr) {
					at = at * voxel.MotLib->Get_Layer_Matrix(layer, frame);
				}
				for (Vector3 const & corner : voxel.VoxLib->Get_Layer_Info(layer, 0).BoxCorner) {
					float const y = -(at * corner).Y;
					top = std::min(top, y);
					bottom = std::max(bottom, y);
				}
			}
			return((top <= bottom) ? GpuMeshPose::Picture_Last_Row(top, bottom) : 0);
		}
		if (model_name != nullptr && model_name[0] != '\0') {
			Matrix3D const at = Get_Isometric_View_Matrix() * hull;
			float lo[3] = {};
			float hi[3] = {};
			if (GpuMesh_Bounds(model_name, lo, hi)) {
				for (int i = 0; i < 8; ++i) {
					Vector3 const corner((i & 1) ? hi[0] : lo[0], (i & 2) ? hi[1] : lo[1], (i & 4) ? hi[2] : lo[2]);
					float const y = -(at * corner).Y;
					top = std::min(top, y);
					bottom = std::max(bottom, y);
				}
				return((top <= bottom) ? GpuMeshPose::Picture_Last_Row(top, bottom) : 0);
			}
			VoxMeta::Entry const * const meta = VoxMeta::Global().Find(model_name);
			float corners[8][3] = {};
			if (meta != nullptr && VoxMeta::Compute_Box_Corners(*meta, corners)) {
				for (int i = 0; i < 8; ++i) {
					Vector3 const corner(corners[i][0], corners[i][1], corners[i][2]);
					float const y = -(at * corner).Y;
					top = std::min(top, y);
					bottom = std::max(bottom, y);
				}
				return((top <= bottom) ? GpuMeshPose::Picture_Last_Row(top, bottom) : 0);
			}
		}
		return(0);
	}


	// A 3D model's gun elevation, radians upward: the exact angle at the moment the frame shows, not the tick's in steps of 11 degrees.
	float Shown_Barrel_Pitch(UnitClass const & unit)
	{
		unsigned short pitch = static_cast<unsigned short>(unit.BarrelPitch.Current().As_Int());
		RenderInterp::Barrel_Pitch(&unit, pitch);
		return(float(std::remainder(VoxelFacing::Exact_Radian(DirType(int(pitch))), 2.0 * M_PI)));
	}


	/*
	 * While one of these lives, the model of a vehicle that sinks is wet and has foam where the water's surface meets it. What is below that is left
	 * out by HullGround::Cut_At_Water.
	 */
	class SinkingLine
	{
		public:
			explicit SinkingLine(UnitClass const & unit)
			{
				if (!unit.IsSinking) {
					return;
				}
				Coord at = unit.Render_Coord();
				RenderInterp::Lerp(&unit, at);
				float const under = float(Map.Get_Height_GL(at) - at.Z) * float(LEVEL_PIXEL_H_1) / float(LEVEL_LEPTON_H);
				if (under > 0.0f) {
					GpuSprite_Set_Waterline(under, 0.0f, false, 1.0f);
					IsSet = true;
				}
			}
			~SinkingLine(void)
			{
				if (IsSet) {
					GpuSprite_Set_Waterline(0.0f);
				}
			}
			SinkingLine(SinkingLine const &) = delete;
			SinkingLine & operator = (SinkingLine const &) = delete;

		private:
			bool IsSet = false;
	};


	/*
	 * Where the shadow of a machine that is off the ground lies: under the place it is drawn at (RenderInterp::Pixel_Under), and a load's
	 * where its carrier's does. False, with nothing changed, for one that has its shadow at its feet.
	 */
	bool Shadow_Below(UnitClass const & unit, Point2D & point, float & rest_x, float & rest_y)
	{
		if (unit.IsInTransport && unit.IsInLimbo) {
			return(AircraftClass::Load_Shadow(unit, point, rest_x, rest_y));
		}
		if (!unit.Class->IsHunterSeeker && (unit.HeightAGL <= 0 || unit.CurrentTube >= 0)) {
			return(false);
		}
		Coord ground = RenderInterp::Drawn_Place(unit);
		if (AirHarvLocomotionClass const * const air = dynamic_cast<AirHarvLocomotionClass const *>(unit.Locomotion.GetInterfacePtr())) {
			ground.Z = air->Surface_Z_Below(ground);
		} else {
			ground.Z = Map.Get_Height_GL(ground);
			if (unit.IsOnBridge && !unit.Class->IsHunterSeeker) {
				ground.Z += Map[ground].Bridge_Height_Leptons(ground);
			}
		}
		point = RenderInterp::Pixel_Under(unit, ground, rest_x, rest_y);
		return(true);
	}
}


/// <summary>
/// Draws this unit from its voxel model.
/// This routine lays down the vehicle's shadow, its hull, and whatever turret and barrel
/// it carries. A turreted vehicle is composed on the scratch surface first so that the
/// pieces sort correctly against one another, then blitted to the screen in one piece.
/// </summary>
/// <param name="xdrawpoint">The pixel position to center the unit's model upon.</param>
/// <param name="xcliprect">The clipping rectangle to draw within.</param>
/// <param name="brightness">The lighting level to draw the unit at.</param>
void UnitClass::Unit_Draw_Voxel(Point2D xdrawpoint, Rect xcliprect, int brightness) const
{
	VoxelDataStruct *voxl;
	Point2D drawpoint = xdrawpoint;
	Point2D offset(0, 0);
	Matrix3D main_matrix;

	/// Render-only smooth rotation of body, shadow and turret for this draw (voxel.h).
	VoxelFacing::Scope smooth_facing(this);

	// Idle animation (idleanim.h), render-only: the slide moves body and shadow, the lift only the body.
	IdleAnim::DrawPose idle = IdleAnim::Pose_For(*this);
	LeapFX::Hull_Pose(*this, idle);
	RollerFX::Pose(*this, idle);
	float amphib_z_vox = 0.0f;
	bool use_water_hull = false;
	AmphibFX::Pose(*this, idle, amphib_z_vox, use_water_hull);
	VehicleAttitude::Pose vpose{};
	bool const has_vpose = VehicleAttitude::Compute_Pose(*this, vpose);
	if (has_vpose) {
		idle.Pitch += vpose.PitchRad;
		idle.Roll += vpose.RollRad;
		idle.BodyYaw += vpose.SlipYawRad;
		if (std::fabs(vpose.PitchRad) >= 0.0025f || std::fabs(vpose.RollRad) >= 0.0025f || std::fabs(vpose.SlipYawRad) >= 0.004f) {
			idle.Rotates = true;
		}
		amphib_z_vox += vpose.HeaveVox;
	} else {
		float const lean = Body_Lean(*this);
		if (lean != 0.0f) {
			idle.Roll += lean;
			idle.Rotates = true;
		}
	}
	xdrawpoint += Point2D(idle.SlideX, idle.SlideY);
	DirType const turret_dir(SecondaryFacing.Current().As_Int() + idle.TurretFacing);

	int const live_mot_frames = (Class->Voxel.MotLib != NULL && !Class->Voxel.MotLib->Load_Failed()) ? Class->Voxel.MotLib->Get_Frame_Count() : 0;
	int const mot_frames = std::max(1, VoxMeta::Resolve_Hva_Frames(live_mot_frames, VoxMeta::Global().Find(Class->Graphic_Name())));
	int frame = ReverseMove::Walk_Frame(TotalFramesWalked, 2 * mot_frames) / 2;
	int const idle_frame = idle.Walk_Frame(mot_frames);
	if (idle_frame >= 0) {
		frame = idle_frame;
	}
	int pose = 0;
	if (Class->IsAerialHarvester) {
		if (Locomotion != NULL) {
			IPersistPtr persist(Locomotion);
			CLSID clsid = CLSID_NULL;
			if (persist != NULL && SUCCEEDED(persist->GetClassID(&clsid)) && clsid == CLSID_AirHarvLocomotion) {
				AirHarvLocomotionClass const * air = dynamic_cast<AirHarvLocomotionClass const *>(Locomotion.GetInterfacePtr());
				if (air != NULL) {
					pose = air->Pose_Frame();
				}
			} else {
				bool const on_tib = Map.Is_Valid(Get_Coord().As_Cell()) && Map[Get_Coord()].Land_Type() == LAND_TIBERIUM;
				pose = AirHarv::Flight_Pose_Frame(-1, 0, 0, IsHarvesting, on_tib);
			}
		}
		if (mot_frames > 1) {
			frame = std::clamp(pose, 0, mot_frames - 1);
		}
	}

	switch (frame) {
		case 0:
		case 7:
		case 15:
			break;

		case 1:
		case 6:
		case 8:
		case 14:
			offset = Point2D(0, -1);
			break;

		default:
			offset = Point2D(0, -2);
			break;
	}

	Rect cliprect = xcliprect;
	int has_turret = false;
	ShapeFlags_Type flags = SHAPE_NORMAL;

	if (Class->IsTurretEquipped && Class->AuxVoxel.VoxLib != NULL || Class->AuxVoxel2.VoxLib != NULL &&  Class->AuxVoxel2.MotLib != NULL) {
		has_turret = true;
	}

	char water_name[32];
	bool const has_water_voxel = Class->WaterVoxel.VoxLib != NULL && Class->WaterVoxel.MotLib != NULL;
	bool const has_water_model = Vehicle3D::Enabled() && Class->IsWaterAlt
		&& VoxelAlt::Format_Part_Name(Class->Graphic_Name(), "W", water_name, sizeof(water_name))
		&& GpuMesh_Has_Model(water_name);
	bool const use_water_alt = VoxelAlt::Should_Use_Water_Model(
		Class->IsWaterAlt,
		has_water_voxel || has_water_model,
		Map[Get_Coord()].Land_Type() == LAND_WATER,
		IsOnBridge,
		HeightAGL,
		LEVEL_LEPTON_H,
		IsInTransport && IsInLimbo);

	// The 3D model of the voxel that would be drawn (vehicle3d.h), where there is one.
	Vehicle3D::Placement place;
	char model_name[32];
	place.Model = Class->Graphic_Name();
	if ((use_water_hull || use_water_alt) && VoxelAlt::Format_Part_Name(Class->Graphic_Name(), "W", model_name, sizeof(model_name))) {
		place.Model = model_name;
	}
	place.Model = Vehicle3D::Look(*this, place.Model);
	bool const in_tube = CurrentTube >= 0;
	bool const as_model = Vehicle3D::Takes_Over(*this, place.Model);
	HullGround::Stand stand;
	DigPose::Pose dig;
	if (as_model && !in_tube) {
		dig = RenderInterp::Dig_Pose(*this);
		if (dig.Digs) {
			HullGround::Dig_In(*this, place.Model, dig.Tilt, stand);
			dig.Digs = stand.Applies;
		} else {
			HullGround::Find(*this, place.Model, stand);
		}
		place.SunkRows = Sunk_Rows(*this);
	}
	if (GpuSprite_Skip_Cpu && GpuTerrain_Soft_Mesh_Active() && !IsOnBridge && HeightAGL == 0 && !IsSinking && CurrentTube < 0 && In_Which_Layer() == LAYER_GROUND
		&& !stand.Applies && !(as_model && Vehicle3D::Is_Mammoth(place.Model))) {
		Coord const rc = Render_Coord();
		float dhx = 0.0f;
		float dhy = 0.0f;
		if (GpuTerrain_Soft_Residual_Grad(rc.X, rc.Y, dhx, dhy)) {
			float dpitch = 0.0f;
			float droll = 0.0f;
			SoftTerrain::Compute_Residual_Pitch_Roll(dhx, dhy, static_cast<float>(VoxelFacing::Exact_Radian(PrimaryFacing.Current())), dpitch, droll);
			auto deadzone = [](float v, float dz) {
				return (v > dz) ? (v - dz) : ((v < -dz) ? (v + dz) : 0.0f);
			};
			float const sp = deadzone(dpitch, 0.045f);
			float const sr = deadzone(droll, 0.045f);
			if (sp != 0.0f || sr != 0.0f) {
				idle.Pitch += sp;
				idle.Roll += sr;
				idle.Rotates = true;
			}
		}
	}

	int key = (in_tube || idle.BodyYaw != 0.0f) ? -1 : 0;
	main_matrix = in_tube ? Matrix3D(true) : Locomotion->Shadow_Matrix(&key);
	if (!in_tube && idle.BodyYaw != 0.0f) {
		main_matrix.Rotate_Z(idle.BodyYaw);
	}
	place.Shadow = main_matrix;
	HoverTilt::Slope hover_slope;
	float hover_share = 0.0f;
	if (!in_tube && as_model && Hover_Ground(*this, hover_slope, hover_share)) {
		place.Shadow = Leant(hover_slope, 1.0f);		// The same ground its hull leans on.
	} else if (!in_tube && stand.Applies) {
		place.Shadow = stand.Ground;
		place.Stand = stand.Level ? nullptr : &stand;
	} else if (!in_tube && as_model && Vehicle3D::Is_Mammoth(place.Model)) {
		HullGround::Under_Legs(*this, place.Shadow);
	}

	if (!IsSinking && CurrentTube < 0 && Visual_Character() != VISUAL_HIDDEN) {
		Point2D shadow_drawpoint = xdrawpoint;
		Point2D const way_down = Locomotion->Shadow_Point();
		place.ShadowLaid = Shadow_Below(*this, shadow_drawpoint, place.ShadowRestX, place.ShadowRestY);
		if (place.ShadowLaid) {
			shadow_drawpoint += Point2D(idle.SlideX, idle.SlideY) - way_down;
		}
		// The way down to the ground is added below, once: here for a model, in Draw_Voxel_Shadow for a voxel.

		bool const beside_carrier = IsInTransport && IsInLimbo && !place.ShadowLaid;
		if (beside_carrier) {
			shadow_drawpoint.Y -= 14;
		}

		int height = HeightAGL;
		CellClass * cellptr = &Map[Get_Coord()];

		if (beside_carrier) {
			if (!IsOnBridge && height >= BRIDGE_LEPTON_HEIGHT) {
				if (cellptr->IsUnderBridge && (cellptr->IsBridgeEastWest && cellptr->Adjacent_Cell(FACING_N).IsUnderBridge ||
					!cellptr->IsBridgeEastWest && cellptr->Adjacent_Cell(FACING_W).IsUnderBridge)) {
					shadow_drawpoint.Y -= 4 * LEVEL_PIXEL_H;
					place.OverDeck = true;
				}
			}
		}

		if (!(IsInTransport && IsInLimbo) && CurrentTube < 0 && Cloak == UNCLOAKED && Locomotion != NULL && !IsCompositingToEightBitSurface) {
			IPersistPtr loco(Locomotion);
			CLSID clsid;
			if (SUCCEEDED(loco->GetClassID(&clsid)) && clsid == CLSID_HoverLocomotion) {
				bool const water = !IsOnBridge && cellptr->Land_Type() == LAND_WATER;
				Point2D const ground = shadow_drawpoint + way_down;

				/*
				 * The downwash follows the cushion: full at hover height, fading as the craft settles
				 * (a RestsOnGround type parked on land, or one whose power has been cut) and gone once it
				 * sits on the ground; it returns as the craft lifts off again.
				 */
				float const lift = Rule->HoverHeight > 0 ? std::clamp(float(HeightAGL) / (0.6f * float(Rule->HoverHeight)), 0.0f, 1.0f) : 1.0f;
				HoverFX::Draw_Ground_Effect(*LogicalSurface, xcliprect, ground, water, Locomotion->Is_Moving() != 0, (int)PrimaryFacing.Current().As_Dir8(), (unsigned)(uintptr_t)this >> 4, lift * lift, this);
			} else if (SUCCEEDED(loco->GetClassID(&clsid)) && clsid == CLSID_AirHarvLocomotion) {
				AirHarvLocomotionClass const * air = dynamic_cast<AirHarvLocomotionClass const *>(Locomotion.GetInterfacePtr());
				float const dw = air != NULL ? air->Downwash_Strength() : 0.0f;
				if (dw > 0.01f) {
					bool const water = !IsOnBridge && cellptr->Land_Type() == LAND_WATER && !air->Is_Perched();
					Point2D const ground = shadow_drawpoint + way_down;
					HoverFX::Draw_Ground_Effect(*LogicalSurface, xcliprect, ground, water, Locomotion->Is_Moving_Now() != 0, (int)PrimaryFacing.Current().As_Dir8(), (unsigned)(uintptr_t)this >> 4, dw, this);
				}
			}
		}

		{
			AirClear::Pause pause;
			if (!place.ShadowLaid) {
				shadow_drawpoint.Y += pause.Lift;
			}
			if (as_model) {
				// The model casts its own.
				place.CastShadow = Cloak == UNCLOAKED && Locomotion != NULL && Locomotion->Is_To_Have_Shadow() == (boolean)true;
				place.ShadowPoint = shadow_drawpoint + way_down;
				place.ShadowZAdjust = Get_Z_Adjust();
			} else if (Class->Voxel.VoxLib != NULL) {
				Draw_Voxel_Shadow(Class->Voxel, Class->ShadowIndex, key, &Class->ShadowVoxelIndex, xcliprect, shadow_drawpoint, Get_Isometric_View_Matrix() * main_matrix, true);
			}
		}
		place.ShadowZAdjust -= place.SunkRows;
		if (dig.Digs) {
			// The part over the ground casts one until it is gone. HullGround::Dig_In says how high the ground lies over the draw point.
			place.CastShadow = Cloak == UNCLOAKED;
			place.ShadowPoint = shadow_drawpoint;
		}
	}

	xdrawpoint.Y -= idle.Lift;

	// The hull's place and tilt, which the voxel and the 3D model share, but for a voxel that digs: it goes by its locomotor and its rows.
	auto const hull_matrix = [&](int & hull_key, bool model) {
		if (in_tube && model) {
			hull_key = -1;
			Matrix3D hull_at(true);
			hull_at.Rotate_Z(float(VoxelFacing::Apply(this, false, PrimaryFacing.Current(), &hull_key)));
			return(hull_at);
		}
		Matrix3D hull_at = Locomotion->Draw_Matrix(&hull_key);
		Hover_Hull(*this, hull_at, hull_key);
		if (model || !dig.Digs) {
			Ground_Hull(*this, stand, hull_at, hull_key);
		}
		if (model && dig.Digs) {
			hull_at.Rotate_Y(dig.Tilt * float(0.5 * M_PI));
		}
		if (model) {
			hull_at.Translate_Z(HullGround::Nose_Rise(*this, place.Model, idle.Pitch));
		}
		if (amphib_z_vox != 0.0f) {
			hull_at.Translate_Z(amphib_z_vox);
		}
		if (idle.Rotates) {
			hull_at.Rotate_Z(idle.BodyYaw);
			hull_at.Rotate_Y(-idle.Pitch);
			hull_at.Rotate_X(idle.Roll);
		}
		if (IsSinking) {
			CollapseFX::Live_Sink_Matrix_Adjust(*this, hull_at);
		}
		return(hull_at);
	};

	if (as_model) {
		bool const carried = (IsInTransport && IsInLimbo) || (Vehicle3D::Is_Mammoth(place.Model) && (HeightAGL > LEVEL_LEPTON_H / 4 || IsSinking));
		bool const on_legs = Vehicle3D::Is_Mammoth(place.Model) && !carried;
		place.DrawPoint = xdrawpoint;
		place.Clip = xcliprect;
		place.Brightness = brightness;
		place.Carried = carried;
		if (Class->IsAerialHarvester) {
			place.FlightPose = float(pose);
		}
		if (TiberiumClass const * ore = Harvested_Tiberium()) {
			place.Harvesting = true;
			place.BlueTiberium = Is_Blue_Tiberium_Type(ore);
		}
		int model_key = -1;
		if (on_legs) {
			// An idle animation moves the body over the feet, so its tilt is not the whole machine's.
			if (in_tube) {
				place.Hull = Matrix3D(true);
				place.Hull.Rotate_Z(float(VoxelFacing::Apply(this, false, PrimaryFacing.Current(), &model_key)));
			} else {
				place.Hull = Locomotion->Draw_Matrix(&model_key);
				place.Hull.Rotate_Z(idle.BodyYaw);
			}
			place.Pitch = in_tube ? 0.0f : idle.Pitch;
			place.Roll = in_tube ? 0.0f : idle.Roll;
			place.IdleWalk = !in_tube && idle.Walk && !Locomotion->Is_Moving();
			place.IdlePhase = idle.WalkPhase;
			place.Slide = in_tube ? Point2D(0, 0) : Point2D(idle.SlideX, idle.SlideY - idle.Lift);
		} else {
			place.Hull = hull_matrix(model_key, true);
		}
		if (Class->IsTurretEquipped) {
			// As the turret's voxel below; an idle gun lift raises the barrel, or the whole turret of a type drawn without one.
			bool const has_barrel = Vehicle3D::Has_Barrel(place.Model);
			place.HasTurret = true;
			place.TurretX = GpuMeshPose::Turret_Axis(place.Model, float(Class->TurretOffset / 8));
			place.Turret = place.Hull;
			place.Turret.Translate_X(place.TurretX);
			place.Turret.Rotate_Z(VoxelFacing::Turret_Relative(this) + idle.TurretYaw);
			if (!has_barrel) {
				place.Turret.Rotate_Y(-idle.GunPitch);
			}
			constexpr float DEG = float(M_PI / 180.0);
			if (std::strncmp(place.Model, "TDMLRS", 6) == 0 || std::strncmp(place.Model, "HVR", 3) == 0) {
				/*
				 * The rockets leave level and steer, so the launcher keeps the stance of its voxel and only rises after a target
				 * above it. The tracked one's box is modelled 4.75 degrees up, where its voxel has 16. Beyond 24 both cut into the hull.
				 */
				bool const box = std::strncmp(place.Model, "TDMLRS", 6) == 0;
				float const rest = box ? 11.25f * DEG : 0.0f;
				float up = rest;
				if (TarCom != NULL) {
					Coord const way = TarCom->As_Coord() - Turret_Coord();
					up = std::atan2(float(way.Z), std::hypot(float(way.X), float(way.Y))) - (box ? 4.75f * DEG : 0.0f);
				}
				place.BarrelPitch = std::clamp(up, rest, 24.0f * DEG) + idle.GunPitch;
			} else if (Vehicle3D::Has_Cradle(place.Model)) {
				float const raw_pitch = std::max(12.0f * DEG, Shown_Barrel_Pitch(*this));
				place.BarrelPitch = std::clamp(raw_pitch, 0.0f, 45.0f * DEG) + idle.GunPitch;
			} else if (Class->IsLockTurret) {
				place.BarrelPitch = 0.0f;
			} else {
				place.BarrelPitch = Shown_Barrel_Pitch(*this) + (has_barrel ? idle.GunPitch : 0.0f);
				if (std::strncmp(place.Model, "TTNK", 4) == 0) {
					place.BarrelPitch = std::max(place.BarrelPitch, -12.0f * DEG);
				}
			}
		}
		if (Vehicle3D::Has_Drums(place.Model)) {
			place.DrumTurn = RollerFX::Drum_Angle(*this);
		}
		place.Digging = dig.Digs;
		place.Tilt = dig.Tilt;
		if (Cloak != UNCLOAKED && !dig.Digs) {
			place.PictureBottom = Picture_Last_Row(Class->Voxel, frame, place.Hull, place.Model);
		}
		bool drawn;
		{
			SinkingLine const sinking(*this);
			drawn = Vehicle3D::Draw(*this, place);
		}
		if (drawn) {
			if (GpuSprite_Ghost_Open() || !GpuSprite_Hidden_Outline_Open() || IsSinking || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
				return;
			}
			// Something may cover it: the voxel goes on to be recorded, only for the outline of what is covered.
			GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
		} else if (in_tube && GpuSprite_Hidden_Outline_Open()) {
			GpuSprite_Set_Outline_Only(true, GPU_OUTLINE_ONLY_TUNNEL);
		}
	} else if (in_tube && GpuSprite_Hidden_Outline_Open()) {
		GpuSprite_Set_Outline_Only(true, GPU_OUTLINE_ONLY_TUNNEL);
	}
	struct OutlineEnd { ~OutlineEnd(void) { GpuSprite_Set_Outline_Only(false); } } const outline_end;
	if (Class->Voxel.VoxLib == NULL || Class->Voxel.VoxLib->Load_Failed()) {
		return;
	}

	// Turning wheels (wheelspin.h): the hull is drawn from the variant its rolled distance reaches; crusher drums (rollerfx.h) by their work.
	VoxelDataStruct const * hull = &Class->Voxel;
	int wheel_variant = -1;
	if (Options.SmoothStructureAnims) {
		WheelSet const & wheels = Wheel_Set(*Class);
		if (!wheels.Variants.empty() && wheels.IsDrums) {
			int const drum = RollerFX::Drum_Variant(*this, (int)wheels.Variants.size());
			hull = wheels.Variants[drum].get();
			wheel_variant = drum + 1;	// Key 0 stays with the type's own model, which the Classic view draws.
		} else if (!wheels.Variants.empty()) {
			wheel_variant = Wheel_Variant(*this, wheels);
			if (wheel_variant > 0) {
				hull = wheels.Variants[wheel_variant - 1].get();
			}
		}
	}

	{
		drawpoint = xdrawpoint;
		cliprect = xcliprect;
		flags = SHAPE_NORMAL;

		Surface * old_surface = LogicalSurface;
		if (has_turret) {
			LogicalSurface = EightBitSurface;
			drawpoint = Point2D(80, 80);
			flags = ShapeFlags_Type(SHAPE_ALPHA|SHAPE_ZGRAD);
			cliprect = LogicalSurface->Get_Rect();
			IsCompositingToEightBitSurface = true;
		}

		if (UseVoxelCache && !idle.Rotates && amphib_z_vox == 0.0f && !(IsSinking && Options.VehicleDestruction)) {
			key = 0;
		} else {
			key = -1;
		}

		main_matrix = hull_matrix(key, false);

		if (key != -1) {
			// A wheeled hull has one HVA frame, so its key's frame bits name the wheel variant instead.
			key = (wheel_variant >= 0 ? wheel_variant : frame) | (key << 5);
		}

		Rect rect = cliprect;
		if (!has_turret && SinkingYOffset > 0) {
			rect = Intersect(rect, Rect(0, 0, TacticalRect.Width, SinkingYOffset - TacticalMap->TacPixelY));
		}

		UnitCompositeDirtyRect = RECT_NONE;

		bool const use_nospawn_alt = VoxelAlt::Should_Use_NoSpawn_Model(
			Class->IsNoSpawnAlt,
			Class->NoSpawnVoxel.VoxLib != NULL && Class->NoSpawnVoxel.MotLib != NULL,
			Has_Spawner(),
			Spawn_Docked_Count());
		if (use_nospawn_alt) {
			Draw_Voxel(Class->NoSpawnVoxel, frame, -1, NULL, rect, drawpoint, Get_Isometric_View_Matrix() * main_matrix, brightness, flags);
		} else if (use_water_hull) {
			Draw_Voxel(Class->AuxVoxel, frame, -1, NULL, rect, drawpoint, Get_Isometric_View_Matrix() * main_matrix, brightness, flags);
		} else if (use_water_alt) {
			Draw_Voxel(Class->WaterVoxel, frame, -1, NULL, rect, drawpoint, Get_Isometric_View_Matrix() * main_matrix, brightness, flags);
		} else {
			Draw_Voxel(*hull, frame, key, &Class->VoxelIndex, rect, drawpoint, Get_Isometric_View_Matrix() * main_matrix, brightness, flags);
		}

		/*
		**	If there is a turret, then it must be rendered as well. This may include
		**	firing animation if required.
		*/
		if (Class->IsTurretEquipped && Class->AuxVoxel.VoxLib != NULL) {
			main_matrix.Translate_X(Class->TurretOffset / 8);
			main_matrix.Rotate_Z(VoxelFacing::Turret_Relative(this));
			if (idle.TurretYaw != 0.0f) {
				main_matrix.Rotate_Z(idle.TurretYaw);
			}

			// An idle gun lift raises the barrel, or the whole turret of a type drawn without one.
			bool const has_barrel = Class->AuxVoxel2.VoxLib != NULL && Class->AuxVoxel2.MotLib != NULL;
			if (idle.GunPitch != 0.0f && !has_barrel) {
				main_matrix.Rotate_Y(-idle.GunPitch);
			}
			float const barrel_pitch = BarrelPitch.Current().As_Radian32() + (has_barrel ? idle.GunPitch : 0.0f);

			/*
			**	A recoiling turret moves "backward" one pixel (smoothly damped when VehicleAttitude is active).
			*/
			if (has_vpose && vpose.BarrelRecoilVox > 0.0f) {
				main_matrix.Translate_X(-vpose.BarrelRecoilVox);
			} else if (IsInRecoilState) {
				main_matrix.Translate_X(-2);
			}

			Matrix3D barrel_matrix = main_matrix;
			TPoint3D<int> const & barrel_root = Class->BarrelOffset;
			if (barrel_root.X != 0 || barrel_root.Y != 0 || barrel_root.Z != 0) {
				barrel_matrix.Translate(Vector3(barrel_root.X / 8.0f, barrel_root.Y / 8.0f, barrel_root.Z / 8.0f));
				barrel_matrix.Rotate_Y(-barrel_pitch);
			} else {
				Vector3 vec2 = main_matrix.Get_Translation();
				barrel_matrix.Translate(-vec2);

				Vector3 flh = Vector3(-Get_Class_Weapon_Data(0)->FireFLH.X / 8, 0, -Get_Class_Weapon_Data(0)->FireFLH.Z / 8);
				barrel_matrix.Translate(-flh);
				barrel_matrix.Rotate_Y(-barrel_pitch);
				barrel_matrix.Translate(flh);
				barrel_matrix.Translate(vec2);
			}

			bool draw_barrel;
			if (turret_dir.As_Dir4() <= 0 || turret_dir.As_Dir4() >= 3) {
				draw_barrel = false;
				voxl = &Class->AuxVoxel2;
				if (voxl->VoxLib != NULL && voxl->MotLib != NULL) {
					Draw_Voxel(Class->AuxVoxel2, 0, -1, &Class->VoxelIndex, cliprect, drawpoint + offset, Get_Isometric_View_Matrix() * barrel_matrix, brightness, flags);
				}
			} else {
				draw_barrel = true;
			}

			VoxelDataStruct const * turret_vxl = &Class->AuxVoxel;
			VoxelIndexClass const * turret_idx = &Class->AuxVoxelIndex;
			static VoxelDataStruct s_ifv_turrets[8] = {};
			static VoxelIndexClass s_ifv_indices[8] = {};
			static bool s_ifv_checked[8] = {};

			if (Class != NULL && Class->IsGunner && TurretIndex > 0 && TurretIndex < 8) {
				if (!s_ifv_checked[TurretIndex]) {
					s_ifv_checked[TurretIndex] = true;
					char vname[32];
					sprintf(vname, "FVTUR%d.VXL", TurretIndex);
					ArtFileClass file(vname);
					if (file.Is_Available()) {
						s_ifv_turrets[TurretIndex].VoxLib = new VoxelLibrary(file);
						if (s_ifv_turrets[TurretIndex].VoxLib && !s_ifv_turrets[TurretIndex].VoxLib->Load_Failed()) {
							sprintf(vname, "FVTUR%d.HVA", TurretIndex);
							ArtFileClass hfile(vname);
							if (hfile.Is_Available()) {
								s_ifv_turrets[TurretIndex].MotLib = new MotionLibrary(hfile);
								s_ifv_turrets[TurretIndex].MotLib->Scale(s_ifv_turrets[TurretIndex].VoxLib->Get_Layer_Info(0, 0).Scale);
							}
						} else {
							delete s_ifv_turrets[TurretIndex].VoxLib;
							s_ifv_turrets[TurretIndex].VoxLib = NULL;
						}
					}
				}
				if (s_ifv_turrets[TurretIndex].VoxLib != NULL) {
					turret_vxl = &s_ifv_turrets[TurretIndex];
					turret_idx = &s_ifv_indices[TurretIndex];
				}
			}

			Draw_Voxel(*turret_vxl, frame, -1, (VoxelIndexClass *)turret_idx, cliprect, drawpoint + offset, Get_Isometric_View_Matrix() * main_matrix, brightness, flags);

			if (draw_barrel) {
				voxl = &Class->AuxVoxel2;
				if (voxl->VoxLib != NULL && voxl->MotLib != NULL) {
					Draw_Voxel(Class->AuxVoxel2, 0, -1, &Class->VoxelIndex, cliprect, drawpoint + offset, Get_Isometric_View_Matrix() * barrel_matrix, brightness, flags);
				}
			}
		} else {
			voxl = &Class->AuxVoxel2;
			if (voxl->VoxLib != NULL && voxl->MotLib != NULL) {
				main_matrix.Rotate_Y(-(BarrelPitch.Current().As_Radian32() - main_matrix.Get_Y_Rotation()));
				main_matrix.Translate(Get_Class_Weapon_Data(0)->FireFLH.X / 8, 0, Get_Class_Weapon_Data(0)->FireFLH.Z / 8);
				Draw_Voxel(Class->AuxVoxel2, frame, -1, &Class->VoxelIndex, cliprect, drawpoint, Get_Isometric_View_Matrix() * main_matrix, brightness, SHAPE_NORMAL);
			}
		}

		if (has_turret) {
			rect = xcliprect;
			if (SinkingYOffset > 0) {
				rect = Intersect(rect, Rect(0, 0, TacticalRect.Width, SinkingYOffset - TacticalMap->TacPixelY));
			}
			Unit_Blit_Voxel(*old_surface, xdrawpoint, rect, brightness);
			LogicalSurface->Fill_Rect(UnitCompositeDirtyRect, TBLACK);
			LogicalSurface = old_surface;
			IsCompositingToEightBitSurface = false;
		}
	}

}


namespace {
	struct WalkerState
	{
		FrameSmooth::StrideTrack Track;
		UnitClass const * Owner = nullptr;
		Coord LastSim;
		Coord LastDrawn;
		unsigned Clock = 0;
		bool HasLast = false;
		int StandFrame = 0;
	};

	std::unordered_map<int, WalkerState> _Walkers;
	std::unordered_map<int, double> _WalkerSteps;	// Nominal step per unit type (the counter already includes speed boosts), so a new walker strides right at once.


	/*
	 * The walk frame a sprite walker is drawn with while it moves, from the distance it has moved; while it
	 * stands, frame is the pose it shows and is remembered so the first step starts from it. Render-only memory,
	 * never saved, checksummed or read by the simulation.
	 */
	int Walker_Draw_Frame(UnitClass const & unit, bool moving, int frame)
	{
		if (_Walkers.size() > 2048) {
			_Walkers.clear();
		}
		WalkerState & state = _Walkers[unit.ID];
		if (state.Owner != &unit) {
			state = WalkerState();
			state.Owner = &unit;
		}
		int const cycle = unit.Class->WalkFrames;
		unsigned const clock = Spawner_Render_Clock_Ms();
		if (state.HasLast && clock == state.Clock) {
			return((moving && state.Track.Moving) ? FrameSmooth::Stride_Frame(state.Track, cycle) : frame);
		}

		Coord const sim = unit.Center_Coord();
		Coord drawn = sim;
		RenderInterp::Lerp(&unit, drawn);
		bool jumped = !state.HasLast;
		double sim_step = 0.0;
		double drawn_step = 0.0;
		if (state.HasLast) {
			sim_step = std::hypot(double(sim.X - state.LastSim.X), double(sim.Y - state.LastSim.Y));
			drawn_step = std::hypot(double(drawn.X - state.LastDrawn.X), double(drawn.Y - state.LastDrawn.Y));
			jumped = sim_step > double(CELL_LEPTON_W) || drawn_step > double(CELL_LEPTON_W);
		}
		state.LastSim = sim;
		state.LastDrawn = drawn;
		state.Clock = clock;
		state.HasLast = true;

		if (!moving) {
			state.Track.Moving = false;
			state.StandFrame = frame;
			return(frame);
		}

		int const type = unit.Class->HeapID;
		if (!state.Track.Moving || jumped) {
			FrameSmooth::Stride_Start(state.Track, unit.TotalFramesWalked, (state.Track.Moving || jumped) ? frame : state.StandFrame);
			auto const known = _WalkerSteps.find(type);
			state.Track.StepLength = known != _WalkerSteps.end() ? known->second :
				std::max(1.0, double(unit.Class->MaxSpeed) * std::max(1, int(unit.Class->WalkRate)));
		} else {
			FrameSmooth::Stride_Advance(state.Track, unit.TotalFramesWalked, sim_step, drawn_step, unit.IsReverseDriving, unit.PrimaryFacing.Is_Rotating(), cycle);
			if (state.Track.StepLength > 0.0) {
				double & shared = _WalkerSteps[type];
				shared = shared <= 0.0 ? state.Track.StepLength : shared + 0.1 * (state.Track.StepLength - shared);
			}
		}
		return(FrameSmooth::Stride_Frame(state.Track, cycle));
	}


	/*
	 * How a real-time 3D walker (gpumesh.h) stands this frame: where its feet are on the map (walkfeet.h), how long ago its gun
	 * fired and how its barrels turn. Render-only memory like _Walkers, by unit number and checked against the unit;
	 * a unit not drawn for some two seconds of play starts over, so a number used again never takes another unit's state.
	 * A pause, however long, keeps it.
	 */
	struct MeshWalkState
	{
		UnitClass const * Owner = nullptr;
		GpuMeshPose::TwoFeet Feet;
		GpuMeshPose::WalkClock Legs;
		double SinceShot = 1.0e6;	// Milliseconds since the gun fired.
		double SinceTick = 0.0;		// Milliseconds since the simulation last advanced.
		double StridePx = 0.0;
		int LastFrame = 0;
		int LastRearm = 0;
		unsigned Clock = 0;
		double Firing = 0.0;		// Milliseconds the firing frames have run, held after they end.
		double SinceFiring = 1.0e6;	// Milliseconds since they ended.
		float Spin = 0.0f;			// Turn of the barrel clusters, radians, and its speed a second.
		float SpinSpeed = 0.0f;
		float AimPitch = 0.0f;		// Smoothed line-of-sight gun pitch for direct-fire walkers (RIG_WOLVERINE), radians.
		bool WasRecoiling = false;
	};

	std::unordered_map<int, MeshWalkState> _MeshWalks;

	constexpr double LEPTON_TO_MESH = 33.9411255 / 256.0;	// A cell's side is 48 / sqrt(2) mesh units.

	// idle_walk and idle_phase: an idle animation steps in place (IdleAnim::DrawPose). aloft: a Carryall or a cliff leap has it in the air, or it sinks.
	MeshWalkState const & Mesh_Walk(UnitClass const & unit, char const * model, float yaw, int gait, bool idle_walk, float idle_phase, bool aloft)
	{
		if (_MeshWalks.size() > 2048) {
			_MeshWalks.clear();
		}
		MeshWalkState & state = _MeshWalks[unit.ID];
		unsigned const clock = Spawner_Render_Clock_Ms();
		if (state.Owner == &unit && clock == state.Clock) {
			return(state);
		}

		int const cycle = std::max(int(unit.Class->WalkFrames), 1);
		Coord drawn = unit.Center_Coord();
		RenderInterp::Lerp(&unit, drawn);
		int const rearm = unit.Arm;
		double const dt = double(clock - state.Clock);		// Unsigned: right across the clock's wrap.
		GpuMeshPose::WalkMotion motion;
		RenderInterp::Stride_Motion(&unit, motion);

		bool const fresh = state.Owner != &unit || Frame < state.LastFrame || Frame - state.LastFrame > 2 * TICKS_PER_SECOND;
		if (fresh) {
			state = MeshWalkState();
			state.Owner = &unit;
			state.Feet.Phase = double(ReverseMove::Walk_Frame(unit.TotalFramesWalked, cycle)) / double(cycle);
			state.LastFrame = Frame;
			state.LastRearm = rearm;
			state.WasRecoiling = unit.IsInRecoilState;
			// Coming into view it may be in the middle of its walk; made of a deployed machine a moment ago it stands, whatever its orders are.
			if (Vehicle3D::Packed_Up(unit, model)) {
				motion = GpuMeshPose::WalkMotion();
			}
		}
		state.Clock = clock;

		/*
		 * Ground covered by one cycle: the step the stride tracker has measured for the type, else what the walk counter
		 * makes of the type's own speed (one step every WalkRate ticks). The legs plant no longer a stride than the model's
		 * gait has: the feet step faster instead (GpuMeshPose::Biped_Gear).
		 */
		double step = 0.0;
		auto const known = _WalkerSteps.find(unit.Class->HeapID);
		if (known != _WalkerSteps.end()) {
			step = known->second;
		}
		if (step < FrameSmooth::MIN_STEP_LENGTH) {
			step = std::max(double(int(unit.Class->MaxSpeed)) * double(std::max(int(unit.Class->WalkRate), 1)), FrameSmooth::MIN_STEP_LENGTH);
		}
		float const (* const pivots)[3] = GpuMesh_Pivots(model);
		if (pivots == nullptr) {
			return(state);
		}
		GpuMeshPose::WalkGear const gear = GpuMeshPose::Biped_Gear(pivots, GpuMeshPose::Gait_Style(gait), step * double(cycle) * LEPTON_TO_MESH);
		if (std::fabs(gear.Stride - state.StridePx) > 0.05 * state.StridePx) {
			static double logged = 0.0;
			if (std::fabs(gear.Stride - logged) > 0.02 * gear.Stride) {
				logged = gear.Stride;
				DebugString("[GPUMESH] %s stride: step %.2f leptons (%s), %d steps, %.2f mesh units a cycle\n", unit.Class->Name(), step,
					known != _WalkerSteps.end() ? "measured" : "nominal", cycle, gear.Stride);
			}
		}
		state.StridePx = gear.Stride;

		// A paused game holds the picture: no easing while no tick has run for a while.
		state.SinceTick = (Frame != state.LastFrame) ? 0.0 : state.SinceTick + dt;
		state.LastFrame = Frame;
		double const ease_dt = (state.SinceTick > 250.0) ? 0.0 : std::min(dt, 100.0);

		bool const in_tube = unit.CurrentTube >= 0;
		if (in_tube && ((unit.Locomotion != NULL && unit.Locomotion->Is_Moving()) || motion.March > 0.01)) {
			motion.Under = true;
		}
		motion.IdleWalk = idle_walk && !motion.Under && !aloft && !in_tube;
		motion.IdlePhase = double(idle_phase);
		bool const on_bridge = unit.IsOnBridge;
		double const stands = in_tube ? double(drawn.Z) : (double(drawn.Z) + HullGround::Lift(unit, drawn));
		state.Feet.Advance(gear, motion, double(drawn.X) * LEPTON_TO_MESH, -double(drawn.Y) * LEPTON_TO_MESH, stands * LEPTON_TO_MESH, double(yaw),
			state.Legs.Step(clock, RenderInterp::Game_Seconds()), aloft,
			[on_bridge, stands, in_tube](double x, double y) { return(in_tube ? (stands * LEPTON_TO_MESH) : Vehicle3D::Foot_Height(on_bridge, x, y, stands)); });

		/*
		 * The sprite's gun stands back for the one tick after a shot. The mesh runs its barrel back and home and tips its hull
		 * from that moment (GpuMeshPose::Recoil_Curve, Kick_Curve). Where several ticks pass between two pictures the flag can
		 * be missed; the rearm timer starting over tells.
		 */
		bool const fired = (unit.IsInRecoilState && !state.WasRecoiling) || (!unit.IsInRecoilState && !state.WasRecoiling && rearm > state.LastRearm);
		state.WasRecoiling = unit.IsInRecoilState;
		state.LastRearm = rearm;
		state.SinceShot = fired ? 0.0 : state.SinceShot + ease_dt;

		// The firing frames of a sprite that has them (SMECH) also turn its barrels and shake its guns.
		if (unit.FiringSyncDelay >= 0 && unit.Class->FiringFrames > 0) {
			state.Firing = (state.SinceFiring > 0.0) ? 0.0 : state.Firing + ease_dt;
			state.SinceFiring = 0.0;
		} else {
			state.SinceFiring += ease_dt;
		}
		state.Spin = std::remainder(state.Spin + GpuMeshPose::Run_Spin(state.SpinSpeed, state.SinceFiring == 0.0, ease_dt), 2.0f * GpuMeshPose::PI_F);

		// Direct-fire walkers carry their guns level when idle/marching and ease onto geometric line-of-sight pitch when targeting.
		float want_aim = 0.0f;
		if (unit.TarCom != NULL && unit.StunDuration <= 0) {
			bool const arcing = unit.PrimaryWeapon != NULL && unit.PrimaryWeapon->Bullet != NULL
				&& !unit.PrimaryWeapon->Bullet->IsInvisible && unit.PrimaryWeapon->Bullet->IsArcing;
			if (arcing) {
				want_aim = std::clamp(Shown_Barrel_Pitch(unit), -GpuMeshPose::WOLVERINE_ARM_SWING, GpuMeshPose::WOLVERINE_ELEVATION);
			} else {
				Coord const way = unit.TarCom->Center_Coord() - drawn;
				want_aim = GpuMeshPose::Wolverine_Target_Pitch(true, float(way.X), float(way.Y), float(way.Z), float(CELL_LEPTON_W));
			}
		}
		if (fresh) {
			state.AimPitch = want_aim;
		} else if (ease_dt > 0.0) {
			constexpr double AIM_EASE_MS = 150.0;
			state.AimPitch += (want_aim - state.AimPitch) * float(1.0 - std::exp(-ease_dt / AIM_EASE_MS));
		}
		return(state);
	}
}


void UnitClass::Forget_Draw_State(int id)
{
	_MeshWalks.erase(id);
	_Walkers.erase(id);
	_WheelRolls.erase(id);
}


void UnitClass::Clear_Draw_State(void)
{
	_MeshWalks.clear();
	_Walkers.clear();
	_WheelRolls.clear();
}


/// <summary>
/// The elevation a sprite-bodied unit's voxel barrel is drawn at (Unit_Draw_Shape); Fire_Coord
/// follows the same barrel. A gun whose shot is invisible raises its barrel only a third as far.
/// </summary>
DirType UnitClass::Sprite_Barrel_Pitch(void) const
{
	FacingClass face = BarrelPitch;
	if (PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && PrimaryWeapon->Bullet->IsInvisible) {
		Dir256 dir256 = face.Current().As_Dir256();
		if (dir256 > DIR_E && dir256 <= DIR_S) {
			dir256 = (Dir256)((dir256 - DIR_E) / 3 + DIR_E);
		} else {
			dir256 = (Dir256)((DIR_E - dir256) / 3 + DIR_E);
		}
		face.Set(dir256);
	}
	return(face.Current());
}


ShapeSet const * UnitClass::Creature_Shape(int & shapenum) const
{
	ShapeSet const * shapefile = (ShapeSet const *)Get_Image_Data();
	if (VisceroidsAsSnoBees && !Class->IsJellyfish) {
		if (Class->IsSmallVisceroid) {
			shapefile = (ShapeSet const *)UnitTypeClass::SmallVisceroidShapes;
		} else {
			shapefile = (ShapeSet const *)UnitTypeClass::LargeVisceroidShapes;
		}
		shapenum = PrimaryFacing.Current().As_Dir8();
		switch (shapenum) {
			case FACING_N:
			case FACING_NE:
				shapenum = 2;
				break;
			case FACING_SE:
				shapenum = 4;
				break;
			case FACING_S:
			case FACING_SW:
				shapenum = 6;
				break;
			case FACING_NW:
				shapenum = 0;
				break;
			default:
				break;
		}
		shapenum += (((unsigned int)(Frame + (Fetch_ID() >> 1)) >> 3) & 1);
		return(shapefile);
	}
	shapenum = Fetch_Stage();
	if (!Class->IsJellyfish && shapenum >= 90) {
		shapenum -= 90;
		shapefile = (ShapeSet const *)Class->AltImageData;
	}
	return(shapefile);
}


bool UnitClass::Is_Creature_Pictured(void) const
{
	if (!WildLight::Is_Original(*this)) {
		return(false);
	}
	int shapenum = 0;
	ShapeSet const * const shapefile = Creature_Shape(shapenum);
	return(Tc32_Will_Draw(Object_Converter(), shapefile, shapenum, false));
}


bool UnitClass::Shows_Own_Flame(void) const
{
	return(GpuSprite_Skip_Cpu && GpuTerrain_True_Colour_Frame() && Cloak == UNCLOAKED && !IsSinking && CurrentTube < 0 && GpuMesh_Has_Flames(Class->Graphic_Name()));
}


/// <summary>
/// Draws this unit from its shape artwork.
/// This routine handles the unit types that are drawn from shapes rather than voxels --
/// visceroids, jellyfish, limpet drones and the sprite based vehicles. A turreted vehicle
/// is composed on the scratch surface first so that its turret and voxel barrel can be
/// layered in the right order, then blitted to the destination in one piece.
/// </summary>
/// <param name="xdrawpoint">The pixel position to center the unit's artwork upon.</param>
/// <param name="xcliprect">The clipping rectangle to draw within.</param>
/// <param name="brightness">The lighting level to draw the unit at.</param>
void UnitClass::Unit_Draw_Shape(Point2D xdrawpoint, Rect xcliprect, int brightness) const
{
	VoxelDataStruct * voxl;
	int shapenum;                // Working shape number.
	ShapeSet const * shapefile;  // Working shape file pointer.

	/*
	**	Verify the legality of the unit class.
	*/
	shapefile = (ShapeSet const *)Get_Image_Data();
	bool barrel_above_turret = true;

	// Idle animation (idleanim.h), render-only: slide, turret turn and walk frame; lift only where the shadow is drawn apart.
	IdleAnim::DrawPose const idle = Class->HabitatTerms.IsLocked ? IdleAnim::DrawPose() : IdleAnim::Pose_For(*this);
	xdrawpoint += Point2D(idle.SlideX, idle.SlideY);
	DirType const turret_dir(SecondaryFacing.Current().As_Int() + idle.TurretFacing);
	struct OutlineEnd { ~OutlineEnd(void) { GpuSprite_Set_Outline_Only(false); } } const outline_end;
	bool const in_tube = CurrentTube >= 0;
	bool drew_model = false;

	if (Class->IsSmallVisceroid || Class->IsLargeVisceroid) {
		if (Creature3D::Draw(*this, xdrawpoint, xcliprect, brightness)) {
			if (!GpuSprite_Hidden_Outline_Open() || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
				return;
			}
			GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
		} else if (in_tube && GpuSprite_Hidden_Outline_Open()) {
			GpuSprite_Set_Outline_Only(true, GPU_OUTLINE_ONLY_TUNNEL);
		}
		shapefile = Creature_Shape(shapenum);
		Draw_Object(shapefile, shapenum, xdrawpoint, xcliprect, DIR_N, 256, 0, ZGRAD_90DEG, false, brightness);
		return;
	}

	if (Class->IsJellyfish || Class->IsLimpetDrone) {
		if (Class->IsLimpetDrone
			? Vehicle3D::Draw_Limpet(*this, xdrawpoint, xcliprect, brightness)
			: Creature3D::Draw(*this, xdrawpoint, xcliprect, brightness)) {
			if (!GpuSprite_Hidden_Outline_Open() || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
				return;
			}
			GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
		} else if (in_tube && GpuSprite_Hidden_Outline_Open()) {
			GpuSprite_Set_Outline_Only(true, GPU_OUTLINE_ONLY_TUNNEL);
		}
		int zoff = 0;
		if (Class->IsJellyfish) {
			zoff = -TacticalMap->Z_Lepton_To_Pixel(PositionCoord.Z);
		}
		Draw_Object(shapefile, Fetch_Stage(), xdrawpoint, xcliprect, DIR_N, 256, zoff, ZGRAD_90DEG, false, brightness);
		return;
	}

	if (Class->HabitatTerms.IsLocked && Creature3D::Draw(*this, xdrawpoint, xcliprect, brightness)) {
		if (!GpuSprite_Hidden_Outline_Open() || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
			return;
		}
		GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
		drew_model = true;
	}

	// A vehicle without a picture has nothing to draw.
	if (shapefile == NULL) {
		return;
	}

	if (Class->Facings == FACING_COUNT) {
		shapenum = Facing_Add(PrimaryFacing.Current().Round_To_8(), FACING_45);
	} else {
		shapenum = 0;
	}

	bool const smooth_walk = Options.SmoothStructureAnims && Class->WalkFrames > 1;
	int const leap_frame = LeapFX::Sprite_Walk_Frame(*this, Class->WalkFrames);
	if (Class->HabitatTerms.IsLocked && (DeathCounter >= 0 || HideDepth > 0 || FiringSyncDelay >= 0 || !Locomotion->Is_Moving())) {
		if (smooth_walk) {
			Walker_Draw_Frame(*this, false, 0);
		}
		shapenum = Wild_Shape(shapenum);
	} else if (leap_frame != -1) {
		// A leaper pushes off with its legs out and gathers them to land (leapfx.h).
		if (smooth_walk) {
			Walker_Draw_Frame(*this, false, 0);
		}
		if (leap_frame >= 0) {
			shapenum = Class->StartWalkFrame + shapenum * Class->WalkFrames + leap_frame;
		} else if (Class->StandingFrames == 0) {
			shapenum = Class->StartWalkFrame + shapenum * Class->WalkFrames;
		} else {
			shapenum = Class->StartStandFrame + shapenum * Class->StandingFrames;
		}
	} else if (Locomotion->Is_Moving() || (Class->WalkFrames > 1 && PrimaryFacing.Is_Rotating())) {
		int walk = ReverseMove::Walk_Frame(TotalFramesWalked, Class->WalkFrames);
		if (smooth_walk) {
			walk = Walker_Draw_Frame(*this, true, walk);
		}
		shapenum = Class->StartWalkFrame + shapenum * Class->WalkFrames + walk;
	} else {
		if (smooth_walk) {
			Walker_Draw_Frame(*this, false, std::max(idle.Walk_Frame(Class->WalkFrames), 0));
		}
		if (FiringSyncDelay >= 0) {
			shapenum = Class->StartFiringFrame + FiringSyncDelay / 2 + shapenum * Class->FiringFrames;
		} else {
			if (DeathCounter >= 0) {
				int deathframe = DeathCounter / Class->DeathFrameRate;
				int StartDeathFrame = Class->StartDeathFrame;
				int lastframe = Class->DeathFrames - 1;
				if (deathframe >= lastframe) {
					deathframe = lastframe;
				}
				shapenum = deathframe + StartDeathFrame;
			} else if (Class->IdleRate > 0) {
				int const custom_idle = UnitIdle::Select_Frame(
					Class->StartIdleFrame, Class->IdleFrames,
					Class->StartWalkFrame, Class->WalkFrames,
					shapenum, IdleFrameCounter, shapefile->Get_Count());
				if (custom_idle >= 0) {
					shapenum = custom_idle;
				} else if (Class->StandingFrames == 0) {
					shapenum = Class->StartWalkFrame + shapenum * Class->WalkFrames;
				} else {
					shapenum = Class->StartStandFrame + shapenum * Class->StandingFrames;
				}
			} else if (IsOccupyingCell) {
				int const idle_frame = idle.Walk_Frame(Class->WalkFrames);
				if (idle_frame >= 0) {
					shapenum = Class->StartWalkFrame + shapenum * Class->WalkFrames + idle_frame;
				} else if (Class->StandingFrames == 0) {
					shapenum = Class->StartWalkFrame + shapenum * Class->WalkFrames;
				} else {
					shapenum = Class->StartStandFrame + shapenum * Class->StandingFrames;
				}
			}
		}
	}

	/*
	 * The Cyborg Reaper's 3D model (vehicle3d.h, HD\Vehicles\REAPER.TSM) under the same terms as the walkers' below: four feet
	 * that stand on their places of the map. Destroyed, it stays the model for as long as its count runs, and goes down on them.
	 */
	if (char const * const reaper = Vehicle3D::Look(*this, Class->Graphic_Name());
		Vehicle3D::Takes_Over(*this, reaper) && Vehicle3D::Is_Reaper(reaper)) {

		VoxelFacing::Scope smooth_facing(this);
		LeapFXMath::Legs const legs = LeapFX::Legs_Of(*this);
		bool const loaded = IsInTransport && IsInLimbo;

		Vehicle3D::Placement place;
		place.Model = reaper;
		place.DrawPoint = xdrawpoint;
		place.Clip = xcliprect;
		place.Brightness = brightness;
		// Upright on a slope as the sprite is, so not by the locomotor's Draw_Matrix.
		int body_key = -1;
		place.Hull = Matrix3D(true);
		place.Hull.Rotate_Z(float(VoxelFacing::Apply(this, false, PrimaryFacing.Current(), &body_key)));

		// Under a Carryall, or on its way down from one or into water, it holds its legs still.
		place.Carried = loaded || IsSinking || (HeightAGL > LEVEL_LEPTON_H / 4 && !legs.Flies && legs.Air <= 0.0f);
		place.Crouch = legs.Crouch;
		place.Air = legs.Air;
		place.Leap = legs.Leap;
		place.Leaps = legs.Flies;
		place.IdleWalk = idle.Walk && !Locomotion->Is_Moving();
		place.IdlePhase = idle.WalkPhase;
		place.Slide = Point2D(idle.SlideX, idle.SlideY);
		if (DeathCounter >= 0) {
			place.Dying = (float(DeathCounter) + RenderInterp::Alpha()) / float(TICKS_PER_SECOND);
		}

		int shadow_key = -1;
		place.Shadow = in_tube ? Matrix3D(true) : Locomotion->Shadow_Matrix(&shadow_key);
		if (!in_tube) {
			HullGround::Under_Legs(*this, place.Shadow);
		}
		place.CastShadow = !in_tube && !loaded && !IsSinking;
		place.ShadowPoint = xdrawpoint + Point2D(Locomotion->Shadow_Point());
		place.ShadowLaid = !in_tube && Shadow_Below(*this, place.ShadowPoint, place.ShadowRestX, place.ShadowRestY);
		place.ShadowZAdjust = Get_Z_Adjust();

		bool drawn;
		{
			SinkingLine const sinking(*this);
			drawn = Vehicle3D::Draw(*this, place);
		}
		if (drawn) {
			if (!GpuSprite_Hidden_Outline_Open() || IsSinking || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
				return;
			}
			// Something may cover it: the sprite goes on to be recorded, only for the outline of what is covered.
			GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
			drew_model = true;
		}
	}

	/*
	 * Core Defender 3D model (HD\Vehicles\DEFENDER.TSM) and Hunter-Seeker (GGHUNT.TSM).
	 */
	if (Class->IsCoreDefender && DeathCounter < 0) {
		char const * const def_name = Vehicle3D::Look(*this, Class->Graphic_Name());
		if (Vehicle3D::Takes_Over(*this, def_name) && Vehicle3D::Is_Defender(def_name)) {
			VoxelFacing::Scope smooth_facing(this);
			Vehicle3D::Placement place;
			place.Model = def_name;
			place.DrawPoint = xdrawpoint;
			place.Clip = xcliprect;
			place.Brightness = brightness;
			int body_key = -1;
			place.Hull = Matrix3D(true);
			place.Hull.Rotate_Z(float(VoxelFacing::Apply(this, false, PrimaryFacing.Current(), &body_key)));
			place.Carried = (IsInTransport && IsInLimbo) || IsSinking;
			place.IdleWalk = !in_tube && idle.Walk && !Locomotion->Is_Moving();
			place.IdlePhase = idle.WalkPhase;
			place.Slide = in_tube ? Point2D(0, 0) : Point2D(idle.SlideX, idle.SlideY);
			place.CastShadow = !in_tube && !place.Carried;
			place.ShadowPoint = xdrawpoint + Point2D(Locomotion->Shadow_Point());
			place.ShadowLaid = !in_tube && Shadow_Below(*this, place.ShadowPoint, place.ShadowRestX, place.ShadowRestY);
			place.ShadowZAdjust = Get_Z_Adjust();
			int shadow_key = -1;
			place.Shadow = in_tube ? Matrix3D(true) : Locomotion->Shadow_Matrix(&shadow_key);
			if (!in_tube) {
				HullGround::Under_Legs(*this, place.Shadow);
			}
			bool drawn;
			{
				SinkingLine const sinking(*this);
				drawn = Vehicle3D::Draw(*this, place);
			}
			if (drawn) {
				if (!GpuSprite_Hidden_Outline_Open() || IsSinking || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
					return;
				}
				GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
				drew_model = true;
			}
		}
	}
	if (Class->IsHunterSeeker && DeathCounter < 0 && Vehicle3D::Draw_Hunter_Seeker(*this, xdrawpoint, xcliprect, brightness)) {
		if (!GpuSprite_Hidden_Outline_Open() || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
			return;
		}
		GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
		drew_model = true;
	}

	/*
	 * Real-time GPU 3D vehicle mesh override (gpumesh.h): when a cooked .TSM sidecar of a known rig exists
	 * (HD\Vehicles\MMCH.TSM for the Titan, SMECH.TSM for the Wolverine, JUGGER.TSM for the Juggernaut), draw the
	 * articulated 3D mesh directly on the GPU with smooth 16-bit turning, distance-synced walk kinematics, turret yaw,
	 * barrel pitch, recoil, muzzle flames, per-pixel depth, material G-buffer normals, and native-resolution zoom detail.
	 * Hidden units, move preview ghosts and CPU snapshot frames stay on the SHP path.
	 */
	if (GpuSprite_Skip_Cpu
		&& Visual_Character() != VISUAL_HIDDEN
		&& HiddenOutlineLogic::Allows_Tunnel_3D(in_tube, GpuSprite_Hidden_Outline_Open())
		&& DeathCounter < 0
		&& GpuMeshPose::Is_Walker(GpuMesh_Rig(Vehicle3D::Look(*this, Class->Graphic_Name())))) {

		VoxelFacing::Scope smooth_facing(this);
		char const * const model = Vehicle3D::Look(*this, Class->Graphic_Name());
		int fkey = -1;
		float const body_yaw = float(VoxelFacing::Apply(this, false, PrimaryFacing.Current(), &fkey));
		// Only a turret has a heading of its own; the gun house of a unit without one points where the body does.
		float const tur_rel = !Class->IsTurretEquipped ? 0.0f : float(VoxelFacing::Turret_Relative(this)) + idle.TurretYaw
			- float(idle.TurretFacing) * (2.0f * GpuMeshPose::PI_F / 65536.0f);
		GpuMeshPose::RigKind const rig = GpuMesh_Rig(model);
		int const gait = GpuMeshPose::Rig_Gait(rig, Options.Vehicle3DGait);

		GpuMeshInstance inst;
		std::strncpy(inst.Name, model, sizeof(inst.Name) - 1);

		inst.Pose.BodyYawRad = body_yaw;
		inst.Pose.TurretRelRad = tur_rel;
		// The Juggernaut carries its guns level; the Wolverine aims smoothly via Mesh_Walk below.
		inst.Pose.BarrelPitchRad = 0.0f;
		if (rig == GpuMeshPose::RIG_TITAN) {
			// A gun whose shot is invisible rises a third as far (Sprite_Barrel_Pitch).
			bool const unseen = PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && PrimaryWeapon->Bullet->IsInvisible;
			inst.Pose.BarrelPitchRad = Shown_Barrel_Pitch(*this) / (unseen ? 3.0f : 1.0f) + idle.GunPitch;
		}
		inst.Pose.BodyPitchRad = in_tube ? 0.0f : idle.Pitch;
		inst.Pose.BodyRollRad = in_tube ? 0.0f : idle.Roll;
		inst.Pose.IdleLiftPx = in_tube ? 0.0f : float(idle.Lift);
		VehicleAttitude::Pose vpose{};
		if (!in_tube && VehicleAttitude::Compute_Pose(*this, vpose)) {
			inst.Pose.BodyPitchRad += vpose.PitchRad;
			inst.Pose.BodyRollRad += vpose.RollRad;
			inst.Pose.IdleLiftPx += vpose.HeaveVox;
		}

		// A cliff leap (leapfx.h): the body's pitch, roll and bounce, bent legs before and after, still legs.
		bool const leaping = !in_tube && leap_frame != -1;
		IdleAnim::DrawPose leap;
		if (!in_tube) {
			LeapFX::Pose(*this, leap);
			inst.Pose.BodyPitchRad += leap.Pitch;
			inst.Pose.BodyRollRad += leap.Roll;
			inst.Pose.IdleLiftPx += float(leap.Lift);
			inst.Pose.Crouch = 2.0f * std::max(1.0f - LeapFX::Sprite_Height(*this), 0.0f);	// The legs are about half its height.
		}

		// Under a Carryall it hangs with still legs, behind the carrier in every pixel, and the ground has the carrier's shadow alone.
		bool const carried = IsInTransport && IsInLimbo;
		Point2D below;
		float below_x = 0.0f;
		float below_y = 0.0f;
		if (!in_tube && !carried && Shadow_Below(*this, below, below_x, below_y)) {
			inst.ShadowDrop = float(below.Y - xdrawpoint.Y) + below_y - RenderInterp::DrawRestY;
		}
		bool const aloft = carried || (leaping && HeightAGL > 0);
		MeshWalkState const & walk = Mesh_Walk(*this, model, body_yaw, gait, !in_tube && idle.Walk, idle.WalkPhase, aloft || IsSinking);
		walk.Feet.Pose(inst.Pose, (rig == GpuMeshPose::RIG_TITAN || rig == GpuMeshPose::RIG_WOLVERINE) ? &GpuMeshPose::Gait_Style(gait) : nullptr);
		if (!aloft) {
			// The feet stand on the map; an idle animation slides the body over them.
			Coord drawn = Center_Coord();
			RenderInterp::Lerp(this, drawn);
			float shift_x, shift_y;
			Vehicle3D::Foot_Shift(drawn, body_yaw, in_tube ? Point2D(0, 0) : Point2D(idle.SlideX, idle.SlideY), RenderInterp::DrawRestX, RenderInterp::DrawRestY, shift_x, shift_y);
			for (GpuMeshPose::HeldFoot & foot : inst.Pose.Feet) {
				foot.X += shift_x;
				foot.Y += shift_y;
			}
		}
		inst.Pose.StridePx = float(walk.StridePx);
		inst.Pose.GaitStyle = gait;
		inst.Pose.Recoil = GpuMeshPose::Recoil_Curve(walk.SinceShot);
		inst.Pose.Kick = GpuMeshPose::Kick_Curve(walk.SinceShot);
		if (rig == GpuMeshPose::RIG_WOLVERINE) {
			inst.Pose.BarrelPitchRad = walk.AimPitch;
			if (!in_tube) {
				// The flames of the sprite's own firing frames (above): StartFiringFrame + FiringSyncDelay / 2.
				int const flame = (FiringSyncDelay >= 0 && Class->FiringFrames > 0) ? GpuMeshPose::Flash_Shape(FiringSyncDelay / 2) : -1;
				inst.Pose.Flash = (flame >= 0) ? 1.0f : 0.0f;
				inst.Pose.FlashTurnRad = (flame == 1) ? 0.5f * GpuMeshPose::PI_F : 0.0f;
				if (flame >= 0) {
					// A frame of the burst lasts two ticks, counted down.
					float const tick = std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
					inst.FlameAge = 0.5f * (float(1 - (FiringSyncDelay & 1)) + tick) * 0.98f;
					inst.FlameSeed = float((unsigned(ID) * 2654435761u ^ unsigned(Frame + FiringSyncDelay - flame) * 40503u) >> 8 & 0xFFFFu) / 65536.0f;
				}
			}
			inst.Pose.SpinRad = walk.Spin;
			inst.Pose.Shake = in_tube ? 0.0f : GpuMeshPose::Fire_Shake(walk.Firing, walk.SinceFiring);
		}

		inst.DrawX = float(xdrawpoint.X) + RenderInterp::DrawRestX;
		inst.DrawY = float(xdrawpoint.Y) + RenderInterp::DrawRestY;
		Set_Mesh_Clip(inst, xcliprect);
		inst.ZAdjust = Get_Z_Adjust() + (in_tube ? GPU_OUTLINE_ONLY_TUNNEL : 0);
		if (!in_tube && IsSinking) {
			HullGround::Cut_At_Water(*this, inst);
		}
		if (!in_tube) {
			Vehicle3D::Stack(*this, inst);
		}
		inst.SteppedDepthKey = float(0x8000 - xdrawpoint.Y + inst.ZAdjust);

		Vehicle3D::Set_Light(*this, Apparent_Brightness(brightness), inst);
		bool const walker_ghost = GpuSprite_Ghost_Open();
		inst.Ghost = walker_ghost;
		if (!walker_ghost) {
			StealthEngineClass::Model_Look(*this, inst);
		}
		// The sprite's shadow goes with the second step of the fade (Draw_Object); below, that of one with a turret stays.
		inst.CastShadow = !walker_ghost && !in_tube && !carried && !IsSinking && (Class->IsTurretEquipped || inst.Share > 0.7f);
		if (inst.CastShadow) {
			Coord walker_at = Render_Coord();
			RenderInterp::Lerp(this, walker_at);
			Vehicle3D::Stand_On(walker_at, IsOnBridge, inst);
		}
		if (in_tube) {
			inst.RevealOnly = true;
			inst.RevealAlways = true;
			inst.Card = false;
			inst.CardDug = false;
		}

		if (!walker_ghost && !in_tube && !aloft) {
			HullGround::Lay_Shadow(*this, inst);
		}
		GpuMeshShown shown;
		bool drawn;
		{
			SinkingLine const sinking(*this);
			drawn = GpuMesh_Add_Instance(inst, walker_ghost ? nullptr : &shown);
		}
		if (drawn) {
			if (walker_ghost) {
				return;
			}
			if (!in_tube) {
				Vehicle3D::Note_Walker(*this, inst, shown);
				Action_Spot_Note(*this, inst);
				for (int leg = 0; leg < 2 && !aloft; ++leg) {
					int const node = leg ? GpuMeshPose::TN_FOOT_R : GpuMeshPose::TN_FOOT_L;
					if (node >= shown.NodeCount) continue;
					auto const & ankle = shown.Nodes[node];
					MechPrint::Observe(*this, leg, !walk.Feet.Feet[leg].Down, ankle.M[3], ankle.M[7]);
				}
			}
			if (!GpuSprite_Hidden_Outline_Open() || IsSinking || (GpuSprite_Baked_Mesh_Reveal() && GpuSprite_Mesh_Took_Outline())) {
				return;
			}
			// Something may cover it: the sprite goes on to be recorded, only for the outline of what is covered.
			GpuSprite_Set_Outline_Only(true, HiddenOutlineLogic::Outline_Key_Bias(in_tube));
			drew_model = true;
		}
	}
	if (!drew_model && in_tube && GpuSprite_Hidden_Outline_Open()) {
		GpuSprite_Set_Outline_Only(true, GPU_OUTLINE_ONLY_TUNNEL);
	}

	/*
	**	If there is a turret, then it must be rendered as well. This may include
	**	firing animation if required.
	*/
	if (Class->IsTurretEquipped) {

		Point2D drawpoint = xdrawpoint;
		if (IsInTransport && IsInLimbo) {
			drawpoint.Y -= 14;
		}

		/*
		**	Actually perform the draw. Overlay an optional shimmer effect as necessary.
		*/
		Draw_Shape(*LogicalSurface, *NormalDrawer, shapefile, shapenum + shapefile->Get_Count() / 2, drawpoint, xcliprect, ShapeFlags_Type(SHAPE_DARKEN | SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD), NULL, Get_Z_Adjust() - 2);

		Surface * old_surface = LogicalSurface;
		LogicalSurface = EightBitSurface;
		Point2D pt = Point2D(80,80);

		Matrix3D nmtx;
		Rect srect = LogicalSurface->Get_Rect();
		IsCompositingToEightBitSurface = true;
		UnitCompositeDirtyRect = RECT_NONE;

		voxl = &Class->AuxVoxel2;
		if (voxl->VoxLib != NULL && voxl->MotLib != NULL) {
			int key = -1;
			Matrix3D mtx = Locomotion->Draw_Matrix(&key);
			mtx.Translate_X(Class->TurretOffset / 8);
			double sec = turret_dir.As_Radian32();
			double pri = PrimaryFacing.Current().As_Radian32();
			mtx.Rotate_Z(sec - pri);

			/*
			 * A recoiling turret moves "backward".
			 */
			if (IsInRecoilState) {
				mtx.Translate_X(-2);
			}

			nmtx = mtx;

			Vector3 trans = mtx.Get_Translation();
			nmtx.Translate(-trans);

			Vector3 flh = Vector3(Get_Class_Weapon_Data()->FireFLH.X / -8, 0, Get_Class_Weapon_Data()->FireFLH.Z / -8);
			nmtx.Translate(-flh);

			DirType facing = Sprite_Barrel_Pitch();
			nmtx.Rotate_Y(-facing.As_Radian32());
			nmtx.Translate(flh);
			nmtx.Translate(trans);
			if (turret_dir.As_Dir4() > 0) {
				DirType dir = turret_dir;
				barrel_above_turret = true;
				if (dir.As_Dir4() >= 3) {
					barrel_above_turret = false;
				}
			} else {
				barrel_above_turret = false;
			}
		}

		/// Draw the main shape
		Draw_Object(shapefile, shapenum, pt, srect, DIR_N, 256, 0, ZGRAD_GROUND, 0, brightness, NULL, 0, Point2D(0, 0), ShapeFlags_Type(SHAPE_ALPHA|SHAPE_ZGRAD));

		/*
		 * The the voxel barrel below the turret at certain angles
		 */
		voxl = &Class->AuxVoxel2;
		if (voxl->VoxLib != NULL && voxl->MotLib != NULL && !barrel_above_turret) {
			Draw_Voxel(Class->AuxVoxel2, 0, -1, 0, srect, pt, Get_Isometric_View_Matrix() * nmtx, brightness, ShapeFlags_Type(SHAPE_ZGRAD|SHAPE_ALPHA));
		}

		Dir32 d = turret_dir.As_Dir32();
		Draw_Object(shapefile, ((d + 4) % 32U) + 8 * Class->WalkFrames, pt, srect, DIR_N, 256, 0, ZGRAD_GROUND, false, brightness, NULL, 0, Point2D(0, 0), ShapeFlags_Type(SHAPE_NOTRANS|SHAPE_ALPHA|SHAPE_ZGRAD));

		/*
		 * The the voxel barrel above the turret at other angles
		 */
		voxl = &Class->AuxVoxel2;
		if (voxl->VoxLib != NULL && voxl->MotLib != NULL && barrel_above_turret) {
			Draw_Voxel(Class->AuxVoxel2, 0, -1, 0, srect, pt, Get_Isometric_View_Matrix() * nmtx, brightness, ShapeFlags_Type(SHAPE_NOTRANS|SHAPE_ZGRAD|SHAPE_ALPHA));
		}

		int apparent_brightness = Apparent_Brightness(brightness);
		Unit_Blit_Voxel(*old_surface, xdrawpoint - Point2D(0, idle.Lift), xcliprect, apparent_brightness);
		LogicalSurface->Fill_Rect(UnitCompositeDirtyRect, 0);
		LogicalSurface = old_surface;
		IsCompositingToEightBitSurface = false;

	} else {
		static int _zadj = 0;
		Draw_Object(shapefile, shapenum, xdrawpoint, xcliprect, DIR_N, 256, _zadj, Get_Z_Gradient(), 0, brightness, NULL, 0, Point2D(0, 0), SHAPE_NORMAL);
	}
}


bool UnitClass::Is_Hidden_Away(void) const
{
	return(HideDepth > 0 && HideDepth >= Class->HideFrames);
}


/// <summary>
/// The light on an animal that floats high above the ground: the mean of the cells round it, without the shadow of the
/// cliffs below. The light of a single cell would switch it between bright and dark as it drifts over a cliff.
/// </summary>
int UnitClass::Wild_Brightness(void) const
{
	int sum = 0;
	int count = 0;
	for (int y = -2; y <= 2; y++) {
		for (int x = -2; x <= 2; x++) {
			Cell const cell(PositionCell.X + x, PositionCell.Y + y);
			if (Map.In_Radar(cell)) {
				sum += Map[cell].Display_Object_Brightness();
				count++;
			}
		}
	}
	return(count > 0 ? sum / count : Map[PositionCell].Display_Object_Brightness());
}


int UnitClass::Wild_Shape(int facing) const
{
	UnitTypeClass const & type = *Class;
	if (DeathCounter >= 0 && type.DeathFrames > 0) {
		return(type.StartDeathFrame + std::min(DeathCounter / type.DeathFrameRate, type.DeathFrames - 1));
	}
	if (HideDepth > 0) {
		return(type.StartHideFrame + facing * type.HideFrames + WildFrames::Hide_Step(HideDepth, type.HideFrames));
	}
	if (FiringSyncDelay >= 0 && type.FiringFrames > 0) {
		return(type.StartFiringFrame + facing * type.FiringFrames + WildFrames::Fire_Step(FiringSyncDelay, type.FiringFrames));
	}
	if (type.StandingFrames <= 0) {
		return(type.StartWalkFrame + facing * type.WalkFrames);
	}
	return(type.StartStandFrame + facing * type.StandingFrames + WildFrames::Stand_Step((unsigned)Frame, (unsigned)Fetch_ID(), type.StandingFrames));
}


static bool Matching_Unloader(UnitClass const & truck, UnitTypeClass const & empty)
{
	UnitTypeClass const & field = *truck.Class;
	bool const has_empty_art = empty.IsVoxel
		? ((empty.Voxel.VoxLib != nullptr && empty.Voxel.MotLib != nullptr) || Vehicle3D::Has_Candidate(empty))
		: (empty.Get_Image_Data() != nullptr);
	if (!has_empty_art) {
		return false;
	}
	char const * full_model = Vehicle3D::Look(truck, field.Graphic_Name());
	char const * empty_model = Vehicle3D::Look(truck, empty.Graphic_Name());
	bool const mesh = Vehicle3D::Stands_In(truck, full_model);
	if (mesh != Vehicle3D::Stands_In(truck, empty_model)) {
		return false;
	}
	if (mesh && stricmp(empty.Graphic_Name(), "HORV") == 0) {
		return (stricmp(full_model, "HARV") == 0 && stricmp(empty_model, "HORV") == 0) ||
			(stricmp(full_model, "NHARV") == 0 && stricmp(empty_model, "NHORV") == 0);
	}
	// The global HORV is the bare chassis of HARV only. A mod can supply its own primary pair.
	bool const primary = Rule->HarvesterUnit.Count() > 0 && Rule->HarvesterUnit[0] == &field;
	return FoundryLogic::Body_Pair(stricmp(field.Graphic_Name(), "HARV") == 0,
		stricmp(empty.Graphic_Name(), "HORV") == 0, primary, field.IsVoxel && empty.IsVoxel);
}


/***********************************************************************************************
 * UnitClass::Draw_It -- Draws a unit object.                                                  *
 *                                                                                             *
 *    This routine is the one that actually draws a unit object. It displays the unit          *
 *    according to its current state flags and centered at the location specified.             *
 *                                                                                             *
 * INPUT:   x,y   -- The X and Y coordinate of where to draw the unit.                         *
 *                                                                                             *
 *          window   -- The clipping window to use.                                            *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/20/1994 JLB : Created.                                                                 *
 *   06/27/1994 JLB : Takes a window parameter.                                                *
 *   08/15/1994 JLB : Removed infantry support.                                                *
 *   01/07/1995 JLB : Harvester animation support.                                             *
 *   07/08/1995 JLB : Uses general purpose draw routine.                                       *
 *=============================================================================================*/
void UnitClass::Draw_It(Point2D const & point, Rect const & cliprect) const
{
	static ShapeSet const * harvesting_shape = (ShapeSet const *)MFCD::Retrieve("HARVESTR.SHP");

	Tc32WearerScope const wearer(Fetch_ID());
	Point2D adjusted_point = point;
	adjusted_point.Y -= IonBlastYDrawOffset;
	Point2D raw_point = adjusted_point;
	// Only when hung under a carrier (which draws it from limbo): units unloaded by some scripted transports keep the flag.
	if (IsInTransport && IsInLimbo) {
		adjusted_point.Y += 14;
	}

	Cell cell = PositionCell;

	/*
	**	If drawing of this unit is not explicitly prohibited, then proceed
	**	with the render process.
	*/
	if (Visual_Character(false, NULL) != VISUAL_HIDDEN) {

		int height = HeightAGL;
		if (CurrentTube == TUBE_NONE || GpuSprite_Hidden_Outline_Open()) {
			IPersistPtr persist = Locomotion;
			CLSID clsid = {};
			if (height > 0 && persist != NULL && SUCCEEDED(persist->GetClassID(&clsid)) && clsid == CLSID_BallisticLocomotion) {
				ShaderFX::Drop_Pod_Track(*this);
				ShapeSet const * podshape = (ShapeSet const *)MFCD::Retrieve_Or_Loose("VPOD.SHP");
				if (podshape == NULL) {
					podshape = (ShapeSet const *)MFCD::Retrieve("POD.SHP");
				}
				if (podshape != NULL) {
					int const count = std::max(1, podshape->Get_Count());
					int const frame = std::clamp(Locomotion->Drawing_Code(), 0, count - 1);
					Point2D spoint = adjusted_point + Point2D(Locomotion->Shadow_Point());
					float rest_x = 0.0f;
					float rest_y = 0.0f;
					Shadow_Below(*this, spoint, rest_x, rest_y);
					Draw_Shape(
						*LogicalSurface,
						*NormalDrawer,
						podshape,
						frame,
						spoint,
						cliprect,
						ShapeFlags_Type(SHAPE_ZGRAD | SHAPE_ALPHA | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_DARKEN),
						NULL,
						Get_Z_Adjust() - 2
					);
					// Descending pod writes depth in GPU world view so trailing plasma and smoke occlude behind the hull.
					Draw_Object(podshape, frame, adjusted_point, cliprect, DIR_N, 256, 0, ZGRAD_90DEG, GpuSprite_Active && GpuSprite_Skip_Cpu, NORMAL_LIGHT);
				}
				return;
			}
		}

		TacticalMap->Add_To_Selectables((ObjectClass *)this, adjusted_point);
		CellClass * cptr = &Map[Get_Coord()];

		int brightness = 0;
		bool const single_cell_rail_deck = cptr->Is_Overlay_Elevated_Rail() || NarrowHigh::Is_Rail_Deck(*cptr);
		int const deck_lepton_h = cptr->IsUnderBridge ? cptr->Bridge_Height_Leptons(Get_Coord()) : BRIDGE_LEPTON_HEIGHT;
		if (((!IsOnBridge && deck_lepton_h > 0 && height >= deck_lepton_h) || (IsOnBridge && height >= 0)) &&
			(cptr->IsUnderBridge && (single_cell_rail_deck ||
				(cptr->IsBridgeEastWest && cptr->Adjacent_Cell(FACING_N).IsUnderBridge ||
				!cptr->IsBridgeEastWest && cptr->Adjacent_Cell(FACING_W).IsUnderBridge)))) {
			brightness = Map[cell].Display_Object_Brightness() + (cptr->Bridge_Height_Levels() * (IonStormClass::Is_Ion_Storm_Active() ? Scen->IonLevelLight : Scen->LevelLight));
		} else {
			brightness = Map[cell].Display_Object_Brightness() + (Map[cell].IsOvershadowed ? (int)(-500.0f * LeapFX::Ground_Shade(*this)) : 0);
		}
		if (Class->HabitatTerms.IsLocked && Class->WildTraits.Height >= CELL_LEPTON_W / 4) {
			brightness = Wild_Brightness();
		}
		brightness += Rule->ExtraUnitLight;

		if (TiberiumClass const * ore = Harvested_Tiberium()) {
			// The rake of a model lies farther ahead than the voxel's mouth, and turns with the truck.
			bool const raked = Vehicle3D::Stands_In(*this, Vehicle3D::Look(*this, Class->Graphic_Name()));
			DirType const face = raked ? PrimaryFacing.Current() : DirType((FacingType)PrimaryFacing.Current().As_Dir8());
			Coord const scoop_coord = Move_Coord(Render_Coord(), face, raked ? 207 : 150);
			if (!ShaderFX::Harvester_Scoop(*this, scoop_coord, Get_Z_Adjust() - 2, Is_Blue_Tiberium_Type(ore))) {
				Point2D pixel;
				TacticalMap->Coord_To_Pixel(scoop_coord, pixel);
				Draw_Shape(*LogicalSurface, *AnimDrawer, harvesting_shape, (Frame + TotalFramesWalked) % 15, pixel, cliprect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_ALPHA|SHAPE_ZGRAD), NULL, Get_Z_Adjust() - 2, ZGRAD_GROUND, brightness);
			}
		}

		UnitTypeClass * oldclass = Class;
		if (Class->IsToHarvest && !Class->IsAerialHarvester && IsDumping) {
			UnitTypeClass const * empty = Rule->UnloadingHarvester;
			bool const can_lift = empty != nullptr && Matching_Unloader(*this, *empty)
				&& Vehicle3D::Takes_Over(*this, Vehicle3D::Look(*this, empty->Graphic_Name()))
				&& GpuMesh_Remaining_Room() >= 2;
			float const tank = can_lift ? Vehicle3D::Tank_In(*this) : -1.0f;
			bool bare = tank > 0.0f;
			if (tank < 0.0f) {
				int const grip = FoundryArt::Truck_Frame(*this);
				int const travel = FoundryLogic::Cab_Travel(grip);
				adjusted_point -= Point2D(travel, travel / 2);
				TechnoClass const * const contact = Contact_With_Whom();
				BuildingClass const * const refinery = (contact != nullptr && contact->RTTI == RTTI_BUILDING)
					? static_cast<BuildingClass const *>(contact) : nullptr;
				bool const matched = empty != nullptr && grip >= FoundryLogic::TRANSFER
					&& (refinery == nullptr || !Building3D::Stands_In(*refinery))
					&& Matching_Unloader(*this, *empty);
				bare = empty != nullptr && FoundryLogic::Use_Empty_Body(grip, matched);
			}
			if (bare) {
				((UnitClass *)this)->Class = const_cast<UnitTypeClass *>(empty);
			}
		}

		/*
		**	Actually perform the draw. Overlay an optional shimmer effect as necessary.
		*/
		// In a map tunnel the body is drawn only for the covered-unit outline (gpu_hidden_objects.md 3.1); the hill hides it.
		if (CurrentTube == TUBE_NONE || GpuSprite_Hidden_Outline_Open()) {
			if (Class->IsVoxel) {
				if (Class->Voxel.VoxLib != NULL || Vehicle3D::Has_Candidate(*Class)) {
					// GPU world view: the Floater's glow, bob and sway (spritefx.cpp).
					bool const fx = (Class->IsJellyfish && SpriteFx_Tag_Floater(*this)) || (Horde::Is_Horde(House) && SpriteFx_Tag_Horde(*this));
					Unit_Draw_Voxel(adjusted_point, cliprect, brightness);
					SpriteFx_Clear(fx);
				}
			} else {
				// GPU world view: the visceroids' liquid body (spritefx.cpp).
				// Not for a true-colour picture of an original creature, which moves and glows by itself: a tagged record
				// would miss the detail pass of the zoom.
				bool const is_pictured = Is_Creature_Pictured();
				bool const fx = !is_pictured && ((Class->IsJellyfish && SpriteFx_Tag_Floater(*this))
					|| ((Class->IsSmallVisceroid || Class->IsLargeVisceroid) && SpriteFx_Tag_Visceroid(*this))
					|| (Horde::Is_Horde(House) && SpriteFx_Tag_Horde(*this)));
				Unit_Draw_Shape(adjusted_point, cliprect, brightness);
				SpriteFx_Clear(fx);
			}
		}

		((UnitClass *)this)->Class = oldclass;

		if (IsSinking) {
			CollapseFX::Draw_Live_Sinking(*this);
		}

		/*
		**	If this unit is carrying the flag, then draw that on top of everything else.
		*/
		if (Flagged != HOUSE_NONE) {
			Draw_Shape(*LogicalSurface, *ColorSchemes[Houses[Flagged]->Scheme]->Converter, (ShapeSet const *)MFCD::Retrieve("FLAGFLY.SHP"), Frame % 14, raw_point, cliprect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_ALPHA), NULL, 0, ZGRAD_GROUND, brightness);
		}

		BASECLASS::Draw_It(raw_point, cliprect);

		if (Options.TargetLasers && TargetingLaserTimer != 0 && House != NULL && House->Is_Player_Control()) {
			Draw_Target_Laser();
		}
	}
}


/***********************************************************************************************
 * UnitClass::Harvesting -- Harvests tiberium at the current location.                         *
 *                                                                                             *
 *    This routine is used to by the harvester to harvest Tiberium at the current location.    *
 *    When harvesting is complete, this routine will return true.                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is harvesting complete?                                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Harvesting(void)
{
	CellClass * ptr = &Map[Get_Coord()];

	/*
	**	Keep waiting if still heading toward a spot to harvest.
	*/
	if (NavCom != NULL) return(true);

	bool harvest;
	if (Class->IsToHarvest) {
		harvest = (Tiberium_Load() < 1 && ptr->Land_Type() == LAND_TIBERIUM);
	} else {
		harvest = (Weed_Load() < 1 && ptr->Land_Type() == LAND_WEEDS && ptr->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN);
	}

	if (harvest) {
		if (Class->IsToVeinHarvest) {

			if (Class->IsToVeinHarvest) {
				ptr->Reduce_Weed();
				Storage.Increase_Amount(1, 0);
				if (Weed_Load() < 1) {
					Storage.Increase_Amount(1, 0);
				}
				Set_Stage(0);
				Set_Rate(Rule->HarvesterLoadRate * 3);
			}

		} else {

			/*
			**	Lift some Tiberium from the ground. Try to lift a complete
			**	"level" of Tiberium. A level happens to be 6 steps. If there
			**	is a partial level, then lift that instead. Never lift more
			**	than the harvester can carry.
			*/
			TiberiumType tib = ptr->Tiberium_Type_Here();
			int reducer = std::min(1, Class->Capacity - Storage.Get_Total_Amount());
			reducer = ptr->Reduce_Tiberium(reducer);
			if (reducer <= 0) {
				return(false);
			}
			Storage.Increase_Amount(reducer, tib);
			Set_Stage(0);
			Set_Rate(Rule->HarvesterLoadRate);
		}

	} else {

		/*
		**	If the harvester is stopped on a non Tiberium field and the harvester
		**	isn't loaded with Tiberium, then no further action can be performed
		**	by this logic routine. Bail with a failure and thus cause a branch to
		**	a better suited logic processor.
		*/
		Set_Stage(0);
		Set_Rate(0);
		return(false);
	}

	return(true);
}


// Use the same cell as Harvesting() even when the mouth projects over another patch.
TiberiumClass const * UnitClass::Harvested_Tiberium(void) const
{
	if (!Class->IsToHarvest || !IsHarvesting || IsDumping || NavCom != NULL || !Locomotion || Locomotion->Is_Moving_Now()) {
		return nullptr;
	}
	int const slot = int(Map[Get_Coord()].Tiberium_Type_Here());
	return slot >= 0 && slot < Tiberiums.Count() ? Tiberiums[slot] : nullptr;
}

/// <summary>
/// Read-only presentation query: is this harvester actively collecting Tiberium or veins
/// right now (not queued, waiting for storage, blocked, or travelling between patches)?
/// </summary>
bool UnitClass::Is_Actively_Harvesting(void) const
{
	if (IsInLimbo || !IsActive || Class == NULL || (!Class->IsToHarvest && !Class->IsToVeinHarvest)) {
		return(false);
	}
	if (Mission != MISSION_HARVEST || !IsHarvesting || NavCom != NULL) {
		return(false);
	}
	int const speed = const_cast<UnitClass *>(this)->Current_Speed();
	bool const loco_moving = (Locomotion != NULL && Locomotion->Is_Moving_Now());
	bool const load_below_full = Class->IsToHarvest ? (Tiberium_Load() < 1) : (Weed_Load() < 1);
	Cell const cell_id = Get_Coord().As_Cell();
	bool cell_has_resource = false;
	if (Map.Is_Valid(cell_id)) {
		CellClass const & cell = Map[cell_id];
		cell_has_resource = Class->IsToHarvest
			? (cell.Land_Type() == LAND_TIBERIUM)
			: (cell.Land_Type() == LAND_WEEDS && cell.OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN);
	}
	return(UnitActivity::Harvester_Actively_Harvesting(
		true,
		Mission,
		IsHarvesting,
		NavCom != NULL,
		speed,
		loco_moving,
		load_below_full,
		cell_has_resource));
}


/// <summary>
/// Read-only presentation query: is this harvester actively dumping cargo at a dock?
/// </summary>
bool UnitClass::Is_Actively_Unloading(void) const
{
	if (IsInLimbo || !IsActive || Class == NULL) {
		return(false);
	}
	bool const harvester = (Class->IsToHarvest || Class->IsToVeinHarvest);
	return(UnitActivity::Harvester_Actively_Unloading(harvester, Mission, IsDumping));
}


/// <summary>
/// Read-only presentation query: is this unit actively harvesting or unloading?
/// </summary>
bool UnitClass::Is_Actively_Working(void) const
{
	return(Is_Actively_Harvesting() || Is_Actively_Unloading());
}


static bool Harvester_Storage_Full(UnitClass const * unit);


/// <summary>
/// Sends the allied units at rest around this transport out of the cells its passengers need.
/// </summary>
void UnitClass::Clear_Unload_Cells(void)
{
	for (FacingType face = FACING_N; face < FACING_COUNT; face++) {
		Cell const cell = Adjacent_Cell(PositionCell, face);
		if (!Map.In_Local_Radar(cell)) {
			continue;
		}
		ObjectClass * next = NULL;
		for (ObjectClass * object = Map[cell].Cell_Occupier(); object != NULL; object = next) {
			next = object->Next;
			if (!object->Is_Foot()) {
				continue;
			}
			FootClass * foot = (FootClass *)object;
			if (foot->House->Is_Ally(House) && !foot->IsALoaner && foot->NavCom == NULL && !foot->IsTethered) {
				foot->Scatter(PositionCoord, true);
			}
		}
	}
}


static bool Uses_Front_Unload(UnitClass const & unit)
{
	return(unit.Class != NULL
		&& unit.Class->Speed == SPEED_AMPHIBIOUS
		&& !unit.Class->IsTrain
		&& RuleGate::Amphibious_Front_Unload());
}


bool UnitClass::Eject_Passenger(FootClass * passenger)
{
	if (passenger == NULL || Class == NULL || (Class->Max_Passengers() <= 0 && CommandeeredFrom == HOUSE_NONE)) {
		return(false);
	}
	if (!IsActive || IsInLimbo || Strength <= 0 || IsTethered || !Not_Underground() || In_Air() || IsALoaner || SuperClass::Is_Support_Loaner(this)) {
		return(false);
	}
	if (!Has_Passenger(passenger)) {
		return(false);
	}

	bool const moving = (Locomotion != NULL && Locomotion->Is_Moving());
	Cell const head_cell = moving ? Destination_Coord().As_Cell() : CELL_NONE;
	bool const front_unload = Uses_Front_Unload(*this);
	int const hull_face8 = int(PrimaryFacing.Current().As_Dir8());
	int const rear_face8 = int((DirType((DirType(DIR_S) - DirType(1)).As_Int()) + PrimaryFacing.Current()).Round_To_8()) & 7;
	bool placed = false;
	Cell newcell = CELL_NONE;

	Cargo.Detach(passenger);
	for (int step = 0; step < FACING_COUNT; ++step) {
		FacingType const newface = (FacingType)TransportExit::Exit_Facing_At(hull_face8, rear_face8, front_unload, step);
		newcell = Adjacent_Cell(PositionCell, newface);
		if (!Map.In_Radar(newcell) || Map[newcell].IsUnderBridge || (moving && newcell == head_cell)) {
			continue;
		}
		if (passenger->Can_Enter_Cell(&Map[newcell], newface, Get_Cell_Height()) == MOVE_OK) {
			ScenarioInit++;
			Coord coord = newcell.As_Coord();
			if (passenger->RTTI == RTTI_INFANTRY || !Class->IsVehicleTransport) {
				coord = Map.Closest_Free_Spot(coord);
			} else {
				coord.Z = Map.Get_Height_GL(coord);
			}
			placed = passenger->Unlimbo(coord, DirType(newface).As_Dir256());
			ScenarioInit--;
			if (placed) {
				break;
			}
		}
	}

	if (!placed) {
		Cargo.Attach(passenger);
		passenger->Hidden();
		return(false);
	}

	if (!ScenarioInit && passenger->RTTI == RTTI_INFANTRY) {
		Vehicle3D::Note_Transport_Exit(*this, *static_cast<InfantryClass const *>(passenger));
	}
	TechnoClass::Play_Transport_Sound(this, false);
	passenger->Assign_Mission(MISSION_MOVE);
	passenger->Assign_Destination(&Map[newcell]);
	if (Team != NULL) {
		Team->Add(passenger);
	}
	Update_Gunner_Weapon();
	if (CommandeeredFrom != HOUSE_NONE && !Cargo.Is_Something_Attached()) {
		Release_Commandeer();
	}
	return(true);
}


/***********************************************************************************************
 * UnitClass::Mission_Unload -- Handles unloading cargo.                                       *
 *                                                                                             *
 *    This is the AI control sequence for when a transport desires to unload its cargo and     *
 *    then exit the map.                                                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay before calling this routine again.                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
int UnitClass::Do_MISSION_UNLOAD(void)
{
	if (Is_Mine_Layer()) {
		if (Locomotion->Is_Moving()) {
			return 1;
		}
		if (Can_Deploy_Now()) {
			StructType const type = BuildingTypeClass::From_Name("ATMINE");
			BuildingClass * mine = new BuildingClass(BuildingTypes[type], House);
			mine->Assign_Mission(MISSION_GUARD);
			if (mine->Unlimbo(Coord(PositionCoord.As_Cell()))) {
				mine->IsReadyToCommence = true;
				mine->Revealed(House);
				--Ammo;
				Mark(MARK_CHANGE);
				DebugString("[MINE] frame=%d MNLY #%d lays ATMINE at %d,%d, %d left\n", (int)Frame, Fetch_ID(),
					(int)PositionCoord.As_Cell().X, (int)PositionCoord.As_Cell().Y, Ammo);
			} else {
				mine->Delete_Me();
			}
		}
		Assign_Mission(MISSION_GUARD);
		return 1;
	}

	enum {
		INITIAL_CHECK,
		MANEUVERING,
		OPENING_DOOR,
		UNLOADING,
		CLOSING_DOOR
	};

	FacingType	dir;
	Cell		cell;
	BuildingClass * building;

	if (Class->Max_Passengers() > 0 || CommandeeredFrom != HOUSE_NONE) {
		/// derives from RA's UNIT_TRUCK
		switch (Status) {
			case INITIAL_CHECK:
				if (Locomotion->Is_Moving()) {
					return(10);
				}
				dir = Desired_Load_Dir(NULL, cell);
				if (Cargo.How_Many() && cell != CELL_NONE) {
					Locomotion->Do_Turn(DirType(dir));
					Status = MANEUVERING;
					return(1);
				} else {
					if (CommandeeredFrom != HOUSE_NONE && Cargo.How_Many() == 0) {
						Release_Commandeer();
					}
					// Its own side moves aside and it tries again; Support_Loaner_AI withdraws it if nobody can ever get out.
					if (Cargo.How_Many() && SuperClass::Is_Support_Loaner(this)) {
						Clear_Unload_Cells();
						return(TICKS_PER_SECOND);
					}
					if (SuperClass::Is_Support_Loaner(this)) {
						Assign_Mission(MISSION_RETREAT);
						break;
					}
					Assign_Mission(MISSION_GUARD);
				}
				break;

			case MANEUVERING:
				if (!IsRotating) {
					Status = UNLOADING;
					return(1);
				}
				break;

			case UNLOADING:
				if (Cargo.How_Many()) {
					FootClass * passenger = Cargo.Detach_Object();

					if (passenger != NULL) {
						bool const front_unload = Uses_Front_Unload(*this);
						int const hull_face8 = int(PrimaryFacing.Current().As_Dir8());
						int const rear_face8 = int((DirType((DirType(DIR_S) - DirType(1)).As_Int()) + PrimaryFacing.Current()).Round_To_8()) & 7;
						bool placed = false;
						Cell newcell;

						for (int step = 0; step < FACING_COUNT; ++step) {
							FacingType const newface = (FacingType)TransportExit::Exit_Facing_At(hull_face8, rear_face8, front_unload, step);
							newcell = Adjacent_Cell(PositionCell, newface);

							if (Map[newcell].IsUnderBridge) {
								continue;
							}
							if (passenger->Can_Enter_Cell(&Map[newcell], newface, Get_Cell_Height()) == MOVE_OK) {
								ScenarioInit++;
								Coord coord = newcell.As_Coord();

								// Sub-cell spots are for infantry: a vehicle left on one draws off centre
								// and cannot dock a repair bay. Only a transport that carries vehicles sets
								// one down at the centre; any other keeps the spot, and the random draw, it
								// always had.
								if (passenger->RTTI == RTTI_INFANTRY || !Class->IsVehicleTransport) {
									coord = Map.Closest_Free_Spot(coord);
								} else {
									coord.Z = Map.Get_Height_GL(coord);
								}
								placed = passenger->Unlimbo(coord, DirType(newface).As_Dir256());
								ScenarioInit--;
								if (placed) {
									break;
								}
							}
						}


						if (placed) {
							if (!ScenarioInit && passenger->RTTI == RTTI_INFANTRY) {
								Vehicle3D::Note_Transport_Exit(*this, *static_cast<InfantryClass const *>(passenger));
							}
							TechnoClass::Play_Transport_Sound(this, false);
							// A passenger of a support power's transport (super.cpp) carries the mark only while aboard.
							if (IsALoaner) {
								passenger->IsInTransport = false;
							}
							passenger->Assign_Mission(MISSION_MOVE);
							passenger->Assign_Destination(&Map[newcell]);
							if (Team != NULL) {
								Team->Add(passenger);
							}
							Update_Gunner_Weapon();

							// Handed back with the last occupant out, so that an order given before the door closes cannot keep it.
							if (CommandeeredFrom != HOUSE_NONE && !Cargo.Is_Something_Attached()) {
								Release_Commandeer();
							}
							if (IsALoaner && Class->IsDropship && GameModes::Drop_Unload_Frames() > 0) {
								return(GameModes::Drop_Unload_Frames());
							}
						} else {
							/*
							**	If the attached unit could NOT be deployed, then re-attach
							**	it and then bail out of this deploy process.
							*/
							Cargo.Attach(passenger);
							passenger->Hidden();
							if (SuperClass::Is_Support_Loaner(this)) {
								Clear_Unload_Cells();
								return(TICKS_PER_SECOND);
							}
							Status = CLOSING_DOOR;
						}
					}
				} else {
					Status = CLOSING_DOOR;
				}
				break;

			/*
			**	Close APC door in preparation for normal operation.
			*/
			case CLOSING_DOOR:
				if (CommandeeredFrom != HOUSE_NONE && Cargo.How_Many() == 0) {
					Release_Commandeer();
				}

				// Nothing sends a vehicle on guard into its idle handling, so a support power's emptied transport is told to leave here.
				Assign_Mission((Cargo.How_Many() == 0 && SuperClass::Is_Support_Loaner(this)) ? MISSION_RETREAT : MISSION_GUARD);
				IsMissionUnloadStandby = true;
				break;
		}
		return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
	} else if (Class->IsToHarvest || Class->IsToVeinHarvest) {
		/// derives from RA's UNIT_HARVESTER
		if (!In_Radio_Contact()) {
			Enter_Idle_Mode();
			IsDumping = false;
			if (Locomotion->Is_Moving()) {
				Stop_Driver();
			}
			if (Ready_To_Commence()) {
				Commence();
			}
			return(1);
		}

		if (!Class->IsAerialHarvester && PrimaryFacing.Current().As_Dir256() != DIR_E) {
			if (!IsRotating) {
				Locomotion->Do_Turn(DirType(DIR_E));
			}
			return(5);
		}

		if (!IsDumping) {
			IsDumping = true;
			HarvesterDockID = 0;
			Set_Stage(0);
			Set_Rate(1);

			if (Class->IsToHarvest) {
				if (Class->IsAerialHarvester) {
					building = dynamic_cast<BuildingClass *>(Contact_With_Whom());
					if (building != NULL && (building->Class->IsRefinery || building->Class->IsAerialRefinery)) {
						LastRefinery = building;
					}
				} else {
					building = Map[Adjacent_Cell(PositionCell, FACING_W)].Cell_Building();
					if (building != NULL) {
						if (building->Class->IsRefinery) {
							LastRefinery = building;
						}
						building->Begin_Anim(BANIM_PRE_PRODUCTION, false);
					}
				}
			}

			Status = 3;
		} else {
			switch (Status) {
				case 4:
					if (Class->IsToVeinHarvest || Class->IsAerialHarvester) {
						bool const explicit_order = (NavCom != NULL && MissionQueue != MISSION_NONE && MissionQueue != MISSION_HARVEST);
						if (Class->IsAerialHarvester && !explicit_order && Fetch_Stage() < AirHarv::UNLOAD_RELEASE_TICKS) {
							return(1);
						}
						IsDumping = false;
						if (explicit_order) {
							if (Locomotion->Is_Moving()) {
								Stop_Driver();
							}
							if (Ready_To_Commence()) {
								Commence();
							}
						} else {
							Assign_Mission(MISSION_HARVEST);
							if (Ready_To_Commence()) {
								if (In_Radio_Contact()) {
									Transmit_Message(RADIO_OVER_OUT);
								}
								Commence();
							}
						}
					} else {
						building = Map[Adjacent_Cell(PositionCell, FACING_W)].Cell_Building();
						bool active = false;
						if (building != NULL && building->Class->IsRefinery) {
							active = building->Anim_Active(BANIM_PRODUCTION);
						}
						if (!active) {
							IsDumping = false;
							if (NavCom != NULL && MissionQueue != MISSION_NONE && MissionQueue != MISSION_HARVEST) {
								if (Locomotion->Is_Moving()) {
									Stop_Driver();
								}
								if (Ready_To_Commence()) {
									Commence();
								}
							} else {
								Assign_Mission(MISSION_HARVEST);
								if (Ready_To_Commence()) {
									if (In_Radio_Contact()) {
										Transmit_Message(RADIO_OVER_OUT);
									}
									Commence();
								}
							}
						} else {
							return(1);
						}
					}
					break;

				case 3: {
					building = Class->IsAerialHarvester
						? dynamic_cast<BuildingClass *>(Contact_With_Whom())
						: Map[Adjacent_Cell(PositionCell, FACING_W)].Cell_Building();
					if (Class->IsAerialHarvester && building == NULL && LastRefinery != NULL
						&& LastRefinery->IsActive && !LastRefinery->IsInLimbo && LastRefinery->Class->IsAerialRefinery
						&& Point2D(LastRefinery->Docking_Coord()).Distance_To(Point2D(PositionCoord)) <= 96) {
						building = LastRefinery;
					}

					/*
					**	Red Alert 2 style pacing: a full load empties in HarvesterUnloadTime
					**	frames whatever the capacity, a partial load proportionally sooner. The
					**	credits arrive in chunks of one or more bails as the dock works.
					*/
					int unload_time = Rule->HarvesterUnloadTime;
					if (Class->IsAerialHarvester) {
						unload_time = AirHarv::Unload_Duration_Frames(unload_time);
					}
					int capacity = Class->Capacity;
					bool step_due;
					int bails = 1;
					if (unload_time > 0 && capacity > 0) {
						int step = std::max(1, unload_time / capacity);
						bails = std::max(1, (capacity * step + unload_time - 1) / unload_time);
						step_due = (Fetch_Stage() >= step);
					} else {
						step_due = (Fetch_Stage() >= Rule->HarvesterDumpRate * TICKS_PER_MINUTE);
					}

					if (step_due) {
						bool dumped = false;
						for (int bail = 0; bail < bails; bail++) {
							int slot = Storage.First_Used_Slot();
							if (slot == -1 || Harvester_Storage_Full(this)) {
								break;
							}
							int amount = Storage.Decrease_Amount(1, slot);
							if (amount <= 0) {
								break;
							}
							dumped = true;
							if (Class->IsToVeinHarvest) {
								House->Harvested_Weed(amount, slot);
							} else if (Class->IsAerialHarvester && building != NULL && building->Class->IsAerialRefinery && building->House != NULL) {
								HouseClass * recipient = building->House;
								bool const recipient_passive = recipient->Class != NULL && recipient->Class->IsMultiplayPassive;
								if (AirHarv::Refines_Directly_To_Credits(true, true, recipient_passive)) {
									// Captured offshore processing platform: refine every bail directly into
									// spendable credits with no silage cap, never filling silos or stalling.
									if (slot >= 0 && slot < Tiberiums.Count() && Tiberiums[slot] != NULL) {
										recipient->PointTotal += amount * 5;
										recipient->HarvestedCredits += amount * Tiberiums[slot]->CreditValue;
										recipient->Credits = TiberiumStorage::Add_Credits(recipient->Credits, amount, Tiberiums[slot]->CreditValue);
									}
								} else {
									// Neutral rig: visibly stock its tank up to capacity so capturing yields a cash windfall;
									// once full, excess bails refine cleanly so the civilian craft never stalls.
									if (building->Class->Capacity > 0 && building->Storage.Get_Total_Amount() < building->Class->Capacity) {
										building->Storage.Increase_Amount(amount, slot);
										recipient->Tiberium.Increase_Amount(amount, slot);
										building->Mark(MARK_CHANGE);
									} else if (slot >= 0 && slot < Tiberiums.Count() && Tiberiums[slot] != NULL) {
										recipient->PointTotal += amount * 5;
										recipient->HarvestedCredits += amount * Tiberiums[slot]->CreditValue;
										recipient->Credits = TiberiumStorage::Add_Credits(recipient->Credits, amount, Tiberiums[slot]->CreditValue);
									}
								}
							} else {
								House->Harvested(amount, (TiberiumType)slot);
							}
						}
						if (dumped) {
							if (building != NULL && (building->Class->IsRefinery || building->Class->IsAerialRefinery)) {
								LastRefinery = building;
							}
							Set_Stage(0);
						}
						if (!dumped) {
							if (building != NULL && building->Class->IsRefinery) {
								building->Begin_Anim(BANIM_PRODUCTION, false);
							}
							if (Class->IsAerialHarvester) {
								Set_Stage(0);
							}
							Status = 4;
						}
					}
					if (NavCom != NULL) {
						if (MissionQueue != MISSION_NONE && MissionQueue != MISSION_HARVEST) {
							if (building != NULL && building->Class->IsRefinery) {
								building->Begin_Anim(BANIM_PRODUCTION, false);
							}
							Status = 4;
						}
					}
					return(1);
				}

				default:
					break;
			}
		}
		if (Class->IsAerialHarvester) {
			return(1);
		}
		return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
	} else if (Class->DeploysInto != NULL || Class->TransformsInto != NULL) {
		/// derives from RA's UNIT_MCV
		switch (Status) {
			case 0:
				Transmit_Message(RADIO_OVER_OUT);
				Path[0] = FACING_NONE;
				Status = 1;
				// fall through

			case 1:
				if (!Locomotion->Is_Moving()) {
					Try_To_Deploy();
					if (IsActive) {
						if (IsDeploying) {
							Status = 2;
						} else {
							if (!House->Is_Human_Player() && Session.Type != GAME_NORMAL) {
								Assign_Mission(MISSION_HUNT);
							} else {
								Assign_Mission(MISSION_GUARD);
							}
						}
					}
				} else if (MissionQueue != MISSION_NONE && MissionQueue != MISSION_UNLOAD) {
					Commence();
				}
				break;

			case 2:
				if (!IsDeploying) {
					Enter_Idle_Mode();
					Commence();
				} else if (!Try_To_Deploy()) {
					if (NavCom != NULL) {
						IsDeploying = false;
					}
				}
				break;
		}
		//return(1);
		return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
	} else {
		if (Class->IsMobileEMP && !Is_Immobilized()) {
			EMPulse_Blast();
			Assign_Mission(MISSION_GUARD);
		}
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/*
 * Status values of the harvest mission state machine. Do_MISSION_HARVEST keeps its own copy
 * of this list; these names let the refinery queue helpers inspect other harvesters.
 */
enum {
	HARVEST_LOOKING,
	HARVEST_HARVESTING,
	HARVEST_FINDHOME,
	HARVEST_HEADINGHOME,
	HARVEST_GOINGTOIDLE
};


/// <summary>
/// Can this unit keep a harvester field memory? Only Tiberium harvesters whose type does not
/// use the EM pulse charge (whose save slot the memory borrows) qualify.
/// </summary>
bool UnitClass::Has_Field_Memory(void) const
{
	return(Class != NULL && Class->IsToHarvest && Class->MaxCharge == 0);
}


/// <summary>
/// Fetches the remembered harvest field, or CELL_NONE. Stored as (Y+1) << 16 | X so that
/// zero (the value of every old save and new unit) means "none".
/// </summary>
Cell UnitClass::Get_Harvest_Field(void) const
{
	if (!Has_Field_Memory() || Charge == 0) {
		return(CELL_NONE);
	}
	int x = (int)(Charge & 0xFFFF);
	int y = (int)((Charge >> 16) & 0xFFFF) - 1;
	Cell cell((short)x, (short)y);
	if (y < 0 || !Map.In_Local_Radar(cell)) {
		return(CELL_NONE);
	}
	return(cell);
}


/// <summary>
/// Records (or with CELL_NONE, forgets) the harvest field this harvester works.
/// </summary>
void UnitClass::Set_Harvest_Field(Cell const & cell)
{
	if (!Has_Field_Memory()) {
		return;
	}
	if (cell == CELL_NONE || cell.X < 0 || cell.Y < 0 || !Map.In_Local_Radar(cell)) {
		Charge = 0;
		return;
	}
	Charge = ((unsigned)(cell.Y + 1) << 16) | (unsigned)(cell.X & 0xFFFF);
}


/// <summary>
/// Approximates the driving distance between two cells in tenths of a cell (octile metric).
/// Integer only, so that every peer arrives at the same refinery and queue choices.
/// </summary>
static int Harvester_Path_Estimate(Cell const & from, Cell const & to)
{
	int dx = std::abs((int)from.X - (int)to.X);
	int dy = std::abs((int)from.Y - (int)to.Y);
	int lo = std::min(dx, dy);
	int hi = std::max(dx, dy);
	return((hi - lo) * 10 + lo * 14);
}


/// <summary>
/// Determines whether the building type is one this harvester may unload at.
/// </summary>
static bool Harvester_Is_Dock_Type(UnitClass const * unit, BuildingTypeClass const * type)
{
	for (int i = 0; i < unit->Class->Dock.Count(); i++) {
		if (unit->Class->Dock[i] == type) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Determines whether the harvester could unload at this building, ignoring whether the
/// building is busy with another harvester right now and whether the harvester can reach it
/// (Harvester_Dock_Open).
/// </summary>
static bool Harvester_Dock_Usable(UnitClass * unit, BuildingClass * building)
{
	if (building == NULL || !building->IsActive || building->IsInLimbo || building->Strength <= 0) {
		return(false);
	}
	if (!Harvester_Is_Dock_Type(unit, building->Class)) {
		return(false);
	}
	bool const owner_ok = (building->House == unit->House)
		|| AirHarv::Can_Dock_At_Aerial_Refinery(
			unit->Is_Aerial_Harvester(),
			unit->House != NULL && unit->House->Class != NULL && unit->House->Class->IsMultiplayPassive,
			building->Class->IsAerialRefinery,
			true,
			building->House->Is_Ally(unit->House));
	if (!owner_ok) {
		return(false);
	}
	if (!building->IsOn || building->BState == BSTATE_CONSTRUCTION) {
		return(false);
	}
	if (building->CurrentMission == MISSION_CONSTRUCTION || building->CurrentMission == MISSION_DECONSTRUCTION || building->MissionQueue == MISSION_DECONSTRUCTION) {
		return(false);
	}
	return(true);
}


/// <summary>
/// Looks up the dock building whose identity is recorded (either sign) in a harvester.
/// </summary>
/// <returns>Returns with the building if it still exists and is usable; otherwise NULL.</returns>
static BuildingClass * Harvester_Dock_By_ID(UnitClass * unit, int id)
{
	if (id < 0) {
		id = -id;
	}
	if (id == 0) {
		return(NULL);
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * building = Buildings[i];
		if (building != NULL && building->Fetch_ID() == id) {
			return(Harvester_Dock_Usable(unit, building) ? building : NULL);
		}
	}
	return(NULL);
}


/// <summary>
/// Determines whether another harvester is queued (waiting its turn) for the dock given.
/// </summary>
static bool Harvester_Is_Waiting_Beside(UnitClass const * unit, BuildingClass const * building);

/// <summary>
/// Ring number of a cell around a building footprint: 0 on it, 1 for the cells right next
/// to it, and so on.
/// </summary>
static int Harvester_Ring(Cell const & here, BuildingClass const * building)
{
	Cell origin = building->Get_Cell();
	int width = building->Class->Width();
	int height = building->Class->Height();
	int ox = (here.X < origin.X) ? (origin.X - here.X) : ((here.X > origin.X + width - 1) ? (here.X - (origin.X + width - 1)) : 0);
	int oy = (here.Y < origin.Y) ? (origin.Y - here.Y) : ((here.Y > origin.Y + height - 1) ? (here.Y - (origin.Y + height - 1)) : 0);
	return(std::max(ox, oy));
}

/// <summary>
/// Is the other harvester physically standing in the queue beside this dock? Only harvesters
/// that actually arrived and stopped there count; ones still driving toward it do not, nor does
/// one that recently failed to reach the dock and only parks by it.
/// </summary>
static bool Harvester_Is_Waiting_For(UnitClass const * other, BuildingClass const * building)
{
	int id = building->Fetch_ID();
	if (other->CurrentMission != MISSION_HARVEST || other->Status != HARVEST_FINDHOME
		|| (other->HarvesterDockID != id && other->HarvesterDockID != -id)) {
		return(false);
	}
	if (other->Is_Aerial_Harvester() && building->Class->IsAerialRefinery && other->Is_Aerial_Flight_Active()) {
		return(true);
	}
	return(other->NavCom == NULL && (other->UnreachableTarget != building || Frame - other->UnreachableFrame >= FootClass::UNREACHABLE_FRAMES) &&
		Harvester_Is_Waiting_Beside(other, building));
}


/// <summary>
/// Counts how many harvesters are ahead of this one at a dock: the one docking or unloading
/// there, plus every other harvester of the house queued for it. The unit list is walked in
/// its fixed creation order.
/// </summary>
static int Harvester_Dock_Queue(UnitClass const * unit, BuildingClass const * building)
{
	int queue = 0;
	TechnoClass const * contact = building->Contact_With_Whom();
	if (contact != NULL && contact != unit && Harvester_Ring(contact->Center_Coord().As_Cell(), building) <= 2) {
		queue++;
	}

	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * other = Units[i];
		if (other == NULL || other == unit || other == contact || !other->IsActive || other->IsInLimbo) {
			continue;
		}
		if (!building->Class->IsAerialRefinery && other->House != unit->House) {
			continue;
		}
		if (Harvester_Is_Waiting_For(other, building)) {
			queue++;
		}
	}
	return(queue);
}


static bool Harvester_Survey(UnitClass const * unit, BuildingClass const * building, HarvWait::Grid & grid);
static bool Harvester_Dock_Open(UnitClass const * unit, BuildingClass const * building, HarvWait::Grid & grid);

/// <summary>
/// Picks the refinery this harvester should unload at: the lowest of path estimate plus
/// HarvesterQueuePenalty cells for each harvester ahead of it, among those whose pad it can
/// drive to. The refinery already chosen gets a two cell allowance and the primary (leader)
/// building a one cell allowance, so harvesters do not flip back and forth between two equally
/// good refineries. When none of the best few can be reached, the best is returned with open
/// false so that the harvester parks by it.
/// </summary>
/// <returns>Returns with the refinery, or NULL if the house has none usable; grid then holds its survey.</returns>
static BuildingClass * Harvester_Best_Dock(UnitClass * unit, HarvWait::Grid & grid, bool & open)
{
	enum {TRIES = 6};
	Cell here = unit->Center_Coord().As_Cell();
	int current = std::abs(unit->HarvesterDockID);
	BuildingClass * closed[TRIES] = {};
	BuildingClass * surveyed = NULL;
	open = false;

	for (int tries = 0; tries < TRIES; tries++) {
		BuildingClass * best = NULL;
		int bestscore = 0;
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * building = Buildings[i];
			if (!Harvester_Dock_Usable(unit, building)) {
				continue;
			}
			bool rejected = false;
			for (int t = 0; t < tries; t++) {
				rejected |= (closed[t] == building);
			}
			if (rejected) {
				continue;
			}

			int score = Harvester_Path_Estimate(here, building->Center_Coord().As_Cell());
			score += Harvester_Dock_Queue(unit, building) * Rule->HarvesterQueuePenalty * 10;
			if (building->Fetch_ID() == current) {
				score -= 20;
			}
			if (building->IsLeader) {
				score -= 10;
			}
			if (best == NULL || score < bestscore) {
				best = building;
				bestscore = score;
			}
		}
		if (best == NULL) {
			break;
		}
		surveyed = best;
		if (Harvester_Dock_Open(unit, best, grid)) {
			open = true;
			return(best);
		}
		closed[tries] = best;
	}

	if (closed[0] != NULL && surveyed != closed[0]) {
		Harvester_Survey(unit, closed[0], grid);
	}
	return(closed[0]);
}


/// <summary>
/// The cell just outside the refinery footprint that a docking harvester drives through to
/// reach the pad (and that the unloaded harvester drives out through).
/// </summary>
static Cell Harvester_Dock_Approach(BuildingClass const * building)
{
	Cell origin = building->Get_Cell();
	return(Cell(origin.X + building->Class->Width(), origin.Y + 1));
}


/// <summary>
/// Does this building leave the given cell of its footprint open to the harvester? Follows
/// the building rules of UnitClass::Can_Enter_Cell: a gate the harvester may pass, invisible
/// buildings, limpets, an open laser fence, a firestorm wall that is down, the +X column of a
/// bibbed building, and the pad of a mutually allied refinery or weeder of its kind.
/// </summary>
static bool Harvester_Building_Passable(UnitClass const * unit, BuildingClass const * building, Cell const & cell)
{
	BuildingTypeClass const * type = building->Class;
	if (type->IsGate) {
		return(building->Is_Gate_Open() || building->House->Is_Ally(unit->House) || unit->Is_Weapon_Equipped());
	}
	if (type->IsInvisibleInGame || type->IsLimpetMine || type->IsLandmine) {
		return(true);
	}
	if (type->IsLaserFence) {
		return(building->LaserFenceFrame == 12 || building->LaserFenceFrame == 8);
	}
	if (type->IsFirestormWall) {
		return(!building->House->FirestormDefenseActivated);
	}
	if (type->IsBibbed) {
		if (Map[Adjacent_Cell(cell, FACING_E)].Cell_Building() != building) {
			return(true);
		}
		if (unit->House->Is_Ally(building->House) && building->House->Is_Ally(unit->House) && cell == building->PositionCell + Cell(2, 1) &&
			((unit->Class->IsToHarvest && type->IsRefinery) || (unit->Class->IsToVeinHarvest && type->IsWeeder))) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Could the harvester drive through this cell? Judges the ground by movement zone, then
/// allied walls and structures; units are ignored, since they move.
/// </summary>
static bool Harvester_Cell_Open(UnitClass const * unit, Cell const & cell, int zone)
{
	if (!Map.Is_Valid(cell) || !Map.In_Local_Radar(cell)) {
		return(false);
	}
	CellClass * cptr = &Map[cell];
	MZoneType mzone = unit->Class->MZone;
	if (Map.Get_Cell_Zone(cell, mzone, false) != zone && (!cptr->IsUnderBridge || cptr->Is_Overlay_Elevated_Rail() || Map.Get_Cell_Zone(cell, mzone, true) != zone)) {
		return(false);
	}
	if (cptr->Overlay != OVERLAY_NONE && OverlayTypes[cptr->Overlay]->IsWall && RuleGate::Allied_Walls_Inviolate() && unit->House->Is_Ally(cptr->Owner)) {
		return(false);
	}
	for (ObjectClass * obj = cptr->Cell_Occupier(); obj != NULL; obj = obj->Next) {
		if (obj->RTTI == RTTI_BUILDING && !Harvester_Building_Passable(unit, static_cast<BuildingClass *>(obj), cell)) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// The movement zone the harvester drives in. One off the playable area takes the zone of the
/// dock's pad.
/// </summary>
static int Harvester_Zone(UnitClass const * unit, BuildingClass const * building)
{
	Cell const pad = building->Get_Cell() + Cell(2, 1);
	int const pad_zone = Map.Get_Cell_Zone(pad, unit->Class->MZone, false);
	Cell here = unit->Center_Coord().As_Cell();
	if (Map.Is_Valid(here) && Map.In_Local_Radar(here)) {
		int const here_zone = Map.Get_Cell_Zone(here, unit->Class->MZone, unit->IsOnBridge);
		if (here_zone != pad_zone && Map.Is_Same_Cell_Zone(here, pad, unit->Class->MZone, unit->IsOnBridge, false, false)) {
			return(pad_zone);
		}
		return(here_zone);
	}
	return(pad_zone);
}


/// <summary>
/// Surveys the ground round a dock for this harvester (HarvWait::Survey).
/// </summary>
/// <returns>Returns false, leaving the grid invalid, when the footprint is too large to plan on.</returns>
static bool Harvester_Survey(UnitClass const * unit, BuildingClass const * building, HarvWait::Grid & grid)
{
	Cell origin = building->Get_Cell();
	int zone = Harvester_Zone(unit, building);
	HarvWait::Rect footprint{origin.X, origin.Y, building->Class->Width(), building->Class->Height()};
	HarvWait::Point pad{origin.X + 2, origin.Y + 1};
	return(HarvWait::Survey(grid, footprint, pad, [unit, zone](int x, int y) {
		return(Harvester_Cell_Open(unit, Cell((short)x, (short)y), zone));
	}));
}


/// <summary>
/// Surveys a dock and determines whether this harvester can drive onto its pad, around the
/// structures near it. A dock the harvester recently failed to reach (Harvester_No_Route)
/// counts as closed for UNREACHABLE_FRAMES. A footprint too large to plan on is judged by
/// movement zone alone.
/// </summary>
static bool Harvester_Dock_Open(UnitClass const * unit, BuildingClass const * building, HarvWait::Grid & grid)
{
	if (unit->Is_Aerial_Harvester() && building->Class->IsAerialRefinery) {
		return !(unit->UnreachableTarget == building && Frame - unit->UnreachableFrame < FootClass::UNREACHABLE_FRAMES);
	}
	bool planned = Harvester_Survey(unit, building, grid);
	if (unit->UnreachableTarget == building && Frame - unit->UnreachableFrame < FootClass::UNREACHABLE_FRAMES) {
		return(false);
	}
	Cell here = unit->Center_Coord().As_Cell();
	if (!planned) {
		return(Map.Is_Same_Cell_Zone(here, building->Center_Coord().As_Cell(), unit->Class->MZone, unit->IsOnBridge, false, false));
	}
	return(HarvWait::Reachable(grid, HarvWait::Point{here.X, here.Y}));
}


/// <summary>
/// Describes a dock to the waiting planner (harvwait.h). The cells kept clear so the docked
/// harvester can come and go are the pad and the lane leading to it (x 2 to width + 1, y 0 to
/// 2 from the origin) and, when the approach cell itself is shut, the cells across both ends of
/// the bib column, the only ways left onto the pad.
/// </summary>
static HarvWait::Request Harvester_Wait_Request(UnitClass const * unit, BuildingClass const * building)
{
	Cell origin = building->Get_Cell();
	int width = building->Class->Width();
	int height = building->Class->Height();
	Cell approach = Harvester_Dock_Approach(building);
	Cell here = unit->Center_Coord().As_Cell();

	HarvWait::Request req;
	req.Footprint = HarvWait::Rect{origin.X, origin.Y, width, height};
	req.Pad = HarvWait::Point{origin.X + 2, origin.Y + 1};
	req.Mouth = HarvWait::Point{approach.X, approach.Y};
	req.Keep[0] = HarvWait::Rect{origin.X + 2, origin.Y, width, 3};
	req.KeepCount = 1;
	if (!Harvester_Cell_Open(unit, approach, Harvester_Zone(unit, building))) {
		req.Keep[1] = HarvWait::Rect{origin.X + width - 2, origin.Y - 1, 3, 1};
		req.Keep[2] = HarvWait::Rect{origin.X + width - 2, origin.Y + height, 3, 1};
		req.KeepCount = 3;
	}
	req.Self = HarvWait::Point{here.X, here.Y};
	return(req);
}


/// <summary>
/// True when the cell sits orthogonally adjacent to a ground railway or tunnel mouth, so queued
/// harvesters prefer waiting at least 1 cell back from grade crossings when other spots exist.
/// </summary>
static bool Harvester_Cell_Rail_Adjacent(Cell const & cell)
{
	static short const dx[4] = { 0, 1, 0, -1 };
	static short const dy[4] = { -1, 0, 1, 0 };
	for (int d = 0; d < 4; d++) {
		Cell const adj(static_cast<short>(cell.X + dx[d]), static_cast<short>(cell.Y + dy[d]));
		if (Map.Is_Valid(adj)) {
			LandType const land = Map[adj].Land_Type();
			if (land == LAND_RAILROAD || land == LAND_TUNNEL) {
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Could the harvester park on this cell now? It must be free of buildings, other objects and
/// Tiberium, not under a bridge, enterable, and not a waiting cell it recently failed to reach.
/// </summary>
static bool Harvester_Wait_Cell_Ok(UnitClass * unit, Cell const & cell)
{
	if (!Map.Is_Valid(cell) || !Map.In_Local_Radar(cell)) {
		return(false);
	}
	CellClass * cptr = &Map[cell];
	LandType const land = cptr->Land_Type();
	if (cptr == &BlubCell || cptr->Cell_Building() != NULL || cptr->IsUnderBridge || land == LAND_TIBERIUM
		|| (Rulesets::Is_Definitive() && (land == LAND_RAILROAD || land == LAND_TUNNEL))) {
		return(false);
	}
	for (ObjectClass * obj = cptr->Cell_Occupier(); obj != NULL; obj = obj->Next) {
		if (obj != unit) {
			return(false);
		}
	}
	if (cell != unit->Center_Coord().As_Cell()) {
		MoveType move = unit->Can_Enter_Cell(cptr);
		if (move != MOVE_OK && move != MOVE_CLOAK) {
			return(false);
		}
	}
	return(unit->UnreachableTarget != cptr || Frame - unit->UnreachableFrame >= FootClass::UNREACHABLE_FRAMES);
}


/// <summary>
/// Chooses where a harvester waits by a dock. By a dock it can reach (open), that is the free
/// cell nearest the pad along the ground, around structures, that leaves every way onto the pad
/// clear (HarvWait::Pick); by one it cannot reach, the free cell it can drive to nearest the
/// dock (HarvWait::Park). Cells other units of the house are heading for, and cells where its
/// harvesters already wait, are taken. The pad lane of every other refinery or weeder of the
/// house or an ally in the window is never stood on. With clear, no cell within HarvWait::CLEAR cells of
/// any such lane is used either.
/// </summary>
/// <returns>Returns with the cell to wait at, or CELL_NONE if none is suitable.</returns>
static Cell Harvester_Place(UnitClass * unit, BuildingClass const * building, HarvWait::Grid const & grid, bool open, bool clear)
{
	enum {MAX_BAYS = 32};
	if (!grid.Valid) {
		return(CELL_NONE);
	}
	HarvWait::Request req = Harvester_Wait_Request(unit, building);
	HarvWait::Rect const & area = grid.Area;
	bool claims[HarvWait::CELLS] = {};
	auto claim = [&area, &claims](Cell const & cell) {
		int x = cell.X - area.X;
		int y = cell.Y - area.Y;
		if (x >= 0 && y >= 0 && x < area.W && y < area.H) {
			claims[x + y * area.W] = true;
		}
	};
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * other = Units[i];
		if (other == NULL || other == unit || other->House != unit->House || !other->IsActive || other->IsInLimbo) {
			continue;
		}
		if (other->NavCom != NULL && Is_Target_Cell(other->NavCom)) {
			claim(static_cast<CellClass const *>(other->NavCom)->CellID);
		}
		if ((other->Class->IsToHarvest || other->Class->IsToVeinHarvest) && other->NavCom == NULL &&
			other->CurrentMission == MISSION_HARVEST && other->Status == HARVEST_FINDHOME) {
			claim(other->Center_Coord().As_Cell());
		}
	}
	bool lanes[HarvWait::CELLS] = {};
	HarvWait::Rect bays[MAX_BAYS];
	int bay_count = 0;
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * other = Buildings[i];
		if (other != NULL && clear && bay_count < MAX_BAYS && !other->IsInLimbo && unit->House->Is_Ally(other->House) && (other->Class->IsRefinery || other->Class->IsWeeder)) {
			Cell corner = other->Get_Cell();
			HarvWait::Rect lane = HarvWait::Lane_Of(HarvWait::Rect{corner.X, corner.Y, other->Class->Width(), other->Class->Height()});
			if (HarvWait::Lane_Reaches(lane, area)) {
				bays[bay_count++] = lane;
			}
		}
		if (other == NULL || other == building || other->IsInLimbo || !unit->House->Is_Ally(other->House) || (!other->Class->IsRefinery && !other->Class->IsWeeder)) {
			continue;
		}
		Cell corner = other->Get_Cell();
		int const x0 = std::max<int>(corner.X + 2, area.X);
		int const x1 = std::min<int>(corner.X + 2 + other->Class->Width(), area.X + area.W);
		int const y0 = std::max<int>(corner.Y, area.Y);
		int const y1 = std::min<int>(corner.Y + 3, area.Y + area.H);
		for (int y = y0; y < y1; y++) {
			for (int x = x0; x < x1; x++) {
				lanes[(x - area.X) + (y - area.Y) * area.W] = true;
			}
		}
	}
	auto claimed = [&area, &claims](int x, int y) { return(claims[(x - area.X) + (y - area.Y) * area.W]); };
	auto stand = [unit, &area, &lanes, &bays, &bay_count](int x, int y) {
		for (int b = 0; b < bay_count; b++) {
			if (HarvWait::Near_Lane(bays[b], HarvWait::Point{x, y})) {
				return(false);
			}
		}
		return(!lanes[(x - area.X) + (y - area.Y) * area.W] && Harvester_Wait_Cell_Ok(unit, Cell((short)x, (short)y)));
	};
	auto stand_rail_clear = [&stand](int x, int y) {
		return(stand(x, y) && !Harvester_Cell_Rail_Adjacent(Cell((short)x, (short)y)));
	};

	HarvWait::Point spot;
	if (open) {
		if (Rulesets::Is_Definitive() && HarvWait::Pick(grid, req, stand_rail_clear, claimed, spot) == HarvWait::Status::Ok) {
			return(Cell((short)spot.X, (short)spot.Y));
		}
		if (HarvWait::Pick(grid, req, stand, claimed, spot) != HarvWait::Status::Ok) {
			return(CELL_NONE);
		}
	} else {
		if (Rulesets::Is_Definitive() && HarvWait::Park(grid, req, stand_rail_clear, claimed, spot)) {
			return(Cell((short)spot.X, (short)spot.Y));
		}
		if (!HarvWait::Park(grid, req, stand, claimed, spot)) {
			return(CELL_NONE);
		}
	}
	return(Cell((short)spot.X, (short)spot.Y));
}


/// <summary>
/// Finds a spot to wait in line beside a refinery (Harvester_Place), surveying it first.
/// </summary>
/// <returns>Returns with the cell to wait at, or CELL_NONE if none is suitable.</returns>
static Cell Harvester_Wait_Cell(UnitClass * unit, BuildingClass * building)
{
	HarvWait::Grid grid;
	bool open = Harvester_Dock_Open(unit, building, grid);
	return(Harvester_Place(unit, building, grid, open, false));
}


/// <summary>
/// Is the harvester already standing somewhere fit to wait in line at this refinery (within
/// HarvWait::RADIUS rings of it, off building cells, Tiberium and bridges, and out of the cells
/// kept clear for the docking harvester)?
/// </summary>
static bool Harvester_Is_Waiting_Beside(UnitClass const * unit, BuildingClass const * building)
{
	Cell here = unit->Center_Coord().As_Cell();
	int ring = Harvester_Ring(here, building);
	if (ring < 1 || ring > HarvWait::RADIUS || !Map.Is_Valid(here)) {
		return(false);
	}
	CellClass const & cell = Map[here];
	LandType const land = cell.Land_Type();
	if (cell.Cell_Building() != NULL || land == LAND_TIBERIUM || cell.IsUnderBridge
		|| (Rulesets::Is_Definitive() && (land == LAND_RAILROAD || land == LAND_TUNNEL))) {
		return(false);
	}
	return(!HarvWait::Kept(Harvester_Wait_Request(unit, building), HarvWait::Point{here.X, here.Y}));
}


/// <summary>
/// Steps from the dock's pad to the cell along the ground; cells with no way to the pad come last.
/// </summary>
static int Harvester_Line_Ring(HarvWait::Grid const & grid, Cell const & cell)
{
	int ring = HarvWait::Ring_Of(grid, HarvWait::Point{cell.X, cell.Y});
	return(ring == HarvWait::UNREACHED ? HarvWait::CELLS : ring);
}


static bool Depot_Is_Waiting_For(UnitClass const * other, BuildingClass const * depot)
{
	return(other->IsActive && !other->IsInLimbo && other->NearbyObject == depot);
}


/// <summary>
/// Chooses the cell this vehicle waits at for a busy service depot: the free cell nearest the pad along the
/// ground that leaves the pad and the cells round the depot clear, and that no other waiting vehicle of the
/// house stands on or heads for (HarvWait::Pick).
/// </summary>
/// <returns>Returns the cell, or CELL_NONE when the line does not apply (outside the Definitive rules, a
/// depot too large to plan on, or no way to the pad) and the caller keeps the nearby cell.</returns>
Cell UnitClass::Depot_Wait_Cell(BuildingClass const * depot)
{
	if (!RuleGate::Depot_Waiting_Line() || Fetch_RTTI() != RTTI_UNIT || depot == NULL || depot->IsInLimbo) {
		return(CELL_NONE);
	}
	Cell origin = depot->Get_Cell();
	HarvWait::Rect footprint{origin.X, origin.Y, depot->Class->Width(), depot->Class->Height()};
	Cell centre = depot->Center_Coord().As_Cell();
	HarvWait::Point pad{centre.X, centre.Y};
	if (!footprint.Contains(pad)) {
		return(CELL_NONE);
	}
	int zone = Harvester_Zone(this, depot);
	HarvWait::Grid grid;
	bool planned = HarvWait::Survey(grid, footprint, pad, [this, zone, &footprint](int x, int y) {
		return(footprint.Contains(HarvWait::Point{x, y}) || Harvester_Cell_Open(this, Cell((short)x, (short)y), zone));
	});
	if (!planned) {
		return(CELL_NONE);
	}
	Cell exit = depot->Find_Exit_Cell(this);
	HarvWait::Point mouth = (exit != CELL_NONE) ? HarvWait::Point{exit.X, exit.Y} : HarvWait::Point{pad.X, footprint.Y + footprint.H};
	Cell here = Center_Coord().As_Cell();
	HarvWait::Request req = DepotWait::Make_Request(footprint, pad, mouth, HarvWait::Point{here.X, here.Y});

	HarvWait::Rect const & area = grid.Area;
	bool claims[HarvWait::CELLS] = {};
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * other = Units[i];
		if (other == NULL || other == this || !Depot_Is_Waiting_For(other, depot)) {
			continue;
		}
		Cell taken = other->Center_Coord().As_Cell();
		if (other->NavCom != NULL && Is_Target_Cell(other->NavCom)) {
			taken = static_cast<CellClass const *>(other->NavCom)->CellID;
		}
		int x = taken.X - area.X;
		int y = taken.Y - area.Y;
		if (x >= 0 && y >= 0 && x < area.W && y < area.H) {
			claims[x + y * area.W] = true;
		}
	}
	auto claimed = [&area, &claims](int x, int y) { return(claims[(x - area.X) + (y - area.Y) * area.W]); };
	auto stand = [this](int x, int y) { return(Harvester_Wait_Cell_Ok(this, Cell((short)x, (short)y))); };
	auto stand_rail_clear = [&stand](int x, int y) { return(stand(x, y) && !Harvester_Cell_Rail_Adjacent(Cell((short)x, (short)y))); };
	HarvWait::Point spot;
	if (Rulesets::Is_Definitive() && HarvWait::Pick(grid, req, stand_rail_clear, claimed, spot) == HarvWait::Status::Ok) {
		return(Cell((short)spot.X, (short)spot.Y));
	}
	if (HarvWait::Pick(grid, req, stand, claimed, spot) != HarvWait::Status::Ok) {
		return(CELL_NONE);
	}
	return(Cell((short)spot.X, (short)spot.Y));
}


/// <summary>
/// Is this vehicle first in the line for the depot? The house's vehicles sent to the depot while it was busy
/// and standing in its movement zone count, in the order they were sent (DepotWait::Ahead). A vehicle that
/// cannot reach the depot's zone is not in the line and always has its turn.
/// </summary>
bool UnitClass::Depot_Has_Turn(BuildingClass const * depot) const
{
	if (!RuleGate::Depot_Waiting_Line() || depot == NULL) {
		return(true);
	}
	Cell here = Center_Coord().As_Cell();
	Cell pad = depot->Center_Coord().As_Cell();
	if (!Map.Is_Same_Cell_Zone(here, pad, Class->MZone, false, false, false)) {
		return(true);
	}
	UnitClass const * on_pad = Map[pad].Cell_Unit();
	if (on_pad != NULL && on_pad != this) {
		return(false);
	}
	int distance = Distance(depot->Center_Coord());
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * other = Units[i];
		if (other == NULL || other == this || !Depot_Is_Waiting_For(other, depot)) {
			continue;
		}
		if (!Map.Is_Same_Cell_Zone(other->Center_Coord().As_Cell(), pad, other->Class->MZone, false, false, false)) {
			continue;
		}
		if (DepotWait::Ahead(other->DepotLineFrame, other->Distance(depot->Center_Coord()), other->Fetch_ID(), DepotLineFrame, distance, Fetch_ID())) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Does an order onto this allied service depot send the vehicle into its waiting line? True when the depot
/// is busy with another object but would otherwise take the vehicle: powered, not being built or sold, and the
/// vehicle not already on it. The mouse action and the order agree through this test.
/// </summary>
bool UnitClass::Depot_Can_Join_Line(BuildingClass const * depot) const
{
	if (!RuleGate::Depot_Waiting_Line() || depot == NULL || !depot->IsActive || depot->IsInLimbo || !depot->Class->IsCanUnitRepair) {
		return(false);
	}
	if (!depot->House->Is_Ally(this) || !House->Is_Ally(depot->House) || !depot->IsOn || depot->StunDuration > 0) {
		return(false);
	}
	if (depot->Mission == MISSION_CONSTRUCTION || depot->Mission == MISSION_DECONSTRUCTION || depot->BState == BSTATE_CONSTRUCTION) {
		return(false);
	}
	if (!depot->In_Radio_Contact() || depot->Contact_With_Whom() == this) {
		return(false);
	}
	return(Map[Center_Coord()].Cell_Building() != depot);
}


/// <summary>
/// Is the cell in, or within HarvWait::CLEAR cells of, the lane of a refinery or weeder of the house or
/// an ally? A harvester there is in somebody's way and does not wait on.
/// </summary>
static bool Harvester_Near_Bay(UnitClass const * unit, Cell const & here)
{
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * other = Buildings[i];
		if (other == NULL || other->IsInLimbo || !unit->House->Is_Ally(other->House) || (!other->Class->IsRefinery && !other->Class->IsWeeder)) {
			continue;
		}
		Cell corner = other->Get_Cell();
		HarvWait::Rect lane = HarvWait::Lane_Of(HarvWait::Rect{corner.X, corner.Y, other->Class->Width(), other->Class->Height()});
		if (HarvWait::Near_Lane(lane, HarvWait::Point{here.X, here.Y})) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Sends a harvester to its waiting cell by a dock (Harvester_Place). One already waiting
/// there (beside) only moves up, to a free cell nearer the pad along the ground (or, by a dock
/// it cannot reach, fewer rings from it).
/// </summary>
static void Harvester_Take_Place(UnitClass * unit, BuildingClass * dock, HarvWait::Grid const & grid, bool open, bool beside)
{
	Cell here = unit->Center_Coord().As_Cell();
	if (beside && Harvester_Near_Bay(unit, here)) {
		beside = false;
	}
	Cell spot = Harvester_Place(unit, dock, grid, open, true);
	if (spot == CELL_NONE && !beside) {
		spot = Harvester_Place(unit, dock, grid, open, false);
	}
	if (spot == CELL_NONE || spot == here) {
		return;
	}
	if (beside) {
		bool nearer = open ? (Harvester_Line_Ring(grid, spot) < Harvester_Line_Ring(grid, here)) : (Harvester_Ring(spot, dock) < Harvester_Ring(here, dock));
		if (!nearer) {
			return;
		}
	}
	unit->Assign_Destination(&Map[spot]);
}


/// <summary>
/// Determines whether this harvester may take the dock now. A harvester that is not standing
/// in the queue (it is just arriving) takes a free dock at once only when nobody is queued
/// for it; otherwise it joins the end of the line, so queued harvesters are never starved by
/// new arrivals. A harvester in the queue yields only to another queued harvester that is
/// ahead of it: fewer steps from the pad along the ground (grid, the dock's survey), then
/// nearer the dock approach (the queue cells are filled nearest-first, so that is arrival
/// order), then the lower ID.
/// </summary>
static bool Harvester_Is_First_In_Line(UnitClass const * unit, BuildingClass const * building, HarvWait::Grid const & grid)
{
	if (!Harvester_Is_Waiting_Beside(unit, building)) {
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass const * other = Units[i];
			if (other == NULL || other == unit || other->House != unit->House || !other->IsActive || other->IsInLimbo) {
				continue;
			}
			if (Harvester_Is_Waiting_For(other, building)) {
				return(false);
			}
		}
		return(true);
	}
	Cell approach = Harvester_Dock_Approach(building);
	Cell here = unit->Center_Coord().As_Cell();
	int myring = Harvester_Line_Ring(grid, here);
	int mine = Harvester_Path_Estimate(here, approach);

	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * other = Units[i];
		if (other == NULL || other == unit || other->House != unit->House || !other->IsActive || other->IsInLimbo) {
			continue;
		}
		if (!Harvester_Is_Waiting_For(other, building)) {
			continue;
		}
		Cell there = other->Center_Coord().As_Cell();
		int theirring = Harvester_Line_Ring(grid, there);
		int theirs = Harvester_Path_Estimate(there, approach);
		if (theirring < myring || (theirring == myring && (theirs < mine || (theirs == mine && other->Fetch_ID() < unit->Fetch_ID())))) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Frees a refinery whose radio contact no longer means anybody is using the dock, so the
/// harvesters queued for it are not kept waiting forever. That is the case when the partner
/// is gone (dead or in limbo), when the contact is one-sided (the partner talks to someone
/// else), or when the partner is a harvester that has finished with the dock and gone back
/// to harvesting without saying so (it only signs off when it next crosses a cell, so one
/// that left the pad and stopped would otherwise hold the dock), or one that is no longer in
/// the harvest, enter or unload mission and is not on the refinery (a guard order, say). A
/// harvester still docking, unloading or just granted the dock is left alone.
/// </summary>
static void Harvester_Release_Stale_Dock(BuildingClass * building)
{
	TechnoClass * contact = building->Contact_With_Whom();
	if (contact == NULL) {
		return;
	}
	if (!contact->IsActive || contact->IsInLimbo || contact->Strength <= 0 || contact->Contact_With_Whom() != building) {
		building->Radio_Off();
		return;
	}
	if (contact->RTTI != RTTI_UNIT) {
		return;
	}
	UnitClass * unit = static_cast<UnitClass *>(contact);
	if (unit->Class == NULL || (!unit->Class->IsToHarvest && !unit->Class->IsToVeinHarvest)) {
		return;
	}
	bool const on_dock = (building->Class->IsAerialRefinery && unit->Is_Aerial_Perched()
		&& Point2D(unit->PositionCoord).Distance_To(Point2D(building->Docking_Coord())) <= 96)
		|| Map[unit->Center_Coord().As_Cell()].Cell_Building() == building;
	if (unit->CurrentMission == MISSION_HARVEST && !unit->IsDumping &&
		unit->MissionQueue != MISSION_ENTER && unit->MissionQueue != MISSION_UNLOAD &&
		unit->Status != HARVEST_FINDHOME && unit->Status != HARVEST_HEADINGHOME &&
		!on_dock) {
		unit->Transmit_Message(RADIO_OVER_OUT);
		return;
	}
	MissionType current = unit->CurrentMission;
	MissionType queued = unit->MissionQueue;
	if (!unit->IsDumping &&
		current != MISSION_HARVEST && current != MISSION_ENTER && current != MISSION_UNLOAD &&
		queued != MISSION_HARVEST && queued != MISSION_ENTER && queued != MISSION_UNLOAD &&
		!on_dock) {
		unit->Transmit_Message(RADIO_OVER_OUT);
	}
}


/// <summary>
/// Is the harvester holding still after a failed route (Harvester_No_Route)? It waits three
/// seconds before it chooses again, so a way that stays shut costs one path search per pause.
/// </summary>
static bool Harvester_Route_Resting(UnitClass const * unit)
{
	return(unit->NavCom == NULL && unit->UnreachableTarget != NULL && Frame - unit->UnreachableFrame < TICKS_PER_SECOND * 3);
}


/// <summary>
/// Runs one step of the Red Alert 2 style refinery choice for a harvester heading home.
/// The best refinery it can drive to is (re)chosen every time, so a harvester switches when
/// its refinery is lost, built in or a nearer one frees up. If the choice is free and this
/// harvester is first in line, radio contact is established. Otherwise the harvester parks by
/// it to wait its turn; when no refinery can be reached, it parks as near the best one as it
/// can get and docks once a way opens. A negative HarvesterDockID (the player's choice) pins
/// the refinery while it remains and can be reached.
/// </summary>
/// <returns>Returns true if radio contact with the refinery has been established.</returns>
static void Harvester_Fly_To_Holding_Hover(UnitClass * unit, BuildingClass const * dock)
{
	if (unit == NULL || dock == NULL) {
		return;
	}
	Coord const pad = dock->Docking_Coord();
	Coord const center = dock->Center_Coord();
	int dx = 0;
	int dy = 0;
	AirHarv::Holding_Hover_Coord_Offset(unit->Fetch_ID(), pad.X - center.X, pad.Y - center.Y, dx, dy);
	Coord hold = pad;
	hold.X += dx;
	hold.Y += dy;
	unit->Engage_Aerial_Flight(hold, false, true);
}


static bool Harvester_Seek_Dock(UnitClass * unit)
{
	if (Harvester_Route_Resting(unit)) {
		return(false);
	}
	int previous = unit->HarvesterDockID;
	bool forced = (previous < 0);
	bool open = false;
	HarvWait::Grid grid;
	BuildingClass * dock = NULL;
	if (forced) {
		dock = Harvester_Dock_By_ID(unit, previous);
		if (dock != NULL && !Harvester_Dock_Open(unit, dock, grid)) {
			dock = NULL;
		}
		forced = (dock != NULL);
		open = forced;
	}
	if (dock == NULL) {
		dock = Harvester_Best_Dock(unit, grid, open);
	}
	if (dock == NULL) {
		unit->HarvesterDockID = 0;
		return(false);
	}

	int id = dock->Fetch_ID();
	unit->HarvesterDockID = forced ? -id : id;

	if (unit->Is_Aerial_Harvester() && dock->Class->IsAerialRefinery) {
		if (dock->Contact_With_Whom() != unit) {
			Harvester_Release_Stale_Dock(dock);
		}
		if (open && !dock->In_Radio_Contact() &&
			unit->Transmit_Message(RADIO_CAN_LOAD, dock) == RADIO_ROGER &&
			unit->Transmit_Message(RADIO_HELLO, dock) == RADIO_ROGER) {
			if (unit->Engage_Aerial_Flight(dock->Docking_Coord(), true, false)) {
				unit->NavCom = dock;
				unit->IsToPathAroundBlockage = false;
				unit->BlockagePathDelay = Rule->BlockagePathDelay;
				unit->PathDelay = 0;
			}
			return(true);
		}
		Harvester_Fly_To_Holding_Hover(unit, dock);
		return(false);
	}

	if (open) {
		if (dock->Contact_With_Whom() != unit) {
			Harvester_Release_Stale_Dock(dock);
		}

		if (Harvester_Is_First_In_Line(unit, dock, grid) &&
			unit->Transmit_Message(RADIO_CAN_LOAD, dock) == RADIO_ROGER &&
			unit->Transmit_Message(RADIO_HELLO, dock) == RADIO_ROGER) {
			return(true);
		}
	}

	/*
	**	Wait in line by the refinery, clear of the dock pad and its lane. Only (re)position
	**	when idle, or when the choice of refinery just changed (the old waiting spot belongs
	**	to the other refinery); an idle harvester already waiting beside it only moves up.
	*/
	bool switched = (std::abs(previous) != id);
	bool idle = (unit->NavCom == NULL);
	bool beside = Harvester_Is_Waiting_Beside(unit, dock);
	if (idle || (switched && !beside)) {
		Harvester_Take_Place(unit, dock, grid, open, beside);
	}
	return(false);
}


/// <summary>
/// Sends a harvester toward Tiberium using the progressively widening search.
/// </summary>
/// <returns>Returns true if the harvester is already standing on Tiberium.</returns>
static bool Harvester_Goto_Tiberium(UnitClass * unit, int rad)
{
	if (unit->NavCom != NULL) {
		return(false);
	}
	Cell cell = unit->Search_For_Tiberium_Progressive(rad);
	if (cell == CELL_NONE || !Map.In_Local_Radar(cell)) {
		return(false);
	}

	/*
	**	Field memory: the cell chosen is in the field this harvester now works (the search
	**	only leaves the remembered field once it is spent).
	*/
	unit->Set_Harvest_Field(cell);

	if (cell == unit->Center_Coord().As_Cell()) {
		return(true);
	}
	unit->Assign_Destination(&Map[cell]);
	return(false);
}


/// <summary>
/// Determines whether the harvester's navigation target is a Tiberium cell, which is how a
/// player's "harvest here" order shows up while the harvest mission is already running.
/// </summary>
static bool Harvester_Heading_To_Tiberium(UnitClass const * unit)
{
	if (!unit->Class->IsToHarvest || unit->NavCom == NULL || !Is_Target_Cell(unit->NavCom)) {
		return(false);
	}
	return(static_cast<CellClass *>(unit->NavCom)->Land_Type() == LAND_TIBERIUM);
}


/// <summary>
/// Do this house's harvesters wait for storage room? A human player's house does, and so does a
/// computer held to the same storage rule (AIBaseControl::Bound_By_Storage); a classic computer
/// in skirmish is paid outright (HouseClass::Harvested), and one in a campaign unloads as in the original.
/// </summary>
static bool Harvester_Waits_For(HouseClass const * house)
{
	return(TiberiumStorage::Harvester_Waits_For_Storage(Rule->IsTiberiumStorage, house->Is_Human_Player(), AIBaseControl::Bound_By_Storage(house)));
}


/// <summary>
/// Does this aerial harvester dock at an aerial refinery (CAPLAT*), which converts overflow
/// Tiberium directly into credits once owner silos are full?
/// </summary>
static bool Aerial_Harvester_Uses_Overflow_Dock(UnitClass const * unit)
{
	if (unit == NULL || unit->Class == NULL || !unit->Class->IsAerialHarvester) {
		return(false);
	}
	TechnoClass const * contact = unit->Contact_With_Whom();
	if (contact != NULL && contact->RTTI == RTTI_BUILDING) {
		BuildingClass const * b = static_cast<BuildingClass const *>(contact);
		if (b->Class != NULL && b->Class->IsAerialRefinery) {
			return(true);
		}
	}
	for (int i = 0; i < unit->Class->Dock.Count(); i++) {
		if (unit->Class->Dock[i] != NULL && unit->Class->Dock[i]->IsAerialRefinery) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Has the harvester's house nowhere left to put Tiberium? Only a house that waits for storage counts.
/// </summary>
static bool Harvester_Storage_Full(UnitClass const * unit)
{
	if (!RuleGate::Harvester_Waits_For_Storage() || !unit->Class->IsToHarvest) {
		return(false);
	}
	if (AirHarv::Bypasses_Storage_Wait(unit->Class->IsAerialHarvester, Aerial_Harvester_Uses_Overflow_Dock(unit))) {
		return(false);
	}
	HouseClass * house = unit->House;
	if (!Harvester_Waits_For(house)) {
		return(false);
	}
	return(house->Tiberium.Get_Total_Amount() >= house->Capacity);
}


/// <summary>
/// Has the harvester's house too little room for the whole load it carries? Such a harvester does not
/// dock: one bail of room would send each queued harvester round the bay for nothing.
/// </summary>
static bool Harvester_Storage_Short(UnitClass const * unit)
{
	if (AirHarv::Bypasses_Storage_Wait(unit->Class->IsAerialHarvester, Aerial_Harvester_Uses_Overflow_Dock(unit))) {
		return(false);
	}
	if (!Harvester_Storage_Full(unit)) {
		HouseClass * house = unit->House;
		return(RuleGate::Harvester_Waits_For_Storage() && unit->Class->IsToHarvest && Harvester_Waits_For(house) &&
			HarvWait::Room_Short(house->Tiberium.Get_Total_Amount(), house->Capacity, unit->Storage.Get_Total_Amount()));
	}
	return(true);
}


/// <summary>
/// Parks a harvester in the waiting line by its refinery, clear of every refinery lane, while its house
/// has no storage room. It keeps its dock choice, so it counts in the line (Harvester_Is_Waiting_For) and
/// the order it docks in is the order of the line when room comes. A load too big for the silos ever
/// is not waited for.
/// </summary>
/// <returns>The delay before the harvest mission looks again.</returns>
static int Harvester_Wait_For_Storage(UnitClass * unit)
{
	if (!Harvester_Route_Resting(unit)) {
		HarvWait::Grid grid;
		bool open = false;
		BuildingClass * dock = NULL;
		int previous = unit->HarvesterDockID;

		// The dock is not chosen again while it lasts: a harvester driving between lines counts in neither, so
		// rechoosing every second would send waiters back and forth between two refineries.
		if (previous != 0) {
			dock = Harvester_Dock_By_ID(unit, previous);
			if (dock != NULL && Harvester_Dock_Open(unit, dock, grid)) {
				open = true;
			} else {
				dock = NULL;
			}
		}
		if (dock == NULL && (unit->NavCom == NULL || previous == 0)) {
			dock = Harvester_Best_Dock(unit, grid, open);
		}
		if (dock != NULL) {
			unit->HarvesterDockID = (std::abs(previous) == dock->Fetch_ID()) ? previous : dock->Fetch_ID();
			if (unit->Is_Aerial_Harvester() && dock->Class->IsAerialRefinery) {
				Harvester_Fly_To_Holding_Hover(unit, dock);
			} else if (unit->NavCom == NULL) {
				Harvester_Take_Place(unit, dock, grid, open, Harvester_Is_Waiting_Beside(unit, dock));
			}
		}
	}
	return(TICKS_PER_SECOND);
}


/// <summary>
/// Reports whether a failed Basic_Path belongs to a harvester heading home or docking at a refinery
/// that Harvester_No_Route handles immediately instead of waiting on PathDelay retries.
/// </summary>
bool UnitClass::Is_Aerial_Harvester(void) const
{
	return Class != NULL && Class->IsAerialHarvester;
}


static AirHarvLocomotionClass * Active_Air_Harv_Loco(UnitClass const * unit)
{
	if (unit == NULL || unit->Locomotion == NULL) {
		return NULL;
	}
	IPersistPtr persist(unit->Locomotion);
	CLSID clsid = CLSID_NULL;
	if (persist != NULL && SUCCEEDED(persist->GetClassID(&clsid)) && clsid == CLSID_AirHarvLocomotion) {
		return dynamic_cast<AirHarvLocomotionClass *>(unit->Locomotion.GetInterfacePtr());
	}
	return NULL;
}


bool UnitClass::Is_Aerial_Flight_Active(void) const
{
	return Active_Air_Harv_Loco(this) != NULL;
}


bool UnitClass::Is_Aerial_Perched(void) const
{
	AirHarvLocomotionClass const * air = Active_Air_Harv_Loco(this);
	return air != NULL && air->Is_Perched();
}


bool UnitClass::Engage_Aerial_Flight(Coord const & dest, bool dock_landing, bool holding_hover)
{
	if (!Is_Aerial_Harvester() || dest == COORD_NONE) {
		return false;
	}
	AirHarvLocomotionClass * air = Active_Air_Harv_Loco(this);
	if (air == NULL) {
		ILocomotionPtr flyer = Create_Locomotor(CLSID_AirHarvLocomotion);
		if (flyer == NULL) {
			return false;
		}
		flyer->Link_To_Object(this);
		IPiggybackPtr piggy(flyer);
		if (piggy == NULL || FAILED(piggy->Begin_Piggyback(Locomotion))) {
			return false;
		}
		Locomotion = flyer;
		air = dynamic_cast<AirHarvLocomotionClass *>(Locomotion.GetInterfacePtr());
		if (air == NULL) {
			return false;
		}
	}
	air->Fly_To(dest, dock_landing, holding_hover);
	return true;
}


bool UnitClass::Unlimbo_On_Aerial_Dock(BuildingClass * dock)
{
	if (dock == NULL || !Is_Aerial_Harvester() || !dock->Class->IsAerialRefinery) {
		return false;
	}
	Coord const pad = dock->Docking_Coord();
	Coord const center = dock->Center_Coord();
	Dir256 const pad_dir = static_cast<Dir256>(AirHarv::Pad_Landing_Dir256(pad.X - center.X, pad.Y - center.Y));
	ScenarioInit++;
	bool const ok = Unlimbo(pad, pad_dir);
	ScenarioInit--;
	if (!ok) {
		return false;
	}
	// Pick up from LAYER_GROUND before piggybacking AirHarvLocomotion (LAYER_TOP), or OccupierPtr leaks this pointer.
	Mark(MARK_UP);
	ILocomotionPtr flyer = Create_Locomotor(CLSID_AirHarvLocomotion);
	if (flyer != NULL) {
		flyer->Link_To_Object(this);
		IPiggybackPtr piggy(flyer);
		if (piggy != NULL && SUCCEEDED(piggy->Begin_Piggyback(Locomotion))) {
			Locomotion = flyer;
			if (AirHarvLocomotionClass * air = dynamic_cast<AirHarvLocomotionClass *>(Locomotion.GetInterfacePtr())) {
				air->Begin_Perched(pad);
			}
		}
	}
	Set_Coord(pad);
	Mark(MARK_DOWN);
	Map.Submit(this);
	return true;
}


bool UnitClass::Can_Handle_Harvester_No_Route(void) const
{
	if (Rule->HarvesterQueuePenalty <= 0 || (!Class->IsToHarvest && !Class->IsToVeinHarvest)) {
		return(false);
	}

	TechnoClass * contact = Contact_With_Whom();
	bool const docked = (contact != NULL && contact->RTTI == RTTI_BUILDING
		&& Harvester_Is_Dock_Type(this, static_cast<BuildingClass *>(contact)->Class));
	bool const entering = (docked && (CurrentMission == MISSION_ENTER || MissionQueue == MISSION_ENTER)
		&& (MissionQueue == MISSION_NONE || MissionQueue == MISSION_ENTER));
	bool const homeward = (CurrentMission == MISSION_HARVEST && MissionQueue == MISSION_NONE
		&& (Status == HARVEST_FINDHOME || Status == HARVEST_HEADINGHOME));
	return(entering || homeward);
}


/// <summary>
/// Handles a failed route (FootClass::Basic_Path) for a harvester heading home or entering its
/// refinery under the Definitive queue. Instead of the original drop to guard, it stays in (or
/// goes back to) the harvest mission, gives up the dock if it held it, and avoids that refinery
/// or waiting cell for UNREACHABLE_FRAMES, so the queue sends it to the next nearest cell or
/// refinery. Any other route failure is left to the original handling.
/// </summary>
/// <returns>Returns true if the failure was handled here.</returns>
bool UnitClass::Harvester_No_Route(Cell const & cell)
{
	if (!Can_Handle_Harvester_No_Route()) {
		return(false);
	}

	TechnoClass * contact = Contact_With_Whom();
	BuildingClass * dock = (contact != NULL && contact->RTTI == RTTI_BUILDING
		&& Harvester_Is_Dock_Type(this, static_cast<BuildingClass *>(contact)->Class))
		? static_cast<BuildingClass *>(contact)
		: NULL;
	bool const entering = (dock != NULL && (CurrentMission == MISSION_ENTER || MissionQueue == MISSION_ENTER)
		&& (MissionQueue == MISSION_NONE || MissionQueue == MISSION_ENTER));

	BuildingClass * target = dock;
	if (!entering) {
		target = Map.Is_Valid(cell) ? Map[cell].Cell_Building() : NULL;
		if (target != NULL && !Harvester_Is_Dock_Type(this, target->Class)) {
			target = NULL;
		}
	}
	if (target != NULL) {
		UnreachableTarget = target;
		UnreachableFrame = Frame;
	} else if (Map.Is_Valid(cell)) {
		UnreachableTarget = &Map[cell];
		UnreachableFrame = Frame;
	}

	if (dock != NULL) {
		Transmit_Message(RADIO_OVER_OUT);
	}
	DebugString("[HARV] %s %d has no route to %s at %d,%d\n", Class->Name(), Fetch_ID(),
		target != NULL ? target->Class->Name() : "its waiting cell", (int)cell.X, (int)cell.Y);
	if (entering) {
		Assign_Mission(MISSION_HARVEST);
	}
	return(true);
}


/***********************************************************************************************
 * UnitClass::Mission_Harvest -- Handles the harvesting process used by harvesters.            *
 *                                                                                             *
 *    This is the AI process used by harvesters when they are doing their harvesting action.   *
 *    This entails searching for nearby Tiberium, heading there, harvesting, and then          *
 *    returning to a refinery for unloading.                                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay before calling this routine again.                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *   06/21/1995 JLB : Force guard mode if no Tiberium found.                                   *
 *   09/28/1995 JLB : Aborts harvesting if there are no more refineries.                       *
 *=============================================================================================*/
static bool Has_Active_Matching_Dock(UnitClass const * unit)
{
	if (unit == NULL || unit->House == NULL || unit->Class == NULL) {
		return(false);
	}
	for (int i = 0; i < unit->Class->Dock.Count(); i++) {
		if (unit->House->ABQuantity.Value(unit->Class->Dock[i]->HeapID) > 0) {
			return(true);
		}
	}
	if (unit->Is_Aerial_Harvester() && unit->House->Class != NULL && unit->House->Class->IsMultiplayPassive) {
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (Harvester_Dock_Usable(const_cast<UnitClass *>(unit), b)) {
				return(true);
			}
		}
	}
	return(false);
}


int UnitClass::Do_MISSION_HARVEST(void)
{
	int i;

	enum {
		LOOKING,
		HARVESTING,
		FINDHOME,
		HEADINGHOME,
		GOINGTOIDLE,
	};

	/*
	**	A non-harvesting type unit will just sit still if it is given the harvest mission. This
	**	allows combat units to act "brain dead".
	*/
	if (!Class->IsToHarvest && !Class->IsToVeinHarvest) return(TICKS_PER_SECOND*30);

	if (Class->Dock.Count() == 0 && !House->Is_Human_Player()) {
		Assign_Mission(MISSION_GUARD);
		return(1);
	}

	// A "new" computer's harvester that fled a raid waits at home until the shooter has gone (aidefend.h).
	if (AIDefend::Harvester_Held(this)) return(TICKS_PER_SECOND);

	if (OpportunityFire::Allows_Scan(TClass->IsOpportunityFire, TarCom != NULL, TClass->IsCanPassiveAcquire, Team != NULL && Team->Class->IsSuicide)) {
		Target_Something_Nearby(Get_Coord(), THREAT_RANGE);
	}

	/*
	**	If there are no more refineries, then drop into guard mode.
	*/
	bool const aerial_has_dock = Class->IsAerialHarvester && Has_Active_Matching_Dock(this);
	for (i = 0; i < Class->Dock.Count(); i++) {

			if (!aerial_has_dock) {
				int const dock_count = Class->IsAerialHarvester
					? House->ABQuantity.Value(Class->Dock[i]->HeapID)
					: House->BQuantity.Value(Class->Dock[i]->HeapID);
				if (dock_count <= 0) {
					continue;
				}
			}

	switch (Status) {

		/*
		**	Go and find a Tiberium field to harvest.
		*/
		case LOOKING:

			/*
			**	A refinery choice only matters while heading home. A negative choice is the
			**	player's order to unload at that refinery (the harvester was sent to one that
			**	was busy), so honor it now unless the player has since pointed at Tiberium.
			*/
			if (HarvesterDockID != 0) {
				if (HarvesterDockID < 0 && Rule->HarvesterQueuePenalty > 0 && !Harvester_Heading_To_Tiberium(this) && Harvester_Dock_By_ID(this, HarvesterDockID) != NULL) {
					Status = FINDHOME;
					return(1);
				}
				HarvesterDockID = 0;
			}

			if (Class->IsToVeinHarvest) {
				if (Weed_Load() == 1) {
					Status = FINDHOME;
					return(1);
				}
			}

			/*
			**	When full of tiberium, just skip to finding a free refinery
			**	to unload at.
			*/
			else if (Tiberium_Load() >= 1) {
				Status = FINDHOME;
				return(1);
			}

			{

				/*
				**	Look for ore where we last found some - mine the same patch
				*/
				bool hastarget = true;
				if (ArchiveTarget != NULL && Rule->IsHarvesterAutoSeek && Class->IsToHarvest &&
					Is_Target_Cell(ArchiveTarget) && ArchiveTarget != &BlubCell &&
					static_cast<CellClass *>(ArchiveTarget)->Land_Type() == LAND_TIBERIUM) {

					/*
					**	Field memory: a remembered Tiberium cell names the field to go back to;
					**	the search picks the best cell left in it.
					*/
					Set_Harvest_Field(static_cast<CellClass *>(ArchiveTarget)->CellID);
					ArchiveTarget = 0;
				}
				if (ArchiveTarget != NULL) {
					Assign_Destination(ArchiveTarget);
					ArchiveTarget = 0;
					hastarget = false;
				}
				IsHarvesting = false;
				bool ok = false;
				if (Class->IsToVeinHarvest) {
					ok = Goto_Weed(Rule->TiberiumLongScan / CELL_LEPTON_W);
				} else if (Rule->IsHarvesterAutoSeek) {
					ok = Harvester_Goto_Tiberium(this, Rule->TiberiumLongScan / CELL_LEPTON_W);
				} else {
					ok = Goto_Tiberium(Rule->TiberiumLongScan / CELL_LEPTON_W, hastarget);
				}
				if (ok) {
					if (HarvesterRetry::Should_Clear_Tiberium_Short(ok, Class->IsToHarvest)) {
						House->IsTiberiumShort = false;
					}
					if (Rule->IsHarvesterAutoSeek) {
						IsUseless = false;
					}
					IsHarvesting = true;
					Set_Rate(2);
					Set_Stage(0);
					Status = HARVESTING;
					return(1);
				} else {

					/*
					**	If the harvester isn't on Tiberium and it is not heading toward Tiberium, then
					**	force it to go into guard mode. This will prevent the harvester from repeatedly
					**	searching for Tiberium.
					*/
					if (NavCom == NULL) {

						/*
						**	If the archive target is legal, then head there since it is presumed
						**	that the archive target points to the last place it harvested at. This might
						**	solve the case where the harvester gets stuck and can't find Tiberium just because
						**	it is greater than 32 squares away.
						*/
						if (ArchiveTarget != NULL) {
							Assign_Destination(ArchiveTarget);
						} else if (HarvesterRetry::Should_Deliver_Partial_Load(
								Rule->IsHarvesterAutoSeek,
								Class->IsToHarvest,
								Class->IsToVeinHarvest,
								Class->IsToHarvest ? Tiberium_Load() : Weed_Load())) {

							/*
							**	Nothing left to harvest anywhere: deliver the partial load
							**	rather than sitting on it.
							*/
							Status = FINDHOME;
							return(1);
						} else {
							Status = GOINGTOIDLE;
							IsUseless = true;
							if (Class->IsToHarvest) {
								House->IsTiberiumShort = true;
							}
							return(TICKS_PER_SECOND*7);
						}
					} else {
						IsUseless = false;
					}
				}
			}
			break;

		/*
		**	Harvest at current location until full or Tiberium exhausted.
		*/
		case HARVESTING:
			if (Fetch_Rate() == 0) {
				Set_Stage(0);
				Set_Rate(Rule->HarvesterLoadRate);
			}

			if (Fetch_Stage() < ARRAY_SIZE(Harvester_Load_List)+1) return(1);
			if (!Harvesting()) {
				IsHarvesting = false;
				if ((Class->IsToHarvest && Tiberium_Load() == 1) || (Class->IsToVeinHarvest && Weed_Load() == 1)) {
					Status = FINDHOME;
					Cell cell;
					if (Class->IsToHarvest && Rule->IsHarvesterAutoSeek && Has_Field_Memory()) {

						/*
						**	Field memory: come back to the field being worked. The choice of cell
						**	(or of a new field, should this one be spent by then) is made when
						**	the harvester sets out again.
						*/
						if (Get_Harvest_Field() == CELL_NONE) {
							Set_Harvest_Field(Center_Coord().As_Cell());
						}
						cell = CELL_NONE;
					} else if (Class->IsToHarvest && Rule->IsHarvesterAutoSeek) {

						/*
						**	Remember where to come back to; if this field is spent, that is
						**	the next nearest field (anywhere on the map).
						*/
						cell = Search_For_Tiberium_Progressive(Rule->TiberiumLongScan / CELL_LEPTON_W);
					} else if (Class->IsToHarvest) {
						cell = Search_For_Tiberium(Rule->TiberiumShortScan / CELL_LEPTON_W);
					} else {
						cell = Search_For_Weed(Rule->TiberiumShortScan / CELL_LEPTON_W);
					}
					if (cell != CELL_NONE) {
						ArchiveTarget = &Map[cell];
					} else {
						ArchiveTarget = NULL;
					}
				} else {
					bool ok;
					if (Class->IsToHarvest && Rule->IsHarvesterAutoSeek) {

						/*
						**	Patch spent but not full yet: move on to the next nearest Tiberium,
						**	widening the search as needed, before thinking about going home.
						*/
						ok = Harvester_Goto_Tiberium(this, Rule->TiberiumLongScan / CELL_LEPTON_W);
					} else if (Class->IsToHarvest) {
						ok = Goto_Tiberium(Rule->TiberiumShortScan / CELL_LEPTON_W);
					} else {
						ok = Goto_Weed(Rule->TiberiumShortScan / CELL_LEPTON_W);
					}
					if (!ok && NavCom == NULL)	{
						ArchiveTarget = NULL;
						Status = FINDHOME;
					} else {
						Status = HARVESTING;
						IsHarvesting = true;
					}
				}
				return(1);
			}
			return(1);
//			return(TICKS_PER_SECOND*Rule->OreDumpRate);

		/*
		**	Find and head to refinery.
		*/
		case FINDHOME:
			if (Harvester_Storage_Short(this)) {
				return(Harvester_Wait_For_Storage(this));
			}
			if (Rule->HarvesterQueuePenalty > 0) {

				/*
				**	The player pointed this harvester at Tiberium: an empty-ish harvester goes
				**	to harvest it, a full one remembers it as the place to return to.
				*/
				if (Harvester_Heading_To_Tiberium(this)) {
					if (Tiberium_Load() < 1) {
						HarvesterDockID = 0;
						Status = LOOKING;
						return(1);
					}
					Set_Harvest_Field(static_cast<CellClass *>(NavCom)->CellID);
					ArchiveTarget = NavCom;
				}

				/*
				**	Red Alert 2 style: choose the refinery by distance plus queue length,
				**	re-evaluating every pass, and wait in line beside it when it is busy.
				*/
				if (Harvester_Seek_Dock(this)) {

					/*
					**	Docking granted: switch to the enter mission at once. Waiting a mission
					**	tick would let a cell crossing in between sign the harvester off from
					**	the refinery again (Per_Cell_Process drops refinery contact outside
					**	the enter/unload missions), leaving the dock seemingly taken.
					*/
					Status = HEADINGHOME;
					Assign_Mission(MISSION_ENTER);
					return(1);
				}
				break;
			}

			if (NavCom == NULL) {

				/*
				**	Find nearby refinery and head to it?
				*/
				BuildingClass * nearest = NULL;

				for (i = 0; i < Class->Dock.Count(); i++) {
					nearest = Find_Docking_Bay(Class->Dock[i], false);
					if (nearest != NULL) {
						break;
					}
				}

				/*
				**	Since the refinery said it was ok to load, establish radio
				**	contact with the refinery and then await docking orders.
				*/
				if (nearest != NULL && Transmit_Message(RADIO_HELLO, nearest) == RADIO_ROGER) {
					Status = HEADINGHOME;
///					if (nearest->House == PlayerPtr && (PlayerPtr->Capacity - PlayerPtr->Tiberium) < 300 && PlayerPtr->Capacity > 500 && (PlayerPtr->ActiveBScan & (STRUCTF_REFINERY | STRUCTF_CONST))) {
///						Speak(VOX_NEED_MO_CAPACITY);
///					}
				} else {
					ScenarioInit++;
					nearest = NULL;
					for (i = 0; i < Class->Dock.Count(); i++) {
						nearest = Find_Docking_Bay(Class->Dock[i], false);
						if (nearest != NULL) {
							break;
						}
					}
					ScenarioInit--;
					if (nearest != NULL) {
						if (Distance_To(nearest) > 3 * CELL_LEPTON) {
							Cell cell = Cell(nearest->Get_Coord());
							Cell nearby = Map.Nearby_Location(Cell(nearest->Get_Coord()), SPEED_WHEEL, Map.Get_Cell_Zone(cell, Class->MZone), Class->MZone, false, Point2D(1, 1), false, true, false, false);
							if (nearby != CELL_NONE) {
								Assign_Destination(&Map[nearby]);
							} else {
								Assign_Destination(NULL);
							}
						}
					}
				}
			}
			break;

		/*
		**	In communication with refinery so that it will successfully dock and
		**	unload. If, for some reason, radio contact was lost, then hunt for
		**	another refinery to unload at.
		*/
		case HEADINGHOME:
			Assign_Mission(MISSION_ENTER);
			return(1);

		/*
		**	The harvester has nothing to do. There is no Tiberium nearby and
		**	no where to go.
		*/
		case GOINGTOIDLE:
			if (HarvesterRetry::Should_Retry_From_Idle(
					Rule->IsHarvesterAutoSeek,
					Class->IsToHarvest,
					Class->IsToVeinHarvest,
					Has_Active_Matching_Dock(this))) {

				/*
				**	Red Alert 2 style: an out-of-work harvester never gives up. It clears the
				**	refinery pad and looks again from time to time, so it resumes by itself
				**	when Tiberium grows back or new fields come within reach.
				*/
				BuildingClass * pad = Map[(Coord const &)PositionCoord].Cell_Building();
				if (pad != NULL && NavCom == NULL && (pad->Class->IsRefinery || pad->Class->IsWeeder)) {
					Assign_Destination(&Map[Nearby_Location(pad)]);
				}
				Status = LOOKING;
				return(TICKS_PER_SECOND*10);
			}
			if (IsUseless) {
				if (Rule->RepairBay != NULL && House->BQuantity.Value(Rule->RepairBay->HeapID) > 0) {
					Assign_Mission(MISSION_REPAIR);
				} else {
					Assign_Mission(MISSION_HUNT);
				}
			}
			BuildingClass *bptr = Map[(Coord const &)PositionCoord].Cell_Building();
			if (bptr != NULL) {
				if (bptr->Class->IsRefinery || bptr->Class->IsWeeder) {
					Assign_Destination(&Map[Nearby_Location(bptr)]);
				}
			}
			Assign_Mission(MISSION_GUARD);
			break;

	}
	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));

	}

	Assign_Mission(MISSION_GUARD);
	return(1);
}


/***********************************************************************************************
 * UnitClass::Mission_Hunt -- This is the AI process for aggressive enemy units.               *
 *                                                                                             *
 *    Computer controlled units must be intelligent enough to find enemies as well as to       *
 *    attack them. This AI process will handle both the simple attack process as well as the   *
 *    scanning for enemy units to attack.                                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay before calling this routine again.                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
int UnitClass::Do_MISSION_HUNT(void)
{
	/*
	**	Computer-owned limpet drones whose mine has ProximityMine=yes lay it on the approach to
	**	their own base: travel to a point one third of the way from the base center toward the
	**	current enemy's base (jittered +/-2 cells with the sim RNG, drawn in a fixed order), then
	**	deploy at the nearest legal spot. Uses only the existing Status field, so nothing new is
	**	saved. Without the key the original hunt below applies.
	*/
	if (Class->IsLimpetDrone && Class->DeploysInto != NULL && Class->DeploysInto->IsLimpetMine && Class->DeploysInto->IsProximityMine && !House->Is_Human_Player()) {
		enum {
			LM_PICK,
			LM_TRAVEL,
			LM_FIND_SPOT,
			LM_WAITING
		};

		switch (Status) {
			case LM_PICK: {
				Status = LM_FIND_SPOT;
				Cell here = Center_Coord().As_Cell();
				Cell own = here;
				if (House->Center.X != 0 || House->Center.Y != 0) {
					own = House->Center.As_Cell();
				}
				if (House->Enemy != HOUSE_NONE && (int)House->Enemy >= 0 && (int)House->Enemy < Houses.Count()) {
					HouseClass * enemy = Houses[House->Enemy];
					// know-2430: a "new" house aims at the middle of the enemy structures it has found, not the real base.
					Cell them;
					bool found = false;
					bool const known = enemy != NULL && AIKnowControl::Found_Base_Center(House, enemy, them, found);
					if (enemy != NULL && !enemy->IsDefeated && (known ? found : (enemy->Center.X != 0 || enemy->Center.Y != 0))) {
						if (!known) {
							them = enemy->Center.As_Cell();
						}
						int jx = Random_Pick(-2, 2);
						int jy = Random_Pick(-2, 2);
						Cell dest((short)(own.X + (them.X - own.X) / 3 + jx), (short)(own.Y + (them.Y - own.Y) / 3 + jy));
						if (Map.Is_Valid(dest) && dest != here) {
							Assign_Destination(&Map[dest]);
							Status = LM_TRAVEL;
						}
					}
				}
				break;
			}

			case LM_TRAVEL:
				if (NavCom == NULL) {
					Status = LM_FIND_SPOT;
				}
				break;

			case LM_FIND_SPOT:
				if (Goto_Clear_Spot()) {
					if (Try_To_Deploy()) {
						Status = LM_WAITING;
					}
				}
				break;

			case LM_WAITING:
			default:
				if (!IsDeploying) {
					Status = LM_FIND_SPOT;
				}
				break;
		}
		return(Current_Mission_Control().Normal_Delay()+Random_Pick(0, 2));
	}

	// A Horde Defence vehicle that deployed (a Tick Tank) would stop counting in its level and stay as a structure.
	if (Class->DeploysInto != NULL && Can_Deploy_Now() && !Horde::Is_Horde(House) && (Class->DeploysInto == Rule->BuildConst[0] || TarCom != NULL || House->Is_Human_Player())) {
		enum {
			FIND_SPOT,
			WAITING
		};

		switch (Status) {

			/*
			**	This stage handles locating a convenient spot, rotating to face the correct
			**	direction and then commencing the deployment operation.
			*/
			case FIND_SPOT:
				if (Goto_Clear_Spot()) {
					if (Try_To_Deploy()) {
						Status = WAITING;
					}
				}
				break;

			/*
			**	This stage watchdogs the deployment operation and if for some reason, the deployment
			**	is aborted (the IsDeploying flag becomes false), then it reverts back to hunting for
			**	a convenient spot to deploy.
			*/
			case WAITING:
				if (!IsDeploying) {
					Status = FIND_SPOT;
				}
				break;

			// A drone caught in the mine-laying statuses above when its rules or owner changed starts over.
			default:
				Status = FIND_SPOT;
				break;
		}
	} else {

		return(BASECLASS::Do_MISSION_HUNT());
	}
	return(Current_Mission_Control().Normal_Delay()+Random_Pick(0, 2));
}


static bool Has_Active_Or_Queued_Move_Order(InfantryClass const & soldier)
{
	return(soldier.NavCom != NULL
		|| soldier.NavQueue.Count() > 0
		|| soldier.RouteQueue.Count() > 0
		|| soldier.MoveFireCell != NULL
		|| soldier.CurrentPath != PATH_NONE
		|| soldier.SuspendedNavCom != NULL
		|| soldier.Path[0] != FACING_NONE
		|| (soldier.Locomotion != NULL && soldier.Locomotion->Is_Moving())
		|| soldier.CurrentMission == MISSION_MOVE
		|| soldier.CurrentMission == MISSION_QMOVE
		|| soldier.CurrentMission == MISSION_ENTER
		|| soldier.CurrentMission == MISSION_CAPTURE
		|| soldier.CurrentMission == MISSION_PATROL
		|| soldier.MissionQueue == MISSION_MOVE
		|| soldier.MissionQueue == MISSION_QMOVE
		|| soldier.MissionQueue == MISSION_ENTER
		|| soldier.MissionQueue == MISSION_CAPTURE
		|| soldier.MissionQueue == MISSION_PATROL);
}


static bool Can_Step_Aside(InfantryClass const & soldier)
{
	return(!Has_Active_Or_Queued_Move_Order(soldier)
		&& soldier.TarCom == NULL && soldier.MissionQueue == MISSION_NONE
		&& soldier.Locomotion != NULL && !soldier.IsScattering
		&& !soldier.PrimaryFacing.Is_Rotating() && !soldier.IsHoldingProne && !soldier.IsFiring && !soldier.IsTethered
		&& (soldier.CurrentMission == MISSION_GUARD || soldier.CurrentMission == MISSION_GUARD_AREA || soldier.CurrentMission == MISSION_NONE));
}


// Is that cell the next on its route, after the one it is on its way into?
static bool Makes_For(FootClass const & other, Cell cell)
{
	return(BackOut::Is_Step(other.Path[0]) && Adjacent_Cell(other.Locomotion->Head_To_Coord().As_Cell(), other.Path[0]) == cell);
}


static bool Can_Warn_Infantry(UnitClass const & unit, CellClass const & cell, bool bridge)
{
	if (RuleGate::Ordered_Infantry_Stays() && !unit.Class->IsTrain && unit.House != NULL) {
		bool ally_blocked = false;
		for (ObjectClass * obj = cell.Cell_Occupier(bridge); obj != NULL; obj = obj->Next) {
			if (obj->RTTI == RTTI_INFANTRY && unit.House->Is_Ally(obj)) {
				InfantryClass const & ally = *static_cast<InfantryClass const *>(obj);
				if (Rule->IsInfantryPhysics ? !Can_Step_Aside(ally) : Has_Active_Or_Queued_Move_Order(ally)) {
					ally_blocked = true;
					break;
				}
			}
		}
		if (ally_blocked) {
			return(false);
		}
	}
	return(true);
}


static std::uint8_t Rail_Cell_Allowed_Dirs(CellClass const & cell, bool enforce_ground_pieces)
{
	auto bit = [](int h) -> std::uint8_t { return(static_cast<std::uint8_t>(1u << (h & 7))); };

	if (ElevRail::Is_Elevated_Rail(cell.Overlay)) {
		return(ElevRail::Track_Allowed_Dirs(cell.Overlay, cell.OverlayData));
	}
	if (enforce_ground_pieces && cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12) {
		switch ((int)cell.Overlay - (int)OVERLAY_TRAIN_01 + 1) {
			case 1:  return(static_cast<std::uint8_t>(bit(3) | bit(7)));	// NW <-> SE
			case 2:  return(static_cast<std::uint8_t>(bit(1) | bit(5)));	// NE <-> SW
			case 3:  return(static_cast<std::uint8_t>(bit(0) | bit(4)));	// N  <-> S
			case 4:  return(static_cast<std::uint8_t>(bit(2) | bit(6)));	// E  <-> W
			case 5:  return(static_cast<std::uint8_t>(bit(0) | bit(3)));	// N  <-> SE
			case 6:  return(static_cast<std::uint8_t>(bit(3) | bit(6)));	// SE <-> W
			case 7:  return(static_cast<std::uint8_t>(bit(2) | bit(7)));	// E  <-> NW
			case 8:  return(static_cast<std::uint8_t>(bit(4) | bit(7)));	// S  <-> NW
			case 9:  return(static_cast<std::uint8_t>(bit(0) | bit(5)));	// N  <-> SW
			case 10: return(static_cast<std::uint8_t>(bit(2) | bit(5)));	// E  <-> SW
			case 11: return(static_cast<std::uint8_t>(bit(1) | bit(6)));	// NE <-> W
			case 12: return(static_cast<std::uint8_t>(bit(1) | bit(4)));	// NE <-> S
			default: break;
		}
	}
	if (cell.IsBridgeDeck && (NarrowHigh::Is_Rail_Deck(cell) || (enforce_ground_pieces && cell.Is_Overlay_Rail_Bridge()))) {
		return(cell.IsBridgeEastWest
			? static_cast<std::uint8_t>(bit(2) | bit(6))
			: static_cast<std::uint8_t>(bit(0) | bit(4)));
	}
	return(0xFFu);
}


/***********************************************************************************************
 * UnitClass::Can_Enter_Cell -- Determines cell entry legality.                                *
 *                                                                                             *
 *    Use this routine to determine if the unit can enter the cell                             *
 *    specified and given the direction of entry specified. Typically,                         *
 *    this is used when determining unit travel path.                                          *
 *                                                                                             *
 * INPUT:   cell     -- The cell to examine.                                                   *
 *                                                                                             *
 *          facing   -- The facing that the unit would enter the specified                     *
 *                      cell. If this value is -1, then don't consider                         *
 *                      facing when performing the check.                                      *
 *                                                                                             *
 * OUTPUT:  Returns the reason why it couldn't enter the cell or MOVE_OK if movement is        *
 *          allowed.                                                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/07/1992 JLB : Created.                                                                 *
 *   04/16/1994 JLB : Converted to member function.                                            *
 *   07/04/1995 JLB : Allowed to drive on building trying to enter it.                         *
 *=============================================================================================*/
MoveType UnitClass::Can_Enter_Cell(CellClass const * cellptr, FacingType dir, int cell_height, CellClass const *cellptr2, bool use_locomotor_enter_check) const
{
	if (Class->HabitatTerms.IsLocked && (cellptr == NULL || !Habitat::Allows_Step(*Class, *cellptr, dir, Habitat::On_Deck(*cellptr, cell_height)))) {
		return(MOVE_NO);
	}

	bool const water_only = Class->Is_Naval_Water_Only();
	if (water_only) {
		if (cellptr == NULL || cellptr->Land_Type() != LAND_WATER) {
			return(MOVE_NO);
		}
		if (cell_height != -1 && cell_height != cellptr->Height) {
			return(MOVE_NO);
		}
	}

	bool const elev_rail_non_train = cellptr->Is_Overlay_Elevated_Rail() && !Class->IsTrain;
	bool bridge = !water_only && cellptr->IsUnderBridge
		&& (elev_rail_non_train ? (cell_height != -1 && abs(cell_height - cellptr->Height) > 1) : (cell_height == -1 || abs(cell_height - cellptr->Height) > 1));
	if (BadlandsFlood::Blocks_Entry(*this, *cellptr, cellptr2, cell_height, bridge)) return MOVE_NO;
	unsigned char flags = cellptr->Flag.Composite;
	bool vehicle = cellptr->Flag.Occupy.Vehicle;
	HousesType inftype = cellptr->InfType;
	TubeClass *tunnel = cellptr->Get_Tunnel();

	if (Class->MovementRestrictedTo != LAND_NONE) {
		if (cellptr->Land_Type() == LAND_TUNNEL) {
			if (cellptr->Is_Tile_Rail_Tunnel()) {
				if (cellptr->SubTile != ElevRail::TUNNEL_MOUTH_SUBTILE) {
					return(MOVE_NO);
				}
			} else {
				IsometricTileTypeClass * itptr = IsometricTileTypes[cellptr->ITType];
				if (itptr->Width == 5 && itptr->Height == 3 || itptr->Width == 4 && itptr->Height == 3) {
					if (cellptr->SubTile != 2) {
						return(MOVE_NO);
					}
				} else if ((itptr->Width == 3 && itptr->Height == 4 || itptr->Width == 3 && itptr->Height == 5) && cellptr->SubTile != 6) {
					return(MOVE_NO);
				}
			}
		}
		if (cellptr->Land_Type() != Class->MovementRestrictedTo && cellptr->Land_Type() != LAND_TUNNEL) {
			CellClass const * const bridge_deck = (Class->MovementRestrictedTo == LAND_RAILROAD && cellptr->IsUnderBridge && cellptr->IsBridgeTraversable
				&& Rulesets::Is_Definitive() && Session.Type != GAME_NORMAL) ? cellptr->Get_Bridge_Deck_CellClass() : NULL;
			bool const rmg_rail_center = bridge_deck != NULL && bridge_deck->Is_Overlay_Rail_Bridge()
				&& bridge_deck->Adjacent_Cell(cellptr->IsBridgeEastWest ? FACING_N : FACING_W).Fetch_CellID() == cellptr->Fetch_CellID();
			bool const rail_deck = cellptr->Is_Overlay_Rail_Bridge() || cellptr->Is_Overlay_Elevated_Rail() || rmg_rail_center
				|| (Class->MovementRestrictedTo == LAND_RAILROAD && NarrowHigh::Is_Rail_Deck(*cellptr));
			if (!rail_deck || (cell_height == cellptr->Height && !ElevRail::Is_Elevated_Ramp(cellptr->Overlay))) {
				return(MOVE_NO);
			}
		}
		if (Class->MovementRestrictedTo == LAND_RAILROAD) {
			bool const enforce_ground_pieces = Rulesets::Is_Definitive() && Session.Type != GAME_NORMAL;
			bool const to_on_elev = cellptr->Is_Overlay_Elevated_Rail()
				&& (bridge || ElevRail::Is_Elevated_Ramp(cellptr->Overlay) || (cell_height == -1 && IsOnBridge));
			std::uint8_t const to_mask = (cellptr->Is_Overlay_Elevated_Rail() && !to_on_elev)
				? 0xFFu
				: Rail_Cell_Allowed_Dirs(*cellptr, enforce_ground_pieces);
			if (to_mask == 0u) {
				return(MOVE_NO);
			}
			if (dir >= FACING_FIRST && dir < FACING_COUNT && cellptr->Land_Type() != LAND_TUNNEL && tunnel == NULL) {
				int const opp_dir = (static_cast<int>(dir) + 4) & 7;
				if ((to_mask & static_cast<std::uint8_t>(1u << opp_dir)) == 0u) {
					return(MOVE_NO);
				}
				CellClass const * const from_ptr = (cellptr2 != NULL)
					? cellptr2
					: &cellptr->Adjacent_Cell(Facing_Sub(dir, FACING_180));
				if (from_ptr != NULL && from_ptr->Land_Type() != LAND_TUNNEL && from_ptr->Tube == TUBE_NONE) {
					bool const from_on_elev = from_ptr->Is_Overlay_Elevated_Rail()
						&& (ElevRail::Is_Elevated_Ramp(from_ptr->Overlay)
							|| (cell_height != -1 ? (abs(cell_height - from_ptr->Height) > 1) : (IsOnBridge != 0)));
					std::uint8_t const from_mask = (from_ptr->Is_Overlay_Elevated_Rail() && !from_on_elev)
						? 0xFFu
						: Rail_Cell_Allowed_Dirs(*from_ptr, enforce_ground_pieces);
					if ((from_mask & static_cast<std::uint8_t>(1u << static_cast<int>(dir))) == 0u) {
						return(MOVE_NO);
					}
					if ((dir & 1) != 0 && enforce_ground_pieces && from_mask == 0xFFu && to_mask == 0xFFu) {
						CellClass const & flank_a = from_ptr->Adjacent_Cell(Facing_Sub(dir, FACING_45));
						CellClass const & flank_b = from_ptr->Adjacent_Cell(Facing_Add(dir, FACING_45));
						if ((flank_a.Land_Type() == LAND_RAILROAD) != (flank_b.Land_Type() == LAND_RAILROAD)) {
							return(MOVE_NO);
						}
					}
				}
			}
		}
	} else if (bridge && cellptr->Is_Overlay_Elevated_Rail()) {
		// Narrow elevated monorail decks carry rail traffic only; non-trains travel on the ground beneath.
		return(MOVE_NO);
	}

	if (dir == FACING_COUNT) {
		TubeClass * enter_tube = (cellptr2 != NULL) ? cellptr2->Get_Tunnel() : tunnel;
		if (enter_tube == NULL || Cell(enter_tube->Exit) == Cell(enter_tube->Enter)) {
			return(MOVE_NO);
		}
		bridge = false;
		cell_height = cellptr->Height;
		flags = cellptr->Flag.Composite;
		vehicle = cellptr->Flag.Occupy.Vehicle;
		inftype = cellptr->InfType;
	}

	MoveType retval = MOVE_OK;
	if (dir != FACING_NONE && dir != FACING_COUNT) {
		if (tunnel != NULL) {
			int dist = abs(dir - tunnel->EnterDir);
			if (dist > 2 && dist < 6) {
				return(MOVE_NO);
			}
		}

		/*
		 * Check the tunnel of the cell entered from (the cell in the opposite
		 * direction) so that the unit can't drive through a tunnel sideways.
		 */
		TubeClass *backtunnel = cellptr->Adjacent_Cell(Facing_Sub(dir, FACING_180)).Get_Tunnel();
		if (backtunnel != NULL) {
			int dist = abs(Facing_Sub(dir, FACING_180) - backtunnel->EnterDir);
			if (dist > FACING_90 && dist < FACING_270) {
				return(MOVE_NO);
			}
		}

		retval = Can_Reach(cellptr, dir, cell_height, bridge, cellptr2);

		if (retval == MOVE_NO) {
			return(MOVE_NO);
		}
	}

	if (!water_only && cell_height != -1 && cellptr->IsUnderBridge && cell_height == cellptr->Height + cellptr->Bridge_Height_Levels()) {
		flags = cellptr->BridgeFlag.Composite;
		vehicle = cellptr->BridgeFlag.Occupy.Vehicle;
		inftype = cellptr->BridgeInfType;
	}

	/*
	**	Moving off the edge of the map is not allowed unless
	**	this is a loaner vehicle.
	*/
	if (!ScenarioInit && !Map.In_Local_Radar(cellptr) && !Is_Allowed_To_Leave_Map() && IsLocked) {
		return(MOVE_NO);
	}

	retval = BASECLASS::Can_Enter_Cell(cellptr, dir, cell_height, cellptr2, use_locomotor_enter_check);

	if (retval == MOVE_NO) {
		return(MOVE_NO);
	}


	/*
	**	Certain vehicles can drive over walls. Check for this case and
	**	and return the appropriate flag. Other units treat walls as impassable.
	*/
	if (cellptr->Overlay != OVERLAY_NONE) {
		OverlayTypeClass const * optr = OverlayTypes[cellptr->Overlay];

		if (optr->IsCrate && !House->Is_Human_Player() && Session.Type == GAME_NORMAL) {
			return(MOVE_NO);
		}

		if (optr->IsWall) {
			if (RuleGate::Allied_Walls_Inviolate() && House->Is_Ally(cellptr->Owner)) {
				return(MOVE_NO);
			}

			/*
			**	If the blocking wall is crushable (and not owned by this player or one of this players
			**	allies, then record that it is crushable and let the normal logic take over. The end
			**	result should cause this unit to consider the cell passable.
			*/
			if (optr->IsCrushable && (Class->IsCrusher || Has_Ability(ABILITY_CRUSHER))) {
				if (House->Is_Ally(cellptr->Owner)) {
					if (retval < MOVE_FRIENDLY_DESTROYABLE) retval = MOVE_FRIENDLY_DESTROYABLE;
				}
			} else {
				if (Is_Weapon_Equipped() && PrimaryWeapon != NULL) {
					WarheadTypeClass const * whead = PrimaryWeapon->WarheadPtr;

					if (WallTarget::Can_Destroy_Wall(
						whead != NULL,
						whead != NULL && whead->IsWallDestroyer,
						whead != NULL && whead->IsWoodDestroyer,
						optr->Armor == ARMOR_WOOD)) {
						if (House->Is_Ally(cellptr->Owner)) {
							if (retval < MOVE_FRIENDLY_DESTROYABLE) retval = MOVE_FRIENDLY_DESTROYABLE;
						} else {
							if (retval < MOVE_DESTROYABLE) retval = MOVE_DESTROYABLE;
						}
					} else {
						return(MOVE_NO);
					}
				} else {
					return(MOVE_NO);
				}
			}
		}
	}

	/*
	**	Loop through all of the objects in the square setting a bit
	**	for how they affect movement.
	*/
	bool crushable = false;
	bool nudgeable_ally = false;
	ObjectClass * obj = cellptr->Cell_Occupier(bridge);
	while (obj != NULL) {
		if (Is_Ground_Cover(obj)) {
			obj = obj->Next;
			continue;
		}

		if (const_cast<UnitClass *>(this) != obj) {

			/*
			**	Always allow entry if trying to move on a cell with
			**	authorization from the occupier.
			*/
			if (obj == Contact_With_Whom() && (IsTethered || (obj->RTTI == RTTI_BUILDING && ((BuildingClass *)obj)->Class->IsCanUnitRepair))) {
				return(MOVE_OK);
			}

			if (Class->IsEngineer && (Mission == MISSION_ENTER || Mission == MISSION_CAPTURE || Mission == MISSION_GUARD_AREA || Mission == MISSION_PATROL || Mission == MISSION_GUARD)) {
				bool const is_target_obj = (obj == NavCom || &Map[(Coord const &)obj->PositionCoord] == NavCom || obj == TarCom);
				if (is_target_obj && obj->RTTI == RTTI_BUILDING) {
					bool const water_blocked = (water_only && cellptr->Land_Type() != LAND_WATER);
					bool const land_blocked = (!IsTethered && !bridge && Ground[cellptr->Land_Type()].Cost[Class->Speed] == 0);
					return(UnitEngineer::Allows_Enter_Target_Building(true, true, true, water_blocked, land_blocked) ? MOVE_OK : MOVE_NO);
				}
				BuildingClass * bldg = cellptr->Cell_Building();
				if (bldg != NULL && obj != bldg && (bldg == NavCom || &Map[bldg->Center_Coord()] == NavCom || bldg == TarCom)) {
					obj = obj->Next;
					continue;
				}
			}

			if (Class->IsSmallVisceroid && obj->RTTI == RTTI_UNIT && ((UnitClass *)obj)->Class->IsSmallVisceroid) {
				return(MOVE_OK);
			}

			if (obj->RTTI == RTTI_BUILDING) {
				BuildingClass *bptr = (BuildingClass *)obj;

				if (bptr->Class->IsGate) {
					if (!bptr->Is_Gate_Open()) {
						if (bptr->House->Is_Ally(House)) {
							if (retval < MOVE_CLOSED_GATE) retval = MOVE_CLOSED_GATE;
						} else {
							if (!Is_Weapon_Equipped()) {
								return(MOVE_NO);
							}
							if (retval < MOVE_DESTROYABLE) retval = MOVE_DESTROYABLE;
						}
					}
					obj = obj->Next;
					continue;
				}

				/*
				 * A unit can drive onto the building it is trying to enter (repair
				 * bay) if that building is in the cell it is entering from.
				 */
				if (dir >= FACING_FIRST && dir < FACING_COUNT && bptr->Class->IsCanUnitRepair && Map[Adjacent_Cell(cellptr->CellID, Facing_Sub(dir, FACING_180))].Cell_Building() == bptr) {
					obj = obj->Next;
					continue;
				}

				/*
				 * Various special-purpose buildings do not block movement.
				 */
				if (bptr->Class->IsInvisibleInGame) {
					obj = obj->Next;
					continue;
				}
				if (bptr->Class->IsLimpetMine || bptr->Class->IsLandmine) {
					obj = obj->Next;
					continue;
				}
				if (bptr->Class->IsLaserFence && (bptr->LaserFenceFrame == 12 || bptr->LaserFenceFrame == 8)) {
					obj = obj->Next;
					continue;
				}
				if (bptr->Class->IsFirestormWall) {
					if (bptr->House->FirestormDefenseActivated) {
						return(MOVE_NO);
					}
					obj = obj->Next;
					continue;
				}

				/*
				 * The bib of a refinery or weeder is a legal destination for a
				 * harvester whose house is mutually allied and that is heading for the dock.
				 */
				if (bptr->Class->IsBibbed) {
					if (Map[Adjacent_Cell(cellptr->CellID, FACING_E)].Cell_Building() != bptr) {
						obj = obj->Next;
						continue;
					}
					if (Class->IsToHarvest && bptr->Class->IsRefinery &&
						House->Is_Ally(bptr->House) && bptr->House->Is_Ally(House)) {
						Cell bcell = bptr->PositionCell;
						if (cellptr->CellID == bcell + Cell(2, 1)) {
							obj = obj->Next;
							continue;
						}
					}
					if (Class->IsToVeinHarvest && bptr->Class->IsWeeder &&
						House->Is_Ally(bptr->House) && bptr->House->Is_Ally(House)) {
						Cell bcell = bptr->PositionCell;
						if (cellptr->CellID == bcell + Cell(2, 1)) {
							obj = obj->Next;
							continue;
						}
					}
				}
			}

			/*
			**	Special check to allow entry into the sea transport this vehicle
			**	is trying to enter. A transport that carries vehicles lets in the one it is
			**	in radio contact with; without contact the vehicle could not board there.
			*/
			if (Mission == MISSION_ENTER && obj == NavCom &&
				(IsTethered || (obj == Contact_With_Whom() && Contact_With_Whom()->Carries_Vehicles()))) {

				return(MOVE_OK);
			}

			/*
			**	Guard area should not allow the guarding unit to enter the cell with the
			**	guarded unit.
			*/
			if (Mission == MISSION_GUARD_AREA && ArchiveTarget == obj) {
				return(MOVE_NO);
			}

			FootClass *foot = dynamic_cast<FootClass *>(obj);

			bool is_moving = foot != NULL &&
					(foot->NavCom || foot->PrimaryFacing.Is_Rotating() || foot->Locomotion->Is_Moving());

			HouseClass const * obj_house = obj->Owner_HouseClass();
			bool const managed_traffic = Session.Type != GAME_NORMAL && !Class->IsTrain
				&& ((obj->RTTI == RTTI_UNIT && (RoadTraffic::Is_Managed_Unit(obj->Fetch_ID()) || RailTraffic::Is_Managed_Unit(obj->Fetch_ID())))
					|| (obj->RTTI == RTTI_INFANTRY && RoadTraffic::Is_Managed_Infantry(obj->Fetch_ID())));
			bool const passive_neutral = managed_traffic || (obj_house != NULL && obj_house->Class != NULL
				&& LifeformThreat::Passive_Owner_Skipped(obj_house->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL,
					obj->Is_Techno() && ((TechnoClass const *)obj)->Is_Weapon_Equipped() && ((TechnoClass const *)obj)->Combat_Damage() > 0));
			if (House->Is_Ally(obj) || passive_neutral) {
				if (is_moving) {
					// Head-on is judged by where each unit travels, which is not where a reversing hull points.
					int face = Travel_Facing().As_Dir8();
					if (dir >= FACING_FIRST && dir < FACING_COUNT && Is_Reversing()) {
						face = dir;
					}
					DirType d = ((FootClass const *)obj)->Travel_Facing().Right_180();
					int techface = d.As_Dir8();
					DirType direction = ::Direction(PositionCoord, ((ObjectClass *)obj)->PositionCoord);
					if (face == techface && Distance(((ObjectClass *)obj)->Center_Coord()) <= 2 * CELL_LEPTON - 1 && direction.As_Dir8() == face) {

						// One that backs out waits for it, unless it makes for this very cell: most that point this way are about to leave as well.
						if (!IsReverseDriving || !Can_Back_Out() || Makes_For(*foot, PositionCoord.As_Cell())) {
							return(MOVE_NO);
						}
						if (retval < MOVE_MOVING_BLOCK) retval = MOVE_MOVING_BLOCK;
					}
					if ((foot->IsOccupyingCell && foot->RTTI != RTTI_INFANTRY) || foot->Locomotion->Will_Jump_Tracks()) {
						if (retval < MOVE_MOVING_BLOCK) retval = MOVE_MOVING_BLOCK;
					}
				} else {

					/*
					 * An allied object that is not moving blocks the cell outright
					 * if it is a building; otherwise it only temporarily blocks
					 * the cell.
					 */
					if (obj->RTTI == RTTI_BUILDING) return(MOVE_NO);

					bool const can_nudge_ally = Rule->IsInfantryPhysics
						&& obj->RTTI == RTTI_INFANTRY && Can_Step_Aside(*static_cast<InfantryClass *>(obj))
						&& Considered_Vehicle() && !Class->IsNonVehicle && !Class->IsTrain
						&& NavCom != NULL && cellptr->CellID != NavCom->Center_Coord().As_Cell()
						&& (Mission == MISSION_MOVE || Mission == MISSION_QMOVE || Mission == MISSION_HARVEST || Mission == MISSION_ENTER);
					if (can_nudge_ally) {
						nudgeable_ally = true;
					} else if (!Class->IsJellyfish) {
						if (retval < MOVE_TEMP) retval = MOVE_TEMP;
					}
				}
			} else {

				/*
				**	Cloaked enemy objects are not considered if this is a Find_Path()
				**	call.
				*/
				TechnoClass * tech = Dynamic_Cast<TechnoClass *>(obj);
				if (tech == NULL || tech->Cloak != CLOAKED) {

					/*
					**	If this unit can crush infantry, and there is an enemy infantry in the
					**	cell, don't consider the cell impassible. This is true even if the unit
					**	doesn't contain a legitimate weapon.
					*/
					bool crusher = Class->IsCrusher || Has_Ability(ABILITY_CRUSHER);
					bool rammer = Rule->IsInfantryPhysics && !crusher && obj->RTTI == RTTI_INFANTRY
						&& Considered_Vehicle() && !Class->IsNonVehicle && Class->MaxSpeed >= 8
						&& (Mission == MISSION_MOVE || Mission == MISSION_QMOVE)
						&& !static_cast<InfantryClass const *>(obj)->Class->IsCyborg;
					bool cyborg_shove = Rule->IsInfantryPhysics && crusher && obj->RTTI == RTTI_INFANTRY
						&& Considered_Vehicle() && !Class->IsNonVehicle
						&& (Mission == MISSION_MOVE || Mission == MISSION_QMOVE)
						&& static_cast<InfantryClass const *>(obj)->Class->IsCyborg;
					if (((!crusher && !rammer) || (!obj->Class_Of()->IsCrushable && !cyborg_shove)) || Is_Uncrushable_Here(obj)) {

						/*
						 * Any non-allied blockage is considered impassable if the unit
						 * is not equipped with a weapon (unless it is a train).
						 */
						if (PrimaryWeapon == NULL && !Class->IsTrain) return(MOVE_NO);

						/*
						**	Some kinds of terrain are considered destroyable if the unit is equipped
						**	with the weapon that can destroy it. Otherwise, the terrain is considered
						**	impassable.
						*/
						RTTIType rtti = obj->RTTI;
						switch (rtti) {
							case RTTI_TERRAIN: {

								WeaponTypeClass const * weapon = Class->Get_Weapon(What_Weapon_Should_I_Use(obj))->Weapon;
								if (weapon != NULL && weapon->WarheadPtr != NULL &&
									weapon->WarheadPtr->IsWoodDestroyer && !obj->Class_Of()->IsImmune) {

									if (retval < MOVE_DESTROYABLE) retval = MOVE_DESTROYABLE;
								} else {
									return(MOVE_NO);
								}
								break;
							}

							case RTTI_BUILDING: {

								if (((BuildingClass *)obj)->Class->IsBridgeRepairHut) {
									return(MOVE_NO);
								}
								if (retval < MOVE_DESTROYABLE) retval = MOVE_DESTROYABLE;
								break;
							}

							default:
								if (retval < MOVE_DESTROYABLE) retval = MOVE_DESTROYABLE;
								break;
						}
					} else {
						if (!House->Is_Ally(obj)) crushable = true;
					}
				} else {
					if (retval < MOVE_CLOAK) retval = MOVE_CLOAK;
				}
			}
		} else {

			/*
			 * Ignore this unit itself; clear its own vehicle reservation from
			 * the cell flags so it isn't considered a blockage.
			 */
			vehicle = false;
			flags &= ~0x20;
		}

		/*
		**	Move to next object in chain.
		*/
		obj = obj->Next;
	}

	/*
	**	If the cell is out and out impassable because of underlying terrain, then
	**	return this immutable fact.
	*/
	if (water_only && cellptr->Land_Type() != LAND_WATER) {
		return(MOVE_NO);
	}
	if (!bridge && Ground[cellptr->Land_Type()].Cost[Class->Speed] == 0) {
		return(MOVE_NO);
	}

	/*
	**	If some allied object has reserved the cell, then consider the cell
	**	as blocked by a moving object.
	*/
	if (retval == MOVE_OK && !crushable && (flags & 0x3F) != 0 && !Class->IsJellyfish) {

		/*
		**	If reserved by a vehicle, then consider this blocked terrain.
		*/
		if (vehicle) {
			retval = MOVE_MOVING_BLOCK;
		} else {
			if (inftype != HOUSE_NONE && (House->Is_Ally(inftype) || (Session.Type != GAME_NORMAL && Houses[inftype]->Class->IsMultiplayPassive))) {
				if (!nudgeable_ally) {
					retval = MOVE_MOVING_BLOCK;
				}
			} else {

				/*
				**	Enemy infantry have reserved the cell. If this unit can crush
				**	infantry, consider the cell passable. If not, then consider the
				**	cell destroyable if it has a weapon. If neither case applies, then
				**	this vehicle should avoid the cell altogether.
				*/
				bool const can_ram_reserved = Rule->IsInfantryPhysics
					&& Considered_Vehicle() && !Class->IsNonVehicle && Class->MaxSpeed >= 8
					&& (Mission == MISSION_MOVE || Mission == MISSION_QMOVE);
				if (!Class->IsCrusher && !Has_Ability(ABILITY_CRUSHER) && !can_ram_reserved) {
					if (Class->IsTrain || (PrimaryWeapon != NULL && PrimaryWeapon->Bullet != NULL && PrimaryWeapon->Bullet->IsAntiGround)) {
						retval = MOVE_DESTROYABLE;
					} else {
						return(MOVE_NO);
					}
				}
			}
		}
	}

	/*
	**	If its ok to move into the cell because we can crush whats in the cell, then
	**	make sure no one else is already moving into the cell to crush something.
	*/
	if (retval == MOVE_OK && crushable && vehicle) {

		/*
		**	However, if the cell is occupied by a crushable vehicle, then we can
		**	never be sure if some other friendly vehicle is also trying to crush
		**	the cell at the same time. In the case of a crushable vehicle in the
		**	cell, then allow entry.
		*/
		if (!cellptr->Cell_Unit() || !cellptr->Cell_Unit()->Class->IsCrushable) {
			return(MOVE_MOVING_BLOCK);
		}
	}

	/*
	**	Return with the most severe reason why this cell would be impassable.
	*/
	return(retval);
}


/***********************************************************************************************
 * UnitClass::What_Action -- Determines what action would occur if clicked on object.          *
 *                                                                                             *
 *    Use this function to determine what action would likely occur if the specified object    *
 *    were clicked on while this unit was selected as current. This function controls, not     *
 *    only the action to perform, but indirectly controls the cursor shape to use as well.     *
 *                                                                                             *
 * INPUT:   object   -- The object that to check for against "this" object.                    *
 *                                                                                             *
 * OUTPUT:  Returns with the default action to perform. If no clear action can be determined,  *
 *          then ACTION_NONE is returned.                                                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/11/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ActionType UnitClass::What_Action(ObjectClass const * object, bool disallow_force) const
{
	ActionType action = BASECLASS::What_Action(object, disallow_force);

	if (Class->IsEngineer && object->RTTI == RTTI_BUILDING && House->Is_Player_Control()) {
		BuildingClass const * bldg = (BuildingClass const *)object;
		bool const capturable_ally = bldg->Is_Engineer_Capturable_Ally(House);
		bool reachable = true;
		if ((!House->Is_Ally(bldg) || capturable_ally) && !bldg->Class->IsBridgeRepairHut && bldg->Class->Is_Captureable_Here()) {
			Cell bcell = bldg->Center_Coord().As_Cell();
			int targzone = Map.Get_Cell_Zone(Get_Target_Cell(), Class->MZone, IsOnBridge);
			Cell const * list = bldg->Class->Occupy_List(false);
			reachable = false;
			while (*list != REFRESH_EOL && !reachable) {
				Cell newcell = bcell + *list++;
				for (FacingType i = FACING_N; i < FACING_COUNT; i++) {
					Cell adjcell = Adjacent_Cell(newcell, i);
					if (Map.Get_Cell_Zone(adjcell, Class->MZone, false) == targzone) {
						reachable = true;
						break;
					}
				}
			}
		}
		UnitEngineer::BuildingCursorInput const cur_in = {
			true,
			true,
			true,
			bldg->Considered_Vehicle(),
			bldg->Class->IsMobileWar,
			bldg->Class->IsRepairable,
			bldg->Class->IsBridgeRepairHut,
			bldg->Class->IsBridgeRepairHut && Map.Can_Repair_Bridge(bldg->Center_Coord()),
			House->Is_Ally(bldg),
			capturable_ally,
			bldg->HealthRatio == Rule->ConditionGreen,
			bldg->Class->Is_Captureable_Here(),
			Cheats::Spares(bldg),
			EngineerMulti::Should_Damage(Session.Type != GAME_NORMAL && Session.Options.CrapEngineers, bldg->Class->IsIndestructible, bldg->HealthRatio, Rule->EngineerCaptureLevel),
			reachable
		};
		switch (UnitEngineer::Building_Cursor(cur_in)) {
			case UnitEngineer::CursorKind::GRepair:
				return(ACTION_GREPAIR);
			case UnitEngineer::CursorKind::NoGRepair:
				return(ACTION_NO_GREPAIR);
			case UnitEngineer::CursorKind::Damage:
				return(ACTION_DAMAGE);
			case UnitEngineer::CursorKind::Capture:
				return(ACTION_CAPTURE);
			case UnitEngineer::CursorKind::None:
				return(ACTION_NONE);
			default:
				break;
		}
	}

	/*
	**	If the unit doesn't have a weapon, but can crush the object, then consider
	**	the object as a movable location.
	*/
	if (action == ACTION_ATTACK && !Can_Player_Fire()) {
		if ((Class->IsCrusher || Has_Ability(ABILITY_CRUSHER)) && object->Class_Of()->IsCrushable && !Is_Uncrushable_Here(object)) {
			action = ACTION_MOVE;
		} else {
			action = ACTION_SELECT;
		}
	}

	/*
	**	Don't allow special deploy action unless there is something to deploy.
	*/
	if (action == ACTION_SELF) {
		if (Is_Mine_Layer()) {
			return Can_Deploy_Now() ? ACTION_SELF : ACTION_NO_DEPLOY;
		}
		if (Class->DeploysInto != NULL) {

			Cell cell = Center_Coord().As_Cell();
			if (Class->DeploysInto == Rule->BuildConst[0]) {
				cell = Adjacent_Cell(cell, FACING_NW);
			} else {
				bool hasfactory = false;
				for (int index = 0; index < Rule->BuildWeapons.Count(); index++) {
					if (Class->DeploysInto == Rule->BuildWeapons[index]) {
						cell = Adjacent_Cell(cell, FACING_NW);
						break;
					}
				}

			}

			/*
			**	The MCV will get the no-deploy cursor if it couldn't
			**	deploy at its current location.
			*/
			((UnitClass &)(*this)).Mark(MARK_UP);
			Locomotion->Mark_All_Occupation_Bits(MARK_UP);
			if (!Class->DeploysInto->Legal_Placement(cell)) {
				action = ACTION_NO_DEPLOY;
			}
			Locomotion->Mark_All_Occupation_Bits(MARK_DOWN);
			((UnitClass &)(*this)).Mark(MARK_DOWN);
		} else {

			/*
			**	All other units can "deploy" their passengers if they in-fact have
			**	passengers and are a transport vehicle. Otherwise, they cannot
			**	perform any self action.
			*/
			if (Class->Max_Passengers() > 0 || CommandeeredFrom != HOUSE_NONE) {
				if (Cargo.How_Many() == 0) {
					action = ACTION_NO_DEPLOY;
				} else {
					bool can_deploy = false;
					if (IsOnBridge) {
						can_deploy = true;
					} else {
						CellClass * cellptr = &Map[(Coord const &)PositionCoord];
						ObjectClass * object = Cargo.Attached_Object();
						if (object == NULL || Ground[cellptr->Land_Type()].Cost[object->TClass->Speed] >= 0.01) {
							can_deploy = true;
						}
					}
					if (!can_deploy) {
						action = ACTION_NO_DEPLOY;
					}
				}
			} else {
				UnitTransform::CursorResult const xform = UnitTransform::Self_Action(
					Class->DeploysInto != NULL,
					Class->TransformsInto != NULL,
					Class->IsTransformRequiresFullCharge,
					Charge,
					Class->MaxCharge,
					Is_Immobilized());
				if (xform == UnitTransform::CursorResult::NoDeploy) {
					action = ACTION_NO_DEPLOY;
				} else if (xform == UnitTransform::CursorResult::Deploy) {
					action = ACTION_SELF;
				} else if (Class->IsMobileEMP) {
					if (Charge < Class->MaxCharge) {
						action = ACTION_NO_DEPLOY;
					}
				} else {
					action = ACTION_NONE;
				}
			}
		}
	}

	if (action == ACTION_SELF && !Can_Deploy_Now()) {
		action = ACTION_NO_DEPLOY;
	}

	TechnoClass const * techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)object);

	/*
	**	Special return to friendly refinery action.
	*/
	if (House->Is_Player_Control() && techno != NULL && techno->House->Is_Ally(this) && House->Is_Ally(techno->House)) {
		if (object->RTTI == RTTI_BUILDING && ((UnitClass *)this)->Transmit_Message(RADIO_CAN_LOAD, (TechnoClass*)object) == RADIO_ROGER) {
			action = ACTION_ENTER;
		}

		/*
		**	A harvester may also be sent to one of its own refineries that is busy right now;
		**	it will then queue for it (Red Alert 2 style).
		*/
		if (object->RTTI == RTTI_BUILDING && Rule->HarvesterQueuePenalty > 0 && (Class->IsToHarvest || Class->IsToVeinHarvest) && action != ACTION_ENTER) {
			BuildingClass const * building = (BuildingClass const *)object;
			if (building->House == House && Harvester_Is_Dock_Type(this, building->Class) && building->IsOn && !building->IsInLimbo &&
				building->CurrentMission != MISSION_CONSTRUCTION && building->CurrentMission != MISSION_DECONSTRUCTION) {
				action = ACTION_ENTER;
			}
		}
	}

	/*
	**	Special return to friendly repair factory action.
	*/
	if (House->Is_Player_Control() && action == ACTION_SELECT && object->RTTI == RTTI_BUILDING) {
		BuildingClass * building = (BuildingClass *)object;
		if (building != NULL && building->House->Is_Ally(this) && House->Is_Ally(building->House)) {
			if (building->Class->IsCanUnitRepair && ((UnitClass *)this)->Transmit_Message(RADIO_CAN_LOAD, building) == RADIO_ROGER && !building->In_Radio_Contact() && !building->Cargo.Is_Something_Attached()) {
				action = ACTION_MOVE;
			}
		}
	}

	// A depot busy with another vehicle refuses RADIO_CAN_LOAD; the order still sends this one into its waiting line.
	if (House->Is_Player_Control() && (action == ACTION_SELECT || action == ACTION_NONE) && object->RTTI == RTTI_BUILDING
		&& Depot_Can_Join_Line((BuildingClass const *)object)) {
		action = ACTION_ENTER;
	}

	if (Combat_Damage() < 0 && House->Is_Player_Control()) {
		if (House->Is_Ally(object)) {
			TechnoClass const * patient = Dynamic_Cast<TechnoClass const *>(object);
			if (Can_Heal_Target(patient)) {
				if (patient->HealthRatio < Rule->ConditionGreen) {
					action = (patient->RTTI == RTTI_INFANTRY) ? ACTION_HEAL : ACTION_GREPAIR;
				} else if (action != ACTION_GUARD_AREA && action != ACTION_MOVE && action != ACTION_TOGGLE_SELECT) {
					action = ACTION_SELECT;
				}
			} else if (object == this) {
				action = ACTION_GUARD_AREA;
			} else if (object->RTTI != RTTI_BUILDING && action != ACTION_GUARD_AREA && action != ACTION_MOVE && action != ACTION_TOGGLE_SELECT) {
				action = ACTION_SELECT;
			}
		} else if (action != ACTION_MOVE && action != ACTION_TOGGLE_SELECT) {
			action = ACTION_ATTACK_SUPPORT;
		}
	}

	/*
	**	Check to see if it can enter a transporter. Only a transport that carries vehicles
	**	is asked, so that the cursor over any other object stays as it was.
	*/
	if (action != ACTION_NO_ENTER && action != ACTION_ATTACK &&
		action != ACTION_GREPAIR && action != ACTION_HEAL && action != ACTION_GUARD_AREA &&
		techno != NULL && techno->Carries_Vehicles()) {

		action = Transport_Enter_Action(object, action);
	}

	if (action == ACTION_ATTACK) {
		if (!Is_Weapon_Equipped()) {
			action = ACTION_ATTACK_SUPPORT;
		}
	}

	/*
	**	If it doesn't know what to do with the object, then just
	**	say it can't move there.
	*/
	if (action == ACTION_NONE && House->Is_Player_Control()) {
		action = ACTION_NOMOVE;
	}

	if (action == ACTION_ATTACK && !Can_Attack_Now()) {
		action = ACTION_NONE;
	}


	return(action);
}


/***********************************************************************************************
 * UnitClass::What_Action -- Determines action to perform on specified cell.                   *
 *                                                                                             *
 *    This routine will determine what action to perform if the mouse were clicked over the    *
 *    cell specified. At the unit level, only the harvester is checked for. The lower          *
 *    classes determine the regular action response.                                           *
 *                                                                                             *
 * INPUT:   cell  -- The cell that the mouse might be clicked on.                              *
 *                                                                                             *
 * OUTPUT:  Returns with the action type that this unit will perform if the mouse were         *
 *          clicked of the cell specified.                                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/21/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ActionType UnitClass::What_Action(Cell const & cell, bool check_fog, bool disallow_force) const
{
	if (!House->Is_Player_Control()) {
		return(ACTION_NONE);
	}

	CellClass * cellptr = &Map[cell];

	ActionType action = BASECLASS::What_Action(cell, check_fog, disallow_force);

	if (Combat_Damage() < 0 && House->Is_Player_Control() && action == ACTION_ATTACK) {
		action = ACTION_ATTACK_SUPPORT;
	}

	OverlayType overlay = OVERLAY_NONE;
	if (check_fog && Scen->Special.IsFogOfWar && cellptr->FoggedObjects != NULL) {
		for (int i = 0; i < cellptr->FoggedObjects->Count(); i++) {
			FoggedObjectClass * fogged = (*cellptr->FoggedObjects)[i];
			if (fogged->CanDraw && fogged->RTTI == RTTI_OVERLAY) {
				overlay = fogged->Overlay;
			}
		}
	}

	if (Class->IsEngineer && check_fog && Scen->Special.IsFogOfWar && cellptr->FoggedObjects != NULL) {
		FoggedObjectClass * fogged_obj = NULL;
		BuildingTypeClass const * fogged_building = NULL;
		for (int i = 0; i < cellptr->FoggedObjects->Count(); i++) {
			FoggedObjectClass * entry = (*cellptr->FoggedObjects)[i];
			if (entry->CanDraw && entry->RTTI == RTTI_BUILDING) {
				fogged_obj = entry;
				fogged_building = (BuildingTypeClass const *)entry->Records[0].TypeClass;
				break;
			}
		}
		if (fogged_building != NULL) {
			UnitEngineer::CursorKind const kind = UnitEngineer::Fogged_Building_Cursor(
				true,
				true,
				House->Is_Player_Control(),
				fogged_building->IsBridgeRepairHut,
				fogged_building->IsBridgeRepairHut && Map.Can_Repair_Bridge(fogged_obj->Center_Coord()),
				fogged_building->IsRepairable);
			if (kind == UnitEngineer::CursorKind::GRepair) return(ACTION_GREPAIR);
			if (kind == UnitEngineer::CursorKind::NoGRepair) return(ACTION_NO_GREPAIR);
			if (kind == UnitEngineer::CursorKind::Capture) return(ACTION_CAPTURE);
		}
	}

	Coord coord = cell;
	coord.Z = Map.Get_Height_GL(coord);
	bool const targets_bridge = !Uses_Water_Surface_Only() && Map[coord].IsUnderBridge && (!Map[coord].Is_Overlay_Elevated_Rail() || Class->IsTrain);
	if (targets_bridge) {
		coord.Z += Map[coord].Bridge_Height_Leptons(coord);
	}

	if (!Map.Is_Shrouded(coord) && !targets_bridge) {
		if (action == ACTION_MOVE) {
			if ((cellptr->Land_Type() == LAND_TIBERIUM || overlay != OVERLAY_NONE && OverlayTypes[overlay]->IsTiberium && check_fog) && Class->IsToHarvest) {
				return(ACTION_HARVEST);
			}
			if ((cellptr->Land_Type() == LAND_WEEDS || overlay == OVERLAY_VEINS && cellptr->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN && check_fog) && Class->IsToVeinHarvest) {
				return(ACTION_HARVEST);
			}
		}
	}

	if (action == ACTION_MOVE) {
		if (Map[cell].Has_Tunnel()) {
			if (Map[cell].Can_Enter_Tunnel((FootClass *)this)) {
				return(ACTION_ENTER_TUNNEL);
			}
			return(ACTION_NO_ENTER_TUNNEL);
		}
	} else {
		if (action == ACTION_ATTACK && !Can_Attack_Now()) {
			action = ACTION_NONE;
		}
	}

	return(action);
}


/***********************************************************************************************
 * UnitClass::Mission_Guard -- Special guard mission override processor.                       *
 *                                                                                             *
 *    Handles the guard mission for the unit. If the IQ is high enough and the unit is         *
 *    a harvester, it will begin to harvest automatically. An MCV might autodeploy.            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the time delay before this command is executed again.                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/08/1995 JLB : Created.                                                                 *
 *   05/08/1995 JLB : Fixes gunboat problems.                                                  *
 *=============================================================================================*/
int UnitClass::Do_MISSION_GUARD(void)
{
	bool needs_dock = true;
	if (/*House->IsBaseBuilding &&*/ !House->Is_Human_Player() && (Class->IsToHarvest || Class->IsToVeinHarvest)) {
		if (Class->IsAerialHarvester) {
			needs_dock = !Has_Active_Matching_Dock(this);
		} else {
			for (int i = 0; i < Class->Dock.Count(); i++) {
				if (House->BQuantity.Value(Class->Dock[i]->HeapID) > 0) {
					needs_dock = false;
					break;
				}
			}
		}
	}

	if (needs_dock || (Class->IsToHarvest && House->IsTiberiumShort)) {
		if (Class->DeploysInto == Rule->BuildConst[0] && Can_Deploy_Now() && House->IsBaseBuilding && !House->Is_Human_Player()) {
			Assign_Mission(MISSION_UNLOAD);
			return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
		}
		if (Class->IsToVeinHarvest && IsDroppedFromTeam) {
			IsDroppedFromTeam = false;
			Assign_Mission(MISSION_HARVEST);
		}
	} else {
		Assign_Mission(MISSION_HARVEST);
		return(1);
//		return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
	}
	return(BASECLASS::Do_MISSION_GUARD());
}


/***********************************************************************************************
 * UnitClass::Mission_Move -- Handles special move mission overrides.                          *
 *                                                                                             *
 *    This routine intercepts the normal move mission and if a gunboat is being processed,     *
 *    changes its mission to hunt. This is an attempt to keep the gunboat on the hunt mission  *
 *    regardless of what the player did.                                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the number of ticks before this routine should be called again.            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/09/1995 JLB : Created.                                                                 *
 *   09/28/1995 JLB : Harvester stick in guard mode if no more refineries.                     *
 *=============================================================================================*/
int UnitClass::Do_MISSION_MOVE(void)
{
	IsHarvesting = false;

	/*
	**	Always make sure that that transport door is closed if the vehicle is moving.
	*/
	if (!Door.Is_Door_Closed()) {
		APC_Close_Door();
	}

	/*
	**	VehicleFireOnMove (Definitive rules), RA2 style: a player's armed vehicle keeps driving but engages any
	**	enemy that comes within weapon range (the base class already does this for computer
	**	houses). Out-of-range targets are dropped, never chased (see Firing_AI). Harvesters,
	**	stealth units, healers and vehicles that must stop or deploy to fire are left alone.
	*/
	bool const scan = Fires_On_Route() && (NavCom != NULL || Locomotion->Is_Moving());
	if (scan) {
		Target_Something_Nearby(Get_Coord(), THREAT_RANGE);
	}

	int const delay = BASECLASS::Do_MISSION_MOVE();
	return(scan ? std::min(delay, ROUTE_FIRE_SCAN_DELAY) : delay);
}


/// <summary>
/// Can this vehicle pick up targets of opportunity while it executes a move order?
/// Only armed, damaging vehicles that are allowed to fire while moving qualify; harvesters,
/// deploy-to-fire vehicles, cloaking units and units with stream weapons that cannot fire on
/// the move are excluded. A Tick Tank qualifies until it is deployed: a player's never digs in by itself.
/// </summary>
/// <returns>bool; Should the unit scan for targets in range while moving?</returns>
bool UnitClass::Can_Acquire_While_Moving(void) const
{
	if (PrimaryWeapon == NULL || !Is_Weapon_Equipped() || Combat_Damage() <= 0) return(false);
	if (Class->IsToHarvest || Class->IsToVeinHarvest) return(false);
	if (Class->IsNoFireWhileMoving || Class->IsDeployToFire) return(false);
	if (Class->IsSmallVisceroid || Class->IsLargeVisceroid || Class->IsJellyfish) return(false);
	if (PrimaryWeapon->UseSparkParticles || PrimaryWeapon->UseFireParticles) return(false);
	if (Is_Allowed_To_Recloak() || Has_Ability(ABILITY_CLOAK)) return(false);
	if (IsTethered || Team != NULL) return(false);
	return(true);
}


/// <summary>
/// Handles the patrol mission for a vehicle.
/// This routine sees the transport door shut before handing the mission over to the
/// normal foot object patrol logic.
/// </summary>
/// <returns>The delay in game frames before this mission should be processed again.</returns>
int UnitClass::Do_MISSION_PATROL(void)
{
	IsHarvesting = false;

	/*
	**	Always make sure that that transport door is closed if the vehicle is moving.
	*/
	if (!Door.Is_Door_Closed()) {
		APC_Close_Door();
	}

	return(BASECLASS::Do_MISSION_PATROL());
}

/***********************************************************************************************
 * UnitClass::Desired_Load_Dir -- Determines the best cell and facing for loading.             *
 *                                                                                             *
 *    This routine examines the unit and adjacent cells in order to find the best facing       *
 *    for the transport and best staging cell for the potential passengers. This location is   *
 *    modified by adjacent cell passability and direction of the potential passenger.          *
 *                                                                                             *
 * INPUT:   passenger   -- Pointer to the potential passenger.                                 *
 *                                                                                             *
 *          moveto      -- Reference to the cell number that specifies where the potential     *
 *                         passenger should move to first.                                     *
 *                                                                                             *
 * OUTPUT:  Returns with the direction the transport should face before opening the transport  *
 *          door.                                                                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/23/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
FacingType UnitClass::Desired_Load_Dir(ObjectClass * passenger, Cell & moveto) const
{
	/*
	**	Determine the ideal facing that provides the least resistance. This would be the direction
	**	of the potential passenger or the current transport facing if it is going to unload.
	*/
	bool const front_unload = (passenger == NULL) && Uses_Front_Unload(*this);
	FacingType face = FACING_N;
	FacingType faceto;
	if (passenger != NULL) {
		DirType direction = direction.Direction(Center_Coord(), passenger->Center_Coord());
		faceto = (FacingType)direction.As_Dir256();
	} else if (front_unload) {
		faceto = (FacingType)(PrimaryFacing.Current()).As_Dir256();
	} else {
		faceto = (FacingType)(PrimaryFacing.Current().Right_180()).As_Dir256();
	}
	int desired = (int)(signed char)faceto;

	/*
	**	Sweep through the adjacent cells in order to find the best candidate.
	*/
	FacingType bestdir = FACING_N;
	int bestval = -1;
	for (; face < FACING_COUNT; face++) {
		int value = 0;
		Cell cellnum = Adjacent_Cell(PositionCell, face);

		/*
		**	Base the initial value of the potential cell according to whether the passenger is
		**	allowed to enter the cell. If it can't, then give such a negative value to the
		**	cell so that it is prevented from ever choosing that cell for load/unload.
		*/
		bool passable = false;
		if (passenger != NULL) {
			passable = (passenger->Can_Enter_Cell(&Map[cellnum], face, Get_Cell_Height()) == MOVE_OK || passenger->PositionCell == cellnum);
		} else {
			CellClass * cell = &Map[Cell(cellnum)];
			if (Ground[cell->Land_Type()].Cost[SPEED_FOOT] == 0 || cell->Flag.Occupy.Building || cell->Flag.Occupy.Vehicle || cell->Flag.Occupy.Monolith || (cell->Flag.Composite & 0x01F) == 0x01F) {
				passable = false;
			} else {
				passable = !(cell->Cell_Techno() && !House->Is_Ally(cell->Cell_Techno()));
			}
		}

		/*
		**	Give more weight to the cells that require the least rotation of the transport or the
		**	least roundabout movement for the potential passenger.
		*/
		if (front_unload) {
			value = TransportExit::Front_Load_Score(passable, int(face), int(faceto));
		} else {
			value = passable ? 128 : -128;
			value -= (int)abs((int)(signed char)DirType(face).As_Dir256() - desired);
			if (face == FACING_S) {
				value -= 100;
			}
		}

		/*
		**	If the value for the potential cell is greater than the last recorded potential
		**	value, then record this cell as the best candidate.
		*/
		if (bestval == -1 || value > bestval) {
			bestval = value;
			bestdir = face;
		}
	}

	/*
	**	If a suitable direction was found, then return with the direction value.
	*/
	FacingType facing = FACING_S;
	moveto = CELL_NONE;
	if (bestval > 0) {
		moveto = Adjacent_Cell(PositionCell, bestdir);
		facing = front_unload
			? (FacingType)TransportExit::Unload_Hull_Facing(int(bestdir), true)
			: (FacingType)Harvester_Load_List[bestdir];
	}

	if (Class->IsTrain) {
		facing = PrimaryFacing.Current().As_Dir8();
	}

	return(facing);
}


/***********************************************************************************************
 * UnitClass::Flag_Attach -- Attaches a house flag to this unit.                               *
 *                                                                                             *
 *    This routine will attach a house flag to this unit.                                      *
 *                                                                                             *
 * INPUT:   house -- The house that is having its flag attached to it.                         *
 *                                                                                             *
 * OUTPUT:  Was the house flag successfully attached to this unit?                             *
 *                                                                                             *
 * WARNINGS:   A unit can only carry one flag at a time. This might be a reason for failure    *
 *             of this routine.                                                                *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/23/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Flag_Attach(HousesType house)
{
	if (house != HOUSE_NONE && Flagged == HOUSE_NONE) {
		Flagged = house;
		Mark(MARK_CHANGE);
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * UnitClass::Flag_Remove -- Removes the house flag from this unit.                            *
 *                                                                                             *
 *    This routine will remove the house flag that is attached to this unit.                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Was the flag successfully removed?                                                 *
 *                                                                                             *
 * WARNINGS:   This routine doesn't put the flag into a new location. That operation must      *
 *             be performed or else the house flag will cease to exist.                        *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/23/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Flag_Remove(void)
{
	if (Flagged != HOUSE_NONE) {
		Flagged = HOUSE_NONE;
		Mark(MARK_CHANGE);
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * UnitClass::Pip_Count -- Fetches the number of pips to display on unit.                      *
 *                                                                                             *
 *    This routine is used to fetch the number of "fullness" pips to display on the unit.      *
 *    This will either be the number of passengers or the percentage full (in 1/5ths) of       *
 *    a harvester.                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of pips to draw on this unit.                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int UnitClass::Pip_Count(void) const
{
	switch (Class->PipScale) {
		case PIPSCALE_TIBERIUM:
			return((int)(Storage.Get_Total_Amount() / (double)Class->Capacity * Class->Max_Pips() + 0.5));

		case PIPSCALE_CHARGE:
			return((int)((Charge / (double)Class->MaxCharge) * Class->Max_Pips() + 0.5));

		default:
			return(BASECLASS::Pip_Count());
	}
}


/***********************************************************************************************
 * UnitClass::APC_Close_Door -- Closes an APC door.                                            *
 *                                                                                             *
 *    This routine will initiate closing of the APC door.                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::APC_Close_Door(void)
{
	Door.Close_Door(Class->DeployTime);
}


/***********************************************************************************************
 * UnitClass::APC_Open_Door -- Opens an APC door.                                              *
 *                                                                                             *
 *    This routine will initiate opening of the APC door.                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::APC_Open_Door(void)
{
	if (!Locomotion->Is_Moving() && !IsRotating) {
		Door.Open_Door(Class->DeployTime);
	}
}


/***********************************************************************************************
 * UnitClass::Crew_Type -- Fetches the kind of crew that this object produces.                 *
 *                                                                                             *
 *    When a unit is destroyed, a crew member might be generated. This routine will return     *
 *    with the infantry type to produce for this unit. This routine will be called for every   *
 *    survivor that is generated.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with a suggested infantry type to generate as a survivor from this unit.   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/13/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
InfantryTypeClass const * UnitClass::Crew_Type(void) const
{
	return(BASECLASS::Crew_Type());
}


/***********************************************************************************************
 * UnitClass::Mission_Repair -- Handles finding and proceeding on a repair mission.            *
 *                                                                                             *
 *    This mission handler will look for a repair facility. If one is found then contact       *
 *    is established and then the normal Mission_Enter logic is performed. The repair facility *
 *    will take over the actual repair coordination process.                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the number of game frames to delay before calling this routine again.      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/02/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int UnitClass::Do_MISSION_REPAIR(void)
{
	BuildingClass * nearest = Find_Docking_Bay(Rule->RepairBay, true);

	IsHarvesting = false;

	/*
	**	If there is no available repair facility, then check to see if there
	**	are any repair facilities at all. If not, then enter this unit
	**	into idle state.
	*/
	if (nearest == NULL) {
		bool has_bay = false;
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass const * b = Buildings[i];
			if (b != NULL && b->IsActive && !b->IsInLimbo && b->Class->IsCanUnitRepair && b->IsOn && b->StunDuration <= 0 &&
				House->Is_Ally(b->House) && b->House->Is_Ally(House) &&
				b->Mission != MISSION_CONSTRUCTION && b->Mission != MISSION_DECONSTRUCTION) {
				has_bay = true;
				break;
			}
		}
		if (!has_bay) {
			Enter_Idle_Mode();
		}
	} else {

		/*
		**	Try to establish radio contact with the repair facility. If contact
		**	was established, then proceed with normal enter mission, which handles
		**	the repair process.
		*/
		if (Transmit_Message(RADIO_HELLO, nearest) == RADIO_ROGER) {
			Assign_Mission(MISSION_ENTER);
			Assign_Destination(nearest);
			return(1);
		}
	}

	/*
	**	If no action could be performed at this time, then wait
	**	around for a bit before trying again.
	*/
	return(Current_Mission_Control().Normal_Delay());
}


/***********************************************************************************************
 * UnitClass::Fire_Direction -- Determines the direction of firing.                            *
 *                                                                                             *
 *    This routine will return with the facing that a projectile will travel if it was         *
 *    fired at this instant. The facing should match the turret facing for those units         *
 *    equipped with a turret. If the unit doesn't have a turret, then it will be the facing    *
 *    of the body.                                                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the default firing direction for a projectile.                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/25/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
DirType UnitClass::Fire_Direction(void) const
{
	if (Class->IsTurretEquipped && !Class->IsLockTurret) {
		return(SecondaryFacing.Current());
	}
	if (Class->TurretArc > 0 && TarCom != NULL) {
		return(DirType(ReverseMove::Clamp_To_Arc(PrimaryFacing.Current().Facing, Direction(TarCom).Facing, ReverseMove::Arc_From_Degrees(Class->TurretArc))));
	}

	return(BASECLASS::Fire_Direction());
}


/***********************************************************************************************
 * UnitClass::Can_Fire -- Determines if turret can fire upon target.                           *
 *                                                                                             *
 *    This routine determines if the turret can fire upon the target                           *
 *    specified.                                                                               *
 *                                                                                             *
 * INPUT:   target   -- The target to fire upon.                                               *
 *                                                                                             *
 *          which    -- Which weapon to use to determine legality to fire. 0=primary,          *
 *                      1=secondary.                                                           *
 *                                                                                             *
 * OUTPUT:  Returns the fire status type that indicates if firing is allowed and if not, why.  *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/26/1994 JLB : Created.                                                                 *
 *   06/01/1994 JLB : Returns reason why it can't fire.                                        *
 *=============================================================================================*/
FireErrorType UnitClass::Can_Fire(AbstractClass * target, int which) const
{
	FireErrorType	fire = BASECLASS::Can_Fire(target, which);

	if (fire == FIRE_OK || fire == FIRE_FACING) {
		bool buildable = Map[(Coord const &)PositionCoord].Can_Build_Here();
		if (Class->IsDeployToFire && Deploy_To_Fire() && !buildable) {
			return(FIRE_MUST_DEPLOY);
		}
	}

	if (fire == FIRE_OK) {
		if (IsTethered && Contact_With_Whom() != NULL && Contact_With_Whom()->RTTI == RTTI_BUILDING) {
			return(FIRE_CANT);
		}

		WeaponTypeClass const * weapon = Get_Class_Weapon_Data(which)->Weapon;
		if (weapon == NULL || weapon->Bullet == NULL) {
			return(FIRE_CANT);
		}

		if (Combat_Damage(which) < 0) {
			TechnoClass const * techno = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)target);
			if (!Can_Heal_Target(techno, which) || techno->HealthRatio >= Rule->ConditionGreen) {
				return(FIRE_ILLEGAL);
			}
		}

		/*
		**	If this unit cannot fire while moving, then bail.
		*/
		if ((Class->IsNoFireWhileMoving /*!Class->IsTurretEquipped || Class->IsLockTurret*/) && NavCom != NULL) {
			return(FIRE_MOVING);
		}

		if ((weapon->UseSparkParticles || weapon->UseFireParticles) && NavCom != NULL) {
			return(FIRE_MOVING);
		}

		/*
		**	If the turret is rotating and the projectile isn't a homing type, then
		**	firing must be delayed until the rotation stops.
		*/
		bool const crane_repair = HealerSupport::Is_Crane_Repairer(true, Class->IsTurretEquipped, Combat_Damage(which) < 0, weapon->UseSparkParticles);
		bool const omni_fire = weapon->IsOmniFire || crane_repair;
		if (!IsFiring && IsRotating && weapon->Bullet->ROT == 0 && !omni_fire) {
			return(FIRE_ROTATING);
		}

		if (!Class->IsLargeVisceroid && !Class->IsSmallVisceroid && !Class->IsJellyfish && !omni_fire) {
			DirType turret;
			/*
			**	Determine if the turret facing isn't too far off of facing the target.
			*/
			if (Class->IsTurretEquipped && !Class->IsLockTurret) {
				turret = SecondaryFacing.Current();
			} else {
				turret = PrimaryFacing.Current();
			}
			DirType rot = (weapon->Bullet->ROT ? DIR_STEP_16 : DIR_STEP_32);

			// Gimbaled forward cone (TurretArc on a fixed gun) widens aim tolerance stationary and moving.
			if ((!Class->IsTurretEquipped || Class->IsLockTurret) && Class->TurretArc > 0) {
				rot = DirType(ReverseMove::Fixed_Gun_Arc(rot.Facing, ReverseMove::Arc_From_Degrees(Class->TurretArc)));
			}
			// ReverseFireArc: a fixed gun that reverses or fires from its route covers the octant its hull points into.
			if ((!Class->IsTurretEquipped || Class->IsLockTurret) && (Is_Reversing() || Fires_On_Route())) {
				rot = DirType(ReverseMove::Fixed_Gun_Arc(rot.Facing, ReverseMove::Arc_From_Degrees(Rule->ReverseFireArc)));
			} else if (Rule->HealerEscort && Combat_Damage(which) < 0 && (!Class->IsTurretEquipped || Class->IsLockTurret)) {
				rot = DIR_STEP_16;
			}
			if (rot < (turret - Direction(target))) {
				return(FIRE_FACING);
			} else {
				//return(BASECLASS::Can_Fire(target, which));
			}

		}

		FireErrorType locomotion_fire = (Locomotion != NULL) ? Locomotion->Can_Fire() : FIRE_CANT;
		if (locomotion_fire != FIRE_OK) {
			return(locomotion_fire);
		}
	}
	return(fire);
}


/***********************************************************************************************
 * UnitClass::Fire_At -- Try to fire upon the target specified.                                *
 *                                                                                             *
 *    This routine is the auto-fire logic for the turret. It will check                        *
 *    to see if firing is technically legal given the specified target.                        *
 *    If it is legal to fire, it does so. It is safe to call this routine                      *
 *    every game tick.                                                                         *
 *                                                                                             *
 * INPUT:   target   -- The target to fire upon.                                               *
 *                                                                                             *
 *          which    -- Which weapon to use when firing. 0=primary, 1=secondary.               *
 *                                                                                             *
 * OUTPUT:  bool; Did firing occur?                                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/26/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
BulletClass * UnitClass::Fire_At(AbstractClass * target, int which)
{
	BulletClass * bullet = NULL;
	WeaponTypeClass const * weap = Get_Class_Weapon_Data(which)->Weapon;
	if (weap == NULL) return(NULL);

	bool sync = false;
	if (which != 1 && which != TertiaryWeapon::Slot) {
		int burst = BurstIndex % weap->Burst;
		int frame = burst < 2 ? Class->FiringSyncFrame[burst] : -1;
		sync = FiringSyncDelay != -1 && frame != -1;
	}

	if (Can_Fire(target, which) == FIRE_OK) {
		bullet = BASECLASS::Fire_At(target, which);

		if (bullet != NULL) {
			if (which != TertiaryWeapon::Slot && weap->Attack > 0 && !Vehicle3D::Kicks_Itself(*this)) {
				DirType const fire_dir = Class->IsTurretEquipped ? SecondaryFacing.Current() : PrimaryFacing.Current();
				VehicleAttitude::Note_Fire(this, fire_dir, static_cast<float>(weap->Attack));
			}

			/*
			**	Possible reload timer set.
			*/
			if (Class->MaxAmmo > 0 && !Class->IsManualReload && Reload == 0) {
				Reload = TICKS_PER_SECOND * 30;
			}

			if (!sync && Class->FiringFrames > 0) {
				FiringSyncDelay = 2 * Class->FiringFrames - 1;
			}

			/*
			** If open-topped transport, passengers also fire upon target
			*/
			if (Class->IsOpenTopped && Cargo.Is_Something_Attached()) {
				Cargo.Fire_Open_Topped(this, target);
			}
		}
	}

	return(bullet);
}


/***********************************************************************************************
 * UnitClass::Class_Of -- Fetches a reference to the class type for this object.               *
 *                                                                                             *
 *    This routine will fetch a reference to the TypeClass of this object.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with reference to the type class of this object.                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
ObjectTypeClass const * UnitClass::Class_Of(void) const
{
	return(Class);
}


/***********************************************************************************************
 * UnitClass::Tiberium_Load -- Determine the Tiberium load as a percentage.                    *
 *                                                                                             *
 *    Use this routine to determine what the Tiberium load is (as a floating point percentage).*
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the current "fullness" rating for the object.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/17/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
double UnitClass::Tiberium_Load(void) const
{
	if (Class->IsToHarvest) {
		return(Storage.Get_Total_Amount() / (double)Class->Capacity);
	}
	return(0.0);
}


/***********************************************************************************************
 * UnitClass::Approach_Target -- Handles approaching the target in order to attack it.         *
 *                                                                                             *
 *    This routine will check to see if the target is infantry and it can be overrun. It will  *
 *    try to overrun the infantry rather than attack it. This only applies to computer         *
 *    controlled vehicles. If it isn't the infantry overrun case, then it falls into the       *
 *    base class for normal (complex) approach algorithm.                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/17/1995 JLB : Created.                                                                 *
 *   07/12/1995 JLB : Flamethrower tanks don't overrun -- their weapon is better.              *
 *=============================================================================================*/
void UnitClass::Approach_Target(void)
{
	// PlayerAutoCrush: a player's crusher attacking or attack-moving drives over a close enemy soldier.
	if (House->Is_Human_Player() && TarCom != NULL && NavCom == NULL && TarCom->RTTI == RTTI_INFANTRY &&
			(Class->IsCrusher || Has_Ability(ABILITY_CRUSHER)) && Distance(TarCom) < Rule->CrushDistance) {
		InfantryClass const * soldier = (InfantryClass const *)TarCom;
		bool const enemy = !House->Is_Ally(soldier) && !soldier->Class->IsCivilian && soldier->House != NULL && !soldier->House->Class->IsMultiplayPassive;
		bool const attacking = Mission == MISSION_ATTACK || Mission == MISSION_PATROL;
		if (soldier->Class->IsCrushable && !Is_Uncrushable_Here(soldier) && Stance::Drives_Over(Rule->IsAutoCrush || Class->IsAutoCrush, Stance, attacking, enemy)) {
			Assign_Destination(TarCom);
			return;
		}
	}

	/*
	**	Only if there is a legal target should the approach check occur.
	*/
	if (!House->Is_Human_Player() && TarCom != NULL && NavCom == NULL) {

		/*
		**	Special case:
		**	If this is for a unit that can crush infantry, and the target is
		**	infantry, AND the infantry is pretty darn close, then just try
		**	to drive over the infantry instead of firing on it.
		*/
		TechnoClass * target = Dynamic_Cast<TechnoClass *>(TarCom);
		if (Combat_Damage() >= 0 && (Class->IsCrusher || Has_Ability(ABILITY_CRUSHER)) && Distance(TarCom) < Rule->CrushDistance && target && !House->Is_Ally(target) && ((TechnoTypeClass const *)(target->Class_Of()))->IsCrushable && !Is_Uncrushable_Here(target) && (Class->IsAutoCrush || !House->Is_Human_Player())) {
			Assign_Destination(TarCom);
			return;
		}
	}

	/*
	**	When a ground unit with a minimum-range weapon (artillery, juggernaut, hover MLRS, reaper)
	**	is too close to its target (inside MinimumRange or above the 45-degree downward cliff angle),
	**	FootClass::Approach_Target would either chase moving targets straight into point-blank range,
	**	clamp deployable units' search radius below MinimumRange, or retreat all the way to max range.
	**	Search outward from just past MinimumRange instead so the unit backs up only as far as needed
	**	to reach a legal firing (and, if DeployToFire, buildable) cell.
	*/
	if (TarCom != NULL && Locomotion != NULL && !Class->IsJellyfish && !Is_Cliff_Leaping() && !In_Air()) {
		CLSID clsid;
		IPersistPtr persist(Locomotion);
		persist->GetClassID(&clsid);
		bool const flyer = (clsid == CLSID_JumpjetLocomotion);
		bool const answers_from_post = CurrentMission == MISSION_ATTACK && On_Sticky_Post();
		bool const drops_target = (CurrentMission == MISSION_STICKY
			|| Stance::Drops_Far_Target(Stance, Stance::Is_Ordered_Attack(AttackOrderFrame >= 0, CurrentMission == MISSION_ATTACK), answers_from_post));
		if (!flyer && !drops_target) {
			int const primary = What_Weapon_Should_I_Use(TarCom);
			WeaponTypeClass * const wp = Get_Class_Weapon_Data(primary)->Weapon;
			if (wp != NULL && wp->MinimumRange > 0 && !In_Range(TarCom, primary)) {
				Coord const my_coord = Center_Coord();
				Coord const tcoord = TarCom->Center_Coord();
				Coord const delta = my_coord - tcoord;
				int const start_range = ShotLine::Min_Range_Retreat_Start(
					wp->MinimumRange, delta.Length(), Point2D(delta).Length(), my_coord.Z - tcoord.Z, (CELL_LEPTON * 3) / 4);
				if (start_range > 0) {
					bool const water_only = Uses_Water_Surface_Only();
					if (NavCom != NULL) {
						if (RouteQueue.Count() > 0) {
							return;
						}
						bool nav_ok = false;
						if (NavCom != TarCom) {
							Cell const navcell = NavCom->Center_Coord().As_Cell();
							if (Map.In_Local_Radar(navcell)) {
								Coord navcoord(navcell, 0);
								navcoord.Z = Map.Get_Height_GL(navcoord);
								bool const nav_bridge = !water_only && Map[navcell].IsUnderBridge;
								if (nav_bridge) {
									navcoord.Z += BRIDGE_LEPTON_HEIGHT;
								}
								bool const deploy_ok = !Class->IsDeployToFire
									|| (Map[navcell].Can_Build_Here() && (nav_bridge || !BadlandsFlood::Is_Channel_Cell(navcell)));
								if (deploy_ok && TClass->In_Range(navcoord, TarCom, wp)) {
									nav_ok = true;
								}
							}
						}
						if (nav_ok || (NavCom != TarCom && Frame >= ApproachFrame && Frame - ApproachFrame < APPROACH_REPLAN_FRAMES)) {
							return;
						}
					} else if (RouteQueue.Count() > 0) {
						Assign_Destination(RouteQueue[0], false);
						RouteQueue.Delete_Index(0);
						return;
					}

					int maxrange = Weapon_Range(primary);
					if (TarCom->RTTI == RTTI_BUILDING) {
						BuildingClass * const obj = (BuildingClass *)TarCom;
						if (obj != NULL) {
							maxrange += ((obj->Class->Width() + obj->Class->Height()) * (CELL_LEPTON / 4));
						}
					}

					Cell const tcell = tcoord.As_Cell();
					Cell const here = Destination_Coord().As_Cell();
					MZoneType const mzone = TClass->MZone;
					int const here_zone = Map.Get_Cell_Zone(here, mzone, IsOnBridge);
					Dir256 const dir = DirType().Direction(tcoord, my_coord).As_Dir256();

					static int const _retreat_angles[] = {
						DIR_MIN,
						DIR_STEP_32, -DIR_STEP_32,
						DIR_STEP_16, -DIR_STEP_16,
						DIR_STEP_16 + DIR_STEP_32, -(DIR_STEP_16 + DIR_STEP_32),
						DIR_STEP_8, -DIR_STEP_8,
						DIR_STEP_8 + DIR_STEP_16, -(DIR_STEP_8 + DIR_STEP_16),
						DIR_STEP_4, -DIR_STEP_4,
						DIR_STEP_4 + DIR_STEP_16, -(DIR_STEP_4 + DIR_STEP_16),
						DIR_STEP_4 + DIR_STEP_8, -(DIR_STEP_4 + DIR_STEP_8),
						DIR_STEP_4 + DIR_STEP_8 + DIR_STEP_16, -(DIR_STEP_4 + DIR_STEP_8 + DIR_STEP_16),
						DIR_STEP_2
					};

					Cell trycell = tcell;
					bool found = false;
					for (int range = start_range; !found && range <= maxrange; range += CELL_LEPTON) {
						for (int const angle_offset : _retreat_angles) {
							Cell const cand = Move_Coord(tcoord, DirType((Dir256)((dir + angle_offset) & 0xFF)).Snap_To_256(), range).As_Cell();
							if (!Map.In_Local_Radar(cand)) {
								continue;
							}
							bool const cand_bridge = !water_only && Map[cand].IsUnderBridge;
							if (Class->IsDeployToFire && (!Map[cand].Can_Build_Here() || (!cand_bridge && BadlandsFlood::Is_Channel_Cell(cand)))) {
								continue;
							}
							Coord cand_coord(cand, 0);
							cand_coord.Z = Map.Get_Height_GL(cand_coord);
							if (cand_bridge) {
								cand_coord.Z += BRIDGE_LEPTON_HEIGHT;
							}
							if (!TClass->In_Range(cand_coord, TarCom, wp)) {
								continue;
							}
							int const cand_zone = Map.Get_Cell_Zone(cand, mzone, cand_bridge);
							bool const zone_ok = (cand_zone == here_zone) || Cliff_Leap_Reaches(here, cand, !water_only && IsOnBridge, cand_bridge);
							if (!zone_ok || !Map[cand].Is_Clear_To_Move(TClass->Speed, false, false, cand_zone, mzone, -1, !water_only)) {
								continue;
							}
							int const destdist = std::max(abs(here.X - cand.X), abs(here.Y - cand.Y));
							if (Search.Test_Cell_Walk(here, cand, this, Is_Moving_Onto_Bridge(), cand_bridge, MZONE_NONE) <= destdist + 8
								|| Cliff_Leap_Reaches(here, cand, Is_Moving_Onto_Bridge(), cand_bridge)) {
								trycell = cand;
								found = true;
								break;
							}
						}
					}

					if (found) {
						ApproachTargetCell = tcell;
						ApproachFrame = Frame;
						ApproachUnreachableFrame = -1;
						Assign_Destination(&Map[trycell]);
						return;
					}
				}
			}
		}
	}

	/*
	**	In the other cases, uses the more complex "get to just within weapon range"
	**	algorithm.
	*/
	BASECLASS::Approach_Target();
}


/***********************************************************************************************
 * DriveClass::Overrun_Square -- Handles vehicle overrun of a cell.                            *
 *                                                                                             *
 *    This routine is called when a vehicle enters a square or when it is about to enter a     *
 *    square (controlled by parameter). When a vehicle that can crush infantry enters a        *
 *    cell that contains infantry, then the infantry will be destroyed (regardless of          *
 *    affiliation). When a vehicle threatens to overrun a square, all occupying infantry       *
 *    will attempt to get out of the way.                                                      *
 *                                                                                             *
 * INPUT:   cell     -- The cell that is, or soon will be, entered by a vehicle.               *
 *                                                                                             *
 *          threaten -- Don't kill, but just threaten to enter the cell.                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Process_Infantry_Collisions(void)
{
	if (!Rule->IsInfantryPhysics || !IsActive || IsInLimbo || !IsDown || Class == NULL || CurrentTube >= TUBE_FIRST || HeightAGL > 16 || !Considered_Vehicle() || Class->IsNonVehicle) {
		return;
	}
	if (Locomotion == NULL || !Locomotion->Is_Moving_Now()) {
		return;
	}
	int const speed_lpt = static_cast<int>(std::max(0, Get_Max_Speed()) * std::clamp(Speed, 0.0, 1.0));
	if (speed_lpt <= 0) {
		return;
	}

	bool const is_harv_or_mcv = Class->IsToHarvest || Class->IsToVeinHarvest || (Class->DeploysInto != NULL && Class->DeploysInto->IsConstructionYard);
	bool const is_crusher = Class->IsCrusher || Has_Ability(ABILITY_CRUSHER);
	bool const is_mech = (Class->Locomotor == CLSID_MechLocomotion || Class->Locomotor == CLSID_WalkLocomotion);
	bool const is_heavy_hull = is_harv_or_mcv || is_crusher || Class->IsTrain;
	bool const fast_non_crusher = !is_crusher && Class->MaxSpeed >= 8 && (Mission == MISSION_MOVE || Mission == MISSION_QMOVE);

	Cell cells[2] = { PositionCell, CELL_NONE };
	int cell_count = 1;
	Coord const head_to = Locomotion->Head_To_Coord();
	if (head_to != COORD_NONE) {
		Cell const hcell = head_to.As_Cell();
		if (Map.In_Radar(hcell) && hcell != PositionCell) {
			cells[cell_count++] = hcell;
			if (fast_non_crusher || Is_Wheeled_Locomotion(Class->Locomotor)) {
				CellClass * hptr = &Map[hcell];
				bool const hbridge = IsOnBridge && hptr->IsUnderBridge;
				unsigned char const occ = hbridge ? hptr->BridgeFlag.Composite : hptr->Flag.Composite;
				if ((occ & 0x1F) && Can_Warn_Infantry(*this, *hptr, hbridge)) {
					hptr->Incoming(COORD_NONE, true, false, hbridge);
				}
			}
		}
	}

	struct Cand
	{
		InfantryClass * Inf;
		int ID;
	};
	Cand cands[16];
	int cand_count = 0;

	for (int ci = 0; ci < cell_count; ci++) {
		Cell const c = cells[ci];
		if (!Map.In_Radar(c)) {
			continue;
		}
		CellClass const * cptr = &Map[c];
		bool const bridge = IsOnBridge && cptr->IsUnderBridge;
		ObjectClass * obj = cptr->Cell_Occupier(bridge);
		while (obj != NULL && cand_count < 16) {
			if (obj->RTTI == RTTI_INFANTRY && obj->IsActive && !obj->IsInLimbo && obj->IsDown && obj->Strength > 0) {
				InfantryClass * inf = static_cast<InfantryClass *>(obj);
				int const id = inf->Fetch_ID();
				bool dup = false;
				for (int j = 0; j < cand_count; j++) {
					if (cands[j].ID == id) {
						dup = true;
						break;
					}
				}
				if (!dup) {
					cands[cand_count++] = Cand{inf, id};
				}
			}
			obj = obj->Next;
		}
	}

	if (cand_count == 0) {
		return;
	}
	std::sort(cands, cands + cand_count, [](Cand const & a, Cand const & b) { return(a.ID < b.ID); });

	int dir256 = static_cast<int>(PrimaryFacing.Current().As_Dir256());
	if (Is_Reversing() || (IsReverseDriving && Can_Back_Out())) {
		dir256 = (dir256 + 128) & 0xFF;
	}
	int const weight_centi = std::max(0, static_cast<int>(Class->Weight * 100.0 + 0.5));
	int const veh_mass = InfantryPhysics::Effective_Vehicle_Mass(weight_centi, Class->MaxStrength, Class->IsTrain, is_harv_or_mcv, is_crusher, is_mech);
	int const cur_frame = static_cast<int>(Frame);
	int const my_id = Fetch_ID();
	int const my_house = House != NULL ? static_cast<int>(House->HeapID) : -1;

	for (int i = 0; i < cand_count; i++) {
		if (!IsActive || IsInLimbo || !IsDown || Strength <= 0) {
			break;
		}
		InfantryClass * inf = cands[i].Inf;
		if (inf == NULL || !inf->IsActive || inf->IsInLimbo || !inf->IsDown || inf->Strength <= 0 || inf->Fetch_ID() != cands[i].ID || inf->CurrentTube >= TUBE_FIRST) {
			continue;
		}
		if (Is_Uncrushable_Here(inf) || Horde::Shields(inf)) {
			continue;
		}
		bool on_cooldown = false;
		for (RecentInfHit const & h : RecentInfHits) {
			if (h.ID == cands[i].ID && (cur_frame - h.Frame) >= 0 && (cur_frame - h.Frame) < InfantryPhysics::HIT_COOLDOWN_FRAMES) {
				on_cooldown = true;
				break;
			}
		}
		if (on_cooldown) {
			continue;
		}

		if (inf->Class->IsVehicleThief && inf->NavCom == this && !Class->IsTrain && (House == NULL || !House->Is_Ally(inf))) {
			IsOwnedByPlayer = inf->IsOwnedByPlayer;
			Detach_All(false);
			Achievements_Note_Capture(this, House, inf->House, inf);
			Captured(inf->House);
			inf->Delete_Me();
			return;
		}
		if (Can_Be_Commandeered_By(inf) && inf->NavCom == this) {
			continue;
		}

		InfantryPhysics::VehicleContactInput in;
		in.VehX = PositionCoord.X;
		in.VehY = PositionCoord.Y;
		in.Dir256 = dir256;
		in.SpeedLpt = speed_lpt;
		in.VehMass = veh_mass;
		in.IsCrusher = is_crusher;
		in.IsTrain = Class->IsTrain;
		in.IsHeavyHull = is_heavy_hull;
		in.VehicleId = my_id;

		Coord const inf_coord = inf->PositionCoord;
		in.SolX = inf_coord.X;
		in.SolY = inf_coord.Y;
		in.SolMaxHp = inf->Class->MaxStrength;
		in.SolCurHp = inf->Strength;
		in.IsCrushable = inf->Class->IsCrushable;
		in.IsCyborg = inf->Class->IsCyborg;
		in.IsDoggie = inf->Class->IsDoggie;
		in.IsProneOrWebbed = inf->IsProne || inf->Doing == DO_STRUGGLE;
		in.IsAlly = House != NULL && House->Is_Ally(inf);
		in.SoldierId = cands[i].ID;

		InfantryPhysics::ContactResult const res = InfantryPhysics::Evaluate_Vehicle_Contact(in);
		if (res.Kind == InfantryPhysics::ContactKind::None
			|| (res.Kind == InfantryPhysics::ContactKind::AlliedNudge && !Can_Step_Aside(*inf))) {
			continue;
		}

		// Record per-soldier cooldown in the oldest slot (or update an existing entry).
		int slot = 0;
		for (int s = 1; s < 4; s++) {
			if (RecentInfHits[s].ID == cands[i].ID) {
				slot = s;
				break;
			}
			if (RecentInfHits[s].Frame < RecentInfHits[slot].Frame) {
				slot = s;
			}
		}
		RecentInfHits[slot].ID = cands[i].ID;
		RecentInfHits[slot].Frame = cur_frame;

		if (!Class->IsTrain) {
			if (res.RockPermille > 0) {
				Rock(inf_coord, static_cast<float>(res.RockPermille) / 500.0f);
			}
			if (res.VehicleSpeedKeepPermille < 1000) {
				Set_Speed(std::max(0.15, Speed * (static_cast<double>(res.VehicleSpeedKeepPermille) / 1000.0)));
			}
		}

		if (res.Kind == InfantryPhysics::ContactKind::AlliedNudge) {
			if (Can_Step_Aside(*inf) && !inf->Yield_To_Priority_Mover(this, inf->Get_Cell(), Travel_Facing().As_Dir8())) {
				inf->Scatter(PositionCoord, false, false);
			}
		} else if (res.Kind == InfantryPhysics::ContactKind::UnderHullCrush) {
			Coord const inf_center = inf->Center_Coord();
			int fx_q12 = 0;
			int fy_q12 = 0;
			InfantryPhysics::Heading_Unit_Q12(dir256, fx_q12, fy_q12);
			Coord const crush_from(
				inf_center.X - (fx_q12 * 48) / InfantryPhysics::Q12,
				inf_center.Y - (fy_q12 * 48) / InfantryPhysics::Q12,
				inf_center.Z);
			ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*inf, crush_from);
			int const crush_dmg = std::max(1, inf->Class->MaxStrength);
			ShaderFX::Object_Hit(fx_hit, crush_dmg, nullptr, true);
			DamageFX::Object_Crushed(fx_hit);
			bool const on_water = !inf->IsOnBridge && Map[inf_center].Land_Type() == LAND_WATER;
			if (!on_water) {
				if (inf->Class->IsCyborg) {
					if (Rule->InfantryExplode != NULL) {
						new AnimClass(Rule->InfantryExplode, inf_center);
					}
				} else if (!inf->Class->IsDoggie) {
					if (Scen != NULL && Rule->DeadBodies.Count() > 0) {
						AnimClass * const corpse = new AnimClass(Rule->DeadBodies.Pick(Scen->RandomNumber), inf_center);
						if (corpse != NULL && inf->House != NULL) {
							corpse->OwnerHouse = inf->House->HeapID;
						}
						if (corpse != NULL) {
							InfantryPhysicsFX::Note_Crushed(*inf, res.Impulse.VxQ8, res.Impulse.VyQ8, corpse->Fetch_ID());
						}
					}
				} else {
					InfantryPhysicsFX::Spawn_Corpse(*inf, res.Impulse.VxQ8, res.Impulse.VyQ8, res.Impulse.VzQ8, true, true);
				}
			}
			Sound_Effect(inf->Class_Of()->CrushSound, PositionCoord);
			UnitChatter::Note_Crush(this);
			Do_Uncloak();
			inf->Record_The_Kill(this);
			inf->Mark(MARK_UP);
			inf->Limbo();
			inf->Delete_Me();
		} else if (res.Kind == InfantryPhysics::ContactKind::KineticRam) {
			ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*inf, PositionCoord);
			if (res.Damage >= inf->Strength) {
				int const kill_dmg = std::max(1, res.Damage);
				ShaderFX::Object_Hit(fx_hit, kill_dmg, nullptr, true);
				DamageFX::Object_Hit(fx_hit, nullptr, kill_dmg, nullptr, true);
				if (inf->Class->IsCyborg && (inf->IsOnBridge || Map[inf_coord].Land_Type() != LAND_WATER) && Rule->InfantryExplode != NULL) {
					new AnimClass(Rule->InfantryExplode, inf->Center_Coord());
				}
				InfantryPhysicsFX::Spawn_Corpse(*inf, res.Impulse.VxQ8, res.Impulse.VyQ8, res.Impulse.VzQ8, false, !inf->Class->IsCyborg);
				Do_Uncloak();
				inf->Record_The_Kill(this);
				inf->Mark(MARK_UP);
				inf->Limbo();
				inf->Delete_Me();
			} else {
				int dmg = res.Damage;
				ResultType const ram_res = inf->Take_Damage(dmg, 0, Rule->C4Warhead, this, true);
				if (ram_res == RESULT_DESTROYED) {
					int const kill_dmg = std::max(1, dmg);
					ShaderFX::Object_Hit(fx_hit, kill_dmg, Rule->C4Warhead, true);
					DamageFX::Object_Hit(fx_hit, nullptr, kill_dmg, Rule->C4Warhead, true);
				} else if (inf->IsActive && !inf->IsInLimbo && inf->IsDown && inf->Strength > 0) {
					inf->Link_Knockback(res.Impulse, my_house, my_id);
				}
			}
		}
	}
}


void UnitClass::Overrun_Square(Cell const & cell, bool threaten)
{
	if (!threaten && Rule->IsInfantryPhysics) {
		Process_Infantry_Collisions();
		return;
	}
	CellClass * cellptr = &Map[cell];
	bool isbridge = false;

	if (cellptr->IsUnderBridge && (!cellptr->Is_Overlay_Elevated_Rail() || Class->IsTrain)) {
		isbridge = IsOnBridge || (Map[Center_Coord().As_Cell()].Height == (cellptr->Height + cellptr->Bridge_Height_Levels()));
	}

	if (Class->IsCrusher || Has_Ability(ABILITY_CRUSHER)) {
		if (threaten) {

			/*
			**	If the cell contains infantry, then they will panic when a vehicle tries
			**	drive over them. Have the infantry run away instead.
			*/
			if (isbridge) {

				/*
				**	Scattering is controlled by the game difficulty level.
				*/
				if ((cellptr->BridgeFlag.Composite & 0x1F) && Can_Warn_Infantry(*this, *cellptr, true)) {
					cellptr->Incoming(COORD_NONE, true, false, true);
				}

			} else {

				/*
				**	Scattering is controlled by the game difficulty level.
				*/
				if ((cellptr->Flag.Composite & 0x1F) && Can_Warn_Infantry(*this, *cellptr, false)) {
					cellptr->Incoming(COORD_NONE, true, false, false);
				}
			}
		} else {
			ObjectClass * object = cellptr->Cell_Occupier(isbridge);
			int crushed = false;
			while (object != NULL) {
				if (object->Class_Of()->IsCrushable && !Is_Uncrushable_Here(object) && (!House->Is_Ally(object) || Class->IsTrain) && Relative_Distance(object->Center_Coord()) < CELL_LEPTON*64) {

					/*
					**	If we're running over infantry, let's see if the infantry we're
					**	squashing is a thief trying to capture us.  If so, let him succeed.
					*/
					if (object->RTTI == RTTI_INFANTRY && ((InfantryClass *)object)->Class->IsVehicleThief && ((InfantryClass *)object)->NavCom == this && !Class->IsTrain && !Class->IsImmune) {
						ObjectClass * next = object->Next;
						IsOwnedByPlayer = ((InfantryClass *)object)->IsOwnedByPlayer;
						Detach_All(false);
						Achievements_Note_Capture(this, House, ((InfantryClass *)object)->House, (InfantryClass *)object);
						Captured(((InfantryClass *)object)->House);
						object->Delete_Me();
						object = next;
					} else {

						ObjectClass * next = object->Next;
						crushed = true;

						/*
						**	Record credit for the kill(s)
						*/
						if (object->RTTI == RTTI_INFANTRY) {
							ShaderFX::HitInfo const fx_hit = ShaderFX::Hit_Prepare(*object, PositionCoord);
							int const crush_dmg = std::max(1, object->Class_Of()->MaxStrength);
							ShaderFX::Object_Hit(fx_hit, crush_dmg, nullptr, true);
							DamageFX::Object_Crushed(fx_hit);
						}
						Sound_Effect(object->Class_Of()->CrushSound, PositionCoord);
						UnitChatter::Note_Crush(this);	// Presentation only: the kill noted next is a crush.
						object->Record_The_Kill(this);
						object->Mark(MARK_UP);
						object->Limbo();
						object->Delete_Me();

						object = next;
					}
				} else {
					object = object->Next;
				}
			}
			if (crushed) Do_Uncloak();
		}
	}
}


/***********************************************************************************************
 * UnitClass::Assign_Destination -- Assign a destination to a unit.                            *
 *                                                                                             *
 *    This will assign the specified destination to the unit. It is presumed that doing is     *
 *    is all that is needed in order to cause the unit to move to the specified destination.   *
 *                                                                                             *
 * INPUT:   target   -- The target (location) to move to.                                      *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/09/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Assign_Destination(AbstractClass * target, bool immediate)
{
	/*
	**	Abort early if there is anything wrong with the parameters
	**	or the unit already is assigned the specified destination.
	**	The map's scratch cell (handed out for any off-map lookup) is never a legal ground
	**	destination: its CellID changes with every off-map lookup, so treat it as "stop".
	*/
	if (target == &BlubCell) target = NULL;
	target = Habitat::Destination_For(*this, target);
	if (target == NavCom) return;

	/*
	**	Transport vehicles must tell all passengers that are about to load, that they
	**	cannot proceed. This is accomplished with a radio message to this effect.
	*/
	TechnoClass * loader = In_Radio_Contact() ? Contact_With_Whom() : NULL;

	// A transport that carries vehicles hangs up on a vehicle too, but never on the object it
	// is itself heading for: it can be a passenger as well, and cutting contact mid-dock would
	// restart the docking handshake without end.
	if (Class->Max_Passengers() > 0 && loader != NULL &&
		(loader->Fetch_RTTI() == RTTI_INFANTRY || (loader->Fetch_RTTI() == RTTI_UNIT && Class->IsVehicleTransport && loader != target))) {

		Transmit_Message(RADIO_OVER_OUT);
	}

	/*
	 * If tethered to a carryall while sleeping, untether before moving.
	 */
	if (target != NULL && In_Radio_Contact() && Mission == MISSION_SLEEP && IsTethered && Contact_With_Whom()->RTTI == RTTI_AIRCRAFT) {
		AircraftClass * a = (AircraftClass *)Contact_With_Whom();
		if (a->Class->IsCarryall) {
			a->Assign_Destination(NULL);
			Transmit_Message(RADIO_UNTETHER);
			Transmit_Message(RADIO_OVER_OUT);
		}
	}

	BuildingClass * b = dynamic_cast<BuildingClass *>(target);

	FacingType const saved_train_path0 = Class->IsTrain ? Path[0] : FACING_NONE;

	/*
	**	Handle entry logic here.
	*/
	if (Mission == MISSION_ENTER || MissionQueue == MISSION_ENTER) {

		/*
		**	If not already in radio contact (presumed with the transport), then
		**	either try to establish contact if allowed, or just move close and
		**	wait until radio contact can be established.
		*/
		if (!In_Radio_Contact()) {
			if (b != NULL) {

				/*
				**	Determine if the transport is already in radio contact. If so, then just move
				**	toward the transport and try to establish contact at a later time.
				*/
				if (b->In_Radio_Contact()) {
					ArchiveTarget = target;

					/*
					**	HACK ALERT: The repair bay is counting on the assignment of the NavCom by this routine.
					**	The refinery must NOT have the navcom assigned by this routine.
					*/
					if (b->Class->IsCanUnitRepair) {
						target = NULL;
						if (NearbyObject != b) {
							DepotLineFrame = Frame;
						}
						NearbyObject = b;
					}
				} else {
					AbstractClass * oldnav = NavCom;
					if (Transmit_Message(RADIO_DOCKING, b) != RADIO_ROGER) {
						Transmit_Message(RADIO_OVER_OUT);
						if (b->Class->IsCanUnitRepair) {
							ArchiveTarget = target;
						}
					} else {
						if (b->Class->IsDockUnload && NavCom != oldnav) {
							target = NavCom;
						}
					}
				}
			} else {
				TechnoClass * techno = Dynamic_Cast<TechnoClass *>(target);
				if (techno != NULL && techno->Carries_Vehicles()) {

					// Wait beside a transport that carries vehicles until it answers. A vehicle that
					// drives onto the transport's cell without radio contact can never board.
					NearbyObject = techno;
					ArchiveTarget = NULL;
					target = NULL;

				} else if (techno != NULL) {

					/*
					**	Determine if the transport is already in radio contact. If so, then just move
					**	toward the transport and try to establish contact at a later time.
					*/
					if (techno->In_Radio_Contact()) {
						ArchiveTarget = target;
					} else {
						if (Transmit_Message(RADIO_HELLO, techno) == RADIO_ROGER) {
							if (Transmit_Message(RADIO_DOCKING) == RADIO_ROGER) {
								return;
							}
							Transmit_Message(RADIO_OVER_OUT);
						}
					}
				}
			}
		} else {
			Path[0] = FACING_NONE;
		}
	} else {
		Path[0] = FACING_NONE;
	}

	bool useplan = false;

	/*
	 * Subterranean units prepend their navigation target onto the queue and
	 * re-target the nearest reachable cell when driving rather than burrowing.
	 */
	if (target != NULL && Class->IsSubterranean && Locomotion->Is_Moving()) {
		IPersistPtr persist(Locomotion);
		CLSID clsid;
		persist->GetClassID(&clsid);
		if (clsid == CLSID_DriveLocomotion || Is_Wheeled_Locomotion(clsid)) {
			NavQueue.Add_Head(target);
			RouteQueue.Clear();
			CellClass * tcell = Get_Target_Cell_Ptr();
			target = tcell;
			immediate = false;
			if (tcell != NULL && tcell->IsUnderBridge && !tcell->Is_Overlay_Elevated_Rail() && !Is_Moving_Onto_Bridge()) {
				Cell nearby = Map.Nearby_Location(tcell->CellID, SPEED_TRACK, Map.Get_Cell_Zone(tcell->CellID, Class->MZone, false), Class->MZone, false, Point2D(1, 1), false, true, false, false);
				if (nearby != CELL_NONE) {
					target = &Map[nearby];
				}
			}
		}
	}

	bool needsswap = false;

	if (target != NULL) {
		bool surface = false;

		/*
		 * A subterranean unit that is told to move immediately must decide whether
		 * it can burrow straight to the destination or has to plan a surface route.
		 */
		if (Class->IsSubterranean && immediate) {
			bool isbridge = Is_Moving_Onto_Bridge();

			Cell from = Destination_Coord().As_Cell();
			bool canburrowfrom = Map[from].Can_Burrow_Here();

			Cell to = target->Center_Coord().As_Cell();
			CellClass * tocell = &Map[to];
			bool isunderbridgeto = tocell->IsUnderBridge && !tocell->Is_Overlay_Elevated_Rail();
			bool canburrowto = tocell->Can_Burrow_Here();
			int height = Get_Height_AGL();

			if (isbridge) {
				if (isunderbridgeto) {
					int z1 = Map.Zone_Connection_Index(from, 3, 0);
					if (z1 == Map.Zone_Connection_Index(to, 3, 0) && z1 != -1) {
						if (!Map.ZoneConnections[z1].IsPassable) {
							Cell d1 = Map.Get_Zone_Connection_Destination(from, from);
							Cell d2 = Map.Get_Zone_Connection_Destination(to, to);
							if (d1.Distance_To(d2) <= 2) {
								needsswap = true;
							}
						} else {
							needsswap = true;
						}
					}
				}
				if (!needsswap) {
					useplan = true;
				}
			} else if (isunderbridgeto) {
				useplan = true;
			}

			if (((!canburrowfrom && height >= 0) || !canburrowto) && !needsswap || useplan) {
				target = Plan_Route(*target);
				surface = true;
			}
		}

		/*
		 * The non-subterranean (and the no-plan subterranean) immediate path clears
		 * the route queue before surfacing a tunneler that is on its way up.
		 */
		if (!surface) {
			if (immediate) {
				RouteQueue.Clear();
				surface = true;
			}
		}

		/*
		 * Surfacing tunneler keeps its current cell at the route front.
		 */
		if (surface) {
			if (Locomotion->Is_Surfacing()) {
				RouteQueue.Add_Head(target);
				target = &Map[Get_Coord()];
			}
		}

		/*
		 * If the locomotor is a tunnel locomotor and the unit is on the ground,
		 * surface the tunneler by swapping the tunnel locomotor for a drive one.
		 * (Mirrors BuildingClass weapons-factory exit, building.cpp:6236-6251.)
		 */
		if (target != NULL && !Locomotion->Is_Moving()) {
			IPersistPtr persist(Locomotion);
			CLSID clsid;
			persist->GetClassID(&clsid);
			if (clsid == CLSID_TunnelLocomotion && Get_Height_AGL() == 0) {
				Coord tc = target->Center_Coord();
				int gl = Map.Get_Height_GL(tc);
				if (tc.Z < gl) tc.Z = gl;

				bool doswap = needsswap;
				if (!doswap) {
					if (!Is_Moving_Onto_Bridge()
						&& !(Map[target->Center_Coord()].IsUnderBridge && !Map[target->Center_Coord()].Is_Overlay_Elevated_Rail())
						&& Map[Destination_Coord()].Can_Burrow_Here()
						&& Map[target->Center_Coord()].Can_Burrow_Here()) {
						Cell to = target->Center_Coord().As_Cell();
						if (!Is_Route_Broken(Get_Target_Cell(), to)) {
							doswap = true;
						}
					} else {
						doswap = true;
					}
				}

				if (doswap) {
					IPiggybackPtr piggy(Locomotion);
					if (piggy != NULL && piggy->Is_Piggybacking()) {
						piggy->End_Piggyback(&Locomotion);
					}
					ILocomotionPtr walk = Create_Locomotor(CLSID_DriveLocomotion);
					walk->Link_To_Object(this);
					piggy = IPiggybackPtr(walk);
					if (piggy != NULL) {
						piggy->Begin_Piggyback(Locomotion);
						Locomotion = walk;
						Locomotion->Force_New_Slope(Map[Get_Coord()].Ramp);
					}
				}
			}
		}
	} else {
		RouteQueue.Clear();
	}

	/*
	**	If the player clicked on a friendly repair facility and the repair
	**	facility is currently not involved with some other unit (radio or unloading).
	*/
	if (b != NULL && b->Class->IsCanUnitRepair) {
		if (b->In_Radio_Contact() && b->Contact_With_Whom() != this) {
			ArchiveTarget = target;
		} else {

			/*
			**	Establish radio contact protocol. If the facility responds correctly,
			**	then remain in radio contact and proceed toward the desired destination.
			*/
			if (Transmit_Message(RADIO_HELLO, b) == RADIO_ROGER) {
				if (Transmit_Message(RADIO_DOCKING) == RADIO_ROGER) {
					BASECLASS::Assign_Destination(target, immediate);
					Path[0] = FACING_NONE;
					return;
				}

				/*
				**	Failure to establish a docking relationship with the refinery.
				**	Bail & await further instructions.
				*/
				Transmit_Message(RADIO_OVER_OUT);
				target = NULL;
			}
		}
	}

	/*
	 * A weapons factory that this unit is exiting wants the unit driven to its
	 * exit cell before anything else; queue the real destination behind it.
	 */
	BuildingClass * wf = (BuildingClass *)Contact_With_Whom();
	if (wf != NULL && wf->Fetch_RTTI() == RTTI_BUILDING && wf->Class->IsWeaponsFactory) {
		Cell exitcell = wf->Factory_Exit_Cell(this);
		if (target != &Map[exitcell] && !HarvesterExit::Should_Allow_Clear_Factory_Nav(
				target == NULL,
				PositionCell == exitcell,
				Map[(Coord const &)PositionCoord].Cell_Building() != wf)) {
			NavQueue.Clear();
			RouteQueue.Clear();
			if (target != NULL) {
				Queue_Navigation_List(target);
			}
			return;
		}
	}

	/*
	 * Harvesters and weeders automatically enter their dock building when the
	 * clicked target is that building (and the houses are allied).
	 */
	bool const dock_owner_matches = (b != NULL) && (b->House == House
		|| AirHarv::Can_Dock_At_Aerial_Refinery(
			Is_Aerial_Harvester(),
			House != NULL && House->Class != NULL && House->Class->IsMultiplayPassive,
			b->Class->IsAerialRefinery,
			true,
			b->House->Is_Ally(House)));
	if (b != NULL && Rule->HarvesterQueuePenalty > 0 && (Class->IsToHarvest || Class->IsToVeinHarvest) &&
		Mission != MISSION_UNLOAD && dock_owner_matches && Harvester_Is_Dock_Type(this, b->Class) && Contact_With_Whom() != b) {

		/*
		**	Red Alert 2 style: sent to one of its refineries, a harvester docks at once when
		**	the refinery is free. When it is busy, the harvester queues for it (beside it) and
		**	unloads whatever it carries when its turn comes; it stays with this refinery.
		*/
		if (!b->In_Radio_Contact() && Transmit_Message(RADIO_CAN_LOAD, b) == RADIO_ROGER && Transmit_Message(RADIO_HELLO, b) == RADIO_ROGER) {
			HarvesterDockID = b->Fetch_ID();
			Assign_Mission(MISSION_ENTER);
			if (Is_Aerial_Harvester() && b->Class->IsAerialRefinery) {
				if (Engage_Aerial_Flight(b->Docking_Coord(), true, false)) {
					NavCom = b;
					IsToPathAroundBlockage = false;
					BlockagePathDelay = Rule->BlockagePathDelay;
					PathDelay = 0;
					return;
				}
			}
			target = NULL;
		} else {
			HarvesterDockID = -b->Fetch_ID();
			Assign_Mission(MISSION_HARVEST);
			if (CurrentMission == MISSION_HARVEST && MissionQueue == MISSION_NONE) {
				Status = HARVEST_FINDHOME;
			}
			if (Is_Aerial_Harvester() && b->Class->IsAerialRefinery) {
				Harvester_Fly_To_Holding_Hover(this, b);
				NavCom = NULL;
				IsToPathAroundBlockage = false;
				BlockagePathDelay = Rule->BlockagePathDelay;
				PathDelay = 0;
				return;
			} else {
				Cell spot = Harvester_Wait_Cell(this, b);
				target = (spot != CELL_NONE) ? &Map[spot] : NULL;
			}
		}
	} else if (b != NULL && Harvester_Is_Dock_Type(this, b->Class) &&
		Fetch_RTTI() == RTTI_UNIT && (Class->IsToHarvest || Class->IsToVeinHarvest) &&
		Mission != MISSION_UNLOAD && b->House->Is_Ally(House) && House->Is_Ally(b->House)) {

		if (Contact_With_Whom() != b && !b->In_Radio_Contact() && Transmit_Message(RADIO_HELLO, b) == RADIO_ROGER &&
			Mission != MISSION_ENTER && Mission != MISSION_HARVEST) {
			Assign_Mission(MISSION_ENTER);
			target = NULL;
		} else {
			if (target != NULL && target->Fetch_RTTI() == RTTI_BUILDING && Contact_With_Whom() != target) {
				Cell nearby = Map.Nearby_Location(b->Get_Coord().As_Cell(), SPEED_WHEEL, Map.Get_Cell_Zone(b->Get_Coord().As_Cell(), Class->MZone, false), Class->MZone, false, Point2D(1, 1), false, true, false, false);
				if (nearby != CELL_NONE) {
					target = &Map[nearby];
				} else {
					target = NULL;
				}
			}
		}
	}

	/*
	 * If the locomotor is unpowered and we are not in an ion storm, power it
	 * back on when an adjacent friendly repair facility occupies our cell.
	 */
	if (!Locomotion->Is_Powered() && !IonStormClass::Is_Ion_Storm_Active()) {
		CellClass * cellptr = Get_Cell_Ptr();
		ObjectClass * occupier = cellptr->Cell_Occupier();
		while (occupier != NULL) {
			if (occupier != this && occupier->Fetch_RTTI() == RTTI_BUILDING && ((BuildingClass *)occupier)->Class->IsCanUnitRepair) {
				Locomotion->Power_On();
				break;
			}
			occupier = occupier->Next;
		}
	}

	/*
	**	Field memory: a harvester sent to Tiberium (by the player or by its own search)
	**	remembers that field. Waiting in line at a refinery does not count.
	*/
	if (target != NULL && Rule->IsHarvesterAutoSeek && Has_Field_Memory() && Is_Target_Cell(target) &&
		!(Mission == MISSION_HARVEST && Status == HARVEST_FINDHOME) &&
		static_cast<CellClass *>(target)->Land_Type() == LAND_TIBERIUM) {
		Set_Harvest_Field(static_cast<CellClass *>(target)->CellID);
	}

	if (Is_Aerial_Harvester() && target != NULL) {
		bool const heading_to_aerial_dock = (target->RTTI == RTTI_BUILDING
			&& static_cast<BuildingClass const *>(target)->Class->IsAerialRefinery);
		bool const already_air_or_perched = Is_Aerial_Flight_Active();
		Cell const here = Center_Coord().As_Cell();
		Cell const dest_cell = target->Center_Coord().As_Cell();
		bool const same_zone = !heading_to_aerial_dock
			&& Map.Is_Valid(here) && Map.Is_Valid(dest_cell)
			&& Map.Is_Same_Cell_Zone(here, dest_cell, Class->MZone, IsOnBridge, Map[dest_cell].IsUnderBridge && !Map[dest_cell].Is_Overlay_Elevated_Rail(), false);
		int const octile = Harvester_Path_Estimate(here, dest_cell);

		if (AirHarv::Should_Take_Off(true, already_air_or_perched, heading_to_aerial_dock, same_zone, octile, IonStormClass::Is_Ion_Storm_Active())) {
			Coord const dest = heading_to_aerial_dock
				? static_cast<BuildingClass const *>(target)->Docking_Coord()
				: target->Destination_Coord();
			if (Engage_Aerial_Flight(dest, heading_to_aerial_dock, false)) {
				NavCom = target;
				IsToPathAroundBlockage = false;
				BlockagePathDelay = Rule->BlockagePathDelay;
				PathDelay = 0;
				return;
			}
		}
	}

	BASECLASS::Assign_Destination(target, immediate);
	if (target != NULL && Class->IsTrain && Path[0] == FACING_NONE && saved_train_path0 != FACING_NONE
		&& Locomotion != NULL && Locomotion->Get_Track_Number() >= 0) {
		Path[0] = saved_train_path0;
	}
}


/***********************************************************************************************
 * UnitClass::Greatest_Threat -- Fetches the greatest threat for this unit.                    *
 *                                                                                             *
 *    This routine will search the map looking for a good target to attack. It takes into      *
 *    consideration the type of weapon it is equipped with.                                    *
 *                                                                                             *
 * INPUT:   threat   -- The threat type to search for.                                         *
 *                                                                                             *
 * OUTPUT:  Returns with a target value of the target that this unit should pursue. If there   *
 *          is no suitable target, then TARGET_NONE is returned.                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/09/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
AbstractClass * UnitClass::Greatest_Threat(ThreatType threat, Coord const & coord, bool onlyenemy) const
{
	if (House->Is_Human_Player() && Class->IsDeployToFire) {
		return(NULL);
	}
	if (!(threat & (THREAT_INFANTRY|THREAT_VEHICLES|THREAT_BUILDINGS|THREAT_TIBERIUM|THREAT_CIVILIANS|THREAT_POWER|THREAT_FACTORIES|THREAT_BASE_DEFENSE))) {
		if (PrimaryWeapon != NULL) {
			threat = ThreatType(threat | PrimaryWeapon->Allowed_Threats());
		}
		if (SecondaryWeapon != NULL) {
			threat = ThreatType(threat | SecondaryWeapon->Allowed_Threats());
		}
		WeaponTypeClass const * tertiary = Get_Class_Weapon_Data(TertiaryWeapon::Slot)->Weapon;
		if (tertiary != NULL && !Class->IsTertiaryIndependent) {
			threat = ThreatType(threat | tertiary->Allowed_Threats());
		}
	}

	return(BASECLASS::Greatest_Threat(threat, coord, onlyenemy));
}


/***********************************************************************************************
 * UnitClass::Read_INI -- Reads units from scenario INI file.                                  *
 *                                                                                             *
 *    This routine is used to read all the starting units from the                             *
 *    scenario control INI file. The units are created and placed on the                       *
 *    map by this routine.                                                                     *
 *                                                                                             *
 *    INI entry format:                                                                        *
 *      Housename, Typename, Strength, Coord, Facingnum, Missionname, Triggername              *
 *                                                                                             *
 * INPUT:   buffer   -- Pointer to the loaded scenario INI file.                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/24/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Read_INI(CCINIClass const & ini)
{
	UnitClass	* unit;         // Working unit pointer.
	UnitType		classid;    // Unit class.
	char			buf[128];
	int len = ini.Entry_Count(INI_NAME);
	std::vector<int> followers(len, -1);
	std::vector<UnitClass *> source_units(len, nullptr);

	for (int index = 0; index < len; index++) {
		char const * entry = ini.Get_Entry(INI_NAME, index);

		ini.Get_String(INI_NAME, entry, NULL, buf, sizeof(buf));
		if (MapRules::Field_Count(buf) < MapRules::Object_Fields(NewINIFormat >= 4)) {
			DebugString("[%s] entry %s is incomplete and is skipped\n", INI_NAME, entry);
			continue;
		}

		HouseClass * inhousep = House_From_Name(strtok(buf, ","));
		if (inhousep != NULL) {
			classid = UnitTypeClass::From_Name(strtok(NULL, ","));

			if (classid != UNIT_NONE) {

				UnitTypeClass const * utype = UnitTypes[classid];
				if (Scenario_Leaves_Out_Lifeforms() && (utype->IsSmallVisceroid || utype->IsLargeVisceroid || utype->IsJellyfish || utype->HabitatTerms.IsLocked)) {
					continue;
				}
				if (Rule != NULL && inhousep != NULL) {
					utype = static_cast<UnitTypeClass const *>(Rule->Base_Unit_Substitute(utype, inhousep->ActLike));
				}
				unit = new UnitClass(utype, inhousep);
				if (unit != NULL) {

					/*
					**	Read the raw data.
					*/
					int strength = atoi(strtok(NULL, ","));

					Cell cell;
					Coord coord;
					if (NewINIFormat >= 4) {
						unsigned short x = atoi(strtok(NULL, ","));
						unsigned short y = atoi(strtok(NULL, ","));
						cell = Cell(x,y);
					} else {
						int c = atoi(strtok(NULL, ","));
						cell = Cell(c);
					}

					coord = cell;

					Dir256 dir = (Dir256)atoi(strtok(NULL, ","));
					MissionType mission = MissionClass::Mission_From_Name(strtok(NULL, ","));

					TagTypeClass * tp = TagTypeClass::From_Name(strtok(NULL,","));
					if (tp != NULL) {
						TagClass * tt = Find_Or_Make(tp);
						if (tt != NULL) {
							unit->Attach_Tag(tt);
						}
					}

					char * token = strtok(NULL, ",");
					if (token != NULL) {
						unit->Veterancy.From_Integer(atoi(token));
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						unit->Group = atoi(token);
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						unit->IsOnBridge = atoi(token) != 0;
						if (unit->IsOnBridge) {
							coord.Z = Map.Get_Height_GL(coord) + Map[cell].Bridge_Height_Leptons(coord);
						}
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						followers[index] = atoi(token);
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						unit->IsTeamRecruitable = atoi(token) != 0;
					}

					token = strtok(NULL, ",");
					if (token != NULL) {
						unit->IsAutocreateRecruitable = atoi(token) != 0;
					}

					if (Map.Is_Valid(cell) && unit->Unlimbo(coord, dir)) {
						unit->Strength = unit->Class->MaxStrength * (double)strength / 256.0;
						if (unit->Strength > unit->Class->MaxStrength-3) unit->Strength = unit->Class->MaxStrength;
						if (unit->Strength == 0) unit->Strength = 1;
						if (mission != MISSION_NONE) {
							unit->Assign_Mission(mission);
							if (unit->Ready_To_Commence()) {
								unit->Commence();
							}
						} else {
							unit->Enter_Idle_Mode();
						}
						source_units[index] = unit;

					} else {

						/*
						**	If the unit could not be unlimboed, then this is a catastrophic error
						**	condition. Delete the unit.
						*/
						delete unit;
					}
				}
			}
		}
	}

	for (int index = 0; index < len; index++) {
		UnitClass * unit = source_units[index];
		if (unit != NULL) {
			int followerid = followers[index];
			if (followerid >= 0 && followerid < len && source_units[followerid] != NULL) {

				// A line of vehicles has to end, so a link that would close a ring is left out.
				if (MapRules::Chain_Reaches(source_units[followerid], unit, len, [](UnitClass const * car) {return(car->FollowingMe);})) {
					DebugString("[%s] entry %s would follow itself, the link is dropped\n", INI_NAME, ini.Get_Entry(INI_NAME, index));
					continue;
				}
				unit->FollowingMe = source_units[followerid];
				source_units[followerid]->IsFollowing = true;
			} else {
				unit->FollowingMe = NULL;
			}
		}
	}
}


/***********************************************************************************************
 * UnitClass::Write_INI -- Store the units to the INI database.                                *
 *                                                                                             *
 *    This routine will store all the unit data to the INI database.                           *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database object to store to.                         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Write_INI(CCINIClass & ini)
{
	/*
	**	First, clear out all existing unit data from the ini file.
	*/
	ini.Clear(INI_NAME);

	/*
	**	Write the unit data out.
	*/
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass * unit = Units[index];
		if (unit != NULL && !unit->IsInLimbo && unit->IsActive) {
			char	uname[10];
			char	buf[128];

			sprintf(uname, "%d", index);
			sprintf(buf, "%s,%s,%d,%d,%d,%d,%s,%s,%d,%d,%d,%d,%d,%d",
				(char const *)unit->House->Class->IniName,
				(char const *)unit->Class->IniName,
				(int)(unit->HealthRatio*256),
				unit->PositionCell.X,
				unit->PositionCell.Y,
				unit->PrimaryFacing.Current().As_Dir256(),
				MissionClass::Mission_Name(unit->Mission),
				(unit->Tag != NULL && unit->Tag->Class != NULL) ? (char const *)unit->Tag->Class->IniName : "None",
				unit->Veterancy.To_Integer(),
				unit->Group,
				unit->IsOnBridge,
				(unit->FollowingMe != NULL) ? Units.ID(unit->FollowingMe) : -1,
				unit->IsTeamRecruitable,
				unit->IsAutocreateRecruitable
				);
			ini.Put_String(INI_NAME, uname, buf);
		}
	}
}


/***********************************************************************************************
 * UnitClass::Credit_Load -- Fetch the full credit value of cargo carried.                     *
 *                                                                                             *
 *    This will determine the value of the cargo carried (limited to considering only gold     *
 *    and gems) and return that value. Use this to determine how 'valuable' a harvester is.    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the credit value of the cargo load of this unit (harvester).          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int UnitClass::Credit_Load(void) const
{
	return(Storage.Get_Total_Value());
}


/***********************************************************************************************
 * UnitClass::Should_Crush_It -- Determines if this unit should crush an object.               *
 *                                                                                             *
 *    Call this routine to determine if this unit should crush the object specified. The       *
 *    test for crushable action depends on proximity and ability of the unit. If a unit        *
 *    should crush the object, then it should be given a movement order to enter the cell      *
 *    where the object is located.                                                             *
 *                                                                                             *
 * INPUT:   it -- The object to see if it should be crushed.                                   *
 *                                                                                             *
 * OUTPUT:  bool; Should "it" be crushed by this unit?                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Should_Crush_It(TechnoClass const * it) const
{
	/*
	**	If this unit cannot crush anything or the candidate object cannot be crushed,
	**	then it obviously should not try to crush it -- return negative answer.
	*/
	if (!(Class->IsCrusher || Has_Ability(ABILITY_CRUSHER)) || it == NULL || !it->TClass->IsCrushable || Is_Uncrushable_Here(it)) return(false);

	/*
	**	Objects that are far away should really be fired upon rather than crushed.
	*/
	if (Distance_To(it) > Rule->CrushDistance) return(false);

	/*
	**	Human controlled units don't automatically crush. Neither do computer controlled ones
	**	if they are at difficult setting.
	*/
	// A human's house also carries the campaign difficulty, so the Hard test is meant for computers only.
	if ((House->Is_Human_Player() && !Rule->IsAutoCrush && !Class->IsAutoCrush) || (House->Difficulty == DIFF_HARD && !(AIFix::Crush_Hard_Computer_Only() && House->Is_Human_Player()))) return(false);

	/*
	**	If the house IQ indicates that crushing should not be allowed, then don't
	**	suggest that crushing be done.
	*/
	if (!House->Is_Human_Player() && House->IQ < Rule->IQCrush) return(false);

	/*
	**	Don't allow crushing of spies by computer-controlled vehicles.
	*/
	if (it->RTTI == RTTI_INFANTRY && ((InfantryClass *)it)->Class->IsDisguised) {
		return(false);
	}

	return(true);
}


/***********************************************************************************************
 * UnitClass::Scatter -- Causes the unit to scatter to a nearby location.                      *
 *                                                                                             *
 *    This scatter logic will actually look for a nearby location rather than an adjacent      *
 *    free location. This is necessary because sometimes a unit is required to scatter more    *
 *    than one cell. A vehicle on a service depot is a prime example.                          *
 *                                                                                             *
 * INPUT:   threat   -- The coordinate that a potential threat resides. If this is a non       *
 *                      threat related scatter, then this parameter will be zero.              *
 *                                                                                             *
 *          forced   -- Should the scatter be performed even if it would be otherwise          *
 *                      inconvenient?                                                          *
 *                                                                                             *
 *          nokidding-- Should the scatter be performed even if it would otherwise be          *
 *                      illegal?                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/02/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void UnitClass::Scatter(Coord const & threat, bool forced, bool nokidding)
{
	if (!Can_Scatter()) return;

	/*
	**	Certain missions prevent scattering regardless of whether it would be
	**	a good idea or not.
	*/
	if (!Current_Mission_Control().IsScatter && !forced) return;

	if (PrimaryFacing.Is_Rotating()) return;

	if (NavCom != NULL && !nokidding) return;

	bool const on_tunnel = (Map[Destination_Coord()].Land_Type() == LAND_TUNNEL);

	if (threat == COORD_NONE) {
		if (on_tunnel && TubeClass::Clear_Tunnel_Mouth(this, Destination_Coord().As_Cell(), PrimaryFacing.Current().As_Dir8())) {
			return;
		}
		MZoneType const scatter_mzone = Uses_Water_Surface_Only() ? MZONE_WATER : MZONE_NORMAL;
		Cell nearby = Map.Nearby_Location(Destination_Coord().As_Cell(), Class->Speed, -1, scatter_mzone, IsOnBridge, Point2D(1,1), false, true);
		if (nearby != CELL_NONE) {
			Assign_Destination(&Map[nearby]);
		}
		return;
	}

	/*
	**	Certain missions prevent scattering regardless of whether it would be
	**	a good idea or not.
	*/
	if (Current_Mission_Control().IsParalyzed) return;

	if ((Fetch_RTTI() != RTTI_UNIT || !((UnitClass *)this)->IsDumping) && (NavCom == NULL || (nokidding && !IsRotating))) {
		if (TarCom == NULL || forced || on_tunnel || Random_Pick(1, 4) == 1) {
			FacingType	toface;

			if (on_tunnel) {
				toface = (threat != COORD_NONE) ? Dir_Facing(::Direction(threat, PositionCoord)) : PrimaryFacing.Current().As_Dir8();
			} else if (threat != COORD_NONE) {
				toface = Dir_Facing(::Direction(threat, PositionCoord));
				toface = Facing_Add(toface, Random_Pick(FACING_0, FACING_90)-FACING_45);
			} else {
				toface = (PrimaryFacing.Current().As_Dir8());
				toface = Facing_Add(toface, Random_Pick(FACING_0, FACING_90)-FACING_45);
			}

			Cell altcell(0, 0);
			Cell newcell(0, 0);
			Cell destcell(Destination_Coord());

			CellClass *cellptr = &Map[destcell];

			int z = cellptr->Height + Is_Moving_Onto_Bridge() ? BRIDGE_CELL_HEIGHT : 0;
			Coord destcoord = Destination_Coord();
			destcoord.Z = z * LEVEL_LEPTON_H;

			for (int step = 0; step < FACING_COUNT; step++) {
				FacingType newface = on_tunnel
					? static_cast<FacingType>(TunnelTraffic::Next_Tunnel_Scatter_Dir(step, static_cast<int>(toface)))
					: Facing_Add(toface, static_cast<FacingType>(step));
				Cell checkcell = Adjacent_Cell(destcell, newface);
				CellClass *cptr = &Map[checkcell];

				if (Map.In_Local_Radar(checkcell) && Can_Enter_Cell(cptr, newface, Get_Cell_Height()) == MOVE_OK) {
					if (altcell == CELL_NONE) altcell = checkcell;
					if (!on_tunnel || cptr->Land_Type() != LAND_TUNNEL) {
						Coord checkcoord = checkcell.As_Coord();
						checkcoord.Z = destcoord.Z;
						if (checkcell == TacticalMap->Coord_To_Cell(checkcoord) && !Map[checkcell].IsUnderBridge) {
							newcell = checkcell;
							break;
						}
					}
				}
			}

			Cell destination = newcell;
			if (destination == CELL_NONE) {
				destination = altcell;
			}

			if (destination != CELL_NONE) {
				Assign_Mission(MISSION_MOVE);
				Assign_Destination(&Map[destination]);
			}
		}
	}
}


/***********************************************************************************************
 * UnitClass::Limbo -- Limbo this unit.                                                        *
 *                                                                                             *
 *    This will cause the unit to go into a limbo state. If it was carrying a flag, then       *
 *    the flag will be dropped where the unit is at.                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was this unit limboed?                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool UnitClass::Limbo(void)
{
	if (BASECLASS::Limbo()) {
		if (IdleWake != NULL) {
			if (IdleWake->IsActive) {
				IdleWake->Delete_Me();
			}
			IdleWake = NULL;
		}
		if (Flagged != HOUSE_NONE) {
			Houses[Flagged]->Flag_Attach(Get_Cell());
			Flagged = HOUSE_NONE;
		}
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * UnitClass::Mission_Guard_Area -- Guard area logic for units.                                *
 *                                                                                             *
 *    This logic is similar to normal guard area except that APCs owned by the computer will   *
 *    try to load up with nearby infantry. This will give the computer some fake intelligence  *
 *    when playing in skirmish mode.                                                           *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay to use before calling this routine again.                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int UnitClass::Do_MISSION_GUARD_AREA(void)
{
	return(BASECLASS::Do_MISSION_GUARD_AREA());
}


/// <summary>
/// Is this unit free to start moving?
/// A transport must have its door settled shut before it may drive off; one that is open
/// or still animating holds the vehicle where it is.
/// </summary>
/// <returns>bool; May the unit begin moving?</returns>
bool UnitClass::Is_Ready_To_Move(void) const
{
	if (Door.Is_Ready_To_Open()) {
		return(true);
	}

	return(false);
}


/// <summary>
/// Marks the cell at the coordinate specified as occupied by this unit.
/// A vehicle riding a bridge claims the bridge deck rather than the ground below it.
/// </summary>
/// <param name="coord">The coordinate of the cell to occupy.</param>
void UnitClass::Set_Occupy_Bit(Coord const & coord)
{
	CellClass &cell = Map[coord];
	bool const allow_bridge = cell.IsUnderBridge && (!cell.Is_Overlay_Elevated_Rail() || Class->IsTrain);
	int const bridge_h = allow_bridge ? cell.Bridge_Height_Leptons(coord) : 0;
	bool const on_deck = allow_bridge && (bridge_h > 0 ? (Map.Get_Height_GL(coord) + bridge_h <= coord.Z) : IsOnBridge);
	if (on_deck) {
		cell.BridgeFlag.Occupy.Vehicle = true;
	} else {
		cell.Flag.Occupy.Vehicle = true;
	}
}


/// <summary>
/// Releases this unit's claim on the cell at the coordinate specified.
/// A vehicle riding a bridge gives up the bridge deck rather than the ground below it.
/// </summary>
/// <param name="coord">The coordinate of the cell to release.</param>
void UnitClass::Clear_Occupy_Bit(Coord const & coord)
{
	CellClass &cell = Map[coord];
	bool const allow_bridge = cell.IsUnderBridge && (!cell.Is_Overlay_Elevated_Rail() || Class->IsTrain);
	int const bridge_h = allow_bridge ? cell.Bridge_Height_Leptons(coord) : 0;
	bool const on_deck = allow_bridge && (bridge_h > 0 ? (Map.Get_Height_GL(coord) + bridge_h <= coord.Z) : IsOnBridge);
	if (on_deck) {
		cell.BridgeFlag.Occupy.Vehicle = false;
	} else {
		cell.Flag.Occupy.Vehicle = false;
	}
}


/// <summary>
/// May this unit be handed its next order now?
/// The mission system consults this routine before starting a queued mission. A vehicle
/// that is still rolling, still unloading, or still being disgorged by a war factory is
/// left to finish what it is doing.
/// </summary>
/// <returns>bool; Is the unit ready to begin its next mission?</returns>
bool UnitClass::Ready_To_Commence(void)
{
	// StickyTakesOrders (Definitive rules): a player's vehicle holding ground takes its next order as one on guard does.
	bool const sticky = CurrentMission == MISSION_STICKY && !(Rule->StickyTakesOrders && House->Is_Human_Player());
	if (sticky || CurrentMission == MISSION_RESCUE) {
		return(false);
	}

	if (IsDumping) {
		return(false);
	}

	// VehicleFireOnMove: a player's move or attack-move given on the roll replaces the route mission now, so it fires from the new route.
	bool const reroute = Rule->VehicleFireOnMove && House->Is_Human_Player()
		&& (MissionQueue == MISSION_MOVE || MissionQueue == MISSION_PATROL)
		&& (Mission == MISSION_MOVE || Mission == MISSION_PATROL || Mission == MISSION_GUARD_AREA)
		&& Can_Acquire_While_Moving();

	if (MissionQueue != MISSION_ENTER && !reroute) {
		if (Locomotion->Is_Moving_Now() && HeightAGL >= 0 &&
			Mission != MISSION_GUARD && (Mission != MISSION_ATTACK || TarCom != NULL) && !IsMissionUnloadStandby) {

			return(false);
		}
	}

	if (!Door.Is_Door_Closed()) {
		return(false);
	}

	RadioClass * radio = Contact_With_Whom();
	if (radio != NULL) {
		if (radio->RTTI == RTTI_BUILDING && ((BuildingClass *)radio)->Class->IsWeaponsFactory && MissionQueue != MISSION_MOVE) {
			return(false);
		}
	} else {
		BuildingClass * building = Map[Get_Coord()].Cell_Building();
		if (building != NULL && building->Class->IsWeaponsFactory && (PositionCoord.As_Cell() - building->PositionCoord.As_Cell() == Cell(0, 1))) {
			return(false);
		}
	}

	return(true);
}


/// <summary>
/// Reads this unit back in from a save game stream.
/// The unit is withdrawn from the target tracker under the identity it is carrying now,
/// since the one it is about to be given is the one it was saved with. Post_Load enters it
/// again once that identity has arrived.
/// </summary>
/// <param name="stream">The stream to read this unit from.</param>
/// <returns>Returns with S_OK if the unit was read successfully.</returns>
HRESULT STDMETHODCALLTYPE UnitClass::Load(IStream *stream)
{
	TargetTracker.Remove_Index(Fetch_ID());
	return(BASECLASS::Load(stream));
}


/// <summary>
/// Lists the members this unit carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void UnitClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(FiringSyncDelay);
	stream.Serialize(Reload);
	stream.Serialize(Class);
	stream.Serialize(FollowingMe);
	stream.Serialize(Flagged);
	stream.Serialize(IsFollowing);
	stream.Serialize(IsDumping);
	stream.Serialize(IsHarvesting);
	stream.Serialize(IsCompositingToEightBitSurface);
	stream.Serialize(VisceroidFacing);
	stream.Serialize(Charge);
	stream.Serialize(DeathCounter);
	stream.Serialize(HarvesterDockID);
	// Excavator fields of saves 0x000212 to 0x000231, read and dropped.
	if (stream.Is_Loading() && stream.Version() >= 0x000212 && stream.Version() < 0x000232) {
		int level_uses = 0;
		CDTimerClass<FrameTimerClass> level_cooldown;
		int level_fade = 0;
		stream.Serialize(level_uses);
		stream.Serialize(level_cooldown);
		stream.Serialize(level_fade);
	}
	if (stream.Version() >= 0x000224) {
		stream.Serialize(CommandeeredFrom);
	} else if (stream.Is_Loading()) {
		CommandeeredFrom = HOUSE_NONE;
	}
	if (stream.Version() >= SaveStamps::Depot_Line) {
		stream.Serialize(DepotLineFrame);
	} else if (stream.Is_Loading()) {
		DepotLineFrame = 0;
	}
	if (stream.Version() >= SaveStamps::Habitats) {
		stream.Serialize(HideDepth);
		stream.Serialize(IsToHide);
	} else if (stream.Is_Loading()) {
		HideDepth = 0;
		IsToHide = false;
	}
	if (stream.Version() >= SaveStamps::Storage_And_Harvester_Refinery) {
		stream.Serialize(LastRefinery);
	} else if (stream.Is_Loading()) {
		LastRefinery = NULL;
	}
	if (stream.Version() >= SaveStamps::Infantry_Physics) {
		for (RecentInfHit & hit : RecentInfHits) {
			stream.Serialize(hit.ID);
			stream.Serialize(hit.Frame);
		}
	} else if (stream.Is_Loading()) {
		for (RecentInfHit & hit : RecentInfHits) {
			hit.ID = -1;
			hit.Frame = -1000;
		}
	}
}


/// <summary>
/// Enters this unit in the target tracker under the identity it was saved with.
/// </summary>
void UnitClass::Post_Load(void)
{
	BASECLASS::Post_Load();

	TargetTracker.Add_Index(Fetch_ID(), this);
	Update_Gunner_Weapon();
}


/// <summary>
/// Adds this unit's state to the running game state checksum.
/// The network code compares these checksums between machines in order to detect a game
/// that has fallen out of sync.
/// </summary>
/// <param name="crc">The checksum engine to submit this unit's state to.</param>
void UnitClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);

	crc((int)Reload);
	crc(Class->Fetch_RTTI());
	crc(Class->Fetch_ID());
	if (FollowingMe != NULL) {
		crc(FollowingMe->Fetch_ID());
	}
	crc(Flagged);
	crc(IsFollowing);
	crc(IsDumping);
	crc(IsHarvesting);
	crc(IsToScatter);
	crc(HarvesterDockID);
	if (NearbyObject != NULL) {
		crc(DepotLineFrame);
	}
	if (CommandeeredFrom != HOUSE_NONE) {
		crc(CommandeeredFrom);
	}
	if (HideDepth != 0 || IsToHide) {
		crc(HideDepth);
		crc(IsToHide);
	}
	if (Rule->IsInfantryPhysics) {
		for (RecentInfHit const & hit : RecentInfHits) {
			if (hit.ID >= 0) {
				crc(hit.ID);
				crc(hit.Frame);
			}
		}
	}
	if (Locomotion != NULL) {
		IPersistPtr persist(Locomotion);
		CLSID clsid;
		if (persist != NULL && SUCCEEDED(persist->GetClassID(&clsid)) && clsid == CLSID_ShipLocomotion) {
			ShipLocomotionClass const * ship = dynamic_cast<ShipLocomotionClass const *>(Locomotion.GetInterfacePtr());
			if (ship != NULL) {
				ship->Compute_CRC(crc);
			}
		} else if (persist != NULL && SUCCEEDED(persist->GetClassID(&clsid)) && clsid == CLSID_AirHarvLocomotion) {
			AirHarvLocomotionClass const * air = dynamic_cast<AirHarvLocomotionClass const *>(Locomotion.GetInterfacePtr());
			if (air != NULL) {
				air->Compute_CRC(crc);
			}
		}
	}
}


/// <summary>
/// Removes all references this unit holds to the object specified.
/// This routine is called when an object is about to disappear, so that no dangling
/// pointer to it survives anywhere in the game.
/// </summary>
/// <param name="target">The object that is going away.</param>
/// <param name="all">Should even the passive references be severed?</param>
void UnitClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (IdleWake == target) {
		IdleWake = NULL;
	}
	if (LastRefinery == target) {
		LastRefinery = NULL;
	}
	if (FollowingMe == target && (all || !RuleGate::Train_Cars_Follow_Route())) {
		FollowingMe = NULL;
	}
	if (Class == target) {
		Class = NULL;
	}
}


/// <summary>
/// Records the destruction of this unit.
/// This routine springs whatever destruction events are hanging off the unit's tag before
/// handing the kill on for the usual scoring bookkeeping.
/// </summary>
/// <param name="source">The object responsible for the kill, or NULL if there was none.</param>
void UnitClass::Record_The_Kill(TechnoClass * source)
{
	if (Tag != NULL) {
		if (EnteredByInfType == INFANTRY_NONE || !Tag->Is_To_Inherit()) {
			if (source != NULL) {
				Tag->Spring(TEVENT_DESTROYED, this);
			}
			if (Tag != NULL) {
				Tag->Spring(TEVENT_DESTROYED_ANY, this);
			}
			if (Tag != NULL) {
				Tag->Spring(TEVENT_DESTROYED_ANY_X, this);
			}
		}
	}
	BASECLASS::Record_The_Kill(source);
}


/***********************************************************************************************
 * UnitClass::Mission_Attack -- AI for heading towards and firing upon target.                 *
 *                                                                                             *
 *    This AI routine handles heading to within range of the target and then firing upon       *
 *    it until it is destroyed. If the target is destroyed, then the unit will change          *
 *    missions to match its "idle mode" of operation (usually guarding).                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay before calling this routine again.                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
int UnitClass::Do_MISSION_ATTACK(void)
{
	if (Class->IsEngineer && TarCom != NULL && TarCom->RTTI == RTTI_BUILDING) {
		Assign_Destination(TarCom);
		Assign_Mission(MISSION_CAPTURE);
		return(1);
	}
	return(BASECLASS::Do_MISSION_ATTACK());
}

bool UnitClass::Is_Renovator(void) const
{
	return(Class->IsEngineer);
}


/***********************************************************************************************
 * UnitClass::Weed_Load -- Determine the Weed load as a percentage.                            *
 *                                                                                             *
 *    Use this routine to determine what the Weed load is (as a floating point percentage).    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the current "fullness" rating for the object.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/17/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
double UnitClass::Weed_Load(void) const
{
	if (Class->IsToVeinHarvest) {
		return((double)Storage.Get_Total_Amount() / Class->Capacity);
	}
	return(0.0);
}


/// <summary>
/// Fetches the maximum speed this unit may travel at.
/// A limpet drone clamped to the vehicle drags its top speed down; otherwise this is the
/// normal speed for any foot object.
/// </summary>
int UnitClass::Get_Max_Speed(void) const
{
	int speed = BASECLASS::Get_Max_Speed();
	if (LimpetType) {
		speed = (int)(speed * LimpetSpeedFactor);
	}
	return(speed);
}


/// <summary>
/// Plans a route from the unit's destination cell to the given target. When the journey
/// crosses movement zones (under-bridge destinations, burrowable start or end cells,
/// bridge approaches), the intermediate travel legs (bridge entry/exit cells, zone
/// connection cells, nearest reachable cells) are queued in RouteQueue ahead of the
/// target itself. The first leg is then popped and returned as the immediate destination.
/// </summary>
/// <param name="object">The desired final movement target.</param>
/// <returns>The first leg of the planned route, or NULL if no route is possible.</returns>
AbstractClass * UnitClass::Plan_Route(AbstractClass const & object) const
{
	DynamicVectorClass<AbstractClass *> & route = ((UnitClass *)this)->RouteQueue;
	route.Clear();

	bool onbridge = Is_Moving_Onto_Bridge();

	Cell from = Destination_Coord().As_Cell();

	bool canburrowfrom = Map[from].Can_Burrow_Here() || Get_Height_AGL() < 0;

	AbstractClass * dest = (AbstractClass *)&object;
	Cell to = dest->Center_Coord().As_Cell();

	CellClass * toptr = &Map[to];
	bool isunderbridgeto = toptr->IsUnderBridge && !toptr->Is_Overlay_Elevated_Rail();
	bool canburrowto = toptr->Can_Burrow_Here();

	if (onbridge) {
		if (isunderbridgeto) {
			Cell frombridge = Map.Get_Zone_Connection_Destination(from, to);
			Cell tobridge = Map.Get_Zone_Connection_Destination(to, to);

			if (Is_Route_Broken(frombridge, tobridge)) {
				Cell fromspot = Map.Nearby_Location(frombridge, SPEED_TRACK, Map.Get_Cell_Zone(frombridge), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);
				Cell tospot = Map.Nearby_Location(tobridge, SPEED_TRACK, Map.Get_Cell_Zone(frombridge), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

				if (fromspot != CELL_NONE && tospot != CELL_NONE) {
					route.Add(&Map[fromspot]);
					route.Add(&Map[tospot]);

				} else if (Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, true, true, false)) {
					if (frombridge != from) {
						route.Add(&Map[frombridge]);
					}
					route.Add(&Map[tobridge]);

				} else if (fromspot != CELL_NONE) {
					tospot = Map.Nearby_Location(to, SPEED_TRACK, -1, MZONE_NORMAL, true, Point2D(1, 1), false, false, true);
					if (tospot != CELL_NONE && fromspot != tospot) {
						route.Add(&Map[fromspot]);
						dest = &Map[tospot];
					} else {
						Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from, MZONE_NORMAL, true), MZONE_NORMAL, true, Point2D(1, 1), false, true, false);
						if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
							return(NULL);
						}
						dest = &Map[fallback];
					}

				} else {
					Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from, MZONE_NORMAL, true), MZONE_NORMAL, true, Point2D(1, 1), false, true, false);
					if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
						return(NULL);
					}
					dest = &Map[fallback];
				}

			} else {
				if (frombridge != from) {
					route.Add(&Map[frombridge]);
				}
				route.Add(&Map[tobridge]);
			}

		} else if (canburrowto) {
			Cell frombridge = Map.Get_Zone_Connection_Destination(from, to);

			if (Is_Route_Broken(frombridge, to)) {
				Cell fromspot = Map.Nearby_Location(frombridge, SPEED_TRACK, Map.Get_Cell_Zone(frombridge), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

				if (fromspot != CELL_NONE) {
					route.Add(&Map[fromspot]);

				} else if (Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, true, false, false)) {
					if (frombridge != from) {
						route.Add(&Map[frombridge]);
					}

				} else {
					Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from, MZONE_NORMAL, true), MZONE_NORMAL, true, Point2D(1, 1), false, true, false);
					if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
						return(NULL);
					}
					dest = &Map[fallback];
				}

			} else if (frombridge != from) {
				route.Add(&Map[frombridge]);
			}

		} else {
			Cell frombridge = Map.Get_Zone_Connection_Destination(from, to);

			if (Is_Route_Broken(frombridge, to)) {
				Cell fromspot = Map.Nearby_Location(frombridge, SPEED_TRACK, Map.Get_Cell_Zone(frombridge), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);
				Cell tospot = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(to), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

				if (fromspot != CELL_NONE && tospot != CELL_NONE) {
					route.Add(&Map[fromspot]);
					route.Add(&Map[tospot]);

				} else if (Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, true, false, false)) {
					if (frombridge != from) {
						route.Add(&Map[frombridge]);
					}

				} else if (fromspot != CELL_NONE) {
					Cell altdest = Map.Nearby_Location(to, SPEED_TRACK, -1, MZONE_NORMAL, true, Point2D(1, 1), false, true, true);
					if (altdest != CELL_NONE && altdest != fromspot) {
						route.Add(&Map[fromspot]);
						dest = &Map[altdest];
					} else {
						Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from, MZONE_NORMAL, true), MZONE_NORMAL, true, Point2D(1, 1), false, true, false);
						if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
							return(NULL);
						}
						dest = &Map[fallback];
					}

				} else {
					Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from, MZONE_NORMAL, true), MZONE_NORMAL, true, Point2D(1, 1), false, true, false);
					if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
						return(NULL);
					}
					dest = &Map[fallback];
				}

			} else if (frombridge != from) {
				route.Add(&Map[frombridge]);
			}
		}

	} else if (canburrowfrom) {
		if (isunderbridgeto) {
			Cell tobridge = Map.Get_Zone_Connection_Destination(to, to);

			if (Is_Route_Broken(from, tobridge)) {
				Cell tospot = Map.Nearby_Location(tobridge, SPEED_TRACK, Map.Get_Cell_Zone(tobridge), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

				if (tospot != CELL_NONE) {
					route.Add(&Map[tospot]);

				} else if (Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, false, true, false)) {
					if (tobridge != from) {
						route.Add(&Map[tobridge]);
					}

				} else {
					Cell altdest = Map.Nearby_Location(to, SPEED_TRACK, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, true);
					if (altdest != CELL_NONE) {
						dest = &Map[altdest];
					} else {
						Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, true, false);
						if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
							return(NULL);
						}
						dest = &Map[fallback];
					}
				}

			} else if (tobridge != from) {
				route.Add(&Map[tobridge]);
			}

		} else if (!canburrowto && Is_Route_Broken(from, to)) {
			Cell tospot = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(to), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

			if (tospot != CELL_NONE) {
				route.Add(&Map[tospot]);

			} else if (!Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, !Map[from].Is_Overlay_Elevated_Rail(), !toptr->Is_Overlay_Elevated_Rail(), false)) {
				Cell altdest = Map.Nearby_Location(to, SPEED_TRACK, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, true);
				if (altdest != CELL_NONE) {
					dest = &Map[altdest];
				} else {
					Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, false, false);
					if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
						return(NULL);
					}
					dest = &Map[fallback];
				}
			}
		}

	} else if (isunderbridgeto) {
		Cell tobridge = Map.Get_Zone_Connection_Destination(to, to);

		if (Is_Route_Broken(from, tobridge)) {
			Cell fromspot = Map.Nearby_Location(from, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);
			Cell tospot = Map.Nearby_Location(tobridge, SPEED_TRACK, Map.Get_Cell_Zone(tobridge), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

			if (fromspot != CELL_NONE && tospot != CELL_NONE) {
				route.Add(&Map[fromspot]);
				route.Add(&Map[tospot]);

			} else if (Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, false, true, false)) {
				if (tobridge != from) {
					route.Add(&Map[tobridge]);
				}

			} else if (fromspot != CELL_NONE) {
				Cell altdest = Map.Nearby_Location(to, SPEED_TRACK, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, true);
				if (altdest != CELL_NONE && fromspot != altdest) {
					route.Add(&Map[fromspot]);
					dest = &Map[altdest];
				} else {
					Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, false, false);
					if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
						return(NULL);
					}
					dest = &Map[fallback];
				}

			} else {
				Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, false, false);
				if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
					return(NULL);
				}
				dest = &Map[fallback];
			}

		} else if (tobridge != from) {
			route.Add(&Map[tobridge]);
		}

	} else if (canburrowto) {
		if (Is_Route_Broken(from, to)) {
			Cell fromspot = Map.Nearby_Location(from, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

			if (fromspot != CELL_NONE) {
				route.Add(&Map[fromspot]);

			} else if (!Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, false, false, false)) {
				Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, false, false);
				if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
					return(NULL);
				}
				dest = &Map[fallback];
			}
		}

	} else {
		if (Is_Route_Broken(from, to)) {
			Cell fromspot = Map.Nearby_Location(from, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);
			Cell tospot = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(to), MZONE_NORMAL, false, Point2D(1, 1), false, true, true);

			if (fromspot != CELL_NONE && tospot != CELL_NONE) {
				route.Add(&Map[fromspot]);
				route.Add(&Map[tospot]);

			} else if (!Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, !Map[from].Is_Overlay_Elevated_Rail(), !toptr->Is_Overlay_Elevated_Rail(), false)) {
				if (fromspot != CELL_NONE) {
					Cell altdest = Map.Nearby_Location(to, SPEED_TRACK, -1, MZONE_NORMAL, false, Point2D(1, 1), false, false, true);
					if (altdest != CELL_NONE && fromspot != altdest) {
						route.Add(&Map[fromspot]);
						dest = &Map[altdest];
					} else {
						Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, false, false);
						if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
							return(NULL);
						}
						dest = &Map[fallback];
					}
				} else {
					Cell fallback = Map.Nearby_Location(to, SPEED_TRACK, Map.Get_Cell_Zone(from), MZONE_NORMAL, false, Point2D(1, 1), false, false, false);
					if (fallback == CELL_NONE || Get_Height_AGL() < 0) {
						return(NULL);
					}
					dest = &Map[fallback];
				}
			}
		}
	}

	route.Add(dest);
	AbstractClass * next = RouteQueue[0];
	route.Delete_Index(0);
	return(next);
}


/// <summary>
/// Determines whether a clean direct route exists between two cells, or whether route
/// planning must insert intermediate travel legs. The route is considered broken if the
/// cells are in different movement zones, if the unit is underground, if distant cells
/// fall outside the local radar, or if a trial path walk between them fails. Identical
/// and adjacent cell pairs are never considered broken.
/// </summary>
/// <param name="from">Starting cell.</param>
/// <param name="to">Ending cell.</param>
/// <returns>true if there is no clean direct route between the cells.</returns>
bool UnitClass::Is_Route_Broken(Cell const & from, Cell const & to) const
{
	if (HeightAGL >= 0 && Map.Is_Same_Cell_Zone(from, to, MZONE_NORMAL, 0, 0, 0)) {
		if (from == to) {
			return(false);
		}
		int dist = std::max(abs(to.X - from.X), abs(to.Y - from.Y));
		if (dist == 1) {
			return(false);
		}
		if (dist >= 12 || !Map.In_Local_Radar(from) || !Map.In_Local_Radar(to)) {
			return(true);
		}
		return(Search.Test_Cell_Walk(from, to, this, false, Map[to].IsUnderBridge && !Map[to].Is_Overlay_Elevated_Rail(), MZONE_NORMAL) > 15);
	}
	return(true);
}


/// <summary>
/// Changes ownership of this unit to the house specified.
/// A vehicle that has another following it takes its follower along, so that a captured
/// pair does not end up split between two houses.
/// </summary>
/// <param name="house">The house that is to take ownership of this unit.</param>
/// <returns>bool; Did ownership actually change hands?</returns>
bool UnitClass::Captured(HouseClass * house)
{
	if (house != House) {
		UnitClass * follower = FollowingMe;

		// A partial detach keeps a car coupled (UnitClass::Detach), so the car ahead lets go of a captured car here.
		if (IsFollowing && RuleGate::Train_Cars_Follow_Route()) {
			for (int i = 0; i < Units.Count(); i++) {
				if (Units[i]->FollowingMe == this) {
					Units[i]->FollowingMe = NULL;
				}
			}
		}
		IsFollowing = NULL;

		if (follower != NULL) {
			follower->Captured(house);
			FollowingMe = follower;
			follower->IsFollowing = true;
		}

		// A commandeered vehicle that is captured or stolen stays with its captor once its occupants are out.
		if (CommandeeredFrom != HOUSE_NONE) {
			CommandeeredFrom = house->HeapID;
		}

		return(BASECLASS::Captured(house));
	}
	return(false);
}


/// <summary>
/// Reports whether a team type of the vehicle's house lists its type and may still recruit it, as a mission
/// script does with a parked civilian truck.
/// </summary>
static bool Wanted_By_Team_Type(UnitClass const * unit)
{
	for (int index = 0; index < TeamTypes.Count(); index++) {
		TeamTypeClass const * type = TeamTypes[index];
		if (type == NULL || type->House != unit->House || type->TaskForce == NULL) {
			continue;
		}
		if (!(type->IsAutocreate ? unit->IsAutocreateRecruitable : unit->IsTeamRecruitable)) {
			continue;
		}
		for (int member = 0; member < type->TaskForce->ClassCount; member++) {
			if (type->TaskForce->Members[member].Class == unit->Class) {
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Reports whether the soldier may climb into this civilian vehicle and drive it now.
/// Only Commandeer= soldiers of human players qualify, and only for an unarmed Commandeerable= vehicle of a passive
/// house that is empty, outside any team, wanted by no team type of its house (in the campaign) and has no trigger. The answer
/// depends on synchronised state only.
/// </summary>
bool UnitClass::Can_Be_Commandeered_By(InfantryClass const * infantry) const
{
	if (infantry == NULL || !Class->IsCommandeerable || !infantry->Class->IsCommandeer) {
		return(false);
	}

	CommandeerPick::DriverFacts driver{};
	driver.Marked = infantry->Class->IsCommandeer;
	driver.HumanHouse = infantry->House != NULL && infantry->House->Is_Human_Player();
	driver.OnMap = infantry->IsActive && !infantry->IsInLimbo && infantry->Strength > 0;

	CommandeerPick::VehicleFacts vehicle{};
	vehicle.Marked = Class->IsCommandeerable;
	vehicle.Armed = Class->Get_Weapon(0)->Weapon != NULL || Class->Get_Weapon(1)->Weapon != NULL || Class->Get_Weapon(2)->Weapon != NULL || Is_Weapon_Equipped();
	vehicle.Train = Class->IsTrain || FollowingMe != NULL || IsFollowing;
	vehicle.PassiveHouse = House != NULL && House->Class->IsMultiplayPassive;
	vehicle.InTeam = CommandeerPick::Held_For_Team(Team != NULL, Wanted_By_Team_Type(this), Session.Type == GAME_NORMAL);
	vehicle.Tagged = Tag != NULL;
	vehicle.Driven = CommandeeredFrom != HOUSE_NONE;
	vehicle.Occupants = Cargo.How_Many();
	vehicle.OnMap = IsActive && !IsInLimbo && Strength > 0 && !IsTethered;
	vehicle.SelfDeploys = Is_Mine_Layer() || Class->DeploysInto != NULL || Class->TransformsInto != NULL || Class->IsMobileEMP || Class->IsToHarvest || Class->IsToVeinHarvest;

	return(CommandeerPick::Check(driver, vehicle) == CommandeerPick::COMMANDEER_OK);
}


/// <summary>
/// Hands this vehicle to the driver's house and takes the driver, already in limbo, into the cargo hold.
/// The house it came from is remembered for Release_Commandeer.
/// </summary>
void UnitClass::Commandeer(InfantryClass * driver)
{
	HousesType const from = House->HeapID;
	Lend_To(driver->House);
	CommandeeredFrom = from;

	// A team type of the driver's house must not recruit a vehicle on loan; its own house had none that wanted it.
	IsTeamRecruitable = false;
	IsAutocreateRecruitable = false;

	Cargo.Attach(driver);
	if (from != driver->House->HeapID) {
		Achievements_Note_Commandeer(this, driver);
	}
}


/// <summary>
/// Returns a commandeered vehicle whose occupants have all got out to the house it was taken from, and stops it.
/// A vehicle that was captured or stolen meanwhile stays with the house that holds it.
/// </summary>
void UnitClass::Release_Commandeer(void)
{
	HousesType const home = CommandeeredFrom;
	CommandeeredFrom = HOUSE_NONE;
	if (home >= 0 && home < Houses.Count() && Houses[home] != NULL && Houses[home] != House) {
		Unselect();
		Lend_To(Houses[home]);
	}
	Assign_Destination(NULL);
	Assign_Target(NULL);
}


/// <summary>
/// Moves this vehicle to another house without the records of a capture. No kill, loss or score is counted and
/// no trigger springs, so a vehicle that is taken and handed back leaves every count as it was.
/// </summary>
void UnitClass::Lend_To(HouseClass * newowner)
{
	if (newowner == NULL || newowner == House) {
		return;
	}

	Transmit_Message(RADIO_OVER_OUT);
	Assign_Target(NULL);
	Assign_Destination(NULL);
	Clear_Navigation_List();

	House->Tracking_Active_Remove(this, false);
	House->Tracking_Remove(this);
	newowner->Tracking_Add(this);

	if (!IsInLimbo) {
		Mark(MARK_UP);
	}
	Detach_All(false);
	if (!IsInLimbo) {
		Mark(MARK_DOWN_FORCED);

		CellClass * cptr = &Map[LastAdjacencyCell];
		cptr->Adjust_Threat(House->HeapID, -Risk());
		cptr->Adjust_Threat(newowner->HeapID, Risk());
	}

	// A control group is a number of one machine alone, so it does not go along to another house.
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH && House->Is_Human_Player()) {
		Group = -1;
	}

	House = newowner;
	IsOwnedByPlayer = House->Is_Player_Control();
	newowner->Tracking_Active_Add(this, true);

	if (!IsInLimbo) {
		Enter_Idle_Mode();
		Radar_Untrack();
		Radar_Track();
	}
	if (!In_Air()) {
		LastAdjacencyCell = PositionCell;
	}
}


/// <summary>
/// Is this object treated as a vehicle by the rest of the game?
/// Some unit types -- visceroids and their kin -- are units only as a convenience and
/// should not be counted or handled as vehicles.
/// </summary>
/// <returns>bool; Should this object be considered a vehicle?</returns>
bool UnitClass::Considered_Vehicle(void) const
{
	return(!Class->IsNonVehicle);
}


/// <summary>
/// Discharges this unit's stored EM pulse charge.
/// This routine is used by the mobile EM pulse cannon once it has built up a full charge.
/// The pulse goes off at the vehicle's own position and the charge is spent.
/// </summary>
void UnitClass::EMPulse_Blast(void)
{
	if (!Is_Immobilized() && Charge >= Class->MaxCharge) {
		WeaponTypeClass const * weapon = WeaponTypeClass::Find_Or_Make("MobileEMPulseWeapon");
		if (weapon != NULL && weapon->Bullet != NULL && weapon->WarheadPtr != NULL) {
			CellClass * cptr = &Map[Center_Coord().As_Cell()];
			BulletClass * bullet = Create_Bullet(weapon->Bullet, cptr, this, weapon->Attack, weapon->WarheadPtr, 1234, weapon->ProjectileRange, weapon->IsBright);
			if (bullet != NULL) {
				Vehicle3D::Note_Emp_Fire(*this);
				if (weapon->Sound.Count() > 0) {
					VocType const report = (VocType)weapon->Sound.Pick(SoundRandomSeed);
					std::string const key = std::string(Voc_Name(report)) + "@" + weapon->Name();
					std::string file;
					float level;
					Spatial.World_Sound(key.c_str(), file, level);
					if (!file.empty()) Sound_Effect(report, PositionCoord, WORLD_WEAPON, weapon->Name());
				}
				bullet->Set_Coord(PositionCoord);
				bullet->Bullet_Explodes(true);
				bullet->Delete_Me();
			}
		}
		Charge = 0;
	}
}


/// <summary>
/// Creates the explosion that accompanies this unit's destruction.
/// A loaded harvester adds a blast in proportion to the Tiberium it was carrying, and a
/// sufficiently sturdy vehicle will rock the screen on its way out.
/// </summary>
void UnitClass::Explode(void)
{
	if (Class->Explosion.Count() > 0) {
		AnimTypeClass const * anim = Class->Explosion.Pick(Scen->RandomNumber);

		/*
		**	SSM launchers will really explode big if they are carrying
		**	missiles at the time of the explosion.
		*/
		if (Class->IsExploding || Has_Ability(ABILITY_EXPLODES)) {
			if (Class->MaxAmmo == -1 || Ammo > 0) {
				anim = Class->Explosion[Class->Explosion.Count() - 1];
			}
		}

		bool const can_tib_explode = Storage.Get_Total_Amount() > 0 && Rule->IsExplosiveHarvester && !Scen->Special.IsHarvesterImmune;
		int amounts[BlueTibMath::MAX_SLOTS] {};
		int powers[BlueTibMath::MAX_SLOTS] {};
		bool blue_flags[BlueTibMath::MAX_SLOTS] {};
		int const tib_count = std::min(Tiberiums.Count(), BlueTibMath::MAX_SLOTS);
		TiberiumClass const * primary_blue_tib = nullptr;
		int best_blue_amt = 0;

		if (can_tib_explode) {
			for (int i = 0; i < tib_count; ++i) {
				amounts[i] = Storage.Get_Amount(i);
				powers[i] = (Tiberiums[i] != nullptr) ? Tiberiums[i]->Power : 0;
				blue_flags[i] = Is_Blue_Tiberium_Type(Tiberiums[i]);
				if (blue_flags[i] && amounts[i] > best_blue_amt) {
					best_blue_amt = amounts[i];
					primary_blue_tib = Tiberiums[i];
				}
			}
		}

		BlueTibMath::HarvesterBlastPlan const hplan = can_tib_explode
			? BlueTibMath::Evaluate_Harvester_Load(amounts, powers, blue_flags, tib_count, Class->Capacity)
			: BlueTibMath::HarvesterBlastPlan {};
		bool const definitive_blue_harv = can_tib_explode && RuleGate::Blue_Tiberium_Explosions() && hplan.HasBlueLoad;

		if (definitive_blue_harv) {
			AnimType const twlt100 = AnimTypeClass::From_Name("TWLT100");
			AnimType const twlt070 = AnimTypeClass::From_Name("TWLT070");
			if (twlt100 != ANIM_NONE) {
				anim = AnimTypes[twlt100];
			} else if (twlt070 != ANIM_NONE) {
				anim = AnimTypes[twlt070];
			}
			Blue_Tiberium_Lighting(PositionCoord, hplan.EffectiveBlastPower, hplan.VisualScale, true);
		} else if (can_tib_explode && hplan.HasBlueLoad) {
			Blue_Tiberium_Lighting(PositionCoord, hplan.TotalPower, hplan.VisualScale, true);
		}

		new AnimClass(anim, PositionCoord);

		/*
		**	Harvesters explode with a force equal to the amount of
		**	Tiberium they are carrying.
		*/
		if (can_tib_explode) {
			ShaderFX::Tiberium_Storage_Rupture(Center_Coord(), hplan.TotalAmount, hplan.BlueAmount, Class->Capacity, false, false);
			if (definitive_blue_harv) {
				Wide_Area_Damage(PositionCoord, hplan.BlastRadiusLeptons, hplan.EffectiveBlastPower, this, Rule->C4Warhead);

				Spawn_Tiberium_Crystal_Shards(primary_blue_tib, PositionCoord + Coord(0, 0, 14), Map[PositionCoord].Brightness, hplan.ShardCount);

				static int const _ring_dx[8] = { 0, 181, 256, 181, 0, -181, -256, -181 };
				static int const _ring_dy[8] = { -256, -181, 0, 181, 256, 181, 0, -181 };
				AnimType const sec_big = AnimTypeClass::From_Name("TWLT070");
				AnimType const sec_med = AnimTypeClass::From_Name("TWLT050");
				int const start_dir = Random_Pick(0, 7);
				for (int s = 0; s < hplan.SecondaryBlastCount; ++s) {
					int const dir = (start_dir + (s * 8) / std::max(1, hplan.SecondaryBlastCount)) & 7;
					int const reach_pct = Random_Pick(70, 165);
					Coord sec_pos(
						PositionCoord.X + (_ring_dx[dir] * reach_pct) / 100 + Random_Pick(-36, 36),
						PositionCoord.Y + (_ring_dy[dir] * reach_pct) / 100 + Random_Pick(-36, 36),
						0);
					if (!Map.In_Radar(sec_pos.As_Cell())) {
						continue;
					}
					sec_pos.Z = Map.Get_Height_GL(sec_pos);
					AnimType const chosen = ((s & 1) == 0 && sec_big != ANIM_NONE) ? sec_big : sec_med;
					if (chosen != ANIM_NONE) {
						new AnimClass(AnimTypes[chosen], sec_pos, Random_Pick(3, 14));
					}
				}

				// Re-seed spilled cargo wiped by the primary blast and set staggered fuses on half of the blue patches.
				static FacingType const _scatter_facing[] = {
					FACING_NONE, FACING_E, FACING_NW, FACING_NE, FACING_S, FACING_SE, FACING_N, FACING_SW, FACING_W
				};
				HarvScatter::Plan const splan = HarvScatter::Build_Plan(amounts, tib_count, Class->Capacity);
				Cell const center = Center_Coord().As_Cell();
				int const scount = std::min(splan.Count, static_cast<int>(ARRAY_SIZE(_scatter_facing)));
				Cell placed_blue[HarvScatter::MAX_CELLS] {};
				int placed_blue_count = 0;

				for (int index = 0; index < scount; ++index) {
					int const slot = splan.Cells[index];
					if (slot < 0 || slot >= tib_count || Tiberiums[slot] == nullptr) {
						continue;
					}
					Cell const scell = Adjacent_Cell(center, _scatter_facing[index]);
					if (!Map.In_Radar(scell)) {
						continue;
					}
					CellClass * cellptr = &Map[scell];
					bool const slot_blue = blue_flags[slot];
					int const stage = (Tiberiums[slot]->FrameCount <= 1)
						? 0
						: (slot_blue ? Random_Pick(2, 4) : Random_Pick(0, 2));
					if (cellptr->Tiberium_Type_Here() == TIBERIUM_NONE) {
						if (cellptr->Place_Tiberium(static_cast<TiberiumType>(slot), stage) && slot_blue) {
							placed_blue[placed_blue_count++] = scell;
						}
					} else if (slot_blue && Is_Blue_Tiberium_Type(Tiberiums[cellptr->Tiberium_Type_Here()])) {
						placed_blue[placed_blue_count++] = scell;
					}
				}

				int const ignite_count = BlueTibMath::Ignited_Scatter_Cells(placed_blue_count);
				AnimType const inviso_id = AnimTypeClass::From_Name("INVISO");
				if (inviso_id != ANIM_NONE && ignite_count > 0) {
					for (int k = 0; k < ignite_count; ++k) {
						Coord fuse_coord = Map[placed_blue[k]].Cell_Coord();
						fuse_coord.Z = Map[fuse_coord].Get_Height();
						new AnimClass(AnimTypes[inviso_id], fuse_coord, Random_Pick(6, 20));
					}
				}
			} else {
				Wide_Area_Damage(PositionCoord, CELL_LEPTON * 1.5, hplan.TotalPower, this, Rule->C4Warhead);
			}
		}

		/*
		**	Very strong units that have an explosion will also rock the
		**	screen when they are destroyed.
		*/
		int const blue_shakes = definitive_blue_harv ? hplan.ScreenShake : 0;
		if (Rule->ShakeScreen / 2 > 0 && (Class->MaxStrength > Rule->ShakeScreen || blue_shakes > 0)) {
			int shakes = (Class->MaxStrength > Rule->ShakeScreen)
				? std::min(Class->MaxStrength / (Rule->ShakeScreen / 2) + 3, 6)
				: 0;
			shakes = std::max(shakes, blue_shakes);
			if (shakes > 0) {
				Shake_The_Screen(shakes, Class);
			}
		}
	}
}


/// <summary>
/// Is this unit unable to move?
/// A vehicle that is playing out its death throes is immobilized on top of all the usual
/// reasons that apply to any foot object.
/// </summary>
/// <returns>bool; Is the unit prevented from moving?</returns>
bool UnitClass::Is_Immobilized(void) const
{
	return(DeathCounter != -1 || BASECLASS::Is_Immobilized());
}


/// <summary>
/// Fetches the class identifier used by the save game persistence system.
/// </summary>
/// <param name="retval">Pointer to the buffer to fill in with the class identifier.</param>
/// <returns>Returns with S_OK, or E_POINTER if no buffer was supplied.</returns>
HRESULT STDMETHODCALLTYPE UnitClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_UnitClass;
	return(S_OK);
}


/// <summary>
/// Fetches the RTTI type of this object.
/// </summary>
/// <returns>Returns with RTTI_UNIT.</returns>
RTTIType UnitClass::Fetch_RTTI(void) const
{
	return(RTTI_UNIT);
}


/// <summary>
/// Fetches the displayable name of this unit.
/// </summary>
/// <returns>Returns with a pointer to the name to present to the player.</returns>
char const * UnitClass::Full_Name(void) const
{
	return(Class->GivenName);
}


/// <summary>
/// Fetches the direction this unit's weapon is pointing.
/// This routine returns the turret facing for a turreted vehicle and the body facing for
/// everything else, so a caller need not know which kind of unit it is dealing with.
/// </summary>
/// <returns>Returns with the direction the unit is currently aiming.</returns>
DirType UnitClass::Turret_Facing(void) const
{
	if (Class->IsTurretEquipped) {
		return(SecondaryFacing.Current());
	} else {
		return(PrimaryFacing.Current());
	}
}


/***********************************************************************************************
 * UnitClass::Update_Gunner_Weapon -- Updates gunner weapon and turret based on cargo.        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   2026 OpenTS Modernization                                                                 *
 *=============================================================================================*/
void UnitClass::Update_Gunner_Weapon(void)
{
	if (Class == NULL) return;
	if (!Class->IsGunner && Class->IFVMode == 0 && Class->IniName != "FV") {
		return;
	}

	int old_mode = IFVMode;
	int mode = 0;
	int turret = 0;

	if (Cargo.Is_Something_Attached() && Cargo.How_Many() > 0) {
		FootClass * passenger = Cargo.Attached_Object();
		if (passenger != NULL) {
			TechnoTypeClass const * ptype = passenger->Techno_Type_Class();
			InfantryClass const * inf = (passenger->Fetch_RTTI() == RTTI_INFANTRY) ? static_cast<InfantryClass const *>(passenger) : NULL;
			InfantryTypeClass const * itype = (inf != NULL) ? inf->Class : NULL;

			if (ptype != NULL && ptype->IFVMode > 0 && ptype->IFVMode <= 8) {
				mode = ptype->IFVMode;
			} else if (itype != NULL) {
				WeaponDataStruct const * pwdata = itype->Get_Weapon(0);
				bool has_heal_weapon = (pwdata != NULL && pwdata->Weapon != NULL && pwdata->Weapon->Attack < 0);

				if (itype->IsEngineer || stricmp(itype->IniName, "ENGINEER") == 0 || stricmp(itype->IniName, "CTECH") == 0) {
					mode = 1; // Engineer: Mechanical Repair turret
				} else if (itype->Pip == PIP_MEDIC || stricmp(itype->IniName, "MEDIC") == 0 || has_heal_weapon) {
					mode = 8; // Medic: Infantry Heal mode (uses repair/support turret 1)
				} else if (itype->IsJumpJet || stricmp(itype->IniName, "E3") == 0 || stricmp(itype->IniName, "JUMPJET") == 0) {
					mode = 4; // Rocket / Jumpjet: Pack Missile AA/AT turret
				} else if (itype->IsBomber || stricmp(itype->IniName, "GHOST") == 0 || stricmp(itype->IniName, "UMAGON") == 0 || stricmp(itype->IniName, "SLAV") == 0 || stricmp(itype->IniName, "SNIPER") == 0) {
					mode = 6; // GhostStalker / Commando / Sniper: Mini-Railgun turret
				} else if (itype->IsAssaulter || stricmp(itype->IniName, "E2") == 0) {
					mode = 3; // Disc Thrower / Grenadier: Cluster Grenade turret
				} else if (itype->IsAgent || itype->IsThief || stricmp(itype->IniName, "CHAMSPY") == 0 || stricmp(itype->IniName, "SPY") == 0 || stricmp(itype->IniName, "MHIJACK") == 0) {
					mode = 5; // Spy / Agent / Hijacker: Recon Sensor turret
				} else if (itype->IsCyborg || stricmp(itype->IniName, "CYBORG") == 0 || stricmp(itype->IniName, "CYC2") == 0 || stricmp(itype->IniName, "WEEDGUY") == 0 || stricmp(itype->IniName, "CHEM") == 0) {
					mode = 7; // Cyborg / Shock / Chem: Plasma / Chem turret
				} else {
					mode = 2; // Standard Infantry (E1, Mutant, etc.): Vulcan MG turret
				}
			} else if (ptype != NULL) {
				mode = 2;
			}
		}
	}

	if (mode < 0 || mode > 8) {
		mode = 0;
	}
	turret = (mode == 8) ? 1 : mode;

	IFVMode = mode;
	TurretIndex = turret;
	if (old_mode != mode) {
		Mark(MARK_CHANGE);
	}
}


/// <summary>
/// Fetches the weapon data for the specified slot.
/// </summary>
/// <param name="which">The weapon slot index (0 for primary, 1 for secondary).</param>
/// <returns>Returns a pointer to the weapon data struct.</returns>
WeaponDataStruct const * UnitClass::Get_Class_Weapon_Data(int which) const
{
	static char const * const s_mode_weapons[9][2] = {
		{ "HoverMissile", "HoverMissileE" },           // Mode 0: Default
		{ "IFVRepairBullet", "IFVRepairBulletE" },     // Mode 1: Engineer Repair
		{ "IFVVulcanMG", "IFVVulcanMGE" },             // Mode 2: Standard Infantry MG
		{ "IFVClusterGrenade", "IFVClusterGrenadeE" }, // Mode 3: Grenade / Assaulter
		{ "IFVPackMissile", "IFVPackMissileE" },       // Mode 4: Rocket / Jumpjet Missile
		{ "IFVSensorPulse", "IFVSensorPulse" },        // Mode 5: Sensor / Spy
		{ "IFVMiniRailgun", "IFVMiniRailgunE" },       // Mode 6: GhostStalker / Commando Railgun
		{ "IFVChemSprayer", "IFVChemSprayerE" },       // Mode 7: Cyborg / Shock / Chem
		{ "Heal", "Heal" }                             // Mode 8: Medic Heal
	};

	static char const * const s_fallback_weapons[9] = {
		"HoverMissile",
		"RepairBullet",
		"Vulcan",
		"Grenade",
		"BAZOOKA",
		"Vulcan",
		"MechRailgun",
		"Vulcan2",
		"Heal"
	};

	if (which == 0 && Class != NULL && (Class->IsGunner || Class->IFVMode != 0 || Class->IniName == "FV") && IFVMode > 0 && IFVMode <= 8) {
		static WeaponDataStruct s_gunner_weap_data;
		bool elite = Veterancy.Is_Elite();
		char const * weap_name = s_mode_weapons[IFVMode][elite ? 1 : 0];
		WeaponType wtype = WeaponTypeClass::From_Name(weap_name);
		if (wtype == WEAPON_NONE && elite) {
			wtype = WeaponTypeClass::From_Name(s_mode_weapons[IFVMode][0]);
		}
		if (wtype == WEAPON_NONE) {
			wtype = WeaponTypeClass::From_Name(s_fallback_weapons[IFVMode]);
		}

		WeaponTypeClass * resolved_weapon = NULL;
		if (wtype != WEAPON_NONE && (int)wtype < Weapons.Count()) {
			resolved_weapon = Weapons[(int)wtype];
		} else if (Cargo.How_Many() > 0 && Cargo.Attached_Object() != NULL) {
			WeaponDataStruct const * pdata = Cargo.Attached_Object()->Get_Class_Weapon_Data(0);
			if (pdata != NULL && pdata->Weapon != NULL) {
				resolved_weapon = pdata->Weapon;
			}
		}

		if (resolved_weapon != NULL) {
			WeaponDataStruct const * base_data = BASECLASS::Get_Class_Weapon_Data(0);
			if (base_data != NULL) {
				s_gunner_weap_data = *base_data;
			} else {
				s_gunner_weap_data.FireFLH = TPoint3D<int>(0, 0, 0);
				s_gunner_weap_data.BarrelLength = 0;
				s_gunner_weap_data.BarrelThickness = 0;
			}
			s_gunner_weap_data.Weapon = resolved_weapon;
			return(&s_gunner_weap_data);
		}
	}

	return(BASECLASS::Get_Class_Weapon_Data(which));
}

