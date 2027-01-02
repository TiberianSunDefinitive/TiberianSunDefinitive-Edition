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

#include "hover.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "building.h"
#include "builtype.h"
#include "ccrand.h"
#include "cell.h"
#include "crc.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "inline.h"
#include "ion.h"
#include "keepdistance.h"
#include "moverecovery.h"
#include "overtype.h"
#include "harvesterexit.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "vehicledynamics.h"

#include "tube.hh"
#include "voxel.h"

#include <algorithm>


/// <summary>
/// Creates a hover locomotor.
/// The locomotor comes into being grounded and idle. It is of no use until it has been
/// linked to the object that it is to drive.
/// </summary>
HoverLocomotionClass::HoverLocomotionClass(void) :
	DestinationCoord(COORD_NONE),
	HeadToCoord(COORD_NONE),
	Facing(0),
	Height(0),
	Acceleration(0),
	Boost(1),
	Bounciness(0),
	WasShoved(false),
	ShoveAccum(0),
	WasPushed(false),
	CombatHoldUntil(0),
	DriftX_Q8(0),
	DriftY_Q8(0),
	PrevMoveDir16(0),
	HasHoverDyn(false)
{
}


/// <summary>
/// Attaches this locomotor to the object that it will drive.
/// The facing tracker is primed from the object's rate of turn, since the hover drive
/// slews the hull about far more freely than a tracked one would.
/// </summary>
/// <param name="pointer">Pointer to the object this locomotor will drive.</param>
/// <returns>Returns with the result of the attach operation.</returns>
HRESULT STDMETHODCALLTYPE HoverLocomotionClass::Link_To_Object(void *pointer)
{
	HRESULT res = BASECLASS::Link_To_Object(pointer);
	FacingClass face(2 * LinkedTo->TClass->ROT);
	Facing = face;
	return(res);
}


/// <summary>
/// Destroys the hover locomotor.
/// </summary>
HoverLocomotionClass::~HoverLocomotionClass(void)
{
	//nothing
}


/// <summary>
/// Should this object be sitting on the ground rather than floating?
/// Only types flagged RestsOnGround do this, and only while they have no move order and are
/// over land. Over water they keep their cushion, and any move order lifts them again.
/// </summary>
/// <returns>bool; Is the object settling onto the ground?</returns>
bool HoverLocomotionClass::Is_Resting_On_Ground(void)
{
	if (LinkedTo == NULL || LinkedTo->RTTI != RTTI_UNIT || !((UnitClass *)LinkedTo)->Class->IsRestsOnGround) {
		return(false);
	}
	if (Is_Moving() || Frame < CombatHoldUntil) {
		return(false);
	}
	return(Map[LinkedTo->Get_Coord()].Land_Type() != LAND_WATER);
}


/// <summary>
/// Keeps a RestsOnGround unit hovering while it has a target, an attack order, a weapon still
/// reloading or fresh damage, and for COMBAT_HOLD_FRAMES after the last of these. Simulation
/// state only, so it is read the same on every machine.
/// </summary>
void HoverLocomotionClass::Combat_Hold_AI(void)
{
	static int const COMBAT_HOLD_FRAMES = TICKS_PER_SECOND * 5;

	if (LinkedTo == NULL || LinkedTo->RTTI != RTTI_UNIT || !((UnitClass *)LinkedTo)->Class->IsRestsOnGround) {
		return;
	}
	if (LinkedTo->TarCom != NULL || LinkedTo->Get_Mission() == MISSION_ATTACK || LinkedTo->Arm > 0 || LinkedTo->RadarFlashTimer > 0) {
		CombatHoldUntil = Frame + COMBAT_HOLD_FRAMES;
	}
}


/// <summary>
/// Handles the rise and fall of the hover cushion.
/// This routine is called every frame to keep the object floating at its rest height. It
/// adds the gentle bobbing that gives hover units their character, pushes back when the
/// object has sunk too low, and lets an unpowered one sag onto the ground.
/// </summary>
void HoverLocomotionClass::Gravity_AI(void)
{
	Combat_Hold_AI();

	int height = LinkedTo->HeightAGL;
	int clearance = height;
	bool resting = Is_Resting_On_Ground();

	if (LinkedTo->Path[0] != FACING_NONE && LinkedTo->Path[0] != FACING_COUNT) {
		int mheight = Map.Get_Height_GL(LinkedTo->PositionCoord);
		if (Map.Get_Height_GL(Adjacent_Cell(LinkedTo->PositionCoord, LinkedTo->Path[0])) > mheight) {
			clearance -= Rule->HoverHeight;
		}
	}

	height = (int)(height + Bounciness);
	int id = LinkedTo->Fetch_ID();

	double bob_time_span = (id & 1 ? 1.0 : 1.1) * Rule->HoverBob * TICKS_PER_MINUTE;

	double bob_angle = std::sin((double)((Frame + 2 * id) % (int)bob_time_span) * DEG_TO_RAD(360) / bob_time_span);

	if (!resting) {
		height = int(2 * bob_angle + height);
	}
	if (height < 0) {
		Bounciness = 0;
		height = 0;
	}

	bool wasdown = LinkedTo->IsDown;
	LinkedTo->IsDown = false;
	LinkedTo->HeightAGL = height;
	LinkedTo->IsDown = wasdown;

	if (clearance < Rule->HoverHeight && !resting) {
		if (BASECLASS::Is_Powered()) {
			Bounciness += ((double)Rule->HoverHeight + (double)Rule->HoverHeight - (double)clearance) / (double)Rule->HoverHeight * (double)Rule->Gravity;
		}
		if (clearance < Rule->HoverHeight / 4) {
			Bounciness += (double)(Rule->Gravity / 3);
		}
	}
	Bounciness -= Rule->Gravity;
	Bounciness *= Rule->HoverDampen;
}


/// <summary>
/// Fetches the transformation matrix to draw the object with.
/// A powered hover unit rides level regardless of the ground, but one that has settled
/// takes on the slope of the cell beneath it. The key, when one is supplied, is updated so
/// that the render cache can recognize this pose again.
/// </summary>
/// <param name="key">Pointer to the render cache key to update; may be NULL.</param>
/// <returns>Returns with the matrix to render the object with.</returns>
Matrix3D STDMETHODCALLTYPE HoverLocomotionClass::Draw_Matrix(int *key)
{
	if (!Is_Powered() || (Is_Resting_On_Ground() && LinkedTo->HeightAGL <= 0)) {
		int ramp = Map[(Coord const &)(LinkedTo->PositionCoord)].Ramp;
		Matrix3D mtx = Get_Slope_Matrix(ramp);
		if (key != NULL && *key != -1) {
			*key = ramp + (*key << 6);
		}
		/// Classic Dir32 unless a render-only smooth-rotation scope is open (voxel.h).
		mtx.Rotate_Z(VoxelFacing::Apply(LinkedTo, false, LinkedTo->PrimaryFacing.Current(), key));
		return(mtx);
	}
	return(BASECLASS::Draw_Matrix(key));
}


int HoverLocomotionClass::Step_Speed(void) const
{
	return(static_cast<int>(LinkedTo->Current_Speed() * Acceleration));
}


