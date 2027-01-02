/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "jumpjet.h"

#include "_map.h"
#include "_rules.h"
#include "aivision.h"
#include "benchplay.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "crc.h"
#include "devoptions.h"
#include "flightdynamics.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "inline.h"
#include "ion.h"
#include "jumpjetconfig.h"
#include "mouse.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "session.h"

#include "layer.hh"

#include <algorithm>


/// <summary>
/// Creates a jumpjet locomotor.
/// The unit starts out sitting on the ground with no destination, turning at the rate the
/// rules call for.
/// </summary>
JumpjetLocomotionClass::JumpjetLocomotionClass(void) :
	BASECLASS(),
	HeadToCoord(COORD_NONE),
	IsMoving(false),
	CurrentState(GROUNDED),
	Facing(Rule->JumpjetTurnRate),
	CurrentSpeed(0.0),
	TargetSpeed(0.0),
	FlightLevel(0),
	CurrentWobble(0.0),
	IsLanding(false)
{

}


/// <summary>
/// Destroys the jumpjet locomotor.
/// </summary>
JumpjetLocomotionClass::~JumpjetLocomotionClass(void)
{

}


/// <summary>
/// Is the jumpjet under orders to move?
/// This asks whether the unit has a destination, not whether it happens to be in the air.
/// </summary>
/// <returns>bool; Does the jumpjet have somewhere to be?</returns>
boolean STDMETHODCALLTYPE JumpjetLocomotionClass::Is_Moving(void)
{
	return(IsMoving);
}


/// <summary>
/// Fetches the destination the jumpjet has been ordered to.
/// </summary>
/// <returns>Returns with the destination coordinate. Otherwise, COORD_NONE is
/// returned.</returns>
Coord STDMETHODCALLTYPE JumpjetLocomotionClass::Destination(void)
{
	if (Is_Moving()) {
		return(HeadToCoord);
	} else {
		return(COORD_NONE);
	}
}


/// <summary>
/// Handles the per frame processing of the jumpjet.
/// This is the driver for the flight state machine, called by the owning object's AI. It
/// also looks after the bookkeeping that comes of a unit moving in and out of the shroud,
/// and resubmits the object to the map when its display layer changes. An ion storm will
/// bring down anything caught off the ground.
/// </summary>
boolean STDMETHODCALLTYPE JumpjetLocomotionClass::Process(void)
{
	if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Strength <= 0) {
		IsMoving = false;
		CurrentSpeed = 0;
		TargetSpeed = 0;
		return(false);
	}

	LayerType layer = In_Which_Layer();

	/*
	**	A grounded jumpjet with no orders takes off where it stands when a hostile structure
	**	comes close. It is given its own spot as a destination, so it climbs, hovers there
	**	while the structure stays near, and settles back down once it is not.
	*/
	if (CurrentState == GROUNDED && !IsMoving && !LinkedTo->IsInLimbo && LinkedTo->StunDuration <= 0 && Is_Powered() && !IonStormClass::Is_Ion_Storm_Active()
		&& Hostile_Structure_Distance() <= TAKEOFF_CELLS) {
		HeadToCoord = LinkedTo->PositionCoord;
		IsMoving = true;
	}

	if (Is_Moving() || Is_Moving_Now()) {
		Movement_AI();
		if (!LinkedTo->IsActive) {
			return(false);
		}

		if (IonStormClass::Is_Ion_Storm_Active()) {
			if (CurrentState != GROUNDED) {
				int damage = LinkedTo->Strength;
				ResultType result = LinkedTo->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true, true);
				if (result == RESULT_DESTROYED || result == RESULT_ALREADY_DESTROYED || !LinkedTo->IsActive || LinkedTo->IsInLimbo) {
					return(false);
				}
			}
		}

		switch (CurrentState) {
			case GROUNDED:
				Process_Grounded();
				break;

			case ASCENDING:
				Process_Ascent();
				break;

			case HOVERING:
				Process_Hover();
				break;

			case CRUISING:
				Process_Cruise();
				break;

			case DESCENDING:
				Process_Descent();
				break;

			case UNKNOWN:
				Process_Unknown();
				break;
		}

		if (LinkedTo->IsSelected && LinkedTo->House != PlayerPtr) {
			if (Map.Is_Shrouded(LinkedTo->PositionCoord) || (Scen->Special.IsFogOfWar && Map.Is_Fogged(LinkedTo->PositionCoord))) {
				LinkedTo->Unselect();
			}
		}

		if (!LinkedTo->IsDiscoveredByPlayer && LinkedTo->House != PlayerPtr) {
			if (Session.Type == GAME_NORMAL) {
				LinkedTo->Revealed_If_Seen_By_Player();
			} else if (Session.Type != GAME_SKIRMISH || !Map.Is_Shrouded(LinkedTo->PositionCoord)) {
				// A network match does not wait for this machine's own shroud to open.
				LinkedTo->Revealed(PlayerPtr);
			}
		}
	}

	// A soldier who died or left the map on touching down belongs to no layer.
	if (LinkedTo->IsActive && !LinkedTo->IsInLimbo && In_Which_Layer() != layer) {
		Map.Submit(LinkedTo);
	}

	return(false);
}


