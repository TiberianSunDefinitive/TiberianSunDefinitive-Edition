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

/* $Header: /CounterStrike/FLY.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : FLY.CPP                                                      *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 24, 1994                                               *
 *                                                                                             *
 *                  Last Update : June 5, 1995 [JLB]                                           *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   FlyClass::Fly_Speed -- Sets the flying object to the speed specified.                     *
 *   FlyClass::Physics -- Performs vector physics (movement).                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"
#include "badlandsfloodruntime.h"
#include "animcreate.h"
#include "huntertarget.h"

#include "fly.h"

#include "_map.h"
#include "_rand.h"
#include "_rtti.h"
#include "_rules.h"
#include "aidefence.h"
#include "aifix.h"
#include "aircraft.h"
#include "airctype.h"
#include "aivision.h"
#include "anim.h"
#include "animtype.h"
#include "benchplay.h"
#include "bgfxbackend.h"
#include "building.h"
#include "builtype.h"
#include "ccrand.h"
#include "collapsefx.h"
#include "cell.h"
#include "combat.h"
#include "coord.h"
#include "crc.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "droplz.h"
#include "face.h"
#include "flightattitude.h"
#include "flightdynamics.h"
#include "foot.h"
#include "gamemode.h"
#include "ion.h"
#include "globals.h"
#include "gpusprite.h"
#include "renderinterp.h"
#include "house.h"
#include "houstype.h"
#include "iflyctrl.h"
#include "incdec.h"
#include "inline.h"
#include "map.h"
#include "partsys.h"
#include "rulegate.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "session.h"
#include "spawner.h"
#include "viewdiag.h"
#include "sun.h"
#include "super.h"
#include "team.h"
#include "terrain.h"
#include "unit.h"
#include "unittype.h"
#include "weapon.h"

#include "layer.hh"
#include "voxel.h"

#include <algorithm>
#include <vector>

static const int const1 = 16;
static const int const2 = 16;
static const int const3 = 6;
static const int const4 = 0;
//static const float const5 = 0.02;
static const int const6 = 10;

// Bench only ([Benchmark] AirTrace=yes): one line per dropship per frame, for tracing its flight.
static void Air_Trace(FootClass * linked, char const * where, Coord const & dest, double speed, double target, int level, bool moving, bool landing, bool takeoff)
{
	if (!Viewdiag_Air_Trace() || linked == NULL || !linked->TClass->IsDropship) {
		return;
	}
	Cell const here = linked->PositionCoord.As_Cell();
	Cell const to = (dest == COORD_NONE) ? Cell(-1, -1) : dest.As_Cell();
	Cell const nav = (linked->NavCom != NULL) ? linked->NavCom->Center_Coord().As_Cell() : Cell(-1, -1);
	DebugString("[AIRTRACE] f=%d id=%d %s m=%s q=%s st=%d agl=%d z=%d cell=%d,%d gh=%d spd=%.2f tgt=%.2f fl=%d mv=%d ld=%d to=%d dest=%d,%d nav=%d,%d cargo=%d lr=%d pr=%d hu=%d house=%s\n",
		(int)Frame, (int)linked->Fetch_ID(), where, MissionClass::Mission_Name(linked->Get_Mission()), MissionClass::Mission_Name(linked->MissionQueue),
		(int)linked->Status, linked->HeightAGL, linked->PositionCoord.Z, (int)here.X, (int)here.Y, Map.Get_Height_GL(linked->PositionCoord),
		speed, target, level, moving ? 1 : 0, landing ? 1 : 0, takeoff ? 1 : 0, (int)to.X, (int)to.Y, (int)nav.X, (int)nav.Y,
		linked->Cargo.How_Many(), Map.In_Local_Radar(here) ? 1 : 0, Map.In_Playable_Radar(here) ? 1 : 0,
		(linked->House != NULL && linked->House->Is_Human_Player()) ? 1 : 0, (linked->House != NULL) ? (char const *)linked->House->IniName : "-");
}

/// <summary>
/// Constructs a flying locomotor.
/// The aircraft starts out grounded, idle, and with nowhere to be. It will not stir until
/// the owning object hands it a destination.
/// </summary>
FlyLocomotionClass::FlyLocomotionClass(void) :
	BASECLASS(),
	DestinationCoord(COORD_NONE),
	HeadToCoord(COORD_NONE),
	IsMoving(false),
	FlightLevel(0),
	TargetSpeed(0.0),
	CurrentSpeed(0.0),
	IsTakingOff(false),
	IsLanding(false),
	CommencedLanding(false),
	IsTumbling(false),
	CurrentROT(0),
	Riser(0),
	IsElevating(false),
	HTOLPhase(HTOL_NONE),
	HTOLAnchor(COORD_NONE),
	HTOLRunwayFacing(DIR_S),
	HTOLThresholdOffset(-160),
	HTOLPatternLeft(false),
	HTOLOrbiting(false),
	VelX_Q8(0),
	VelY_Q8(0),
	VelZ_Q8(0),
	RemX_Q8(0),
	RemY_Q8(0),
	RemZ_Q8(0),
	PrevFacing16(0),
	CrashBankSign(0),
	HasFlightVel(false)
{
}


bool FlyLocomotionClass::Flight_Dynamics_Active(void) const
{
	return(Rule != NULL && Rule->IsFlightDynamics);
}


void FlyLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	// Skip hashing while inactive so OFF checksums remain identical to 45ed1135.
	if (HasFlightVel || VelX_Q8 != 0 || VelY_Q8 != 0 || VelZ_Q8 != 0 ||
		RemX_Q8 != 0 || RemY_Q8 != 0 || RemZ_Q8 != 0 || PrevFacing16 != 0 || CrashBankSign != 0) {
		crc(VelX_Q8);
		crc(VelY_Q8);
		crc(VelZ_Q8);
		crc(RemX_Q8);
		crc(RemY_Q8);
		crc(RemZ_Q8);
		crc(PrevFacing16);
		crc(CrashBankSign);
		crc(HasFlightVel);
	}
}


static void Nudge_Toward_Dest_Center(FootClass * linked, Coord const & dest, bool is_htol)
{
	if (linked->Strength > 0 && dest != COORD_NONE) {
		if (!is_htol && (linked->Mission != MISSION_ENTER || linked->NavCom == NULL ||
			linked->NavCom->RTTI != RTTI_BUILDING ||
			!((BuildingClass *)linked->NavCom)->Class->IsHelipad)) {

			Coord center = Coord(Cell(dest), 0);
			Coord current = linked->Get_Coord();
			int const nudge_dist = Point2D(current).Distance_To(Point2D(center));
			if (nudge_dist > 0) {
				int const step = std::min(5, nudge_dist);
				Coord snapped = (step >= nudge_dist)
					? Coord(center.X, center.Y, current.Z)
					: Move_Coord(current, Direction(current, center), step);
				linked->Set_Coord(snapped);
			}
		}
	}
}


/// <summary>
/// Destroys the flying locomotor.
/// </summary>
FlyLocomotionClass::~FlyLocomotionClass(void)
{
}


/// <summary>
/// Is the aircraft under way?
/// This routine reports the aircraft's intent rather than its speed, so it stays true for
/// an aircraft that has been told to go somewhere but has yet to build up any speed.
/// </summary>
/// <returns>bool; Is the aircraft moving or trying to?</returns>
boolean STDMETHODCALLTYPE FlyLocomotionClass::Is_Moving(void)
{
	return(IsMoving || LinkedTo->PitchAngle > 0);
}


/// <summary>
/// Is the aircraft actually in motion at this moment?
/// Unlike Is_Moving, this routine pays no attention to intent and merely reports whether
/// the aircraft has any speed at all.
/// </summary>
/// <returns>bool; Is the aircraft moving right now?</returns>
boolean STDMETHODCALLTYPE FlyLocomotionClass::Is_Moving_Now(void)
{
	if (CurrentSpeed == 0) {
		return(false);
	}
	return(true);
}


/// <summary>
/// Fetches the coordinate that the aircraft is heading for.
/// </summary>
/// <returns>Returns with the destination coordinate. If the aircraft is not going
/// anywhere, COORD_NONE is returned.</returns>
Coord STDMETHODCALLTYPE FlyLocomotionClass::Destination(void)
{
	if (Is_Moving()) {
		return(DestinationCoord);
	}
	return(COORD_NONE);
}


/// <summary>
/// Performs the per frame processing for the flying object.
/// This is the main entry point that the owning object calls every game frame. It gives
/// the aircraft its chance to change mission, rotate, move, land or take off, and to be
/// disposed of if it has wandered off the edge of the world.
/// </summary>
/// <returns>bool; Is the aircraft still under way?</returns>
boolean STDMETHODCALLTYPE FlyLocomotionClass::Process(void)
{
	Air_Trace(LinkedTo, "tick", DestinationCoord, CurrentSpeed, TargetSpeed, FlightLevel, IsMoving, IsLanding, IsTakingOff);

	if (!IsLanding && !IsTakingOff && TargetSpeed >= 1.0 && FlightLevel == 0) {
		FlightLevel = LinkedTo->TClass->Flight_Level();
	}

	if (LinkedTo->TClass->IsHunterSeeker && !LinkedTo->TarCom) {
		Acquire_Hunter_Seeker_Target();
		if (LinkedTo->TarCom) {
			IsLanding = false;
			FlightLevel = LinkedTo->TClass->Flight_Level();
			if (LinkedTo->In_Radio_Contact() != NULL) {
				LinkedTo->Transmit_Message(RADIO_OVER_OUT);
			}
			LinkedTo->Assign_Mission(MISSION_ATTACK);
			LinkedTo->Commence();
		}
	}

	/*
	**	A Mission change can always occur if the aircraft is landed or flying.
	*/
	if (LinkedTo->Strength > 0 && !IsLanding && !IsTakingOff && LinkedTo->Ready_To_Commence()) {
		LinkedTo->Commence();
	}

	/*
	**	Fixed-wing HTOL pattern, orbit, and takeoff roll steering.
	*/
	if (Is_HTOL_Craft()) {
		if (HeadToCoord != COORD_NONE && Process_HTOL_Taxi()) {
			return(Is_Moving());
		}
		Step_HTOL_Navigation();
	}

	/*
	**	Handle any body rotation at this time. Body rotation can occur even if the
	**	flying object is not actually moving.
	*/
	Rotation_AI();

	/*
	**	Handle any aircraft movement at this time.
	*/
	Movement_AI();

	if (!Is_Powered()) return(false);

	if (!LinkedTo->IsActive) return(false);

	if (LinkedTo->Strength > 0 &&
		DestinationCoord != COORD_NONE &&
		!IsLanding && !IsTakingOff && LinkedTo->HeightAGL > 0 &&
		!(Is_HTOL_Craft() && (HTOLPhase != HTOL_NONE || HTOLOrbiting || HTOL_Is_Air_Combat()))) {
		Nearing_Target(true, DestinationCoord);
	}

	/*
	**	Handle landing and taking off logic. Helicopters are prime users of this technique. The
	**	aircraft will either gain or lose altitude as appropriate. As the aircraft transitions
	**	between flying level and ground level, it will be moved into the appropriate render
	**	layer.
	*/
	if (LinkedTo->Strength > 0) {
		Landing_Takeoff_AI();
	}

	/*
	**	When aircraft leave the edge of the map, they might get destroyed. This occurs if the
	**	aircraft is a non-player produced unit and it has completed its mission. A transport
	**	helicopter that has already delivered reinforcements is a good example of this.
	*/
	Edge_Of_World_AI();

	return(Is_Moving());
}


/// <summary>
/// Assigns a new destination for the aircraft to fly to.
/// This routine is how the owning object steers the aircraft. A real destination starts
/// the aircraft moving, taking off first if it is still on the ground. An empty
/// destination is a request to stop, which brings a flying aircraft down to land.
/// </summary>
/// <param name="to">The coordinate to head for, or COORD_NONE to stop and land.</param>
void STDMETHODCALLTYPE FlyLocomotionClass::Move_To(Coord to)
{
	if (Is_HTOL_Craft()) {
		if (LinkedTo->StunDuration > 0 || !Is_Powered()) {
			return;
		}
		if ((Coord)to == COORD_NONE) {
			if (HeadToCoord != COORD_NONE || (HTOLPhase >= HTOL_DOWNWIND && HTOLPhase <= HTOL_ROLLOUT)) {
				return;
			}
			if (LinkedTo->HeightAGL <= 0) {
				DestinationCoord = COORD_NONE;
				IsMoving = false;
				HTOLOrbiting = false;
				HTOLPhase = HTOL_NONE;
			} else {
				Begin_HTOL_Orbit(LinkedTo->PositionCoord);
			}
			IsElevating = false;
			return;
		}

		if (HTOLPhase >= HTOL_DOWNWIND && HTOLPhase <= HTOL_ROLLOUT &&
			LinkedTo->Mission == MISSION_ENTER && LinkedTo->NavCom != NULL) {
			BuildingClass const * strip = LinkedTo->NavCom->RTTI == RTTI_BUILDING ? static_cast<BuildingClass const *>(LinkedTo->NavCom) : NULL;
			if (to.As_Cell() == HTOLAnchor.As_Cell() || (strip != NULL && strip->Is_Multi_Dock() &&
				strip->Docking_Coord() == HTOLAnchor && to.As_Cell() == strip->Docking_Coord_For(LinkedTo).As_Cell())) {
				return;
			}
		}

		HTOLOrbiting = false;
		if (HTOLPhase >= HTOL_DOWNWIND) {
			HTOLPhase = HTOL_NONE;
			IsLanding = false;
		}
		bool const already_docked = (LinkedTo->HeightAGL <= 0 && !IsTakingOff && HTOLPhase == HTOL_NONE && !IsLanding &&
			LinkedTo->Mission == MISSION_ENTER && LinkedTo->In_Radio_Contact() &&
			::Distance(Point2D(LinkedTo->PositionCoord), Point2D((Coord)to)) <= HTOL::ROLLOUT_DONE_LEPTONS);
		if (already_docked) {
			IsMoving = false;
			IsElevating = false;
			DestinationCoord = COORD_NONE;
			return;
		}
		DestinationCoord = to;
		if (LinkedTo->TarCom && LinkedTo->Ammo) {
			DestinationCoord.Z = LinkedTo->TClass->Flight_Level() + Map.Get_Height_GL(to);
		}
		if (RuleGate::HTOL_Air_Combat() && LinkedTo->HeightAGL > 0) {
			TargetSpeed = 1.0;
			FlightLevel = LinkedTo->TClass->Flight_Level();
		}
		IsMoving = true;
		if (LinkedTo->Strength > 0 && !IsTakingOff && (IsLanding || LinkedTo->HeightAGL <= 0)) {
			Take_Off();
		}
		IsElevating = Is_Locked_To_Straight_Flight();
		return;
	}

	if (((Coord)to).As_Cell() != DestinationCoord.As_Cell() || !IsLanding) {

		if (LinkedTo->StunDuration <= 0 && Is_Powered()) {

			if ((Coord)to == COORD_NONE) {
				int landing_altitude = 0;
				IFlyControlPtr flyctrl(LinkedTo);
				if (flyctrl != NULL) {
					landing_altitude = flyctrl->Landing_Altitude();
				}

				if ((LinkedTo->HeightAGL > landing_altitude || IsTakingOff) && !IsLanding) {
					DestinationCoord = LinkedTo->PositionCoord;
					Land();
				} else {
					DestinationCoord = COORD_NONE;
				}
				IsElevating = false;
			} else {
				DestinationCoord = to;

				if (LinkedTo->TarCom && LinkedTo->Ammo) {
					DestinationCoord.Z = LinkedTo->TClass->Flight_Level() + Map.Get_Height_GL(to);
				}

				IFlyControlPtr flyctrl(LinkedTo);
				int landing_altitude = 0;
				if (flyctrl != NULL) {
					landing_altitude = flyctrl->Landing_Altitude();
				}

				IsMoving = true;

				if (DropLZ::Should_Slide_Instead_Of_Takeoff(LinkedTo->TClass->IsDropship, IsLanding, LinkedTo->HeightAGL, landing_altitude)) {
					IsLanding = false;
					CommencedLanding = false;
				} else if (LinkedTo->Strength > 0 && !IsTakingOff && (IsLanding || LinkedTo->HeightAGL <= landing_altitude)) {
					Take_Off();
				}

				IsElevating = Is_Locked_To_Straight_Flight();
			}
		}
	}
}