/// <summary>
/// Handles the per frame processing for a hovering object.
/// This is the main driver routine for the locomotor. It steers and accelerates the
/// object, walks it along its path a cell at a time, kicks up a wake when it passes over
/// water, and applies the bob and sag of the hover cushion.
/// </summary>
/// <returns>bool; Is the object still moving?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Process(void)
{
	if (LinkedTo != NULL && LinkedTo->CurrentTube == TUBE_NONE && HeadToCoord != COORD_NONE && Map[HeadToCoord].Has_Tunnel() && LinkedTo->LastPathingCell != HeadToCoord.As_Cell()) {
		HeadToCoord = COORD_NONE;
	}
	if (Is_Moving() && Is_Moving1()) {
		int const speed_before = Step_Speed();
		Motion_AI();
		if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Locomotion.GetInterfacePtr() != this) {
			return(false);
		}
		if (HeadToCoord != COORD_NONE) {

		int height = LinkedTo->Height;
		int speed = Step_Speed();
		int const behind = WasPushed ? speed : std::max(KeepDistance::LEAST_STEP, LinkedTo->Speed_Behind(HeadToCoord, LinkedTo->Path, speed_before, speed));
		if (behind < speed) {
			Acceleration = (behind + 0.5) / LinkedTo->Current_Speed();
			speed = Step_Speed();
		}
		bool const use_hover_dyn = (Rule != NULL && Rule->IsVehicleDynamics && !LinkedTo->IsTethered && !WasPushed);
		Coord base_pos = LinkedTo->PositionCoord;
		if (use_hover_dyn && HasHoverDyn) {
			base_pos.X -= DriftX_Q8 / VehicleDynamics::Q8;
			base_pos.Y -= DriftY_Q8 / VehicleDynamics::Q8;
		}
		DirType direction = Direction(base_pos, HeadToCoord);

		if (speed == 0 && !LinkedTo->Is_Immobilized() && BASECLASS::Is_Powered() && (Rule->HoverMoveWhileTurning ? abs((int)(short)(direction.As_Int() - Facing.Current().As_Int())) <= 0x6000 : Facing.Current().Is_Complete_Turn(direction, 0))) {
			Start();
			speed = Step_Speed();
		}

		if (speed >= Point2D(base_pos).Distance_To(HeadToCoord)) {
			bool const arriving_final = (LinkedTo->StunDuration > 0 || !BASECLASS::Is_Powered()
				|| (LinkedTo->Path[0] == FACING_NONE && DestinationCoord == COORD_NONE)
				|| (DestinationCoord != COORD_NONE && HeadToCoord.As_Cell() == DestinationCoord.As_Cell()));
			if (!use_hover_dyn || arriving_final) {
				DriftX_Q8 = 0;
				DriftY_Q8 = 0;
				if (arriving_final) {
					HasHoverDyn = false;
				}
			}
			Coord snapped = HeadToCoord;
			if (use_hover_dyn && HasHoverDyn) {
				Coord drifted(snapped.X + DriftX_Q8 / VehicleDynamics::Q8, snapped.Y + DriftY_Q8 / VehicleDynamics::Q8, snapped.Z);
				if (drifted.As_Cell() == snapped.As_Cell()) {
					snapped = drifted;
				} else {
					DriftX_Q8 = 0;
					DriftY_Q8 = 0;
				}
			}
			snapped.Z = Map.Get_Height_GL(snapped);
			if (snapped.As_Cell() != LinkedTo->PositionCoord.As_Cell()) {
				LinkedTo->Mark(MARK_UP);
				LinkedTo->PositionCoord = snapped;
				LinkedTo->Height = height;
				CellClass * snapcell = &Map[snapped];
				if (!LinkedTo->IsOnBridge && snapcell->IsUnderBridge && !snapcell->Is_Overlay_Elevated_Rail() && LinkedTo->HeightAGL >= BRIDGE_LEPTON_HEIGHT) {
					LinkedTo->IsOnBridge = true;
				}
				if (LinkedTo->IsOnBridge == true && !snapcell->IsUnderBridge) {
					LinkedTo->IsOnBridge = false;
				}
				LinkedTo->Mark(MARK_DOWN);
			} else {
				bool wasdown = LinkedTo->IsDown;
				LinkedTo->IsDown = false;
				LinkedTo->PositionCoord = snapped;
				LinkedTo->Height = height;
				LinkedTo->IsDown = wasdown;
			}
			if (LinkedTo->Occupies_Cells()) {
				LinkedTo->Clear_Occupy_Bit(HeadToCoord);
			}
			LinkedTo->IsOccupyingCell = true;
			LinkedTo->IsToPathAroundBlockage = false;
			WasPushed = false;
			HeadToCoord = COORD_NONE;

			bool const stunned_or_unpowered = (LinkedTo->StunDuration > 0 || !BASECLASS::Is_Powered());
			if (!stunned_or_unpowered) {
				Start_Of_Move(0);
				if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Locomotion.GetInterfacePtr() != this) {
					return(false);
				}
			}

			if (stunned_or_unpowered || (LinkedTo->Path[0] == FACING_NONE && DestinationCoord == COORD_NONE)) {
				HeadToCoord = COORD_NONE;
				DriftX_Q8 = 0;
				DriftY_Q8 = 0;
				HasHoverDyn = false;
				if (MoveRecovery::Should_Clear_Order_On_Stop(false, stunned_or_unpowered)) {
					Stop();
				} else {
					Acceleration = 0;
					Height = 0;
					LinkedTo->Set_Speed(0);
					if (stunned_or_unpowered) {
						DestinationCoord = COORD_NONE;
						LinkedTo->Path[0] = FACING_NONE;
					}
				}
				speed = 0;
				if (LinkedTo->IsLocked) {
					LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
				}
				LinkedTo->Per_Cell_Process(PCP_END);
				if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling
					|| LinkedTo->Locomotion.GetInterfacePtr() != this) {
					return(false);
				}
			}

			if (!stunned_or_unpowered && DestinationCoord != COORD_NONE) {
				MoveType ok = While_Moving(true);
				if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling
					|| LinkedTo->Locomotion.GetInterfacePtr() != this) {
					return(false);
				}
				if (ok == MOVE_OK && HeadToCoord == COORD_NONE) {
					/*
					**	Perform "per cell" activities.
					*/
					if (LinkedTo->IsLocked) {
						LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
					}
					LinkedTo->Per_Cell_Process(PCP_END);
					if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling
						|| LinkedTo->Locomotion.GetInterfacePtr() != this) {
						return(false);
					}
				}
				if (ok == MOVE_NO) {
					if (LinkedTo->CurrentTube >= TUBE_FIRST) return(false);
					Stop();
					speed = 0;
					if (LinkedTo->IsLocked) {
						LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
					}
				} else if (ok != MOVE_OK) {
					Stop_Driver();
					speed = 0;
					if (LinkedTo->IsLocked) {
						LinkedTo->Set_Occupy_Bit(LinkedTo->PositionCoord);
					}
				}
			}
			height = LinkedTo->Height;
			base_pos = LinkedTo->PositionCoord;
			if (use_hover_dyn && HasHoverDyn) {
				base_pos.X -= DriftX_Q8 / VehicleDynamics::Q8;
				base_pos.Y -= DriftY_Q8 / VehicleDynamics::Q8;
			}
		}

		if (speed > 0 && HeadToCoord != COORD_NONE) {
			Coord coord = LinkedTo->PositionCoord;

			if (LinkedTo->Occupies_Cells() && HeadToCoord != COORD_NONE) {
				LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
				LinkedTo->IsOccupyingCell = false;
				LinkedTo->IsToPathAroundBlockage = false;
			}

			/*
			**	Travel straight at the next cell even while the body is still swinging round, so
			**	the object slides through the turn and cannot drift off its path.
			*/
			DirType travel = Facing.Current();
			if (Rule->HoverMoveWhileTurning && HeadToCoord != COORD_NONE) {
				travel = Direction(use_hover_dyn ? base_pos : LinkedTo->Center_Coord(), HeadToCoord);
			}
			Coord const old_coord = coord;
			if (use_hover_dyn) {
				Coord const next_base = Move_Coord(base_pos, travel, speed);
				uint16_t const move_dir16 = static_cast<uint16_t>(travel.As_Int() & 0xFFFF);
				int const dist_to_dest = (DestinationCoord != COORD_NONE)
					? Point2D(next_base).Distance_To(Point2D(DestinationCoord))
					: Point2D(next_base).Distance_To(Point2D(HeadToCoord));
				int const wind_dir8 = IonStormClass::Weather_Is_Active() ? IonStormClass::Sim_Wind_Direction() : 0;
				int const wind_spd = IonStormClass::Weather_Is_Active() ? IonStormClass::Sim_Wind_Speed() : 0;
				bool const suppress_drift = LinkedTo->IsOnBridge
					|| Map[next_base].IsUnderBridge
					|| (LinkedTo->CurrentTube >= TUBE_FIRST);
				int dx_drift = 0;
				int dy_drift = 0;
				VehicleDynamics::Step_Hover_Drift_Q8(
					move_dir16,
					PrevMoveDir16,
					HasHoverDyn,
					speed,
					dist_to_dest,
					BASECLASS::Is_Powered() != 0,
					Map[next_base].Ramp,
					wind_dir8,
					wind_spd,
					suppress_drift,
					DriftX_Q8,
					DriftY_Q8,
					dx_drift,
					dy_drift);
				PrevMoveDir16 = move_dir16;
				HasHoverDyn = true;

				Coord cand(next_base.X + DriftX_Q8 / VehicleDynamics::Q8, next_base.Y + DriftY_Q8 / VehicleDynamics::Q8, next_base.Z);
				Cell const cand_cell = cand.As_Cell();
				Cell const old_cell = old_coord.As_Cell();
				Cell const head_cell = HeadToCoord.As_Cell();
				if (Map.In_Radar(cand_cell) && (cand_cell == old_cell || cand_cell == head_cell)) {
					coord = cand;
				} else {
					DriftX_Q8 = 0;
					DriftY_Q8 = 0;
					coord = next_base;
				}
			} else {
				coord = Move_Coord(coord, travel, speed);
			}
			if (coord.As_Cell() != LinkedTo->Get_Coord().As_Cell()) {
				LinkedTo->Mark(MARK_UP);
				LinkedTo->PositionCoord = coord;
				LinkedTo->Height = height;
				CellClass * cellptr = &Map[coord];
				if (!LinkedTo->IsOnBridge && cellptr->IsUnderBridge && !cellptr->Is_Overlay_Elevated_Rail() && LinkedTo->HeightAGL >= BRIDGE_LEPTON_HEIGHT) {
					LinkedTo->IsOnBridge = true;
				}
				if (LinkedTo->IsOnBridge == true && !cellptr->IsUnderBridge) {
					LinkedTo->IsOnBridge = false;
				}
				LinkedTo->Mark(MARK_DOWN);
			} else {
				bool wasdown = LinkedTo->IsDown;
				LinkedTo->IsDown = false;
				LinkedTo->PositionCoord = coord;
				LinkedTo->Height = height;
				LinkedTo->IsDown = wasdown;
			}
		}

		}

		if (Rule->PreserveGlideOnFire && LinkedTo != NULL && LinkedTo->IsFiring) {
			Fire();
		}
	}

	if (Is_Moving_Now() && (Frame % 10) == 0) {
		if (!LinkedTo->IsOnBridge && LinkedTo->Get_Cell_Ptr()->Land_Type() == LAND_WATER) {
			if (Rule->Wake != NULL) {
				new AnimClass(Rule->Wake, LinkedTo->Get_Coord());
			}
		}
	}

	Gravity_AI();

	if (Rule != NULL && Rule->IsVehicleDynamics && LinkedTo != NULL && LinkedTo->IsActive
		&& !BASECLASS::Is_Powered() && LinkedTo->HeightAGL > 0 && !LinkedTo->IsOnBridge) {
		int const ramp = Map[LinkedTo->PositionCoord].Ramp;
		if (ramp != 0) {
			int dx_drift = 0;
			int dy_drift = 0;
			VehicleDynamics::Step_Hover_Drift_Q8(
				PrevMoveDir16, PrevMoveDir16, HasHoverDyn, 0, 512, false, ramp, 0, 0, false,
				DriftX_Q8, DriftY_Q8, dx_drift, dy_drift);
			HasHoverDyn = true;
			if (dx_drift != 0 || dy_drift != 0) {
				Coord cand(LinkedTo->PositionCoord.X + dx_drift, LinkedTo->PositionCoord.Y + dy_drift, LinkedTo->PositionCoord.Z);
				if (cand.As_Cell() == LinkedTo->PositionCoord.As_Cell()) {
					bool const wasdown = LinkedTo->IsDown;
					LinkedTo->IsDown = false;
					LinkedTo->PositionCoord = cand;
					LinkedTo->IsDown = wasdown;
				}
			}
		}
	}

	if (WasShoved) {
		if (Is_Powered()) {
			DirType dir = LinkedTo->PrimaryFacing.Current();
			LinkedTo->PrimaryFacing.Set(dir + Dir256(ShoveAccum));
			int delta = abs(ShoveAccum);
			if (delta >= 1) {
				delta = 1;
			}
			if (ShoveAccum < 0) {
				ShoveAccum += delta;
			} else {
				ShoveAccum -= delta;
			}
			if (ShoveAccum == 0) {
				WasShoved = false;
			}
		} else {
			WasShoved = false;
		}
		if (!WasShoved) {
			Map[LinkedTo->Get_Coord()].Trigger_Veins();
			if (Map[LinkedTo->Get_Coord()].Land_Type() == LAND_WATER) {
				if (LinkedTo->Get_Coord().Z < Map.Get_Height_GL(LinkedTo->Get_Coord()) + LEVEL_LEPTON_H) {
					LinkedTo->Fall_From_Height();
				}
			}
		}
	}

	return(Is_Moving());
}