/// <summary>
/// Assigns a new destination for the jumpjet to fly to.
/// The destination is nudged to a nearby spot the unit can actually settle into, and any
/// landing reservation it was holding is given up. A unit already on its way down will climb
/// back to cruise height to make the trip.
/// </summary>
/// <param name="to">The coordinate to fly to, or COORD_NONE to give the unit no
/// destination at all.</param>
void STDMETHODCALLTYPE JumpjetLocomotionClass::Move_To(Coord to)
{
	if (LinkedTo != NULL && CurrentState == GROUNDED && (LinkedTo->StunDuration > 0 || !Is_Powered())) {
		if (to == COORD_NONE) {
			HeadToCoord = COORD_NONE;
			IsMoving = false;
		}
		return;
	}

	if (HeadToCoord != COORD_NONE && CurrentState != GROUNDED && IsLanding) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
		IsLanding = false;
	}

	HeadToCoord = to;

	if (to != COORD_NONE) {
		bool const to_bridge = Map[to].IsUnderBridge && !Map[to].Is_Overlay_Elevated_Rail();
		Cell cell = Map.Nearby_Location(to.As_Cell(), LinkedTo->TClass->Speed, -1, MZONE_FLYER, to_bridge, Point2D(1, 1), false, false, false, true, to.As_Cell());
		if (cell != CELL_NONE && Map[cell].Is_Overlay_Elevated_Rail()) {
			Cell alt = CELL_NONE;
			for (int r = 1; r <= 6 && alt == CELL_NONE; r++) {
				for (int dy = -r; dy <= r && alt == CELL_NONE; dy++) {
					for (int dx = -r; dx <= r && alt == CELL_NONE; dx++) {
						if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
						Cell const c = cell + Cell(static_cast<short>(dx), static_cast<short>(dy));
						if (!Map.In_Local_Radar(c) || Map[c].Is_Overlay_Elevated_Rail()) continue;
						bool const cb = Map[c].IsUnderBridge && !Map[c].Is_Overlay_Elevated_Rail();
						if (Map[c].Is_Clear_To_Move(LinkedTo->TClass->Speed, false, false, -1, MZONE_FLYER, -1, cb)) {
							alt = c;
						}
					}
				}
			}
			cell = alt;
		}
		Coord free = COORD_NONE;
		if (cell != CELL_NONE) {
			Coord spot = cell.As_Coord();
			spot.Z = Map.Get_Height_GL(spot);
			if (Map[cell].IsUnderBridge && !Map[cell].Is_Overlay_Elevated_Rail()) {
				spot.Z += Map[cell].Bridge_Height_Leptons(spot);
			}
			free = Closest_Free_Spot(spot);
		}
		if (free != COORD_NONE) {
			HeadToCoord = free;
			LinkedTo->NavCom = &Map[HeadToCoord];
			IsMoving = true;
			if (CurrentState == DESCENDING) {
				CurrentState = ASCENDING;
				FlightLevel = Effective_Cruise_Height();
			}
		}
	} else {
		IsMoving = false;
	}
}


/// <summary>
/// Halts the jumpjet at the nearest place it can land.
/// An airborne unit cannot simply stop where it is, so it is redirected to the closest spot
/// it could put down in. A unit with nowhere at all to land is destroyed rather than left
/// hanging in the air.
/// </summary>
void STDMETHODCALLTYPE JumpjetLocomotionClass::Stop_Moving(void)
{
	if (IsMoving) {
		if (HeadToCoord != COORD_NONE && CurrentState != GROUNDED && IsLanding) {
			LinkedTo->Clear_Occupy_Bit(HeadToCoord);
			IsLanding = false;
		}
		if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Strength <= 0) {
			IsMoving = false;
			HeadToCoord = COORD_NONE;
			CurrentSpeed = 0;
			TargetSpeed = 0;
			return;
		}
		Cell cell = LinkedTo->PositionCoord.As_Cell();
		Cell nearby = Map.Nearby_Location(cell, SPEED_TRACK);
		if (nearby != CELL_NONE && Map[nearby].Is_Overlay_Elevated_Rail()) {
			Cell alt = CELL_NONE;
			for (int r = 1; r <= 8 && alt == CELL_NONE; r++) {
				for (int dy = -r; dy <= r && alt == CELL_NONE; dy++) {
					for (int dx = -r; dx <= r && alt == CELL_NONE; dx++) {
						if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
						Cell const c = nearby + Cell(static_cast<short>(dx), static_cast<short>(dy));
						if (!Map.In_Local_Radar(c) || Map[c].Is_Overlay_Elevated_Rail()) continue;
						bool const cb = Map[c].IsUnderBridge && !Map[c].Is_Overlay_Elevated_Rail();
						if (Map[c].Is_Clear_To_Move(SPEED_TRACK, false, false, -1, MZONE_FLYER, -1, cb)) {
							alt = c;
						}
					}
				}
			}
			nearby = alt;
		}
		if (nearby != CELL_NONE) {
			Coord nearby_coord = nearby.As_Coord();
			nearby_coord.Z = Map.Get_Height_GL(nearby_coord);
			if (Map[nearby].IsUnderBridge && !Map[nearby].Is_Overlay_Elevated_Rail()) {
				nearby_coord.Z += Map[nearby].Bridge_Height_Leptons(nearby_coord);
			}
			Move_To(nearby_coord);
		} else {
			LinkedTo->Take_Damage(LinkedTo->Strength, 0, Rule->C4Warhead, NULL, true, true);
			HeadToCoord = COORD_NONE;
		}
	}
}