/// <summary>
/// Brings the aircraft's travels to an end.
/// This routine looks for somewhere legal near the aircraft for it to make for, and
/// assigns that as the new destination. An aircraft with nowhere at all to go is destroyed
/// rather than left loitering in an illegal spot.
/// </summary>
void STDMETHODCALLTYPE FlyLocomotionClass::Stop_Moving(void)
{
	if (Is_Moving()) {
		if (Is_HTOL_Craft()) {
			if (HeadToCoord != COORD_NONE || (HTOLPhase >= HTOL_DOWNWIND && HTOLPhase <= HTOL_ROLLOUT)) {
				return;
			}
			if (LinkedTo->HeightAGL <= 0 && !IsTakingOff) {
				IsMoving = false;
				DestinationCoord = COORD_NONE;
				HTOLPhase = HTOL_NONE;
				HTOLOrbiting = false;
				TargetSpeed = 0.0;
				CurrentSpeed = 0.0;
			} else {
				Begin_HTOL_Orbit(LinkedTo->PositionCoord);
			}
			return;
		}

		Cell cell = LinkedTo->PositionCoord.As_Cell();
		if (!LinkedTo->IsALoaner && !Map.In_Local_Radar(cell) && !LinkedTo->Should_Delete_Off_Map()) {
			cell = Map.Closest_Edge_Cell(cell, true);
		}

		Cell nearby_cell = Map.Nearby_Location(cell, SPEED_TRACK, -1, MZONE_FLYER);
		if (nearby_cell != CELL_NONE) {

			Coord dest = nearby_cell.As_Coord();
			dest.Z = Map.Get_Height_GL(dest);
			if (Map[nearby_cell].IsUnderBridge) {
				dest.Z += Map[nearby_cell].Bridge_Height_Leptons(dest);
			}

			if (!IsLanding) {
				LinkedTo->Assign_Destination(&Map[dest]);
			}
		} else {
			if (LinkedTo->Strength > 0) {
				LinkedTo->Take_Damage(LinkedTo->Strength, 0, Rule->C4Warhead, NULL, true, true);
				DestinationCoord = COORD_NONE;
			}
		}
	}
}


/***********************************************************************************************
 * AircraftClass::Landing_Takeoff_AI -- Handle aircraft take off and landing processing.       *
 *                                                                                             *
 *    This routine handles the tricky maneuver of taking off and landing. The process of       *
 *    landing is not entirely safe and thus the aircraft may be destroyed as a consequence.    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the aircraft destroyed by this process?                                  *
 *                                                                                             *
 * WARNINGS:   Only call this routine once per aircraft per game logic loop. Be sure to        *
 *             examine the return value and if true, abort all further processing of this      *
 *             aircraft since it is now dead.                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FlyLocomotionClass::Landing_Takeoff_AI(void)
{
	if (LinkedTo->Strength > 0) {

		/*
		**	Handle landing and taking off logic. Helicopters are prime users of this technique. The
		**	aircraft will either gain or lose altitude as appropriate. As the aircraft transitions
		**	between flying level and ground level, it will be moved into the appropriate render
		**	layer.
		*/
		if (IsLanding || IsTakingOff) {
			LayerType layer = LinkedTo->In_Which_Layer();

			LinkedTo->Mark(MARK_UP);
			Map.Remove(LinkedTo);

			if (IsLanding) {
				Process_Landing();
			}
			if (IsTakingOff) {
				Process_Take_Off();
			}

			/*
			**	Make adjustments for altitude by moving from one layer to another as
			**	necessary.
			*/
			if (layer != LinkedTo->In_Which_Layer()) {

				/*
				**	When the aircraft is about to enter the ground layer, perform on last
				**	check to see if it is legal to enter that location. If not, then
				**	start the take off process. Let the normal logic handle this
				**	change of plans.
				*/
				bool ok = true;
				if (LinkedTo->In_Which_Layer() == LAYER_GROUND && !IsTakingOff &&
					!(Is_HTOL_Craft() && LinkedTo->Contact_With_Whom() != NULL)) {
					CellClass & lz_cell = Map[(Coord const &)LinkedTo->PositionCoord];
					if (!LinkedTo->Is_LZ_Clear(&lz_cell)) {
						if (LinkedTo->TClass->IsDropship) {
							for (ObjectClass * occ = lz_cell.Cell_Occupier(); occ != NULL; ) {
								ObjectClass * next_occ = occ->Next;
								if (occ != LinkedTo && occ->Is_Foot() && LinkedTo->House->Is_Ally(occ)) {
									occ->Scatter(LinkedTo->PositionCoord, true, true);
								}
								occ = next_occ;
							}
						}
						// Relocate off the blocked touchdown cell so the aircraft does not climb
						// straight back up and drop onto the exact same occupied spot in a loop.
						if (LinkedTo->RTTI == RTTI_AIRCRAFT) {
							AircraftClass * craft = static_cast<AircraftClass *>(LinkedTo);
							AbstractClass * anchor = (craft->Class->IsDropship && craft->IsALoaner && craft->Team == NULL && craft->ArchiveTarget != NULL)
								? craft->ArchiveTarget
								: (AbstractClass *)&lz_cell;
							AbstractClass * alt = craft->New_LZ(anchor);
							if (alt != NULL && alt != &lz_cell && craft->Is_LZ_Clear(alt)) {
								craft->Assign_Destination(alt);
								DestinationCoord = alt->Destination_Coord();
								IsMoving = true;
								CommencedLanding = false;
							}
						}
						IsLanding = false;
						Take_Off();
						IsTakingOff = true;
						LinkedTo->IsOnBridge = false;
						LinkedTo->Mark(MARK_UP);
						LinkedTo->HeightAGL += 10;
						LinkedTo->Mark(MARK_DOWN);
						ok = false;
					}
				}

				if (ok) {

					/*
					**	When the aircraft is close to the ground, it should exist as a ground object.
					**	This aspect is controlled by the Place_Down and Pick_Up functions.
					*/
					if (LinkedTo->In_Which_Layer() == LAYER_GROUND) {
						LinkedTo->Assign_Destination(NULL);		// Clear the navcom.
						LinkedTo->Transmit_Message(RADIO_TETHER);
						LinkedTo->Look();
					} else  {
						LinkedTo->Transmit_Message(RADIO_UNTETHER);

						/*
						**	If the navigation computer is not attached to the object this
						**	aircraft is in radio contact with, then assume that radio
						**	contact is now superfluous. Break radio contact.
						*/
						if (LinkedTo->In_Radio_Contact() && LinkedTo->NavCom && LinkedTo->NavCom != LinkedTo->Contact_With_Whom()) {
							LinkedTo->Transmit_Message(RADIO_OVER_OUT);
						}
					}
				}
			}

			// An aircraft that was destroyed while landing belongs to no layer.
			if (LinkedTo->IsActive) {
				Map.Submit(LinkedTo);
				LinkedTo->Mark(MARK_DOWN);
			}
		}
	}
	return(false);
}


/***********************************************************************************************
 * AircraftClass::Edge_Of_World_AI -- Detect if aircraft has exited the map.                   *
 *                                                                                             *
 *    Certain aircraft will be eliminated when they leave the edge of the world presumably     *
 *    after completing their mission. An exception is for aircraft that have been newly        *
 *    created as reinforcements and have not yet completed their mission.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the aircraft deleted by this routine?                                    *
 *                                                                                             *
 * WARNINGS:   Be sure to call this routine only once per aircraft per game logic loop. If     *
 *             the return value is true, then abort any further processing of this aircraft    *
 *             since it has been eliminated.                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FlyLocomotionClass::Edge_Of_World_AI(void)
{
	if (!Map.In_Local_Radar((Coord const &)LinkedTo->PositionCoord)) {
		if (LinkedTo->Mission == MISSION_RETREAT) {

			/*
			**	Check to see if there are any civilians aboard. If so, then flag the house
			**	that the civilian evacuation trigger event has been fulfilled.
			*/
			while (LinkedTo->Cargo.Is_Something_Attached()) {
				FootClass * obj = LinkedTo->Cargo.Detach_Object();

				/*
				**	Flag the owning house that civ evacuation has occurred.
				*/
				if (Counts_As_Civ_Evac(obj)) {
					obj->House->IsCivEvacuated = true;
				}

				if (obj->Team != NULL) obj->Team->IsLeaveMap = true;

				delete obj;
			}
			if (LinkedTo->Team != NULL) {
				LinkedTo->Team->IsLeaveMap = true;
			}
			Air_Trace(LinkedTo, "edge-delete", DestinationCoord, CurrentSpeed, TargetSpeed, FlightLevel, IsMoving, IsLanding, IsTakingOff);
			LinkedTo->Stun();
			LinkedTo->Delete_Me();
			return(true);
		}
	} else {
		LinkedTo->IsLocked = true;
	}
	return(false);
}