/// <summary>
/// Does the object have a move order outstanding?
/// </summary>
/// <returns>bool; Is the object either headed somewhere or bound for a destination?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Is_Moving(void)
{
	return(DestinationCoord != COORD_NONE || HeadToCoord != COORD_NONE);
}


/// <summary>
/// Is the object actually under way?
/// An object that has been given a move order but has not yet lifted onto its cushion is
/// moving, but it is not moving now.
/// </summary>
/// <returns>bool; Is the object traveling at this moment?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Is_Moving_Now(void)
{
	return(Is_Moving() && Height != 0.0);
}


/// <summary>
/// Fetches the final destination of the hovering object.
/// </summary>
/// <returns>Returns with the destination coordinate, or COORD_NONE if the object has no
/// move order outstanding.</returns>
Coord STDMETHODCALLTYPE HoverLocomotionClass::Destination(void)
{
	if (DestinationCoord != COORD_NONE) {
		return(DestinationCoord);
	}
	return(COORD_NONE);
}


/// <summary>
/// Fetches the spot the object is immediately headed for.
/// </summary>
/// <returns>Returns with the intermediate destination, or with the object's current
/// position if it is not headed anywhere.</returns>
Coord STDMETHODCALLTYPE HoverLocomotionClass::Head_To_Coord(void)
{
	if (HeadToCoord != COORD_NONE) {
		return(HeadToCoord);
	}
	return(LinkedTo->PositionCoord);
}