/// <summary>
/// Sets the facing of the jumpjet.
/// The turn is immediate rather than gradual -- the flight states do their own steering
/// through the locomotor's own facing tracker.
/// </summary>
/// <param name="coord">The direction the unit should be facing.</param>
void STDMETHODCALLTYPE JumpjetLocomotionClass::Do_Turn(DirType coord)
{
	LinkedTo->PrimaryFacing.Set(coord);
}


/// <summary>
/// Fetches the class identifier of this locomotor.
/// The persistence machinery uses the identifier to build the right kind of locomotor back
/// when a save game is loaded.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if there is nowhere to put the answer.</returns>
HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_JumpjetLocomotion;
	return(S_OK);
}


/// <summary>
/// Lists the members this jumpjet locomotor carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void JumpjetLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeadToCoord);
	stream.Serialize(IsMoving);
	stream.Serialize(CurrentState);
	stream.Serialize(Facing);
	stream.Serialize(CurrentSpeed);
	stream.Serialize(TargetSpeed);
	stream.Serialize(FlightLevel);
	stream.Serialize(CurrentWobble);
	stream.Serialize(IsLanding);
	if (stream.Version() >= SaveStamps::Flight_And_Vehicle_Dynamics) {
		stream.Serialize(VelX_Q8);
		stream.Serialize(VelY_Q8);
		stream.Serialize(RemX_Q8);
		stream.Serialize(RemY_Q8);
		stream.Serialize(HasFlightVel);
	} else if (stream.Is_Loading()) {
		VelX_Q8 = 0;
		VelY_Q8 = 0;
		RemX_Q8 = 0;
		RemY_Q8 = 0;
		HasFlightVel = false;
	}
}


void JumpjetLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	if (HasFlightVel || VelX_Q8 != 0 || VelY_Q8 != 0 || RemX_Q8 != 0 || RemY_Q8 != 0) {
		crc(VelX_Q8);
		crc(VelY_Q8);
		crc(RemX_Q8);
		crc(RemY_Q8);
		crc(HasFlightVel);
	}
}


/// <summary>
/// Determines which display layer the jumpjet belongs to.
/// The layer follows the unit's altitude, so it is checked every game frame and the object
/// is resubmitted to the map whenever the answer changes. A unit passing beneath a bridge is
/// measured from the bridge deck rather than from the ground.
/// </summary>
/// <returns>Returns with the layer this object should be drawn in.</returns>
LayerType STDMETHODCALLTYPE JumpjetLocomotionClass::In_Which_Layer(void)
{
	int height = LinkedTo->HeightAGL;
	if (!LinkedTo->IsOnBridge) {
		Coord const pos = LinkedTo->Get_Coord();
		CellClass const & pos_cell = Map[pos];
		int const deck_h = pos_cell.IsUnderBridge ? pos_cell.Bridge_Height_Leptons(pos) : 0;
		if (deck_h > 0 && height >= deck_h && !LinkedTo->IsFalling) {
			height -= deck_h;
		}
	}

	// At the height of a deck the cell lists a unit only once it stands on that deck.
	if (LinkedTo->HeightAGL == 0) {
		return(LAYER_GROUND);
	} else if (height < Effective_Cruise_Height()) {
		return(LAYER_AIR);
	} else {
		return(LAYER_TOP);
	}
}


/// <summary>
/// Handles the grounded flight state.
/// A landed unit that has been given somewhere to go spins up and takes off. An ion storm
/// overhead keeps it pinned to the ground instead.
/// </summary>
void JumpjetLocomotionClass::Process_Grounded(void)
{
	if (Is_Moving()) {
		LinkedTo->Set_Speed(1.0);
		Facing.Set_ROT(Effective_Turn_Rate());
		Facing.Set(LinkedTo->PrimaryFacing.Current());
		CurrentSpeed = 0;
		TargetSpeed = 0;
		FlightLevel = Effective_Cruise_Height();
		if (LinkedTo->StunDuration <= 0 && Is_Powered() && !IonStormClass::Is_Ion_Storm_Active()) {
			CurrentState = ASCENDING;
			if (LinkedTo != NULL && LinkedTo->RTTI == RTTI_INFANTRY && LinkedTo->Strength > 0) {
				((InfantryClass *)LinkedTo)->Do_Action(DO_GET_UP, true);
			}
		}
	}
}