/***********************************************************************************************
 * AircraftClass::Movement_AI -- Handles aircraft physical movement logic.                     *
 *                                                                                             *
 *    This routine manages the aircraft movement across the map. If any movement occurred, the *
 *    aircraft will be flagged to be redrawn.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this routine once per aircraft per game logic loop.                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void FlyLocomotionClass::Movement_AI(void)
{
	#define FORCED_DESTRUCTION_DAMAGE 1000

	if (LinkedTo->Mission == MISSION_ENTER && IsElevating) {
		IsElevating = false;
	}

	Coord coord;

	bool const flight_dyn = Flight_Dynamics_Active();
	bool const use_flight_dyn = flight_dyn && !LinkedTo->TClass->IsHunterSeeker;

	if ((!Is_Powered() || LinkedTo->Strength == 0) && LinkedTo->HeightAGL != 0) {
		Coord newcoord = LinkedTo->Get_Coord();
		bool const was_in_radar = Map.In_Radar(newcoord.As_Cell());
		if (use_flight_dyn) {
			if (!HasFlightVel) {
				uint16_t const f16 = static_cast<uint16_t>(LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF);
				int fx = 0;
				int fy = 0;
				FlightDynamics::Heading_Unit_Q12(f16, fx, fy);
				int const spd = std::max(Apparent_Speed(), 2);
				VelX_Q8 = static_cast<int>((int64_t(fx) * spd * FlightDynamics::Q8) / FlightDynamics::Q12);
				VelY_Q8 = static_cast<int>((int64_t(fy) * spd * FlightDynamics::Q8) / FlightDynamics::Q12);
				VelZ_Q8 = -Riser * FlightDynamics::Q8;
				HasFlightVel = true;
			}
			if (CrashBankSign == 0) {
				CrashBankSign = (CurrentROT != 0)
					? (CurrentROT > 0 ? 1 : -1)
					: (LinkedTo->RockingSidewaysPerFrame >= 0.0f ? 1 : -1);
				// Give a hovering wreck forward momentum once, then let the bank bend its path.
				if (LinkedTo->Strength <= 0 && std::abs(VelX_Q8) + std::abs(VelY_Q8) < 14 * FlightDynamics::Q8) {
					int fx = 0, fy = 0;
					FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(LinkedTo->PrimaryFacing.Current().As_Int()), fx, fy);
					VelX_Q8 = (16 * fx - 3 * CrashBankSign * fy) * FlightDynamics::Q8 / FlightDynamics::Q12;
					VelY_Q8 = (16 * fy + 3 * CrashBankSign * fx) * FlightDynamics::Q8 / FlightDynamics::Q12;
					VelZ_Q8 = std::min(VelZ_Q8, -2 * FlightDynamics::Q8);
				}
			}
			bool const unpowered = !Is_Powered() && LinkedTo->Strength > 0;
			int dx = 0;
			int dy = 0;
			int dz = 0;
			if (LinkedTo->Strength <= 0 && FlightDynamics::Note_Crash_Bank != nullptr) {
				FlightDynamics::Note_Crash_Bank(LinkedTo->ID, CrashBankSign);
			}
			FlightDynamics::Step_Crash(CrashBankSign, unpowered, VelX_Q8, VelY_Q8, VelZ_Q8, RemX_Q8, RemY_Q8, RemZ_Q8, dx, dy, dz);
			coord = newcoord;
			Coord cand(newcoord.X + dx, newcoord.Y + dy, newcoord.Z + dz);
			if (was_in_radar && !Map.In_Radar(cand.As_Cell())) {
				cand.X = newcoord.X;
				cand.Y = newcoord.Y;
			}
			newcoord = cand;
			Riser = std::max(0, -VelZ_Q8 / FlightDynamics::Q8);
		} else {
			if (LinkedTo->Strength == 0) {
				Riser += 1;
			} else {
				Riser += 3;
			}
			coord = newcoord;
			newcoord.Z -= Riser;
		}

		if (Map.In_Radar(newcoord.As_Cell())) {
			Map.Get_Height_GL(newcoord);
			Map[newcoord];
			Map.Remove(LinkedTo);
			LinkedTo->Mark(MARK_UP);
			LinkedTo->Set_Coord(newcoord);
			LinkedTo->Mark(MARK_DOWN);
			Map.Submit(LinkedTo);
		} else if (use_flight_dyn) {
			// Off-map wreck: drop AGL directly so it always reaches ground and detonates instead of hanging.
			LinkedTo->Set_Height_AGL(std::max(0, LinkedTo->HeightAGL + (newcoord.Z - coord.Z)));
		}

		if (LinkedTo->HeightAGL <= 0) {
			LinkedTo->Set_Height_AGL(0);

			int damage = LinkedTo->Strength;
			if (damage == 0) {
				Cell cell = newcoord.As_Cell();
				if (AnimTypeClass const * anim = Combat_Anim(FORCED_DESTRUCTION_DAMAGE, Rule->C4Warhead, Map[cell].Land_Type(), newcoord)) {
					new AnimClass(anim, newcoord, 0, 1, ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ZGRAD), Get_Explosion_Z(newcoord));
				}
				Combat_Lighting(newcoord, FORCED_DESTRUCTION_DAMAGE, Rule->C4Warhead, false);
				Explosion_Damage(newcoord, FORCED_DESTRUCTION_DAMAGE, NULL, Rule->C4Warhead, true);
				if (LinkedTo->RTTI == RTTI_AIRCRAFT) {
					CollapseFX::Aircraft_Impacted(*static_cast<AircraftClass const *>(LinkedTo), nullptr);
				}
				LinkedTo->Delete_Me();
			} else {
				LinkedTo->Take_Damage(LinkedTo->Strength, 0, Rule->C4Warhead, NULL, true, true);
				Cell cell = newcoord.As_Cell();

				if (AnimTypeClass const * anim = Combat_Anim(damage, Rule->C4Warhead, Map[cell].Land_Type(), newcoord)) {
					new AnimClass(anim, newcoord, 0, 1, ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ZGRAD), Get_Explosion_Z(newcoord));
				}
				Combat_Lighting(newcoord, damage, Rule->C4Warhead, false);
				Explosion_Damage(newcoord, damage, NULL, Rule->C4Warhead, true);
			}
			return;
		}
		if (use_flight_dyn) {
			return;
		}
	} else {
		CrashBankSign = 0;
		if (LinkedTo->TClass->IsHunterSeeker && LinkedTo->TarCom != NULL) {
			AbstractClass * target = LinkedTo->TarCom;
			coord = target->Center_Coord();
			if ((target->RTTI == RTTI_UNIT || target->RTTI == RTTI_INFANTRY) && ((FootClass*)target)->CurrentTube >= 0) {
				coord = ((FootClass*)target)->LastTubeCoord;
			}
			int height = Map.Get_Height_GL(coord);
			if (coord.Z < height) {
				coord.Z = height;
			}
			DestinationCoord = coord;
			DirType dir = Direction(LinkedTo->Center_Coord(), coord);
			LinkedTo->PrimaryFacing.Set(dir);
			LinkedTo->SecondaryFacing.Set(dir);
		}

		if (LinkedTo->Strength > 0) {

			/*
			**	If for some strange reason, there is a valid NavCom, but this aircraft is not
			**	in a movement order, then give it a movement order.
			*/
			if (LinkedTo->NavCom != NULL && LinkedTo->Mission == MISSION_GUARD && LinkedTo->MissionQueue == MISSION_NONE) {
				LinkedTo->Assign_Mission(MISSION_MOVE);
			}
		}
	}

	if (!Is_Moving()) {
		return;
	}

	const TechnoTypeClass *ttype = LinkedTo->TClass;
	bool is_dropship = ttype->IsDropship;
	bool is_hunter_seeker = ttype->IsHunterSeeker;
	bool is_htol = Is_HTOL_Craft();

	LinkedTo->Mark(MARK_UP);

	coord = LinkedTo->Get_Coord();
	FlightDynamics::CraftKind const craft_kind = is_hunter_seeker
		? FlightDynamics::CraftKind::HunterSeeker
		: (is_dropship ? FlightDynamics::CraftKind::Dropship
			: (is_htol ? FlightDynamics::CraftKind::HTOL : FlightDynamics::CraftKind::VTOL));
	bool is_loaded_craft = false;
	if (use_flight_dyn) {
		IFlyControlPtr flyctrl(LinkedTo);
		is_loaded_craft = (LinkedTo->RTTI == RTTI_AIRCRAFT && static_cast<AircraftClass const *>(LinkedTo)->Has_Toted_Vehicle())
			|| (flyctrl != NULL && flyctrl->Is_Loaded() != 0);
		uint16_t const facing16 = static_cast<uint16_t>(LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF);
		int yaw_delta16 = 0;
		if (!HasFlightVel) {
			int fx = 0;
			int fy = 0;
			FlightDynamics::Heading_Unit_Q12(facing16, fx, fy);
			int const seed_spd = Apparent_Speed();
			VelX_Q8 = static_cast<int>((int64_t(fx) * seed_spd * FlightDynamics::Q8) / FlightDynamics::Q12);
			VelY_Q8 = static_cast<int>((int64_t(fy) * seed_spd * FlightDynamics::Q8) / FlightDynamics::Q12);
			PrevFacing16 = facing16;
			HasFlightVel = true;
		} else {
			yaw_delta16 = static_cast<int>(static_cast<short>(static_cast<unsigned short>(facing16 - PrevFacing16)));
			PrevFacing16 = facing16;
		}

		int const dist_to_dest = (DestinationCoord != COORD_NONE)
			? Distance(Point2D(DestinationCoord), Point2D(coord))
			: 0;
		bool const takeoff_roll = is_htol && HTOLPhase == HTOL_TAKEOFF_ROLL;
		bool const landing_or_docking = IsLanding
			|| (is_htol && (HTOLPhase == HTOL_FINAL_GLIDE || HTOLPhase == HTOL_ROLLOUT))
			|| (Needs_To_Land() && dist_to_dest < FlightDynamics::DOCK_ATTEN_DIST * 2);

		int sep_x = 0;
		int sep_y = 0;
		FlightDynamics::SimParams const params = FlightDynamics::Params_For(craft_kind, is_loaded_craft);
		if (params.SeparationStrengthQ8 > 0 && !IsLanding && !IsTakingOff && !takeoff_roll &&
			!(is_htol && HTOLPhase >= HTOL_FINAL_GLIDE) && LinkedTo->HeightAGL > 0) {
			for (int i = 0; i < Aircraft.Count(); i++) {
				AircraftClass const * other = Aircraft[i];
				if (other == NULL || other == LinkedTo || !other->IsActive || other->IsInLimbo || other->Strength <= 0 || other->HeightAGL <= 0) {
					continue;
				}
				if (other->House != LinkedTo->House || other->Class == NULL || other->Class->IsDropship || other->Class->IsHunterSeeker) {
					continue;
				}
				int const dx = coord.X - other->PositionCoord.X;
				int const dy = coord.Y - other->PositionCoord.Y;
				if (std::abs(dx) >= FlightDynamics::SEPARATION_RADIUS || std::abs(dy) >= FlightDynamics::SEPARATION_RADIUS) {
					continue;
				}
				if (FlyLocomotionClass const * ofly = dynamic_cast<FlyLocomotionClass const *>(other->Locomotion.GetInterfacePtr())) {
					if (ofly->Is_Landing_Now() || ofly->Is_Taking_Off_Now()) {
						continue;
					}
				}
				FlightDynamics::Accumulate_Separation_Q8(
					LinkedTo->Fetch_ID(),
					other->Fetch_ID(),
					dx,
					dy,
					params.SeparationStrengthQ8,
					sep_x,
					sep_y);
			}
			FlightDynamics::Clamp_Vector_Q8(sep_x, sep_y, std::max(1, (int)ttype->MaxSpeed) * 64);
		}

		int wind_x = 0;
		int wind_y = 0;
		if (IonStormClass::Weather_Is_Active() && LinkedTo->HeightAGL > 0 && !takeoff_roll && !IsLanding &&
			!(is_htol && HTOLPhase >= HTOL_FINAL_GLIDE)) {
			FlightDynamics::Compute_Wind_Push_Q8(
				craft_kind,
				IonStormClass::Sim_Wind_Direction(),
				IonStormClass::Sim_Wind_Speed(),
				(int)ttype->MaxSpeed,
				is_loaded_craft,
				wind_x,
				wind_y);
		}

		int step_x = 0;
		int step_y = 0;
		FlightDynamics::Step_Horizontal(
			craft_kind,
			is_loaded_craft,
			facing16,
			yaw_delta16,
			Apparent_Speed(),
			dist_to_dest,
			landing_or_docking,
			takeoff_roll,
			sep_x,
			sep_y,
			wind_x,
			wind_y,
			VelX_Q8,
			VelY_Q8,
			step_x,
			step_y,
			RemX_Q8,
			RemY_Q8);
		coord.X += step_x;
		coord.Y += step_y;
	} else {
		Physics(coord, LinkedTo->PrimaryFacing.Current());
	}

	if (!Map.In_Radar(coord.As_Cell())) {
		Cell edge = Map.Cell_To_LocalRect(coord.As_Cell());
		if (edge.X < Map.MapRect.Width / 2) {
			coord.X += CELL_LEPTON_W / 2;
		} else {
			coord.X -= CELL_LEPTON_W / 2;
		}

		if (!Map.In_Radar(coord.As_Cell())) {
			coord = Coord_Scatter(coord, CELL_LEPTON / 4, false);
		}
	}

	if (Map.In_Radar(coord.As_Cell())) {
		LinkedTo->Set_Coord(coord);
	}

	int bridge_height = 0;
	int current_height = LinkedTo->HeightAGL;
	Coord const linked_pos = LinkedTo->Get_Coord();
	CellClass const & linked_cell = Map[linked_pos];
	int const linked_bh = linked_cell.IsUnderBridge ? linked_cell.Bridge_Height_Leptons(linked_pos) : 0;
	if (!LinkedTo->IsOnBridge && linked_cell.IsUnderBridge && current_height >= linked_bh) {
		current_height -= linked_bh;
		bridge_height = linked_bh;
	}

	Coord dest = DestinationCoord;
	Coord cur = LinkedTo->Get_Coord();
	int dist = Distance(Point2D(dest), Point2D(cur));

	if (use_flight_dyn && LinkedTo->Strength > 0) {
		bool const takeoff_roll = is_htol && HTOLPhase == HTOL_TAKEOFF_ROLL;
		if (!takeoff_roll) {
			Coord const cur_pos = LinkedTo->Get_Coord();
			int const cur_ground_z = Map.Get_Height_GL(cur_pos);
			bool const under_bridge = Map[cur_pos].IsUnderBridge;
			int const deck_bh = under_bridge ? Map[cur_pos].Bridge_Height_Leptons(cur_pos) : 0;
			int const deck_z = cur_ground_z + deck_bh;
			int const cur_z = cur_pos.Z;
			int const floor_z = (under_bridge && (LinkedTo->IsOnBridge || bridge_height > 0)) ? deck_z : cur_ground_z;
			int ahead_max_ground_z = floor_z;

			if (!IsLanding && !(is_htol && HTOLPhase >= HTOL_FINAL_GLIDE)) {
				int dir_x = VelX_Q8;
				int dir_y = VelY_Q8;
				int mag = FlightDynamics::Isqrt64(int64_t(dir_x) * dir_x + int64_t(dir_y) * dir_y);
				if (mag < FlightDynamics::Q8) {
					int fx = 0;
					int fy = 0;
					FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF), fx, fy);
					dir_x = fx;
					dir_y = fy;
					mag = FlightDynamics::Q12;
				}
				for (int step = 1; step <= 3; step++) {
					int const look = step * CELL_LEPTON_W;
					Coord sample(
						cur_pos.X + static_cast<int>((int64_t(dir_x) * look) / mag),
						cur_pos.Y + static_cast<int>((int64_t(dir_y) * look) / mag),
						cur_pos.Z);
					if (Map.In_Radar(sample.As_Cell())) {
						int sample_gz = Map.Get_Height_GL(sample);
						if (Map[sample].IsUnderBridge) {
							sample_gz += Map[sample].Bridge_Height_Leptons(sample);
						}
						if (sample_gz > ahead_max_ground_z) {
							ahead_max_ground_z = sample_gz;
						}
					}
				}
			}

			int desired_agl = FlightLevel;
			if (IsLanding) {
				IFlyControlPtr flyctrl(LinkedTo);
				if (flyctrl != NULL) {
					desired_agl = std::max(desired_agl, static_cast<int>(flyctrl->Landing_Altitude()));
				}
			}
			bool const retreating_dropship = is_dropship && LinkedTo->Get_Mission() == MISSION_RETREAT;
			int new_z = cur_z;
			FlightDynamics::Step_Vertical(
				craft_kind,
				is_loaded_craft,
				IsLanding,
				IsTakingOff,
				retreating_dropship,
				cur_z,
				floor_z,
				ahead_max_ground_z,
				desired_agl,
				VelZ_Q8,
				RemZ_Q8,
				new_z);
			// Settle IsOnBridge before Set_Height_AGL because Set_Height_AGL adds Bridge_Height_Leptons when set.
			if (under_bridge && new_z <= deck_z && (LinkedTo->IsOnBridge || bridge_height > 0)) {
				LinkedTo->IsOnBridge = true;
			} else if (new_z > deck_z) {
				LinkedTo->IsOnBridge = false;
			}
			LinkedTo->Set_Height_AGL(std::max(0, new_z - cur_ground_z - (LinkedTo->IsOnBridge ? deck_bh : 0)));
			if (IsLanding || new_z < cur_z) {
				Nudge_Toward_Dest_Center(LinkedTo, DestinationCoord, is_htol);
			}
		}
	} else {
		if (current_height < FlightLevel && LinkedTo->Strength > 0) {
			bool is_loaded = false;
			IFlyControlPtr flyctrl(LinkedTo);
			if (flyctrl != NULL) {
				is_loaded = flyctrl->Is_Loaded() != 0;
			}

			if (is_dropship) {
				int climb = FlightLevel - current_height;
				if (climb > 16) {
					climb = 16;
				}
				LinkedTo->Set_Height_AGL(bridge_height + current_height + climb);
			} else if (is_hunter_seeker) {
				if (IsTakingOff) {
					int climb = FlightLevel - current_height;
					climb = std::min(Rule->HunterSeekerEmergeSpeed, climb);
					LinkedTo->Set_Height_AGL(bridge_height + current_height + climb);
				} else {
					int climb = FlightLevel - current_height;
					climb = std::min(Rule->HunterSeekerAscentSpeed, climb);
					LinkedTo->Set_Height_AGL(bridge_height + current_height + climb);
				}
			} else {
				int climb = FlightLevel - current_height;
				climb = std::min(is_loaded ? 10 : 20, climb);
				LinkedTo->Set_Height_AGL(bridge_height + current_height + climb);
			}

			LinkedTo->IsOnBridge = false;
		}

		/*
		**	A dropship leaving the map only climbs: where the ground falls away below it, it keeps its
		**	altitude rather than following the terrain down (on a canyon map that read as bobbing).
		*/
		bool const descends = (is_dropship && LinkedTo->Strength > 0)
			? DropLZ::Dropship_Descends(LinkedTo->Get_Mission() == MISSION_RETREAT, IsLanding, current_height, FlightLevel)
			: current_height > FlightLevel;

		if (descends || LinkedTo->Strength == 0) {
			int descent = current_height - FlightLevel;

			if (is_dropship) {
				if (IsLanding) {
					int limit = descent / 20 + 10;
					descent = std::min(std::min(limit, 48), descent);
				} else if (FlightLevel == LinkedTo->TClass->Flight_Level()) {
					if (current_height > 16) {
						descent = 16;
					} else {
						descent = current_height;
					}
				} else {
					if (current_height > 6) {
						descent = 6;
					} else {
						descent = current_height;
					}
				}
			} else if (is_hunter_seeker) {
				descent = std::min(Rule->HunterSeekerDescentSpeed, current_height);
			} else if (is_htol && HTOLPhase == HTOL_FINAL_GLIDE) {
				descent = std::clamp(descent, 1, 24);
			} else {
				if (descent / 20 < descent) {
					descent /= 20;
				}
				if (descent >= 50) {
					descent = 50;
				} else if (descent <= 20) {
					descent = 20;
				}
			}

			current_height -= descent;
			if (LinkedTo->Strength == 0 && current_height <= 1) {
				current_height = 1;
			} else if (current_height < 0) {
				current_height = 0;
			}

			if (current_height == 0 && bridge_height > 0) {
				LinkedTo->IsOnBridge = true;
				bridge_height = 0;
			}

			LinkedTo->Set_Height_AGL(bridge_height + current_height);

			Nudge_Toward_Dest_Center(LinkedTo, DestinationCoord, is_htol);
		}
	}

	if (is_htol && HTOLPhase == HTOL_TAKEOFF_ROLL) {
		TargetSpeed = 1.0;
	} else if (LinkedTo->Strength > 0 && Is_In_Flight() && DestinationCoord != COORD_NONE) {
		IFlyControlPtr flyctrl(LinkedTo);

		if (is_htol && (HTOLPhase != HTOL_NONE || HTOLOrbiting)) {
			// TargetSpeed and FlightLevel are driven by Step_HTOL_Navigation().
		} else if (!Needs_To_Land()) {
			TargetSpeed = 1.0;
		} else {
			if (LinkedTo->TClass->IsHunterSeeker) {
				if (!IsTakingOff && LinkedTo->TarCom != NULL) {
					TargetSpeed = 1.0;
				} else {
					TargetSpeed = 0.0;
				}
			} else {
				double speed = (double)dist / (double)ttype->SlowdownDistance;
				if (1.0 < speed) {
					speed = 1.0;
				}
				TargetSpeed = speed;

				if (TargetSpeed < 0.1) {
					if (dist > CELL_LEPTON / 3) {
						TargetSpeed = 0.1;
					} else {
						TargetSpeed = 0.0;
						CurrentSpeed *= 0.5;
					}
				}

				if ((double)dist < CurrentSpeed) {
					CurrentSpeed = (double)dist;
				}

				if (TargetSpeed == 0.0 && CurrentSpeed == 0.0 && dist > 0) {
					CurrentSpeed = 0.05;
				}
			}
		}
	}

	if (is_dropship && LinkedTo->Strength > 0 && CurrentSpeed > 0.0 && !IsTakingOff) {
		int slowdown = ttype->SlowdownDistance;
		if (dist < slowdown) {
			double factor = 1.0 - ((double)dist - ((double)slowdown * 0.6)) / ((double)slowdown * 0.4);
			FootClass * linked = LinkedTo;
			if (factor * linked->TClass->PitchAngle > linked->TClass->PitchAngle) {
				LinkedTo->PitchAngle = LinkedTo->TClass->PitchAngle;
			} else {
				LinkedTo->PitchAngle = factor * LinkedTo->TClass->PitchAngle;
			}
		}
	}

	if (!is_htol && !IsElevating && LinkedTo->Strength > 0 && !IsLanding && !IsTakingOff) {
		if (DestinationCoord.As_Cell() == LinkedTo->Get_Cell() && TargetSpeed == 0.0 && (!LinkedTo->TarCom || !LinkedTo->Ammo)) {
			if (!Hold_Hover()) {
				Land();
			}
		}
	}

	if (LinkedTo->Strength > 0) {
		if (CurrentSpeed < TargetSpeed) {
			CurrentSpeed = std::min(CurrentSpeed + 0.1, TargetSpeed);
		} else if (CurrentSpeed > TargetSpeed) {
			CurrentSpeed = std::max(CurrentSpeed - 0.1, TargetSpeed);
		}
	}

	LinkedTo->Mark(MARK_DOWN);

	BuildingClass * building = Map[LinkedTo->Get_Coord()].Cell_Building();
	if (building != NULL && building->Class->IsFirestormWall && building->House->FirestormDefenseActivated && !LinkedTo->TClass->IsIgnoresFirestorm) {
		building->Crossing_Firestorm(LinkedTo, true);
	}
}