/// <summary>
/// Assigns a new destination to the hovering object.
/// This is the entry point the owning object uses to hand a move order to the locomotor.
/// The destination is dropped onto the terrain -- or onto the bridge deck above it -- and
/// the drive is started if the object is not already under way.
/// </summary>
/// <param name="to">The coordinate to move to.</param>
void STDMETHODCALLTYPE HoverLocomotionClass::Move_To(Coord to)
{
	if (LinkedTo != NULL && LinkedTo->StunDuration > 0) {
		if (to == COORD_NONE) {
			DestinationCoord = COORD_NONE;
		}
		return;
	}

	DestinationCoord = to;
	if (BASECLASS::Is_Powered() && Is_Ion_Sensitive() && IonStormClass::Is_Ion_Storm_Active()) {
		Power_Off();
	}
	if (to != COORD_NONE) {
		DestinationCoord.Z = Map.Get_Height_GL(DestinationCoord);

		if (Map[to].IsUnderBridge && !Map[to].Is_Overlay_Elevated_Rail()) {
			DestinationCoord.Z += BRIDGE_LEPTON_HEIGHT;
		}
	}

	if (to != COORD_NONE && BASECLASS::Is_Powered()) {
		if (LinkedTo == NULL || LinkedTo->Locomotion.GetInterfacePtr() != this) {
			HeadToCoord = COORD_NONE;
			if (LinkedTo != NULL) {
				LinkedTo->Path[0] = FACING_NONE;
			}
			return;
		}
		if (!Is_Moving_Now()) {
			LinkedTo->Set_Speed(1.0);
			Start_Of_Move(0);
			if (LinkedTo != NULL && LinkedTo->Locomotion.GetInterfacePtr() == this) {
				While_Moving(true);
			}
		} else if (HeadToCoord == COORD_NONE) {
			Start();
		}
	}
}


/***********************************************************************************************
 * DriveClass::While_Moving -- Processes unit movement.                                        *
 *                                                                                             *
 *    This routine is used to process movement for the units as they move.                     *
 *    It is called many times for each cell's worth of movement.   This                        *
 *    routine only applies after the next cell HeadTo has been determined.                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  true/false; Should this routine be called again?                                   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/02/1992 JLB : Created.                                                                 *
 *   04/15/1994 JLB : Converted to member function.                                            *
 *=============================================================================================*/
MoveType HoverLocomotionClass::While_Moving(bool first_pass)
{
	assert(LinkedTo->IsActive);

	/*
	**	See if "per cell" processing is necessary.
	*/
	if (HeadToCoord != COORD_NONE) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
		HeadToCoord = COORD_NONE;
	}

	/*
	**	Perform quick legality checks.
	*/
	if (!Is_Moving() || DestinationCoord == COORD_NONE) {
		return(MOVE_OK);
	}

	FacingType		nextface;		// Next facing queued in path.
	nextface = LinkedTo->Path[0];

	if (nextface == FACING_COUNT) {
		TubeType tubenum = (TubeType)Map[LinkedTo->Get_Coord()].Tube;
		if (tubenum >= TUBE_FIRST && tubenum < Tubes.Count()) {
			if (!Map[LinkedTo->Get_Coord()].Can_Enter_Tunnel(LinkedTo)) {
				HeadToCoord = COORD_NONE;
				Stop_Driver();
				LinkedTo->Handle_Tunnel_Entry_Block(DestinationCoord);
				return(MOVE_TEMP);
			}
			LinkedTo->Mark(MARK_UP);
			LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
			TubeClass * tube = Tubes[tubenum];
			Cell exit = tube->Exit;
			HeadToCoord = exit.As_Coord();
			LinkedTo->Advance_Path(1);
			LinkedTo->LastPathingCell = HeadToCoord.As_Cell();
			LinkedTo->CurrentTube = tubenum;
			LinkedTo->CurrentTubeDir = FACING_FIRST;
			LinkedTo->LastTubeCoord = Map[Adjacent_Cell((Cell)tube->Enter, tube->Dirs[0])].Cell_Coord() - Coord((Cell)tube->Enter) + LinkedTo->PositionCoord;
			int height = LinkedTo->Height;
			int current_height = Map.Get_Height_GL(LinkedTo->PositionCoord);
			int count = tube->Count;
			exit = tube->Exit;
			LinkedTo->LastTubeCoord.Z = height + (Map.Get_Height_GL(exit) - current_height) / count;
		} else if (LinkedTo->Cliff_Leap_From_Here(DestinationCoord)) {
			HeadToCoord = COORD_NONE;
			if (LinkedTo->Locomotion.GetInterfacePtr() == this) {
				Stop_Driver();
				return(MOVE_TEMP);
			}
			return(MOVE_OK);
		} else {
			LinkedTo->Path[0] = FACING_NONE;
			HeadToCoord = COORD_NONE;
			if (LinkedTo->RouteQueue.Count() > 0) {
				Stop_Driver();
				LinkedTo->Advance_Or_Clear_Destination();
			} else {
				Stop();
				LinkedTo->Assign_Destination(NULL);
			}
		}
		return(MOVE_NO);
	}

	if (nextface != FACING_NONE) {
		HeadToCoord = Adjacent_Cell(LinkedTo->PositionCell, nextface).As_Coord();
		HeadToCoord.Z = Map.Get_Height_GL(HeadToCoord);
		CellClass const & head_cell = Map[HeadToCoord];
		if (!head_cell.Is_Overlay_Elevated_Rail() && LinkedTo->PositionCoord.Z >= HeadToCoord.Z + 2 * LEVEL_LEPTON_H + LEVEL_LEPTON_H) {
			HeadToCoord.Z += BRIDGE_LEPTON_HEIGHT;
		}

		/*
		**	Check for crate goodie finder here.
		*/
		if (!Map[HeadToCoord].Goodie_Check(LinkedTo) && !LinkedTo->IsInLimbo) {
			if (LinkedTo->IsActive && !LinkedTo->IsFalling) {
				LinkedTo->Path[0] = FACING_NONE;
				HeadToCoord = COORD_NONE;
				Stop();
			}
			return(MOVE_NO);
		}

		if (!LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) return(MOVE_NO);

		CellClass const & next_adj = Map[Adjacent_Cell(LinkedTo->PositionCoord, nextface)];
		if (LinkedTo->IsOnBridge != (int)(next_adj.IsUnderBridge && !next_adj.Is_Overlay_Elevated_Rail())) {
			LinkedTo->IsPlanningToLook = true;
		}

		Cell c = HeadToCoord;
		if (LinkedTo->Is_Tunnel_Shut(Map[c])) {
			HeadToCoord = COORD_NONE;
			Stop_Driver();
			LinkedTo->Handle_Tunnel_Entry_Block(DestinationCoord);
			return(MOVE_TEMP);
		}
		MoveType ok = LinkedTo->Can_Enter_Cell(&Map[c], nextface, LinkedTo->Get_Cell_Height());

		switch (ok) {
		case MOVE_CLOAK:
		case MOVE_NO:
			Map[HeadToCoord].Shimmer();
			if (first_pass) {
				Stop_Driver();
				LinkedTo->PathDelay = 0;
				LinkedTo->Path[0] = FACING_NONE;
				Start_Of_Move(0);
				ok = While_Moving(false);
			}
			if (ok != MOVE_OK) {
				HeadToCoord = COORD_NONE;
				Stop_Driver();
			}
			return(ok);

		case MOVE_CLOSED_GATE:
			HeadToCoord = COORD_NONE;
			Map.Try_Open_Gate(LinkedTo, c);
			Stop_Driver();
			return(ok);

		case MOVE_TEMP:
			if (first_pass) {
				Stop_Driver();
				LinkedTo->PathDelay = 0;
				LinkedTo->Path[0] = FACING_NONE;
				Start_Of_Move(0);
				ok = While_Moving(false);
			} else {
				if (LinkedTo->Center_Coord().Distance_To(DestinationCoord) < Rule->CloseEnoughDistance && abs(DestinationCoord.Z - LinkedTo->PositionCoord.Z) < 2 * LEVEL_LEPTON_H && Map[LinkedTo->Get_Coord()].Land_Type() != LAND_TUNNEL) {
					if (LinkedTo->RouteQueue.Count() > 0) {
						Stop_Driver();
						LinkedTo->Advance_Or_Clear_Destination();
					} else {
						Stop_Moving();
						LinkedTo->Assign_Destination(NULL);
						if (LinkedTo != NULL && LinkedTo->IsActive && !LinkedTo->IsInLimbo && LinkedTo->IsTethered) {
							LinkedTo->Per_Cell_Process(PCP_END);
						}
					}
					return(MOVE_NO);
				}
				bool bridge;
				if (!Map[HeadToCoord].IsUnderBridge || Map[HeadToCoord].Is_Overlay_Elevated_Rail() || abs(LinkedTo->PositionCoord.Z / LEVEL_LEPTON_H - Map[HeadToCoord].Height) <= 2) {
					bridge = false;
				} else {
					bridge = true;
				}
				if (!(LinkedTo->Is_Harvester() && LinkedTo->Request_Priority_Yield_At(c, bridge))) {
					Map[HeadToCoord].Incoming(COORD_NONE, true, true, bridge);
				}
				HeadToCoord = COORD_NONE;
				Stop_Driver();
				return(ok);
			}
			break;

		case MOVE_OK:
			LinkedTo->Per_Cell_Process(PCP_END);
			if (LinkedTo == NULL || HarvesterExit::Should_Abort_Hover_Step_After_PCP(LinkedTo->IsActive, LinkedTo->IsInLimbo, LinkedTo->IsFalling, HeadToCoord == COORD_NONE)) return(MOVE_NO);
			if (LinkedTo->IsLocked) {
				LinkedTo->Set_Occupy_Bit(HeadToCoord);
			}
			LinkedTo->Advance_Path(1);
			LinkedTo->LastPathingCell = HeadToCoord.As_Cell();
			return(ok);

		case MOVE_FRIENDLY_DESTROYABLE:
		case MOVE_DESTROYABLE:
			HeadToCoord = COORD_NONE;
			if (first_pass) {
				Stop_Driver();
				LinkedTo->PathDelay = 0;
				LinkedTo->Path[0] = FACING_NONE;
				Start_Of_Move(0);
				ok = While_Moving(false);
				return(ok);
			}
			if (Map[c].Cell_Object() != NULL) {
				if (!LinkedTo->House->Is_Ally(Map[c].Cell_Object())) {
					LinkedTo->Override_Mission(MISSION_ATTACK, Map[c].Cell_Object(), NULL);
				}
			} else {
				if (Map[c].Overlay != OVERLAY_NONE && OverlayTypes[Map[c].Overlay]->IsWall) {
					LinkedTo->Override_Mission(MISSION_ATTACK, &Map[c], NULL);
				}
			}
			return(ok);

		case MOVE_MOVING_BLOCK:
			HeadToCoord = COORD_NONE;
			Stop_Driver();
			if (!LinkedTo->IsToPathAroundBlockage) {
				LinkedTo->IsToPathAroundBlockage = true;
				LinkedTo->BlockagePathDelay = Rule->BlockagePathDelay;
			}
			if (LinkedTo->PathDelay == 0) {
				LinkedTo->Path[0] = FACING_NONE;
			}
			bool blocked = LinkedTo->IsToPathAroundBlockage && LinkedTo->BlockagePathDelay == 0;
			Start_Of_Move((blocked != 0) + 1);
			return(ok);
		}
		return(ok);
	}

	Start_Of_Move(0);
	return(MOVE_OK);
}


