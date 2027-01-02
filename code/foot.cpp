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

/* $Header: /CounterStrike/FOOT.CPP 2     3/06/97 1:46p Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : FOOT.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 22, 1994                                               *
 *                                                                                             *
 *                  Last Update : October 5, 1996 [JLB]                                        *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   FootClass::AI -- Handle general movement AI.                                              *
 *   FootClass::Active_Click_With -- Initiates attack or move according to target clicked on.  *
 *   FootClass::Active_Click_With -- Performs action as a result of left mouse click.          *
 *   FootClass::Adjust_Dest -- Adjust candidate movement cell to account for formation.        *
 *   FootClass::Approach_Target -- Sets the navigation computer to approach target object.     *
 *   FootClass::Assign_Destination -- Assigns specified destination to NavCom.                 *
 *   FootClass::Basic_Path -- Finds the basic path for a ground object.                        *
 *   FootClass::Body_Facing -- Set the body rotation/facing.                                   *
 *   FootClass::Can_Demolish -- Checks to see if this object can be sold back.                 *
 *   FootClass::Can_Enter_Cell -- Checks to see if the object can enter cell specified.        *
 *   FootClass::Clear_Navigation_List -- Clears out the navigation queue.                      *
 *   FootClass::Death_Announcement -- Announces the death of a unit.                           *
 *   FootClass::Debug_Dump -- Displays the status of the FootClass to the mono monitor.        *
 *   FootClass::Detach -- Detaches a target from tracking systems.                             *
 *   FootClass::Detach_All -- Removes this object from the game system.                        *
 *   FootClass::Enters_Building -- When unit enters a building for some reason.                *
 *   FootClass::FootClass -- Normal constructor for the foot class object.                     *
 *   FootClass::Greatest_Threat -- Fetches the greatest threat to this object.                 *
 *   FootClass::Handle_Navigation_List -- Processes the navigation queue.                      *
 *   FootClass::Is_Allowed_To_Leave_Map -- Checks to see if it can leave the map and the game. *
 *   FootClass::Is_On_Priority_Mission -- Checks to see if this object should be given priority*
 *   FootClass::Is_Recruitable -- Determine if this object is recruitable as a team members.   *
 *   FootClass::Likely_Coord -- Fetches the coordinate the object will be at shortly.          *
 *   FootClass::Mark -- Unit interface to map rendering system.                                *
 *   FootClass::Mission_Attack -- AI for heading towards and firing upon target.               *
 *   FootClass::Mission_Capture -- Handles the capture mission.                                *
 *   FootClass::Mission_Enter -- Enter (cooperatively) mission handler.                        *
 *   FootClass::Mission_Guard_Area -- Causes unit to guard an area about twice weapon range.   *
 *   FootClass::Mission_Hunt -- Handles the default hunt order.                                *
 *   FootClass::Mission_Move -- AI process for moving a vehicle to its destination.            *
 *   FootClass::Mission_Retreat -- Handle reatreat from map mission for mobile objects.        *
 *   FootClass::Offload_Tiberium_Bail -- Fetches the Tiberium to offload per step.             *
 *   FootClass::Override_Mission -- temporarily overrides a units mission                      *
 *   FootClass::Per_Cell_Process -- Perform action based on once-per-cell condition.           *
 *   FootClass::Queue_Navigation_List -- Add a target to the objects navigation list.          *
 *   FootClass::Receive_Message -- Movement related radio messages are handled here.           *
 *   FootClass::Rescue_Mission -- Calls this unit to the rescue.                               *
 *   FootClass::Restore_Mission -- Restores an overridden mission                              *
 *   FootClass::Sell_Back -- Causes this object to be sold back.                               *
 *   FootClass::Set_Speed -- Initiate unit movement physics.                                   *
 *   FootClass::Sort_Y -- Determine the sort coordinate for foot class objects.                *
 *   FootClass::Start_Driver -- This starts the driver heading to the destination desired.     *
 *   FootClass::Stop_Driver -- This routine clears the driving state of the object.            *
 *   FootClass::Stun -- Prepares a ground travelling object for removal.                       *
 *   FootClass::Take_Damage -- Handles taking damage to this object.                           *
 *   FootClass::Unlimbo -- Unlimbos object and performs special fixups.                        *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"
#include "badlandsfloodruntime.h"
#include "aisearchctl.h"
#include "aivision.h"
#include <climits>

#include "foot.h"
#include "habitatmap.h"
#include "harvrefinery.h"
#include "unitidle.h"
#include "walkrate.h"

#include "_astar.h"
#include "_bench.h"
#include "airclear.h"
#include "_convert.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_uicontrol.h"
#include "actionline.h"
#include "actionspot.h"
#include "aiopportunity.h"
#include "aircraft.h"
#include "areaguardescort.h"
#include "backout.h"
#include "keepdistance.h"
#include "mech.h"
#include "opportunityfire.h"
#include "tiberium.h"
#include "tiberiumheal.h"
#include "anim.h"
#include "astar.h"
#include "bench.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "ccrand.h"
#include "cell.h"
#include "chasemomentum.h"
#include "classlist.h"
#include "cliffjump.h"
#include "cliffleap.h"
#include "cloakrules.h"
#include "convert.h"
#include "ddist.h"
#include "defenceresponse.h"
#include "elevrail.h"
#include "gamemode.h"
#include "halfcliff.h"
#include "harvkind.h"
#include "harvwait.h"
#include "healertriage.h"
#include "healersupport.h"
#include "houstype.h"
#include <vector>
#include "goptions.h"
#include "house.h"
#include "hud.h"
#include "incdec.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "isotype.h"
#include "ion.h"
#include "weathersurface.h"
#include "ipiggy.h"
#include "knockback.h"
#include "hover.h"
#include "leap.h"
#include "jumpjet.h"
#include "loco.h"
#include "missiontrace.h"
#include "mono.h"
#include "moverecovery.h"
#include "ordermode.h"
#include "overlay.h"
#include "rulegate.h"
#include "startdelivery.h"
#include "tibavoid.h"
#include "partsys.h"
#include "mechprint.h"
#include "revent.h"
#include "reversemove.h"
#include "railtraffic.h"
#include "roadtraffic.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "session.h"
#include "super.h"
#include "swizzle.h"
#include "syncrechook.h"
#include "tacitus.h"
#include "tiberium.h"
#include "tactical.h"
#include "team.h"
#include "tracker.h"
#include "tube.h"
#include "tunnelset.h"
#include "tunneltraffic.h"
#include "uicontrol.h"
#include "unit.h"
#include "unittype.h"
#include "veteranlogic.h"
#include "vein.h"
#include "voc.h"
#include "vox.h"
#include "waypoint.h"
#include "weapon.h"
#include "xsurface.h"

#include "bench.hh"
#include "color.hh"
#include "tube.hh"
#include "wildlife.h"

#include <algorithm>
#include <vector>
#include <cstring>
#include <intrin.h>
#include <iterator>


DynamicVectorClass<FootClass *> Feet;


static bool Foot_Targets_Bridge(FootClass const * foot, CellClass const & cell)
{
	return(cell.IsUnderBridge && !foot->Uses_Water_Surface_Only() && (!cell.Is_Overlay_Elevated_Rail() || foot->TClass->IsTrain));
}


static bool Is_Ambient_Traffic_Foot(FootClass const * foot)
{
	if (foot->RTTI == RTTI_UNIT) {
		int const id = foot->Fetch_ID();
		return(RoadTraffic::Is_Managed_Unit(id) || RailTraffic::Is_Managed_Unit(id));
	}
	if (foot->RTTI == RTTI_INFANTRY) {
		return(RoadTraffic::Is_Managed_Infantry(foot->Fetch_ID()));
	}
	return(false);
}

/***********************************************************************************************
 * FootClass::FootClass -- Default constructor for foot class objects.                         *
 *                                                                                             *
 *    This is the default constructor for FootClass objects. It sets the foot class values to  *
 *    their default starting settings.                                                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/23/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
FootClass::FootClass(HouseClass * house) :
	BASECLASS(house),
	IsToScatter(false),
	IsScanLimited(false),
	IsInitiated(false),
	IsNewNavCom(false),
	IsPlanningToLook(false),
	IsDeploying(false),
	IsFiring(false),
	IsRotating(false),
	IsUnloading(false),
	IsNavQueueLoop(false),
	IsScattering(false),
	IsIdle(false),
	IonBlastYDrawOffset(0),
	IsCrushing(false),
	IsOccupyingCell(true),
	IsToPathAroundBlockage(false),
	IsDroppedFromTeam(false),
	CurrentPath(PATH_NONE),
	WaypointOffsetCell(0,0),
	WaypointTargetCell(0,0),
	ThreatAvoidanceCoefficient(0),
	TotalFramesWalked(0),
	IdleFrameCounter(0),
	LastPathingCell(0,0),
	LastAdjacencyCell(0,0),
	LastTubeCoord(0,0,0),
	Speed(0),
	SpeedBias(1),
	NavCom(NULL),
	SuspendedNavCom(NULL),
	Team(0),
	Member(0),
	PatrolCell(0),
	PathDelay(0),
	TryTryAgain(PATH_RETRY),
	BaseAttackTimer(0),
	HeadToCoord(COORD_NONE),
	CurrentTube(-1),
	CurrentTubeDir(0),
	NextWaypoint(0)
{
	std::fill(std::begin(Path), std::end(Path), FACING_NONE);
	Feet.Add(this);
	TeamPtrTracker.Add(this);
}


/// <summary>
/// Destroys the object and unlinks it from the game.
/// This routine will resign the object from whatever team it belongs to and then remove it
/// from the global foot and team trackers.
/// </summary>
FootClass::~FootClass(void)
{
	if (Team != NULL && GameActive) {
		Team->Remove(this);
	}

	Feet.Delete(this);
	TeamPtrTracker.Delete(this);
};


#ifdef _DEBUG
/***********************************************************************************************
 * FootClass::Debug_Dump -- Displays the status of the FootClass to the mono monitor.          *
 *                                                                                             *
 *    This routine is used to output the current status of the foot class to the mono          *
 *    monitor. Through this display bugs may be tracked down or eliminated.                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/02/1994 JLB : Created.                                                                 *
 *   07/04/1995 JLB : Handles aircraft special case.                                           *
 *=============================================================================================*/