/// <summary>
/// Handles the ascent flight state.
/// The unit climbs toward its flight level, picking up speed and turning toward its
/// destination once it is safely clear of the ground. Reaching the flight level puts it into
/// a hover.
/// </summary>
void JumpjetLocomotionClass::Process_Ascent(void)
{
	int height = LinkedTo->HeightAGL;
	if (!LinkedTo->IsOnBridge) {
		Coord const pos = LinkedTo->Get_Coord();
		CellClass const & pos_cell = Map[pos];
		int const deck_h = pos_cell.IsUnderBridge ? pos_cell.Bridge_Height_Leptons(pos) : 0;
		if (deck_h > 0 && height >= deck_h) {
			height -= deck_h;
		}
	}

	if (height >= FlightLevel) {
		CurrentState = HOVERING;
	} else if (height > FlightLevel / 4 && (!Rule->JumpjetHoldsNearStructures || Point2D(HeadToCoord) != Point2D(LinkedTo->PositionCoord))) {
		TargetSpeed = Effective_Speed();
		Facing.Set_Desired(DirType().Direction(LinkedTo->PositionCoord, HeadToCoord));
	}
}


/// <summary>
/// Handles the hover flight state.
/// A hovering unit that has somewhere else to be turns toward it and cruises. One that has
/// arrived and has nothing left to shoot at begins its descent.
/// </summary>
void JumpjetLocomotionClass::Process_Hover(void)
{
	if (Is_Moving()) {
		Coord headto = HeadToCoord;
		Coord position = LinkedTo->PositionCoord;
		if (Point2D(headto) == Point2D(position)) {
			if (LinkedTo->TarCom == NULL && !Hold_Altitude()) {
				CurrentState = DESCENDING;
			}
		} else {
			Facing.Set_Desired(DirType().Direction(LinkedTo->PositionCoord, HeadToCoord));
			CurrentState = CRUISING;
		}
	}
}


/// <summary>
/// Handles the cruise flight state.
/// The unit steers toward its destination and throttles back as it closes on it. Once there
/// it drops into a descent, or holds a hover instead while it still has something to shoot
/// at.
/// </summary>
void JumpjetLocomotionClass::Process_Cruise(void)
{
	Coord position = LinkedTo->PositionCoord;
	Facing.Set_Desired(DirType().Direction(position, HeadToCoord));

	int distance = Point2D(position).Distance_To(Point2D(HeadToCoord));
	if (distance < 20) {
		CurrentSpeed = 0;
		TargetSpeed = 0;
		VelX_Q8 = 0;
		VelY_Q8 = 0;
		RemX_Q8 = 0;
		RemY_Q8 = 0;
		HasFlightVel = false;
		position.X = HeadToCoord.X;
		position.Y = HeadToCoord.Y;
		bool down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->Set_Coord(position);
		LinkedTo->IsDown = down;
		if (LinkedTo->TarCom == NULL && !Hold_Altitude()) {
			FlightLevel = 0;
			CurrentState = DESCENDING;
		} else {
			CurrentState = HOVERING;
		}
	} else if (distance < CELL_LEPTON) {
		TargetSpeed = Effective_Speed() * 0.3;
		if (LinkedTo->TarCom == NULL && !Hold_Altitude()) {
			FlightLevel = Effective_Cruise_Height() * 0.75;
		}
	} else if (distance < CELL_LEPTON * 2) {
		TargetSpeed = Effective_Speed() * 0.5;
	} else {
		TargetSpeed = Effective_Speed();
		FlightLevel = Effective_Cruise_Height();
	}
}