/***********************************************************************************************
 * FlyClass::Physics -- Performs vector physics (movement).                                    *
 *                                                                                             *
 *    This routine performs movement (vector) physics. It takes the                            *
 *    specified location and moves it according to the facing and speed                        *
 *    of the vector. It returns the status of the move.                                        *
 *                                                                                             *
 * INPUT:   coord -- Reference to the coordinate that the vector will                          *
 *                   be applied to.                                                            *
 *                                                                                             *
 * OUTPUT:  Returns with the status of the vector physics. This could                          *
 *          range from no effect, to exiting the edge of the world.                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   04/24/1994 JLB : Created.                                                                 *
 *   06/05/1995 JLB : Simplified to just do movement.                                          *
 *=============================================================================================*/
ImpactType FlyLocomotionClass::Physics(Coord & coord, DirType facing)
{
	int actual = Apparent_Speed();

	/*
	**	If movement occurred that is at least one
	**	pixel, then check update the coordinate and
	**	check for edge of world collision.
	*/
	if (actual > 0) {
		Coord		newcoord;		// New working coordinate.
		newcoord = Move_Coord(coord, facing, actual);

		/*
		**	Remember the new position.
		*/
		coord = newcoord;

		/*
		**	If the new coordinate is off the edge of the world, then report
		**	this.
		*/
		if (!Map.In_Radar(coord.As_Cell())) {
			return(IMPACT_EDGE);
		}

		return(IMPACT_NORMAL);
	}
	return(IMPACT_NONE);
}


/***********************************************************************************************
 * AircraftClass::Rotation_AI -- Handle aircraft body and flight rotation.                     *
 *                                                                                             *
 *    This will process the aircraft visible body and flight model rotation operations. If     *
 *    any rotation occurred, the aircraft will be flagged to be redrawn.                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this routine once per aircraft per game logic loop.                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/29/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void FlyLocomotionClass::Rotation_AI(void)
{
	if (IsTumbling && LinkedTo->Strength > 0) {
		if (!Is_Powered()) {
			DirType newdir = DirType(LinkedTo->PrimaryFacing.Current()) + DirType((Dir256)CurrentROT);
			LinkedTo->PrimaryFacing.Set(newdir);
			int diff = std::min(abs(CurrentROT), 1);
			if (CurrentROT < 0) {
				CurrentROT += diff;
			} else {
				CurrentROT -= diff;
			}
		} else {
			IsTumbling = false;
			Map[(Coord const &)LinkedTo->PositionCoord].Trigger_Veins();
		}
	}
}


/***********************************************************************************************
 * AircraftClass::Process_Take_Off -- State machine support for taking off.                    *
 *                                                                                             *
 *    This routine is used by the main game state machine processor. This utility routine      *
 *    handles a helicopter as it transitions from landed to flying state.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Has the helicopter reached flight level now?                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/12/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool FlyLocomotionClass::Process_Take_Off(void)
{
	if (Is_HTOL_Craft() && HTOLPhase == HTOL_TAKEOFF_ROLL) {
		int const rolled = Distance(Point2D(HTOLAnchor), Point2D(LinkedTo->Center_Coord()));
		FlightLevel = 0;
		TargetSpeed = 1.0;
		LinkedTo->PrimaryFacing.Set(HTOLRunwayFacing);
		LinkedTo->PrimaryFacing.Set_Desired(HTOLRunwayFacing);
		LinkedTo->SecondaryFacing.Set(HTOLRunwayFacing);
		LinkedTo->SecondaryFacing.Set_Desired(HTOLRunwayFacing);
		if (rolled < HTOL::Takeoff_Roll_For(HTOLThresholdOffset)) {
			return(false);
		}
		HTOLPhase = HTOL_NONE;
		FlightLevel = LinkedTo->TClass->Flight_Level();
		if (LinkedTo->In_Radio_Contact() && LinkedTo->NavCom != LinkedTo->Contact_With_Whom()) {
			LinkedTo->Transmit_Message(RADIO_OVER_OUT);
		}
	}

	bool took_off = false;
	int height = LinkedTo->HeightAGL;
	Coord const takeoff_pos = LinkedTo->PositionCoord;
	CellClass const & takeoff_cell = Map[takeoff_pos];
	int const takeoff_bh = takeoff_cell.IsUnderBridge ? takeoff_cell.Bridge_Height_Leptons(takeoff_pos) : 0;
	if (!LinkedTo->IsOnBridge && takeoff_cell.IsUnderBridge && height >= takeoff_bh) {
		height -= takeoff_bh;
	}

	IFlyControlPtr flyctrl(LinkedTo);
	int landing_altitude = 0;
	if (flyctrl) {
		landing_altitude = flyctrl->Landing_Altitude();
	}

	if (height >= FlightLevel) {
		IsTakingOff = false;
		IsLanding = false;
		took_off = true;
	}

	int relative_height = height - landing_altitude;
	int relative_flight_level = FlightLevel - landing_altitude;

	if (relative_height > relative_flight_level - (relative_flight_level / 3)) {
		LinkedTo->SecondaryFacing.Set_Desired(LinkedTo->PrimaryFacing.Desired());
	} else if (relative_height > relative_flight_level / 2 && DestinationCoord.As_Cell() != LinkedTo->PositionCoord.As_Cell()) {
		DirType dir = Direction(LinkedTo->Center_Coord(), DestinationCoord);
		LinkedTo->PrimaryFacing.Set_Desired(dir);
		TargetSpeed = 1;
	}

	return(took_off);
}


/***********************************************************************************************
 * AircraftClass::Process_Landing -- Landing process state machine handler.                    *
 *                                                                                             *
 *    This is a support routine that is called by the main state machine routines. This        *
 *    routine is responsible for handling the helicopter as it transitions from flight to      *
 *    landing.                                                                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  Has the helicopter completely landed now?                                          *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/12/1995 JLB : Created.                                                                 *
 *   03/04/1996 JLB : Handles fixed wing aircraft.                                             *
 *=============================================================================================*/
static void Update_Adjacency_Cells(FootClass * linked)
{
	CellClass * cptr;
	FacingType face;
	if (linked->LastAdjacencyCell != Cell(0, 0)) {
		for (face = FACING_FIRST; face < FACING_COUNT; face++) {
			Cell adjacent = Adjacent_Cell(linked->LastAdjacencyCell, face);
			cptr = &Map[adjacent];
			cptr->AdjacentObjectCount--;
		}
	}
	linked->LastAdjacencyCell = linked->PositionCell;
	for (face = FACING_FIRST; face < FACING_COUNT; face++) {
		Cell adjacent = Adjacent_Cell(linked->LastAdjacencyCell, face);
		cptr = &Map[adjacent];
		cptr->AdjacentObjectCount++;
	}
}