void FootClass::Debug_Dump(MonoClass * mono) const
{
	mono->Fill_Attrib(53, 13, 12, 1, IsInitiated ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(1, 18, 12, 1, IsPlanningToLook ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(53, 14, 12, 1, IsDeploying ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(53, 15, 12, 1, IsFiring ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(53, 16, 12, 1, IsRotating ? MonoClass::INVERSE : MonoClass::NORMAL);
	mono->Fill_Attrib(53, 18, 12, 1, IsUnloading ? MonoClass::INVERSE : MonoClass::NORMAL);

	mono->Set_Cursor(45, 1);mono->Printf("%02X", Speed);
	if (NavCom) {
		mono->Set_Cursor(29, 5);
		mono->Printf("%08X", NavCom);
	}
	if (SuspendedNavCom) {
		mono->Set_Cursor(38, 5);
		mono->Printf("%08X", SuspendedNavCom);
	}

	if (Team) Team->Debug_Dump(mono);
	if (Group != 255) {
		mono->Set_Cursor(59, 1);mono->Printf("%d", Group);
	}

	static char	const * _p2c[9] = {"-","0","1","2","3","4","5","6","7"};
	for (int index = 0; index < std::min(12, ARRAY_SIZE(Path)); index++) {
		mono->Set_Cursor(54+index, 3);
		mono->Printf("%s", _p2c[((abs((int)Path[index]+1)) % ARRAY_SIZE(_p2c))]);
	}
	mono->Set_Cursor(72, 3);mono->Printf("%4d", (int)PathDelay);
	mono->Set_Cursor(67, 3);mono->Printf("%3d", TryTryAgain);
	if (HeadToCoord != COORD_NONE) {
		mono->Set_Cursor(54, 5);mono->Printf("%5d,%5d,%3d", HeadToCoord.X, HeadToCoord.Y, HeadToCoord.Z);
	}

	BASECLASS::Debug_Dump(mono);
}
#endif


/***********************************************************************************************
 * FootClass::Set_Speed -- Initiate unit movement physics.                                     *
 *                                                                                             *
 *    This routine is used to set a unit's velocity control structure.                         *
 *    The game will then process the unit's movement during the momentum                       *
 *    physics calculation.                                                                     *
 *                                                                                             *
 * INPUT:   unit  -- Pointer to the unit to alter.                                             *
 *                                                                                             *
 *          speed -- Throttle setting (0=stop, 255=full throttle).                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/07/1992 JLB : Created.                                                                 *
 *   09/24/1993 JLB : Revised for faster speed.                                                *
 *   04/02/1994 JLB : Revised for new system.                                                  *
 *   04/15/1994 JLB : Converted to member function.                                            *
 *   07/21/1994 JLB : Simplified.                                                              *
 *=============================================================================================*/
void FootClass::Set_Speed(double speed)
{
	if (speed >= 1.0) {
		speed = 1.0;
	} else if (speed <= 0.0) {
		speed = 0.0;
	}

	Speed = speed;
}


/***********************************************************************************************
 * FootClass::Mark -- Unit interface to map rendering system.                                  *
 *                                                                                             *
 *    This routine is the interface function for units as they relate to                       *
 *    the map rendering system. Whenever a unit's imagery changes, this                        *
 *    function is called.                                                                      *
 *                                                                                             *
 * INPUT:   mark  -- Type of image change (MARK_UP, _DOWN, _CHANGE)                            *
 *             MARK_UP  -- Unit is removed.                                                    *
 *             MARK_CHANGE -- Unit alters image but doesn't move.                              *
 *             MARK_DOWN -- Unit is overlaid onto existing icons.                              *
 *                                                                                             *
 * OUTPUT:  bool; Did the marking operation succeed? Failure could be the result of marking    *
 *                down when it is already down, or visa versa.                                 *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/14/1991 JLB : Created.                                                                 *
 *   04/15/1994 JLB : Converted to member function.                                            *
 *   12/23/1994 JLB : Performs low level check before processing.                              *
 *=============================================================================================*/
bool FootClass::Mark(MarkType mark)
{
	assert(this != NULL);

	if (mark == MARK_CHANGE) {
		return(true);
	}

	if (BASECLASS::Mark(mark)) {
		if (In_Which_Layer() == LAYER_GROUND) {

			Cell cell = Get_Cell();

			/*
			**	Inform the map of the refresh, occupation, and overlap
			**	request.
			*/
			switch (mark) {
				case MARK_UP:
					Map.Pick_Up(cell, this);
					break;

				case MARK_DOWN:
				case MARK_DOWN_FORCED:
					Map.Place_Down(cell, this);
					break;
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines if the specified location shares this object's destination zone.
/// This routine is consulted before an object commits to a journey, so that it does not set
/// off toward somewhere its locomotor could never actually walk or drive to. An object with
/// no movement zone restriction always answers yes.
/// </summary>
/// <param name="coord">The location to compare against this object's destination.</param>
/// <returns>bool; Are the two locations in the same movement zone?</returns>
bool FootClass::Is_In_Same_Zone(Coord const & coord) const
{
	MZoneType zone = TClass->MZone;
	if (zone == MZONE_NONE) {
		return(true);
	}

	Cell cell1 = coord.As_Cell();

	if (cell1 == CELL_NONE) {
		return(false);
	}

	Cell cell2 = Destination_Coord().As_Cell();

	if (TClass->IsTrain && Map.In_Radar(cell1)
		&& (Map[cell1].Is_Overlay_Elevated_Rail() || Map[cell1].IsUnderBridge
			|| (Map.In_Radar(cell2) && (Map[cell2].Is_Overlay_Elevated_Rail() || Map[cell2].IsUnderBridge)))) {
		return(true);
	}

	bool const onto_bridge = ((ObjectClass *)this)->Is_Moving_Onto_Bridge();
	bool const to_bridge = Foot_Targets_Bridge(this, Map[cell1]);
	if (Map.Is_Same_Cell_Zone(cell2, cell1, zone, onto_bridge, to_bridge, Is_Allowed_To_Leave_Map())) {
		return(true);
	}
	return(Cliff_Leap_Reaches(cell2, cell1, onto_bridge, to_bridge));
}


/// <summary>
/// Sends the cars of a train after its locomotive along the route the locomotive was just given.
/// Each car is sent to the cell as many places back along that route as it stands behind the
/// locomotive; a car further back than the route is long takes the cell the vehicle that many
/// places ahead of it stands on now. The original sent every car back along the last step of the
/// route only, which leaves the rails wherever the route curves near its end. A tunnel on the
/// route counts as one step from its mouth to its far end.
/// </summary>
/// <param name="moves">The new path's moves after the kept prefix, or NULL when none was found.</param>
/// <param name="count">How many entries of moves are valid.</param>
/// <param name="path_offset">How many moves of the current path were kept ahead of the new ones.</param>
void FootClass::Train_Route_Cars(FacingType const * moves, int count, int path_offset)
{
	UnitClass * head = (UnitClass *)this;
	std::vector<Cell> route;

	// The cells the train stands on now, rearmost car first.
	std::vector<UnitClass *> cars;
	for (UnitClass * car = head->FollowingMe; car != NULL && (int)cars.size() < Units.Count(); car = car->FollowingMe) {
		cars.push_back(car);
		if (car == car->FollowingMe) break;
	}
	for (int i = (int)cars.size() - 1; i >= 0; i--) {
		route.push_back(cars[i]->PositionCell);
	}
	route.push_back(PositionCell);

	Cell step = Destination_Coord().As_Cell();
	if (step != route.back()) {
		if (Locomotion != NULL) {
			int const trk = Locomotion->Get_Track_Number();
			if (trk >= 0 && trk < 64 && (trk / 8) != (trk % 8)) {
				Cell const mid = Adjacent_Cell(PositionCell, static_cast<FacingType>(trk / 8));
				if (mid != PositionCell && mid != step && Adjacent_Cell(mid, static_cast<FacingType>(trk % 8)) == step) {
					route.push_back(mid);
				}
			}
		}
		route.push_back(step);
	}

	auto advance = [&](FacingType move) {
		if (move >= FACING_FIRST && move < FACING_COUNT) {
			step = Adjacent_Cell(step, move);
			route.push_back(step);
			return(true);
		}
		TubeType const tube = (TubeType)Map[step].Tube;
		if (move == FACING_COUNT && tube >= TUBE_FIRST && tube < Tubes.Count()) {
			step = Tubes[tube]->Exit;
			route.push_back(step);
			return(true);
		}
		return(false);
	};
	for (int i = 0; i < path_offset && i < ARRAY_SIZE(Path); i++) {
		if (!advance(Path[i])) break;
	}
	for (int i = 0; moves != NULL && i < count; i++) {
		if (!advance(moves[i])) break;
	}

	int place = (int)route.size() - 1;
	for (UnitClass * car : cars) {
		place--;
		if (place < 0) break;
		Cell const target = route[place];
		AbstractClass * nav = car->NavCom;
		if (nav == NULL || nav->Destination_Coord().As_Cell() != target) {
			car->Assign_Mission(MISSION_MOVE);
			car->Assign_Destination(&Map[target]);
			car->Basic_Path(target);
		}
	}
}


/***********************************************************************************************
 * FootClass::Basic_Path -- Finds the basic path for a ground object.                          *
 *                                                                                             *
 *    This is a common routine used by both infantry and other ground travelling units. It     *
 *    will fill in the unit's basic path to the NavCom destination.                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was a path found? A failure to find a path means either the target cannot    *
 *                be found or the terrain prohibits the unit's movement.                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Basic_Path(Cell cell, int path_offset, int avoidance)
{
	/// simplifies movement zone types
	static const MZoneType _simple_mzone[MZONE_COUNT] = {
		MZONE_NORMAL,
		MZONE_NORMAL,
		MZONE_NORMAL,
		MZONE_AMPHIBIOUS,
		MZONE_AMPHIBIOUS,
		MZONE_AMPHIBIOUS,
		MZONE_SUBTERANNEAN,
		MZONE_INFANTRY,
		MZONE_INFANTRY,
		MZONE_FLYER,
		MZONE_WATER,
	};

	PathStruct		* path;			// Pointer to path control structure.
	int 			skip_path = false;

	if (path_offset < 0 || path_offset >= ARRAY_SIZE(Path)) {
		std::fill(std::begin(Path), std::end(Path), FACING_NONE);
		return(false);
	}

	/*
	**	The kept prefix must be a run of real moves. A unit on a forced track (leaving the
	**	weapons factory, for example) can be re-pathed with an offset while its path list is
	**	still empty; following FACING_NONE indexed AdjacentCell[-1] and produced a wild source
	**	cell far off the map (crash in Get_Cell_Zone). With no usable prefix, path from the
	**	head-to cell itself.
	*/
	for (int i = 0; i < path_offset; i++) {
		if (Path[i] < FACING_FIRST || Path[i] > FACING_COUNT) {
			path_offset = 0;
			break;
		}
	}

	/*
	**	Never path to a cell outside the zone grid (it used to crash in Get_Cell_Zone).
	*/
	int stride = Map.PlayRect.Width + Map.PlayRect.Height + 1;
	if (cell.X < 0 || cell.Y < 0 || cell.X >= stride || cell.Y >= stride) {
		std::fill(std::begin(Path) + path_offset, std::end(Path), FACING_NONE);
		return(false);
	}

	// Keep an existing path prefix, but always terminate the new suffix.
	std::fill(std::begin(Path) + path_offset, std::end(Path), FACING_NONE);

	// A search for a goal outside the habitat would visit every cell of it before it gave up.
	if (TClass->HabitatTerms.IsLocked && (!Map.In_Radar(cell) || !Habitat::Allows(*TClass, Map[cell]))) {
		return(false);
	}

	if (!Is_In_Same_Zone(cell)) {
		return(false);
	}

	bool const water_only = Uses_Water_Surface_Only();

	/*
	**	When the navigation computer is set to a location that is impassible, then
	**	find a nearby cell that can be entered and try to head toward that instead.
	**	EXCEPT when that cell is very close -- then just bail.
	*/
	int dist = Distance(cell);
	int checkdist = Team != NULL ? Rule->StrayDistance : Rule->CloseEnoughDistance;
	int maxdist = 0;

	bool istrain = TClass->IsTrain;

	MoveType move = Can_Enter_Cell(&Map[cell]);

	auto nearby_zone_for = [&](MZoneType mzone) {
		bool const from_bridge = !water_only && IsOnBridge;
		bool const to_bridge = Foot_Targets_Bridge(this, Map[cell]);
		if (Can_Cliff_Leap()
			&& !Map.Is_Same_Cell_Zone(PositionCell, cell, mzone, from_bridge, to_bridge, Is_Allowed_To_Leave_Map())
			&& Cliff_Leap_Reaches(PositionCell, cell, from_bridge, to_bridge)) {
			return(Map.Get_Cell_Zone(cell, mzone, to_bridge));
		}
		return(Map.Get_Cell_Zone(PositionCell, mzone, from_bridge));
	};

	if (move == MOVE_TEMP && dist > checkdist && !istrain) {

		MZoneType mzone = _simple_mzone[TClass->MZone];
		bool check = TClass->IsSubterranean && Map[cell].Can_Burrow_Here() ? true : false;

		Cell nearby = Map.Nearby_Location(cell, TClass->Speed, nearby_zone_for(mzone), mzone, IsOnBridge && !water_only, Point2D(1, 1), false, true, check, true, PositionCell);
		if (nearby != CELL_NONE && RTTI == RTTI_INFANTRY) {
			nearby = static_cast<InfantryClass *>(this)->Clear_Of_Tiberium(nearby);
		}
		maxdist = std::max(abs(nearby.X - cell.X), abs(nearby.Y - cell.Y));

		if (nearby != CELL_NONE && ::Distance(Coord(cell), Coord(nearby)) < dist) {

			int adist = Search.Test_Cell_Walk(nearby, cell, this, Foot_Targets_Bridge(this, Map[nearby]), Foot_Targets_Bridge(this, Map[cell]), check ? MZONE_NORMAL : MZONE_NONE);
			if (adist <= maxdist + 6) {
				Assign_Destination(&Map[nearby]);
				cell = nearby;
			}
		}
	}

	if (move == MOVE_NO && !istrain) {

		if (Map[cell].Cell_Building() != NULL) {

			MZoneType mzone = _simple_mzone[TClass->MZone];
			bool check = TClass->IsSubterranean && Map[cell].Can_Burrow_Here() ? true : false;

			Cell nearby = Map.Nearby_Location(cell, TClass->Speed, nearby_zone_for(mzone), mzone, IsOnBridge && !water_only, Point2D(1, 1), false, true, check, true, PositionCell);

			if (nearby != CELL_NONE) {
				Assign_Destination(&Map[nearby]);
				cell = nearby;
			}
		}
	}

	if (!skip_path) {
		Mark(MARK_UP);

		/*
		**	Try to find a path to the destination. If a failure occurs, then keep trying
		**	with greater determination until either a complete failure occurs, or a decent
		**	path was found.
		*/
		bool found = false;		// Found a best path yet?
		PathStruct path1;
		FacingType workpath[PATH_LENGTH_MAX + 1];	// Staging area for path list.
		MoveType maxtype = MOVE_OK;

		path = Find_Path(cell, &workpath[0], ARRAY_SIZE(workpath), maxtype, path_offset, avoidance);

		if (path && path->Cost) {
			memcpy(&path1, path, sizeof(path1));
			found = true;
		}

		/*
		**	If a good path was found, then record it in the object's path
		**	list.
		*/
		if (found) {
			Fixup_Path(&path1);
			int length = std::clamp(path->Length, 0, ARRAY_SIZE(Path) - path_offset);
			memcpy(&Path[path_offset], &workpath[0], length * sizeof(Path[0]));
		}

		Mark(MARK_DOWN);

		PathDelay = 0;

		if (RTTI == RTTI_UNIT && Path[0] != FACING_NONE && RuleGate::Train_Cars_Follow_Route() && ((UnitClass *)this)->FollowingMe != NULL && !((UnitClass *)this)->IsFollowing) {
			Train_Route_Cars(found ? workpath : NULL, found ? path->Length : 0, path_offset);
		} else if (RTTI == RTTI_UNIT && Path[0] != FACING_NONE) {
			UnitClass * unit = (UnitClass *)this;
			UnitClass * follower = unit->FollowingMe;
			int length = 0;
			if (path != NULL) {
				length = std::max(0, path->Length - 2);
			}
			Cell ncell = cell;
			if (follower != NULL && !unit->IsFollowing) {
				while (follower != NULL) {
					CellClass *cptr = &Map[ncell];
					ncell = cptr->Adjacent_Cell(FacingType((workpath[length] + FACING_180) % FACING_COUNT)).Fetch_CellID();
					AbstractClass *nav = follower->NavCom;
					if (nav == NULL || nav->Destination_Coord().As_Cell() != ncell) {
						follower->Assign_Mission(MISSION_MOVE);
						follower->Assign_Destination(&Map[ncell]);
						follower->Basic_Path(ncell);
					}
					follower = follower->FollowingMe;
				}
			}
		}

		if (path != NULL) {
			LastPathingCell = PositionCell;
			return(true);
		}

		PathDelay = Rule->PathDelay * TICKS_PER_MINUTE;
	}

	/*
	**	If a basic path couldn't be determined, abort once retries are spent (or a harvester
	**	can immediately switch refineries); otherwise leave the order intact for PathDelay retry.
	*/
	Cell mycell = PositionCoord;
	maxdist = std::max(abs(mycell.X - cell.X), abs(mycell.Y - cell.Y));
	bool const under_bridge_mismatch = (!IsOnBridge && Map[cell].IsUnderBridge && (!Map[cell].Is_Overlay_Elevated_Rail() || TClass->IsTrain));
	bool const harvester_reroute = (RTTI == RTTI_UNIT)
		&& (maxdist > 1 || under_bridge_mismatch)
		&& static_cast<UnitClass const *>(this)->Can_Handle_Harvester_No_Route();
	if (MoveRecovery::Should_Preserve_Order_On_Path_Failure(TryTryAgain, Is_In_Same_Zone(cell), harvester_reroute)) {
		return(false);
	}

	Stop_Driver();

	if (maxdist > 1 || under_bridge_mismatch) {
		if (Team != NULL) {
			Locomotion->Lock();
			Team->Remove(this);
			Locomotion->Unlock();
		}

		Assign_Destination(NULL);
		Assign_Target(NULL);

		if (RTTI == RTTI_UNIT && static_cast<UnitClass *>(this)->Harvester_No_Route(cell)) {
			return(false);
		}

		if (!House->Is_Human_Player()) {
			Assign_Mission(MISSION_GUARD_AREA);
			if (Session.Type != GAME_NORMAL) {
				Cell where = House->Where_To_Go(this);
				if (where != CELL_NONE) {
					TryTryAgain = PATH_RETRY;
					Assign_Destination(&Map[where]);
				}
			}
		} else {
			Assign_Mission(MISSION_GUARD);
		}
	}

	return(false);
}

/// <summary>
/// Removes completed steps from the front of the active movement path.
/// </summary>
void FootClass::Advance_Path(int count)
{
	if (count <= 0) {
		return;
	}

	int const advance = std::min(count, ARRAY_SIZE(Path));
	std::memmove(Path, Path + advance, (ARRAY_SIZE(Path) - advance) * sizeof(Path[0]));
	std::fill(std::end(Path) - advance, std::end(Path), FACING_NONE);
}



/***********************************************************************************************
 * FootClass::Mission_Move -- AI process for moving a vehicle to its destination.              *
 *                                                                                             *
 *    This simple AI script handles moving the vehicle to its desired destination. Since       *
 *    simple movement is handled directly by the engine, this routine merely waits until       *
 *    the unit has reached its destination, and then causes the unit to enter idle mode.       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the delay before calling this routine again.                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *   10/02/1996 JLB : Player controlled or human owned units don't scan for targets.           *
 *=============================================================================================*/
int FootClass::Do_MISSION_MOVE(void)
{
	if (NavCom == NULL && !Locomotion->Is_Moving() && MissionQueue == MISSION_NONE) {
		Enter_Idle_Mode();
		return(1);
	}

	bool const is_suicide = (Team != NULL && Team->Class->IsSuicide);
	if (TarCom == NULL && ((!House->Is_Human_Player() && !is_suicide) || OpportunityFire::Allows_Scan(TClass->IsOpportunityFire, TarCom != NULL, TClass->IsCanPassiveAcquire, is_suicide))) {
		Target_Something_Nearby(Get_Coord(), THREAT_RANGE);
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/// <summary>
/// Handles the patrol mission state machine. The unit scans for threats while
/// traveling, breaks off to engage any threat it can reach, then returns to
/// its patrol point or resumes its archived travel destination.
/// </summary>
/// <returns>The delay in game frames before this mission should be processed again.</returns>
int FootClass::Do_MISSION_PATROL(void)
{
	int trange = Threat_Range(2);
	IsOnPatrol = true;
	int dist = (trange / CELL_LEPTON_W) + 6;

	enum {
		PATROL_FIND_TARGET,		/// scan for a target and take up the patrol
		PATROL_ENGAGE_TARGET,	/// fighting the target; approach until it is gone
		PATROL_RETURN,			/// heading back; re-scan from the patrol cell
		PATROL_RESET			/// wait until moving again before scanning anew
	};

	switch (Status) {

		case PATROL_RESET:
			if (NavCom != NULL) {
				Status = PATROL_FIND_TARGET;
				return(1);
			}
			break;

		case PATROL_FIND_TARGET: {
			// VehicleFireOnMove: on its route the vehicle only fights what is in range; the area is cleared on arrival.
			if (Fires_On_Route() && (NavCom != NULL || Locomotion->Is_Moving())) {
				Target_Something_Nearby(Get_Coord(), THREAT_RANGE);
				return(ROUTE_FIRE_SCAN_DELAY);
			}

			AbstractClass * target = TClass->IsCanPassiveAcquire ? Greatest_Threat(THREAT_AREA, Get_Coord(), false) : NULL;
			ObjectClass * optr = (target != NULL) ? target->As_ObjectClass() : NULL;
			int primary = What_Weapon_Should_I_Use(optr);

			if (optr != NULL && (In_Range(optr, primary) || Search.Test_Cell_Walk(Cell(Destination_Coord()), Cell(optr->Destination_Coord()), this, Is_Moving_Onto_Bridge(), optr->Is_Moving_Onto_Bridge(), MZONE_NONE) < dist)) {

				/*
				 * Take up patrol at the cell the target occupies. If that cell is
				 * tucked under a bridge and this unit isn't crossing onto the
				 * bridge, find a nearby clear cell instead.
				 */
				PatrolCell = Get_Target_Cell_Ptr();
				if (Foot_Targets_Bridge(this, *PatrolCell) && !Is_Moving_Onto_Bridge()) {
					Cell cell = Map.Nearby_Location(PatrolCell->CellID, TClass->Speed, Map.Get_Cell_Zone(PatrolCell->CellID, TClass->MZone, false), TClass->MZone, false, Point2D(1,1), false, true, false, false);
					if (cell != CELL_NONE) {
						PatrolCell = &Map[cell];
					} else {
						PatrolCell = NULL;
						return(60);
					}
				}

				/*
				 * Remember where to resume travel once the threat is dealt with.
				 */
				if (ArchiveTarget == NULL) {
					if (RouteQueue.Count() > 0) {
						ArchiveTarget = RouteQueue[RouteQueue.Count()-1];
					} else if (NavCom != NULL) {
						ArchiveTarget = NavCom;
					} else {
						ArchiveTarget = PatrolCell;
					}
				}

				Assign_Destination(NULL);
				Assign_Target(target);
				Status = PATROL_ENGAGE_TARGET;

			} else if (NavCom != NULL && (Is_Immobilized() || (Locomotion != NULL && !Locomotion->Is_Powered()))) {
				return(1);
			} else if (NavCom == NULL || !Locomotion->Is_Moving()) {
				Enter_Idle_Mode();
				Status = PATROL_RESET;

				/*
				**	PatrolGuardsOnArrival: a player's patrol with nowhere left to go stands guard
				**	where it arrived, as a finished move does, instead of waiting passive until it is
				**	shot at. A unit only held up on its way still has its NavCom and keeps patrolling.
				**	An order still waiting in the mission queue (attack, deploy, hold ground) has
				**	already cleared the NavCom and must not be replaced.
				*/
				if (Rule->PatrolGuardsOnArrival && NavCom == NULL && RouteQueue.Count() == 0 && Team == NULL
					&& MissionQueue == MISSION_NONE && RTTI != RTTI_AIRCRAFT && House->Is_Human_Player()) {
					Assign_Mission(MISSION_GUARD);
				}
				return(1);
			}
			break;
		}

		case PATROL_ENGAGE_TARGET: {
			ObjectClass * optr = TarCom->As_ObjectClass();
			int primary = What_Weapon_Should_I_Use(optr);

			/*
			 * Engineers shouldn't try to recapture an allied building that is
			 * still healthy enough.
			 */
			if (Is_Renovator() && optr != NULL && optr->RTTI == RTTI_BUILDING && House->Is_Ally(((TechnoClass *)optr)->House) && optr->HealthRatio > Rule->ConditionRed) {
				Assign_Target(NULL);
			} else if (optr != NULL && (In_Range(optr, primary) || Search.Test_Cell_Walk(PatrolCell->CellID, Cell(optr->Destination_Coord()), this, Foot_Targets_Bridge(this, *PatrolCell), optr->Is_Moving_Onto_Bridge(), MZONE_NONE) < dist)) {
				Approach_Target();
				if (TarCom != NULL) {
					break;
				}
				Assign_Destination(ArchiveTarget);
				ArchiveTarget = NULL;
				PatrolCell = NULL;
				Status = PATROL_FIND_TARGET;
				return(45);
			}

			/*
			 * The target is gone or out of reach. Scan for another threat from
			 * the patrol cell before giving up the engagement.
			 */
			if (TarCom == NULL && TClass->IsCanPassiveAcquire) {
				AbstractClass * target = Greatest_Threat(THREAT_AREA, PatrolCell->Center_Coord(), false);
				ObjectClass * scanptr = target->As_ObjectClass();
				int scanweapon = What_Weapon_Should_I_Use(scanptr);
				if (scanptr != NULL && (In_Range(scanptr, scanweapon) || Search.Test_Cell_Walk(PatrolCell->CellID, Cell(scanptr->Destination_Coord()), this, Foot_Targets_Bridge(this, *PatrolCell), scanptr->Is_Moving_Onto_Bridge(), MZONE_NONE) < dist)) {
					Assign_Target(target);
					Assign_Destination(NULL);
					return(1);
				}
			}

			/*
			 * Head for whichever is closer; the patrol cell or the archived
			 * travel destination.
			 */
			Status = PATROL_RETURN;
			Assign_Target(NULL);
			if (ArchiveTarget != NULL) {
				CellClass * tcell = Get_Target_Cell_Ptr();
				bool onbridge = Is_Moving_Onto_Bridge();
				CellClass * acell = &Map[ArchiveTarget->Center_Coord()];
				int patrolwalk = Search.Test_Cell_Walk(tcell->CellID, PatrolCell->CellID, this, onbridge, Foot_Targets_Bridge(this, *PatrolCell), MZONE_NONE);
				if (patrolwalk < Search.Test_Cell_Walk(tcell->CellID, acell->CellID, this, onbridge, Foot_Targets_Bridge(this, *acell), MZONE_NONE)) {
					Assign_Destination(PatrolCell);
				} else {
					Assign_Destination(ArchiveTarget);
				}
				return(1);
			}
			Status = PATROL_FIND_TARGET;
			Enter_Idle_Mode();
			Status = PATROL_RESET;
			return(1);
		}

		case PATROL_RETURN: {
			AbstractClass * target = TClass->IsCanPassiveAcquire ? Greatest_Threat(THREAT_AREA, PatrolCell->Center_Coord(), false) : NULL;
			ObjectClass * optr = target->As_ObjectClass();
			int primary = What_Weapon_Should_I_Use(optr);

			if (optr != NULL && (In_Range(optr, primary) || Search.Test_Cell_Walk(PatrolCell->CellID, Cell(optr->Destination_Coord()), this, Foot_Targets_Bridge(this, *PatrolCell), optr->Is_Moving_Onto_Bridge(), MZONE_NONE) < dist)) {
				Assign_Target(target);
				Assign_Destination(NULL);
				Status = PATROL_ENGAGE_TARGET;
				break;
			}

			if (NavCom == NULL) {
				Assign_Target(NULL);
				if (ArchiveTarget != NULL) {
					Assign_Destination(ArchiveTarget);
					ArchiveTarget = NULL;
					Status = PATROL_FIND_TARGET;
					PatrolCell = NULL;
				} else {
					Status = PATROL_FIND_TARGET;
					Enter_Idle_Mode();
					Status = PATROL_RESET;
					return(1);
				}
			}
			break;
		}

		default:
			break;
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/***********************************************************************************************
 * FootClass::Mission_Capture -- Handles the capture mission.                                  *
 *                                                                                             *
 *    Capture missions are nearly the same as normal movement missions. The only difference    *
 *    is that the final destination is handled in a special way so that it is not marked as    *
 *    impassable. This allows the object (usually infantry) the ability to walk onto the       *
 *    object and thus capture it.                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game ticks to delay before calling this routine.        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int FootClass::Do_MISSION_CAPTURE(void)
{
	InfantryClass * inf = dynamic_cast<InfantryClass *>(this);

	/*
	**	If there is a valid TarCom but the NavCom isn't set, then set the NavCom accordingly.
	*/
	if (Is_Target_Building(TarCom) && NavCom == NULL && (Is_Renovator() || (inf != NULL && (inf->Class->IsBomber || inf->Has_Ability(ABILITY_C4))))) {
		Assign_Destination(TarCom);
	}

	if (Mission == MISSION_SABOTAGE) {
		BuildingClass * building = dynamic_cast<BuildingClass *>(NavCom);
		if (building != NULL && !building->Class->IsRepairable) {
			Assign_Target(NULL);
			Assign_Destination(NULL);
			Enter_Idle_Mode();
			return(1);
		}
	}

	if (NavCom == NULL /*&& !In_Radio_Contact()*/) {
		Enter_Idle_Mode();
		if (Map[Center_Coord()].Cell_Building()) {
			Scatter(COORD_NONE, true);
		}
	}

	if (TarCom == NULL && !House->Is_Human_Player()) {
		Assign_Target(NULL);
		Assign_Destination(NULL);
		Assign_Mission(MISSION_HUNT);
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/***********************************************************************************************
 * FootClass::Mission_Attack -- AI for heading towards and firing upon target.                 *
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
int FootClass::Do_MISSION_ATTACK(void)
{
	if (TarCom != NULL) {
		Approach_Target();
	} else {
		Enter_Idle_Mode();
	}
	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/***********************************************************************************************
 * FootClass::Mission_Guard -- Handles the AI for guarding in place.                           *
 *                                                                                             *
 *    Units that are performing stationary guard duty use this AI process. They will sit       *
 *    still and target any enemies that get within range.                                      *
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
bool FootClass::Recently_Unreachable(AbstractClass const * target) const
{
	if (target == NULL || target != UnreachableTarget || Frame - UnreachableFrame >= UNREACHABLE_FRAMES || Rule->ApproachGiveUpFrames <= 0) {
		return(false);
	}
	AbstractClass * object = const_cast<AbstractClass *>(target);
	return(!In_Range(object, What_Weapon_Should_I_Use(object)));
}


// Answering fire overrides the sticky mission with an attack and keeps sticky as the suspended mission
// (TechnoClass::Take_Damage); the unit holds its place in both (Definitive rules, like hold ground).
bool FootClass::On_Sticky_Post(void) const
{
	if (House == NULL || !House->Is_Human_Player() || RTTI == RTTI_AIRCRAFT || !RuleGate::Player_Answers_Fire()) {
		return(false);
	}
	return(CurrentMission == MISSION_STICKY || (CurrentMission == MISSION_ATTACK && SuspendedMission == MISSION_STICKY));
}


bool FootClass::Can_Reverse(void) const
{
	if (!Rule->ReverseMove || RTTI != RTTI_UNIT || !IsActive || IsInLimbo || Strength <= 0 || House == NULL || !House->Is_Human_Player()) {
		return(false);
	}
	UnitClass const * unit = (UnitClass const *)this;
	UnitTypeClass const * type = unit->Class;
	if (!type->IsReverse || type->IsToHarvest || type->IsToVeinHarvest || type->IsTrain || unit->IsFollowing
		|| type->IsSmallVisceroid || type->IsLargeVisceroid || type->IsJellyfish) {
		return(false);
	}

	// A healing weapon (Mobile Repair Vehicle) is not armed; a zero-damage one is (the Cyborg Reaper's submunitions deal its damage).
	if (!Is_Weapon_Equipped() || Combat_Damage() < 0) {
		return(false);
	}
	if (IsTethered || IsSinking || IsFalling || IsDeploying || CurrentTube >= 0 || Locomotion == NULL) {
		return(false);
	}

	// Only the unit's own Drive or Mech locomotor reverses, not one riding on it (drop pod, factory exit, tunnel).
	IPiggybackPtr piggy(Locomotion);
	if (piggy != NULL && piggy->Is_Piggybacking()) {
		return(false);
	}
	IPersistPtr persist(Locomotion);
	CLSID locoid;
	if (persist == NULL || FAILED(persist->GetClassID(&locoid))) {
		return(false);
	}
	return(locoid == CLSID_DriveLocomotion || locoid == CLSID_MechLocomotion || locoid == CLSID_WheeledLocomotion);
}


bool FootClass::Is_Reversing(void) const
{
	if (ReverseCell == NULL || NavCom != ReverseCell) {
		return(false);
	}
	if (CurrentMission != MISSION_MOVE && MissionQueue != MISSION_MOVE) {
		return(false);
	}
	return(Can_Reverse());
}


bool FootClass::Decide_Reverse_Step(void)
{
	if (!Is_Reversing()) {
		return(false);
	}

	// A tube sets the hull to its own direction at the far end, so the order ends before one.
	for (int index = 0; index < ARRAY_SIZE(Path) && Path[index] != FACING_NONE; index++) {
		if (Path[index] == FACING_COUNT) {
			ReverseCell = NULL;
			return(false);
		}
	}
	return(true);
}


bool FootClass::Can_Back_Out(void) const
{
	if (!Rule->VehiclesBackOut || !RuleGate::Vehicles_Back_Out() || RTTI != RTTI_UNIT || !IsActive || IsInLimbo || Strength <= 0) {
		return(false);
	}

	// Only a machine on tracks or wheels: a walker drawn from sprites (the Cyborg Reaper) and the beasts turn on their legs.
	UnitClass const * unit = (UnitClass const *)this;
	UnitTypeClass const * type = unit->Class;
	if (!type->IsVoxel || !type->IsReverse || type->IsNonVehicle || type->IsTrain || unit->IsFollowing
		|| type->IsSmallVisceroid || type->IsLargeVisceroid || type->IsJellyfish) {
		return(false);
	}
	if (IsTethered || IsSinking || IsFalling || IsDeploying || CurrentTube >= 0) {
		return(false);
	}
	int const id = Fetch_ID();
	return(!RoadTraffic::Is_Managed_Unit(id) || RoadTraffic::Allow_Turnaround(id));
}


/*
 * The friend this vehicle drives up behind: the first one that is in the cell it makes for, or in the next two of its route, and does not come
 * toward it. ahead is how fast that one gets away, leptons a tick.
 */
FootClass const * FootClass::Friend_Ahead(Coord const & head, FacingType const * route, int & ahead) const
{
	ahead = 0;
	if (!Rule->VehiclesKeepDistance || !RuleGate::Vehicles_Keep_Distance() || RTTI != RTTI_UNIT || head == COORD_NONE
		|| TClass->IsTrain || IsTethered || IsCrushing || IsSinking || CurrentTube >= 0) {
		return(NULL);
	}

	Cell cell = head.As_Cell();
	FootClass const * other = NULL;
	for (int along = 0; other == NULL; along++) {
		if (!Map.In_Local_Radar(cell)) {
			return(NULL);
		}
		for (bool deck : { IsOnBridge != 0, IsOnBridge == 0 }) {
			FootClass const * const unit = Map[cell].Cell_Unit(deck);
			if (unit != NULL && unit != this && abs(unit->PositionCoord.Z - PositionCoord.Z) < 2 * LEVEL_LEPTON_H) {
				other = unit;
				break;
			}
		}
		if (other == NULL) {
			if (along == 2 || !BackOut::Is_Step(route[along])) {
				return(NULL);
			}
			cell = Adjacent_Cell(cell, route[along]);
		}
	}
	if (!other->IsActive || other->IsInLimbo || other->IsSinking || !House->Is_Ally(other)) {
		return(NULL);
	}
	if (!other->Locomotion->Is_Moving_Now()) {
		if (RoadTraffic::Is_Managed_Unit(Fetch_ID())) {
			int const diff = abs(static_cast<int>(static_cast<signed char>(PrimaryFacing.Current().As_Dir256() - other->PrimaryFacing.Current().As_Dir256())));
			if (diff > 64) {
				return(NULL);
			}
		}
		return((other->NavCom != NULL) ? other : NULL);
	}

	Coord const at = other->PositionCoord;
	Coord const to = other->Locomotion->Head_To_Coord();
	double const x = at.X - PositionCoord.X;
	double const y = at.Y - PositionCoord.Y;
	double const dx = to.X - at.X;
	double const dy = to.Y - at.Y;
	double const size = std::sqrt((x * x + y * y) * (dx * dx + dy * dy));
	if (size >= 1.0) {
		double const away = (x * dx + y * dy) / size;
		if (away < 0.0) {
			return(NULL);
		}
		ILocomotion const * const drive = other->Locomotion.GetInterfacePtr();
		int its = 0;
		if (MechLocomotionClass const * const mech = dynamic_cast<MechLocomotionClass const *>(drive)) {
			its = mech->Step_Speed();
		} else if (HoverLocomotionClass const * const hover = dynamic_cast<HoverLocomotionClass const *>(drive)) {
			its = std::max(0, hover->Step_Speed() - 1);	// Its steps are rounded down to whole leptons.
		} else {
			its = const_cast<FootClass *>(other)->Current_Speed();
		}
		ahead = static_cast<int>(its * away);
	}
	return(other);
}


// route is what follows on the step to head.
int FootClass::Speed_Behind(Coord const & head, FacingType const * route, int before, int speed) const
{
	int ahead = 0;
	FootClass const * const other = (speed > 1) ? Friend_Ahead(head, route, ahead) : NULL;
	if (other == NULL) {
		return(speed);
	}
	double const x = other->PositionCoord.X - PositionCoord.X;
	double const y = other->PositionCoord.Y - PositionCoord.Y;
	Cell const from = PositionCoord.As_Cell();
	Cell const to = head.As_Cell();
	bool const slant = (from != to) ? (from.X != to.X && from.Y != to.Y) : (PrimaryFacing.Current().As_Dir8() & 1) != 0;
	return(KeepDistance::Brake(before, speed, KeepDistance::Allowed(static_cast<int>(std::sqrt(x * x + y * y)), slant ? 362 : CELL_LEPTON, ahead)));
}


// Before its next step: a faster vehicle that has room beside it asks the pathfinder for a way round the one it drives behind.
void FootClass::Look_For_A_Way_Past(Coord const & goal)
{
	if (RTTI == RTTI_UNIT && RoadTraffic::Is_Managed_Unit(Fetch_ID())) {
		return;
	}
	// Once it waits for a cell to come free, the ways out of a blockage need the same delay. A failed search without tries left ends the order.
	if (PathDelay != 0 || TryTryAgain <= 0 || IsToPathAroundBlockage || goal == COORD_NONE || IsReverseDriving || Is_Reversing() || !BackOut::Is_Step(Path[0]) || !BackOut::Is_Step(Path[1])) {
		return;
	}
	Cell const here = Get_Cell();
	int ahead = 0;
	FootClass const * const other = Friend_Ahead(Adjacent_Cell(here, Path[0]).As_Coord(), Path + 1, ahead);
	if (other == NULL || !other->Locomotion->Is_Moving_Now() || !KeepDistance::Is_Faster(Get_Max_Speed(), other->Get_Max_Speed())) {
		return;
	}
	bool room = false;
	for (int side : { 1, FACING_COUNT - 1 }) {
		FacingType const step = static_cast<FacingType>((Path[0] + side) % FACING_COUNT);
		Cell const beside = Adjacent_Cell(here, step);
		room = room || (Map.In_Local_Radar(beside) && Can_Enter_Cell(&Map[beside], step, Get_Cell_Height(), Get_Cell_Ptr()) == MOVE_OK);
	}
	if (!room) {
		return;
	}
	FacingType route[ARRAY_SIZE(Path)];
	std::copy(std::begin(Path), std::end(Path), route);
	bool const found = Basic_Path(goal.As_Cell(), 0, AStarClass::AVOIDANCE_SOFT);
	if (!found && IsActive && NavCom != NULL && Path[0] == FACING_NONE) {
		std::copy(route, route + ARRAY_SIZE(Path), Path);
	}
	PathDelay = Rule->PathDelay * TICKS_PER_MINUTE;
}


bool FootClass::Backs_To_Its_Goal(void) const
{
	if (!IsReverseDriving || !Can_Back_Out()) {
		return(false);
	}
	int const length = BackOut::Length(Path, ARRAY_SIZE(Path));
	return(length == 0 || (BackOut::Swing_At(Path, length) < 0 && BackOut::Backs_On(Travel_Facing().As_Dir8(), Path, ARRAY_SIZE(Path))));
}


DirType FootClass::Travel_Facing(void) const
{
	DirType facing = PrimaryFacing.Current();

	// An order that arrives during a forward track or step takes effect at the next one; until then the unit still goes where its hull points.
	if (IsReverseDriving || (Is_Reversing() && (PrimaryFacing.Is_Rotating() || !Locomotion->Is_Moving_Now()))) {
		facing = DirType(ReverseMove::Flip(facing.Facing));
	}
	return(facing);
}


bool FootClass::Fixed_Gun_Bears(Coord const & coord, bool range_scan) const
{
	if (RTTI != RTTI_UNIT) {
		return(true);
	}
	UnitTypeClass const * type = ((UnitClass const *)this)->Class;
	if (type->IsTurretEquipped && !type->IsLockTurret) {
		if (type->TurretArc > 0 && range_scan && Fires_On_Route()) {
			DirType const toward = ::Direction(Center_Coord(), coord);
			return(ReverseMove::In_Arc(PrimaryFacing.Current().Facing, toward.Facing, ReverseMove::Arc_From_Degrees(type->TurretArc)));
		}
		return(true);
	}
	if (!Is_Reversing() && !(range_scan && Fires_On_Route())) {
		return(true);
	}
	DirType const toward = ::Direction(Center_Coord(), coord);
	int const arc = std::max(ReverseMove::Arc_From_Degrees(type->TurretArc), ReverseMove::Arc_From_Degrees(Rule->ReverseFireArc));
	return(ReverseMove::In_Arc(PrimaryFacing.Current().Facing, toward.Facing, arc));
}


bool FootClass::Fires_On_Route(void) const
{
	if (!Rule->VehicleFireOnMove || RTTI != RTTI_UNIT || !House->Is_Human_Player() || MissionQueue == MISSION_ATTACK) {
		return(false);
	}

	// Patrol status 0 is the attack-move driving its route; the others engage or return.
	if (Mission != MISSION_MOVE && Mission != MISSION_QMOVE && (Mission != MISSION_PATROL || Status != 0)) {
		return(false);
	}
	return(((UnitClass const *)this)->Can_Acquire_While_Moving());
}


void FootClass::Restart_Approach(void)
{
	ApproachTarget = nullptr;
	ApproachUnreachableFrame = -1;
}


bool FootClass::Is_Escort_Healer(void) const
{
	return((RTTI == RTTI_INFANTRY || RTTI == RTTI_UNIT) && Combat_Damage() < 0);
}


bool FootClass::Can_Treat(TechnoClass const * object) const
{
	if (!Can_Heal_Target(object)) {
		return(false);
	}
	if (object->In_Air()) {
		WeaponTypeClass const * weapon = PrimaryWeapon;
		if (weapon == NULL || weapon->Bullet == NULL || !weapon->Bullet->IsAntiAircraft) {
			return(false);
		}
	}
	return(true);
}


namespace
{
	HealerTriage::Patient Build_Escort_Patient(FootClass const * healer, FootClass const * candidate)
	{
		HealerTriage::Patient p;
		p.Strength = candidate->Strength;
		p.MaxStrength = std::max(1, (int)candidate->TClass->MaxStrength);
		p.DistanceLeptons = healer->Distance(candidate);
		p.WeaponRangeLeptons = std::max(healer->Weapon_Range(0), healer->Weapon_Range(1));
		p.Cost = candidate->TClass->Raw_Cost();
		p.VeteranRank = candidate->Veterancy.Is_Elite() ? 2 : (candidate->Veterancy.Is_Veteran() ? 1 : 0);
		p.IsConditionRed = candidate->HealthRatio <= Rule->ConditionRed;
		p.IsConditionYellow = candidate->HealthRatio <= Rule->ConditionYellow;
		p.Engaged = candidate->TarCom != NULL;
		if (!healer->Is_Tiberium_Friendly()) {
			CellClass const & cell = Map[candidate->Center_Coord()];
			p.OnDamagingHazard = cell.Tiberium_Type_Here() != TIBERIUM_NONE;
		}
		return(p);
	}
}


/// <summary>
/// One pass of a healer escorting the cohort it was ordered in with (EscortGroupFrame).
/// Triages wounded cohort members and nearby allies with emergency ConditionRed preemption,
/// otherwise holds a post ESCORT_BACK_CELLS behind the cohort opposite the threat centroid
/// (or trailing behind the march destination while advancing).
/// </summary>
/// <returns>Delay to the next pass, or 0 once no member is left or the cohort is idle and whole.</returns>
int FootClass::Escort_Group_AI(void)
{
	std::vector<HealerTriage::MemberSample> samples;
	bool engaged = false;
	FootClass * best_patient = NULL;
	HealerTriage::Patient best_info;
	int best_score = 0;
	FootClass * current_patient = NULL;
	HealerTriage::Patient current_info;
	int current_score = 0;
	int const reach = ESCORT_REACH_CELLS * CELL_LEPTON;

	for (int index = 0; index < Feet.Count(); index++) {
		FootClass * foot = Feet[index];
		if (foot == this || foot->House != House || foot->RTTI == RTTI_AIRCRAFT) {
			continue;
		}
		if (!foot->IsActive || foot->IsInLimbo || foot->Strength <= 0) {
			continue;
		}

		bool const in_cohort = (foot->EscortCohort == EscortGroupFrame || foot->AttackOrderFrame == EscortGroupFrame);
		if (in_cohort) {
			Coord const center = foot->Center_Coord();
			HealerTriage::MemberSample sample;
			sample.Position = {center.X, center.Y};
			if (foot->TarCom != NULL) {
				Coord const tcoord = foot->TarCom->Center_Coord();
				sample.HasThreat = true;
				sample.Threat = {tcoord.X, tcoord.Y};
				engaged = true;
			}
			if (foot->NavCom != NULL) {
				Coord const ncoord = foot->NavCom->Center_Coord();
				sample.HasHeading = true;
				sample.Heading = {ncoord.X, ncoord.Y};
				engaged = true;
			}
			samples.push_back(sample);
		}

		if ((in_cohort || Distance(foot) <= reach) && Can_Treat(foot) && foot->HealthRatio < Rule->ConditionGreen && !Recently_Unreachable(foot)) {
			HealerTriage::Patient const info = Build_Escort_Patient(this, foot);
			if (info.DistanceLeptons <= reach || foot == TarCom) {
				int const score = HealerTriage::Patient_Score(info);
				if (foot == TarCom) {
					current_patient = foot;
					current_info = info;
					current_score = score;
				}
				if (best_patient == NULL || score > best_score) {
					best_patient = foot;
					best_info = info;
					best_score = score;
				}
			}
		}
	}

	if (samples.empty()) {
		return(0);
	}

	int const delay = std::max(1, Current_Mission_Control().Normal_Delay());
	FootClass * chosen = best_patient;
	if (current_patient != NULL) {
		bool const preempt = (best_patient != NULL && best_patient != current_patient
			&& HealerTriage::Should_Preempt(current_info, current_score, best_info, best_score));
		if (!preempt) {
			chosen = current_patient;
		}
	}

	if (chosen != NULL) {
		if (EscortPost != Cell(0, 0) && NavCom == &Map[EscortPost]) {
			Assign_Destination(NULL);
		}
		if (TarCom != chosen) {
			Assign_Target(chosen);
		}
		if (In_Range(chosen, What_Weapon_Should_I_Use(chosen)) && HeightAGL >= 0 && !TClass->IsSubterranean) {
			if (NavCom != NULL) {
				Assign_Destination(NULL);
			}
		} else {
			Approach_Target();
		}
		return(delay);
	}

	if (TarCom != NULL) {
		Assign_Target(NULL);
	}
	if (!engaged) {
		return(0);
	}

	Coord const my_coord = Center_Coord();
	HealerTriage::Point const post_pt = HealerTriage::Compute_Escort_Post(
		{my_coord.X, my_coord.Y},
		samples.data(),
		(int)samples.size(),
		ESCORT_BACK_CELLS * CELL_LEPTON);
	Coord post(post_pt.X, post_pt.Y, 0);

	Cell want = post.As_Cell();
	if (!Map.In_Radar(want)) {
		want = Coord(samples[0].Position.X, samples[0].Position.Y, 0).As_Cell();
	}
	Cell const here = PositionCoord.As_Cell();
	if (EscortPost == Cell(0, 0) || ::Distance(EscortPost, want) > ESCORT_REPOST_CELLS) {
		int const zone = Map.Get_Cell_Zone(here, TClass->MZone, IsOnBridge);
		Cell const nearby = Map.Nearby_Location(want, TClass->Speed, zone, TClass->MZone);
		EscortPost = (nearby != CELL_NONE) ? nearby : here;
	}

	CellClass * postcell = &Map[EscortPost];
	ArchiveTarget = postcell;
	if (NavCom != postcell) {
		Assign_Destination(::Distance(here, EscortPost) > 1 ? postcell : NULL);
	}
	return(delay);
}


int FootClass::Escort_Leader_AI(FootClass * leader)
{
	if (leader == NULL || leader == this || !leader->IsActive || leader->IsInLimbo || leader->Strength <= 0
		|| !House->Is_Ally(leader->House) || leader->RTTI == RTTI_AIRCRAFT) {
		return(0);
	}

	int const reach = ESCORT_REACH_CELLS * CELL_LEPTON;
	std::vector<HealerTriage::MemberSample> samples;
	Coord const lcoord = leader->Center_Coord();
	HealerTriage::MemberSample lead_sample;
	lead_sample.Position = {lcoord.X, lcoord.Y};
	if (leader->TarCom != NULL) {
		Coord const tcoord = leader->TarCom->Center_Coord();
		lead_sample.HasThreat = true;
		lead_sample.Threat = {tcoord.X, tcoord.Y};
	}
	if (leader->NavCom != NULL) {
		Coord const ncoord = leader->NavCom->Center_Coord();
		lead_sample.HasHeading = true;
		lead_sample.Heading = {ncoord.X, ncoord.Y};
	}
	samples.push_back(lead_sample);

	FootClass * best_patient = NULL;
	HealerTriage::Patient best_info;
	int best_score = 0;
	FootClass * current_patient = NULL;
	HealerTriage::Patient current_info;
	int current_score = 0;

	for (int index = 0; index < Feet.Count(); index++) {
		FootClass * foot = Feet[index];
		if (foot == this || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0 || !House->Is_Ally(foot->House)) {
			continue;
		}
		if (foot != leader && leader->Distance(foot) > reach && Distance(foot) > reach) {
			continue;
		}
		if (foot != leader && foot->TarCom != NULL && foot->RTTI != RTTI_AIRCRAFT) {
			Coord const fcoord = foot->Center_Coord();
			Coord const tcoord = foot->TarCom->Center_Coord();
			HealerTriage::MemberSample ally_sample;
			ally_sample.Position = {fcoord.X, fcoord.Y};
			ally_sample.HasThreat = true;
			ally_sample.Threat = {tcoord.X, tcoord.Y};
			samples.push_back(ally_sample);
		}
		if (Can_Treat(foot) && foot->HealthRatio < Rule->ConditionGreen && !Recently_Unreachable(foot)) {
			HealerTriage::Patient const info = Build_Escort_Patient(this, foot);
			int const score = HealerTriage::Patient_Score(info);
			if (foot == TarCom) {
				current_patient = foot;
				current_info = info;
				current_score = score;
			}
			if (best_patient == NULL || score > best_score) {
				best_patient = foot;
				best_info = info;
				best_score = score;
			}
		}
	}

	int const delay = std::max(1, Current_Mission_Control().Normal_Delay());
	FootClass * chosen = best_patient;
	if (current_patient != NULL) {
		bool const preempt = (best_patient != NULL && best_patient != current_patient
			&& HealerTriage::Should_Preempt(current_info, current_score, best_info, best_score));
		if (!preempt) {
			chosen = current_patient;
		}
	}

	if (chosen != NULL) {
		if (EscortPost != Cell(0, 0) && NavCom == &Map[EscortPost]) {
			Assign_Destination(NULL);
		}
		if (TarCom != chosen) {
			Assign_Target(chosen);
		}
		if (In_Range(chosen, What_Weapon_Should_I_Use(chosen)) && HeightAGL >= 0 && !TClass->IsSubterranean) {
			if (NavCom != NULL) {
				Assign_Destination(NULL);
			}
		} else {
			Approach_Target();
		}
		return(delay);
	}

	if (TarCom != NULL) {
		Assign_Target(NULL);
	}

	Coord const my_coord = Center_Coord();
	HealerTriage::Point const post_pt = HealerTriage::Compute_Escort_Post(
		{my_coord.X, my_coord.Y},
		samples.data(),
		(int)samples.size(),
		ESCORT_BACK_CELLS * CELL_LEPTON);
	Cell want = Coord(post_pt.X, post_pt.Y, 0).As_Cell();
	if (!Map.In_Radar(want)) {
		want = lcoord.As_Cell();
	}
	Cell const here = PositionCoord.As_Cell();
	if (EscortPost == Cell(0, 0) || ::Distance(EscortPost, want) > ESCORT_REPOST_CELLS) {
		int const zone = Map.Get_Cell_Zone(here, TClass->MZone, IsOnBridge);
		Cell const nearby = Map.Nearby_Location(want, TClass->Speed, zone, TClass->MZone);
		EscortPost = (nearby != CELL_NONE) ? nearby : here;
	}

	CellClass * postcell = &Map[EscortPost];
	if (NavCom != postcell) {
		Assign_Destination(::Distance(here, EscortPost) > 1 ? postcell : NULL);
	}
	return(delay);
}


bool FootClass::Can_Reach_Fire_Position(int weapon)
{
	if (TarCom == NULL || TarCom->In_Air()) {
		return(true);
	}
	WeaponTypeClass * wp = Get_Class_Weapon_Data(weapon)->Weapon;
	Cell here = Center_Coord().As_Cell();
	Cell tcell = TarCom->Center_Coord().As_Cell();
	if (wp == NULL || !Map.In_Local_Radar(here) || !Map.In_Local_Radar(tcell)) {
		return(true);
	}

	// Zones from 2 up are passable areas; anything lower means this unit's own cell is not zoned.
	MZoneType mzone = TClass->MZone;
	bool const water_only = Uses_Water_Surface_Only();
	bool const from_bridge = !water_only && IsOnBridge;
	int zone = Map.Get_Cell_Zone(here, mzone, from_bridge);
	if (zone < 2) {
		return(true);
	}
	auto reaches = [&](Cell const & cell, bool to_bridge) {
		if (to_bridge && water_only) {
			return(false);
		}
		return(Map.Get_Cell_Zone(cell, mzone, to_bridge) == zone || Cliff_Leap_Reaches(here, cell, from_bridge, to_bridge));
	};
	if (reaches(tcell, false) || (Foot_Targets_Bridge(this, Map[tcell]) && reaches(tcell, true))) {
		return(true);
	}

	int radius = Weapon_Range(weapon) / CELL_LEPTON + 1;
	if (TarCom->RTTI == RTTI_BUILDING) {
		BuildingTypeClass const * btype = ((BuildingClass *)TarCom)->Class;
		radius += std::max(btype->Width(), btype->Height());
	}
	radius = std::clamp(radius, 1, 32);

	for (int y = -radius; y <= radius; y++) {
		for (int x = -radius; x <= radius; x++) {
			Cell cell(tcell.X + x, tcell.Y + y);
			if (!Map.In_Local_Radar(cell)) continue;
			bool ground = reaches(cell, false);
			bool bridge = !ground && Foot_Targets_Bridge(this, Map[cell]) && reaches(cell, true);
			if (!ground && !bridge) continue;
			Coord coord(cell, 0);
			coord.Z = Map.Get_Height_GL(coord) + (bridge ? Map[cell].Bridge_Height_Leptons(coord) : 0);
			if (TClass->In_Range(coord, TarCom, wp)) {
				return(true);
			}
		}
	}
	return(false);
}


int FootClass::Do_MISSION_GUARD(void)
{
	if (RTTI == RTTI_INFANTRY && AIOpportunity::Infantry_Ability((InfantryClass *)this)) {
		return(1);
	}

	/*
	**	A guard holds its post. It takes the post where it stands when the guard order
	**	starts, may chase a target as far as its leash (its weapon's reach plus a few cells),
	**	and walks back to the post once the chase is over or the leash runs out.
	*/
	// GuardLeash (rules.h); King of the Hill needs the post for its hill holders in every ruleset.
	// An aggressive unit always keeps a post: it hunts what it sees and walks back to it afterwards.
	bool const aggressive = RTTI != RTTI_AIRCRAFT && !In_Air() && Stance::Hunts_In_Sight(Stance);
	bool const healer_guard = RTTI != RTTI_AIRCRAFT && !In_Air() && !Stance::Stays_Put(Stance) && Heal_Kind() != HealerTriage::KIND_NONE;
	bool const roams = TClass->HabitatTerms.IsLocked || (RTTI == RTTI_UNIT && static_cast<UnitClass const *>(this)->Class->IsJellyfish)
		|| (RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(this)->Class->IsDoggie && Team == NULL
			&& House != NULL && House == House_From_HousesType(HouseTypeClass::From_Name("Neutral")));
	if (!roams && RTTI != RTTI_AIRCRAFT && !In_Air() && (Rule->GuardLeash || GameModes::Is_Hill_Active() || aggressive || healer_guard)) {
		Cell here = PositionCoord.As_Cell();
		if (Status == 0 || GuardOrigin == Cell(0, 0)) {
			GuardOrigin = here;
			GuardChased = false;
			Status = 1;

			// A guard that settles on the King of the Hill hill holds it; a holder that a fight or
			// a push left off the hill takes its old post again and walks back to it.
			if (Team == NULL && Is_Weapon_Equipped() && GameModes::Is_On_Open_Hill(here)) {
				IsHoldingHill = true;
				HillPost = here;
			} else if (IsHoldingHill && Team == NULL && GameModes::Is_On_Open_Hill(HillPost)) {
				GuardOrigin = HillPost;
				GuardChased = true;
			} else {
				IsHoldingHill = false;
			}
		}

		// A computer can hand a unit its hill post while it is already guarding from somewhere else.
		if (IsHoldingHill && GuardOrigin != HillPost && GameModes::Is_On_Open_Hill(HillPost)) {
			GuardOrigin = HillPost;
		}

		int away = std::max(abs(here.X - GuardOrigin.X), abs(here.Y - GuardOrigin.Y));
		int reach = std::max(Weapon_Range(0), Weapon_Range(1)) / CELL_LEPTON;
		if (aggressive) {
			reach = std::max(reach, (int)TClass->SightRange);
		} else if (healer_guard) {
			reach = std::max(reach, Rule->HealerGuardRange);
		}
		int leash = std::max((int)GUARD_LEASH_CELLS, reach + 4);

		// A hill holder fights from the hill: a chase that would take it off is dropped.
		if (IsHoldingHill && TarCom != NULL && GameModes::Is_On_Open_Hill(HillPost)) {
			bool const on_hill = GameModes::Is_On_Open_Hill(here);
			bool const leaving = NavCom != NULL && NavCom != &Map[GuardOrigin] && !GameModes::Is_On_Open_Hill(NavCom->Center_Coord().As_Cell());
			if (!on_hill || leaving) {
				Assign_Target(NULL);
				Assign_Destination(&Map[GuardOrigin]);
				GuardChased = false;
				return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
			}
		}

		if (TarCom != NULL && NavCom != NULL && NavCom != &Map[GuardOrigin]) {
			GuardChased = true;
		}
		if (TarCom != NULL && away > leash) {
			Assign_Target(NULL);
			Assign_Destination(&Map[GuardOrigin]);
			GuardChased = false;
			return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
		}
		if (TarCom == NULL && GuardChased && NavCom == NULL && away > 1) {
			Assign_Destination(&Map[GuardOrigin]);
			GuardChased = false;
		}
	}

	bool renovator = Is_Renovator();
	if (renovator) {
		if (TarCom == NULL) {
			Random_Animate();
		}
	} else if (TarCom == NULL || RTTI != RTTI_AIRCRAFT || House->Is_Human_Player()) {
		// Walking back to the post, it only fires at what is in range, so it is not turned round at the leash.
		bool const returning = (aggressive || healer_guard) && GuardOrigin != Cell(0, 0) && NavCom != NULL && NavCom == &Map[GuardOrigin];
		if (!Target_Something_Nearby(PositionCoord, (aggressive && !returning) ? THREAT_AREA : THREAT_RANGE)) {
			Random_Animate();
		} else if ((aggressive || healer_guard) && !returning && TarCom != NULL) {
			int const guard_w = What_Weapon_Should_I_Use(TarCom);
			WeaponTypeClass const * const guard_wp = Get_Class_Weapon_Data(guard_w)->Weapon;
			bool const crane_repair = (RTTI == RTTI_UNIT && guard_wp != NULL)
				&& HealerSupport::Is_Crane_Repairer(true, static_cast<UnitClass const *>(this)->Class->IsTurretEquipped, Combat_Damage(guard_w) < 0, guard_wp->UseSparkParticles);
			if (!In_Range(TarCom, guard_w)) {
				Approach_Target();
				return(Current_Mission_Control().Normal_Delay());
			}
			if (healer_guard && HeightAGL >= 0 && !TClass->IsSubterranean) {
				if (NavCom == NULL && HealerSupport::Should_Close_For_Contact(crane_repair, Stance::Stays_Put(Stance) || On_Sticky_Post(), Distance(TarCom))) {
					Approach_Target();
				} else if (NavCom != NULL && NavCom != &Map[GuardOrigin]) {
					bool nav_contact_ok = false;
					if (crane_repair) {
						Cell const navcell = NavCom->Center_Coord().As_Cell();
						bool const water_only = Uses_Water_Surface_Only();
						bool const nav_bridge = !water_only && Map.In_Local_Radar(navcell) && Map[navcell].IsUnderBridge;
						int const nav_zone = Map.In_Local_Radar(navcell) ? Map.Get_Cell_Zone(navcell, TClass->MZone, nav_bridge) : -1;
						nav_contact_ok = Map.In_Local_Radar(navcell)
							&& ::Distance(NavCom->Center_Coord(), TarCom->Center_Coord()) <= HealerSupport::DIAGONAL_CONTACT_LEPTONS
							&& Map[navcell].Is_Clear_To_Move(TClass->Speed, false, false, nav_zone, TClass->MZone, -1, !water_only);
					}
					if (HealerSupport::Should_Abort_Path_At_Range(crane_repair, Distance(TarCom), nav_contact_ok)) {
						Assign_Destination(NULL);
					}
				}
			}
		}
	}

	int dtime = Current_Mission_Control().Normal_Delay();

	InfantryClass * inf = dynamic_cast<InfantryClass *>(this);
	if (inf != NULL) {

		/*
		**	If this is a bomber type infantry and the current target is a building, then go into
		**	sabotage mode if not already.
		*/
		if (!House->Is_Human_Player() && (inf->Class->IsBomber || inf->Has_Ability(ABILITY_C4)) && Mission != MISSION_SABOTAGE) {
			BuildingClass * building = dynamic_cast<BuildingClass *>(TarCom);
			if (building != NULL && building->Class->IsRepairable) {
				Assign_Mission(MISSION_SABOTAGE);
			}
		}
	}

	return((Arm != 0) ? (int)Arm : (dtime+Random_Pick(0, 2)));
}


/***********************************************************************************************
 * FootClass::Mission_Hunt -- Handles the default hunt order.                                  *
 *                                                                                             *
 *    This routine is the default hunt order for game objects. It handles searching for a      *
 *    nearby object and heading toward it. The act of targeting will cause it to attack        *
 *    the target it selects.                                                                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the game tick delay before calling this routine again.                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
int FootClass::Do_MISSION_HUNT(void)
{
	if (RTTI == RTTI_INFANTRY && AIOpportunity::Infantry_Ability((InfantryClass *)this)) {
		return(1);
	}

	if (!Target_Something_Nearby(PositionCoord, THREAT_NORMAL)) {
		/*
		**	A computer controlled hunter that has nothing it knows about to attack goes
		**	looking for something, rather than being told where the enemy is.
		*/
		Cell scoutcell;
		bool at_goal = false;
		bool const idle = NavCom == NULL && AIVision::Governs(House) && !Locomotion->Is_Moving();
		if (idle && AISearchControl::Runs(House) && AISearchControl::Follow_Goal(this, NULL, scoutcell, at_goal)) {
			// A new house's hunter heads for the search's goal (aisearchctl.h); once there, other ground.
			Assign_Destination(&Map[scoutcell]);
		} else if (idle && AIVision::Pick_Scout_Cell(this, scoutcell)) {
			Assign_Destination(&Map[scoutcell]);
		} else {
			Random_Animate();
		}
	} else {
		InfantryClass * infantry = RTTI == RTTI_INFANTRY ? (InfantryClass *)this : NULL;
		if (Is_Renovator() && (infantry == NULL || (!infantry->Class->IsBomber && !infantry->Has_Ability(ABILITY_C4)))) {
			Assign_Destination(TarCom);
			Assign_Mission(MISSION_CAPTURE);
			if (Ready_To_Commence()) {
				Commence();
			}
		} else {
			BuildingClass * building = dynamic_cast<BuildingClass *>(TarCom);
			if (infantry != NULL && (infantry->Class->IsBomber || infantry->Has_Ability(ABILITY_C4)) && building != NULL && building->Class->IsRepairable) {
				Assign_Destination(TarCom);
				Assign_Mission(MISSION_SABOTAGE);
				if (Ready_To_Commence()) {
					Commence();
				}
			} else if (infantry != NULL && infantry->Class->IsVehicleThief) {
				Assign_Destination(TarCom);
				Assign_Mission(MISSION_CAPTURE);
				if (Ready_To_Commence()) {
					Commence();
				}
			} else {
				Approach_Target();
			}
		}
	}
	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/***********************************************************************************************
 * FootClass::Stop_Driver -- This routine clears the driving state of the object.              *
 *                                                                                             *
 *    This is the counterpart routine to the Start_Driver function. It clears the driving      *
 *    status flags and destination coordinate record.                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was driving stopped?                                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *   12/12/1994 JLB : Greatly simplified.                                                      *
 *=============================================================================================*/
bool FootClass::Stop_Driver(void)
{
	Locomotion->Stop_Moving();
	return(false);
}


/***********************************************************************************************
 * FootClass::Start_Driver -- This starts the driver heading to the destination desired.       *
 *                                                                                             *
 *    Before a unit can move it must be started by this routine. This routine handles          *
 *    reserving the cell and setting the driving flag.                                         *
 *                                                                                             *
 * INPUT:   headto   -- The coordinate of the immediate drive destination. This is one cell    *
 *                      away from the unit's current location.                                 *
 *                                                                                             *
 * OUTPUT:  bool; Was driving initiated?                                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/17/1994 JLB : Created.                                                                 *
 *   12/12/1994 JLB : Uses simple spot index finder.                                           *
 *=============================================================================================*/
bool FootClass::Start_Driver(Coord & headto)
{
	Locomotion->Move_To(headto);
	return(Locomotion->Is_Moving() != 0);
}


/***********************************************************************************************
 * FootClass::Stun -- Prepares a ground travelling object for removal.                         *
 *                                                                                             *
 *    This routine clears the units' navigation computer in preparation for removal from the   *
 *    game. This is probably called as a result of unit destruction in combat. Clearing the    *
 *    navigation computer ensures that the normal AI process won't start it moving again while *
 *    the object is undergoing any death animations.                                           *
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
void FootClass::Stun(void)
{
	Assign_Destination(NULL);
	Path[0] = FACING_NONE;
	Stop_Driver();
	BASECLASS::Stun();
}


/***********************************************************************************************
 * FootClass::Approach_Target -- Sets the navigation computer to approach target object.       *
 *                                                                                             *
 *    This routine will set the navigation computer to approach the target indicated by the    *
 *    targeting computer. It is through this function that the unit nears the target so        *
 *    that weapon firing may occur.                                                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/31/1994 JLB : Created.                                                                 *
 *   12/13/1994 JLB : Made part of TechnoClass.                                                *
 *   12/22/1994 JLB : Enhanced search algorithm.                                               *
 *   05/20/1995 JLB : Always approaches if the object is off the map.                          *
 *=============================================================================================*/
void FootClass::Approach_Target(void)
{
	if (RTTI == RTTI_UNIT && ((UnitClass *)this)->Class->IsJellyfish) {
		return;
	}

	/*
	**	Determine that if there is an existing target it is still legal
	**	and within range.
	*/
	if (TarCom != NULL) {
		int primary = What_Weapon_Should_I_Use(TarCom);

		/*
		**	If the target is too far away then head toward it.
		*/
		int maxrange = Weapon_Range(primary);
		bool inrange = In_Range(TarCom, primary);

		/*
		 * A unit on a sticky mission that finds its target out of range will
		 * just forget about the target rather than give chase.
		 */
		bool const answers_from_post = CurrentMission == MISSION_ATTACK && On_Sticky_Post();
		if (!inrange && (CurrentMission == MISSION_STICKY || Stance::Drops_Far_Target(Stance, Stance::Is_Ordered_Attack(AttackOrderFrame >= 0, CurrentMission == MISSION_ATTACK), answers_from_post))) {
			Assign_Target(NULL);
			Assign_Destination(NULL);
			// Back to the sticky mission, not to the guard that an attack without a target falls into.
			if (answers_from_post) {
				Restore_Mission();
			}
			return;
		}

		/*
		 * A unit that must deploy to fire, and is sitting on ground that it
		 * cannot deploy upon, must restrict the search to deployable ground
		 * within a reasonable distance of the target.
		 */
		bool checkbuild = false;
		if (RTTI == RTTI_UNIT && ((UnitClass *)this)->Class->IsDeployToFire) {
			if (!Map[(Coord const &)PositionCoord].Can_Build_Here()) {
				checkbuild = true;
				int dist = Distance(TarCom) + 2 * CELL_LEPTON;
				if (maxrange >= dist) {
					maxrange = dist;
				}
			}
		}

		/*
		 * Flying objects need no path validation when looking for a location
		 * to attack from.
		 */
		bool flyer = (RTTI == RTTI_AIRCRAFT);

		CLSID clsid;
		IPersistPtr persist(Locomotion);
		persist->GetClassID(&clsid);
		if (clsid == CLSID_JumpjetLocomotion) {
			flyer = true;
		}

		/*
		 * If the unit is not heading somewhere on the ground, and the weapon
		 * cannot already bear on the target, then scan for a better location.
		 */
		/*
		 * A unit already on its way to an attack spot keeps to it while the target
		 * stays put. If the target is a mobile object that has moved well away from
		 * where it stood when that spot was chosen, the spot is stale: work out a new
		 * one against the target's present position. The check is a cell comparison;
		 * the search itself runs no more than once per APPROACH_REPLAN_FRAMES, and
		 * the further away the target is the more it has to move before it counts.
		 * Definitive rules: a ground vehicle (not infantry, which has no braking to
		 * save) also replans at once when it nears its spot and the target has left
		 * its cell, before it slows down for the spot.
		 */
		if (Is_Cliff_Leaping()) {
			return;
		}
		bool chase = false;
		if (Rule->ApproachReplanChase && NavCom != NULL && NavCom != TarCom && !In_Air() && !inrange && RouteQueue.Count() == 0 && TarCom->RTTI != RTTI_CELL) {
			ObjectClass * quarry = dynamic_cast<ObjectClass *>(TarCom);
			if (quarry != NULL && quarry->Is_Foot()) {
				Cell now = quarry->Center_Coord().As_Cell();
				if (ApproachTargetCell == Cell(0, 0)) {
					ApproachTargetCell = now;
					ApproachFrame = Frame;
				} else {
					int moved = std::max(abs(now.X - ApproachTargetCell.X), abs(now.Y - ApproachTargetCell.Y));
					int away = Distance(TarCom) / CELL_LEPTON;
					int allowed = std::clamp(away / 4, 2, 6);
					if (moved >= allowed && Frame - ApproachFrame >= APPROACH_REPLAN_FRAMES) {
						chase = true;
					} else if (HeightAGL >= 0 && RuleGate::Chase_Momentum() && ChaseMomentum::Replan_Near_Spot(RTTI == RTTI_UNIT && !flyer, moved, Distance(NavCom), TClass->SlowdownDistance,
						static_cast<FootClass *>(quarry)->Locomotion->Is_Moving_Now() != 0)) {
						chase = true;
					}
				}
			}
		}

		/*
		 * Abandon chase (foot.h): only terrain that keeps every firing spot out of reach counts,
		 * so a target that moves, flees, hides or is blocked by other units is never dropped here.
		 */
		if (inrange) {
			ApproachUnreachableFrame = -1;
		} else if (!flyer && !In_Air() && Rule->ApproachGiveUpFrames > 0) {
			// A long gap since the last test means the chase was interrupted, so the time starts over.
			bool fresh = (ApproachTarget != TarCom) || Frame - ApproachCheckFrame > std::max(Rule->ApproachGiveUpFrames, 4 * APPROACH_REPLAN_FRAMES);
			if (fresh) {
				ApproachTarget = TarCom;
				ApproachUnreachableFrame = -1;
			}
			if (fresh || Frame - ApproachCheckFrame >= APPROACH_REPLAN_FRAMES || Frame < ApproachCheckFrame) {
				ApproachCheckFrame = Frame;
				if (Can_Reach_Fire_Position(primary)) {
					ApproachUnreachableFrame = -1;
				} else if (ApproachUnreachableFrame < 0 || ApproachUnreachableFrame > Frame) {
					ApproachUnreachableFrame = Frame;
				}
			}
			if (ApproachUnreachableFrame >= 0 && Rule->ApproachGiveUpFrames > 0 && Frame - ApproachUnreachableFrame >= Rule->ApproachGiveUpFrames) {
				ObjectClass * quarry = dynamic_cast<ObjectClass *>(TarCom);
				DebugString("[APPROACH] %s gives up on unreachable %s after %d frames\n", Class_Of()->Name(), quarry != NULL ? quarry->Class_Of()->Name() : "cell", Frame - ApproachUnreachableFrame);
				UnreachableTarget = TarCom;
				UnreachableFrame = Frame;
				Restart_Approach();
				Assign_Target(NULL);
				Assign_Destination(NULL);
				if (CurrentMission == MISSION_ATTACK || MissionQueue == MISSION_ATTACK) {
					Assign_Mission(MISSION_GUARD);
				}
				return;
			}
		}

		WeaponTypeClass * const approach_wp = Get_Class_Weapon_Data(primary)->Weapon;
		bool const crane_repair = (RTTI == RTTI_UNIT && !flyer && approach_wp != NULL && TarCom->RTTI != RTTI_BUILDING)
			&& HealerSupport::Is_Crane_Repairer(true, static_cast<UnitClass const *>(this)->Class->IsTurretEquipped, Combat_Damage(primary) < 0, approach_wp->UseSparkParticles);
		bool const crane_close_only = inrange && IsLocked && !checkbuild
			&& NavCom == NULL && !Locomotion->Is_Moving() && RouteQueue.Count() == 0
			&& HealerSupport::Should_Close_For_Contact(crane_repair, On_Sticky_Post() || Stance::Stays_Put(Stance), Distance(TarCom));

		if ((NavCom == NULL || In_Air() || chase) && (!inrange || !IsLocked || checkbuild || crane_close_only)) {

			/*
			 * If a queued route exists, then advance to the next location on it.
			 */
			if (RouteQueue.Count() > 0) {
				Assign_Destination(RouteQueue[0], false);
				RouteQueue.Delete_Index(0);
				return;
			}

			/*
			 * When attacking a destroyable cliff, retarget to the closest passable
			 * cell so that the cliff can actually be approached.
			 */
			if (TarCom->RTTI == RTTI_CELL) {
				CellClass * cellptr = (CellClass *)TarCom;
				if (cellptr->Is_Tile_Destroyable_Cliff()) {
					Cell cell = Map.Closest_Passable_Cell(cellptr->CellID, Destination_Coord().As_Cell());
					Assign_Target(&Map[cell]);
				}
			}

			/*
			**	If the object that we are attacking is a building adjust the unit's
			**	max range so that people can stand far away from the buildings and
			**	hit them.
			*/
			if (TarCom->RTTI == RTTI_BUILDING) {
				BuildingClass * obj = (BuildingClass *)TarCom;
				if (obj != NULL) {
					maxrange += ((obj->Class->Width() + obj->Class->Height()) * (CELL_LEPTON / 4));
				}
			}

			/*
			**	Adjust the max range of an infantry unit for where he is standing
			**	in the room.
			*/
			double adjust;
			if (RTTI == RTTI_INFANTRY) {
				adjust = (double)maxrange - 281.6;
			} else {
				adjust = (double)maxrange - 179.2;
			}
			maxrange = (int)adjust;
			maxrange = (maxrange <= 0) ? 0 : maxrange;
			if (maxrange > 0 && maxrange <= 255) {
				maxrange = 255;
			}

			Coord tcoord = TarCom->Center_Coord();
			Coord trycoord;
			Cell tcell = tcoord.As_Cell();
			Cell trycell = tcell;

			ApproachTargetCell = tcell;
			ApproachFrame = Frame;

			Dir256 dir = DirType().Direction(tcoord, Center_Coord()).As_Dir256();

			/*
			 * Determine if the target is sitting upon a bridge.
			 */
			bool tarbridge = false;
			if (TarCom->RTTI == RTTI_CELL) {
				tarbridge = Foot_Targets_Bridge(this, *((CellClass *)TarCom));
			} else {
				ObjectClass * obj = dynamic_cast<ObjectClass *>(TarCom);
				if (obj != NULL) {
					tarbridge = obj->IsOnBridge;
				}
			}

			MZoneType mzone = TClass->MZone;
			bool found = false;

			/*
			**	Definitive rules: a ground vehicle after a target on the move heads for the target's own cell, so its
			**	destination never lies short of the target. It stops when the target comes in range (Per_Cell_Process).
			*/
			Cell const here = Destination_Coord().As_Cell();
			int const here_zone = Map.Get_Cell_Zone(here, mzone, IsOnBridge);
			FootClass * const runner = dynamic_cast<FootClass *>(TarCom);
			bool const lead = RuleGate::Chase_Momentum() && RTTI == RTTI_UNIT && !flyer && !checkbuild && !inrange && runner != NULL
				&& runner->Locomotion->Is_Moving_Now() != 0;
			if (lead && Map.In_Local_Radar(tcell)
				&& (Map.Get_Cell_Zone(tcell, mzone, tarbridge) == here_zone || Cliff_Leap_Reaches(here, tcell, IsOnBridge, tarbridge))) {
				trycell = tcell;
				found = true;
			}

			// Prefer adjacent contact cells for rear-mounted crane repairers so the arm physically reaches the hull,
			// falling back to outer range rings when adjacent cells are occupied.
			if (!found && crane_repair && !checkbuild) {
				bool const water_only = Uses_Water_Surface_Only();
				int const cur_dist = Distance(TarCom);
				int const max_ring = (crane_close_only && cur_dist <= HealerSupport::DIAGONAL_CONTACT_LEPTONS) ? 1 : 2;
				for (int ring = 0; !found && ring < max_ring; ++ring) {
					auto const offsets = HealerSupport::Order_Ring_Offsets(here.X, here.Y, tcell.X, tcell.Y, ring == 1);
					for (HealerSupport::CellOffset const & off : offsets) {
						Cell const cand(tcell.X + off.DX, tcell.Y + off.DY);
						if (!Map.In_Local_Radar(cand)) {
							continue;
						}
						Coord ccoord = cand.As_Coord();
						ccoord.Z = Map.Get_Height_GL(ccoord);
						bool const cand_bridge = Foot_Targets_Bridge(this, Map[cand]);
						if (cand_bridge) {
							ccoord.Z += Map[cand].Bridge_Height_Leptons(ccoord);
						}
						if (!TClass->In_Range(ccoord, TarCom, approach_wp)) {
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
				if (crane_close_only) {
					if (found) {
						Assign_Destination(&Map[trycell]);
					}
					return;
				}
			}

			/*
			**	Sweep through the cells between the target and the unit, looking for
			**	a cell that the unit can enter but which is also within weapon range
			**	of the target. If after a reasonable search, no appropriate cell could
			**	be found, then the target will be assigned as the movement destination
			**	and let "the chips fall where they may."
			*/
			for (int range = maxrange; !found && (double)range > CELL_LEPTON / 1.25; range -= CELL_LEPTON) {
				static int _angles[] = {
					DIR_MIN,
					DIR_STEP_32, -DIR_STEP_32,
					DIR_STEP_16, -DIR_STEP_16,
					DIR_STEP_16 + DIR_STEP_32, -(DIR_STEP_16 + DIR_STEP_32),
					DIR_STEP_8, -DIR_STEP_8,
					DIR_STEP_8 + DIR_STEP_16, -(DIR_STEP_8 + DIR_STEP_16),
					DIR_STEP_4, -DIR_STEP_4
				};

				for (int index = 0; index < ARRAY_SIZE(_angles); index++) {
					trycoord = Coord(Move_Coord(tcoord, DirType((Dir256)(dir + _angles[index])).Snap_To_256(), range).As_Cell(), 0);

					if (checkbuild && !Map[trycoord].Can_Build_Here()) continue;

					trycoord.Z = Map.Get_Height_GL(trycoord);
					bool const water_only = Uses_Water_Surface_Only();
					bool const try_bridge = Foot_Targets_Bridge(this, Map[trycoord]);
					if (try_bridge) {
						trycoord.Z += Map[trycoord].Bridge_Height_Leptons(trycoord);
					}

					if (TClass->In_Range(trycoord, TarCom, Get_Class_Weapon_Data(primary)->Weapon)) {
						trycell = trycoord.As_Cell();
						int const try_zone = Map.Get_Cell_Zone(trycell, mzone, try_bridge);
						bool const zone_ok = (try_zone == here_zone) || Cliff_Leap_Reaches(here, trycell, !water_only && IsOnBridge, try_bridge);
						if (Map.In_Local_Radar(trycell) && zone_ok && Map[trycell].Is_Clear_To_Move(TClass->Speed, false, false, try_zone, mzone, -1, !water_only)) {

							int maxdist = std::max(abs(trycell.X - tcell.X), abs(trycell.Y - tcell.Y));
							bool const trybridge = try_bridge;

							if (flyer) {
								found = true;
								break;
							}

							if (Search.Test_Cell_Walk(trycell, tcell, this, trybridge, tarbridge, MZONE_NONE) <= maxdist + 8) {
								found = true;
								break;
							}

							Cell destcell = Destination_Coord().As_Cell();
							int destdist = std::max(abs(destcell.X - trycell.X), abs(destcell.Y - trycell.Y));
							if (Search.Test_Cell_Walk(destcell, trycell, this, Is_Moving_Onto_Bridge(), trybridge, MZONE_NONE) <= destdist + 8
								|| Cliff_Leap_Reaches(destcell, trycell, Is_Moving_Onto_Bridge(), trybridge)) {
								found = true;
								break;
							}
						}
					}
				}
				if (found) break;
			}

			/*
			**	If a suitable intermediate location was found, then head toward it.
			**	Otherwise, head toward the enemy unit directly.
			*/
			if (found) {
				Assign_Destination(&Map[trycell]);

				// Path from the cell it is driving into now, so the track under way turns onto the new route
				// instead of ending on a cell centre and starting again from rest.
				if (lead && Locomotion->Is_Moving_Now() && Path[0] == FACING_NONE) {
					Basic_Path(trycell);
				}
			} else if (TClass->IsHunterSeeker || (RTTI == RTTI_INFANTRY && ((InfantryClass *)this)->Class->IsVehicleThief)) {
				Assign_Destination(TarCom);
			} else if (chase) {
				/*
				 * No better spot turned up this time. Keep going to the one already
				 * chosen rather than giving the target up; the next pass tries again.
				 */
			} else {
				int nearby_zone = Map.Get_Cell_Zone(Destination_Coord().As_Cell(), mzone, Is_Moving_Onto_Bridge());
				if (Can_Cliff_Leap()
					&& !Map.Is_Same_Cell_Zone(Destination_Coord().As_Cell(), trycell, mzone, Is_Moving_Onto_Bridge(), Map[trycell].IsUnderBridge, false)
					&& Cliff_Leap_Reaches(Destination_Coord().As_Cell(), trycell, Is_Moving_Onto_Bridge(), Map[trycell].IsUnderBridge)) {
					nearby_zone = Map.Get_Cell_Zone(trycell, mzone, Map[trycell].IsUnderBridge);
				}
				trycell = Map.Nearby_Location(trycell,
					TClass->Speed,
					nearby_zone,
					mzone,
					Map[trycell].IsUnderBridge,
					Point2D(1, 1),
					false,
					true,
					false,
					false);
				/*
				**	A player's explicit attack order is never abandoned just because no firing
				**	spot could be found right now (the target moved, or the way is long). The unit
				**	closes in as best it can and tries again on the next pass.
				*/
				// So does a vehicle a "new" computer sent at a veinhole, or it would stand beside the hole without firing.
				bool keep_order = Keeps_Player_Attack() || AIOpportunity::On_Vein_Errand(this);
				if (!keep_order) {
					Assign_Target(NULL);
				}

				if (trycell != CELL_NONE) {
					Assign_Destination(&Map[trycell]);
				} else if (keep_order && TarCom != NULL && TarCom->RTTI != RTTI_CELL) {
					Assign_Destination(TarCom);
				} else {
					Assign_Destination(NULL);
				}
			}
		}
	}
}


/***********************************************************************************************
 * FootClass::Mission_Guard_Area -- Causes unit to guard an area about twice weapon range.     *
 *                                                                                             *
 *    This mission routine causes the unit to scan for targets out to twice its weapon range   *
 *    from the home point. If a target was found, then it will be attacked. The unit will      *
 *    chase the target until it gets up to to its weapon range from the home position.         *
 *    In that case, it will return to home position and start scanning for another target.     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with time delay before calling this routine again.                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/23/1994 JLB : Created.                                                                 *
 *   07/27/1995 JLB : Greatly simplified.                                                      *
 *=============================================================================================*/
int FootClass::Do_MISSION_GUARD_AREA(void)
{
	if (RTTI == RTTI_INFANTRY && AIOpportunity::Infantry_Ability((InfantryClass *)this)) {
		return(1);
	}

	if (DefencePost != Cell(0, 0)) {
		int const delay = DefenceResponse::Responder_AI(this);
		if (delay > 0) {
			return(delay);
		}
	}

	if (EscortGroupFrame >= 0 && Rule->HealerEscort) {
		int const delay = Escort_Group_AI();
		if (delay > 0) {
			return(delay);
		}
		EscortGroupFrame = -1;
		EscortPost = Cell(0, 0);
		Assign_Target(NULL);
		Assign_Destination(NULL);
		ArchiveTarget = &Map[PositionCoord.As_Cell()];
	}

	if (Rule->HealerEscort && Is_Escort_Healer() && ArchiveTarget != NULL && ArchiveTarget != this) {
		FootClass * escort_leader = dynamic_cast<FootClass *>(ArchiveTarget);
		if (escort_leader != NULL && escort_leader->RTTI != RTTI_AIRCRAFT) {
			int const delay = Escort_Leader_AI(escort_leader);
			if (delay > 0) {
				return(delay);
			}
			EscortPost = Cell(0, 0);
			Assign_Target(NULL);
			Assign_Destination(NULL);
			ArchiveTarget = &Map[PositionCoord.As_Cell()];
		}
	}

	if (!House->Is_Human_Player()) {
		/*
		**	The navigation queue only needs to be processed if there is
		**	currently no navigation target for this object.
		*/
		if (NavQueue.Count() > 0 && NavCom == NULL && NavQueue[0] == ArchiveTarget) {
			AbstractClass * target = NavQueue[0];

			/*
			**	Check to see if the navigation queue even exists and
			**	has at least one valid entry. If it does, then process it by
			**	assigning the object's NavCom to the first entry on the list.
			*/
			if (target != NULL) {
				Assign_Destination(target);
				NavQueue.Delete_Index(0);

				/*
				**	If the navigation queue is to loop (indefinately), then append the
				**	target value from the first part to the end of the queue.
				*/
				if (IsNavQueueLoop) {
					NavQueue.Add(target);
				}
			}
		}
	}

	if (Is_Target_Cell(ArchiveTarget)) {
		BuildingClass * building = Map[ArchiveTarget->Center_Coord()].Cell_Building();
		if (building != NULL && House->Is_Ally(building->House) && !House->Is_Human_Player() && (RTTI != RTTI_UNIT || !static_cast<UnitClass *>(this)->Class->IsToHarvest)) {
			Cell nearby = Map.Nearby_Location((Cell)ArchiveTarget->Center_Coord(), SPEED_TRACK, Map.Get_Cell_Zone((Cell)PositionCoord));
			if (nearby != CELL_NONE) {
				ArchiveTarget = &Map[nearby];
			}
		}
	}

	if (RTTI == RTTI_UNIT && static_cast<UnitClass *>(this)->Class->IsToHarvest) {
		Assign_Mission(MISSION_HARVEST);
		Commence();
		return(1+Random_Pick(1, 10));
	}

	/*
	**	Ensure that the archive target is valid.
	*/
	if (ArchiveTarget == NULL && MissionQueue == MISSION_NONE) {
		ArchiveTarget = &Map[(Coord const &)PositionCoord];
	}

	/*
	**	If this is a bomber type infantry and the current target is a building, then go into
	**	sabotage mode if not already.
	*/
	InfantryClass * infantry = As_InfantryClass();
	BuildingClass * building = dynamic_cast<BuildingClass *>(TarCom);
	if (!House->Is_Human_Player() && infantry != NULL && (infantry->Class->IsBomber || infantry->Has_Ability(ABILITY_C4)) && Mission != MISSION_SABOTAGE && building != NULL && building->Class->IsRepairable) {
		Assign_Mission(MISSION_SABOTAGE);
		return(1);
	}

	/*
	**	Make sure that the unit has not strayed too far from the home position.
	**	If it has, then race back to it.
	*/
	int maxrange = (int)(Threat_Range(1) * 0.75);

	// Guarding an area on the King of the Hill hill holds the hill: the unit fights what is in
	// weapon range of it, chases nothing off the hill, and returns to its post when off it.
	bool holding = false;
	if (ArchiveTarget != NULL && Team == NULL && RTTI != RTTI_AIRCRAFT && Is_Weapon_Equipped()) {
		Cell here = PositionCoord.As_Cell();
		Cell post = ArchiveTarget->Center_Coord().As_Cell();
		if (GameModes::Is_On_Open_Hill(post) && GameModes::Is_On_Open_Hill(here)) {
			IsHoldingHill = true;
			HillPost = post;
		}
		holding = IsHoldingHill && GameModes::Is_On_Open_Hill(HillPost);
		if (holding) {
			bool const on_hill = GameModes::Is_On_Open_Hill(here);
			bool const leaving = TarCom != NULL && NavCom != NULL && NavCom != &Map[HillPost] && !GameModes::Is_On_Open_Hill(NavCom->Center_Coord().As_Cell());
			if ((!on_hill && (TarCom != NULL || (NavCom == NULL && !IsFiring))) || leaving) {
				Assign_Target(NULL);
				Assign_Destination(&Map[HillPost]);
				return(Current_Mission_Control().Normal_Delay() + Random_Pick(1, 5));
			}
		}
	}

	if (ArchiveTarget != NULL) {
		AreaGuardEscort::Decision const escort = AreaGuardEscort::Evaluate(
			Is_Target_Cell(ArchiveTarget),
			holding,
			IsFiring,
			NavCom != NULL,
			TarCom != NULL,
			Distance(ArchiveTarget),
			maxrange,
			TClass->EscortRange,
			Rule->EscortRange,
			TClass->AbandonTargetEscortRange,
			Rule->AbandonTargetEscortRange);
		if (escort.ClearTarget) {
			Assign_Target(NULL);
		}
		if (escort.ReturnToArchive) {
			Assign_Destination(ArchiveTarget);
		}

		if (TarCom == NULL && holding) {
			Target_Something_Nearby(PositionCoord, THREAT_RANGE);
			if (TarCom != NULL) {
				return(1);
			}
			Random_Animate();
		} else if (TarCom == NULL) {
			Target_Something_Nearby(ArchiveTarget->Center_Coord(), THREAT_AREA);
			if (TarCom != NULL) {
				return(1);
			}
			Random_Animate();
		} else {
			bool const returning_to_guard = (NavCom == ArchiveTarget);
			if (HeightAGL >= 0 && (!TClass->IsSubterranean || returning_to_guard || In_Range(TarCom))) {
				Assign_Destination(NULL);
			}
			Approach_Target();
		}
	}

	int dtime = Current_Mission_Control().Normal_Delay();
	if (RTTI == RTTI_AIRCRAFT) {
		dtime *= 2;
	}
	return(dtime + Random_Pick(1, 5));
}


/***********************************************************************************************
 * FootClass::Unlimbo -- Unlimbos object and performs special fixups.                          *
 *                                                                                             *
 *    This routine will make sure that the home position for the foot class object gets        *
 *    reset. This is necessary since the home position may change depending on the unit's      *
 *    transition between limbo and non-limbo condition.                                        *
 *                                                                                             *
 * INPUT:   coord    -- The coordinate to unlimbo the unit at.                                 *
 *                                                                                             *
 *          dir      -- The initial direction to give the unit.                                *
 *                                                                                             *
 * OUTPUT:  bool; Was the unit unlimboed successfully?                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/23/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Unlimbo(Coord const & coord, Dir256 dir)
{
	if (BadlandsFlood::Water_Level() && RTTI != RTTI_AIRCRAFT) {
		Cell const at = Habitat::Is_In_Pod(*this) ? Locomotion->Destination().As_Cell() : coord.As_Cell();
		if (BadlandsFlood::Is_Closed(at) && BadlandsFlood::Blocks_Move(CELL_NONE, at, TClass->Speed, false,
			Map[at].IsUnderBridge && Map[at].IsBridgeTraversable && (IsOnBridge || coord.Z >= Map[at].Height * LEVEL_LEPTON_H + BRIDGE_LEPTON_HEIGHT), false)) return false;
	}
	// Asked here, as ObjectClass::Unlimbo skips Can_Enter_Cell while ScenarioInit is set.
	// A drop pod enters the map beside the cell it comes down on.
	if (TClass->HabitatTerms.IsLocked && !Habitat::Allows(*TClass, Map[Habitat::Is_In_Pod(*this) ? Locomotion->Destination() : coord], IsOnBridge)) {
		// A search tries cell after cell; only what a map file or a trigger asks for is worth a line.
		if (ScenarioInit) {
			Cell const refused = coord.As_Cell();
			DebugString("[HABITAT] %s refused at %d,%d\n", TClass->Name(), refused.X, refused.Y);
		}
		return(false);
	}

	/*
	**	Try to unlimbo the unit.
	*/
	if (BASECLASS::Unlimbo(coord, dir)) {

		if (TClass->HabitatTerms.IsLocked) {
			HabitatHome = PositionCell;
			HabitatStray = 0;
			Wildlife::Enter(*this);
		}

		Locomotion->Unlimbo();

		bool off = false;
		if (IonStormClass::Is_Ion_Storm_Active()) {
			if (Locomotion->Is_Ion_Sensitive()) {
				off = true;
			}
		}

		if (off) {
			Locomotion->Power_Off();
		} else {
			Locomotion->Power_On();
		}

		/*
		**	Mobile units are always revealed to the house that owns them.
		*/
		Revealed(House);

		/*
		**	Start in a still (non-moving) state.
		*/
		Path[0] = FACING_NONE;

		Cell cell = PositionCell;
		for (int face = FACING_FIRST; face < FACING_COUNT; face++) {
			Cell c = Adjacent_Cell(cell, FacingType(face));
			CellClass *cptr = &Map[c];
			cptr->AdjacentObjectCount++;
		}

		if (!In_Air()) {
			LastAdjacencyCell = cell;
		}

		double avoidance = TClass->ThreatAvoidanceCoefficient;
		ThreatAvoidanceCoefficient = avoidance;
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * FootClass::Take_Damage -- Handles taking damage to this object.                             *
 *                                                                                             *
 *    This routine intercepts the damage assigned to this object and if this object is         *
 *    a member of a team, it informs the team that the damage has occurred. The team may       *
 *    change it's priority or action based on this event.                                      *
 *                                                                                             *
 * INPUT:   damage      -- The damage points inflicted on the unit.                            *
 *                                                                                             *
 *          distance    -- The distance from the point of damage to the unit itself.           *
 *                                                                                             *
 *          warhead     -- The type of damage that is inflicted.                               *
 *                                                                                             *
 *          source      -- The perpetrator of the damage. By knowing who caused the damage,    *
 *                         the team know's who to "get even with".                             *
 *                                                                                             *
 * OUTPUT:  Returns with the result type of the damage.                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/30/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
ResultType FootClass::Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced, bool no_crew)
{
	ResultType result = BASECLASS::Take_Damage(damage, distance, warhead, source, forced, no_crew);

	if (result == RESULT_ALREADY_DESTROYED) {
		return(result);
	}

	if (result != RESULT_NONE && Team) {

		Team->Took_Damage(this, result, source);

	} else {

		if (result != RESULT_DESTROYED && result != RESULT_NONE) {

			/*
			**	Determine if the target that is currently being attacked has a weapon that can
			**	do harm to a ground based unit. This information is needed so that an appropriate
			**	response will occur when damage is taken.
			*/
//			bool tweap = false;
//			if (As_Techno(TarCom)) {
//				tweap = (As_Techno(TarCom)->TClass->PrimaryWeapon != NULL);
//			}

			if (Team != NULL && Team->Class->IsWhiner && !House->Is_Human_Player()) {
				if (source == NULL) {
					return(result);
				}
				Base_Is_Attacked(source);
			}

			/*
			**	This ensures that if a unit is in sticky mode, then it will snap out of
			**	it when it takes damage.
			*/
			if (source != NULL && Current_Mission_Control().IsNoThreat && !Current_Mission_Control().IsZombie) {
				Enter_Idle_Mode();
			}

			#if 0
			/*
			**	If this object is not part of a team and it can retaliate for the damage, then have
			**	it try to do so. This prevents it from just sitting there and taking damage.
			*/
			if (Is_Allowed_To_Retaliate(source)) {

				int primary = What_Weapon_Should_I_Use(source->As_Target());
				if (In_Range(source, primary) || !House->IsHuman) {
					Assign_Target(source->As_Target());
				}

				if (Mission == MISSION_AMBUSH) {
					Assign_Mission(MISSION_HUNT);
				}

				/*
				**	Simple retaliation cannot occur because the source of the damage
				**	is too far away. If scatter logic is enabled, then scatter now.
				*/
				if (TarCom == NULL && NavCom == NULL && Rule->IsScatter) {
					Scatter(COORD_NONE, true);
				}

			} else {

				/*
				**	If this object isn't doing anything important, then scatter.
				*/
				if (Current_Mission_Control().IsScatter && !IsTethered && !IsDriving && TarCom == NULL && NavCom == NULL && RTTI != RTTI_AIRCRAFT && RTTI != RTTI_VESSEL) {
					if (!House->IsHuman || Rule->IsScatter) {
						Scatter(COORD_NONE, true);
					}
				}
			}
			#endif
		}
	}
	return(result);
}


/***********************************************************************************************
 * FootClass::Active_Click_With -- Initiates attack or move according to target clicked on.    *
 *                                                                                             *
 *    At this level, the object is known to have the ability to attack or move to the          *
 *    target specified (in theory). Perform the attack or move as indicated.                   *
 *                                                                                             *
 * INPUT:   target   -- The target clicked upon that will precipitate action.                  *
 *                                                                                             *
 * OUTPUT:  Returns with the type of action performed.                                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/06/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Active_Click_With(ActionType action, ObjectClass * object, bool is_waypoint)
{
	assert(object != NULL);

	switch (action) {
		case ACTION_GUARD_AREA:
			if (Can_Player_Fire() && Can_Player_Move()) {
				if (((RTTI == RTTI_INFANTRY &&
						((InfantryClass *)this)->Class->IsBomber) || Has_Ability(ABILITY_C4)) &&
						object->RTTI == RTTI_BUILDING &&
						((BuildingClass *)object)->Class->IsRepairable &&
						!House->Is_Ally(object)) {

					Player_Assign_Mission(MISSION_SABOTAGE, NULL, object);
				} else {
					Player_Assign_Mission(MISSION_GUARD_AREA, object);
				}
				return(true);
			}
			break;

		case ACTION_SELF:
			Player_Assign_Mission(MISSION_UNLOAD);
			return(true);

		case ACTION_ATTACK:
			if (Can_Player_Fire()) {
				Player_Assign_Mission(MISSION_ATTACK, object);
				return(true);
			}
			break;

		case ACTION_ENTER:
			if (Can_Player_Move() && object && Dynamic_Cast<TechnoClass *>(object) /*&& !((RadioClass *)object)->In_Radio_Contact()*/) {
				Player_Assign_Mission(MISSION_ENTER, NULL, object);
				return(true);
			}
			break;

		case ACTION_CAPTURE:
			if (Can_Player_Move()) {
				Player_Assign_Mission(MISSION_CAPTURE, NULL, object);
				return(true);
			}
			break;

		case ACTION_SABOTAGE:
			if (Can_Player_Move() && object->RTTI == RTTI_BUILDING && ((BuildingClass *)object)->Class->IsRepairable) {
				Player_Assign_Mission(MISSION_SABOTAGE, NULL, object);
				return(true);
			}
			break;

		case ACTION_NOMOVE:
			if (Map.Is_Shrouded(object->Center_Coord()) && !TClass->IsMoveToShroud) {
				return(false);
			}
			/// intentional fallthrough
		case ACTION_MOVE:
			if (Can_Player_Move()) {

				AbstractClass * targ = object;

				Coord center = object->Center_Coord();
				if (center.Z <= Map.Get_Height_GL(center)) {
					center.Z = Map.Get_Height_GL(center);
				}

				if (((TClass->IsSubterranean && !Rule->IsShroudedSubteranneanMovesAllowed) || RTTI == RTTI_AIRCRAFT) && Map.Is_Shrouded(center)) return(true);

				MZoneType mzone = TClass->MZone;
				Cell cell = object->Destination_Coord().As_Cell();
				bool in_radar = Map.In_Playable_Radar(cell);
				CellClass * cptr = &Map[Destination_Coord()];

				if (mzone == MZONE_SUBTERANNEAN) mzone = MZONE_NORMAL;
				else if (mzone == MZONE_FLYER) mzone = MZONE_INFANTRY;

				bool moveanywhere = TClass->IsSubterranean || (RTTI == RTTI_INFANTRY && ((InfantryClass*)this)->Class->IsJumpJet) || RTTI == RTTI_AIRCRAFT;

				bool ontobridge = Is_Moving_Onto_Bridge();
				bool const to_bridge = !Uses_Water_Surface_Only() && Map[cell].IsUnderBridge;
				Coord coord = cell.As_Coord();
				coord.Z = Map.Get_Height_GL(coord);
				bool shrouded = Map.Is_Shrouded(coord);
				bool forcemove = !is_waypoint && (Keyboard->Down(Options.KeyForceMove1) || Keyboard->Down(Options.KeyForceMove2) || Hud_Force_Move());

				if (moveanywhere && action == ACTION_NOMOVE) {
					bool const jumpjet = RTTI == RTTI_INFANTRY && ((InfantryClass *)this)->Class->IsJumpJet && !IonStormClass::Is_Ion_Storm_Active();
					Cell nearby = Map.Nearby_Location(cell, TClass->Speed, -1, mzone, to_bridge, Point2D(1, 1), false, !jumpjet, TClass->IsSubterranean && HeightAGL < 0, true, jumpjet ? cell : Cell(0, 0));
					if (nearby != CELL_NONE) {
						targ = &Map[nearby];
					}
				} else {
					/*
					**	If the destination object is not the same zone, then pick a nearby location.
					*/
					int const dest_zone = (Can_Cliff_Leap() && Cliff_Leap_Reaches(cptr->CellID, cell, ontobridge, to_bridge))
						? Map.Get_Cell_Zone(cell, mzone, to_bridge)
						: Map.Get_Cell_Zone(cptr->CellID, mzone, ontobridge);
					if (!in_radar || !moveanywhere && (shrouded || action == ACTION_NOMOVE || forcemove && RTTI == RTTI_INFANTRY || (!Map.Is_Same_Cell_Zone(cptr->CellID, cell, mzone, ontobridge, to_bridge, false) && !Cliff_Leap_Reaches(cptr->CellID, cell, ontobridge, to_bridge)))) {
						Cell nearby = Map.Nearby_Location(cell, TClass->Speed, dest_zone, mzone, to_bridge, Point2D(1, 1), false, true, false, true);
						if (nearby != CELL_NONE) {
							targ = &Map[nearby];
						}
					}
				}

				if (targ != NULL) {
					Player_Assign_Mission(MISSION_MOVE, NULL, targ);
				}
				return(true);
			}
			break;

		case ACTION_PATROL_WAYPOINT:
			return(false);

		case ACTION_ATTACK_SUPPORT: {
				WeaponDataStruct const * wdata = Get_Class_Weapon_Data(0);
				bool heals = (wdata != 0 && wdata->Weapon != 0 && wdata->Weapon->Attack < 0);
				if (heals) {
					std::vector<HealerSupport::Candidate> candidates;
					candidates.reserve(static_cast<std::size_t>(CurrentObject.Count()));
					for (int i = 0; i < CurrentObject.Count(); ++i) {
						ObjectClass * obj = CurrentObject[i];
						HealerSupport::Candidate cand;
						if (obj != NULL) {
							TechnoClass const * tech = obj->Is_Techno() ? static_cast<TechnoClass const *>(obj) : NULL;
							Coord const c = obj->Center_Coord();
							cand.ObjectId = obj->Fetch_ID();
							cand.X = c.X;
							cand.Y = c.Y;
							cand.IsSelf = (obj == this);
							cand.IsActive = obj->IsActive;
							cand.IsDown = obj->IsDown;
							cand.InLimbo = obj->IsInLimbo;
							cand.SameHouse = (tech != NULL && tech->House == House);
							cand.IsBuilding = (obj->RTTI == RTTI_BUILDING);
							cand.IsWeaponEquipped = (tech != NULL && tech->Is_Weapon_Equipped());
							cand.CombatDamage = (tech != NULL) ? tech->Combat_Damage() : 0;
						}
						candidates.push_back(cand);
					}
					Coord const self_coord = Center_Coord();
					int const chosen = HealerSupport::Select_Guard_Target_Index(self_coord.X, self_coord.Y, candidates);
					AbstractClass * guard_target = (chosen >= 0) ? static_cast<AbstractClass *>(CurrentObject[chosen]) : static_cast<AbstractClass *>(this);
					Player_Assign_Mission(MISSION_GUARD_AREA, guard_target, NULL);
				} else {
					Player_Assign_Mission(MISSION_GUARD, this, NULL);
				}
			}
			return(true);

		default:
			return(true);
	}
	return(false);
}


/***********************************************************************************************
 * FootClass::Active_Click_With -- Performs action as a result of left mouse click.            *
 *                                                                                             *
 *    This routine performs the action requested when the left mouse button was clicked over   *
 *    a cell. Typically, this is just a move command.                                          *
 *                                                                                             *
 * INPUT:   action   -- The predetermined action that should occur.                            *
 *                                                                                             *
 *          cell     -- The cell number that the action should occur at.                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Active_Click_With(ActionType action, Cell const & cell, bool is_waypoint)
{
	action = What_Action(cell, false, is_waypoint);

	if (!Map.In_Playable_Radar(cell) && action != ACTION_NOMOVE) {
		return(false);
	}

	switch (action) {
		case ACTION_PATROL_WAYPOINT:
			if (Can_Player_Move()) {
				Cell moveto = Move_Order(cell, false);
				// An attack-move click (ordermode.h) with no cell to go to gives no order, as a move click does.
				if (moveto == CELL_NONE && !is_waypoint && Order_Attack_Move()) {
					return(false);
				}
				Player_Assign_Mission(MISSION_PATROL, NULL, &Map[moveto]);
				break;
			}
			return(false);

		case ACTION_GUARD_AREA:
			if ((Can_Player_Fire() || Is_Renovator()) && Can_Player_Move()) {
				Player_Assign_Mission(MISSION_GUARD_AREA, &Map[cell]);
				break;
			}
			return(false);

		case ACTION_HARVEST:
			Player_Assign_Mission(MISSION_HARVEST, NULL, &Map[cell]);
			break;

		case ACTION_MOVE:
			if (AllowVoice && Rule->MoveFlash != NULL) {
				Coord coord = cell;
				coord.Z = Map.Get_Height_GL(coord);
				if (!Uses_Water_Surface_Only() && Map[coord].IsUnderBridge) {
					coord.Z += BRIDGE_LEPTON_HEIGHT;
				}
				if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
					// The marker belongs to this machine alone, so everything the match shares is left as it was.
					AnimTypeClass * const type = (AnimTypeClass *)Rule->MoveFlash;
					int const scenid = Scen->UniqueID;
					int const ysort = type->YSortAdjust;
					Random2Class const random = Scen->RandomNumber;
					Scen->UniqueID = -3;
					type->YSortAdjust = -5000;
					AnimClass * moveflash = new AnimClass(type, coord);
					Scen->UniqueID = scenid;
					type->YSortAdjust = ysort;
					Scen->RandomNumber = random;
					Anims.Delete(moveflash);
					MoveFlashes.Add(moveflash);
				} else {
					new AnimClass(Rule->MoveFlash, coord);
				}
			}
			// Fall into next case.

		case ACTION_NOMOVE: {
			Cell moveto = Move_Order(cell, false);
			if (moveto != CELL_NONE) {
				// The reverse latch (ordermode.h) turns the move into a reverse order for the units that can take one.
				if (!is_waypoint && RTTI == RTTI_INFANTRY && CliffJump::Click((InfantryClass *)this, cell)) {
					break;	// Told often enough to go down, he goes the short way (cliffjump.h).
				}
				if (!is_waypoint && Order_Reverse_Move() && Order_Can_Reverse(this)) {
					Order_Send_Reverse(this, &Map[moveto]);
				} else {
					Player_Assign_Mission(MISSION_MOVE, NULL, &Map[moveto]);
				}
				break;
			}
		}
		return(false);

		case ACTION_ATTACK: {
			VeinholeMonsterClass * veinhole = VeinholeMonsterClass::Get_Monster_At(cell);
			if (veinhole != NULL && !veinhole->IsDead && veinhole->Strength > 0) {
				Player_Assign_Mission(MISSION_ATTACK, veinhole);
				break;
			} else {
				Player_Assign_Mission(MISSION_ATTACK, &Map[cell]);
				break;
			}
		}
		return(false);

		/*
		**	Engineer attempting to capture bridge to repair it
		*/
		case ACTION_CAPTURE:
			if (Can_Player_Move()) {
				Player_Assign_Mission(MISSION_CAPTURE, NULL, &Map[cell]);
				break;
			}
			return(false);

		case ACTION_ENTER:
			if (Can_Player_Move()) {
				Player_Assign_Mission(MISSION_ENTER, NULL, &Map[cell]);
				break;
			}
			return(false);

		case ACTION_SABOTAGE:
			Player_Assign_Mission(MISSION_SABOTAGE, NULL, &Map[cell] );
			break;

		case ACTION_ENTER_TUNNEL: {
			TubeClass * tunnel = Map[cell].Get_Tunnel();
			TubeClass * exittunnel = Map[(Cell)tunnel->Exit].Get_Tunnel();
			Cell exit = tunnel->Exit;
			if (exittunnel != NULL) {
				exit = Adjacent_Cell(exit, Facing_Sub(exittunnel->EnterDir, FACING_180));
			}
			Player_Assign_Mission(MISSION_MOVE, NULL, &Map[exit]);
			break;
		}
	}
	return(true);
}


/// <summary>
/// Puts the object into its idle state now that it has run out of orders.
/// This routine will end any piggyback locomotion and then look around for further work --
/// a queued route destination, a waypoint path to resume, or an archived target to head back
/// to -- before finally bringing the object to a halt.
/// </summary>
/// <param name="resume_waypoint">Should an interrupted waypoint path be resumed?</param>
/// <returns>bool; Was other work taken up instead of going idle?</returns>
bool FootClass::Enter_Idle_Mode(bool, bool resume_waypoint)
{
	if (!IsIdle) {
		IsIdle = true;

		if (IsToScatter) {
			IsToScatter = false;
			Scatter(COORD_NONE, true);
		}

		bool was_piggybacking = false;
		IPiggybackPtr piggy(Locomotion);
		if (piggy != NULL && piggy->Is_Ok_To_End()) {
			piggy->End_Piggyback(&Locomotion);
			was_piggybacking = true;
		}

		if (RouteQueue.Count() > 0) {
			Assign_Destination(RouteQueue[0], false);
			RouteQueue.Delete_Index(0);
			return(true);
		}

		if (CurrentMission != MISSION_PATROL || Status == 0) {
			if (CurrentPath != PATH_NONE && resume_waypoint) {
				WaypointClass * wp = PlayerPtr->Paths[CurrentPath]->Get_Waypoint(NextWaypoint);
				WaypointClass * next_wp = PlayerPtr->Paths[CurrentPath]->Get_Next_Waypoint(wp);
				Execute_Waypoint_Path(next_wp);
			}
		}

		if (was_piggybacking) {
			return(true);
		}

		if (RTTI == RTTI_INFANTRY) {
			AbstractClass *target = ArchiveTarget;
			if (target != NULL) {
				if (CurrentMission != MISSION_GUARD_AREA) {
					Assign_Mission(MISSION_MOVE);
					ArchiveTarget = NULL;
				}
				Assign_Destination(target, true);
			}
		}

		Set_Speed(0);
	}

	return(false);
}


/***********************************************************************************************
 * FootClass::Per_Cell_Process -- Perform action based on once-per-cell condition.             *
 *                                                                                             *
 *    This routine is called as this object moves from cell to cell. When the center of the    *
 *    cell is reached, check to see if any trigger should be sprung. For moving units, reduce  *
 *    the path to the distance to the target. This forces path recalculation in an effort to   *
 *    avoid units passing each other.                                                          *
 *                                                                                             *
 * INPUT:   why   -- Specifies the circumstances under which this routine was called.          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/08/1995 JLB : Created.                                                                 *
 *   07/08/1995 JLB : Handles generic enter trigger event.                                     *
 *   07/16/1995 JLB : If next to a scanner and cloaked, then shimmer.                          *
 *=============================================================================================*/
void FootClass::Per_Cell_Process(PCPType why)
{
	Cell cell;

	if (why == PCP_END) {

		IsScattering = false;

		/*
		**	Clear any unloading flag if necessary.
		*/
		IsUnloading = false;

		if (LastAdjacencyCell != Cell(0, 0)) {
			if (Map.Cell_Region(LastAdjacencyCell) != Map.Cell_Region(PositionCell)) {
				int risk = Risk();
				HousesType owner = Owner();
				Get_Cell_Ptr()->Adjust_Threat(owner, risk);
				Map[LastAdjacencyCell].Adjust_Threat(owner, -risk);
			}
			int face;
			for (face = FACING_FIRST; face < FACING_COUNT; face++) {
				Cell c = Adjacent_Cell(LastAdjacencyCell, (FacingType)face);
				CellClass *cptr = &Map[c];
				cptr->AdjacentObjectCount--;
			}
			LastAdjacencyCell = PositionCell;
			for (face = FACING_FIRST; face < FACING_COUNT; face++) {
				Cell c = Adjacent_Cell(LastAdjacencyCell, (FacingType)face);
				CellClass *cptr = &Map[c];
				cptr->AdjacentObjectCount++;
			}
		}

		/*
		**	If adjacent to an enemy techno that has the ability to reveal a sub,
		**	then shimmer the cloaked object.
		*/
		if (Cloak == CLOAKED) {
			for (FacingType face = FACING_N; face < FACING_COUNT; face++) {
				cell = Adjacent_Cell(PositionCell, (FacingType)face);

				if (Map.In_Local_Radar(cell)) {
					TechnoClass const * techno = Map[cell].Cell_Techno();

					if (techno && !techno->House->Is_Ally(this) && (techno->TClass->IsScanner || techno->Has_Ability(ABILITY_SENSORS))) {
						Do_Shimmer();
						break;
					}
				}
			}
		}

		/*
		**	Shorten the path if the target is now within weapon range of this
		**	unit and this unit is on an attack type mission.
		*/
		int primary = What_Weapon_Should_I_Use(TarCom);
		bool inrange = false;
		FootClass const * foot = dynamic_cast<FootClass *>(TarCom);
		if (foot != NULL) {
			inrange = In_Range(foot->Likely_Coord(), primary);
		}

		if ((Mission == MISSION_RESCUE || Mission == MISSION_GUARD_AREA || Mission == MISSION_ATTACK || Mission == MISSION_HUNT) && inrange && RouteQueue.Count() == 0) {
			WeaponTypeClass const * const pwp = Get_Class_Weapon_Data(primary)->Weapon;
			bool const crane_repair = (RTTI == RTTI_UNIT && pwp != NULL)
				&& HealerSupport::Is_Crane_Repairer(true, static_cast<UnitClass const *>(this)->Class->IsTurretEquipped, Combat_Damage(primary) < 0, pwp->UseSparkParticles);
			bool nav_contact_ok = false;
			if (crane_repair && NavCom != NULL) {
				Cell const navcell = NavCom->Center_Coord().As_Cell();
				bool const water_only = Uses_Water_Surface_Only();
				bool const nav_bridge = !water_only && Map.In_Local_Radar(navcell) && Map[navcell].IsUnderBridge;
				int const nav_zone = Map.In_Local_Radar(navcell) ? Map.Get_Cell_Zone(navcell, TClass->MZone, nav_bridge) : -1;
				nav_contact_ok = Map.In_Local_Radar(navcell)
					&& ::Distance(NavCom->Center_Coord(), TarCom->Center_Coord()) <= HealerSupport::DIAGONAL_CONTACT_LEPTONS
					&& Map[navcell].Is_Clear_To_Move(TClass->Speed, false, false, nav_zone, TClass->MZone, -1, !water_only);
			}
			if (HealerSupport::Should_Abort_Path_At_Range(crane_repair, Distance(TarCom), nav_contact_ok)) {
				Assign_Destination(NULL);
				Path[0] = FACING_NONE;
			}
		}

		cell = PositionCell;
		CellClass * cellptr = &Map[cell];

		/*
		**	Trigger event associated with the player entering the cell.
		*/
		if (Cloak != CLOAKED && !Is_Ambient_Traffic_Foot(this)) {
			TagClass * tag = cellptr->Tag;
			int x = cell.X;
			int y = cell.Y;
			if (((!cellptr->IsUnderBridge && !cellptr->WasUnderBridge) || IsOnBridge) && tag != NULL) {
				tag->Spring(TEVENT_PLAYER_ENTERED, this, PositionCell);
			}

			/*
			**	Check for horizontal trigger crossing.
			*/
			if (cellptr->IsHorizontalLine) {
				for (int index = 0; index < Map.MapRect.Width; index++) {
					tag = Map[Cell(index+Map.MapRect.X, y)].Tag;
					if (tag != NULL) {
						if (tag->Is_Cross_Horizontal()) {
							tag->Spring(TEVENT_CROSS_HORIZONTAL, this, PositionCell);
						}
					}
				}
			}

			/*
			**	Check for vertical trigger crossing.
			*/
			if (cellptr->IsVerticalLine) {
				for (int index = 0; index < Map.MapRect.Height; index++) {
					tag = Map[Cell(x, index+Map.MapRect.Y)].Tag;
					if (tag != NULL) {
						if (tag->Is_Cross_Vertical()) {
							tag->Spring(TEVENT_CROSS_VERTICAL, this, PositionCell);
						}
					}
				}
			}

			/*
			**	Check for zone entry trigger events.
			*/
			for (MapTriggerID = 0; MapTriggerID < MapTags.Count(); MapTriggerID++) {
				tag = MapTags[MapTriggerID];
				if (tag != NULL) {
					if (tag->Is_Enters_Zone()) {
						if (Map.Is_Same_Cell_Zone(tag->Get_Position(), Destination_Coord().As_Cell(), TClass->MZone, Map[tag->Get_Position()].IsUnderBridge, Is_Moving_Onto_Bridge())) {
							tag->Spring(TEVENT_ENTERS_ZONE, this, Destination_Coord().As_Cell());
						}
					}
				}
			}
		}

		BuildingClass * building = cellptr->Cell_Building();
		if (building != NULL) {
			if (building->Class->IsLaserFence && building->LaserFenceFrame < 8) {
				RTTIType rtti = RTTI;
				if (rtti > RTTI_NONE && (rtti <= RTTI_AIRCRAFT || rtti == RTTI_INFANTRY) && Strength > 0) {
					Take_Damage(Strength, 0, Rule->C4Warhead, building, true, true);
				}
			}
		}

		// A unit that the triggers destroyed has left the map and does not fall.
		if (IsActive && IsOnBridge && CurrentTube < TUBE_FIRST && !Map[(Coord const &)PositionCoord].IsUnderBridge) {
			if (TClass->IsTrain && Map[(Coord const &)PositionCoord].Has_Tunnel()) {
				IsOnBridge = false;
			} else {
				Fall_From_Height();
			}
		}

		/*
		**	If any of these triggers cause this unit to be destroyed, then
		**	stop all further processing for this unit.
		*/
		if (!IsActive) return;

		if (!Map.In_Local_Radar((Cell const &)PositionCell) && Should_Delete_Off_Map()) {
			if (RTTI == RTTI_UNIT && TClass->IsHunterSeeker && TarCom != NULL && TarCom->Is_Techno() && PrimaryWeapon != NULL) {
				TechnoClass * techno = Dynamic_Cast<TechnoClass *>(TarCom);
				WeaponTypeClass * weap = PrimaryWeapon;
				WarheadTypeClass const * wh = weap->WarheadPtr;
				int damage = weap->Attack;
				techno->Take_Damage(damage, 0, wh, this, true, true);
			}
			Delete_Me();
			return;
		}

		if (IsSelected && !House->Is_Player_Control() && Map.Is_Shrouded(PositionCoord)) {
			Unselect();
		}
	}

	if (CurrentPath != PATH_NONE) {
		WaypointPathClass * path = PlayerPtr->Paths[CurrentPath];
		WaypointClass * next_waypoint = path->Get_Waypoint(NextWaypoint);
		if (next_waypoint != NULL) {
			Cell wp_cell = next_waypoint->Location;
			if (Map.DraggedWaypoint == next_waypoint) {
				wp_cell = Map.DraggedWaypointCoord;
			}
			if (WaypointOffsetCell + wp_cell != WaypointTargetCell) {
				Execute_Waypoint_Path(next_waypoint);
			}
		} else {
			CurrentPath = PATH_NONE;
			NextWaypoint = NULL;
			WaypointOffsetCell = Cell(0, 0);
			WaypointTargetCell = Cell(0, 0);
		}
	}

	BASECLASS::Per_Cell_Process(why);
}


/***************************************************************************
 * FootClass::Override_Mission -- temporarily overrides a units mission    *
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
void FootClass::Override_Mission(MissionType mission, AbstractClass * tarcom, AbstractClass * navcom)
{
	Sync_Record_Mission(*this, CurrentMission, mission, SYNC_MISSION_OVERRIDE, _ReturnAddress());

	SuspendedNavCom = NavCom;
	BASECLASS::Override_Mission(mission, tarcom, navcom);

	Assign_Destination(navcom);
}


/***************************************************************************
 * FootClass::Restore_Mission -- Restores an overridden mission            *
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
bool FootClass::Restore_Mission(void)
{
	if (BASECLASS::Restore_Mission()) {
		Assign_Destination(SuspendedNavCom);
		return(true);
	}
	return(false);
}


/***********************************************************************************************
 * FootClass::Receive_Message -- Movement related radio messages are handled here.             *
 *                                                                                             *
 *    This routine handles radio message that are related to movement. These are used for      *
 *    complex coordinated maneuvers.                                                           *
 *                                                                                             *
 * INPUT:   from     -- Pointer to the originator of this radio message.                       *
 *                                                                                             *
 *          message  -- The radio message that is being received.                              *
 *                                                                                             *
 *          param    -- The optional parameter (could be a movement destination).              *
 *                                                                                             *
 * OUTPUT:  Returns with the radio response appropriate to the message received. Usually the   *
 *          response is RADIO_ROGER.                                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/14/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
RadioMessageType FootClass::Receive_Message(RadioClass * from, RadioMessageType message, intptr_t & param)
{
	BuildingClass const * building = NULL;
	ObjectClass *object = NULL;

	switch (message) {

		/*
		**	Answers if this object is located on top of a service depot.
		*/
		case RADIO_ON_DEPOT:
			building = Map[Center_Coord()].Cell_Building();
			if (building == (RadioClass const *)from) {
				return(RADIO_ROGER);
			}
			return(RADIO_NEGATIVE);

		/*
		**	Intercept the repair request and if this object is moving, then no repair
		**	is possible.
		*/
		case RADIO_REPAIR:
			if (NavCom != NULL) return(RADIO_NEGATIVE);
			break;

		/*
		**	Something bad has happened to the object in contact with. Abort any coordinated
		**	activity with this object. Basically, ... run away! Run away!
		*/
		case RADIO_RUN_AWAY:
			if (In_Radio_Contact()) {
				if (NavCom == Contact_With_Whom()) {
					Assign_Destination(NULL);
				}
			}
			if (Mission == MISSION_SLEEP) {
				Assign_Mission(MISSION_GUARD);
				if (Ready_To_Commence()) {
					Commence();
				}
			}
			if (Mission == MISSION_ENTER) {
				Assign_Mission(MISSION_GUARD);
			}
			if (!IsRotating && NavCom == NULL) {
				Scatter(COORD_NONE, true, true);
			}
			break;

		/*
		**	Checks to see if this unit needs to move somewhere. If it is already in motion,
		**	then it doesn't need further movement instructions.
		*/
		case RADIO_NEED_TO_MOVE:
			param = (intptr_t)NavCom;
			if (NavCom == NULL || !Locomotion->Is_Moving()) {
				return(RADIO_ROGER);
			}
			return(RADIO_NEGATIVE);

		/*
		**	Radio request to move to location specified. Typically this is used
		**	for complex loading and unloading missions.
		*/
		case RADIO_MOVE_HERE:
			object = (ObjectClass *)param;
			{
				if (object != NULL && PositionCell == Cell(object->Center_Coord())) {
						return(RADIO_YEA_NOW_WHAT);
				} else {
					if (Mission == MISSION_GUARD && MissionQueue == MISSION_NONE) {
						Assign_Mission(MISSION_MOVE);
					}
					if (MissionQueue == MISSION_ENTER && Ready_To_Commence()) {
						Commence();
					}
					Assign_Destination((ObjectClass *)param);
					Shorten_Mission_Timer();
				}
			}
			return(RADIO_ROGER);

		/*
		**	Requests if this unit is trying to cooperatively load up. Typically, this occurs
		**	for passengers and when vehicles need to be repaired.
		*/
		case RADIO_TRYING_TO_LOAD:
			if (Mission == MISSION_ENTER || MissionQueue == MISSION_ENTER) {
				BASECLASS::Receive_Message(from, message, param);
				return(RADIO_ROGER);
			}
			break;
	}
	return(BASECLASS::Receive_Message(from, message, param));
}


/***********************************************************************************************
 * FootClass::Mission_Enter -- Enter (cooperatively) mission handler.                          *
 *                                                                                             *
 *    This mission handler will cooperatively coordinate the object to maneuver into the       *
 *    object it is in radio contact with. This is used by infantry when they wish to load      *
 *    into an APC as well as by vehicles when they wish to enter a repair facility.            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns the number of game ticks before this routine should be called again.       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/15/1995 JLB : Created.                                                                 *
 *   09/22/1995 JLB : Modified to handle the "on hold" condition.                              *
 *=============================================================================================*/
int FootClass::Do_MISSION_ENTER(void)
{
	/*
	**	Find out who to coordinate with. If in radio contact, then this the transporter is
	**	defined. If not in radio contact, then try the archive target value to see if that
	**	is suitable.
	*/
	TechnoClass * contact = Contact_With_Whom();

	/*
	**	Garrisoning a civilian structure: no radio contact is involved. Keep walking into the
	**	structure (InfantryClass::Per_Cell_Process performs the entry) for as long as it will
	**	still take this soldier; otherwise give up and stand guard.
	*/
	if (contact == NULL && RTTI == RTTI_INFANTRY && NavCom != NULL && NavCom->RTTI == RTTI_BUILDING) {
		BuildingClass * garrison = (BuildingClass *)NavCom;
		if (garrison->Class->CanBeOccupied && (((InfantryClass *)this)->Class->IsOccupier || ((InfantryClass *)this)->Class->IsAssaulter)) {
			if (garrison->Garrison_Entry_Type(this) == 0) {
				/*
				**	A friendly garrison that has simply filled up (the rest of the squad got
				**	in first) leaves the overflow soldier waiting beside the structure rather
				**	than wherever it happened to be when the last slot went.
				*/
				bool full = garrison->IsActive && garrison->Strength > 0 && House->Is_Ally(garrison) &&
					garrison->Cargo.How_Many() >= garrison->Max_Occupants();
				Assign_Destination(NULL);
				Cell waitcell = CELL_NONE;
				if (full) {
					waitcell = Nearby_Location(garrison);
				}
				if (full && waitcell != CELL_NONE) {
					Assign_Destination(&Map[waitcell]);
					Assign_Mission(MISSION_MOVE);
				} else {
					Assign_Mission(MISSION_GUARD);
				}
				Commence();
			} else if (!Locomotion->Is_Moving()) {
				Assign_Destination(garrison);
			}
			return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
		}
	}

	// A barracks visit holds none either: the soldier walks in until it has nothing left to give him.
	if (contact == NULL && RTTI == RTTI_INFANTRY && NavCom != NULL && NavCom->RTTI == RTTI_BUILDING && ((InfantryClass *)this)->Is_Visited_Barracks((BuildingClass *)NavCom)) {
		if (!((InfantryClass *)this)->Wants_Barracks((BuildingClass *)NavCom)) {
			bool const inside = Get_Cell_Ptr()->Cell_Building() == NavCom;
			Assign_Destination(NULL);
			Assign_Mission(MISSION_GUARD);
			Commence();
			if (inside) {
				Scatter(COORD_NONE, true, true);	// Not left standing in the doorway.
			}
		} else if (!Locomotion->Is_Moving()) {
			Assign_Destination(NavCom);
		}
		return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
	}

	// Commandeering holds no radio contact, like a garrison: InfantryClass::Per_Cell_Process climbs in on arrival.
	// A vehicle that may no longer be taken but has a seat for this soldier is left to the transport logic below.
	if (contact == NULL && RTTI == RTTI_INFANTRY && NavCom != NULL && NavCom->RTTI == RTTI_UNIT && House->Is_Human_Player()
		&& ((InfantryClass *)this)->Class->IsCommandeer && ((UnitClass *)NavCom)->Class->IsCommandeerable) {
		UnitClass * vehicle = (UnitClass *)NavCom;
		bool const can_take = vehicle->Can_Be_Commandeered_By((InfantryClass *)this);
		bool const has_seat = vehicle->Class->Max_Passengers() > 0 && vehicle->House->Is_Ally(this);
		if (can_take || !has_seat) {
			if (!can_take) {
				Assign_Destination(NULL);
				Assign_Mission(MISSION_GUARD);
				Commence();
			} else if (!Locomotion->Is_Moving()) {
				Assign_Destination(vehicle);
			}
			return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
		}
	}

	if (contact == NULL) {
		contact = Dynamic_Cast<TechnoClass *>(ArchiveTarget);
	}

	/*
	**	If in contact, then let the transporter handle the movement coordination.
	*/
	if (contact != NULL) {

		/*
		**	If the transport says to "bug off", then abort the enter mission. The transport may
		**	likely say all is 'ok' with the "RADIO ROGER", then try again later.
		*/
		if (Transmit_Message(RADIO_DOCKING, contact) != RADIO_ROGER && !IsTethered) {
			Transmit_Message(RADIO_OVER_OUT);
			Enter_Idle_Mode();
		} else {
			if (NavCom == NULL && RouteQueue.Count() > 0 ) {
				IPiggybackPtr piggy(Locomotion);
				if (piggy != NULL && piggy->Is_Ok_To_End()) {
					piggy->End_Piggyback(&Locomotion);
				}
				if (RouteQueue.Count() > 0) {
					Assign_Destination(RouteQueue[0], false);
					RouteQueue.Delete_Index(0);
				}
			}
		}

	} else {

		/*
		**	Since there is no potential object to enter, then abort this
		**	mission with some default standby mission.
		*/
		if (!Move_To_Object_Nearby()) {
			if (NavCom == NULL || NavCom->RTTI != RTTI_UNIT && NavCom->RTTI != RTTI_AIRCRAFT) {
				Enter_Idle_Mode();
			}
		}
		Commence();
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/***********************************************************************************************
 * FootClass::Assign_Destination -- Assigns specified destination to NavCom.                   *
 *                                                                                             *
 *    This routine will assign the specified target to the navigation computer. No legality    *
 *    checks are performed.                                                                    *
 *                                                                                             *
 * INPUT:   target   -- The target value to assign to the navigation computer.                 *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void FootClass::Assign_Destination(AbstractClass * target, bool)
{
	/*
	**	A reverse order ends with any other destination. Clearing the destination ends it too,
	**	except while a blocker is fought (Override_Mission), so that the unit backs on afterwards.
	*/
	if (ReverseCell != NULL && target != ReverseCell && !(target == NULL && SuspendedMission != MISSION_NONE && SuspendedNavCom == ReverseCell)) {
		ReverseCell = NULL;
	}

	AbstractClass * const prev_nav = NavCom;
	NavCom = target;

	if (NavCom != NULL) {
		if (NavCom != prev_nav) {
			TryTryAgain = PATH_RETRY;
		}
		if (ParticleSystems[ATTACHED_PARTICLE_FIRE] != NULL) {
			ParticleSystems[ATTACHED_PARTICLE_FIRE]->Delete_Me();
			ParticleSystems[ATTACHED_PARTICLE_FIRE] = NULL;
		}

		CLSID locoid;
		IPersistPtr persist(Locomotion);
		persist->GetClassID(&locoid);

		if (locoid == CLSID_HoverLocomotion && PathDelay == 0) {
			PathDelay = 1;
		}

		Coord const move_dest = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
			? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
			: NavCom->Destination_Coord();
		Locomotion->Move_To(move_dest);

	} else if (RTTI != RTTI_AIRCRAFT || (CurrentMission != MISSION_ATTACK && MissionQueue != MISSION_ATTACK) || TarCom == NULL) {
		Locomotion->Stop_Moving();
		NavCom = NULL;
	}

	/*
	**	Presume that the easiest path is tried first. As the findpath proceeds, when
	**	a failure occurs, this threshhold will be increased until path failure
	**	cannot be prevent. At this point, all movement should cease.
	*/
	IsToPathAroundBlockage = false;
	BlockagePathDelay = Rule->BlockagePathDelay;
	PathDelay = 0;
}


/***********************************************************************************************
 * FootClass::Detach_All -- Removes this object from the game system.                          *
 *                                                                                             *
 *    This routine will remove this object from the game system. This routine is called when   *
 *    this object is about to be deleted. All other objects should no longer reference this    *
 *    object in that case.                                                                     *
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
void FootClass::Detach_All(bool all)
{
	if (all) {
		if (Team && !ScenarioInit) {
			Team->Remove(this);
		}
	}

	if (!all) {
		if (In_Radio_Contact() && !House->Is_Ally(Contact_With_Whom())) {
			Transmit_Message(RADIO_OVER_OUT);
		}
	} else {
		Transmit_Message(RADIO_OVER_OUT);
	}

	BASECLASS::Detach_All(all);
}


/***********************************************************************************************
 * FootClass::Rescue_Mission -- Calls this unit to the rescue.                                 *
 *                                                                                             *
 *    This routine is called when the house determines that it should attack the specified     *
 *    target. This routine will determine if it can attack the target specified and if so,     *
 *    the amount of power it can throw at it. This returned power value is used to allow       *
 *    intelligent distribution of retaliation.                                                 *
 *                                                                                             *
 * INPUT:   target   -- The target that this object just might be assigned to attack and thus  *
 *                      how much power it can bring to bear should be returned.                *
 *                                                                                             *
 * OUTPUT:  Returns with the amount of power that this object can bring to bear against the    *
 *          potential target specified.                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int FootClass::Rescue_Mission(AbstractClass * tarcom)
{
	/*
	**	If the target specified is not legal, then it cannot be attacked. Always return
	**	zero in this case.
	*/
	if (tarcom == NULL) return(0);

	/*
	**	If the unit is already assigned to destroy the tarcom then we need
	**	to return a negative value which tells the computer to lower the
	**	desired threat rating.
	*/
	if (TarCom == tarcom) {
		return(-Risk());
	}

	/*
	**	If the unit is currently attacking a target that has a weapon then we
	**	cannot abandon it as it will destroy us if we return to base.
	*/
	if (TarCom != NULL) {
		TechnoClass * techno = Dynamic_Cast<TechnoClass *>(TarCom);
		if (techno != NULL && techno->Is_Weapon_Equipped()) {
			return(0);
		}
	}

	/*
	**	If the unit is in a harvest mission or is currently attacking
	**	something, or is not very effective, then it will be of no help
	**	at all.
	*/
	bool basedefense = Team != NULL && Team->Class->IsBaseDefense;
	if ((Team != NULL && !basedefense) || Mission == MISSION_HARVEST || !Risk()) {
		return(0);
	}

	/*
	**	Find the distance to the target modified by the range.  If the
	**	the distance is 0, then things are ok.
	*/
	int dist = Distance(tarcom) - Weapon_Range(0);
	int threat = Risk() * 1024;
	int speed = -1;
	if (dist > 0) {

		/*
		**	Next we need to figure out how fast the unit moves because this
		**	decreases the distance penalty.
		*/
		speed = std::max((unsigned)Get_Max_Speed(), (unsigned)1);

		int ratio = (speed > 0) ? std::max(dist / speed, 1) : 1;

		/*
		**	Finally modify the threat by the distance the unit is away.
		*/
		threat = std::max(threat/ratio, 1);
	}
	return(threat);
}


/***********************************************************************************************
 * FootClass::Death_Announcement -- Announces the death of a unit.                             *
 *                                                                                             *
 *    This routine is called when a unit (infantry, vehicle, or aircraft) is destroyed.        *
 *                                                                                             *
 * INPUT:   source   -- The perpetrator of this death.                                         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/01/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void FootClass::Death_Announcement(TechnoClass const * ) const
{
	MissionTrace::Log("death of %s (house %d, own %d)", TClass->IniName.c_str(), House != NULL ? (int)House->HeapID : -1, (int)IsOwnedByPlayer);
	// A borrowed craft (a support strike, a delivery that has unloaded) was never the player's to command. One shot down
	// with troops still aboard does cost him units.
	bool const borrowed = IsALoaner && !Cargo.Is_Something_Attached();
	if (!TClass->IsInsignificant && !TClass->IsSpawned && !borrowed && IsOwnedByPlayer) {
		LastRadarEventCell = Destination_Coord().As_Cell();
		VoxType line = VOX_NONE;
		if (RTTI == RTTI_UNIT) {
			UnitTypeClass const * type = static_cast<UnitClass const *>(this)->Class;
			if (type->IsToHarvest) {
				line = VOX_HARVESTER_LOST;
			} else if (Rule->Is_Base_Unit(type)) {
				line = VOX_MCV_LOST;
			} else if (type->IsEngineer) {
				line = VOX_ENGINEER_LOST;
			}
		} else if (RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(this)->Class->IsEngineer) {
			line = VOX_ENGINEER_LOST;
		}
		Speak(Extended_Voice_Or(line, VOX_UNIT_LOST));
	}
}


/***********************************************************************************************
 * FootClass::Greatest_Threat -- Fetches the greatest threat to this object.                   *
 *                                                                                             *
 *    This routine will return with the greatest threat (best target) for this object. For     *
 *    movable ground object, they won't automatically return ANY target if this object is      *
 *    cloaked. Otherwise, cloaking is relatively useless.                                      *
 *                                                                                             *
 * INPUT:   method   -- The request method (bit flags) to use when scanning for a target.      *
 *                                                                                             *
 * OUTPUT:  Returns with the best target to attack. If there is no target that qualifies, then *
 *          TARGET_NONE is returned.                                                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1995 JLB : Created.                                                                 *
 *   07/10/1996 JLB : Handles scan range limitation.                                           *
 *=============================================================================================*/
AbstractClass * FootClass::Greatest_Threat(ThreatType method, Coord const & coord, bool onlyenemy) const
{
	/*
	**	If the scan is forced to be limited, then limit the scan now.
	*/
	if (IsScanLimited) {
		method = ThreatType(method & ~THREAT_AREA);
		method = ThreatType(method | THREAT_RANGE);
	}

	if (!Stance::Acquires_Targets(Stance)) {
		return(NULL);
	}

	/*
	**	If this object can cloak, then it won't select a target automatically.
	*/
	if (House->Is_Human_Player() && (Is_Allowed_To_Recloak() || Has_Ability(ABILITY_CLOAK)) && Mission == MISSION_GUARD) {
		return(NULL);
	}

	if (!(method & (THREAT_INFANTRY|THREAT_VEHICLES|THREAT_BUILDINGS|THREAT_TIBERIUM|THREAT_CIVILIANS|THREAT_POWER|THREAT_FACTORIES|THREAT_BASE_DEFENSE))) {
		method = ThreatType(method | THREAT_GROUND);

		/*
		**	Air-to-air combat: an aircraft whose weapon can hit flying targets (Orca Fighter,
		**	Harpy) also considers enemy aircraft on a general threat scan.
		*/
		if (RTTI == RTTI_AIRCRAFT && ((AircraftClass const *)this)->Can_Engage_Air()) {
			method = ThreatType(method | THREAT_AIR);
		}
	}

	/*
	**	Perform the search for the target.
	*/
	AbstractClass * target = BASECLASS::Greatest_Threat(method, coord, onlyenemy);

	/*
	**	If no target could be located and this object is under scan range
	**	restrictions, then this restriction must be lifted now.
	*/
	if (IsScanLimited && target == NULL) {
		const_cast<FootClass*>(this)->IsScanLimited = false;
	}

	/*
	**	Return with final target found.
	*/
	return(target);
}


/***********************************************************************************************
 * FootClass::Detach -- Detaches a target from tracking systems.                               *
 *                                                                                             *
 *    This routine will detach the specified target from the tracking systems of this object.  *
 *    It will be removed from the navigation computer and any queued mission record.           *
 *                                                                                             *
 * INPUT:   target   -- The target to be removed from this object.                             *
 *                                                                                             *
 *          all      -- Is the unit really about to be eliminated? If this is true then even   *
 *                      friendly contact (i.e., radio) must be eliminated.                     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1995 JLB : Created.                                                                 *
 *   07/24/1996 JLB : Removes target from NavQueue list.                                       *
 *=============================================================================================*/
void FootClass::Detach(AbstractClass const * target, bool all)
{
	int index;

	BASECLASS::Detach(target, all);

	if (Team == target) {
		Team = NULL;
	}

	if (Member == target && all) {
		if (target != NULL) {
			Member = Member->Member;
		}
	}

	if (ArchiveTarget == target) {
		ArchiveTarget = NULL;
	}

	if (SuspendedNavCom == target) {
		SuspendedNavCom = NULL;
	}

	if (all && ApproachTarget == target) {
		ApproachTarget = nullptr;
	}

	if (all && UnreachableTarget == target) {
		UnreachableTarget = nullptr;
	}

	/*
	**	If the navigation computer is assigned to the target, then the navigation
	**	computer must be cleared.
	*/
	if (NavCom == target) {
		CellClass * cptr;
		if (all || !target->Is_Techno() || (cptr = &Map[target->Center_Coord()], !cptr->Is_Sensed(House->HeapID))) {
			NavCom = NULL;
		}
		//Restore_Mission();
	}

	/*
	**	Remove the target from the NavQueue list as well.
	*/
	for (index = 0; index < NavQueue.Count(); index++) {
		if (NavQueue[index] == target) {
			NavQueue.Delete_Index(index);
			index--;
		}
	}

	for (index = 0; index < RouteQueue.Count(); index++) {
		if (RouteQueue[index] == target) {
			RouteQueue.Delete_Index(index);
			index--;
		}
	}
}


/***********************************************************************************************
 * FootClass::Offload_Tiberium_Bail -- Fetches the Tiberium to offload per step.               *
 *                                                                                             *
 *    This routine is called when a packet/package/bail of Tiberium needs to be offloaded      *
 *    from the object. This function is overridden for those objects that can contain          *
 *    Tiberium.                                                                                *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of credits offloaded from the object.                      *
 *                                                                                             *
 * WARNINGS:   This routine must be called multiple times in order to completely offload the   *
 *             Tiberium. When this routine return 0, all Tiberium has been offloaded.          *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int FootClass::Offload_Tiberium_Bail(void)
{
	return(0);
}


/***********************************************************************************************
 * FootClass::Can_Enter_Cell -- Checks to see if the object can enter cell specified.          *
 *                                                                                             *
 *    This routine examines the specified cell to see if the object can enter it. This         *
 *    function is to be overridden for objects that could have the possibility of not being    *
 *    allowed to enter the cell. Typical objects at the FootClass level always return          *
 *    MOVE_OK.                                                                                 *
 *                                                                                             *
 * INPUT:   cell     -- The cell to examine.                                                   *
 *                                                                                             *
 *          facing   -- The direction that this cell might be entered from.                    *
 *                                                                                             *
 * OUTPUT:  Returns with the move check result type. This will be MOVE_OK if there is not      *
 *          blockage. There are various other values that represent other blockage types.      *
 *          The value returned will indicated the most severe reason why entry into the cell   *
 *          is blocked.                                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
MoveType FootClass::Can_Enter_Cell(CellClass const * cell, FacingType, int cell_height, CellClass const *, bool use_locomotor_enter_check) const
{
	if (Locomotion != NULL && use_locomotor_enter_check) {
		Cell cellnum = cell->CellID;
		return(Locomotion->Can_Enter_Cell(cellnum));
	}
	return(MOVE_OK);
}


static bool Is_Wharf_Deck(CellClass const & cell)
{
	auto const & wharves = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_WHARVES];
	int const piece = int(cell.ITType) - wharves.FirstTile;
	return(piece > 0 && piece < wharves.Room && HalfCliff::Is_Wharf_Deck(IsometricTileTypeClass::Further_Set(cell.ITType), piece));
}


/// <summary>
/// Determines if this object can step between two adjacent cells.
/// This routine is used by the Can_Enter_Cell logic to police elevation changes. The step is
/// refused unless the two cells are level, joined by a ramp, or joined by a bridge that this
/// object is permitted to travel over or under.
/// </summary>
/// <param name="current_cell">The cell being stepped out of.</param>
/// <param name="facing">The direction of travel, or FACING_NONE to merely resolve the
/// height.</param>
/// <param name="cell_height">The elevation to travel at. This is filled in with the bridge deck
/// height when the cell turns out to be spanned by one.</param>
/// <param name="onto_bridge">Set to true when the step climbs onto a bridge deck.</param>
/// <param name="adjacent_cell">The cell being stepped into, or NULL to derive it from the
/// facing.</param>
/// <returns>Returns with MOVE_OK if the step is legal, or MOVE_NO if the elevation change
/// forbids it.</returns>
MoveType FootClass::Can_Reach(CellClass const * current_cell, FacingType facing, int & cell_height, bool & onto_bridge, CellClass const * adjacent_cell) const
{
	if (adjacent_cell == NULL) {
		adjacent_cell = &Map[Adjacent_Cell(current_cell->CellID, Facing_Sub(facing, FACING_180))];
	}

	bool const water_only = Uses_Water_Surface_Only();

	if (facing != FACING_NONE) {
		if (adjacent_cell == NULL || current_cell == NULL) {
			return(MOVE_OK);
		}

		if (!water_only && Ground[LAND_WATER].Cost[TClass->Speed] == 0 && (facing & 1) && (Is_Wharf_Deck(*current_cell) || Is_Wharf_Deck(*adjacent_cell))) {
			int const level = cell_height != -1
				? cell_height
				: (adjacent_cell->Height + (adjacent_cell->IsUnderBridge && IsOnBridge ? adjacent_cell->Bridge_Height_Levels() : 0));
			auto const at_level = [level](CellClass const & cell) {
				return((cell.Height == level && cell.Land_Type() != LAND_WATER)
					|| (cell.IsUnderBridge && cell.IsBridgeTraversable && cell.Height + cell.Bridge_Height_Levels() == level));
			};
			if (!at_level(*adjacent_cell) || !at_level(*current_cell)) {
				return(MOVE_NO);
			}
			for (FacingType const side : {Facing_Sub(facing, FACING_45), Facing_Add(facing, FACING_45)}) {
				CellClass const & flank = adjacent_cell->Adjacent_Cell(side);
				if (!at_level(flank) || Can_Enter_Cell(&flank, side, level, adjacent_cell) == MOVE_NO) {
					return(MOVE_NO);
				}
			}
		}

		if (!water_only && TClass->IsTrain && (current_cell->Is_Overlay_Elevated_Rail() || adjacent_cell->Is_Overlay_Elevated_Rail())) {
			int const from_lvl = (cell_height != -1)
				? cell_height
				: (adjacent_cell->Height + ((adjacent_cell->IsUnderBridge && IsOnBridge) ? adjacent_cell->Bridge_Height_Levels() : 0));
			bool const to_has_deck = current_cell->Is_Overlay_Elevated_Rail()
				|| (current_cell->IsUnderBridge && current_cell->IsBridgeTraversable);
			if (to_has_deck) {
				int const deck_lvl = current_cell->Height + current_cell->Bridge_Height_Levels();
				if (ElevRail::Can_Train_Step_Height(from_lvl, deck_lvl)) {
					cell_height = deck_lvl;
					onto_bridge = true;
					return(MOVE_OK);
				}
			}
			if (!current_cell->Is_Overlay_Elevated_Rail()
				|| current_cell->Land_Type() == LAND_RAILROAD
				|| current_cell->Land_Type() == LAND_TUNNEL) {
				int const ground_lvl = current_cell->Height;
				if (ElevRail::Can_Train_Step_Height(from_lvl, ground_lvl)) {
					if (abs(from_lvl - ground_lvl) == 1 && !ElevRail::Is_Elevated_Ramp(adjacent_cell->Overlay)
						&& current_cell->Ramp == 0 && adjacent_cell->Ramp == 0) {
						return(MOVE_NO);
					}
					cell_height = ground_lvl;
					onto_bridge = false;
					return(MOVE_OK);
				}
			}
			return(MOVE_NO);
		}

		if (!water_only && cell_height == -1 && adjacent_cell->IsUnderBridge && (!adjacent_cell->Is_Overlay_Elevated_Rail() || TClass->IsTrain)) {
			cell_height = adjacent_cell->Height + adjacent_cell->Bridge_Height_Levels();
			if (!current_cell->IsBridgeTraversable) {
				return(MOVE_NO);
			}
		}

		int height_difference = (water_only || (adjacent_cell->IsUnderBridge && (!adjacent_cell->Is_Overlay_Elevated_Rail() || TClass->IsTrain))) ? adjacent_cell->Height : cell_height;
		int current_height = current_cell->Height;

		switch (abs(height_difference - current_height)) {
			case 0:
				if (water_only) {
					if (cell_height != -1 && cell_height != current_height) {
						return(MOVE_NO);
					}
				} else if ((!current_cell->IsUnderBridge || !current_cell->IsBridgeTraversable || !adjacent_cell->IsUnderBridge) && cell_height != -1 && cell_height != current_height) {
					return(MOVE_NO);
				}
				break;

			case 1:
				if ((height_difference - current_height) > 0) {
					if (current_cell->Ramp == 0) {
						return(MOVE_NO);
					}
				} else if (adjacent_cell->Ramp == 0) {
					return(MOVE_NO);
				}
				break;

			case BRIDGE_CELL_HEIGHT:
				if (water_only) {
					return(MOVE_NO);
				}
				if (adjacent_cell->Height == current_height - BRIDGE_CELL_HEIGHT) {
					if (cell_height != current_height) return(MOVE_NO);
					if (!adjacent_cell->IsUnderBridge || (!TClass->IsTrain && adjacent_cell->Is_Overlay_Elevated_Rail())) return(MOVE_NO);
				}
				if (current_height != adjacent_cell->Height - BRIDGE_CELL_HEIGHT) return(MOVE_OK);
				if (!current_cell->IsUnderBridge || (!TClass->IsTrain && current_cell->Is_Overlay_Elevated_Rail())) return(MOVE_NO);
				if (!current_cell->IsBridgeTraversable) return(MOVE_NO);
				onto_bridge = true;
				break;

			default:
				return(MOVE_NO);
		}
	} else {
		if (!water_only && cell_height == -1 && current_cell->IsUnderBridge && (!current_cell->Is_Overlay_Elevated_Rail() || TClass->IsTrain)) {
			cell_height = current_cell->Height + current_cell->Bridge_Height_Levels();
		}
	}
	return(MOVE_OK);
}


/***********************************************************************************************
 * FootClass::Can_Demolish -- Checks to see if this object can be sold back.                   *
 *                                                                                             *
 *    This routine determines if it is legal to sell the object back. A foot class object can  *
 *    only be sold back if it is sitting on a repair bay.                                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Was the object successfully sold back?                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/13/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Can_Demolish(void) const
{
	switch ((RTTIType)RTTI) {
		case RTTI_UNIT:
		case RTTI_AIRCRAFT:
			if (In_Radio_Contact() &&
				Contact_With_Whom()->RTTI == RTTI_BUILDING &&
				((BuildingClass *)Contact_With_Whom())->Class->IsCanUnitRepair &&
				Distance(Contact_With_Whom()->Center_Coord()) < 0x96 &&
				(RTTI != RTTI_UNIT || ((UnitClass const *)this)->CommandeeredFrom == HOUSE_NONE)) {

				return(true);
			}
			break;

		default:
			break;
	}
	return(BASECLASS::Can_Demolish());
}


/***********************************************************************************************
 * FootClass::Sell_Back -- Causes this object to be sold back.                                 *
 *                                                                                             *
 *    When an object is sold back, a certain amount of money is refunded to the owner and then *
 *    the object is removed from the game system.                                              *
 *                                                                                             *
 * INPUT:   control  -- The action to perform. The only supported action is "1", which means   *
 *                      to sell back.                                                          *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/13/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void FootClass::Sell_Back(int control)
{
	// A commandeered vehicle is on loan from the house it goes back to, so its holder cannot sell it.
	if (RTTI == RTTI_UNIT && ((UnitClass *)this)->CommandeeredFrom != HOUSE_NONE) {
		return;
	}

	if (control != 0) {
		if (House->Is_Player_Control()) {
			Speak(VOX_UNIT_SOLD);
			Sound_Effect(Rule->SellSound);
		}
		House->Refund_Money(Refund_Amount());
		Stun();
		Limbo();
		Delete_Me();
	}
}


/***********************************************************************************************
 * FootClass::Likely_Coord -- Fetches the coordinate the object will be at shortly.            *
 *                                                                                             *
 *    This routine comes in handy when determining where a travelling object will be at        *
 *    when considering the amount of time it would take for a normal unit to travel one cell.  *
 *    Using this information, an intelligent "approach target" logic can be employed.          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the coordinate the object is at or soon will be.                      *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/13/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
Coord FootClass::Likely_Coord(void) const
{
	return(Target_Coord());
}


/***********************************************************************************************
 * FootClass::Adjust_Dest -- Adjust candidate movement cell to account for formation.          *
 *                                                                                             *
 *    This routine modify the specified cell if the unit is part of a formation. The           *
 *    adjustment will take into consideration the formation relative offset from the           *
 *    (presumed) center cell specified.                                                        *
 *                                                                                             *
 * INPUT:   cell  -- The cell to presume as the desired center point of the formation.         *
 *                                                                                             *
 * OUTPUT:  Returns with the cell that should be used as the actual destination. If this       *
 *          object is part of a formation, then the cell location will be appropriately        *
 *          adjusted.                                                                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/11/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
Cell FootClass::Adjust_Dest(Cell const & cell) const
{
	return(cell);
}


/***********************************************************************************************
 * FootClass::Handle_Navigation_List -- Processes the navigation queue.                        *
 *                                                                                             *
 *    This routine will process the navigation queue. If the queue is present and valid and    *
 *    there is currently no navigation target assigned to this object, then the first entry    *
 *    of the queue will be assigned. The remaining entries will move down. If the queue is     *
 *    to be processed as a circular list, then the first entry is appended to the end.         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine might end up assigning a movement destination.                     *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void FootClass::Handle_Navigation_List(void)
{
	/*
	**	The navigation queue only needs to be processed if there is
	**	currently no navigation target for this object.
	*/
	if (NavCom == NULL && NavQueue.Count()) {
		AbstractClass * target = NavQueue[0];

		/*
		**	Check to see if the navigation queue even exists and
		**	has at least one valid entry. If it does, then process it by
		**	assigning the object's NavCom to the first entry on the list.
		*/
		if (target != NULL) {
			Assign_Destination(target);
			NavQueue.Delete_Index(0);

			/*
			**	If the navigation queue is to loop (indefinately), then append the
			**	target value from the first part to the end of the queue.
			*/
			if (IsNavQueueLoop) {
				NavQueue.Add(target);
			}
		}
	}
}


/***********************************************************************************************
 * FootClass::Queue_Navigation_List -- Add a target to the objects navigation list.            *
 *                                                                                             *
 *    This routine will append the destination target to the object's NavQueue list. After     *
 *    doing so, if the object is not doing anything important, then it will be started on      *
 *    that destination. This is functionally the same as Assign_Destination, but it stores     *
 *    the target to the NavQueue first.                                                        *
 *                                                                                             *
 * INPUT:   target   -- The movement target destination to append the queue.                   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   The queue is of finite size and any queue requests that would exceed that size  *
 *             are ignored. If there are no queue entries pending and the unit is not          *
 *             otherwise occupied, then the queue target might be carried directly into the    *
 *             NavCom.                                                                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void FootClass::Queue_Navigation_List(AbstractClass * target)
{
	if (target != NULL) {
		int count = NavQueue.Count();
		/*
		**	If the target is this object itself, then this indicates that the
		**	queue list is to be processed as a loop. Otherwise, just tack the
		**	navigation target to the end of the list.
		*/
		if (target == this && count > 0) {
			IsNavQueueLoop = true;
		} else {
			if (count == 0) {
				IsNavQueueLoop = false;
			}
			NavQueue.Add(target);
		}

		/*
		**	If this object isn't doing anything, then start acting on the
		**	navigation queue now.
		*/
		if (NavCom == NULL && Mission == MISSION_GUARD) {
			TechnoClass *tptr = Contact_With_Whom();
			if (tptr == NULL || tptr->RTTI != RTTI_BUILDING || !((BuildingClass*)tptr)->Class->IsWeaponsFactory) {
				Enter_Idle_Mode();
			}
		}
	}
}


/***********************************************************************************************
 * FootClass::Clear_Navigation_List -- Clears out the navigation queue.                        *
 *                                                                                             *
 *    This routine will clear out any values in the navigation queue. This is the preferred    *
 *    way of aborting a navigation queue for a unit. If the unit is already travelling, it     *
 *    won't be interrupted by this routine.                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This will clear the navigation list but not the navigation computer. Thus a     *
 *             unit will still travel to its current immediate destination.                    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void FootClass::Clear_Navigation_List(void)
{
	NavQueue.Clear();
}


/***********************************************************************************************
 * FootClass::Is_Allowed_To_Leave_Map -- Checks to see if it can leave the map and the game.   *
 *                                                                                             *
 *    This routine will determine if this object has permission to leave the map and thus      *
 *    leave the game. Typical objects with this permission are transports used to drop of      *
 *    reinforcements.                                                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Does this object have permission to travel off the map edge and leave the    *
 *                game?                                                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/05/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Is_Allowed_To_Leave_Map(void) const
{
	/*
	**	If the unit hasn't entered the map yet, then don't allow leave the game.
	*/
	if (!IsLocked) return(false);

	/*
	**	A unit that isn't marked as a loaner is a gift to the player. Such objects can never
	**	leave the map unless they are part of a team that gives it special permision.
	*/
	if (!TClass->IsTrain && !IsALoaner && Mission != MISSION_RETREAT && (Team == NULL || !Team->Is_Leaving_Map())) return(false);

	return(true);
}


/***********************************************************************************************
 * FootClass::Is_Recruitable -- Determine if this object is recruitable as a team members.     *
 *                                                                                             *
 *    This will examine this object to determine if it is suitable as a team recruit. Some     *
 *    objects are disqualified if they are otherwise premptively occupied.                     *
 *                                                                                             *
 * INPUT:   house -- Pointer to the house that is trying to recruit this object.               *
 *                                                                                             *
 * OUTPUT:  bool; Is this object suitable for recruitment by a team.                           *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/14/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Is_Recruitable(HouseClass const * house) const
{
	/*
	**	If not of the correct house presuasion, then recruitment is not allowed.
	*/
	if (house != NULL && house != House) {
		return(false);
	}

	/*
	**	If the object is not a playing member of the game, then don't consider it available.
	*/
	if (IsInLimbo) {
		return(false);
	}

	/*
	**	If it is already part of another team, then it is not available for
	**	general recruitment.
	*/
	if (Team != NULL) {
		return(false);
	}

	/*
	**	If it is currently in a mission the precludes recruitment into a team, then
	**	return with this information.
	*/
	if (!Is_Recruitable_Mission(Mission)) {
		return(false);
	}

	if (!IsTeamRecruitable) {
		return(false);
	}

	// Nor is a vehicle of a "new" computer on its way to a veinhole: escorts and scouts ask here, TeamClass::Can_Add asks too.
	if (AIOpportunity::On_Vein_Errand(this)) {
		return(false);
	}

	/*
	**	It was not disqualified for general team recruitment, so return that
	**	it is available.
	*/
	return(true);
}


/***********************************************************************************************
 * FootClass::Is_On_Priority_Mission -- Checks to see if this object should be given priority. *
 *                                                                                             *
 *    Some objects are on an important mission that must succeed. If the object is on such     *
 *    a mission, then it will be more aggressive in its movement action.                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is this object on a priority mission?                                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Is_On_Priority_Mission(void) const
{
	if (Mission == MISSION_ENTER) return(true);
	return(false);
}


bool FootClass::Allows_Close_Enough_Stop(void) const
{
	return(!Is_On_Priority_Mission() && (Mission == MISSION_MOVE || Mission == MISSION_GUARD_AREA));
}


/***********************************************************************************************
 * FootClass::Mission_Retreat -- Handle reatreat from map mission for mobile objects.          *
 *                                                                                             *
 *    This will try to make this mobile object leave the map. It does this by assigning a      *
 *    movement destination that is located off the edge of the map.                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Returns with the number of game frames to delay before calling this routine        *
 *          again.                                                                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/05/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
int FootClass::Do_MISSION_RETREAT(void)
{
	enum {
		FIND_EDGE,
		TRAVELLING
	};

	if (StartDelivery::Is_Held(this)) {
		return(1);
	}

	// An emptied support power drop vehicle that tunnels burrows where it stands and is removed.
	if (RTTI == RTTI_UNIT && TClass->MZone == MZONE_SUBTERANNEAN && SuperClass::Is_Support_Loaner(this) && !Cargo.Is_Something_Attached()) {
		if (In_Which_Layer() != LAYER_UNDERGROUND) {
			if (!Locomotion->Is_Moving()) {
				Cell const ahead = Adjacent_Cell(PositionCell, PrimaryFacing.Current().As_Dir8());
				Locomotion->Move_To(Map[ahead].Cell_Coord());
			}
			return(1);
		}
		Sound_Effect(Rule->DigSound, Center_Coord());
		new AnimClass(Rule->Dig, Center_Coord());
		Stun();
		Delete_Me();
		return(1);
	}

	switch (Status) {

		/*
		**	Find a suitable edge to travel to and then assign destination there.
		*/
		case FIND_EDGE:
			if (NavCom != NULL) {
				Status = TRAVELLING;
			} else {

				Cell cell(0,0);

				/*
				**	If this is part of a team, then pick the edge where the team as likely
				**	entered from.
				*/
				if (Team != NULL && Team->Class->Get_Origin() != CELL_NONE) {
					cell = Map.Calculated_Cell(House->Control.Edge, Team->Class->Get_Origin(), Center_Coord().As_Cell(), TClass->Speed);
				}

				/*
				**	If an edge hasn't been found, then try to find one that is not based on any
				**	team information.
				*/
				if (cell == CELL_NONE) {
					cell = Map.Calculated_Cell(House->Control.Edge, CELL_NONE, Center_Coord().As_Cell(), TClass->Speed);
				}

				assert(cell == Cell(0,0));		// An edge cell must be found!

				Assign_Destination(&Map[cell]);
				Status = TRAVELLING;
			}
			break;

		/*
		**	While travelling, monitor that all is proceeding according to plan.
		*/
		case TRAVELLING:
			if (NavCom == NULL) {
				Status = FIND_EDGE;
			}
			break;
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/// <summary>
/// Determines the visual character of this object.
/// The locomotor can fade or hide a burrowing object. A stealth hide from either
/// the locomotor or the cloak rules wins, so a ripple cannot betray a hidden object.
/// </summary>
/// <param name="raw">Should the check be based on the unmodified cloak condition?</param>
/// <returns>Returns with the visual character to use when displaying this object.</returns>
VisualType FootClass::Visual_Character(bool raw, HouseClass const * house) const
{
	VisualType visual = VISUAL_NORMAL;

	if (Locomotion != NULL) {
		visual = Locomotion->Visual_Character(raw);
	}
	VisualType cloak = BASECLASS::Visual_Character(raw, house);
	if (cloak == VISUAL_HIDDEN || visual == VISUAL_HIDDEN) {
		return(VISUAL_HIDDEN);
	}
	if (visual != VISUAL_NORMAL) {
		return(visual);
	}

	return(cloak);
}


/***********************************************************************************************
 * FootClass::AI -- Handle general movement AI.                                                *
 *                                                                                             *
 *    This basically just sees if this object is within weapon range of the target and if      *
 *    so, it will stop movement so that firing may commence. This prevents the occasional      *
 *    case of an attacker driving right up to the defender before firing.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/17/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void FootClass::AI(void)
{
	BASECLASS::AI();

	if (IsActive) {
		IsIdle = false;

		if (TClass->IsTiberiumHeal || Has_Ability(ABILITY_TIBERIUM_HEAL)) {
			if (Strength > 0 && HealthRatio < Rule->ConditionGreen) {
				CellClass const & cell = Map[Center_Coord()];
				if (cell.Land_Type() == LAND_TIBERIUM) {
					TiberiumType const tib_type = cell.Tiberium_Type_Here();
					bool tib_allows = true;
					int tib_amount = TiberiumHeal::USE_DEFAULT_STEP;
					if (tib_type != TIBERIUM_NONE && tib_type < Tiberiums.Count() && Tiberiums[tib_type] != NULL) {
						tib_allows = Tiberiums[tib_type]->IsTiberiumHeal;
						tib_amount = Tiberiums[tib_type]->HealAmount;
					}
					int const step = TiberiumHeal::Effective_Heal_Step(tib_allows, tib_amount, TClass->Repair_Step());
					int const interval = int(Rule->TiberiumHeal * TICKS_PER_MINUTE);
					if (step > 0 && TiberiumHeal::Is_Heal_Tick((int)Frame, interval)) {
						Strength = TiberiumHeal::Apply_Heal_Step(Strength, Techno_Type_Class()->MaxStrength, step);
					}
				}
			}
		}

		if (Locomotion != NULL && !IsSinking && !IsFalling) {
			Coord const before = PositionCoord;
			Locomotion->Process();
			if (!IsActive) {
				return;
			}
			int const walk_rate = WalkRateLogic::Sanitize_Walk_Rate(TClass->WalkRate, 1);
			bool const walker = RTTI == RTTI_UNIT && (TClass->Locomotor == CLSID_MechLocomotion || TClass->Locomotor == CLSID_WalkLocomotion);
			if (walker && (PositionCoord != before || PrimaryFacing.Is_Rotating())) {
				// Actual ground travel already includes Current_Speed, traction and Mech_Speed_Permille.
				Coord after = PositionCoord;
				after.Z = before.Z;
				int const distance = after.Distance_To(before);
				int const nominal = std::max(1, int(TClass->MaxSpeed));
				int const period = nominal * walk_rate;
				int const travel = distance > 0 ? distance : (PrimaryFacing.Is_Rotating() ? nominal : 0);
				if (travel <= CELL_LEPTON_W) {
					// Distribute fractional steps across ticks without introducing unsaved simulation state.
					int const phase = int((static_cast<unsigned long long>(Frame) * travel) % period);
					int const steps = (travel + period - 1 - phase) / period;
					int const previous = TotalFramesWalked;
					TotalFramesWalked += IsReverseDriving ? -steps : steps;
					if (steps > 0) MechPrint::Sprite_Step(*static_cast<UnitClass *>(this), previous, TotalFramesWalked);
				}
			} else if (!walker && Locomotion->Is_Moving_Now() && (Frame % walk_rate) == 0) {
				if (!IsReverseDriving) {
					TotalFramesWalked++;
				} else if (ReverseMove::Walk_Beat_Steps(Frame / walk_rate, Rule->ReverseSpeed)) {
					TotalFramesWalked--;
				}
			} else if (UnitIdle::Should_Advance(TClass->IdleRate, Locomotion->Is_Moving_Now(), static_cast<unsigned int>(Frame))) {
				IdleFrameCounter++;
			}
		}


		if ((Frame & 63) == 63 && NavCom == NULL && !IsOnBridge && Get_Cell_Ptr()->Ramp == 0 && Is_On_Elevation() && HeightAGL == 0) {
			Scatter(Coord(0,0,0), true);
		}

		IPiggybackPtr piggy(Locomotion);
		if (piggy != NULL) {
			if (piggy->Is_Ok_To_End()) {
				piggy->End_Piggyback(&Locomotion);
			}
		}

		IonBlastYDrawOffset = 0;

		if (TClass->HabitatTerms.IsLocked) {
			Habitat::AI(*this);
			if (!IsActive) {
				return;
			}
			Wildlife::AI(*this);
			if (!IsActive) {
				return;
			}
		}

		Enter_Object_Nearby();
	}

// FootClass::Per_Cell_Process does this function already.
#ifdef OBSOLETE
	if (IsActive) {
		if (!IsScattering && !IsTethered && !IsInLimbo && RTTI != RTTI_AIRCRAFT && TarCom != NULL && In_Range(TarCom)) {
			Assign_Destination(NULL);
		}
	}
#endif
}


/// <summary>
/// Draws the voxel body of this object.
/// This override shifts the draw position by whatever offset the locomotor asks for, so that
/// a bobbing or lurching locomotion carries the artwork along with it.
/// </summary>
void FootClass::Draw_Voxel(VoxelDataStruct const & voxeldata, int frame, int key, VoxelIndexClass * cache, Rect const & cliprect, Point2D const & point, Matrix3D const & matrix, int brightness, ShapeFlags_Type flags) const
{
	Matrix3D mtx = matrix;
	Point2D pt = point;

	if (Locomotion != NULL) {
		pt = Point2D(Locomotion->Draw_Point()) + point;
	}

	BASECLASS::Draw_Voxel(voxeldata, frame, key, cache, cliprect, pt, mtx, brightness, flags);
}


/// <summary>
/// Fetches the depth buffer bias to render this object with.
/// The locomotor's own adjustment is combined with the fudge factor for whatever the object
/// happens to be passing -- a column, a tunnel, a cliff or a bridge -- so that it sorts in
/// front of or behind the terrain as the type data asks.
/// </summary>
/// <returns>Returns with the amount to bias this object's depth by when it is drawn.</returns>
int FootClass::Get_Z_Adjust(void) const
{
	int adjust = 0;
	if (Locomotion != NULL) {
		adjust = Locomotion->Z_Adjust();
	}

	int column = TClass->ZFudgeColumn * Get_Z_Fudge_Column();
	int tunnel = TClass->ZFudgeTunnel * Get_Z_Fudge_Tunnel();
	int cliff = TClass->ZFudgeCliff * Get_Z_Fudge_Cliff();
	int bridge = 0;
	if (Is_Z_Fudge_Bridge()) {
		bridge = TClass->ZFudgeBridge;
	}

	int max_fudge = std::max(column, tunnel);
	max_fudge = std::max(max_fudge, cliff);
	max_fudge = std::max(max_fudge, bridge);

	adjust += BASECLASS::Get_Z_Adjust();
	adjust += max_fudge;
	return(AirClear::Scoped_Adjust(adjust));
}


/// <summary>
/// Fetches the depth gradient to render this object with.
/// The locomotor decides, so that a climbing or diving locomotion can lay its object into the
/// depth buffer at the appropriate slope. Objects without a locomotor stand upright.
/// </summary>
/// <returns>Returns with the Z gradient to use, which is ZGRAD_90DEG by default.</returns>
ZGradientType FootClass::Get_Z_Gradient(void) const
{
	if (Locomotion != NULL) {
		return(Locomotion->Z_Gradient());
	}
	return(ZGRAD_90DEG);
}


/// <summary>
/// Draws the ground shadow for this object's voxel body.
/// The locomotor has the final say over whether a shadow is appropriate at all -- a burrowed
/// or submerged object casts none -- and over where the shadow should be offset to.
/// </summary>
void FootClass::Draw_Voxel_Shadow(VoxelDataStruct const & voxeldata, int layer_index, int key, VoxelIndexClass * cache, Rect const & cliprect, Point2D const & point, Matrix3D const & matrix, bool force_cache) const
{
	if (Locomotion != NULL && Locomotion->Is_To_Have_Shadow() == (boolean)true) {
		Point2D drawpoint = point;
		if (Locomotion != NULL) {
			drawpoint = Point2D(Locomotion->Shadow_Point()) + point;
		}
		Techno_Draw_Voxel_Shadow(voxeldata, layer_index, key, cache, cliprect, drawpoint, matrix, force_cache);
	}
}


/// <summary>
/// Fetches the speed this object should be traveling at.
/// This is the type's maximum speed after the owner house's ground speed bias, any veteran
/// speed ability, and the object's current throttle have all been taken into account. A unit
/// that is carrying the flag is deliberately hobbled.
/// </summary>
/// <returns>Returns with the current speed of the object.</returns>
int FootClass::Current_Speed(void)
{
	int speed = Get_Max_Speed() * House->GroundspeedBias * SpeedBias;
	if (Has_Ability(ABILITY_FASTER)) {
		speed = VeteranLogic::Speed(speed, Rule->VeteranSpeed);
	}
	speed *= Speed;
	if (IsReverseDriving) {
		speed *= Rule->ReverseSpeed;
	}
	if (RTTI == RTTI_UNIT && ((UnitClass *)this)->Flagged != HOUSE_NONE) {
		speed /= 2;
	}
	if (Tacitus::Is_Carrier(this)) {
		speed = Tacitus::Carrier_Speed(speed);
	}
	if (speed > 0 && RTTI == RTTI_INFANTRY && HeightAGL == 0 && !IsOnBridge && Rule != NULL
		&& Rulesets::Is_Definitive() && IonStormClass::Weather_Is_Active()) {
		Cell const cur_cell = PositionCoord.As_Cell();
		if (Map.Is_Valid(cur_cell)) {
			LandType const land = Map[cur_cell].Land_Type();
			if (land != LAND_ROAD && land != LAND_WATER) {
				int const mud_pm = WeatherSurface::Mud_Speed_Permille(IonStormClass::Sim_Wetness(), Rule->MudWheelSpeedPercent);
				int const snow_pm = WeatherSurface::Snow_Speed_Permille(IonStormClass::Sim_Snow_Cover(), Rule->BlizzardOffroadSpeedPercent);
				int const traction_pm = std::min(mud_pm, snow_pm);
				if (traction_pm < 1000) {
					speed = std::max(1, (speed * traction_pm) / 1000);
				}
			}
		}
	}
	return(Wildlife::Slowed_Speed(*this, speed));
}


/// <summary>
/// Draws this object.
/// Foot objects are rendered by their derived classes, each of which knows whether it is a
/// shape or a voxel, so this override deliberately does nothing.
/// </summary>
void FootClass::Draw_It(Point2D const &, Rect const &) const
{
	// Do nothing.
}


/***********************************************************************************************
 * DriveClass::Limbo -- Prepares vehicle and then limbos it.                                   *
 *                                                                                             *
 *    This routine removes the occupation bits for the vehicle and also handles cleaning up    *
 *    any vehicle reservation bits. After this, it then proceeds with limboing the unit.       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the vehicle limboed?                                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/22/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Limbo(void)
{
	if (!IsInLimbo) {
		Cell cell = LastAdjacencyCell;
		for (FacingType face = FACING_FIRST; face < FACING_COUNT; face++) {
			Cell newcell = Adjacent_Cell(cell, face);
			CellClass * cptr = &Map[newcell];
			cptr->AdjacentObjectCount--;
		}
		Stop_Driver();
		if (Locomotion != NULL) {
			Locomotion->Mark_All_Occupation_Bits(0);
		}

		// A unit carried away by a transport would otherwise walk back to its hill post when set down.
		IsHoldingHill = false;
		ReverseCell = NULL;
		IsReverseDriving = false;
	}
	return(BASECLASS::Limbo());
}


/// <summary>
/// Lists the members every moving object carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void FootClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(CurrentPath);
	stream.Serialize(WaypointOffsetCell);
	stream.Serialize(WaypointTargetCell);
	stream.Serialize(ThreatAvoidanceCoefficient);
	stream.Serialize(TotalFramesWalked);
	stream.Serialize(LastPathingCell);
	stream.Serialize(LastAdjacencyCell);
	stream.Serialize(LastTubeCoord);
	stream.Serialize(Speed);
	stream.Serialize(SpeedBias);
	stream.Serialize(RouteQueue);
	stream.Serialize(NavCom);
	stream.Serialize(SuspendedNavCom);
	stream.Serialize(NavQueue);
	stream.Serialize(Team);
	stream.Serialize(Member);
	stream.Serialize(PatrolCell);
	stream.Serialize(Path);
	stream.Serialize(PathDelay);
	stream.Serialize(TryTryAgain);
	stream.Serialize(BaseAttackTimer);
	stream.Serialize(BlockagePathDelay);

	/*
	 * The locomotor is a COM sub-object rather than a member, so it persists itself onto
	 * the raw stream through OLE. The one being replaced is released first, since loading
	 * hands back a fresh interface pointer rather than filling this one in.
	 */
	if (stream.Is_Saving()) {
		IPersistStreamPtr persist(Locomotion);
		OleSaveToStream(persist, stream.Get_Stream());
	} else {
		if (Locomotion != NULL) {
			((ILocomotion *)Locomotion)->Release();
		}
		Locomotion.Detach();
		if (FAILED(Load_Object(stream.Get_Stream(), IID_ILocomotion, (LPVOID *)&Locomotion))) {
			stream.Fail();
		}
	}

	stream.Serialize(HeadToCoord);
	// One byte in the saves before the stamp, which is why a map's later tunnels went wrong.
	if (stream.Version() >= SaveStamps::Wide_Tube_Sight) {
		stream.Serialize(CurrentTube);
	} else {
		signed char narrow = (signed char)CurrentTube;
		stream.Serialize(narrow);
		if (stream.Is_Loading()) {
			CurrentTube = narrow;
		}
	}
	stream.Serialize(CurrentTubeDir);
	if (stream.Is_Loading() && (CurrentTube < TUBE_NONE || CurrentTube >= Tubes.Count()
		|| CurrentTubeDir < 0 || CurrentTubeDir >= ARRAY_SIZE(TubeClass::Dirs))) {
		CurrentTube = TUBE_NONE;
		CurrentTubeDir = 0;
	}
	stream.Serialize(NextWaypoint);
	stream.Serialize(IsToScatter);
	stream.Serialize(IsScanLimited);
	stream.Serialize(IsInitiated);
	stream.Serialize(IsNewNavCom);
	stream.Serialize(IsPlanningToLook);
	stream.Serialize(IsDeploying);
	stream.Serialize(IsFiring);
	stream.Serialize(IsRotating);
	stream.Serialize(IsUnloading);
	stream.Serialize(IsNavQueueLoop);
	stream.Serialize(IsScattering);
	stream.Serialize(IsIdle);
	stream.Serialize(IonBlastYDrawOffset);
	stream.Serialize(IsCrushing);
	stream.Serialize(IsOccupyingCell);
	stream.Serialize(IsToPathAroundBlockage);
	stream.Serialize(IsDroppedFromTeam);
	if (stream.Version() >= 0x000207) {
		stream.Serialize(IsHoldingHill);
		stream.Serialize(HillPost);
	} else if (stream.Is_Loading()) {
		IsHoldingHill = false;
		HillPost = Cell(0, 0);
	}
	if (stream.Version() >= 0x000210) {
		stream.Serialize(ApproachTarget);
		stream.Serialize(ApproachUnreachableFrame);
		stream.Serialize(ApproachCheckFrame);
		stream.Serialize(UnreachableTarget);
		stream.Serialize(UnreachableFrame);
	} else if (stream.Is_Loading()) {
		ApproachTarget = nullptr;
		ApproachUnreachableFrame = -1;
		ApproachCheckFrame = 0;
		UnreachableTarget = nullptr;
		UnreachableFrame = 0;
	}
	if (stream.Version() >= 0x000211) {
		stream.Serialize(AttackOrderFrame);
		stream.Serialize(EscortGroupFrame);
		stream.Serialize(EscortPost);
	} else if (stream.Is_Loading()) {
		AttackOrderFrame = -1;
		EscortGroupFrame = -1;
		EscortPost = Cell(0, 0);
	}
	if (stream.Version() >= 0x000218) {
		stream.Serialize(ReverseCell);
		stream.Serialize(IsReverseDriving);
	} else if (stream.Is_Loading()) {
		ReverseCell = nullptr;
		IsReverseDriving = false;
	}
	if (stream.Version() >= 0x00022D) {
		stream.Serialize(DefencePost);
	} else if (stream.Is_Loading()) {
		DefencePost = Cell(0, 0);
	}
	if (stream.Version() >= SaveStamps::Unit_Stances) {
		stream.Serialize(Stance);
		if (stream.Is_Loading() && !Stance::Is_Valid(Stance)) {
			Stance = STANCE_GUARD;
		}
	} else if (stream.Is_Loading()) {
		Stance = STANCE_GUARD;
	}
	if (stream.Version() >= SaveStamps::Healer_Escort_Cohort) {
		stream.Serialize(EscortCohort);
	} else if (stream.Is_Loading()) {
		EscortCohort = -1;
	}
	if (stream.Version() >= SaveStamps::Habitats) {
		stream.Serialize(HabitatHome);
		stream.Serialize(HabitatStray);
		stream.Serialize(WildBorn);
		stream.Serialize(WildQuiet);
		stream.Serialize(WildStrikes);
		stream.Serialize(WildIsFleeing);
		stream.Serialize(WildIsDrying);
		stream.Serialize(WildSlowUntil);
		stream.Serialize(WildSlowPercent);
	} else if (stream.Is_Loading()) {
		HabitatHome = Cell(0, 0);
		HabitatStray = 0;
		WildBorn = WildQuiet = WildStrikes = WildSlowUntil = WildSlowPercent = 0;
		WildIsFleeing = WildIsDrying = false;
	}
	if (stream.Version() >= SaveStamps::Turns_Posts_Pads) {
		stream.Serialize(GuardOrigin);
		stream.Serialize(GuardChased);
	} else if (stream.Is_Loading()) {
		GuardOrigin = Cell(0, 0);
		GuardChased = false;
	}
	if (stream.Is_Loading()) {
		OrderGroupFrame = -1;
	}
}


/// <summary>
/// Fetches the display layer this object belongs in.
/// The locomotor makes this decision, since it is the part that knows whether the object is
/// currently on the ground, in the air, or under it.
/// </summary>
/// <returns>Returns with the layer this object should be rendered in.</returns>
LayerType FootClass::In_Which_Layer(void) const
{
	return(Locomotion->In_Which_Layer());
}


/// <summary>
/// Sets this object's location on the map.
/// This routine will lift the object off the map before moving it and set it back down
/// afterward, so that the cells it is recorded as occupying stay correct.
/// </summary>
void FootClass::Set_Coord(Coord const & coord)
{
	if (IsDown) {
		Mark(MARK_UP);
		BASECLASS::Set_Coord(coord);
		Mark(MARK_DOWN);
	} else {
		BASECLASS::Set_Coord(coord);
	}
}


/// <summary>
/// Attaches a drop pod locomotor to this object.
/// This routine piggybacks a ballistic locomotor onto whatever the object was using, so
/// that it can be dropped from orbit. The original locomotor takes over again once the
/// descent is finished.
/// </summary>
void FootClass::Link_DropPod(void)
{
	ILocomotionPtr locomotion = Locomotion;
	ILocomotionPtr ballistic = Create_Locomotor(CLSID_BallisticLocomotion);
	ballistic->Link_To_Object(this);
	IPiggybackPtr piggy(ballistic);
	piggy->Begin_Piggyback(locomotion);
	Locomotion = ballistic;

}


/// <summary>
/// Is this object driving after a target that is on the move and still out of range (chasemomentum.h)?
/// </summary>
bool FootClass::Is_Chasing_Mover(void) const
{
	if (TarCom == NULL || NavCom == NULL || NavCom == TarCom) {
		return(false);
	}
	FootClass * quarry = dynamic_cast<FootClass *>(TarCom);
	if (quarry == NULL || !quarry->IsActive || quarry->IsInLimbo) {
		return(false);
	}
	bool const moving = quarry->Locomotion->Is_Moving_Now() != 0;
	return(ChaseMomentum::Keeps_Speed(moving, moving && In_Range(TarCom, What_Weapon_Should_I_Use(TarCom))));
}


/// <summary>
/// Can this object leap cliffs? Vehicles with CliffLeap=down, both or yes on the Drive or Hover locomotor do.
/// </summary>
bool FootClass::Can_Cliff_Leap(void) const
{
	if (RTTI != RTTI_UNIT || TClass->MZone == MZONE_NONE) {
		return(false);
	}
	UnitTypeClass const * type = static_cast<UnitTypeClass const *>(TClass);
	return(type->IsCliffLeap && type->CliffLeapLevels > 0 && !type->IsTrain
		&& (type->Locomotor == CLSID_DriveLocomotion || type->Locomotor == CLSID_HoverLocomotion || Is_Wheeled_Locomotion(type->Locomotor)));
}


/// <summary>
/// Can this object get from one cell to the other with cliff leaps? Always false for an object that cannot leap.
/// A type that only drops (CliffLeap=down) reaches lower ground only, never the top of a cliff from its foot.
/// </summary>
bool FootClass::Cliff_Leap_Reaches(Cell const & from, Cell const & to, bool from_bridge, bool to_bridge) const
{
	if (!Can_Cliff_Leap()) {
		return(false);
	}
	UnitTypeClass const * type = static_cast<UnitTypeClass const *>(TClass);
	return(Map.Is_Same_Leap_Zone(from, to, TClass->MZone, type->CliffLeapLevels, type->IsCliffLeapUp, from_bridge, to_bridge));
}


/// <summary>
/// Starts the next leap when this object stands on its take-off cell with no path left. A friendly unit on the
/// landing cell is asked to move and the leap waits for it.
/// </summary>
/// <param name="destination">Where the object is ultimately going.</param>
/// <returns>bool; Did a leap start or is one waiting for the landing to clear?</returns>
bool FootClass::Is_Cliff_Leaping(void) const
{
	if (Locomotion == NULL) {
		return(false);
	}
	IPersistPtr loco(Locomotion);
	CLSID clsid;
	loco->GetClassID(&clsid);
	return(clsid == CLSID_LeapLocomotion);
}


bool FootClass::Cliff_Leap_From_Here(Coord const & destination)
{
	if (!Can_Cliff_Leap() || Is_Cliff_Leaping() || destination == COORD_NONE || IsInLimbo || IsOnBridge || !IsDown) {
		return(false);
	}
	Cell const here = Get_Cell();
	Cell const goal = destination.As_Cell();
	if (here == goal) {
		return(false);
	}
	int edge_count = 0;
	if (Map.Cliff_Leap_Edges_At(here, edge_count) == NULL || edge_count == 0) {
		return(false);
	}

	Cell landing;
	FacingType workpath[PATH_LENGTH_MAX + 1];
	workpath[0] = FACING_NONE;
	PathStruct * path = Search.Find_Path(here, goal, this, workpath, -1, MZONE_NONE, AStarClass::AVOIDANCE_NONE);
	bool found_leap = (path != NULL && path->Length >= 2 && workpath[0] == FACING_COUNT && Search.First_Leap_Landing(here, landing));
	if (!found_leap) {
		return(false);
	}

	CellClass * cptr = &Map[landing];
	if (cptr->Cell_Building() != NULL) {
		return(false);
	}
	TechnoClass * blocker = cptr->Cell_Techno(Point2D(0, 0), false, this);
	if (blocker != NULL) {
		if (blocker->Is_Foot() && House->Is_Ally(blocker)) {
			FootClass const * other = static_cast<FootClass const *>(blocker);
			if (other->NavCom == NULL) {
				cptr->Incoming(PositionCoord, true, true);
			}
			return(true);
		}
		return(false);
	}
	std::fill(std::begin(Path), std::end(Path), FACING_NONE);
	int const copy_len = std::clamp(path->Length - 1, 0, ARRAY_SIZE(Path));
	if (copy_len > 0) {
		memcpy(&Path[0], &workpath[1], size_t(copy_len) * sizeof(Path[0]));
	}
	Link_Cliff_Leap(cptr->Cell_Coord());
	return(true);
}


/// <summary>
/// Lends this object the leap locomotor for one leap to the coordinate. Its own locomotor takes over on landing.
/// </summary>
void FootClass::Link_Cliff_Leap(Coord const & to)
{
	ILocomotionPtr locomotion = Locomotion;
	ILocomotionPtr leap = Create_Locomotor(CLSID_LeapLocomotion);
	leap->Link_To_Object(this);
	IPiggybackPtr piggy(leap);
	piggy->Begin_Piggyback(locomotion);
	Locomotion = leap;

	LeapLocomotionClass * leaper = dynamic_cast<LeapLocomotionClass *>(leap.GetInterfacePtr());
	if (leaper != NULL) {
		leaper->Launch(to);
	}
	DebugString("[CLIFFLEAP] frame=%d %s #%d leaps %d,%d -> %d,%d\n", (int)Frame, TClass->Name(), Fetch_ID(),
		(int)Get_Cell().X, (int)Get_Cell().Y, (int)to.As_Cell().X, (int)to.As_Cell().Y);
}


bool FootClass::Is_Knocked_Back(void) const
{
	if (Locomotion == NULL) {
		return(false);
	}
	IPersistPtr loco(Locomotion);
	CLSID clsid{};
	return(loco != NULL && SUCCEEDED(loco->GetClassID(&clsid)) && clsid == CLSID_KnockbackLocomotion);
}


bool FootClass::Link_Knockback(InfantryPhysics::KnockbackState const & state, int source_house, int source_id)
{
	if (RTTI != RTTI_INFANTRY || !IsActive || IsInLimbo || !IsDown || CurrentTube >= TUBE_FIRST || Locomotion == NULL) {
		return(false);
	}
	InfantryClass * inf = static_cast<InfantryClass *>(this);
	if (inf->Class != NULL && inf->Class->IsJumpJet && HeightAGL > 16) {
		return(false);
	}
	IPersistPtr loco(Locomotion);
	CLSID clsid{};
	if (loco == NULL || FAILED(loco->GetClassID(&clsid))) {
		return(false);
	}
	if (clsid == CLSID_BallisticLocomotion || clsid == CLSID_LeapLocomotion) {
		return(false);
	}
	if (clsid == CLSID_KnockbackLocomotion) {
		KnockbackLocomotionClass * active = dynamic_cast<KnockbackLocomotionClass *>(Locomotion.GetInterfacePtr());
		if (active == NULL) {
			return(false);
		}
		active->Reimpulse(state, source_house, source_id);
		return(true);
	}

	Coord resume_dest = Locomotion->Destination();
	if (resume_dest == COORD_NONE && NavCom != NULL) {
		resume_dest = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
			? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
			: NavCom->Destination_Coord();
	}
	if (inf->MoveFireCell != nullptr && state.Mode != InfantryPhysics::MODE_NUDGE) {
		if (NavCom == NULL) {
			NavCom = inf->MoveFireCell;
		}
		if (resume_dest == COORD_NONE) {
			resume_dest = inf->MoveFireCell->Destination_Coord();
		}
	}
	// Clear both current and reserved sub-cell occupy bits before the piggyback locomotor lifts the soldier.
	Clear_Occupy_Bit(PositionCoord);
	Locomotion->Mark_All_Occupation_Bits(MARK_UP);
	Locomotion->Force_Immediate_Destination(COORD_NONE);
	Locomotion->Stop_Moving();
	IsFiring = false;
	if (state.Mode != InfantryPhysics::MODE_NUDGE) {
		inf->MoveFireCell = nullptr;
		inf->IsMoveFireShot = false;
	}

	ILocomotionPtr prev = Locomotion;
	ILocomotionPtr kb = Create_Locomotor(CLSID_KnockbackLocomotion);
	if (kb == NULL) {
		Set_Occupy_Bit(PositionCoord);
		return(false);
	}
	kb->Link_To_Object(this);
	IPiggybackPtr piggy(kb);
	piggy->Begin_Piggyback(prev);
	Locomotion = kb;

	KnockbackLocomotionClass * kbl = dynamic_cast<KnockbackLocomotionClass *>(kb.GetInterfacePtr());
	if (kbl != NULL) {
		kbl->Launch(state, source_house, source_id, resume_dest);
	}
	return(true);
}


/// <summary>
/// Handles an idle object that may be sitting on a repair dock.
/// This routine is called when the object has run out of orders. It drops the object into
/// its idle mode, but withholds the automatic advance to the next waypoint when the object
/// is deliberately entering a building that can repair it.
/// </summary>
/// <returns>bool; Did the object pick up further orders instead of falling idle?</returns>
bool FootClass::Is_Docked_For_Repair(void)
{
	if (NavCom == NULL && TarCom == NULL) {
		TechnoClass * whom = Contact_With_Whom();
		BuildingClass * bptr = NULL;
		if (whom != NULL && whom->RTTI == RTTI_BUILDING) {
			bptr = (BuildingClass *)whom;
		}
		bool going_to_repair = (CurrentMission == MISSION_ENTER && bptr != NULL && bptr->Class->IsCanUnitRepair);
		return(Enter_Idle_Mode(false, going_to_repair == false));
	}
	return(false);
}


void FootClass::Resume_Destination_After_Stun(void)
{
	if (Locomotion == NULL || NavCom == NULL) {
		return;
	}

	Coord const nav_coord = (NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(NavCom)->Is_Multi_Dock())
		? static_cast<BuildingClass const *>(NavCom)->Docking_Coord_For(this)
		: NavCom->Destination_Coord();
	if (nav_coord == COORD_NONE) {
		return;
	}

	CLSID locoid = CLSID_NULL;
	IPersistPtr persist(Locomotion);
	if (persist != NULL) {
		persist->GetClassID(&locoid);
	}

	MissionType const effective = (MissionQueue != MISSION_NONE) ? MissionQueue : CurrentMission;
	bool const mission_allows_move =
		effective != MISSION_NONE
		&& effective != MISSION_UNLOAD
		&& effective != MISSION_SLEEP
		&& effective != MISSION_STOP
		&& effective != MISSION_STICKY
		&& effective != MISSION_DECONSTRUCTION;

	Coord const loco_dest = Locomotion->Destination();
	MoveRecovery::StunResumeInput input;
	input.ActiveAndAlive = IsActive && !IsInLimbo && Strength > 0;
	input.Immobilized = Is_Immobilized();
	input.HasNavCom = true;
	input.IsPowered = Locomotion->Is_Powered();
	input.IonBlocked = Locomotion->Is_Ion_Sensitive() && IonStormClass::Is_Ion_Storm_Active();
	input.MissionAllowsMove = mission_allows_move;
	input.IsJumpjet = (locoid == CLSID_JumpjetLocomotion);
	input.IsTunnel = (locoid == CLSID_TunnelLocomotion);
	input.LocoIsMoving = (Locomotion->Is_Moving() != FALSE);
	input.DestIsNone = (loco_dest == COORD_NONE);
	input.NavDiffersFromDest = (loco_dest == COORD_NONE || loco_dest.As_Cell() != nav_coord.As_Cell());

	if (!MoveRecovery::Should_Resume_After_Stun(input)) {
		return;
	}

	if (!Locomotion->Is_Moving_Now() || Path[0] == FACING_NONE) {
		Path[0] = FACING_NONE;
		PathDelay = 0;
	}
	Locomotion->Move_To(nav_coord);
}


/// <summary>
/// Stops whatever animation goes with this object's movement.
/// Derived classes override this routine to halt their walking or turning artwork when the
/// object comes to rest. At this level there is nothing to stop.
/// </summary>
void FootClass::Stop_Movement_Animation(void)
{
	//nothing
}


/// <summary>
/// Can this object reach where the other object is headed?
/// This routine is a convenience for the zone test. It compares against the other object's
/// destination rather than where it happens to be standing at this instant.
/// </summary>
/// <returns>bool; Are the two in the same movement zone?</returns>
bool FootClass::Is_In_Same_Zone_As(ObjectClass const * object) const
{
	return(Is_In_Same_Zone(object->Destination_Coord().As_Cell()));
}


/// <summary>
/// Adds this object's movement state to the consistency check.
/// This routine is used by the network code to prove that every machine agrees about where
/// this object is going and what it is doing on the way.
/// </summary>
void FootClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(ThreatAvoidanceCoefficient);
	crc(LastPathingCell.Length());
	crc(LastTubeCoord.Length());
	crc(Speed);
	crc(SpeedBias);
	if (NavCom != NULL) crc(NavCom->Fetch_ID());
	if (SuspendedNavCom != NULL) crc(SuspendedNavCom->Fetch_ID());
	if (Team != NULL) crc(Team->Fetch_ID());
	if (Member != NULL) crc(Member->Fetch_ID());
	crc((int)PathDelay);
	crc(TryTryAgain);
	crc((int)BaseAttackTimer);
	crc(HeadToCoord.Length());
	crc(CurrentTube);
	crc(CurrentTubeDir);
	crc(IsScanLimited);
	crc(IsInitiated);
	crc(IsNewNavCom);
	crc(IsPlanningToLook);
	crc(IsDeploying);
	crc(IsFiring);
	crc(IsRotating);
	crc(IsUnloading);
	crc(IsNavQueueLoop);
	crc(IsScattering);
	crc(IsIdle);
	crc(IonBlastYDrawOffset);
	crc(IsHoldingHill);
	crc(ApproachUnreachableFrame);
	crc(AttackOrderFrame);
	crc(EscortGroupFrame);
	if (EscortCohort >= 0) crc(EscortCohort);

	// Added only while set, so a unit that never reverses leaves the check as it was.
	if (ReverseCell != NULL) crc(ReverseCell->Fetch_ID());
	if (IsReverseDriving) crc(IsReverseDriving);
	if (DefencePost != Cell(0, 0)) {
		crc(DefencePost.X);
		crc(DefencePost.Y);
	}
	if (TClass->HabitatTerms.IsLocked) {
		crc(HabitatHome.X);
		crc(HabitatHome.Y);
		crc(HabitatStray);
		crc(WildBorn);
		crc(WildQuiet);
		crc(WildStrikes);
		crc(WildIsFleeing);
		crc(WildIsDrying);
	}
	if (WildSlowUntil != 0) {
		crc(WildSlowUntil);
		crc(WildSlowPercent);
	}
	if (Stance != STANCE_GUARD) crc((int)Stance);
	if (Locomotion != NULL) {
		IPersistPtr loco(Locomotion);
		CLSID loco_id{};
		if (loco != NULL && SUCCEEDED(loco->GetClassID(&loco_id))) {
			if (loco_id == CLSID_LeapLocomotion) {
				static_cast<LeapLocomotionClass const *>(static_cast<ILocomotion *>(Locomotion))->Compute_CRC(crc);
			} else if (loco_id == CLSID_KnockbackLocomotion) {
				static_cast<KnockbackLocomotionClass const *>(static_cast<ILocomotion *>(Locomotion))->Compute_CRC(crc);
			} else if (loco_id == CLSID_JumpjetLocomotion) {
				static_cast<JumpjetLocomotionClass const *>(static_cast<ILocomotion *>(Locomotion))->Compute_CRC(crc);
			} else if (loco_id == CLSID_HoverLocomotion) {
				static_cast<HoverLocomotionClass const *>(static_cast<ILocomotion *>(Locomotion))->Compute_CRC(crc);
			}
		}
	}
}