/// <summary>
/// Handles the descent flight state.
/// The unit reserves the cell it is coming down into and settles onto it, becoming an
/// ordinary grounded object once it touches down. A landing spot that has been taken in the
/// meantime makes the unit give up and go looking for somewhere else to put down.
/// </summary>
void JumpjetLocomotionClass::Process_Descent(void)
{
	CellClass * cellptr = &Map[HeadToCoord];
	MoveType move = LinkedTo->Can_Enter_Cell(cellptr);
	int spot = CellClass::Spot_Index(HeadToCoord);
	bool stop = true;
	bool const elev_rail = cellptr->Is_Overlay_Elevated_Rail();
	bool const deck_bridge = cellptr->IsUnderBridge && !elev_rail;

	if (!elev_rail && (cellptr->Is_Spot_Free(spot, deck_bridge) || IsLanding) &&
		(deck_bridge || move <= MOVE_MOVING_BLOCK && (move != MOVE_MOVING_BLOCK || IsLanding))) {

		if (!IsLanding) {
			IsLanding = true;
			LinkedTo->Set_Occupy_Bit(HeadToCoord);
		}

		FlightLevel = 0;

		int height = LinkedTo->HeightAGL;
		if (!LinkedTo->IsOnBridge) {
			Coord const cur_pos = LinkedTo->Get_Coord();
			CellClass const & cur_cell = Map[cur_pos];
			int const cur_deck_h = (cur_cell.IsUnderBridge && !cur_cell.Is_Overlay_Elevated_Rail()) ? cur_cell.Bridge_Height_Leptons(cur_pos) : 0;
			if (cur_deck_h > 0 && height >= cur_deck_h) {
				height -= cur_deck_h;
			}
		}

		if (height == 0) {
			LinkedTo->Set_Speed(0.0);
			VelX_Q8 = 0;
			VelY_Q8 = 0;
			RemX_Q8 = 0;
			RemY_Q8 = 0;
			HasFlightVel = false;
			LinkedTo->Mark(MARK_UP);

			// The ground or the bridge at the spot may have changed since the spot was chosen.
			int const ground = Map.Get_Height_GL(HeadToCoord);
			int const head_deck_h = deck_bridge ? cellptr->Bridge_Height_Leptons(HeadToCoord) : 0;
			if (HeadToCoord.Z != ground && (head_deck_h <= 0 || HeadToCoord.Z != ground + head_deck_h)) {
				HeadToCoord.Z = LinkedTo->PositionCoord.Z;
			}
			LinkedTo->Set_Coord(HeadToCoord);

			if (LinkedTo->PositionCoord.Z > Map.Get_Height_GL(LinkedTo->PositionCoord)) {
				CellClass const & land_cell = Map[LinkedTo->Get_Coord()];
				if (land_cell.IsUnderBridge && !land_cell.Is_Overlay_Elevated_Rail()) {
					LinkedTo->IsOnBridge = true;
				}
			}

			LinkedTo->Mark(MARK_DOWN);
			HeadToCoord = COORD_NONE;
			IsMoving = false;
			LinkedTo->Assign_Destination(NULL);
			LinkedTo->Per_Cell_Process(PCP_END);

			if (LinkedTo != NULL && LinkedTo->IsActive && !LinkedTo->IsInLimbo && !LinkedTo->IsFalling) {
				LinkedTo->Look();
				CurrentState = GROUNDED;
				IsLanding = false;
				if (LinkedTo->RTTI == RTTI_INFANTRY && LinkedTo->Strength > 0) {
					InfantryClass * inf = (InfantryClass *)LinkedTo;
					if (inf->Do_Action(DO_LIE_DOWN, true)) {
						inf->IsProne = false;
					}
				}
			}
		}
		stop = false;
	}

	if (stop) Stop_Moving();
}


/// <summary>
/// Handles the unknown flight state.
/// The state has a slot in the machine but asks for no processing of its own.
/// </summary>
void JumpjetLocomotionClass::Process_Unknown(void)
{

}