/***********************************************************************************************
 * HoverLocomotionClass::Fire -- Handles momentum and glide preservation when firing.         *
 *                                                                                             *
 *    Hover MLRS glide preservation (PreserveGlideOnFire):                                     *
 *    Check Rule->PreserveGlideOnFire. If true, do NOT immediately cancel the vehicle's        *
 *    momentum velocity to 0 when firing. Instead, apply aerodynamic damping (0.92f per tick), *
 *    allowing the Hover MLRS to smoothly glide while launching missiles.                      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *=============================================================================================*/
void HoverLocomotionClass::Fire(void)
{
	/*
	**	Glide damping only ever touches the throttle (Acceleration). The unit's cruise speed
	**	fraction (Speed) must never be scaled here: it is only restored when a new move starts,
	**	so damping it left the vehicle crawling after every volley. The damping is also floored
	**	so the glide ends in a real stop instead of decaying forever.
	*/
	if (Rule->PreserveGlideOnFire) {
		Acceleration *= 0.92;
		if (Acceleration < 0.05) {
			Acceleration = 0;
		}
	} else {
		Acceleration = 0;
		Height = 0;
		if (LinkedTo != NULL) {
			LinkedTo->Set_Speed(0);
		}
	}
}


/***********************************************************************************************
 * HoverLocomotionClass::Can_Fire -- Checks if the hover locomotor permits firing.             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  FIRE_OK if allowed.                                                                *
 *=============================================================================================*/
FireErrorType STDMETHODCALLTYPE HoverLocomotionClass::Can_Fire(void)
{
	/*
	**	This is a pure query and is polled constantly while targeting; it must not change
	**	the vehicle's motion.
	*/
	return(FIRE_OK);
}


/// <summary>
/// Brings the hovering object to a complete stop.
/// The destination is thrown away and the drive is cut, so the object settles where it
/// stands rather than coasting on to finish the move.
/// </summary>
void HoverLocomotionClass::Stop(void)
{
	LinkedTo->Assign_Destination(NULL);
	Acceleration = 0;
	Height = 0;
	DriftX_Q8 = 0;
	DriftY_Q8 = 0;
	HasHoverDyn = false;
	LinkedTo->Set_Speed(0);
}