/// <summary>
/// Can this object cloak itself again?
/// Some objects are forbidden from cloaking while they are still under way, so they must
/// come to a halt before they can disappear.
/// </summary>
/// <returns>bool; Is the object allowed to recloak?</returns>
bool FootClass::Is_Allowed_To_Recloak(void) const
{
	return(CloakRules::Foot_Allowed_To_Recloak(
		BASECLASS::Is_Allowed_To_Recloak(),
		TClass->IsCloakStop,
		Locomotion != NULL && Locomotion->Is_Moving()));
}


/// <summary>
/// Fetches the location this object is traveling toward.
/// An object making its way through a tunnel reports the tunnel exit, since that is where
/// it will surface. An object with nowhere to be reports its own center.
/// </summary>
/// <returns>Returns with the coordinate being headed for.</returns>
Coord FootClass::Destination_Coord(void) const
{
	if (CurrentTube >= TUBE_FIRST) {
		Cell exit = Tubes[CurrentTube]->Exit;
		return(exit.As_Coord());
	} else {
		Coord tmp = Locomotion->Head_To_Coord();
		Coord head_to = tmp;
		if (head_to != COORD_NONE) {
			return(head_to);
		}
		return(Center_Coord());
	}
}


/// <summary>
/// Handles this object changing hands.
/// This routine remembers where the object was standing at the moment it was captured, so
/// that its adjacency tracking remains valid under the new owner.
/// </summary>
/// <returns>bool; Was the object captured?</returns>
bool FootClass::Captured(HouseClass * newowner)
{
	if (BASECLASS::Captured(newowner)) {
		if (!In_Air()) {
			LastAdjacencyCell = PositionCell;
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Is this object considered slow?
/// Slow is meant in the slow-witted sense. A team that has IsGuardSlower set will tweak
/// itself to better guard the members that answer true -- typically the unarmed, the
/// unpromotable, and anything that would rather deploy than fight.
/// </summary>
/// <returns>bool; Is the object considered slow?</returns>
bool FootClass::Is_Considered_Slow(void)
{
	/*
	 * Slow is used in slow-witted sense here.
	 * When a unit that is considered "slow" is part of a team which has IsGuardSlower set,
	 * the team gets tweaked to better guard this unit.
	 */

	if (Get_Class_Weapon_Data(0) == NULL) {
		return(true);
	}
	if (TClass->Level == -1) {
		return(true);
	}
	if (TClass->DeploysInto != NULL) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Handles this object being unable to make any progress.
/// This routine gives a hunting object the chance to forget its orders and look for
/// something else to do, rather than grinding away against whatever is in its path.
/// </summary>
void FootClass::On_Movement_Blocked(void)
{
	if (Mission == MISSION_HUNT) {
		Assign_Target(NULL);
		Assign_Destination(NULL);
	}
}


/// <summary>
/// Draws the lines that show this object's current orders: the firing point to the target,
/// the object to the far end of its route, and on through every queued destination. They
/// appear for a short while after an order, while the queue-move key is held, or always
/// when UI.INI asks for that.
/// </summary>
void FootClass::Draw_Action_Line(void) const
{
	if (!TarCom && !NavCom) {
		return;
	}

	bool queueing = Keyboard->Down(Options.KeyQueueMove1) || Keyboard->Down(Options.KeyQueueMove2) || Hud_Queue_Move();
	if (!UIControls.IsAlwaysShowActionLines && ActionLineTimer.Value() <= 0 && !queueing) {
		return;
	}

	if (TarCom != NULL) {
		Draw_Action_Line_Segment(*CompositeSurface, Action_Spot_Middle(this, Turret_Coord()), Action_Spot_Middle(TarCom, TarCom->As_Coord()), UIControls.Target_Line_Style(), 3, 4, 64);
	}

	if (NavCom != NULL) {
		AbstractClass * destination = RouteQueue.Count() ? RouteQueue[RouteQueue.Count() - 1] : NavCom;
		Draw_Action_Line_Segment(*CompositeSurface, Action_Spot_Middle(this, PositionCoord), Action_Line_Spot(destination), UIControls.Movement_Line_Style(), 3, 4, 128);

		if (UIControls.IsShowNavComQueueLines) {
			Draw_Navigation_Queue_Lines(destination);
		}
	}
}


/// <summary>
/// Draws the queued destinations as a chain of lines that starts at the destination given.
/// </summary>
void FootClass::Draw_Navigation_Queue_Lines(AbstractClass const * from) const
{
	ActionSpot start = Action_Line_Spot(from);
	for (int index = 0; index < NavQueue.Count(); index++) {
		AbstractClass * target = NavQueue[index];
		if (target != NULL) {
			ActionSpot const end = Action_Line_Spot(target);
			Draw_Action_Line_Segment(*CompositeSurface, start, end, UIControls.Navigation_Queue_Line_Style(), 3, 4, 128);
			start = end;
		}
	}
}


/// <summary>
/// Fetches how strongly this object should steer around danger.
/// This routine is used by the path finder when weighting the threat of the regions it
/// passes through. A team that has been told to avoid threats forces its members to the
/// maximum avoidance.
/// </summary>
/// <returns>Returns with the avoidance coefficient, where zero ignores threats entirely.</returns>
double FootClass::Threat_Avoidance_Value(void) const
{
	if (Team != NULL && Team->Class->AvoidThreats) {
		return(1.0);
	}
	return(ThreatAvoidanceCoefficient);
}


/// <summary>
/// Should this object be quietly removed once it wanders off the map?
/// This routine is consulted as objects reach the edge of the world. A team member only
/// qualifies once its team is actually leaving, and a train is spared while its destination
/// is still within the local view.
/// </summary>
/// <returns>bool; Should the object be deleted?</returns>
bool FootClass::Should_Delete_Off_Map(void)
{
	if (!IsLocked) {
		return(false);
	}
	if (Team != NULL && !Team->Is_Leaving_Map()) {
		return(false);
	}
	if (TClass->IsTrain) {
		if (!Map.In_Radar(PositionCell)) {
			return(true);
		}
		if (NavCom != NULL) {
			Cell const nav_cell = NavCom->Destination_Coord().As_Cell();
			if (Map.In_Local_Radar(nav_cell)) {
				return(false);
			}
			if (Map.In_Radar(nav_cell) && PositionCell != nav_cell) {
				return(false);
			}
		}
	}
	return(true);
}


/// <summary>
/// Assigns this object to one of the player's waypoint paths.
/// This routine is used when a recorded path is handed to the object, and also to clear
/// that assignment again.
/// </summary>
/// <param name="path">The path to follow, or PATH_NONE to clear the assignment.</param>
/// <param name="index">The waypoint within the path to head for first.</param>
void FootClass::Set_Waypoint_Path(PathType path, char index)
{
	if (path != PATH_NONE) {
		CurrentPath = path;
		NextWaypoint = index;
		WaypointClass *wpc = PlayerPtr->Paths[path]->Get_Waypoint(index);
		WaypointTargetCell = wpc->Location.As_Cell();
	} else {
		CurrentPath = PATH_NONE;
		NextWaypoint = 0;
		WaypointTargetCell = Cell(0,0);
	}
	WaypointOffsetCell = Cell(0,0);
}


/// <summary>
/// Carries out the order recorded at a waypoint.
/// This routine performs the same click the player would have performed on the waypoint's
/// cell, shifting the order to a nearby reachable cell when the waypoint itself is occupied
/// or cannot be walked to directly. A waypoint that cannot be acted upon at all abandons
/// the path.
/// </summary>
/// <param name="waypoint">The waypoint to act upon. A NULL waypoint abandons the path.</param>
void FootClass::Execute_Waypoint_Path(WaypointClass * waypoint)
{
	bool action_succeeded = false;

	if (IsOnPatrol) {
		IsOnWaypointPatrol = true;
	}

	if (waypoint != NULL) {
		PlayerPtr->Fetch_Waypoint_Data(waypoint, CurrentPath, NextWaypoint);

		Coord waypoint_coord = waypoint->Location;
		ObjectClass * occupying_object = Map[waypoint_coord].Cell_Occupier();
		TechnoClass * occupying_techno = Dynamic_Cast<TechnoClass *>(occupying_object);

		WaypointTargetCell = waypoint_coord;

		bool was_voice_allowed = AllowVoice;
		AllowVoice = false;

		Cell waypoint_cell = waypoint_coord;

		ActionType waypoint_action = ACTION_NONE;
		Cell waypoint_offset;
		Cell adjusted_waypoint;
		CellClass * adjusted_cell = NULL;
		CellClass * waypoint_map_cell = NULL;
		ActionType adjusted_action = ACTION_NONE;
		int waypoint_zone = -1;
		int adjusted_zone = -1;
		int destination_zone = -1;
		MoveType entry_result = MOVE_OK;
		int walk_distance_limit = 0;
		bool is_direct_waypoint = true;
		bool should_click_occupier = false;

		if (occupying_techno != NULL) {
			BuildingClass * building;
			bool needs_repair;
			bool needs_reload;
			bool is_allied_building;

			ActionType occupier_action = What_Action(occupying_object, true);

			if (PlayerPtr->Is_Ally(occupying_techno->House)) {
				if (occupying_techno->RTTI == RTTI_BUILDING) {
					building = (BuildingClass *)occupying_techno;

					needs_repair = (building->Class->IsCanUnitRepair &&
						Strength < (int)TClass->MaxStrength &&
						RTTI != RTTI_INFANTRY);

					needs_reload = (building->Class->IsCanUnitReload &&
						Ammo < TClass->MaxAmmo &&
						Ammo != -1);

					is_allied_building = building->House->Is_Ally(PlayerPtr);

					if ((needs_repair || needs_reload) &&
						is_allied_building &&
						occupier_action != ACTION_SELECT &&
						occupier_action != ACTION_TOGGLE_SELECT) {
						should_click_occupier = true;
					}
				}
			} else if (occupier_action != ACTION_TOGGLE_SELECT &&
					   occupier_action != ACTION_SELECT &&
					   occupier_action != ACTION_MOVE &&
					   occupier_action != ACTION_NOMOVE) {
				should_click_occupier = true;
			}

			if (!should_click_occupier) {
				/*
				 * The waypoint cell is occupied but the occupier wasn't clicked on.
				 * Try to shift the waypoint to a reachable nearby cell, then carry
				 * on with the normal waypoint processing.
				 */
				Cell nearby_cell = Map.Nearby_Location(
					waypoint_cell,
					TClass->Speed,
					Map.Get_Cell_Zone(waypoint_cell, TClass->MZone, Foot_Targets_Bridge(this, Map[waypoint_cell])),
					TClass->MZone,
					false,
					Point2D(1, 1),
					false,
					true,
					false,
					true,
					Cell(0, 0));

				if (nearby_cell != CELL_NONE) {
					WaypointOffsetCell = nearby_cell - waypoint_cell;
					is_direct_waypoint = false;
				}
			}
		}

		if (should_click_occupier) {
			ActionType click_action = What_Action(occupying_object, true);
			action_succeeded = Active_Click_With(click_action, occupying_object, true);
			WaypointOffsetCell = Cell(0, 0);
		} else {

			waypoint_action = What_Action(waypoint_cell, false, true);
			waypoint_offset = WaypointOffsetCell;
			adjusted_waypoint = waypoint_cell + waypoint_offset;
			adjusted_cell = &Map[adjusted_waypoint];
			waypoint_map_cell = &Map[waypoint_cell];
			adjusted_action = What_Action(adjusted_waypoint, false, true);

			bool const waypoint_bridge = Foot_Targets_Bridge(this, *waypoint_map_cell);
			bool const adjusted_bridge = Foot_Targets_Bridge(this, *adjusted_cell);
			waypoint_zone = Map.Get_Cell_Zone(waypoint_cell, TClass->MZone, waypoint_bridge);
			adjusted_zone = Map.Get_Cell_Zone(adjusted_waypoint, TClass->MZone, adjusted_bridge);
			destination_zone = Map.Get_Cell_Zone(Destination_Coord().As_Cell(), TClass->MZone, Is_Moving_Onto_Bridge());
			entry_result = Can_Enter_Cell(adjusted_cell, FACING_NONE,
				adjusted_cell->Height + (adjusted_bridge ? adjusted_cell->Bridge_Height_Levels() : 0), 0, true);

			walk_distance_limit = std::max(abs((int)waypoint_offset.X), abs((int)waypoint_offset.Y));
			walk_distance_limit = std::min(5, walk_distance_limit + 3);

			if (waypoint_action != adjusted_action && is_direct_waypoint ||
				entry_result != MOVE_OK ||
				adjusted_zone != waypoint_zone ||
				destination_zone != adjusted_zone ||
				is_direct_waypoint && Search.Test_Cell_Walk(adjusted_waypoint, waypoint_cell, this,
					adjusted_bridge, waypoint_bridge, MZONE_NONE) > walk_distance_limit) {
				action_succeeded = Active_Click_With(waypoint_action, waypoint_cell, true);
				WaypointOffsetCell = Cell(0, 0);
			} else {
				action_succeeded = Active_Click_With(waypoint_action, adjusted_waypoint, true);
				WaypointTargetCell = adjusted_waypoint;
			}
		}

		if (was_voice_allowed) {
			AllowVoice = true;
		}
	}

	if (!action_succeeded) {
		CurrentPath = PATH_NONE;
		NextWaypoint = 0;
		WaypointOffsetCell = Cell(0, 0);
		WaypointTargetCell = Cell(0, 0);
	}

	IsOnWaypointPatrol = false;
}


/***********************************************************************************************
 * FootClass::Tiberium_Check -- Search for and head toward nearest available Tiberium patch.   *
 *                                                                                             *
 *    This routine is used to move a harvester to a place where it can load up with            *
 *    Tiberium. It will return true only if it can start harvesting. Otherwise, it sets        *
 *    the navigation computer toward the nearest Tiberium and lets the unit head there         *
 *    automatically.                                                                           *
 *                                                                                             *
 * INPUT:   center   -- Reference to the center of the radius scan.                            *
 *                                                                                             *
 *          x,y      -- Relative offset from the center cell to perform the check upon.        *
 *                                                                                             *
 * OUTPUT:  bool; Is it located directly over a Tiberium patch?                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Tiberium_Check(Cell & center)
{
	/*
	**	If the specified offset from the origin will cause it
	**	to spill past the map edge, then abort this cell check.
	*/
	if (!Map.In_Local_Radar(center)) return(false);

	bool const aerial_harv = (RTTI == RTTI_UNIT && static_cast<UnitClass const *>(this)->Class->IsAerialHarvester);
	if ((Session.Type != GAME_NORMAL || (!IsOwnedByPlayer || !Map.Is_Shrouded(center.As_Coord(Map.Get_Height_GL(center)))))) {
		if (!aerial_harv && !Map.Is_Same_Cell_Zone(Destination_Coord().As_Cell(), center, TClass->MZone, Is_Moving_Onto_Bridge(), false, false)) return(false);
		CellClass * cptr = &Map[center];
		if (!Can_Enter_Cell(cptr) && cptr->Land_Type() == LAND_TIBERIUM) {
			return(true);
		}
	}
	return(false);
}


/***********************************************************************************************
 * FootClass::Goto_Tiberium -- Searches for and heads toward tiberium.                         *
 *                                                                                             *
 *    This routine will cause the unit to search for and head toward nearby Tiberium. When     *
 *    the Tiberium is reached, then this routine should not be called again until such time    *
 *    as additional harvesting is required. When this routine returns false, then it should    *
 *    be called again until such time as it returns true.                                      *
 *                                                                                             *
 * INPUT:   rad = size of ring to search                                                       *
 *                                                                                             *
 * OUTPUT:  Has the unit reached Tiberium and harvesting should begin?                         *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/22/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Goto_Tiberium(int rad, bool allow_weighted)
{
	if (NavCom == NULL) {
		Cell newcell = Search_For_Tiberium(rad, allow_weighted);
		if (newcell != CELL_NONE) {
			if (newcell == Center_Coord().As_Cell()) {
				return(true);
			}
			Assign_Destination(&Map[newcell]);
		}
	}
	return(false);
}


static Cell Harvest_Home_Cell(FootClass const * foot)
{
	if (foot->RTTI != RTTI_UNIT) {
		return(CELL_NONE);
	}

	UnitClass const * unit = (UnitClass const *)foot;
	bool const aerial_harv = (unit->Class != NULL && unit->Class->IsAerialHarvester);
	bool const passive_aerial = (aerial_harv && foot->House != NULL && foot->House->Class != NULL && foot->House->Class->IsMultiplayPassive);
	Cell const from = foot->Center_Coord().As_Cell();
	bool const from_bridge = foot->IsOnBridge;
	BuildingClass * best = NULL;
	int bestwalk = INT_MAX;
	int bestdist = -1;

	for (int d = 0; d < unit->Class->Dock.Count(); d++) {
		BuildingTypeClass const * dtype = unit->Class->Dock[d];
		if (dtype == NULL) {
			continue;
		}
		int const dock_count = aerial_harv
			? foot->House->ABQuantity.Value(dtype->HeapID)
			: foot->House->BQuantity.Value(dtype->HeapID);
		if (dock_count == 0 && !(passive_aerial && dtype->IsAerialRefinery)) {
			continue;
		}

		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * building = Buildings[i];
			if (building == NULL || building->IsInLimbo || building->Class != dtype) {
				continue;
			}
			bool const owner_ok = (building->House == foot->House)
				|| (passive_aerial && building->Class->IsAerialRefinery);
			if (!owner_ok) {
				continue;
			}

			Cell const dock_cell = building->Center_Coord().As_Cell();
			if (!Map.In_Local_Radar(dock_cell)) {
				continue;
			}
			int walk = 0;
			if (!aerial_harv && !building->Class->IsAerialRefinery && from != dock_cell) {
				walk = Search.Test_Cell_Walk(from, dock_cell, foot, from_bridge, Foot_Targets_Bridge(foot, Map[dock_cell]), MZONE_NONE);
				if (walk == INT_MAX) {
					continue;
				}
			}

			int dist = foot->Relative_Distance(building);
			if (best == NULL || walk < bestwalk || (walk == bestwalk && (bestdist == -1 || dist < bestdist))) {
				best = building;
				bestwalk = walk;
				bestdist = dist;
			}
		}
	}

	if (best == NULL) {
		return(CELL_NONE);
	}

	return(best->Center_Coord().As_Cell());
}


static bool Harvest_Cell_Better(Cell const & cell, int score, Cell const & best, int bestscore)
{
	if (best == CELL_NONE) {
		return(true);
	}
	if (score < bestscore) {
		return(true);
	}
	if (score == bestscore && Map[cell].Tiberium_Value() > Map[best].Tiberium_Value()) {
		return(true);
	}
	return(false);
}


/*
**	Tuning of the Red Alert 2 style harvester search.
**	HARVEST_VALUE_RADIUS  -- "reasonable range" (cells) around the field/harvester and the
**	                         refinery within which fields are compared by value.
**	HARVEST_FIELD_RADIUS_MIN -- smallest radius (cells) that counts as "the same field".
**	HARVEST_WORK_COST     -- time spent harvesting a load, in tenths of a cell of driving.
*/
enum {
	HARVEST_VALUE_RADIUS = 24,
	HARVEST_FIELD_RADIUS_MIN = 4,
	HARVEST_WORK_COST = 300
};


/// <summary>
/// Approximates the driving distance between two cells in tenths of a cell.
/// Straight steps cost ten and diagonal steps fourteen, which is the usual octile estimate of
/// a grid path. Only integer arithmetic is used, so every peer computes the same value.
/// </summary>
static int Harvest_Path_Estimate(Cell const & from, Cell const & to)
{
	int dx = std::abs((int)from.X - (int)to.X);
	int dy = std::abs((int)from.Y - (int)to.Y);
	int lo = std::min(dx, dy);
	int hi = std::max(dx, dy);
	return((hi - lo) * 10 + lo * 14);
}


/// <summary>
/// Rates a Tiberium cell for the Red Alert 2 style search; lower is better.
/// The distance from the harvester dominates. The distance from the refinery is a quarter
/// weight tie breaker, so of two equally near cells the one on the way home is chosen.
/// </summary>
static int Harvest_Seek_Score(Cell const & cell, Cell const & center, Cell const & home, int walk_center = -1, int walk_home = -1)
{
	int dist_center = Harvest_Path_Estimate(cell, center);
	if (walk_center > dist_center) {
		dist_center = walk_center;
	}
	int score = dist_center * 4;
	if (home != CELL_NONE) {
		int dist_home = Harvest_Path_Estimate(cell, home);
		if (walk_home > dist_home) {
			dist_home = walk_home;
		}
		score += dist_home;
	}
	return(score);
}


static void Harvest_Seek_Consider(FootClass * foot, Cell cell, Cell const & center, Cell const & home, Cell & best, int & bestscore)
{
	if (!Map.In_Local_Radar(cell) || Map[cell].Land_Type() != LAND_TIBERIUM) {
		return;
	}
	// Octile estimate is a strict lower bound on real Test_Cell_Walk scoring, so prune lazily before walking.
	int score = Harvest_Seek_Score(cell, center, home);
	if (best != CELL_NONE && score > bestscore) {
		return;
	}
	if (!foot->Tiberium_Check(cell)) {
		return;
	}
	bool const aerial_harv = (foot->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(foot)->Class->IsAerialHarvester);
	int walk_center = -1;
	int walk_home = -1;
	if (!aerial_harv) {
		bool const center_bridge = (center == foot->Center_Coord().As_Cell())
			? (bool)foot->IsOnBridge
			: Foot_Targets_Bridge(foot, Map[center]);
		bool const cell_bridge = Foot_Targets_Bridge(foot, Map[cell]);
		walk_center = 0;
		if (center != cell) {
			walk_center = Search.Test_Cell_Walk(center, cell, foot, center_bridge, cell_bridge, MZONE_NONE);
			if (walk_center == INT_MAX) {
				return;
			}
			walk_center *= 10;
		}
		if (home != CELL_NONE) {
			if (cell == home) {
				walk_home = 0;
			} else {
				walk_home = Search.Test_Cell_Walk(cell, home, foot, cell_bridge, Foot_Targets_Bridge(foot, Map[home]), MZONE_NONE);
				if (walk_home == INT_MAX) {
					return;
				}
				walk_home *= 10;
			}
		}
	}
	score = Harvest_Seek_Score(cell, center, home, walk_center, walk_home);
	if (Harvest_Cell_Better(cell, score, best, bestscore)) {
		best = cell;
		bestscore = score;
	}
}


/// <summary>
/// Finds a Tiberium cell for the harvest mission to head to.
/// With [General] HarvesterAutoSeek=no this is the original search: a computer harvester outside the
/// campaign takes the weighted pick, and every other searcher the richest cell of the nearest ring
/// holding Tiberium. With it on, the reachable Tiberium nearest the harvester wins.
/// </summary>
/// <param name="rad">The limit of the search, expressed in cells from this object.</param>
/// <param name="allow_weighted">Is the weighted search allowed to be used?</param>
/// <returns>Returns with the cell of the Tiberium found. Otherwise, CELL_NONE is
/// returned.</returns>
Cell FootClass::Search_For_Tiberium(int rad, bool allow_weighted)
{
	if (!Rule->IsHarvesterAutoSeek) {
		Cell bestcell = CELL_NONE;

		if (!House->Is_Human_Player() && RTTI == RTTI_UNIT && ((UnitClass *)this)->Class->IsToHarvest && allow_weighted && Session.Type != GAME_NORMAL) {
			return(Search_For_Tiberium_Weighted(rad));
		}

		Cell center = Center_Coord().As_Cell();
		if (Map[center].Land_Type() == LAND_TIBERIUM) {
			return(center);
		} else {

			/*
			**	Perform a ring search outward from the center.
			*/
			Cell cell(0,0);
			bool has_refinery = false;
			Cell ref_cell = CELL_NONE;
			if (Rule->IsHarvesterPreferLastRefinery && RTTI == RTTI_UNIT) {
				BuildingClass const * last_ref = ((UnitClass const *)this)->LastRefinery;
				if (HarvRefinery::Can_Use_Refinery(
					Rule->IsHarvesterPreferLastRefinery,
					last_ref != NULL,
					last_ref != NULL && last_ref->IsActive,
					last_ref != NULL && last_ref->IsInLimbo)) {
					has_refinery = true;
					ref_cell = last_ref->Center_Coord().As_Cell();
				}
			}
			bool has_best = false;
			int bestvalue = 0;
			for (int radius = 1; radius < rad; radius++) {
				for (int x = -radius; x <= radius; x++) {
					cell = center + Cell(x, -radius);
					if (Tiberium_Check(cell)) {
						int value = HarvRefinery::Score_Candidate(Map[cell].Tiberium_Value(), has_refinery, has_refinery ? ::Distance(cell, ref_cell) : 0);
						if (HarvRefinery::Is_Better_Candidate(value, bestvalue, has_best)) {
							has_best = true;
							bestvalue = value;
							bestcell = cell;
						}
					}

					cell = center + Cell(x, +radius);
					if (Tiberium_Check(cell)) {
						int value = HarvRefinery::Score_Candidate(Map[cell].Tiberium_Value(), has_refinery, has_refinery ? ::Distance(cell, ref_cell) : 0);
						if (HarvRefinery::Is_Better_Candidate(value, bestvalue, has_best)) {
							has_best = true;
							bestvalue = value;
							bestcell = cell;
						}
					}

					cell = center + Cell(-radius, x);
					if (Tiberium_Check(cell)) {
						int value = HarvRefinery::Score_Candidate(Map[cell].Tiberium_Value(), has_refinery, has_refinery ? ::Distance(cell, ref_cell) : 0);
						if (HarvRefinery::Is_Better_Candidate(value, bestvalue, has_best)) {
							has_best = true;
							bestvalue = value;
							bestcell = cell;
						}
					}

					cell = center + Cell(+radius, x);
					if (Tiberium_Check(cell)) {
						int value = HarvRefinery::Score_Candidate(Map[cell].Tiberium_Value(), has_refinery, has_refinery ? ::Distance(cell, ref_cell) : 0);
						if (HarvRefinery::Is_Better_Candidate(value, bestvalue, has_best)) {
							has_best = true;
							bestvalue = value;
							bestcell = cell;
						}
					}
				}
				if (has_best) break;
			}
		}
		return(bestcell);
	}

	Cell center = Center_Coord().As_Cell();
	if (Map[center].Land_Type() == LAND_TIBERIUM) {
		return(center);
	}

	Cell home = Harvest_Home_Cell(this);

	/*
	 * Red Alert 2 style: the reachable Tiberium nearest the harvester itself wins, with only
	 * a light pull toward the refinery to break near ties. Working outward from where the
	 * harvester stands keeps it on the field it is already mining.
	 */
	Cell best = CELL_NONE;
	int bestscore = 0;
	for (int y = 1 - rad; y < rad; y++) {
		for (int x = 1 - rad; x < rad; x++) {
			if (x == 0 && y == 0) {
				continue;
			}
			Harvest_Seek_Consider(this, center + Cell(x, y), center, home, best, bestscore);
		}
	}
	return(best);
}


/// <summary>
/// Finds a Tiberium patch, weighted by richness and by distance.
/// This routine picks at random from the reachable patches, favoring the rich ones close to
/// home, so that a house's harvesters spread out across the field. It draws one scenario
/// random number.
/// </summary>
/// <param name="rad">The limit of the search, expressed in cells from this object.</param>
/// <returns>Returns with the cell of the Tiberium chosen. Otherwise, CELL_NONE is
/// returned.</returns>
Cell FootClass::Search_For_Tiberium_Weighted(int rad)
{
	DiscreteDistributionClass<CellClass> celldist;

	Cell center = Center_Coord().As_Cell();
	if (Map[center].Land_Type() == LAND_TIBERIUM) {
		return(center);
	}

	int numharv = House->AUQuantity.Value(Rule->HarvesterUnit[0]->HeapID);
	if (numharv < 1) {
		numharv = 1;
	}

	double weight;
	/*
	**	Perform a ring search outward from the center.
	*/
	for (int radius = 1; radius < rad; radius++) {
		int ringspan = radius * 2;
		int share = ringspan / numharv;
		bool northrun = false;
		bool southrun = false;
		bool westrun = false;
		bool eastrun = false;
		int divisor = 1;
		if (share >= 1) {
			divisor = share;
		}
		double scale = 1.0 / (double)divisor;
		for (int x = -radius; x <= radius; x++) {
			Cell cell;
			cell = Cell(x, -radius) + center;
			if (Tiberium_Check(cell)) {
				if (!northrun) {
					CellClass *cptr = &Map[cell];
					if (cptr->Tiberium_Value() * scale < 1.0) {
						weight = 1.0;
					} else {
						weight = cptr->Tiberium_Value() * scale;
					}
					int intweight = (int)weight;
					northrun = true;
					celldist.Add(cptr, intweight);
				}
			} else {
				northrun = false;
			}

			cell = Cell(x, +radius) + center;
			if (Tiberium_Check(cell)) {
				if (!southrun) {
					CellClass *cptr = &Map[cell];
					if (cptr->Tiberium_Value() * scale < 1.0) {
						weight = 1.0;
					} else {
						weight = cptr->Tiberium_Value() * scale;
					}
					int intweight = (int)weight;
					southrun = true;
					celldist.Add(cptr, intweight);
				}
			} else {
				southrun = false;
			}

			cell = Cell(-radius, x) + center;
			if (Tiberium_Check(cell)) {
				if (!westrun) {
					CellClass *cptr = &Map[cell];
					if (cptr->Tiberium_Value() * scale < 1.0) {
						weight = 1.0;
					} else {
						weight = cptr->Tiberium_Value() * scale;
					}
					int intweight = (int)weight;
					westrun = true;
					celldist.Add(cptr, intweight);
				}
			} else {
				westrun = false;
			}

			cell = Cell(+radius, x) + center;
			if (Tiberium_Check(cell)) {
				if (!eastrun) {
					CellClass *cptr = &Map[cell];
					celldist.Add(cptr, cptr->Tiberium_Value() * scale < 1.0 ? 1.0 : cptr->Tiberium_Value() * scale);
					eastrun = true;
				}
			} else {
				eastrun = false;
			}
		}
	}

	CellClass *cellptr = celldist.Sample();
	if (cellptr != NULL) {
		return(cellptr->Fetch_CellID());
	}
	return(CELL_NONE);
}


/// <summary>
/// Finds the best reachable Tiberium cell anywhere on the playable map.
/// This is the last resort of the Red Alert 2 style search, used once the nearby fields have
/// run dry, so that a harvester never sits idle while Tiberium remains somewhere it can drive
/// to. The cells are visited in the map's fixed iteration order and scored exactly as in
/// Search_For_Tiberium.
/// </summary>
/// <returns>Returns with the cell of the Tiberium found. Otherwise, CELL_NONE is returned.</returns>
Cell FootClass::Search_For_Tiberium_Anywhere(void)
{
	Cell center = Center_Coord().As_Cell();
	if (Map[center].Land_Type() == LAND_TIBERIUM) {
		return(center);
	}

	Cell home = Harvest_Home_Cell(this);
	Cell best = CELL_NONE;
	int bestscore = 0;

	Map.Reset_Local_Iterator();
	for (CellClass * cellptr = Map.Local_Iterate(); cellptr != NULL; cellptr = Map.Local_Iterate()) {
		if (cellptr->Land_Type() != LAND_TIBERIUM) {
			continue;
		}
		Harvest_Seek_Consider(this, cellptr->CellID, center, home, best, bestscore);
	}
	return(best);
}


/// <summary>
/// Searches for Tiberium in progressively wider rings.
/// The near scan is tried first, then the given radius, and finally (when auto seek is on)
/// the whole map. Without auto seek this is the same as Search_For_Tiberium.
/// </summary>
/// <param name="rad">The radius, in cells, of the second (far) scan.</param>
/// <returns>Returns with the cell of the Tiberium found. Otherwise, CELL_NONE is returned.</returns>
Cell FootClass::Search_For_Tiberium_Progressive(int rad)
{
	if (!Rule->IsHarvesterAutoSeek) {
		return(Search_For_Tiberium(rad));
	}

	int nearrad = Rule->TiberiumShortScan / CELL_LEPTON_W;
	if (nearrad < HARVEST_FIELD_RADIUS_MIN) {
		nearrad = HARVEST_FIELD_RADIUS_MIN;
	}

	/*
	**	Field memory: keep working the remembered field until it is spent.
	*/
	Cell field = CELL_NONE;
	UnitClass * unit = (RTTI == RTTI_UNIT) ? (UnitClass *)this : NULL;
	if (unit != NULL && unit->Has_Field_Memory()) {
		field = unit->Get_Harvest_Field();
		if (field != CELL_NONE) {
			Cell cell = Search_For_Tiberium_Field(field, nearrad);
			if (cell != CELL_NONE) {
				return(cell);
			}

			/*
			**	The remembered field is spent (or unreachable): forget it. A new one is
			**	chosen below, searching outward from where the old one was.
			*/
			unit->Set_Harvest_Field(CELL_NONE);
		}
	}

	/*
	**	No (live) field: if standing on or right beside Tiberium, that is the field.
	*/
	Cell center = Center_Coord().As_Cell();
	Cell cell = CELL_NONE;
	if (field == CELL_NONE) {
		cell = Search_For_Tiberium_Field(center, 1);
	}

	/*
	**	Choose a new field by value against distance within a reasonable range of the old
	**	field (or the harvester) and its refinery; only then look further afield.
	*/
	if (cell == CELL_NONE) {
		int valuerad = std::min(rad, (int)HARVEST_VALUE_RADIUS);
		if (valuerad < nearrad) {
			valuerad = nearrad;
		}
		cell = Search_For_Tiberium_Valued(field != CELL_NONE ? field : center, valuerad);
	}
	if (cell == CELL_NONE && field != CELL_NONE) {
		cell = Search_For_Tiberium_Valued(center, std::min(rad, (int)HARVEST_VALUE_RADIUS));
	}
	if (cell == CELL_NONE) {
		cell = Search_For_Tiberium(rad);
	}
	if (cell == CELL_NONE) {
		cell = Search_For_Tiberium_Anywhere();
	}
	return(cell);
}


/// <summary>
/// Rates a Tiberium cell by its kind and then by trip; lower is better (harvkind.h). The trip
/// is the drive there plus a round trip to the refinery plus a fixed allowance for harvesting,
/// all in tenths of a cell. So any cell of blue Vinifera within reach beats green Riparius,
/// and of two green fields the nearer one wins however thin it is. Integer only.
/// </summary>
static int Harvest_Value_Score(Cell const & cell, Cell const & from, Cell const & home, int walk_from = -1, int walk_home = -1)
{
	/*
	**	The straight line (octile) estimate is used unless the caller measured the real
	**	driving distance, which can be far longer when cliffs or water lie between.
	*/
	int leg_from = Harvest_Path_Estimate(cell, from);
	if (walk_from > leg_from) {
		leg_from = walk_from;
	}
	int trip = leg_from;
	if (home != CELL_NONE) {
		int leg_home = Harvest_Path_Estimate(cell, home);
		if (walk_home > leg_home) {
			leg_home = walk_home;
		}
		trip += 2 * leg_home;
	} else {
		trip += trip;
	}
	trip += HARVEST_WORK_COST;

	TiberiumType const kind = Which_Tiberium_Type(Map[cell].Overlay);
	return(HarvestKind::Score(kind == TIBERIUM_NONE ? 0 : Tiberiums[kind]->CreditValue, trip));
}


/// <summary>
/// Strict ordering for the valued searches: lower score wins, then the lower cell number,
/// so that the result does not depend on the order in which the cells were visited.
/// </summary>
static bool Harvest_Value_Better(Cell const & cell, int score, Cell const & best, int bestscore)
{
	if (best == CELL_NONE) {
		return(true);
	}
	if (score != bestscore) {
		return(score < bestscore);
	}
	int a = (int)cell.X + (int)cell.Y * MAP_CELL_H;
	int b = (int)best.X + (int)best.Y * MAP_CELL_H;
	return(a < b);
}


/// <summary>
/// Considers one candidate cell for a valued search.
/// </summary>
static void Harvest_Value_Consider(FootClass * foot, Cell cell, Cell const & from, Cell const & home, Cell const & anchor, int rad, Cell & best, int & bestscore)
{
	if (!Map.In_Local_Radar(cell) || Map[cell].Land_Type() != LAND_TIBERIUM) {
		return;
	}
	int score = Harvest_Value_Score(cell, from, home);
	if (best != CELL_NONE && !Harvest_Value_Better(cell, score, best, bestscore)) {
		return;
	}
	if (!foot->Tiberium_Check(cell)) {
		return;
	}

	bool const aerial_harv = (foot->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(foot)->Class->IsAerialHarvester);
	int walk_from = -1;
	int walk_home = -1;
	if (!aerial_harv) {
		/*
		**	Account for the real distance across the map: the straight line score above is a
		**	lower bound, so only a candidate that survived it is worth measuring. A field that
		**	is radially near but a long drive around an obstacle loses to a handier one and is
		**	rejected by the reach gate.
		*/
		bool const from_bridge = foot->IsOnBridge;
		bool const cell_bridge = Foot_Targets_Bridge(foot, Map[cell]);
		walk_from = 0;
		if (from != cell) {
			walk_from = Search.Test_Cell_Walk(from, cell, foot, from_bridge, cell_bridge, MZONE_NONE);
			if (walk_from == INT_MAX) {
				return;
			}
			walk_from *= 10;
		}

		if (home != CELL_NONE) {
			if (cell == home) {
				walk_home = 0;
			} else {
				walk_home = Search.Test_Cell_Walk(cell, home, foot, cell_bridge, Foot_Targets_Bridge(foot, Map[home]), MZONE_NONE);
				if (walk_home == INT_MAX) {
					return;
				}
				walk_home *= 10;
			}
		}

		int walk_anchor = walk_from;
		if (anchor == home) {
			walk_anchor = walk_home;
		} else if (anchor != from && anchor != CELL_NONE) {
			if (anchor == cell) {
				walk_anchor = 0;
			} else {
				int const w = Search.Test_Cell_Walk(anchor, cell, foot, Foot_Targets_Bridge(foot, Map[anchor]), cell_bridge, MZONE_NONE);
				if (w == INT_MAX) {
					return;
				}
				walk_anchor = w * 10;
			}
		}
		if (!HarvestKind::Within_Reach(walk_anchor, rad)) {
			return;
		}
	}

	score = Harvest_Value_Score(cell, from, home, walk_from, walk_home);
	if (best != CELL_NONE && !Harvest_Value_Better(cell, score, best, bestscore)) {
		return;
	}
	best = cell;
	bestscore = score;
}


/// <summary>
/// Finds the best reachable Tiberium by value against distance (Harvest_Value_Score) within
/// rad cells of the origin given, and also within rad cells of the harvester's refinery.
/// </summary>
/// <returns>Returns with the cell of the Tiberium chosen. Otherwise, CELL_NONE.</returns>
Cell FootClass::Search_For_Tiberium_Valued(Cell const & origin, int rad)
{
	if (origin == CELL_NONE || rad <= 0) {
		return(CELL_NONE);
	}

	Cell from = Center_Coord().As_Cell();
	Cell home = Harvest_Home_Cell(this);
	Cell best = CELL_NONE;
	int bestscore = 0;

	for (int y = -rad; y <= rad; y++) {
		for (int x = -rad; x <= rad; x++) {
			Harvest_Value_Consider(this, origin + Cell(x, y), from, home, origin, rad, best, bestscore);
		}
	}

	if (home != CELL_NONE) {
		for (int y = -rad; y <= rad; y++) {
			for (int x = -rad; x <= rad; x++) {
				Cell cell = home + Cell(x, y);
				if (std::abs((int)cell.X - (int)origin.X) <= rad && std::abs((int)cell.Y - (int)origin.Y) <= rad) {
					continue;
				}
				Harvest_Value_Consider(this, cell, from, home, home, rad, best, bestscore);
			}
		}
	}
	return(best);
}


/// <summary>
/// Finds the next cell to work in the field around the given cell: reachable Tiberium within
/// rad cells of it, the richest and handiest first (Harvest_Value_Score).
/// </summary>
/// <returns>Returns with the cell of the Tiberium chosen. Otherwise, CELL_NONE (the field is
/// spent).</returns>
Cell FootClass::Search_For_Tiberium_Field(Cell const & field, int rad)
{
	if (field == CELL_NONE || rad < 0) {
		return(CELL_NONE);
	}

	Cell from = Center_Coord().As_Cell();
	if (Map.In_Local_Radar(from) && Map[from].Land_Type() == LAND_TIBERIUM &&
		std::abs((int)from.X - (int)field.X) <= rad && std::abs((int)from.Y - (int)field.Y) <= rad) {
		return(from);
	}

	/*
	**	Inside a field the next cell is simply the nearest one (refinery side breaking ties).
	**	Scoring by the richness of the surrounding 3x3 block here made the harvester skip
	**	every cell next to one it had just mined, since that cell's block had just lost value,
	**	and so it worked the field in a checkerboard.
	*/
	Cell home = Harvest_Home_Cell(this);
	Cell best = CELL_NONE;
	int bestscore = 0;
	bool const from_near_field = (std::abs((int)from.X - (int)field.X) <= rad && std::abs((int)from.Y - (int)field.Y) <= rad);
	for (int y = -rad; y <= rad; y++) {
		for (int x = -rad; x <= rad; x++) {
			Cell cell = field + Cell(x, y);
			if (!Map.In_Local_Radar(cell) || Map[cell].Land_Type() != LAND_TIBERIUM) {
				continue;
			}
			int score = Harvest_Seek_Score(cell, from, home);
			if (best != CELL_NONE && !Harvest_Value_Better(cell, score, best, bestscore)) {
				continue;
			}
			if (!Tiberium_Check(cell)) {
				continue;
			}
			bool const aerial_harv = (RTTI == RTTI_UNIT && static_cast<UnitClass const *>(this)->Class->IsAerialHarvester);
			int walk_from = -1;
			int walk_home = -1;
			if (!aerial_harv) {
				bool const from_bridge = IsOnBridge;
				bool const cell_bridge = Foot_Targets_Bridge(this, Map[cell]);
				walk_from = 0;
				if (from != cell) {
					walk_from = Search.Test_Cell_Walk(from, cell, this, from_bridge, cell_bridge, MZONE_NONE);
					if (walk_from == INT_MAX || (from_near_field && walk_from > rad * 2)) {
						continue;
					}
					if (!from_near_field && field != cell) {
						bool const field_bridge = (field == from) ? from_bridge : Foot_Targets_Bridge(this, Map[field]);
						int const walk_field = Search.Test_Cell_Walk(field, cell, this, field_bridge, cell_bridge, MZONE_NONE);
						if (walk_field == INT_MAX || walk_field > rad * 2) {
							continue;
						}
					}
					walk_from *= 10;
				}
				if (home != CELL_NONE) {
					if (cell == home) {
						walk_home = 0;
					} else {
						walk_home = Search.Test_Cell_Walk(cell, home, this, cell_bridge, Foot_Targets_Bridge(this, Map[home]), MZONE_NONE);
						if (walk_home == INT_MAX) {
							continue;
						}
						walk_home *= 10;
					}
				}
			}
			score = Harvest_Seek_Score(cell, from, home, walk_from, walk_home);
			if (best != CELL_NONE && !Harvest_Value_Better(cell, score, best, bestscore)) {
				continue;
			}
			best = cell;
			bestscore = score;
		}
	}
	return(best);
}


/// <summary>
/// Finds the nearest harvestable weed patch.
/// This routine is used by the weed harvesting logic to pick somewhere to go. Only patches
/// the harvester can actually reach are considered.
/// </summary>
/// <param name="rad">The limit of the search, expressed in cells from this object.</param>
/// <returns>Returns with the cell of the weed found. Otherwise, CELL_NONE is returned.</returns>
Cell FootClass::Search_For_Weed(int rad)
{
	Cell bestcell = CELL_NONE;
	Cell center = Center_Coord().As_Cell();
	if (Weed_Check(center, 0, 0)) {
		return(center);
	} else {

		/*
		**	Perform a ring search outward from the center.
		*/
		Cell cell(0,0);
		for (int radius = 1; radius < rad; radius++) {
			for (int x = -radius; x <= radius; x++) {
				cell = center;
				if (Weed_Check(cell, x, -radius)) {
					bestcell = cell;
				}

				cell = center;
				if (Weed_Check(cell, x, +radius)) {
					bestcell = cell;
				}

				cell = center;
				if (Weed_Check(cell, -radius, x)) {
					bestcell = cell;
				}

				cell = center;
				if (Weed_Check(cell, +radius, x)) {
					bestcell = cell;
				}
			}
			if (bestcell != CELL_NONE) break;
		}
	}
	return(bestcell);
}


/***********************************************************************************************
 * FootClass::Weed_Check -- Search for and head toward nearest available Weed patch.           *
 *                                                                                             *
 *    This routine is used to move a harvester to a place where it can load up with            *
 *    Weed. It will return true only if it can start harvesting. Otherwise, it sets            *
 *    the navigation computer toward the nearest Weed and lets the unit head there             *
 *    automatically.                                                                           *
 *                                                                                             *
 * INPUT:   center   -- Reference to the center of the radius scan.                            *
 *                                                                                             *
 *          x,y      -- Relative offset from the center cell to perform the check upon.        *
 *                                                                                             *
 * OUTPUT:  bool; Is it located directly over a Weed patch?                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/18/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Weed_Check(Cell & center, int x, int y)
{
	Cell cell = center + Cell(x, y);

	/*
	**	If the specified offset from the origin will cause it
	**	to spill past the map edge, then abort this cell check.
	*/
	if (!Map.In_Playable_Radar(cell)) return(false);

	/*
	 * Pass the probed cell back through the center reference. The
	 * caller reads it back to learn which cell satisfied the check.
	 */
	center = cell;

	if ((Session.Type != GAME_NORMAL || (!IsOwnedByPlayer || !Map.Is_Shrouded(center.As_Coord(Map.Get_Height_GL(center)))))) {
		if (!Map.Is_Same_Cell_Zone(Destination_Coord().As_Cell(), center, TClass->MZone, Is_Moving_Onto_Bridge(), false, false)) return(false);
		CellClass * cptr = &Map[center];
		if (!Can_Enter_Cell(cptr) && cptr->Land_Type() == LAND_WEEDS && cptr->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
			return(true);
		}
	}
	return(false);
}


/***********************************************************************************************
 * FootClass::Goto_Weed -- Searches for and heads toward weed.                                 *
 *                                                                                             *
 *    This routine will cause the unit to search for and head toward nearby Weed. When         *
 *    the Weed is reached, then this routine should not be called again until such time        *
 *    as additional harvesting is required. When this routine returns false, then it should    *
 *    be called again until such time as it returns true.                                      *
 *                                                                                             *
 * INPUT:   rad = size of ring to search                                                       *
 *                                                                                             *
 * OUTPUT:  Has the unit reached Weed and harvesting should begin?                             *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/22/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Goto_Weed(int rad)
{
	if (NavCom == NULL) {
		Cell newcell = Search_For_Weed(rad);
		if (newcell != CELL_NONE) {
			if (newcell == Center_Coord().As_Cell()) {
				return(true);
			}
			Assign_Destination(&Map[newcell]);
		}
	}
	return(false);
}


/// <summary>
/// Is this object about to step onto a bridge?
/// An object traveling through a tunnel is never considered to be heading onto a bridge,
/// since its destination is underground rather than on the deck.
/// </summary>
/// <returns>bool; Is the object moving onto a bridge?</returns>
bool FootClass::Is_Moving_Onto_Bridge(void) const
{
	if (CurrentTube >= 0) {
		return(false);
	}
	return(BASECLASS::Is_Moving_Onto_Bridge());
}

/***********************************************************************************************
 * FootClass::Is_LZ_Clear -- Determines if landing zone is free for landing.                   *
 *                                                                                             *
 *    This routine examines the landing zone (as specified by the target parameter) in order   *
 *    to determine if it is free to be landed upon. Call this routine when it is necessary     *
 *    to double check this. Typically this occurs right before a helicopter lands and also     *
 *    when determining the landing zone in the first place.                                    *
 *                                                                                             *
 * INPUT:   target   -- The target that is the "landing zone".                                 *
 *                                                                                             *
 * OUTPUT:  bool; Is the landing zone clear for landing?                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/31/94   JLB : Created.                                                                 *
 *=============================================================================================*/
bool FootClass::Is_LZ_Clear(AbstractClass * target) const
{
	if (target == NULL) return(false);
	Cell cell = target->Center_Coord().As_Cell();
	if (!Map.In_Playable_Radar(cell)) return(false);
	if (BadlandsFlood::Is_Closed(cell) && !(Map[cell].IsUnderBridge && Map[cell].IsBridgeTraversable)) return false;

	/*
	**	If the requested landing location is occupied, then only consider that location
	**	legal if the occupying object is in radio contact with the aircraft. This presumes that
	**	the two objects know what they are doing.
	*/
	ObjectClass const * object = Map[cell].Cell_Object();
	if (object) {
		if (this == object) return(true);

		if (Contact_With_Whom() == object) {
			return(true);
		}
		return(false);
	}

	if (!Map[cell].Is_Clear_To_Move(SPEED_TRACK, false, false)) return(false);

	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass * aptr = Aircraft[i];
		if (aptr->IsActive && !aptr->IsInLimbo && aptr->NavCom == target && aptr != this) {
			return(false);
		}
	}

	return(true);
}


/// <summary>
/// Determines what action to perform if this object is ordered onto the cell.
/// This routine adds the shroud restriction to the base class decision. A shrouded cell can
/// only be moved toward, and only if this object is allowed to travel into the shroud at
/// all. Patrol waypoint orders survive the restriction unchanged.
/// </summary>
/// <returns>Returns with the action to perform.</returns>
ActionType FootClass::What_Action(Cell const & cell, bool check_fog, bool disallow_force) const
{
	ActionType action = BASECLASS::What_Action(cell, check_fog, disallow_force);

	Coord coord = cell;
	coord.Z = Map.Get_Height_GL(coord);
	if (Foot_Targets_Bridge(this, Map[coord])) {
		coord.Z += Map[coord].Bridge_Height_Leptons(coord);
	}

	if (Map.Is_Shrouded(coord) && action != ACTION_NONE) {
		if (TClass->IsMoveToShroud && Map.In_Playable_Radar(cell)) {
			if (action != ACTION_PATROL_WAYPOINT) {
				action = ACTION_MOVE;
			}
		} else {
			action = ACTION_NOMOVE;
		}
	}

	return(action);
}


/// <summary>
/// Determines what action to perform if this object is ordered onto the target.
/// This routine adds the shroud restriction to the base class decision. A target hidden
/// under the shroud can only be moved toward, and only if this object is allowed to travel
/// into the shroud at all.
/// </summary>
/// <returns>Returns with the action to perform.</returns>
ActionType FootClass::What_Action(ObjectClass const * target, bool disallow_force) const
{
	ActionType action = BASECLASS::What_Action(target, disallow_force);

	Coord coord = target->Center_Coord();
	coord.Z = Map.Get_Height_GL(coord);
	if (!Uses_Water_Surface_Only() && Map[coord].IsUnderBridge && (!Map[coord].Is_Overlay_Elevated_Rail() || target->IsOnBridge)) {
		coord.Z += Map[coord].Bridge_Height_Leptons(coord);
	}

	// The apparent lookup: a target drawn as revealed on raised ground at the top edge, whose own
	// shroud flag the height-aware reveal never sets, can still be attacked (campaign only).
	if (Map.Is_Shrouded_Apparent(coord) && action != ACTION_NONE && Session.Type == GAME_NORMAL) {
		if (TClass->IsMoveToShroud) {
			action = ACTION_MOVE;
		} else {
			action = ACTION_NOMOVE;
		}
	}

	return(action);
}


/// <summary>
/// Resolves the action for pointing this object at a possible transport: ACTION_ENTER if it
/// would be taken aboard, ACTION_NO_ENTER if it would be refused, and the incoming action
/// unchanged if the object is not a transport this one could board.
/// </summary>
/// <param name="object">The object under the cursor.</param>
/// <param name="action">The action decided so far.</param>
ActionType FootClass::Transport_Enter_Action(ObjectClass const * object, ActionType action) const
{
	if (object == NULL || object == this) return(action);
	if (!House->Is_Ally(object) || !House->Is_Player_Control()) return(action);
	if (::Dynamic_Cast<TechnoClass const *>(object) == NULL) return(action);

	TechnoTypeClass const * tclass = object->TClass;
	if (tclass == NULL || tclass->Max_Passengers() <= 0) return(action);

	// A moving transport, or one on a team whose script forbids loading, takes nobody.
	if (object->Is_Foot()) {
		FootClass const * foot = (FootClass const *)object;
		if ((foot->Team != NULL && !foot->Team->Class->IsLoadable) || foot->Locomotion->Is_Moving()) {
			return(ACTION_NO_ENTER);
		}
	}

	switch (const_cast<FootClass *>(this)->Transmit_Message(RADIO_CAN_LOAD, (TechnoClass *)object)) {
		case RADIO_ROGER:
			return(ACTION_ENTER);

		case RADIO_NEGATIVE:
			return(ACTION_NO_ENTER);

		default:
			return(action);
	}
}


/// <summary>
/// Handles the rescue mission state machine.
/// This routine will have the object engage any threat close to the spot the mission began
/// at, then head for whatever destination its house nominates. Once it arrives, it settles
/// into a guard area mission.
/// </summary>
/// <returns>The delay in game frames before this mission should be processed again.</returns>
int FootClass::Do_MISSION_RESCUE(void)
{
	enum {
		ENGAGE_THREATS,		/// clear any threat near the spot the mission began at
		TRAVELLING			/// heading for the destination the house nominated
	};

	switch (Status) {

		case ENGAGE_THREATS:
			if (TarCom != NULL) {
				Approach_Target();
			} else {
				if (ArchiveTarget == NULL) {
					ArchiveTarget = &Map[(Coord const &)PositionCoord];
				}

				IsScanLimited = false;

				ObjectClass * threat = (ObjectClass *)Greatest_Threat(THREAT_NORMAL, ArchiveTarget->Center_Coord(), false);
				if (threat != NULL) {
					if (threat->Distance(ArchiveTarget->Center_Coord()) < Threat_Range(1) * 1.5) {
						Assign_Target(threat);
					}
				}

				if (TarCom != NULL) {
					return(1);
				} else {
					Status = TRAVELLING;
					Cell where = House->Where_To_Go(this);
					if (where != CELL_NONE) {
						Assign_Destination(&Map[where]);
					} else {
						Assign_Destination(NULL);
					}
					ArchiveTarget = NULL;
				}
			}
			break;

		case TRAVELLING:
			if (NavCom == NULL) {
				ArchiveTarget = NULL;
				Assign_Mission(MISSION_GUARD_AREA);
				Commence();
			}
			break;
	}

	return(Current_Mission_Control().Normal_Delay() + Random_Pick(0, 2));
}


/// <summary>
/// Fetches the cell this object should actually be sent to.
/// This routine will find the closest reachable cell to the one ordered, so that clicking
/// on an impassable or shrouded location still sends the object as near as it can
/// reasonably get. An object that is not allowed to move into shroud refuses the order
/// outright.
/// </summary>
/// <param name="where">The cell that was ordered as the destination.</param>
/// <param name="consider_fog">Should the fog of war be considered when deciding the action?</param>
/// <returns>Returns with the cell to head toward, or CELL_NONE if the order is refused.</returns>
Cell FootClass::Move_Order(Cell const & where, bool consider_fog)
{
	/*
	**	Find the closest same-zoned cell to where the unit currently is.
	**	This will allow the unit to come as close to the destination cell
	**	as is reasonably possible, when clicking on an impassable cell
	**	(as is likely when clicking in the shroud.)  It looks for the
	**	nearest cell using an expanding-radius box, and ignores cells
	**	off the edge of the map.
	*/

	ActionType action = What_Action(where, consider_fog, false);
	bool inradar = Map.In_Local_Radar(where);

	bool const to_bridge = Foot_Targets_Bridge(this, Map[where]);

	Coord coord = where;
	coord.Z = Map.Get_Height_GL(coord);
	if (to_bridge) {
		coord.Z += Map[where].Bridge_Height_Leptons(coord);
	}

	if (TClass->IsMoveToShroud || !Map.Is_Shrouded(coord)) {

		Cell cell = where;
		CellClass * cptr = &Map[Destination_Coord()];

		MZoneType mzone = TClass->MZone;
		if (mzone == MZONE_SUBTERANNEAN) {
			mzone = MZONE_NORMAL;
		} else if (mzone == MZONE_FLYER && IonStormClass::Is_Ion_Storm_Active()) {
			mzone = MZONE_INFANTRY;
		}

		bool moveanywhere = (TClass->IsSubterranean || (RTTI == RTTI_INFANTRY && ((InfantryClass *)this)->Class->IsJumpJet && !IonStormClass::Is_Ion_Storm_Active()) || RTTI == RTTI_AIRCRAFT) ? true : false;
		bool ontobridge = Is_Moving_Onto_Bridge();

		Coord coord2 = where.As_Coord();
		coord2.Z = Map.Get_Height_GL(coord2);
		if (to_bridge) {
			coord2.Z += Map[where].Bridge_Height_Leptons(coord2);
		}

		bool shroud = Map.Is_Shrouded(coord2);

		int const dest_zone = (Can_Cliff_Leap() && Cliff_Leap_Reaches(cptr->CellID, cell, ontobridge, to_bridge))
			? Map.Get_Cell_Zone(cell, mzone, to_bridge)
			: Map.Get_Cell_Zone(cptr->CellID, mzone, ontobridge);

		if (moveanywhere && action == ACTION_NOMOVE) {
			bool const jumpjet = RTTI == RTTI_INFANTRY && ((InfantryClass *)this)->Class->IsJumpJet && !IonStormClass::Is_Ion_Storm_Active();
			cell = Map.Nearby_Location(where, TClass->Speed, -1, mzone, to_bridge, Point2D(1, 1), false, !jumpjet, TClass->IsSubterranean && HeightAGL < 0, true, jumpjet ? where : Cell(0, 0));
		} else if (!inradar || shroud || (!moveanywhere && !Map.Is_Same_Cell_Zone(cptr->CellID, cell, mzone, ontobridge, to_bridge, false) && !Cliff_Leap_Reaches(cptr->CellID, cell, ontobridge, to_bridge))) {
			cell = Map.Nearby_Location(where, TClass->Speed, dest_zone, mzone, to_bridge, Point2D(1, 1), false, true, false, true);
			if (cell == CELL_NONE && shroud) {
				cell = Map.Nearby_Location(where, TClass->Speed, -1, mzone, to_bridge, Point2D(1, 1), false, false, false, true);
			}
		}

		if (cell != CELL_NONE) {
			return(cell);
		}
	}

	return(CELL_NONE);
}


/// <summary>
/// Sends this object on to the next leg of its waypoint path.
/// This routine is used once the current waypoint has been satisfied. If the object is not
/// following a path at all, then it does nothing.
/// </summary>
void FootClass::Advance_Waypoint_Path(void)
{
	if (CurrentPath != PATH_NONE) {
		WaypointClass * wp = PlayerPtr->Paths[CurrentPath]->Get_Waypoint(NextWaypoint);
		WaypointClass * next_wp = PlayerPtr->Paths[CurrentPath]->Get_Next_Waypoint(wp);
		Execute_Waypoint_Path(next_wp);
	}
}


/// <summary>
/// Removes this object from the game.
/// This routine will detach the object from whatever team it belongs to before letting the
/// base class perform the actual deletion, so that no team is left holding a dead member.
/// </summary>
void FootClass::Delete_Me(void)
{
	if (Team != NULL) {
		Team->Remove(this);
	}
	BASECLASS::Delete_Me();
}


/// <summary>
/// Determines if this object is airborne.
/// A hover driven object is never considered to be in the air, even though it rides above
/// the terrain rather than on it.
/// </summary>
/// <returns>bool; Is the object in the air?</returns>
bool FootClass::In_Air(void) const
{
	IPersistPtr loco(Locomotion);

	CLSID clsid;
	loco->GetClassID(&clsid);

	if (clsid == CLSID_HoverLocomotion || clsid == CLSID_LeapLocomotion || clsid == CLSID_KnockbackLocomotion) {
		return(false);
	}

	// Every weapon reaches a floating animal: one low over its ground counts as standing on it, one in the wind as neither.
	if (TClass->HabitatTerms.IsLocked) {
		return(false);
	}

	return(BASECLASS::In_Air());
}


/// <summary>
/// Determines if this object is resting on the ground.
/// A hover driven object floats a short distance above the terrain, but as long as it is
/// placed down on the map it still counts as being on the ground.
/// </summary>
/// <returns>bool; Is the object on the ground?</returns>
bool FootClass::On_Ground(void) const
{
	if (BASECLASS::On_Ground()) {
		return(true);
	}
	IPersistPtr loco(Locomotion);

	CLSID clsid;
	loco->GetClassID(&clsid);

	if (TClass->HabitatTerms.IsLocked && TClass->WildTraits.Behavior != WildRules::BEHAVIOR_DRIFT && clsid == CLSID_LevitateLocomotion) {
		return(IsDown);
	}

	return(IsDown && (clsid == CLSID_HoverLocomotion || clsid == CLSID_LeapLocomotion || clsid == CLSID_KnockbackLocomotion));
}


bool FootClass::Is_Harvester(void) const
{
	if (RTTI != RTTI_UNIT) {
		return(false);
	}
	UnitTypeClass const * uc = static_cast<UnitClass const *>(this)->Class;
	return(uc != NULL && (uc->IsToHarvest || uc->IsToVeinHarvest));
}


bool FootClass::Yield_To_Priority_Mover(FootClass const * mover, Cell const & blocked_cell, FacingType preferred_dir)
{
	if (!IsActive || IsInLimbo || IsFalling || CurrentTube >= TUBE_FIRST || In_Air()) {
		return(false);
	}
	if (TClass == NULL || TClass->IsTrain || !Can_Scatter() || Current_Mission_Control().IsParalyzed || Current_Mission_Control().IsZombie) {
		return(false);
	}
	if (In_Radio_Contact()) {
		return(false);
	}
	if (RTTI == RTTI_UNIT) {
		UnitClass const * unit = static_cast<UnitClass const *>(this);
		if (unit->IsDumping || unit->IsHarvesting) {
			return(false);
		}
	}
	if (mover != NULL && (mover->House == NULL || !mover->House->Is_Ally(this))) {
		return(false);
	}
	if (Locomotion != NULL && Locomotion->Is_Really_Moving_Now()) {
		return(false);
	}

	Cell const here = Get_Cell();
	if (RouteQueue.Count() > 0 && NavCom != NULL && NavCom != &Map[blocked_cell]) {
		Cell const nav_cell = NavCom->Center_Coord().As_Cell();
		if (nav_cell != here && TunnelTraffic::Chebyshev(here.X, here.Y, nav_cell.X, nav_cell.Y) <= 1
			&& !Map[nav_cell].Has_Tunnel() && TryTryAgain >= PATH_RETRY - 1) {
			return(false);
		}
	}

	// Build up to mover's next 4 Path steps (plus current cell) so yielding avoids its corridor.
	Cell mover_lane[5];
	int lane_count = 0;
	if (mover != NULL) {
		Cell mcell = mover->Center_Coord().As_Cell();
		mover_lane[lane_count++] = mcell;
		for (int step = 0; step < 4 && step < ARRAY_SIZE(mover->Path); step++) {
			FacingType const face = mover->Path[step];
			if (face < FACING_FIRST || face >= FACING_COUNT) {
				break;
			}
			mcell = Adjacent_Cell(mcell, face);
			mover_lane[lane_count++] = mcell;
		}
	}

	int mover_dir8 = static_cast<int>(PrimaryFacing.Current().As_Dir8());
	if (preferred_dir >= FACING_FIRST && preferred_dir < FACING_COUNT) {
		mover_dir8 = static_cast<int>(preferred_dir);
	} else if (mover != NULL) {
		if (mover->Path[0] >= FACING_FIRST && mover->Path[0] < FACING_COUNT) {
			mover_dir8 = static_cast<int>(mover->Path[0]);
		} else {
			mover_dir8 = static_cast<int>(mover->PrimaryFacing.Current().As_Dir8());
		}
	}

	auto is_harv_keep_lane = [&](Cell const & cand) {
		HarvWait::Point const pt{cand.X, cand.Y};
		for (int bi = 0; bi < Buildings.Count(); bi++) {
			BuildingClass const * b = Buildings[bi];
			if (b == NULL || !b->IsActive || b->IsInLimbo || b->Class == NULL) {
				continue;
			}
			if (!b->Class->IsRefinery && !b->Class->IsWeeder) {
				continue;
			}
			if (House != NULL && !House->Is_Ally(b->House)) {
				continue;
			}
			Cell const orig = b->Get_Cell();
			int const w = b->Class->Width();
			int const h = b->Class->Height();
			HarvWait::Rect const lane = HarvWait::Lane_Of(HarvWait::Rect{orig.X, orig.Y, w, h});
			if (lane.Contains(pt)) {
				return(true);
			}
			Cell const approach(orig.X + w, orig.Y + 1);
			if (!Map.In_Local_Radar(approach) || !Map.Is_Same_Cell_Zone(orig, approach, TClass->MZone, false, false, false)) {
				HarvWait::Rect const top_apron{orig.X + w - 2, orig.Y - 1, 3, 1};
				HarvWait::Rect const bot_apron{orig.X + w - 2, orig.Y + h, 3, 1};
				if (top_apron.Contains(pt) || bot_apron.Contains(pt)) {
					return(true);
				}
			}
		}
		return(false);
	};

	Cell yield_cell = CELL_NONE;
	for (int attempt = 0; attempt < FACING_COUNT; attempt++) {
		FacingType const dir = static_cast<FacingType>(TunnelTraffic::Pick_Lateral_Yield_Dir(mover_dir8, attempt));
		Cell const cand = Adjacent_Cell(here, dir);
		if (cand == here || cand == blocked_cell || !Map.In_Local_Radar(cand)) {
			continue;
		}
		CellClass const * cptr = &Map[cand];
		if (cptr->Land_Type() == LAND_TUNNEL || cptr->Has_Tunnel() || cptr->IsUnderBridge != IsOnBridge) {
			continue;
		}
		if (IsLocked && !Is_In_Same_Zone(cand)) {
			continue;
		}
		bool hits_lane = false;
		for (int k = 0; k < lane_count; k++) {
			if (mover_lane[k] == cand) {
				hits_lane = true;
				break;
			}
		}
		if (hits_lane || is_harv_keep_lane(cand)) {
			continue;
		}
		if (Can_Enter_Cell(cptr, dir, Get_Cell_Height()) != MOVE_OK) {
			continue;
		}
		yield_cell = cand;
		break;
	}

	if (yield_cell == CELL_NONE) {
		return(false);
	}

	// Clear stale aim/idle turning before stepping aside so turretless vehicles do not freeze.
	if (PrimaryFacing.Is_Rotating()) {
		DirType const cur = PrimaryFacing.Current();
		PrimaryFacing.Set_Desired(cur);
		PrimaryFacing.Set(cur);
	}

	if (NavCom != NULL && NavCom != &Map[blocked_cell]) {
		RouteQueue.Add_Head(NavCom);
	}
	Assign_Destination(&Map[yield_cell], false);
	return(true);
}


bool FootClass::Request_Priority_Yield_At(Cell const & cell, bool on_bridge) const
{
	if (!IsActive || IsInLimbo || !Map.In_Local_Radar(cell) || House == NULL) {
		return(false);
	}
	for (ObjectClass * occ = Map[cell].Cell_Occupier(on_bridge); occ != NULL; occ = occ->Next) {
		if (occ != this && occ->Is_Foot()) {
			FootClass * foot_occ = static_cast<FootClass *>(occ);
			if (foot_occ->Yield_To_Priority_Mover(this, cell)) {
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Must this object wait before a tunnel, instead of taking the next step of its path?
/// It waits when the way in on that step is not free. Before a tunnel of one lane it waits in the open, off the lane between
/// the rocks, for as long as somebody comes the other way.
/// </summary>
/// <param name="next">The cell that the next step leads to.</param>
/// <returns>bool; Is the tunnel shut to this object for now?</returns>
bool FootClass::Is_Tunnel_Shut(CellClass const & next) const
{
	if (Path[1] == FACING_COUNT && next.Has_Tunnel() && !next.Can_Enter_Tunnel(this)) {
		return(true);
	}

	Cell cell = next.CellID;
	for (int ahead = 1; ahead < TunnelSet::Shape::LANE_MOST + TunnelSet::Shape::ROOM_TO_LEAVE; ahead++) {
		FacingType const face = Path[ahead];
		if (face == FACING_COUNT) {
			return(Map[cell].Has_Tunnel() && TubeClass::Is_Lane_Taken(Map[cell].Tube, ahead, this));
		}
		if (face < FACING_FIRST || face > FACING_COUNT) {
			return(false);
		}
		cell = ::Adjacent_Cell(cell, face);
	}
	return(false);
}


bool FootClass::Handle_Tunnel_Entry_Block(Coord const & dest_coord)
{
	if (!IsToPathAroundBlockage) {
		IsToPathAroundBlockage = true;
		BlockagePathDelay = Rule->BlockagePathDelay;
		return(false);
	}
	if (BlockagePathDelay == 0 && PathDelay == 0 && dest_coord != COORD_NONE) {
		bool const ok = Basic_Path(dest_coord.As_Cell(), 0, AStarClass::AVOIDANCE_HARD);
		PathDelay = Rule->PathDelay * TICKS_PER_MINUTE;
		if (!IsActive || IsInLimbo) {
			return(false);
		}
		if (ok) {
			JumpJet_To_Walk();
			IsToPathAroundBlockage = false;
			return(true);
		}
		BlockagePathDelay = Rule->BlockagePathDelay;
	}
	return(false);
}


bool FootClass::Advance_Or_Clear_Destination(void)
{
	if (RouteQueue.Count() > 0) {
		AbstractClass * next = RouteQueue[0];
		RouteQueue.Delete_Index(0);
		if (next != NULL) {
			TryTryAgain = PATH_RETRY;
			Assign_Destination(next, false);
			return(true);
		}
	}
	Assign_Destination(NULL);
	return(false);
}