bool FlyLocomotionClass::Process_Landing(void)
{
	if (!IsLanding) {
		return(true);
	}
	if (Is_HTOL_Craft() && HTOLPhase != HTOL_NONE) {
		return(Process_HTOL_Landing());
	}

	if (LinkedTo->TClass->IsHunterSeeker && LinkedTo->TarCom == NULL) {
		Acquire_Hunter_Seeker_Target();
		if (LinkedTo->TarCom) {
			IsLanding = false;
			FlightLevel = LinkedTo->TClass->Flight_Level();
			if (LinkedTo->In_Radio_Contact() != NULL) {
				LinkedTo->Transmit_Message(RADIO_OVER_OUT);
			}
			LinkedTo->Assign_Mission(MISSION_ATTACK);
			LinkedTo->Commence();
			return(false);
		}
	}

	bool has_landed = false;

	int height = LinkedTo->HeightAGL;
	Coord const land_pos = LinkedTo->PositionCoord;
	CellClass const & land_cell = Map[land_pos];
	int const land_bh = land_cell.IsUnderBridge ? land_cell.Bridge_Height_Leptons(land_pos) : 0;
	if (land_cell.IsUnderBridge && height >= land_bh) {
		height -= land_bh;
	}

	if (LinkedTo->TClass->IsDropship && height == 0) {
		if (LinkedTo->PitchAngle > 0) {
			static const double _dropship_pitch_rate = 0.02;
			LinkedTo->PitchAngle = std::max(0.0, LinkedTo->PitchAngle - _dropship_pitch_rate);
		}
	}

	TargetSpeed = 0;

	int landing_altitude = 0;
	IFlyControlPtr flyctrl(LinkedTo);
	if (flyctrl) {
		landing_altitude = flyctrl->Landing_Altitude();
	}

	bool ok = false;

	if (LinkedTo->Can_Enter_Cell(&Map[DestinationCoord]) == MOVE_OK) {
		ok = true;
	} else {
		Cell const dest_cell = DestinationCoord.As_Cell();
		bool waited_for_scatter = false;
		if (LinkedTo->TClass->IsDropship && Map.In_Playable_Radar(dest_cell)) {
			CellClass & cell = Map[dest_cell];
			bool friendly_foot_only = (cell.Cell_Building() == NULL && cell.Is_Clear_To_Move(SPEED_TRACK, true, true));
			bool has_ally = false;
			for (ObjectClass * occ = cell.Cell_Occupier(); occ != NULL && friendly_foot_only; occ = occ->Next) {
				if (occ == LinkedTo || Is_Ground_Cover(occ)) continue;
				if (occ->Is_Foot() && occ->RTTI != RTTI_AIRCRAFT && LinkedTo->House != NULL && LinkedTo->House->Is_Ally(occ)) {
					has_ally = true;
				} else {
					friendly_foot_only = false;
				}
			}
			if (friendly_foot_only && has_ally) {
				for (ObjectClass * occ = cell.Cell_Occupier(); occ != NULL; ) {
					ObjectClass * next_occ = occ->Next;
					if (occ != LinkedTo && occ->Is_Foot() && occ->RTTI != RTTI_AIRCRAFT && LinkedTo->House != NULL && LinkedTo->House->Is_Ally(occ)) {
						occ->Scatter(DestinationCoord, true, true);
					}
					occ = next_occ;
				}
				if (DropLZ::Should_Wait_For_Friendly_Scatter(true, true, true, height, true)) {
					waited_for_scatter = true;
					ok = true;
				}
			}
		}

		if (!waited_for_scatter) {
			AbstractClass * alt = NULL;
			if (LinkedTo->TClass->IsDropship && LinkedTo->RTTI == RTTI_AIRCRAFT) {
				AircraftClass * craft = static_cast<AircraftClass *>(LinkedTo);
				AbstractClass * anchor = (craft->IsALoaner && craft->Team == NULL && craft->ArchiveTarget != NULL)
					? craft->ArchiveTarget
					: (AbstractClass *)&Map[dest_cell];
				AbstractClass * cand = craft->New_LZ(anchor);
				if (cand != NULL && cand->Center_Coord().As_Cell() != dest_cell && craft->Is_LZ_Clear(cand)) {
					alt = cand;
				}
			}
			if (alt != NULL) {
				LinkedTo->Assign_Destination(alt);
				Move_To(alt->Destination_Coord());
				ok = true;
			} else {
				if (!DropLZ::Should_Slide_Instead_Of_Takeoff(LinkedTo->TClass->IsDropship, IsLanding, height, landing_altitude)) {
					Take_Off();
				}
				Cell pos = LinkedTo->PositionCoord.As_Cell();
				Cell nearby = Map.Nearby_Location(pos, SPEED_TRACK, -1, MZONE_FLYER);
				if (nearby != CELL_NONE) {
					Coord nearby_coord = nearby.As_Coord();
					nearby_coord.Z = Map.Get_Height_GL(nearby_coord);
					if (Map[nearby].IsUnderBridge) {
						nearby_coord.Z += Map[nearby].Bridge_Height_Leptons(nearby_coord);
					}
					LinkedTo->Assign_Destination(&Map[nearby]);
					Move_To(nearby_coord);
					ok = true;
				}
			}
		}
	}

	if (!ok && BadlandsFlood::Is_Closed(DestinationCoord.As_Cell())) {
		IsLanding = false;
		Take_Off();
		return false;
	}
	if (!ok) {
		LinkedTo->Take_Damage(LinkedTo->Strength, 0, Rule->C4Warhead, NULL, true, true);
		DestinationCoord = COORD_NONE;
		return(false);
	}

	if (!CommencedLanding && height < 300) {
		Coord coord = LinkedTo->PositionCoord;
		coord.Z = Map.Get_Height_GL(coord);
		CommencedLanding = true;

		if (LinkedTo->TClass->IsDropship) {
			if (AnimTypeClass const * anim = AnimCreate::Resolve_Indexed(AnimTypeClass::From_Name("DROPLAND"), AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
				new AnimClass(anim, coord);
			}
		} else if (LinkedTo->RTTI == RTTI_AIRCRAFT && ((AircraftClass*)LinkedTo)->Class->IsCarryall) {
			CellClass const & fx_cell = Map[coord];
			int const fx_deck_h = fx_cell.IsUnderBridge ? fx_cell.Bridge_Height_Leptons(coord) : 0;
			bool const fx_on_bridge = fx_deck_h > 0 && !fx_cell.Is_Overlay_Elevated_Rail() && (LinkedTo->PositionCoord.Z >= coord.Z + fx_deck_h);
			bool const fx_over_water = !fx_on_bridge && fx_cell.Land_Type() == LAND_WATER;
			if (fx_over_water) {
				Spawn_Rotor_Wash(coord, true, 125);
			} else if (AnimTypeClass const * anim = AnimCreate::Resolve_Indexed(AnimTypeClass::From_Name("CARYLAND"), AnimTypes.Count() > 0 ? &AnimTypes[0] : nullptr, AnimTypes.Count())) {
				new AnimClass(anim, coord);
			}
		}

		if (LinkedTo->Strength > 0) {
			Sound_Effect(LinkedTo->TClass->AuxSound2, coord);
		}
	}

	if (height <= landing_altitude) {
		if (LinkedTo->PitchAngle <= 0) {

			Coord coord = LinkedTo->Get_Coord();
			if (Map[coord].IsUnderBridge) {
				if (coord.Z >= Map[coord].Bridge_Height_Leptons(coord) + Map.Get_Height_GL(coord)) {
					LinkedTo->IsOnBridge = true;
				}
			}

			LinkedTo->HeightAGL = landing_altitude;
			IsLanding = false;
			IsTakingOff = false;
			has_landed = true;
			LinkedTo->Set_Speed(0);
			CurrentSpeed = 0;
			TargetSpeed = 0;
			VelX_Q8 = 0;
			VelY_Q8 = 0;
			VelZ_Q8 = 0;
			RemX_Q8 = 0;
			RemY_Q8 = 0;
			RemZ_Q8 = 0;
			CrashBankSign = 0;
			HasFlightVel = false;

			Update_Adjacency_Cells(LinkedTo);

			if (LinkedTo->Center_Coord().As_Cell() == DestinationCoord.As_Cell() || Map[DestinationCoord.As_Cell()].Cell_Building() == LinkedTo->Contact_With_Whom()) {
				IsMoving = false;
				Move_To(COORD_NONE);
				LinkedTo->Assign_Destination(NULL);
			}
		}
	}

	return(has_landed);
}


/// <summary>
/// Handles the approach to the destination coordinate.
/// This routine is called while the aircraft has somewhere to be. It turns the body and
/// the turret toward the destination, settles on a flight level that clears the ground in
/// the way, and stages the speed down as the aircraft closes in. A hunter seeker drone
/// gets its own approach, which ends with the drone detonating on its victim.
/// </summary>
/// <param name="stage_approach">Should the approach speed and turret aim be staged for arrival?</param>
/// <returns>Returns with the distance remaining to the destination.</returns>
int FlyLocomotionClass::Nearing_Target(bool stage_approach, Coord coord)
{
	IFlyControlPtr flyctrl(LinkedTo);

	/*
	 * A strafing aircraft that is over an ammo-bearing attack run should ignore the
	 * "nearing target" speed staging so that it can blast straight over the target.
	 */
	if (flyctrl != NULL && LinkedTo->TarCom != NULL && LinkedTo->Ammo && flyctrl->Is_Strafe()) {
		stage_approach = false;
	}

	/*
	 * Determine the distance to the target. If there is a building sitting on the target
	 * cell (and this isn't a hunter-seeker), measure to the center of that building instead.
	 */
	Coord aim = coord;
	BuildingClass * building = Map[Coord(coord).As_Cell()].Cell_Building();
	if (building != NULL && !LinkedTo->TClass->IsHunterSeeker) {
		aim = building->Docking_Coord_For(LinkedTo);
	}

	LinkedTo->Get_Height();

	Point2D diff = Point2D(LinkedTo->Center_Coord()) - Point2D(aim);
	int dist = diff.Length();

	/*
	 * Turn the body of the aircraft to face the destination coordinate.
	 */
	if (flyctrl == NULL || !flyctrl->Is_Locked()) {
		DirType dir = Direction(LinkedTo->Center_Coord(), coord);

		bool turn = true;
		if (flyctrl != NULL && flyctrl->Is_Strafe()) {
			Coord here = LinkedTo->Center_Coord();
			if (!(Point2D(here).Distance_To(Coord(coord)) > CELL_LEPTON * 3 ||
				dir.Is_Complete_Turn(LinkedTo->PrimaryFacing.Current(), DIR_STEP_8))) {
				turn = false;
			}
		}

		if (turn) {
			LinkedTo->PrimaryFacing.Set_Desired(Direction(LinkedTo->Center_Coord(), coord));
		}
	}

	/*
	 * Aim the turret. If close to the destination and allowed, aim the turret at the
	 * current target (or the landing direction); otherwise keep it aimed at the destination.
	 */
	AircraftClass * aircraft = (LinkedTo->RTTI == RTTI_AIRCRAFT) ? (AircraftClass *)LinkedTo : NULL;
	if (aircraft != NULL && !LinkedTo->TClass->IsHunterSeeker && aircraft->Can_Shoot_In_Motion()) {

		if (flyctrl == NULL || !flyctrl->Is_Locked()) {
			LinkedTo->SecondaryFacing.Set_Desired(LinkedTo->Direction(LinkedTo->TarCom));
		}

	} else if (dist < CELL_LEPTON && stage_approach && !LinkedTo->TClass->IsHunterSeeker) {

		if (LinkedTo->TarCom != NULL && LinkedTo->Ammo &&
			(flyctrl == NULL || !flyctrl->Is_Strafe())) {

			if (flyctrl == NULL || !flyctrl->Is_Locked()) {
				LinkedTo->SecondaryFacing.Set_Desired(LinkedTo->Direction(LinkedTo->TarCom));
			}

		} else {
			DirType land(DIR_N);
			if (flyctrl != NULL) {
				land = DirType(FacingType(flyctrl->Landing_Direction()));
			}
			if (flyctrl == NULL || !flyctrl->Is_Locked()) {
				LinkedTo->SecondaryFacing.Set_Desired(land);
			}
		}

	} else {
		if (flyctrl == NULL || !flyctrl->Is_Locked()) {
			LinkedTo->SecondaryFacing.Set_Desired(Direction(LinkedTo->Center_Coord(), coord));
		}
	}

	/*
	 * A hunter-seeker has special logic as it approaches its target -- it detonates when
	 * very close, descends smoothly when somewhat close, and otherwise scans ahead to find
	 * a flight level that clears the terrain in front of it.
	 */
	bool flight_level_set = false;
	if (LinkedTo->TClass->IsHunterSeeker && LinkedTo->TarCom != NULL) {
		AbstractClass * tarcom = LinkedTo->TarCom;
		Coord here = LinkedTo->Get_Coord();
		Coord dst = DestinationCoord;
		int proximity = (Point2D(here) - Point2D(dst)).Length();

		if (proximity < Rule->HunterSeekerDetonateProximity) {

			/*
			 * Close enough to detonate. Take the target with it.
			 */
			TechnoClass * techno = Dynamic_Cast<TechnoClass *>(tarcom);
			if (techno != NULL && LinkedTo->Get_Class_Weapon_Data(0)->Weapon != NULL) {
				WeaponTypeClass * weapon = LinkedTo->Get_Class_Weapon_Data(0)->Weapon;
				WarheadTypeClass const * warhead = weapon->WarheadPtr;
				int damage = weapon->Attack;
				int const credit = GameModes::Arena_Credit(LinkedTo->House != NULL ? LinkedTo->House->HeapID : -1);

				techno->Take_Damage(damage, 0, warhead, LinkedTo, true, true);
				int damage2 = weapon->Attack;
				LinkedTo->Take_Damage(damage2, 0, warhead, NULL, true, true);

				int attack = weapon->Attack;
				Combat_Lighting(LinkedTo->Get_Coord(), attack, Rule->C4Warhead, false);
				Explosion_Damage(LinkedTo->Get_Coord(), attack, NULL, warhead, true);
				GameModes::Arena_Credit(credit);
				return(0);
			}

		} else if (proximity < Rule->HunterSeekerDescendProximity) {

			/*
			 * Descend smoothly toward the target as it gets closer.
			 */
			int targetz = tarcom->Center_Coord().Z;
			int floor = Map.Get_Height_GL(LinkedTo->Get_Coord());
			int level = floor + LinkedTo->TClass->Flight_Level();
			float ratio = (float)proximity / Rule->HunterSeekerDescendProximity;
			int newlevel = (int)std::lerp((double)targetz, (double)level, (double)ratio) - floor;
			if (newlevel < 10) {
				newlevel = 10;
			}
			FlightLevel = newlevel;
			flight_level_set = true;

		} else {

			/*
			 * Look ahead along the current heading to find the highest terrain that needs
			 * to be cleared, and raise the flight level if necessary.
			 */
			Coord scan = LinkedTo->Get_Coord();
			int floor = Map.Get_Height_GL(scan);
			if (Map[scan].IsUnderBridge) {
				floor += Map[scan].Bridge_Height_Leptons(scan);
			}
			int peak = floor;

			for (int look = 10; look != 0; look--) {
				DirType facing = LinkedTo->PrimaryFacing.Current();
				int speed = Apparent_Speed();
				if (speed > 0) {
					scan = Move_Coord(scan, facing, speed);
					Map.In_Radar(scan.As_Cell());
				}

				int height = Map.Get_Height_GL(scan);
				if (Map[scan].IsUnderBridge) {
					height += Map[scan].Bridge_Height_Leptons(scan);
				}
				if (height > peak) {
					peak = height;
				}
			}

			if (peak > floor) {
				FlightLevel = peak + LinkedTo->TClass->Flight_Level();
				flight_level_set = true;
			}
		}
	}

	/*
	 * Pick the flight level to head for. An elevating aircraft heads for the destination's
	 * ground level; dropships ease down as they near their slowdown distance.
	 */
	if (!flight_level_set) {
		bool const leaving_dropship = LinkedTo->TClass->IsDropship && LinkedTo->Get_Mission() == MISSION_RETREAT;
		if (leaving_dropship) {
			// Leaving the map: cruise level all the way out, no approach glide toward the exit point.
			FlightLevel = DropLZ::Dropship_Flight_Level(true, dist, LinkedTo->TClass->Flight_Level(), LinkedTo->TClass->SlowdownDistance);
		} else if (IsElevating && dist < 3 * CELL_LEPTON && !(Is_HTOL_Craft() && RuleGate::HTOL_Air_Combat())) {
			FlightLevel = DestinationCoord.Z - Map.Get_Height_GL(DestinationCoord);
		} else {
			if (LinkedTo->TClass->IsDropship) {
				FlightLevel = DropLZ::Dropship_Flight_Level(false, dist, LinkedTo->TClass->Flight_Level(), LinkedTo->TClass->SlowdownDistance);
			} else {
				FlightLevel = LinkedTo->TClass->Flight_Level();
			}
		}
	}

	/*
	 * Stage the target speed by distance band so the aircraft slows down as it nears the
	 * destination. The non-hunter-seeker elevate teardown releases the fly-control interface.
	 */
	if (!LinkedTo->TClass->IsHunterSeeker) {
		if (Needs_To_Land()) {
			if (dist < CELL_LEPTON / 2) {
				if (stage_approach) {
					TargetSpeed = 0.0;
				}
				if (!IsElevating && CurrentSpeed < 0.05 && !Hold_Hover()) {
					Land();
				}
			} else if (dist < CELL_LEPTON * 2) {
				if (stage_approach) {
					TargetSpeed = 0.5;
				}
			} else if (dist < CELL_LEPTON * 3) {
				if (stage_approach) {
					TargetSpeed = 0.75;
				}
			}
		}
	}

	/*
	 * If a non-player selected this aircraft, deselect it once it slips into shroud or fog.
	 */
	if (LinkedTo->IsSelected && !LinkedTo->House->Is_Player_Control()) {
		if (Map.Is_Shrouded(LinkedTo->Get_Coord()) ||
			(Scen->Special.IsFogOfWar && Map.Is_Fogged(LinkedTo->Get_Coord()))) {
			LinkedTo->Unselect();
		}
	}

	return(dist);
}


/// <summary>
/// Builds the transformation matrix for drawing the aircraft body.
/// This routine turns the body to its facing and then leans it into whatever attitude the
/// flight calls for -- nose down at speed, rolled into a turn, or following the rocking of
/// an aircraft that has been knocked about.
/// </summary>
/// <param name="key">Optional cache key for the resulting orientation. It may be NULL, and
/// is set to -1 for an attitude that is not worth caching.</param>
/// <returns>Returns with the matrix to draw the aircraft with.</returns>
Matrix3D STDMETHODCALLTYPE FlyLocomotionClass::Draw_Matrix(int * key)
{
	Matrix3D mtx;
	mtx.Make_Identity();

	/// Classic Dir32 (key folded as key * 32 | dir) unless a render-only smooth-rotation
	/// scope is open (voxel.h). The aircraft body turns by SecondaryFacing.
	mtx.Rotate_Z(VoxelFacing::Apply(LinkedTo, true, LinkedTo->SecondaryFacing.Current(), key));

	if (LinkedTo->HeightAGL > 0 || LinkedTo->TClass->IsDropship) {

		/*
		 * As the player sees it, it leans the way it flies (airmotion.h). The game goes on reading the attitudes of 1999 below, and a jet
		 * without flight dynamics has its own on the runway.
		 */
		bool const on_runway = HTOLPhase == HTOL_TAKEOFF_ROLL
			|| (Is_HTOL_Craft() && !Flight_Dynamics_Active() && (IsTakingOff || HTOLPhase == HTOL_FINAL_GLIDE || HTOLPhase == HTOL_ROLLOUT));
		float lean_pitch = 0.0f;
		float lean_roll = 0.0f;
		if (key != nullptr && !on_runway && LinkedTo->Strength > 0 && LinkedTo->RTTI == RTTI_AIRCRAFT &&
			FlightAttitude::Compute_Pose(*static_cast<AircraftClass const *>(LinkedTo), lean_pitch, lean_roll)) {
			*key = -1;
			if (LinkedTo->IsRocking) {
				lean_pitch += LinkedTo->AngleRotatedForwards;
				lean_roll += LinkedTo->AngleRotatedSideways;
			}
			mtx.Rotate_Y(lean_pitch);
			mtx.Rotate_X(lean_roll);
			return(mtx);
		}

		if (LinkedTo->IsRocking) {
			// A shot-down aircraft whose fall is drawn as a spiral takes its whole attitude from there.
			if (key != nullptr && LinkedTo->RTTI == RTTI_AIRCRAFT && LinkedTo->Strength <= 0 &&
				CollapseFX::Is_Aircraft_Spiraling(*static_cast<AircraftClass const *>(LinkedTo))) {
				*key = -1;
				return(mtx);
			}
			mtx.Rotate_X(LinkedTo->AngleRotatedSideways);

			if (CurrentSpeed > LinkedTo->TClass->PitchSpeed) {
				mtx.Rotate_Y(float(LinkedTo->AngleRotatedForwards + LinkedTo->TClass->PitchAngle));
			} else {
				mtx.Rotate_Y(LinkedTo->AngleRotatedForwards);
			}
			if (key) {
				*key = -1;
			}
			return(mtx);
		}

		if (!LinkedTo->TClass->IsDropship) {
			if (HTOLPhase == HTOL_TAKEOFF_ROLL) {
				int const rolled = Distance(Point2D(HTOLAnchor), Point2D(LinkedTo->Center_Coord()));
				int const required_roll = HTOL::Takeoff_Roll_For(HTOLThresholdOffset);
				if (HeadToCoord == COORD_NONE && rolled > (required_roll * 2) / 3) {
					mtx.Rotate_Y(float(-HTOL::TAKEOFF_PITCH_RAD * 0.5));
				}
				return(mtx);
			}
			if (Is_HTOL_Craft() && (IsTakingOff || HTOLPhase == HTOL_FINAL_GLIDE || HTOLPhase == HTOL_ROLLOUT)) {
				if (key) {
					*key = -1;
				}
				if (IsTakingOff) {
					mtx.Rotate_Y(float(-HTOL::TAKEOFF_PITCH_RAD));
				} else if (HTOLPhase == HTOL_FINAL_GLIDE) {
					mtx.Rotate_Y(float(HTOL::FINAL_PITCH_RAD));
				}
				return(mtx);
			}
			if (key && *key != -1) {
				*key <<= 1;
			}
			if (CurrentSpeed > LinkedTo->TClass->PitchSpeed && !LinkedTo->TClass->IsHunterSeeker) {
				if (key && *key != -1) {
					*key |= 1;
				}
				mtx.Rotate_Y(float(LinkedTo->TClass->PitchAngle));
			}
			if (key && *key != -1) {
				*key <<= 2;
			}

			if (CurrentSpeed > LinkedTo->TClass->PitchSpeed) {

				if (LinkedTo->SecondaryFacing.Is_Rotating_CW()) {
					if (key && *key != -1) {
						*key |= 1;
					}
					mtx.Rotate_X(float(LinkedTo->TClass->RollAngle));
				} else if (LinkedTo->SecondaryFacing.Is_Rotating_CCW()) {
					if (key && *key != -1) {
						*key |= 2;
					}
					mtx.Rotate_X(float(-LinkedTo->TClass->RollAngle));
				}
			}
			return(mtx);
		}

		if (LinkedTo->TClass->IsDropship) {
			if (key) {
				*key = -1;
			}
			int dist = (Point2D(LinkedTo->PositionCoord) - Point2D(DestinationCoord)).Length();
			if (dist < LinkedTo->TClass->SlowdownDistance && !IsTakingOff && LinkedTo->Mission != MISSION_RETREAT) {
				mtx.Rotate_Y(-LinkedTo->PitchAngle);
			}
		} else {
			if (key) {
				*key <<= 3;
			}
			if (LinkedTo->SecondaryFacing.Is_Rotating_CW()) {
				if (key) {
					*key |= 1;
				}
				mtx.Rotate_X(float(LinkedTo->TClass->RollAngle));
			} else if (LinkedTo->SecondaryFacing.Is_Rotating_CCW()) {
				if (key) {
					*key |= 2;
				}
				mtx.Rotate_X(float(-LinkedTo->TClass->RollAngle));
			}
		}
	}

	return(mtx);
}


/// <summary>
/// Fetches the drawing offset for the aircraft body.
/// This routine gives an airborne aircraft a gentle bobbing motion so that it does not
/// look pinned in place while it hovers. Dropships and grounded aircraft do not bob.
/// </summary>
/// <returns>Returns with the pixel offset to shift the aircraft by.</returns>
Point2D STDMETHODCALLTYPE FlyLocomotionClass::Draw_Point(void)
{
	int y = 0;
	float down = 0.0f;
	if (Drawn_Down(down)) {
		return(Point2D(0, static_cast<int>(std::lround(down))));
	}
	IFlyControlPtr flyctrl(LinkedTo);

	int landing_altitude = 0;
	if (flyctrl) {
		landing_altitude = flyctrl->Landing_Altitude();
	}

	if (!LinkedTo->TClass->IsDropship && !IsLanding && !IsTakingOff && LinkedTo->HeightAGL > landing_altitude) {
		if (GpuSprite_Skip_Cpu) {
			// Smooth bob on game time, a phase per aircraft; the tick formula stays for the classic view.
			double const phase = RenderInterp::Game_Seconds() / 1.33 * 2.0 * M_PI + (LinkedTo->ID & 7);
			y = static_cast<int>(std::sin(phase) * 1.5 + 0.5);
		} else {
			y = (std::sin((Frame % 20) * M_PI / 10)) * 1.5 + 0.5;
		}
	}

	return(Point2D(0, y));
}


/// <summary>
/// Fetches how far below its place the aircraft is drawn, with the part of a pixel Draw_Point leaves out:
/// its bobbing (airmotion.h) and, among others in the air, a level of its own. Drawing only.
/// </summary>
/// <param name="pixels">Set to the distance, in pixels at normal zoom.</param>
/// <returns>bool; Is it drawn so? The bobbing of 1999 is used otherwise.</returns>
bool FlyLocomotionClass::Drawn_Down(float & pixels) const
{
	float pitch = 0.0f;
	float roll = 0.0f;
	if (LinkedTo->RTTI != RTTI_AIRCRAFT || LinkedTo->TClass->IsHunterSeeker || !RenderInterp::Flight_Pose(LinkedTo, pitch, roll, pixels)) {
		return(false);
	}
	if (Flight_Dynamics_Active() && !LinkedTo->TClass->IsDropship && FlightLevel > 0 && LinkedTo->HeightAGL > FlightLevel / 2) {
		float const share = std::clamp(static_cast<float>(LinkedTo->HeightAGL - FlightLevel / 2) / static_cast<float>(std::max(1, FlightLevel / 2)), 0.0f, 1.0f);
		pixels -= static_cast<float>(FlightDynamics::Altitude_Band_Offset(LinkedTo->Fetch_ID())) * share / 10.0f;
	}
	return(true);
}


/// <summary>
/// Fetches the drawing offset for the aircraft's shadow.
/// The shadow is drawn where the aircraft's position puts it, so no adjustment is needed.
/// </summary>
/// <returns>Returns with the pixel offset to shift the shadow by.</returns>
Point2D STDMETHODCALLTYPE FlyLocomotionClass::Shadow_Point(void)
{
	return(Point2D(0, 0));
}


/// <summary>
/// Tells the aircraft to lift off the ground.
/// This routine records the intention to climb and starts the engine sound, leaving the
/// climb itself to the landing and takeoff logic. A stunned aircraft stays put.
/// </summary>
void FlyLocomotionClass::Take_Off(void)
{
	if (LinkedTo->StunDuration <= 0 && Is_Powered()) {
		IsLanding = false;
		IsTakingOff = true;
		CrashBankSign = 0;

		if (Is_HTOL_Craft() && LinkedTo->HeightAGL <= 0) {
			HTOLOrbiting = false;
			HTOLPhase = HTOL_TAKEOFF_ROLL;
			HeadToCoord = COORD_NONE;
			HTOLAnchor = LinkedTo->PositionCoord;
			HTOLRunwayFacing = LinkedTo->PrimaryFacing.Current();
			HTOLThresholdOffset = -160;
			// The radio link may already point to another strip or have been broken by an attack order.
			BuildingClass * source = Map.In_Radar(LinkedTo->PositionCoord.As_Cell()) ? Map[LinkedTo->PositionCoord].Cell_Building() : NULL;
			BuildingClass * strip = NULL;
			TechnoClass * dock = LinkedTo->Contact_With_Whom();
			if (source != NULL && source->Class->IsAirstrip && source->Is_Multi_Dock()) {
				strip = source;
				HeadToCoord = LinkedTo->PositionCoord;
				HTOLAnchor = strip->Docking_Coord();
			} else if (dock != NULL && dock->RTTI == RTTI_BUILDING && ((BuildingClass *)dock)->Class->IsAirstrip) {
				strip = (BuildingClass *)dock;
			} else if (LinkedTo->NavCom != NULL && LinkedTo->NavCom->RTTI == RTTI_BUILDING && ((BuildingClass *)LinkedTo->NavCom)->Class->IsAirstrip) {
				strip = (BuildingClass *)LinkedTo->NavCom;
			} else if (source != NULL && source->Class->IsAirstrip) {
				strip = source;
			}
			if (strip != NULL) {
				HTOLRunwayFacing = DirType(strip->Class->RunwayFacing);
				HTOLThresholdOffset = strip->Class->RunwayThresholdOffset;
			}
			FlightLevel = 0;
			TargetSpeed = 1.0;
			CurrentSpeed = std::max(CurrentSpeed, 0.25);
			if (HeadToCoord == COORD_NONE) {
				LinkedTo->PrimaryFacing.Set(HTOLRunwayFacing);
				LinkedTo->PrimaryFacing.Set_Desired(HTOLRunwayFacing);
				LinkedTo->SecondaryFacing.Set(HTOLRunwayFacing);
				LinkedTo->SecondaryFacing.Set_Desired(HTOLRunwayFacing);
			}
			Sound_Effect(LinkedTo->TClass->AuxSound1, LinkedTo->PositionCoord);
			return;
		}

		if (Is_HTOL_Craft() && HTOLPhase >= HTOL_DOWNWIND) {
			HTOLPhase = HTOL_NONE;
		}
		FlightLevel = LinkedTo->TClass->Flight_Level();

		if (LinkedTo->HeightAGL == 0) {
			LinkedTo->PrimaryFacing.Set(LinkedTo->SecondaryFacing.Desired());
		}

		Sound_Effect(LinkedTo->TClass->AuxSound1, LinkedTo->PositionCoord);
	}
}


/// <summary>
/// Tells the aircraft to come down and land.
/// This routine only records the intention to land. The descent itself is performed over
/// time by the landing and takeoff logic.
/// </summary>
void FlyLocomotionClass::Land(void)
{
	if (Is_HTOL_Craft() && HTOLPhase < HTOL_DOWNWIND) {
		Begin_HTOL_Orbit(DestinationCoord != COORD_NONE ? DestinationCoord : LinkedTo->PositionCoord);
		return;
	}
	if (LinkedTo != NULL && LinkedTo->RTTI == RTTI_AIRCRAFT && static_cast<AircraftClass *>(LinkedTo)->Refuses_Landing_Here()) {
		// Definitive rules: nothing sets down on open water. The craft holds where it is and hovers on guard.
		AircraftClass * craft = static_cast<AircraftClass *>(LinkedTo);
		if (craft->Water_Hover_Ticks() <= 0) {
			craft->Start_Water_Hover();
		}
		IsMoving = false;
		TargetSpeed = 0.0;
		CurrentSpeed = 0.0;
		DestinationCoord = COORD_NONE;
		return;
	}
	if (LinkedTo != NULL && LinkedTo->RTTI == RTTI_AIRCRAFT && static_cast<AircraftClass *>(LinkedTo)->Class->IsHoverInPlace) {
		DebugString("[HOVER] frame=%d %s #%d lands: mission=%d agl=%d moving=%d\n", (int)Frame, LinkedTo->TClass->Name(),
			LinkedTo->Fetch_ID(), (int)LinkedTo->Get_Mission(), LinkedTo->HeightAGL, (int)IsMoving);
	}
	IsTakingOff = false;
	IsLanding = true;
	CommencedLanding = false;
	FlightLevel = 0;
}


/// <summary>
/// Builds the transformation matrix for the aircraft's shadow.
/// This routine lays the shadow over the slope of the ground beneath the aircraft and
/// turns it to match the body facing. A dropship always casts a flat shadow.
/// </summary>
/// <param name="key">Optional cache key for the shadow orientation. It may be NULL, and a
/// value of -1 marks the shadow as not worth caching.</param>
/// <returns>Returns with the matrix to draw the shadow with.</returns>
Matrix3D STDMETHODCALLTYPE FlyLocomotionClass::Shadow_Matrix(int * key)
{
	int ramp = Map[(Coord const &)LinkedTo->PositionCoord].Ramp;
	if (LinkedTo->TClass->IsDropship) {
		ramp = 0;
	}

	Matrix3D matrix = Get_Slope_Matrix(ramp);

	if (key != NULL && *key != -1) {
		*key = ramp + (*key << 6);
	}
	/// Classic Dir32 unless a render-only smooth-rotation scope is open (voxel.h).
	matrix.Rotate_Z(VoxelFacing::Apply(LinkedTo, true, LinkedTo->SecondaryFacing.Current(), key));
	return(matrix);
}


/// <summary>
/// Turns the aircraft body to the specified facing.
/// This routine snaps the body around immediately rather than rotating it over time.
/// </summary>
/// <param name="coord">The facing to set the aircraft body to.</param>
void STDMETHODCALLTYPE FlyLocomotionClass::Do_Turn(DirType coord)
{
	LinkedTo->SecondaryFacing.Set(coord);
}


/// <summary>
/// Is the aircraft airborne enough to be treated as flying?
/// This routine tells the difference between an aircraft that is truly flying and one that
/// is still hugging the ground on its way up or down. An aircraft climbing away is not
/// counted as in flight until it is well clear of the deck.
/// </summary>
/// <returns>bool; Is the aircraft in flight?</returns>
bool FlyLocomotionClass::Is_In_Flight(void)
{
	if (!IsLanding && (!IsTakingOff || LinkedTo->HeightAGL >= FlightLevel / 2)) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the class identifier of this locomotor.
/// This routine is used by the save and load machinery so that it knows which locomotor to
/// create when the owning object is restored.
/// </summary>
/// <param name="retval">Pointer to the identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE FlyLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_FlyerLocomotion;
	return(S_OK);
}


/// <summary>
/// Lists the members this flying locomotor carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void FlyLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(DestinationCoord);
	stream.Serialize(HeadToCoord);
	stream.Serialize(IsMoving);
	stream.Serialize(FlightLevel);
	stream.Serialize(TargetSpeed);
	stream.Serialize(CurrentSpeed);
	stream.Serialize(IsTakingOff);
	stream.Serialize(IsLanding);
	stream.Serialize(CommencedLanding);
	stream.Serialize(IsTumbling);
	stream.Serialize(CurrentROT);
	stream.Serialize(Riser);
	stream.Serialize(IsElevating);
	if (stream.Version() >= SaveStamps::HTOL_Airstrip) {
		stream.Serialize(HTOLPhase);
		stream.Serialize(HTOLAnchor);
		HTOLRunwayFacing.Serialize(stream);
		stream.Serialize(HTOLThresholdOffset);
		stream.Serialize(HTOLPatternLeft);
		stream.Serialize(HTOLOrbiting);
	} else if (stream.Is_Loading()) {
		HTOLPhase = HTOL_NONE;
		HTOLAnchor = COORD_NONE;
		HTOLRunwayFacing = DIR_S;
		HTOLThresholdOffset = -160;
		HTOLPatternLeft = false;
		HTOLOrbiting = false;
	}
	if (stream.Version() >= SaveStamps::Flight_And_Vehicle_Dynamics) {
		stream.Serialize(VelX_Q8);
		stream.Serialize(VelY_Q8);
		stream.Serialize(VelZ_Q8);
		stream.Serialize(RemX_Q8);
		stream.Serialize(RemY_Q8);
		stream.Serialize(RemZ_Q8);
		stream.Serialize(PrevFacing16);
		stream.Serialize(CrashBankSign);
		stream.Serialize(HasFlightVel);
	} else if (stream.Is_Loading()) {
		VelX_Q8 = 0;
		VelY_Q8 = 0;
		VelZ_Q8 = 0;
		RemX_Q8 = 0;
		RemY_Q8 = 0;
		RemZ_Q8 = 0;
		PrevFacing16 = 0;
		CrashBankSign = 0;
		HasFlightVel = false;
	}
}