/***********************************************************************************************
 * DriveClass::Stop_Driver -- Handles removing occupation bits when driving stops.             *
 *                                                                                             *
 *    This routine will remove the "reservation" flag (if present) when the vehicle is         *
 *    required to stop movement.                                                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Was the vehicle stopped?                                                     *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/22/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void HoverLocomotionClass::Stop_Driver(void)
{
	Acceleration = 0;
	Height = 0;
	DriftX_Q8 = 0;
	DriftY_Q8 = 0;
	HasHoverDyn = false;
	LinkedTo->Set_Speed(0);
	if (HeadToCoord != COORD_NONE) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
		HeadToCoord = COORD_NONE;
	}
}


/// <summary>
/// Handles the steering and the throttle for a hovering object.
/// This routine is called from the locomotor's main process. It swings the drive around
/// toward the next stop, eases the throttle up to cruising speed or back off as the
/// destination nears, and points the body toward the cell after next so that the object
/// leans into its turns.
/// </summary>
void HoverLocomotionClass::Motion_AI(void)
{
	if (Is_Moving() && HeadToCoord != COORD_NONE) {
		DirType newdir = DirType().Direction(LinkedTo->Center_Coord(), HeadToCoord);
		if (!WasPushed) {
			Facing.Set_Desired(newdir);
		} else {
			Facing.Set(newdir);
		}

		/*
		**	Move-while-turning: the throttle is scaled by how far the body still has to swing
		**	toward the next cell rather than being cut to nothing until it lines up. Within 45
		**	degrees it runs at full throttle, easing to 30% by 135 degrees, and only a near
		**	reversal makes it pivot on the spot. The travel vector (see Process) always points at
		**	the next cell, so the unit still lands in cells exactly as before. Without
		**	HoverMoveWhileTurning the original rule holds: no throttle until within 45 degrees.
		*/
		int turn_error = abs((int)(short)(newdir.As_Int() - Facing.Current().As_Int()));
		double turn_scale = 1.0;
		if (turn_error > 0x6000) {
			turn_scale = 0.0;
		} else if (turn_error > 0x2000) {
			turn_scale = 1.0 - 0.7 * (double)(turn_error - 0x2000) / (double)(0x6000 - 0x2000);
		}

		bool const lined_up = Rule->HoverMoveWhileTurning ? turn_scale > 0.0 : Facing.Current().Is_Complete_Turn(newdir, DIR_STEP_8 << 8);
		if (Is_Powered() && lined_up || WasPushed) {
			if ((DestinationCoord == COORD_NONE && LinkedTo->Center_Coord().Distance_To(HeadToCoord) < CELL_LEPTON) ||
				 DestinationCoord != COORD_NONE && LinkedTo->Center_Coord().Distance_To(DestinationCoord) < CELL_LEPTON) {

				Height = 0.5;
			} else {
				Height = 1;
				if (WasPushed) {
					Acceleration = 1;
				}
			}
			if (!WasPushed && Rule->HoverMoveWhileTurning) {
				Height *= turn_scale;
			}
		} else {
			Height = 0;
		}

		if (Height > 0) {
			Boost = 1;
			if (LinkedTo->Path[0] != FACING_NONE && LinkedTo->Path[0] == LinkedTo->Path[1]) {
				Boost = Rule->HoverBoost;
			}
		}

		double accel = std::min(1.0, Boost * Height);

		if (accel > Acceleration) {
			Acceleration += 1.0 / (Rule->HoverAcceleration * TICKS_PER_MINUTE);
			Acceleration = std::min(Acceleration, accel);
		}

		if (accel < Acceleration) {
			Acceleration -= 1.0 / (Rule->HoverBrake * TICKS_PER_MINUTE);
			Acceleration = std::max(Acceleration, 0.0);
		}

		if (Height > 0 && !WasPushed) {
			Coord coord = HeadToCoord;
			if (LinkedTo->Path[0] != FACING_NONE && LinkedTo->Path[0] != FACING_COUNT) {
				coord = Adjacent_Cell(coord, LinkedTo->Path[0]);
			}
			DirType dir = Direction(LinkedTo->Center_Coord(), coord);
			LinkedTo->PrimaryFacing.Set_Desired(dir);
		}
		return;
	}

	if (Is_Moving() && HeadToCoord == COORD_NONE && LinkedTo->StunDuration <= 0 && BASECLASS::Is_Powered()) {
		LinkedTo->Set_Speed(1);
		Start_Of_Move(0);
		if (LinkedTo != NULL && LinkedTo->Locomotion.GetInterfacePtr() == this) {
			While_Moving(true);
		}
	}
}


/// <summary>
/// Cancels the current move order.
/// The object will still coast into the spot it has already reserved, but it will not
/// carry on toward its former destination once it arrives.
/// </summary>
void STDMETHODCALLTYPE HoverLocomotionClass::Stop_Moving(void)
{
	if (DestinationCoord != HeadToCoord) {
		DestinationCoord = COORD_NONE;
		LinkedTo->Path[0] = FACING_NONE;
	}
}


/// <summary>
/// Turns the hovering object to face the direction specified.
/// The turn is a request rather than a snap. The object will swing around toward the
/// direction given over the following game frames.
/// </summary>
/// <param name="coord">The direction the object should come to face.</param>
void HoverLocomotionClass::Do_Turn(DirType coord)
{
	assert(LinkedTo->IsActive);

	DirType dir = coord;

	LinkedTo->PrimaryFacing.Set_Desired(dir);
}