/// <summary>
/// Is the jumpjet under way at this instant?
/// A grounded or hovering unit is holding station. Anything else is in transit, whether or
/// not it has been given a destination.
/// </summary>
/// <returns>bool; Is the jumpjet in flight toward somewhere?</returns>
boolean STDMETHODCALLTYPE JumpjetLocomotionClass::Is_Moving_Now(void)
{
	if (CurrentState != GROUNDED && CurrentState != HOVERING) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Handles the actual flying of the jumpjet.
/// This routine brings the unit up to its target speed, trims its altitude to suit the
/// terrain it is crossing, and then slides it along its current facing. Anything cloaked
/// underneath is made to shimmer as the unit passes over, and a firestorm wall is told when
/// it has been crossed.
/// </summary>
void JumpjetLocomotionClass::Movement_AI(void)
{
	bool need_to_mark = CurrentState != HOVERING && CurrentState != CRUISING;
	bool was_down = LinkedTo->IsDown;

	// A change of owner may have listed a low flyer in its cell, so every unit is lifted before it moves.
	LinkedTo->Mark(MARK_UP);

	Facing.Set_ROT(Effective_Turn_Rate());
	int const effective_speed = Effective_Speed();
	double const effective_accel = Effective_Acceleration();
	double const effective_climb = Effective_Climb();

	if (TargetSpeed > CurrentSpeed) {
		CurrentSpeed += effective_accel;
		CurrentSpeed = std::min<double>(CurrentSpeed, effective_speed);
	}
	if (TargetSpeed < CurrentSpeed) {
		CurrentSpeed -= effective_accel * 1.5;
		CurrentSpeed = std::max(CurrentSpeed, 0.0);
	}

	LinkedTo->Set_Speed(JumpjetConfig::Speed_Fraction(CurrentSpeed, effective_speed));

	bool at_destination = LinkedTo->Get_Cell() == HeadToCoord.As_Cell();

	double const wobble_step = JumpjetConfig::Wobble_Step(
		Is_No_Wobbles(),
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetWobblesPerSecond : JumpjetConfig::UNSET_DOUBLE,
		Rule->JumpjetWobblesPerSecond);
	if ((CurrentState == HOVERING || CurrentState == CRUISING) && wobble_step > 0.0) {
		CurrentWobble += wobble_step;
	} else {
		CurrentWobble = 0;
	}

	int desired_height = int(std::sin(CurrentWobble) * Effective_Wobble_Deviation()) + FlightLevel;
	int height = LinkedTo->Height;
	int ground_height = Map.Get_Height_GL(LinkedTo->PositionCoord);

	CellClass const & cur_cell = Map[LinkedTo->Get_Coord()];
	int const cur_deck_h = (cur_cell.IsUnderBridge && !cur_cell.Is_Overlay_Elevated_Rail())
		? cur_cell.Bridge_Height_Leptons(LinkedTo->PositionCoord) : 0;
	if (cur_deck_h > 0 && LinkedTo->PositionCoord.Z >= ground_height + cur_deck_h) {
		ground_height += cur_deck_h;
	}

	int height_diff = 0;
	if (CurrentState != DESCENDING && CurrentState != GROUNDED && !at_destination) {
		height_diff = height - Desired_Flight_Level();
	} else {
		height_diff = height - ground_height;
	}

	bool moved = false;
	if (height_diff < desired_height) {
		int height_agl = LinkedTo->HeightAGL;
		if (cur_deck_h > 0 && !LinkedTo->IsOnBridge) {
			if (LinkedTo->PositionCoord.Z >= Map.Get_Height_GL(LinkedTo->PositionCoord) + cur_deck_h) {
				height_agl -= cur_deck_h;
			}
		}
		if (height_agl == 0) {
			LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
			LinkedTo->IsOnBridge = false;
		}
		height += effective_climb;
		moved = true;
	}
	if (height_diff > desired_height) {
		height -= effective_climb;
		if (height <= ground_height) {
			height = ground_height;
		}
		moved = true;
		height_diff = std::max(height_diff, 0);
	}

	if (LinkedTo->Get_Cell() != HeadToCoord.As_Cell()) {
		if (height_diff < desired_height / 2) {
			CurrentSpeed *= 0.9;
		}
		if (height_diff < desired_height / 4) {
			CurrentSpeed *= 0.9;
		}
	}

	if (moved) {
		LinkedTo->Height = height;
		if (need_to_mark) {
			LinkedTo->Mark(MARK_UP);
		}
	}

	Coord new_coord = LinkedTo->PositionCoord;
	bool const flight_dyn = (Rule != NULL && Rule->IsFlightDynamics);
	if (flight_dyn && (CurrentState == CRUISING || CurrentState == HOVERING || CurrentState == ASCENDING)) {
		uint16_t const facing16 = static_cast<uint16_t>(Facing.Current().As_Int() & 0xFFFF);
		if (!HasFlightVel && CurrentSpeed > 0.0) {
			int fx = 0;
			int fy = 0;
			FlightDynamics::Heading_Unit_Q12(facing16, fx, fy);
			int const seed_spd = static_cast<int>(std::lround(CurrentSpeed));
			VelX_Q8 = static_cast<int>((int64_t(fx) * seed_spd * FlightDynamics::Q8) / FlightDynamics::Q12);
			VelY_Q8 = static_cast<int>((int64_t(fy) * seed_spd * FlightDynamics::Q8) / FlightDynamics::Q12);
			HasFlightVel = true;
		}
		int const dist_to_dest = (HeadToCoord != COORD_NONE)
			? Point2D(LinkedTo->PositionCoord).Distance_To(Point2D(HeadToCoord))
			: 0;
		int wind_x = 0;
		int wind_y = 0;
		if (IonStormClass::Weather_Is_Active() && !(CurrentState == HOVERING && dist_to_dest < 32)) {
			FlightDynamics::Compute_Wind_Push_Q8(
				FlightDynamics::CraftKind::Jumpjet,
				IonStormClass::Sim_Wind_Direction(),
				IonStormClass::Sim_Wind_Speed(),
				effective_speed,
				false,
				wind_x,
				wind_y);
		}
		bool const landing_or_docking = (CurrentState == HOVERING) || (CurrentState == CRUISING && dist_to_dest < CELL_LEPTON);
		int step_x = 0;
		int step_y = 0;
		FlightDynamics::Step_Horizontal(
			FlightDynamics::CraftKind::Jumpjet,
			false,
			facing16,
			0,
			static_cast<int>(std::lround(CurrentSpeed)),
			dist_to_dest,
			landing_or_docking,
			false,
			0,
			0,
			wind_x,
			wind_y,
			VelX_Q8,
			VelY_Q8,
			step_x,
			step_y,
			RemX_Q8,
			RemY_Q8);
		HasFlightVel = true;
		Coord const old_coord = LinkedTo->PositionCoord;
		Coord cand(old_coord.X + step_x, old_coord.Y + step_y, old_coord.Z);
		if (!Map.In_Radar(old_coord.As_Cell()) || Map.In_Radar(cand.As_Cell())) {
			new_coord = cand;
		} else {
			VelX_Q8 = 0;
			VelY_Q8 = 0;
			RemX_Q8 = 0;
			RemY_Q8 = 0;
		}
	} else {
		new_coord = Move_Coord(LinkedTo->PositionCoord, Facing.Current(), CurrentSpeed);
	}
	LinkedTo->Set_Coord(new_coord);

	if (LinkedTo != NULL) {
		int const rad = Effective_Cloak_Detection_Radius();
		for (int x = -rad; x <= rad; x++) {
			for (int y = -rad; y <= rad; y++) {
				CellClass * cellptr = &Map[Cell(x, y) + Cell(new_coord)];
				if (cellptr != NULL) {
					ObjectClass * occupier = cellptr->Cell_Occupier(false);
					while (occupier != NULL) {
						TechnoClass * tech = dynamic_cast<TechnoClass *>(occupier);
						if (tech != NULL) {
							tech->Do_Shimmer();
						}
						occupier = occupier->Next;
					}
					occupier = cellptr->Cell_Occupier(true);
					while (occupier != NULL) {
						TechnoClass * tech = dynamic_cast<TechnoClass *>(occupier);
						if (tech != NULL) {
							tech->Do_Shimmer();
						}
						occupier = occupier->Next;
					}
				}
			}
		}
	}

	CellClass * cellptr = &Map[new_coord];
	BuildingClass * building = cellptr->Cell_Building();
	if (building && building->Class->IsFirestormWall && building->House->FirestormDefenseActivated) {
		building->Crossing_Firestorm(LinkedTo, true);
	}

	LinkedTo->PrimaryFacing.Set(Facing.Current());

	if (need_to_mark) {
		LinkedTo->Mark(MARK_DOWN);
	} else {
		LinkedTo->IsDown = was_down;
	}
}


/// <summary>
/// Finds the closest free spot to the coordinate specified.
/// This is the jumpjet's flavor of the map query -- the spot it returns is raised to ground
/// level, or to bridge level when the cell lies under a bridge, so that it can be landed on.
/// </summary>
/// <param name="to">The coordinate to search near.</param>
/// <returns>Returns with the free coordinate found. Otherwise, COORD_NONE is
/// returned.</returns>
Coord JumpjetLocomotionClass::Closest_Free_Spot(Coord const & to) const
{
	Coord closest = Map.Closest_Free_Spot(to);
	if (closest != COORD_NONE) {
		closest.Z = Map.Get_Height_GL(closest);
		if (Map[closest].IsUnderBridge && !Map[closest].Is_Overlay_Elevated_Rail()) {
			closest.Z += Map[closest].Bridge_Height_Leptons(closest);
		}
	}
	return(closest);
}


/// <summary>
/// Determines the height the jumpjet should be flying at.
/// This routine keeps the unit clear of whatever it is passing over. It looks ahead to the
/// cell being moved into as well, so that the unit climbs before it arrives rather than
/// after.
/// </summary>
/// <returns>Returns with the height, in leptons, that the terrain below demands.</returns>
int JumpjetLocomotionClass::Desired_Flight_Level(void) const
{
	Coord coord = LinkedTo->PositionCoord;

	int height = Map[coord].Occupier_Height();
	if (Map[coord].IsUnderBridge) {
		height += Map[coord].Bridge_Height_Leptons(coord);
	}

	if (CurrentSpeed > 0) {
		coord = Adjacent_Cell(coord, (FacingType)Facing.Current().As_Dir8());
		int adjacent_height = Map[coord].Occupier_Height();
		if (Map[coord].IsUnderBridge) {
			adjacent_height += Map[coord].Bridge_Height_Leptons(coord);
		}
		if (adjacent_height > height) {
			return(adjacent_height);
		}
		return((height + adjacent_height) / 2);
	}
	return(height);
}


/// <summary>
/// Handles the occupation bits held by the jumpjet.
/// A descending unit reserves the cell it intends to touch down on, and this routine is how
/// that reservation is given up when the object is lifted off the map.
/// </summary>
/// <param name="mark">The marking operation being performed, such as MARK_UP.</param>
void STDMETHODCALLTYPE JumpjetLocomotionClass::Mark_All_Occupation_Bits(int mark)
{
	if (mark == MARK_UP) {
		Coord headto = Head_To_Coord();
		if (headto != COORD_NONE && (CurrentState == GROUNDED || IsLanding)) {
			LinkedTo->Clear_Occupy_Bit(headto);
			IsLanding = false;
		}
	}
}


/// <summary>
/// Fetches the coordinate this jumpjet is heading toward.
/// A unit sitting on the ground has nowhere to be, so its own position stands in for the
/// destination.
/// </summary>
/// <returns>Returns with the coordinate being flown to.</returns>
Coord STDMETHODCALLTYPE JumpjetLocomotionClass::Head_To_Coord(void)
{
	if (CurrentState == GROUNDED) {
		return(LinkedTo->PositionCoord);
	} else {
		return(HeadToCoord);
	}
}

/// <summary>
/// How far, in cells, the nearest hostile structure the owner knows of is from the jumpjet.
/// Hostile means an unallied side's structure; civilian buildings and walls do not count.
/// Looked up every HOSTILE_CHECK_FRAMES frames, with the units spread across those frames.
/// Without [General] JumpjetHoldsNearStructures it is always 1000, so a jumpjet behaves as in the original.
/// </summary>
int JumpjetLocomotionClass::Hostile_Structure_Distance(void)
{
	if (!Rule->JumpjetHoldsNearStructures || LinkedTo == NULL || LinkedTo->House == NULL) {
		return(1000);
	}
	if (Frame - HostileCheckFrame < HOSTILE_CHECK_FRAMES && Frame >= HostileCheckFrame) {
		return(HostileDistance);
	}
	HostileCheckFrame = Frame;

	HouseClass * house = LinkedTo->House;
	bool human = house->Is_Human_Player();
	Cell here = LinkedTo->Center_Coord().As_Cell();
	int best = 1000;

	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || !building->IsActive || building->IsInLimbo || building->Strength <= 0 || building->House == NULL) {
			continue;
		}
		BuildingTypeClass const * type = building->Class;
		if (type->IsWall || type->IsInvisibleInGame || type->IsLaserFence) {
			continue;
		}
		if (house->Is_Ally(building->House) || (building->House->Class != NULL && building->House->Class->IsMultiplayPassive)) {
			continue;
		}

		Cell corner = building->PositionCoord.As_Cell();
		int dx = 0;
		int dy = 0;
		if (here.X < corner.X) {
			dx = corner.X - here.X;
		} else if (here.X >= corner.X + type->Width()) {
			dx = here.X - (corner.X + type->Width() - 1);
		}
		if (here.Y < corner.Y) {
			dy = corner.Y - here.Y;
		} else if (here.Y >= corner.Y + type->Height()) {
			dy = here.Y - (corner.Y + type->Height() - 1);
		}
		int dist = std::max(dx, dy);
		if (dist >= best || dist > HOLD_CELLS) {
			continue;
		}

		// Only what the owner knows is there. The shroud is the local player's, so it stands for a
		// human house only where that house is the one human; a network match counts every structure.
		bool const local_view = Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH;
		if (human ? (local_view && Map.Is_Shrouded(building->Center_Coord())) : !AIVision::Is_Known(building, house)) {
			continue;
		}
		best = dist;
	}

	HostileDistance = best;
	return(best);
}