/// <summary>
/// Determines which render layer the aircraft belongs in.
/// </summary>
/// <returns>Returns with LAYER_GROUND while the aircraft is on the deck, or LAYER_TOP once
/// it is above it.</returns>
LayerType STDMETHODCALLTYPE FlyLocomotionClass::In_Which_Layer(void)
{
	/*
	** Keep HTOL aircraft in LAYER_TOP through final glide and turnaround rollout until
	** Process_HTOL_Landing() completes; otherwise Landing_Takeoff_AI() clears NavCom early.
	*/
	if (Is_HTOL_Craft() && HTOLPhase >= HTOL_FINAL_GLIDE) {
		return(LAYER_TOP);
	}
	return(LinkedTo->HeightAGL <= 0 ? LAYER_GROUND : LAYER_TOP);
}


/// <summary>
/// Cuts the power to the aircraft.
/// This routine is called when the aircraft is drained of power, such as by an ion storm
/// or an EMP pulse. An aircraft that was under way is thrown into a tumble and told to
/// stop, so that it falls out of the sky rather than coasting on to its objective.
/// </summary>
/// <returns>bool; Was the power successfully cut?</returns>
boolean STDMETHODCALLTYPE FlyLocomotionClass::Power_Off(void)
{
	if (Is_Moving()) {
		Tumble();
		Stop_Moving();
		Riser = 0;
	}
	HeadToCoord = COORD_NONE;
	HTOLPhase = HTOL_NONE;
	HTOLOrbiting = false;
	return(BASECLASS::Power_Off());
}


/// <summary>
/// Is the aircraft still under power?
/// </summary>
/// <returns>bool; Does the aircraft still have power?</returns>
boolean STDMETHODCALLTYPE FlyLocomotionClass::Is_Powered(void)
{
	return(BASECLASS::Is_Powered());
}


/// <summary>
/// Is this aircraft bothered by an ion storm?
/// Hunter seeker drones, and under the Definitive rules outside the campaign dropships, fly
/// through a storm unhindered; every other aircraft is grounded by one.
/// </summary>
/// <returns>bool; Does an ion storm affect this aircraft?</returns>
boolean STDMETHODCALLTYPE FlyLocomotionClass::Is_Ion_Sensitive(void)
{
	// Orbital Drop, Disc Arena, Horde Defence and the support drop deliver by dropship; one without power would fall with its cargo.
	if (LinkedTo->TClass->IsDropship && RuleGate::Ion_Storm_Rules()) {
		return(false);
	}
	return(!LinkedTo->TClass->IsHunterSeeker);
}


/// <summary>
/// Sends the aircraft into an out of control tumble.
/// This routine is used when the aircraft is knocked out of the sky. It sets the body
/// spinning in a randomly chosen direction so that the wreck looks suitably doomed on the
/// way down.
/// </summary>
void FlyLocomotionClass::Tumble(void)
{
	IsTumbling = true;
	CurrentROT = Random_Pick(20, 30);
	if (Percent_Chance(50)) {
		CurrentROT = -CurrentROT;
	}
}


/// <summary>
/// Fetches the speed the aircraft is currently traveling at.
/// </summary>
/// <returns>Returns with the distance the aircraft will cover in one game frame.</returns>
int STDMETHODCALLTYPE FlyLocomotionClass::Apparent_Speed(void)
{
	int speed = static_cast<int>(LinkedTo->TClass->MaxSpeed * CurrentSpeed);
	if (speed > 0 && LinkedTo->HeightAGL > 0 && Rule != NULL
		&& Rulesets::Is_Definitive() && IonStormClass::Weather_Is_Active()
		&& Rule->BlizzardAirPenaltyPercent > 0) {
		int const bliz = IonStormClass::Sim_Blizzard_Level();
		if (bliz > 0) {
			int const pen = std::clamp(Rule->BlizzardAirPenaltyPercent, 0, 60);
			int const pm = 1000 - (pen * 10 * bliz) / 1024;
			speed = std::max(1, (speed * pm) / 1000);
		}
	}
	return(speed);
}


/// <summary>
/// Fetches the broad flight status of the aircraft.
/// This routine is used by outside logic that needs to know what the aircraft is busy
/// doing without having to examine the locomotor itself.
/// </summary>
/// <returns>Returns with the status code for taking off, landing, moving, or sitting
/// idle.</returns>
int STDMETHODCALLTYPE FlyLocomotionClass::Get_Status(void)
{
	if (IsLanding) {
		return(1);
	}
	if (IsTakingOff) {
		return(0);
	}
	if (Is_Moving()) {
		return(2);
	}
	return(3);
}


// The target a computer's drone takes among those its house has seen, the costlier the likelier; -1 if it has seen none.
static int Known_Value_Pick(DynamicVectorClass<ObjectClass *> const & targets, HouseClass const * house)
{
	std::vector<int> index;
	std::vector<int> weight;
	int total = 0;
	for (int at = 0; at < targets.Count(); at++) {
		TechnoClass const * techno = (TechnoClass const *)targets[at];
		if (!AIVision::Is_Known(techno, house)) continue;
		int const cost = std::clamp(techno->TClass->Cost, 1, 20000);
		index.push_back(at);
		weight.push_back(cost);
		total += cost;
	}
	if (index.empty()) return(-1);
	int const roll = Scen->RandomNumber(0, total - 1);
	return(index[AIDefence::Weighted_Index(weight.data(), (int)weight.size(), roll)]);
}