/// <summary>
/// Is the object under a move order?
/// </summary>
/// <returns>bool; Does the object have somewhere it is trying to get to?</returns>
bool HoverLocomotionClass::Is_Moving1(void)
{
	if (Is_Moving()) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Trims the movement path short when the objective is already close enough.
/// A path plotted toward another unit, or toward something that has since come within
/// weapon range, is cut back so that the object stops instead of chasing pointlessly.
/// </summary>
/// <returns>bool; Was the path shortened?</returns>
bool HoverLocomotionClass::Reduce_Path_Length(void)
{
	if (Is_Moving()) {

		/*
		**	Reduce the path length if the target is a unit and the
		**	range to the unit is less than the precalculated path steps.
		*/
		if (LinkedTo->Path[0] != FACING_NONE) {
			int dist;

			if (dynamic_cast<UnitClass *>(LinkedTo->NavCom) || dynamic_cast<InfantryClass *>(LinkedTo->NavCom)) {
				dist = Lepton_To_Cell((LEPTON)LinkedTo->Distance(DestinationCoord));

				if (dist < ARRAY_SIZE(LinkedTo->Path)) {
					LinkedTo->Path[dist] = FACING_NONE;
					return(true);
				}
			}

			// A vehicle firing from its route keeps the route; the cut serves an attack approach.
			if (LinkedTo->TarCom != NULL && LinkedTo->In_Range(LinkedTo->TarCom) && !LinkedTo->Fires_On_Route()) {
				LinkedTo->Path[0] = FACING_NONE;
				return(true);
			}
		}
	}
	return(false);
}


/***********************************************************************************************
 * DriveClass::Start_Of_Move -- Tries to get a unit to advance toward cell.                    *
 *                                                                                             *
 *    This will try to start a unit advancing toward the cell it is                            *
 *    facing. It will check for and handle legality and reserving of the                       *
 *    necessary cell.                                                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  true/false; Should this routine be called again because                            *
 *                      initial start operation is temporarily delayed?                        *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/02/1992 JLB : Created.                                                                 *
 *   10/18/1993 JLB : This should be called repeatedly until HeadTo is not NULL.               *
 *   03/16/1994 JLB : Revamped for track logic.                                                *
 *   04/15/1994 JLB : Converted to member function.                                            *
 *   06/19/1995 JLB : Fixed so that it won't fire on ground unnecessarily.                     *
 *   07/13/1995 JLB : Handles bumping into cloaked objects.                                    *
 *   09/22/1995 JLB : Breaks out of hopeless hunt mode.                                        *
 *   07/10/1996 JLB : Sets scan limit if necessary.                                            *
 *=============================================================================================*/
void HoverLocomotionClass::Start_Of_Move(int num)
{
	assert(LinkedTo->IsActive);

	FacingType		facing;				// Direction movement will commence.
	Cell			destcell;			// Cell of destination.
	Coord			dest;				// Destination coordinate.

	LinkedTo->Look_For_A_Way_Past(DestinationCoord);
	if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Locomotion.GetInterfacePtr() != this) {
		return;
	}
	Reduce_Path_Length();

	facing = LinkedTo->Path[0];

	if (DestinationCoord != COORD_NONE) {
		if (LinkedTo->PositionCell == DestinationCoord.As_Cell() && abs(LinkedTo->Destination_Coord().Z - DestinationCoord.Z) < 2 * LEVEL_LEPTON_H) {
			Stop_Moving();
			LinkedTo->Advance_Or_Clear_Destination();
			return;
		}
	}

	if (facing == FACING_COUNT && Map[LinkedTo->Get_Cell()].Tube == TUBE_NONE) {
		if (LinkedTo->Cliff_Leap_From_Here(DestinationCoord)) {
			if (LinkedTo->Locomotion.GetInterfacePtr() != this) {
				Stop_Driver();
			}
			return;
		}
		LinkedTo->Path[0] = FACING_NONE;
		facing = FACING_NONE;
	}

	/*
	**	If the path is invalid at this point, then generate one. If
	**	generating a new path fails, then abort NavCom.
	*/
	if (facing == FACING_NONE) {
		if (DestinationCoord == COORD_NONE) {
			return;
		}

		if (LinkedTo->Cliff_Leap_From_Here(DestinationCoord)) {
			if (LinkedTo->Locomotion.GetInterfacePtr() != this) {
				Stop_Driver();
			}
			return;
		}

		if (LinkedTo->PositionCell == DestinationCoord.As_Cell() && abs(LinkedTo->Destination_Coord().Z - DestinationCoord.Z) <= 2 * LEVEL_LEPTON_H) {
			return;
		}

		/*
		**	If after a path search, there is still no valid path, then set the
		**	NavCom to null and let the script take care of assigning a new
		**	navigation target.
		*/
		if (LinkedTo->PathDelay != 0) {
			LinkedTo->Set_Speed(0);
			return;
		}

		Coord const attempt_dest = DestinationCoord;
		AbstractClass * const attempt_nav = LinkedTo->NavCom;

		if (!LinkedTo->Basic_Path(attempt_dest.As_Cell(), 0, num)) {
			if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Locomotion.GetInterfacePtr() != this) {
				return;
			}
			LinkedTo->PathDelay = Rule->PathDelay * TICKS_PER_MINUTE;

			if (MoveRecovery::Was_Rerouted_On_Path_Failure(
				LinkedTo->NavCom != NULL,
				DestinationCoord != COORD_NONE,
				LinkedTo->NavCom != attempt_nav || DestinationCoord != attempt_dest)) {
				Stop_Driver();
				return;
			}

			if (!LinkedTo->Is_In_Same_Zone(attempt_dest)) {
				if (LinkedTo->NavCom != NULL) {
					LinkedTo->Assign_Destination(NULL);
				}
				Stop_Moving();
				return;
			}

			MoveRecovery::RetryAction const action = MoveRecovery::Decide_Retry_Action(
				LinkedTo->TryTryAgain,
				LinkedTo->Distance(attempt_dest) < Rule->CloseEnoughDistance,
				LinkedTo->Allows_Close_Enough_Stop(),
				LinkedTo->IsTethered);

			if (action == MoveRecovery::RetryAction::RetryLater) {
				LinkedTo->TryTryAgain--;
				// Keep DestinationCoord intact so Hover waits out PathDelay and retries automatically.
				Stop_Driver();
				return;
			}

			if (action == MoveRecovery::RetryAction::CloseEnough) {
				if (LinkedTo->NavCom != NULL && LinkedTo->Advance_Or_Clear_Destination()) {
					if (!LinkedTo->IsActive) return;
					Stop_Driver();
					return;
				}
				if (!LinkedTo->IsActive) return;
			} else {
				if (LinkedTo->NavCom != NULL) {
					LinkedTo->Assign_Destination(NULL);
				}
				if (!LinkedTo->IsActive) return;
				if (LinkedTo->IsNewNavCom) Sound_Effect(Rule->ScoldSound);
				LinkedTo->IsNewNavCom = false;
			}

			if (!Is_Moving() && LinkedTo->TarCom != NULL && !LinkedTo->In_Range(LinkedTo->TarCom)) {
				LinkedTo->IsScanLimited = true;
				if (LinkedTo->Team != NULL) LinkedTo->Team->Scan_Limit();
				LinkedTo->Assign_Target(NULL);
			}

			if (HeadToCoord != COORD_NONE) {
				LinkedTo->Clear_Occupy_Bit(HeadToCoord);
				HeadToCoord = COORD_NONE;
			}
			Stop_Moving();
			return;
		}

		LinkedTo->PathDelay = Rule->PathDelay * TICKS_PER_MINUTE;

		if (LinkedTo->Path[0] == FACING_NONE) {
			if (LinkedTo->RouteQueue.Count() > 0) {
				Stop_Driver();
				LinkedTo->Advance_Or_Clear_Destination();
			} else {
				Stop_Moving();
				LinkedTo->Assign_Destination(NULL);
			}
			return;
		}

		if (LinkedTo->Path[0] == FACING_COUNT) {
			return;
		}

		/*
		**	If a basic path could be found, but the immediate move destination is
		**	blocked by a friendly temporary blockage, then cause that blockage
		**	to scatter.
		*/
		Cell cell = Adjacent_Cell(LinkedTo->Center_Coord().As_Cell(), LinkedTo->Path[0]);
		if (Map.In_Local_Radar(cell, true)) {
			MoveType ok = LinkedTo->Can_Enter_Cell(&Map[cell], LinkedTo->Path[0], LinkedTo->Get_Cell_Height());
			if (ok == MOVE_TEMP) {
				CellClass * cellptr = &Map[cell];
				bool const elev_rail = cellptr->Is_Overlay_Elevated_Rail();
				ObjectClass * blockage = cellptr->Cell_Techno(Point2D(0, 0), !elev_rail && LinkedTo->PositionCoord.Z > Map.Get_Height_GL(cell) + 3 * LEVEL_LEPTON_H);
				if (blockage && LinkedTo->House->Is_Ally(blockage)) {

					/*
					**	If the target can be told to get out of the way, only bother
					**	to do so if we aren't very close to the target and this
					**	object can just say "good enough" and stop here.
					*/
					if (LinkedTo->Center_Coord().Distance_To(DestinationCoord) < Rule->CloseEnoughDistance && !LinkedTo->In_Radio_Contact() &&
						abs(DestinationCoord.Z - LinkedTo->PositionCoord.Z) < 2 * LEVEL_LEPTON_H && Map[LinkedTo->Get_Coord()].Land_Type() != LAND_TUNNEL) {

						Stop_Moving();
						LinkedTo->Advance_Or_Clear_Destination();
						return;
					} else {
						bool bridge = (cellptr->IsUnderBridge && !elev_rail && abs(LinkedTo->PositionCoord.Z / LEVEL_LEPTON_H - cellptr->Height) > 2);
						if (!(LinkedTo->Is_Harvester() && LinkedTo->Request_Priority_Yield_At(cell, bridge))) {
							cellptr->Incoming(COORD_NONE, true, true, bridge);
						}
					}
				}
			}
		}

		LinkedTo->TryTryAgain = FootClass::PATH_RETRY;
		facing = LinkedTo->Path[0];
	}
}


/// <summary>
/// Cuts the power to the hover drive.
/// This routine is called when an ion storm or similar mishap disables the object. Any
/// move order it was following is abandoned and it is given a shove, so that it drifts
/// and slews as it sinks rather than dropping neatly in place.
/// </summary>
/// <returns>bool; Was the power turned off?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Power_Off(void)
{
	if (Is_Powered() && LinkedTo->CurrentMission != MISSION_SLEEP) {
		Do_Shove();
	}
	if (Is_Moving()) {
		Stop_Moving();
	}

	return(BASECLASS::Power_Off());
}


/// <summary>
/// Is the hover drive still running?
/// An object whose power has been cut keeps a little lift until it has settled all the
/// way onto the ground, so it is treated as powered for as long as it has height to lose.
/// </summary>
/// <returns>bool; Is the object still under power?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Is_Powered(void)
{
	if (!BASECLASS::Is_Powered() && LinkedTo->HeightAGL <= 0) {
		return(false);
	}
	return(true);
}