/// <summary>
/// Should a jumpjet in the air stay there rather than settle? It does while a hostile
/// structure is close.
/// </summary>
bool JumpjetLocomotionClass::Hold_Altitude(void)
{
	if (IonStormClass::Is_Ion_Storm_Active()) {
		return(false);
	}
	return(Hostile_Structure_Distance() <= HOLD_CELLS);
}

HRESULT STDMETHODCALLTYPE JumpjetLocomotionClass::Link_To_Object(void * object)
{
	HRESULT const hr = BASECLASS::Link_To_Object(object);
	if (SUCCEEDED(hr) && LinkedTo != NULL && LinkedTo->TClass != NULL) {
		Facing.Set_ROT(Effective_Turn_Rate());
	}
	return(hr);
}

int JumpjetLocomotionClass::Effective_Turn_Rate(void) const
{
	return(JumpjetConfig::Effective_Turn_Rate(
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetTurnRate : JumpjetConfig::UNSET_INT,
		Rule->JumpjetTurnRate));
}

int JumpjetLocomotionClass::Effective_Speed(void) const
{
	return(JumpjetConfig::Effective_Speed(
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetSpeed : JumpjetConfig::UNSET_INT,
		Rule->JumpjetSpeed));
}

double JumpjetLocomotionClass::Effective_Climb(void) const
{
	return(JumpjetConfig::Effective_Climb(
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetClimb : JumpjetConfig::UNSET_DOUBLE,
		Rule->JumpjetClimb));
}