/// <summary>
/// Picks a victim for the hunter seeker drone.
/// This routine is called while the drone is loose and has nothing to chase. It gathers
/// every legal enemy object on the map and picks one at random, favoring human owned
/// targets in a multiplay game so that the drone makes a nuisance of itself where it will
/// be noticed.
/// </summary>
void STDMETHODCALLTYPE FlyLocomotionClass::Acquire_Hunter_Seeker_Target(void)
{
	if (LinkedTo->TarCom == NULL) {

		DynamicVectorClass<ObjectClass *> aitargets;
		DynamicVectorClass<ObjectClass *> humantargets;

		bool atenemy = Session.Type != GAME_NORMAL && LinkedTo->House->Enemy != HOUSE_NONE && !LinkedTo->House->Is_Human_Player();

		for (int i = Technos.Count() - 1; i >= 0; i--) {
			TechnoClass * techno = Technos[i];

			bool enemy = true;
			if (!atenemy) {
				if (LinkedTo->House->Is_Ally(techno->House)) {
					enemy = false;
				}
			} else {
				if (techno->House != Houses[LinkedTo->House->Enemy]) {
					enemy = false;
				}
			}

			if (enemy && techno->Strength > 0 && !techno->IsInLimbo && techno->IsActive &&
				!techno->TClass->IsInvisible && HunterTarget::Is_Legal_Hunter_Target(LinkedTo->House->Is_Human_Player(), techno->TClass->IsLegalTarget, SuperClass::Is_Borrowed_Dropship(techno), techno->TClass->IsAILegalTarget) &&
				!(Scen->Special.IsHarvesterImmune && techno->RTTI == RTTI_UNIT && ((UnitClass*)techno)->Class->IsToHarvest)) {

				if (Session.Type != GAME_NORMAL && LinkedTo->House->Is_Human_Player() && !techno->House->Class->IsMultiplayPassive &&
					(techno->RTTI == RTTI_UNIT || techno->RTTI == RTTI_BUILDING || techno->RTTI == RTTI_INFANTRY || techno->RTTI == RTTI_AIRCRAFT)) {
					humantargets.Add(techno);
				} else {
					aitargets.Add(techno);
				}
			}
		}

		if (humantargets.Count() > 0) {
			LinkedTo->Assign_Target(humantargets[Scen->RandomNumber(0, humantargets.Count() - 1)]);
		} else if (aitargets.Count() > 0) {
			// A computer's drone waits until its house has seen something rather than fly at what it never found.
			int const pick = (atenemy && AIFix::Hunter_Seeker_Known_Value()) ? Known_Value_Pick(aitargets, LinkedTo->House) : Scen->RandomNumber(0, aitargets.Count() - 1);
			if (pick >= 0) {
				LinkedTo->Assign_Target(aitargets[pick]);
			}
		}
	}
}


/// <summary>
/// Does the aircraft need to settle down toward the ground?
/// This routine is used while nearing a destination to decide whether the approach should
/// be staged down into a landing. A strafing aircraft with ammunition left is exempt, since
/// it is making an attack run rather than an approach.
/// </summary>
/// <returns>bool; Should the aircraft slow down and land?</returns>
/// <summary>
/// Ends the move in the air instead of landing for a HoverInPlace= aircraft (AircraftClass::Holds_Hover): the craft
/// stops where it is at its flight level and its mission code puts it on guard.
/// </summary>
/// <returns>bool; Did the aircraft stop in the air? False means it lands as usual.</returns>
bool FlyLocomotionClass::Hold_Hover(void)
{
	if (LinkedTo->RTTI != RTTI_AIRCRAFT || !static_cast<AircraftClass *>(LinkedTo)->Holds_Hover()) {
		return(false);
	}
	if (LinkedTo->HeightAGL < FlightLevel) {
		return(true);	// still climbing back to its flight level: keep the move until it gets there
	}
	IsMoving = false;
	TargetSpeed = 0.0;
	CurrentSpeed = 0.0;
	DestinationCoord = COORD_NONE;
	DebugString("[HOVER] frame=%d %s #%d holds at %d,%d agl=%d\n", (int)Frame, LinkedTo->TClass->Name(), LinkedTo->Fetch_ID(),
		(int)LinkedTo->Get_Cell().X, (int)LinkedTo->Get_Cell().Y, LinkedTo->HeightAGL);
	return(true);
}


bool FlyLocomotionClass::Needs_To_Land(void)
{
	if (Is_HTOL_Craft()) {
		return(HTOLPhase == HTOL_FINAL_GLIDE || HTOLPhase == HTOL_ROLLOUT);
	}

	if (IsLanding) {
		return(true);
	}

	if (!IsElevating) {
		return(true);
	}

	IFlyControlPtr flyctrl(LinkedTo);
	if (flyctrl != NULL && !flyctrl->Is_Strafe()) {
		return(true);
	}

	if (LinkedTo->Ammo == 0) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Is the aircraft locked into level straight flight?
/// This routine is consulted when a destination is assigned in order to decide whether the
/// aircraft should hold its altitude instead of easing down toward the ground. A high
/// destination, a loaded weapon aimed at a target, or a locked fly control will all keep
/// the aircraft flying straight.
/// </summary>
/// <returns>bool; Must the aircraft hold a level straight course?</returns>
bool FlyLocomotionClass::Is_Locked_To_Straight_Flight(void)
{
	if (DestinationCoord.Z > Map.Get_Height_GL(DestinationCoord) + 120) {
		return(true);
	}
	if (LinkedTo->TarCom != NULL && LinkedTo->Ammo) {
		return(true);
	}

	IFlyControlPtr flyctrl(LinkedTo);
	if (flyctrl) {
		if (flyctrl->Is_Locked()) {
			return(true);
		}
	}
	return(false);
}


bool FlyLocomotionClass::Is_HTOL_Craft(void) const
{
	return(LinkedTo != NULL && LinkedTo->RTTI == RTTI_AIRCRAFT &&
		static_cast<AircraftClass const *>(LinkedTo)->Class != NULL &&
		static_cast<AircraftClass const *>(LinkedTo)->Class->IsHTOL);
}


void FlyLocomotionClass::Begin_HTOL_Orbit(Coord const & anchor)
{
	if (!Is_HTOL_Craft() || LinkedTo->Strength <= 0) {
		return;
	}
	HeadToCoord = COORD_NONE;
	HTOLPhase = HTOL_NONE;
	IsLanding = false;
	HTOLOrbiting = true;
	HTOLAnchor = (anchor != COORD_NONE) ? anchor : LinkedTo->PositionCoord;
	HTOLAnchor.Z = Map.Get_Height_GL(HTOLAnchor);
	IsMoving = true;
	FlightLevel = LinkedTo->TClass->Flight_Level();
	TargetSpeed = 1.0;
	DestinationCoord = HTOL::Next_Orbit_Waypoint(LinkedTo->PositionCoord, HTOLAnchor, FlightLevel, HTOL::ORBIT_RADIUS_LEPTONS);
	if (LinkedTo->HeightAGL <= 0 && !IsTakingOff) {
		Take_Off();
	}
}


void FlyLocomotionClass::Clear_HTOL_Orbit(void)
{
	HTOLOrbiting = false;
}


void FlyLocomotionClass::Begin_HTOL_Air_Breakoff(Coord const & point)
{
	if (!Is_HTOL_Craft() || LinkedTo->Strength <= 0) {
		return;
	}
	HTOLOrbiting = false;
	IsLanding = false;
	HTOLAnchor = point;
	DestinationCoord = point;
	FlightLevel = LinkedTo->TClass->Flight_Level();
	TargetSpeed = 1.0;
	IsMoving = true;
}


bool FlyLocomotionClass::HTOL_Is_Air_Combat(void) const
{
	if (!Is_HTOL_Craft() || !RuleGate::HTOL_Air_Combat()) {
		return(false);
	}
	AircraftClass const * const air = static_cast<AircraftClass const *>(LinkedTo);
	return(air->Is_HTOL_Air_Chasing() || air->Is_HTOL_Air_Breaking_Off());
}


void FlyLocomotionClass::Begin_Airstrip_Approach(BuildingClass * strip)
{
	if (!Is_HTOL_Craft() || strip == NULL || !strip->IsActive || !strip->Class->IsAirstrip) {
		return;
	}
	HTOLOrbiting = false;
	if (LinkedTo->HeightAGL <= 0) {
		if (LinkedTo->StunDuration > 0 || !Is_Powered()) {
			return;
		}
		DestinationCoord = strip->Docking_Coord();
		IsMoving = true;
		if (!IsTakingOff) {
			Take_Off();
		}
		return;
	}

	if (strip->Is_Multi_Dock() && HTOL_Runway_In_Use(strip->Docking_Coord(), false)) {
		Begin_HTOL_Orbit(strip->Center_Coord());
		return;
	}

	HeadToCoord = COORD_NONE;
	HTOLAnchor = strip->Docking_Coord();
	HTOLRunwayFacing = DirType(strip->Class->RunwayFacing);
	HTOLThresholdOffset = strip->Class->RunwayThresholdOffset;
	DirType const approach_facing = HTOL::Approach_Facing(HTOLRunwayFacing, HTOLThresholdOffset);
	double const thresh_app = HTOL::Approach_Threshold_Along(HTOLThresholdOffset);
	HTOLPatternLeft = HTOL::Choose_Pattern_Side(LinkedTo->Center_Coord(), HTOLAnchor, approach_facing);

	int const cruise_agl = LinkedTo->TClass->Flight_Level();
	HTOL::RunwayWaypoints const wp = HTOL::Compute_Runway_Waypoints(
		HTOLAnchor, HTOLRunwayFacing, HTOLThresholdOffset, cruise_agl, HTOLPatternLeft);

	double along = 0.0, lateral = 0.0;
	HTOL::Runway_Projection(LinkedTo->Center_Coord(), HTOLAnchor, approach_facing, along, lateral);

	IsTakingOff = false;
	IsMoving = true;
	IsElevating = false;
	CommencedLanding = false;

	if (along <= thresh_app - 384.0 && std::abs(lateral) <= (double)HTOL::FINAL_ALIGN_LATERAL_LEPTONS) {
		HTOLPhase = HTOL_FINAL_GLIDE;
		IsLanding = true;
		DestinationCoord = wp.Threshold;
		FlightLevel = HTOL::Final_Glide_Height(LinkedTo->Center_Coord(), HTOLAnchor, HTOLRunwayFacing, HTOLThresholdOffset, (cruise_agl * 2) / 3);
		TargetSpeed = 0.55;
	} else if (along <= thresh_app - 128.0) {
		HTOLPhase = HTOL_BASE;
		IsLanding = false;
		DestinationCoord = wp.FinalEntry;
		FlightLevel = (cruise_agl * 2) / 3;
		TargetSpeed = 0.70;
	} else {
		HTOLPhase = HTOL_DOWNWIND;
		IsLanding = false;
		DestinationCoord = (along > 128.0) ? wp.DownwindPoint : wp.BasePoint;
		FlightLevel = cruise_agl;
		TargetSpeed = 0.85;
	}
}


// A departure waiting at its bay yields to an active taxi, roll or approach. Arrivals wait for queued departures as well.
bool FlyLocomotionClass::HTOL_Runway_In_Use(Coord const & runway, bool departing) const
{
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass * other = Aircraft[i];
		if (other == NULL || other == LinkedTo || !other->IsActive || other->IsInLimbo || other->Strength <= 0 ||
			other->Class == NULL || !other->Class->IsHTOL) {
			continue;
		}
		FlyLocomotionClass const * fly = dynamic_cast<FlyLocomotionClass const *>(other->Locomotion.GetInterfacePtr());
		if (fly == NULL || fly->HTOLAnchor != runway || fly->HTOLPhase == HTOL_NONE) {
			continue;
		}
		bool const waiting = fly->HTOLPhase == HTOL_TAKEOFF_ROLL && fly->HeadToCoord != COORD_NONE && fly->HeadToCoord != runway;
		if (!departing || !waiting) {
			return(true);
		}
	}
	return(false);
}


bool FlyLocomotionClass::HTOL_Is_Rolling_On_Runway(void) const
{
	return(HTOLPhase == HTOL_TAKEOFF_ROLL && HeadToCoord == COORD_NONE);
}


bool FlyLocomotionClass::HTOL_Is_Waiting_At_Bay(void) const
{
	return(HTOLPhase == HTOL_TAKEOFF_ROLL && HeadToCoord != COORD_NONE && HeadToCoord != HTOLAnchor);
}


bool FlyLocomotionClass::HTOL_Is_Taxiing(void) const
{
	return(HeadToCoord != COORD_NONE && (HTOLPhase == HTOL_TAKEOFF_ROLL || HTOLPhase == HTOL_ROLLOUT));
}


// Follows the dedicated 10x5 taxiway lane between any bay stand and the runway threshold.
bool FlyLocomotionClass::Process_HTOL_Taxi(void)
{
	bool const departing = HTOLPhase == HTOL_TAKEOFF_ROLL;
	if (LinkedTo->Strength <= 0 || !Is_Powered() || (!departing && HTOLPhase != HTOL_ROLLOUT)) {
		HeadToCoord = COORD_NONE;
		return(false);
	}
	BuildingClass * strip = NULL;
	if (departing) {
		if (HeadToCoord != HTOLAnchor) {
			if (HTOL_Runway_In_Use(HTOLAnchor, true)) {
				return(true);
			}
			HeadToCoord = HTOLAnchor;
		}
		if (Map.In_Radar(LinkedTo->PositionCoord.As_Cell())) {
			BuildingClass * under = Map[LinkedTo->PositionCoord].Cell_Building();
			if (under != NULL && under->Class->IsAirstrip && under->Is_Multi_Dock()) {
				strip = under;
			}
		}
	} else {
		strip = (LinkedTo->NavCom != NULL && LinkedTo->NavCom->RTTI == RTTI_BUILDING)
			? static_cast<BuildingClass *>(LinkedTo->NavCom) : NULL;
		if (strip == NULL || !strip->IsActive || LinkedTo->Mission != MISSION_ENTER || LinkedTo->Contact_With_Whom() != strip ||
			!strip->Is_In_Dock_Contact(LinkedTo) || strip->Docking_Coord() != HTOLAnchor) {
			Begin_HTOL_Orbit(LinkedTo->PositionCoord);
			return(false);
		}
		HeadToCoord = strip->Docking_Coord_For(LinkedTo);
	}

	Coord const here = LinkedTo->PositionCoord;
	double const rwy_rad = HTOLRunwayFacing.As_Radian();
	Coord const goal = departing ? HTOLAnchor : HeadToCoord;
	double stand_along = 0.0, stand_lat = 0.0;
	if (!departing) {
		HTOL::Runway_Projection(HeadToCoord, HTOLAnchor, HTOLRunwayFacing, stand_along, stand_lat);
	} else if (strip != NULL) {
		double dummy_a = 0.0;
		HTOL::Runway_Projection(strip->Docking_Coord_For_Slot(0), HTOLAnchor, HTOLRunwayFacing, dummy_a, stand_lat);
	} else {
		double cur_a = 0.0;
		HTOL::Runway_Projection(here, HTOLAnchor, HTOLRunwayFacing, cur_a, stand_lat);
	}
	HTOL::Vec3 const wp_v = HTOL::Taxiway_Next_Waypoint_Pure(
		HTOL::To_Vec3(here), stand_lat, stand_along, HTOL::To_Vec3(HTOLAnchor), rwy_rad, departing);
	Coord next(wp_v.X, wp_v.Y, here.Z);
	if (Distance(Point2D(here), Point2D(goal)) <= 2) {
		next = Coord(goal.X, goal.Y, here.Z);
	}

	int const distance = Distance(Point2D(here), Point2D(next));
	DirType const park_dir = departing
		? HTOLRunwayFacing
		: DirType(Dir256(HTOL::Stand_Parking_Facing_Dir256(HTOLRunwayFacing.As_Dir256())));
	DirType const turn = distance > 0 ? Direction(here, next) : park_dir;
	LinkedTo->PrimaryFacing.Set_Desired(turn);
	LinkedTo->SecondaryFacing.Set_Desired(turn);
	if (LinkedTo->PrimaryFacing.Is_Rotating()) {
		return(true);
	}
	if (distance > 0) {
		int const speed = CELL_LEPTON / 10;
		LinkedTo->Mark(MARK_UP);
		LinkedTo->Set_Coord(distance > speed ? Move_Coord(here, turn, speed) : next);
		LinkedTo->Mark(MARK_DOWN);
	} else if (departing) {
		HeadToCoord = COORD_NONE;
	} else {
		Landing_Takeoff_AI();
	}
	return(true);
}