/// <summary>
/// Is this object vulnerable to an ion storm?
/// A hover unit that is docked with a weapons factory, or is still sitting on the cells
/// it was built onto, is exempt. Without that mercy a storm would strand freshly built
/// units across the factory doorway.
/// </summary>
/// <returns>bool; Should an ion storm cut this object's power?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Is_Ion_Sensitive(void)
{
	BuildingClass *bptr;
	if (LinkedTo->In_Radio_Contact()) {
		BuildingClass * ptr = (BuildingClass *)LinkedTo->Contact_With_Whom();

		if (ptr->RTTI == RTTI_BUILDING) {
			ptr = (BuildingClass *)LinkedTo->Contact_With_Whom();
			if (ptr->Class->IsWeaponsFactory) {
				return(false);
			}
		}
	}

	bptr = Map[(Coord const &)LinkedTo->PositionCoord].Cell_Building();

	if (bptr != NULL && bptr->Class->IsWeaponsFactory) {

		Cell diff = LinkedTo->PositionCoord.As_Cell() - bptr->PositionCoord.As_Cell();

		if (diff.X == 0 && diff.Y == 1) {
			return(false);
		} else
		if (diff.X == 2 && diff.Y == 1) {
			return(false);
		} else
		if (diff.X == 3 && diff.Y == 1) {
			return(false);
		}

	}

	return(true);
}


/// <summary>
/// Pushes the hovering object one cell in the direction specified.
/// This routine is used to get an object out of the way when something else needs the
/// spot it is loitering in. The push is refused if the object cannot enter the adjacent
/// cell, or if it has already been pushed and has not yet come to rest.
/// </summary>
/// <param name="dir">The direction to push the object toward.</param>
/// <returns>bool; Was the object pushed?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Push(DirType dir)
{
	if (Is_Powered() && !WasPushed) {

		FacingType face = dir.As_Facing();
		Cell cell = Adjacent_Cell(LinkedTo->PositionCell, face);

		FootClass * link = LinkedTo;

		if (link->Can_Enter_Cell(&Map[cell]) == MOVE_OK) {
			WasPushed = true;

			if (Is_Moving()) {

				LinkedTo->Path[0] = FACING_NONE;
				if (HeadToCoord != COORD_NONE) {
					LinkedTo->Clear_Occupy_Bit(HeadToCoord);
				}

				HeadToCoord = cell;
				HeadToCoord.Z = Map.Get_Height_GL(HeadToCoord);

				if (!Map[HeadToCoord].Is_Overlay_Elevated_Rail() && LinkedTo->PositionCoord.Z >= HeadToCoord.Z + 2 * LEVEL_LEPTON_H + LEVEL_LEPTON_H) {
					HeadToCoord.Z += BRIDGE_LEPTON_HEIGHT;
				}

				LinkedTo->Set_Occupy_Bit(HeadToCoord);

			} else {
				Move_To((Coord)cell);
			}
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Shoves the hovering object aside in the direction specified.
/// This is a push with attitude -- the object is displaced exactly as a push would do it,
/// but it slews about while it goes.
/// </summary>
/// <param name="dir">The direction to shove the object toward.</param>
/// <returns>bool; Was the object shoved?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Shove(DirType dir)
{
	if (Push(dir)) {
		Do_Shove();
		return(true);
	}
	return(false);
}


/// <summary>
/// Sets the hovering object slewing about from a shove.
/// This routine gives a jostled object the drunken wobble that hover units are known for.
/// Which way it swings is left to chance.
/// </summary>
void HoverLocomotionClass::Do_Shove(void)
{
	WasShoved = true;
	ShoveAccum = Random_Pick(20, 30);
	if (Percent_Chance(50)) {
		ShoveAccum = -ShoveAccum;
	}
}


/// <summary>
/// Fetches the class identifier of this locomotor.
/// The persistence system uses this identifier to create a locomotor of the right kind
/// when the object it drives is loaded back in.
/// </summary>
/// <param name="retval">Pointer to the identifier to fill in.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE HoverLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_HoverLocomotion;
	return(S_OK);
}


/// <summary>
/// Lists the members this hover locomotor carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void HoverLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(DestinationCoord);
	stream.Serialize(HeadToCoord);
	stream.Serialize(Facing);
	stream.Serialize(Height);
	stream.Serialize(Acceleration);
	stream.Serialize(Boost);
	stream.Serialize(Bounciness);
	stream.Serialize(WasShoved);
	stream.Serialize(ShoveAccum);
	stream.Serialize(WasPushed);
	if (stream.Version() >= 0x000231) {
		stream.Serialize(CombatHoldUntil);
	} else if (stream.Is_Loading()) {
		CombatHoldUntil = 0;
	}
	if (stream.Version() >= SaveStamps::Flight_And_Vehicle_Dynamics) {
		stream.Serialize(DriftX_Q8);
		stream.Serialize(DriftY_Q8);
		stream.Serialize(PrevMoveDir16);
		stream.Serialize(HasHoverDyn);
	} else if (stream.Is_Loading()) {
		DriftX_Q8 = 0;
		DriftY_Q8 = 0;
		PrevMoveDir16 = 0;
		HasHoverDyn = false;
	}
}


void HoverLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	// Skip hashing while inactive so OFF checksums remain identical.
	if (HasHoverDyn || DriftX_Q8 != 0 || DriftY_Q8 != 0 || PrevMoveDir16 != 0) {
		crc(DriftX_Q8);
		crc(DriftY_Q8);
		crc(PrevMoveDir16);
		crc(HasHoverDyn);
	}
}


/// <summary>
/// Fetches the display layer that the object should be rendered in.
/// A hovering object skims the ground rather than flying over it, so it shares the ground
/// layer with ordinary vehicles.
/// </summary>
/// <returns>Returns with the layer this object belongs in.</returns>
LayerType STDMETHODCALLTYPE HoverLocomotionClass::In_Which_Layer(void)
{
	return(LAYER_GROUND);
}


/// <summary>
/// Starts the hovering object moving toward its destination.
/// This routine is used to spin the drive back up when the object has been sitting still,
/// either at the beginning of a move order or after it has been stalled by a blockage.
/// </summary>
void HoverLocomotionClass::Start(void)
{
	bool anew = HeadToCoord == COORD_NONE || LinkedTo->PositionCell == HeadToCoord.As_Cell();

	Height = 1.0;
	LinkedTo->Set_Speed(1.0);
	Start_Of_Move(0);
	if (anew) {
		While_Moving(true);
	}
}


/// <summary>
/// Sets or clears the occupation bits for the hovering object.
/// This routine handles the "reservation" of the spot the object is headed for, so that
/// other objects treat it as taken while the hover is still on its way there.
/// </summary>
/// <param name="mark">The marking operation to perform; MARK_UP releases the cell,
/// anything else reserves it.</param>
void STDMETHODCALLTYPE HoverLocomotionClass::Mark_All_Occupation_Bits(int mark)
{
	if (mark == MARK_UP) {
		Coord coord = Head_To_Coord();
		LinkedTo->Clear_Occupy_Bit(coord);
	} else {
		Coord coord = Head_To_Coord();
		LinkedTo->Set_Occupy_Bit(coord);
	}
}


/// <summary>
/// Is the object headed for this location?
/// This routine is used to find out whether the hovering object has already reserved the
/// spot in question, so that other objects will not try to settle into it as well.
/// </summary>
/// <param name="to">The coordinate to compare the current destination against.</param>
/// <returns>bool; Is the object moving to this location?</returns>
boolean STDMETHODCALLTYPE HoverLocomotionClass::Is_Moving_Here(Coord to)
{
	Coord coord = Head_To_Coord();

	if (coord != COORD_NONE) {
		if (coord.As_Cell() == to.As_Cell() && abs(coord.Z - to.Z) <= LEVEL_LEPTON_H) {
			return(true);
		}
	}
	return(false);
}