int JumpjetLocomotionClass::Effective_Cruise_Height(void) const
{
	return(JumpjetConfig::Effective_Cruise_Height(
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetCruiseHeight : JumpjetConfig::UNSET_INT,
		Rule->JumpjetCruiseHeight));
}

double JumpjetLocomotionClass::Effective_Acceleration(void) const
{
	return(JumpjetConfig::Effective_Acceleration(
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetAcceleration : JumpjetConfig::UNSET_DOUBLE,
		Rule->JumpjetAcceleration));
}

double JumpjetLocomotionClass::Effective_Wobbles_Per_Second(void) const
{
	return(JumpjetConfig::Effective_Wobbles_Per_Second(
		Is_No_Wobbles(),
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetWobblesPerSecond : JumpjetConfig::UNSET_DOUBLE,
		Rule->JumpjetWobblesPerSecond));
}

int JumpjetLocomotionClass::Effective_Wobble_Deviation(void) const
{
	return(JumpjetConfig::Effective_Wobble_Deviation(
		Is_No_Wobbles(),
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetWobbleDeviation : JumpjetConfig::UNSET_INT,
		Rule->JumpjetWobbleDeviation));
}

int JumpjetLocomotionClass::Effective_Cloak_Detection_Radius(void) const
{
	return(JumpjetConfig::Effective_Cloak_Detection_Radius(
		(LinkedTo != NULL && LinkedTo->TClass != NULL) ? LinkedTo->TClass->JumpjetCloakDetectionRadius : JumpjetConfig::UNSET_INT,
		Rule->JumpjetCloakDetectionRadius));
}

bool JumpjetLocomotionClass::Is_No_Wobbles(void) const
{
	return(LinkedTo != NULL && LinkedTo->TClass != NULL && LinkedTo->TClass->IsJumpjetNoWobbles);
}