void FlyLocomotionClass::Step_HTOL_Navigation(void)
{
	if (!Is_HTOL_Craft()) {
		return;
	}
	if (LinkedTo->Strength <= 0 || !Is_Powered()) {
		HTOLPhase = HTOL_NONE;
		HTOLOrbiting = false;
		return;
	}

	if (HTOLPhase == HTOL_TAKEOFF_ROLL) {
		FlightLevel = 0;
		TargetSpeed = 1.0;
		if (LinkedTo->NavCom != NULL) {
			DestinationCoord = (LinkedTo->NavCom->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(LinkedTo->NavCom)->Is_Multi_Dock())
				? static_cast<BuildingClass const *>(LinkedTo->NavCom)->Docking_Coord_For(LinkedTo)
				: LinkedTo->NavCom->Destination_Coord();
			if (RuleGate::HTOL_Air_Combat() && LinkedTo->TarCom && LinkedTo->Ammo) {
				DestinationCoord.Z = LinkedTo->TClass->Flight_Level() + Map.Get_Height_GL(DestinationCoord);
			}
		} else {
			DestinationCoord = HTOL::Offset_In_Runway_Frame(
				HTOLAnchor, HTOLRunwayFacing, (double)HTOL::Takeoff_Roll_For(HTOLThresholdOffset), 0.0, HTOLAnchor.Z);
		}
		LinkedTo->PrimaryFacing.Set(HTOLRunwayFacing);
		LinkedTo->PrimaryFacing.Set_Desired(HTOLRunwayFacing);
		LinkedTo->SecondaryFacing.Set_Desired(HTOLRunwayFacing);
		return;
	}

	if (HTOLPhase >= HTOL_DOWNWIND && HTOLPhase <= HTOL_ROLLOUT) {
		BuildingClass * strip = (LinkedTo->NavCom != NULL && LinkedTo->NavCom->RTTI == RTTI_BUILDING)
			? (BuildingClass *)LinkedTo->NavCom : NULL;
		if (strip == NULL || !strip->IsActive || !strip->Class->IsAirstrip || LinkedTo->Mission != MISSION_ENTER ||
			(strip->Is_Multi_Dock() && !strip->Is_In_Dock_Contact(LinkedTo))) {
			Begin_HTOL_Orbit(LinkedTo->PositionCoord);
			return;
		}

		if (strip->Is_Multi_Dock() && HTOL_Runway_In_Use(strip->Docking_Coord(), false)) {
		Begin_HTOL_Orbit(strip->Center_Coord());
		return;
	}

	HeadToCoord = COORD_NONE;
	HTOLAnchor = strip->Docking_Coord();
		HTOLRunwayFacing = DirType(strip->Class->RunwayFacing);
		HTOLThresholdOffset = strip->Class->RunwayThresholdOffset;
		DirType const approach_facing = HTOL::Approach_Facing(HTOLRunwayFacing, HTOLThresholdOffset);
		double const thresh_app = HTOL::Approach_Threshold_Along(HTOLThresholdOffset);

		int const cruise_agl = LinkedTo->TClass->Flight_Level();
		HTOL::RunwayWaypoints const wp = HTOL::Compute_Runway_Waypoints(
			HTOLAnchor, HTOLRunwayFacing, HTOLThresholdOffset, cruise_agl, HTOLPatternLeft);
		Coord const here = LinkedTo->Center_Coord();
		double along = 0.0, lateral = 0.0;
		HTOL::Runway_Projection(here, HTOLAnchor, approach_facing, along, lateral);

		switch (HTOLPhase) {
			case HTOL_DOWNWIND:
			{
				IsLanding = false;
				FlightLevel = cruise_agl;
				TargetSpeed = 0.85;
				Coord const leg_target = (along > 128.0 && Distance(Point2D(here), Point2D(wp.DownwindPoint)) > HTOL::WAYPOINT_REACHED_LEPTONS)
					? wp.DownwindPoint : wp.BasePoint;
				DestinationCoord = leg_target;
				LinkedTo->PrimaryFacing.Set_Desired(Direction(here, leg_target));
				LinkedTo->SecondaryFacing.Set_Desired(LinkedTo->PrimaryFacing.Current());
				if (Distance(Point2D(here), Point2D(wp.BasePoint)) <= HTOL::WAYPOINT_REACHED_LEPTONS) {
					HTOLPhase = HTOL_BASE;
					DestinationCoord = wp.FinalEntry;
				}
				break;
			}
			case HTOL_BASE:
				IsLanding = false;
				FlightLevel = (cruise_agl * 2) / 3;
				TargetSpeed = 0.70;
				DestinationCoord = wp.FinalEntry;
				LinkedTo->PrimaryFacing.Set_Desired(Direction(here, wp.FinalEntry));
				LinkedTo->SecondaryFacing.Set_Desired(LinkedTo->PrimaryFacing.Current());
				if (Distance(Point2D(here), Point2D(wp.FinalEntry)) <= HTOL::WAYPOINT_REACHED_LEPTONS ||
					(std::abs(lateral) <= (double)HTOL::FINAL_ALIGN_LATERAL_LEPTONS && along <= thresh_app - 384.0)) {
					HTOLPhase = HTOL_FINAL_GLIDE;
					IsLanding = true;
					CommencedLanding = false;
					DestinationCoord = wp.Threshold;
				}
				break;

			case HTOL_FINAL_GLIDE:
			{
				IsLanding = true;
				DestinationCoord = wp.Threshold;
				Coord aim = wp.PadCenter;
				if (along < thresh_app - 192.0) {
					aim = HTOL::Offset_In_Runway_Frame(
						HTOLAnchor, approach_facing,
						std::min(thresh_app, along + 256.0), 0.0, HTOLAnchor.Z);
				}
				LinkedTo->PrimaryFacing.Set_Desired(Direction(here, aim));
				LinkedTo->SecondaryFacing.Set_Desired(LinkedTo->PrimaryFacing.Current());
				FlightLevel = HTOL::Final_Glide_Height(here, HTOLAnchor, HTOLRunwayFacing, HTOLThresholdOffset, (cruise_agl * 2) / 3);
				TargetSpeed = 0.55;
				break;
			}
			case HTOL_ROLLOUT:
			{
				IsLanding = true;
				DestinationCoord = HTOLAnchor;
				int const dist_pad = Distance(Point2D(here), Point2D(HTOLAnchor));
				bool const at_pad = dist_pad <= HTOL::ROLLOUT_DONE_LEPTONS ||
					(HTOL::Is_Turnaround_Runway(HTOLThresholdOffset) && along >= (double)HTOL::ROLLOUT_DONE_LEPTONS);
				if (at_pad && HTOL::Is_Turnaround_Runway(HTOLThresholdOffset)) {
					// Parked on the NW circular turnaround pad, swinging around to RunwayFacing.
					FlightLevel = 0;
					LinkedTo->Set_Height_AGL(0);
					CurrentSpeed = 0.0;
					TargetSpeed = 0.0;
					LinkedTo->PrimaryFacing.Set_Desired(HTOLRunwayFacing);
					LinkedTo->SecondaryFacing.Set_Desired(HTOLRunwayFacing);
				} else {
					FlightLevel = 1;
					LinkedTo->Set_Height_AGL(1);
					DirType const steer = (dist_pad > HTOL::ROLLOUT_DONE_LEPTONS) ? Direction(here, HTOLAnchor) : HTOLRunwayFacing;
					LinkedTo->PrimaryFacing.Set_Desired(steer);
					LinkedTo->SecondaryFacing.Set_Desired(steer);
					TargetSpeed = (dist_pad > 128) ? 0.35 : 0.18;
				}
				break;
			}
			default:
				break;
		}
		return;
	}

	if (HTOL_Is_Air_Combat() && !IsTakingOff && LinkedTo->HeightAGL > 0) {
		AircraftClass const * const air = static_cast<AircraftClass const *>(LinkedTo);
		HTOLOrbiting = false;
		IsLanding = false;
		IsMoving = true;
		FlightLevel = LinkedTo->TClass->Flight_Level();
		TargetSpeed = 1.0;
		if (air->Is_HTOL_Air_Breaking_Off()) {
			DestinationCoord = HTOLAnchor;
		} else if (LinkedTo->TarCom != NULL) {
			int tgt_vx = 0;
			int tgt_vy = 0;
			if (FootClass const * const tfoot = LinkedTo->TarCom->As_FootClass()) {
				if (FlyLocomotionClass const * const tfly = dynamic_cast<FlyLocomotionClass const *>(tfoot->Locomotion.GetInterfacePtr())) {
					if (tfly->Has_Flight_Vel()) {
						tgt_vx = tfly->Vel_X_Q8();
						tgt_vy = tfly->Vel_Y_Q8();
					}
				}
				if (tgt_vx == 0 && tgt_vy == 0 && tfoot->Locomotion != NULL) {
					int const tspd = const_cast<FootClass *>(tfoot)->Locomotion->Apparent_Speed();
					if (tspd > 0) {
						int tfx = 0;
						int tfy = 0;
						FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(tfoot->PrimaryFacing.Current().As_Int() & 0xFFFF), tfx, tfy);
						tgt_vx = static_cast<int>((int64_t(tfx) * tspd * FlightDynamics::Q8) / FlightDynamics::Q12);
						tgt_vy = static_cast<int>((int64_t(tfy) * tspd * FlightDynamics::Q8) / FlightDynamics::Q12);
					}
				}
			}
			WeaponTypeClass const * const w = air->Get_Class_Weapon_Data(air->Active_Attack_Weapon())->Weapon;
			int const proj_spd = (w != NULL && w->MaxSpeed > 0) ? (int)w->MaxSpeed : (int)LinkedTo->TClass->MaxSpeed;
			int const w_range = air->Weapon_Range(air->Active_Attack_Weapon());
			HTOL::PlayBounds const bounds = HTOL::Make_Play_Bounds(
				Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
			HTOL::Vec3 const aim = HTOL::Air_Pursuit_Point(
				HTOL::To_Vec3(LinkedTo->Center_Coord()),
				std::max(1, (int)LinkedTo->TClass->MaxSpeed),
				HTOL::To_Vec3(LinkedTo->TarCom->Center_Coord()),
				tgt_vx,
				tgt_vy,
				proj_spd,
				w_range,
				bounds);
			DestinationCoord = Coord(aim.X, aim.Y, 0);
		}
		DestinationCoord.Z = Map.Get_Height_GL(DestinationCoord) + FlightLevel;
		DirType const want = Direction(LinkedTo->Center_Coord(), DestinationCoord);
		LinkedTo->PrimaryFacing.Set_Desired(want);
		LinkedTo->SecondaryFacing = LinkedTo->PrimaryFacing;
		return;
	}

	if (HTOLOrbiting) {
		if (!IsMoving || LinkedTo->TarCom != NULL || LinkedTo->Mission == MISSION_ATTACK) {
			HTOLOrbiting = false;
			return;
		}
		if (LinkedTo->HeightAGL <= 0 && !IsTakingOff) {
			Take_Off();
			return;
		}
		FlightLevel = LinkedTo->TClass->Flight_Level();
		TargetSpeed = 1.0;
		DestinationCoord = HTOL::Next_Orbit_Waypoint(LinkedTo->PositionCoord, HTOLAnchor, FlightLevel, HTOL::ORBIT_RADIUS_LEPTONS);
		LinkedTo->PrimaryFacing.Set_Desired(Direction(LinkedTo->Center_Coord(), DestinationCoord));
		if (RuleGate::HTOL_Air_Combat()) {
			LinkedTo->SecondaryFacing = LinkedTo->PrimaryFacing;
		} else {
			LinkedTo->SecondaryFacing.Set_Desired(LinkedTo->PrimaryFacing.Current());
		}
	} else if (RuleGate::HTOL_Air_Combat() && !IsLanding && LinkedTo->HeightAGL > 0) {
		LinkedTo->SecondaryFacing = LinkedTo->PrimaryFacing;
	}
}


bool FlyLocomotionClass::Process_HTOL_Landing(void)
{
	if (!IsLanding) {
		return(true);
	}
	Coord const here = LinkedTo->Center_Coord();
	DirType const approach_facing = HTOL::Approach_Facing(HTOLRunwayFacing, HTOLThresholdOffset);
	double const thresh_app = HTOL::Approach_Threshold_Along(HTOLThresholdOffset);
	double along = 0.0, lateral = 0.0;
	HTOL::Runway_Projection(here, HTOLAnchor, approach_facing, along, lateral);

	if (HTOLPhase == HTOL_FINAL_GLIDE) {
		if (!CommencedLanding && LinkedTo->HeightAGL < 240) {
			CommencedLanding = true;
			if (LinkedTo->Strength > 0) {
				Sound_Effect(LinkedTo->TClass->AuxSound2, LinkedTo->PositionCoord);
			}
		}
		if (along >= thresh_app - (double)HTOL::TOUCHDOWN_TOLERANCE_LEPTONS) {
			FlightLevel = 0;
			if (LinkedTo->HeightAGL <= 24) {
				HTOLPhase = HTOL_ROLLOUT;
				LinkedTo->Set_Height_AGL(1);
				FlightLevel = 1;
				DestinationCoord = HTOLAnchor;
				TargetSpeed = 0.35;
			}
		}
		return(false);
	}

	if (HTOLPhase == HTOL_ROLLOUT) {
		int const dist_pad = Distance(Point2D(here), Point2D(HTOLAnchor));
		if (HeadToCoord != COORD_NONE || dist_pad <= std::max(Apparent_Speed() + 16, HTOL::ROLLOUT_DONE_LEPTONS) ||
			along >= (double)HTOL::ROLLOUT_DONE_LEPTONS) {
			Coord dock = HeadToCoord != COORD_NONE ? HeadToCoord : HTOLAnchor;
			dock.Z = Map.Get_Height_GL(dock);
			int const dock_bh = Map[dock].IsUnderBridge ? Map[dock].Bridge_Height_Leptons(dock) : 0;
			if (Map[dock].IsUnderBridge && HTOLAnchor.Z >= dock_bh + dock.Z) {
				dock.Z += dock_bh;
				LinkedTo->IsOnBridge = true;
			}
			LinkedTo->Set_Coord(dock);
			LinkedTo->HeightAGL = 0;
			CurrentSpeed = 0.0;
			TargetSpeed = 0.0;
			FlightLevel = 0;
			LinkedTo->Set_Speed(0);
			VelX_Q8 = 0;
			VelY_Q8 = 0;
			VelZ_Q8 = 0;
			RemX_Q8 = 0;
			RemY_Q8 = 0;
			RemZ_Q8 = 0;
			CrashBankSign = 0;
			HasFlightVel = false;
			bool const multi_parked = (HeadToCoord != COORD_NONE);
			if (!multi_parked && LinkedTo->NavCom != NULL && LinkedTo->NavCom->RTTI == RTTI_BUILDING) {
				BuildingClass * strip = static_cast<BuildingClass *>(LinkedTo->NavCom);
				if (strip->Is_Multi_Dock() && strip->Is_In_Dock_Contact(LinkedTo)) {
					HeadToCoord = strip->Docking_Coord_For(LinkedTo);
					LinkedTo->Set_Height_AGL(1);
					return(false);
				}
			}
			HeadToCoord = COORD_NONE;
			DirType const rest_dir = multi_parked
				? DirType(Dir256(HTOL::Stand_Parking_Facing_Dir256(HTOLRunwayFacing.As_Dir256())))
				: HTOLRunwayFacing;
			if (!multi_parked && HTOL::Is_Turnaround_Runway(HTOLThresholdOffset)) {
				LinkedTo->PrimaryFacing.Set_Desired(rest_dir);
				LinkedTo->SecondaryFacing.Set_Desired(rest_dir);
				if (LinkedTo->PrimaryFacing.Is_Rotating()) {
					return(false);
				}
			}
			LinkedTo->PrimaryFacing.Set(rest_dir);
			LinkedTo->PrimaryFacing.Set_Desired(rest_dir);
			LinkedTo->SecondaryFacing.Set(rest_dir);
			LinkedTo->SecondaryFacing.Set_Desired(rest_dir);
			IsLanding = false;
			IsTakingOff = false;
			IsMoving = false;
			HTOLPhase = HTOL_NONE;
			DestinationCoord = COORD_NONE;
			Update_Adjacency_Cells(LinkedTo);
			return(true);
		}
		return(false);
	}

	return(false);
}
