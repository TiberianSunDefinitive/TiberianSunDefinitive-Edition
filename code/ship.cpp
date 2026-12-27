/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "ship.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "cell.h"
#include "classlist.h"
#include "crc.h"
#include "facing.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "ilocos.h"
#include "inline.h"
#include "map.h"
#include "matrix3d.h"
#include "mission.h"
#include "moverecovery.h"
#include "overtype.h"
#include "rules.h"
#include "savestream.h"
#include "team.h"
#include "unit.h"
#include "voc.h"

#include "layer.hh"

#include <algorithm>
#include <cstdlib>


ShipLocomotionClass::ShipLocomotionClass(void) :
	BASECLASS(),
	DestinationCoord(COORD_NONE),
	HeadToCoord(COORD_NONE),
	IsMoving(false),
	IsReallyMoving(false),
	IsLocomotorUnlocked(true),
	Piggybacker(NULL)
{
}


ShipLocomotionClass::~ShipLocomotionClass(void)
{
}


HRESULT STDMETHODCALLTYPE ShipLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) {
		return(E_POINTER);
	}
	*retval = CLSID_ShipLocomotion;
	return(S_OK);
}


HRESULT STDMETHODCALLTYPE ShipLocomotionClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	HRESULT result = BASECLASS::QueryInterface(riid, ppvObject);

	if (result == E_NOINTERFACE) {
		if (riid == IID_IPiggyback) {
			*ppvObject = (IPiggyback *)this;
		}
		if (*ppvObject == NULL) {
			result = E_NOINTERFACE;
		} else {
			AddRef();
			result = S_OK;
		}
	}
	return(result);
}


void ShipLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(DestinationCoord);
	stream.Serialize(HeadToCoord);
	stream.Serialize(IsMoving);
	stream.Serialize(IsReallyMoving);
	stream.Serialize(IsLocomotorUnlocked);

	bool haspiggy = (Piggybacker != NULL);
	stream.Serialize(haspiggy);

	if (haspiggy) {
		if (stream.Is_Saving()) {
			IPersistStreamPtr persist(Piggybacker);
			OleSaveToStream(persist, stream.Get_Stream());
		} else {
			if (FAILED(Load_Object(stream.Get_Stream(), IID_ILocomotion, (LPVOID *)&Piggybacker))) {
				stream.Fail();
			}
		}
	}
}


void ShipLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	crc(DestinationCoord.Length());
	crc(HeadToCoord.Length());
	crc(IsMoving);
	crc(IsReallyMoving);
	crc(IsLocomotorUnlocked);
	crc(IsPowered);
}


boolean STDMETHODCALLTYPE ShipLocomotionClass::Is_Moving(void)
{
	if (DestinationCoord != COORD_NONE) {
		return(true);
	}
	if (LinkedTo != NULL && HeadToCoord != COORD_NONE && (HeadToCoord.X != LinkedTo->PositionCoord.X || HeadToCoord.Y != LinkedTo->PositionCoord.Y)) {
		return(true);
	}
	return(false);
}


boolean STDMETHODCALLTYPE ShipLocomotionClass::Is_Moving_Now(void)
{
	return(IsPowered && LinkedTo != NULL && !LinkedTo->Is_Immobilized() && IsReallyMoving && HeadToCoord != COORD_NONE);
}


boolean STDMETHODCALLTYPE ShipLocomotionClass::Is_Moving_Here(Coord to)
{
	Coord const coord = Head_To_Coord();
	if (coord != COORD_NONE) {
		return(coord.As_Cell() == to.As_Cell() && abs(coord.Z - to.Z) <= LEVEL_LEPTON_H);
	}
	return(false);
}


Coord STDMETHODCALLTYPE ShipLocomotionClass::Destination(void)
{
	return(DestinationCoord);
}


Coord STDMETHODCALLTYPE ShipLocomotionClass::Head_To_Coord(void)
{
	if (HeadToCoord != COORD_NONE) {
		return(HeadToCoord);
	}
	return(LinkedTo != NULL ? LinkedTo->PositionCoord : COORD_NONE);
}


MoveType STDMETHODCALLTYPE ShipLocomotionClass::Can_Enter_Cell(Cell cell)
{
	if (!Map.In_Radar(cell) || Map[cell].Land_Type() != LAND_WATER) {
		return(MOVE_NO);
	}
	return(MOVE_OK);
}


void STDMETHODCALLTYPE ShipLocomotionClass::Move_To(Coord to)
{
	if (LinkedTo == NULL || LinkedTo->StunDuration > 0) {
		return;
	}

	DestinationCoord = to;
	if (to != COORD_NONE) {
		// Ships remain strictly on water elevation, even when ordered under a bridge.
		DestinationCoord.Z = Map.Get_Height_GL(to);
		IsMoving = true;
	} else if (HeadToCoord == COORD_NONE) {
		IsMoving = false;
		IsReallyMoving = false;
	}
}


void STDMETHODCALLTYPE ShipLocomotionClass::Stop_Moving(void)
{
	DestinationCoord = COORD_NONE;
	if (HeadToCoord == COORD_NONE) {
		IsMoving = false;
		IsReallyMoving = false;
	}
}


void STDMETHODCALLTYPE ShipLocomotionClass::Do_Turn(DirType dir)
{
	if (LinkedTo != NULL) {
		LinkedTo->PrimaryFacing.Set(dir);
	}
}


void STDMETHODCALLTYPE ShipLocomotionClass::Force_Immediate_Destination(Coord coord)
{
	HeadToCoord = coord;
	if (HeadToCoord != COORD_NONE) {
		HeadToCoord.Z = Map.Get_Height_GL(HeadToCoord);
		IsMoving = true;
	} else if (DestinationCoord == COORD_NONE) {
		IsMoving = false;
		IsReallyMoving = false;
	}
}


void STDMETHODCALLTYPE ShipLocomotionClass::Force_New_Slope(int)
{
	if (LinkedTo != NULL) {
		LinkedTo->IsOnBridge = false;
	}
}


LayerType STDMETHODCALLTYPE ShipLocomotionClass::In_Which_Layer(void)
{
	return(LAYER_GROUND);
}


Matrix3D STDMETHODCALLTYPE ShipLocomotionClass::Draw_Matrix(int * key)
{
	return(BASECLASS::Draw_Matrix(key));
}


Matrix3D STDMETHODCALLTYPE ShipLocomotionClass::Shadow_Matrix(int * key)
{
	return(BASECLASS::Shadow_Matrix(key));
}


int STDMETHODCALLTYPE ShipLocomotionClass::Apparent_Speed(void)
{
	if (Is_Moving_Now()) {
		return(LinkedTo->Current_Speed());
	}
	return(0);
}


FireErrorType STDMETHODCALLTYPE ShipLocomotionClass::Can_Fire(void)
{
	return(FIRE_OK);
}


void STDMETHODCALLTYPE ShipLocomotionClass::Mark_All_Occupation_Bits(int mark)
{
	if (LinkedTo == NULL || HeadToCoord == COORD_NONE) {
		return;
	}
	if (mark == MARK_UP) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
	} else {
		LinkedTo->Set_Occupy_Bit(HeadToCoord);
	}
}


void STDMETHODCALLTYPE ShipLocomotionClass::Lock(void)
{
	IsLocomotorUnlocked = false;
}


void STDMETHODCALLTYPE ShipLocomotionClass::Unlock(void)
{
	IsLocomotorUnlocked = true;
}


HRESULT STDMETHODCALLTYPE ShipLocomotionClass::Begin_Piggyback(ILocomotion * pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (Piggybacker == NULL) {
		Piggybacker = pointer;
		return(S_OK);
	}
	return(E_FAIL);
}


HRESULT STDMETHODCALLTYPE ShipLocomotionClass::End_Piggyback(ILocomotion ** pointer)
{
	if (pointer == NULL) {
		return(E_POINTER);
	}
	if (Piggybacker != NULL) {
		*pointer = Piggybacker;
		Piggybacker.Detach();
		return(S_OK);
	}
	return(S_FALSE);
}


boolean STDMETHODCALLTYPE ShipLocomotionClass::Is_Ok_To_End(void)
{
	return(!Is_Moving() && Piggybacker != NULL && IsLocomotorUnlocked);
}


HRESULT STDMETHODCALLTYPE ShipLocomotionClass::Piggyback_CLSID(GUID * classid)
{
	if (classid == NULL) {
		return(E_POINTER);
	}
	IPersistPtr ptr = Piggybacker != NULL ? IPersistPtr(Piggybacker) : IPersistPtr(this);
	if (ptr == NULL) {
		return(E_FAIL);
	}
	return(ptr->GetClassID(classid));
}


void ShipLocomotionClass::Stop_Now(bool clear_destination)
{
	if (HeadToCoord != COORD_NONE && LinkedTo != NULL && LinkedTo->IsLocked) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
	}
	HeadToCoord = COORD_NONE;
	if (clear_destination) {
		DestinationCoord = COORD_NONE;
		if (LinkedTo != NULL) {
			LinkedTo->Assign_Destination(NULL);
		}
	}
	IsReallyMoving = false;
	IsMoving = (DestinationCoord != COORD_NONE);
	if (LinkedTo != NULL) {
		LinkedTo->Set_Speed(0.0);
		LinkedTo->IsNewNavCom = false;
	}
}


bool ShipLocomotionClass::Start_Next_Step(bool first_pass)
{
	if (LinkedTo == NULL || DestinationCoord == COORD_NONE) {
		Stop_Now(false);
		return(false);
	}

	if (LinkedTo->PositionCell == DestinationCoord.As_Cell()) {
		Stop_Now(true);
		return(false);
	}

	if (LinkedTo->Is_Immobilized()) {
		IsReallyMoving = false;
		LinkedTo->Set_Speed(0.0);
		LinkedTo->IsNewNavCom = false;
		return(false);
	}

	if (LinkedTo->Path[0] == FACING_NONE) {
		if (LinkedTo->PathDelay != 0) {
			IsReallyMoving = false;
			LinkedTo->Set_Speed(0.0);
			return(false);
		}

		Coord const attempt_dest = DestinationCoord;
		AbstractClass * const attempt_nav = LinkedTo->NavCom;
		LinkedTo->PathDelay = Rule->PathDelay * TICKS_PER_MINUTE;

		if (!LinkedTo->Basic_Path(attempt_dest.As_Cell(), 0, 0)) {
			IsReallyMoving = false;
			if (!Is_Still_Owned()) {
				return(false);
			}
			if (MoveRecovery::Was_Rerouted_On_Path_Failure(
				LinkedTo->NavCom != NULL,
				DestinationCoord != COORD_NONE,
				LinkedTo->NavCom != attempt_nav || DestinationCoord != attempt_dest)) {
				Stop_Now(false);
				return(false);
			}

			if (LinkedTo->Is_In_Same_Zone(attempt_dest)) {
				LinkedTo->On_Movement_Blocked();

				MoveRecovery::RetryAction const action = MoveRecovery::Decide_Retry_Action(
					LinkedTo->TryTryAgain,
					Distance(LinkedTo->Center_Coord(), attempt_dest) < Rule->CloseEnoughDistance,
					LinkedTo->Allows_Close_Enough_Stop(),
					LinkedTo->IsTethered);

				if (action == MoveRecovery::RetryAction::CloseEnough) {
					if (LinkedTo->NavCom != NULL && LinkedTo->Advance_Or_Clear_Destination()) {
						if (!Is_Still_Owned()) {
							return(false);
						}
						Stop_Now(false);
						return(false);
					}
					Stop_Now(true);
					return(false);
				}

				if (action == MoveRecovery::RetryAction::RetryLater) {
					LinkedTo->TryTryAgain--;
					Stop_Now(false);
					return(false);
				}

				if (LinkedTo->IsNewNavCom && LinkedTo->House == PlayerPtr) {
					Sound_Effect(Rule->ScoldSound);
				}
				LinkedTo->IsNewNavCom = false;

				if (LinkedTo->TarCom != NULL && LinkedTo->IsLocked) {
					Cell const tar_dest = LinkedTo->TarCom->Destination_Coord().As_Cell();
					Cell const nav_dest = attempt_dest.As_Cell();
					if (!Map.Is_Same_Cell_Zone(nav_dest, tar_dest, LinkedTo->TClass->MZone, false, false, LinkedTo->Is_Allowed_To_Leave_Map())) {
						LinkedTo->Assign_Target(NULL);
					}
				}

				Stop_Now(true);
				return(false);
			}

			Stop_Now(true);
			return(false);
		}

		LinkedTo->TryTryAgain = FootClass::PATH_RETRY;
	}

	FacingType const dir = (FacingType)LinkedTo->Path[0];
	if (dir < FACING_FIRST || dir >= FACING_COUNT) {
		LinkedTo->Path[0] = FACING_NONE;
		Stop_Now(true);
		return(false);
	}

	Cell const next_cell = Adjacent_Cell(LinkedTo->PositionCell, dir);
	MoveType const move = LinkedTo->Can_Enter_Cell(&Map[next_cell], dir, Map[next_cell].Height);

	if (move != MOVE_OK) {
		IsReallyMoving = false;
		LinkedTo->Set_Speed(0.0);

		if (move == MOVE_TEMP) {
			if (first_pass) {
				LinkedTo->Path[0] = FACING_NONE;
				LinkedTo->PathDelay = 0;
				return(Start_Next_Step(false));
			}

			int const dist = LinkedTo->Center_Coord().Distance_To(DestinationCoord);
			if (dist < Rule->CloseEnoughDistance && !LinkedTo->In_Radio_Contact() && abs(DestinationCoord.Z - LinkedTo->Get_Coord().Z) < 2 * LEVEL_LEPTON_H) {
				LinkedTo->Path[0] = FACING_NONE;
				Stop_Now(true);
				return(false);
			}

			Map[next_cell].Incoming(COORD_NONE, true, true, false);
			return(false);
		}

		if (move == MOVE_MOVING_BLOCK) {
			if (!LinkedTo->IsToPathAroundBlockage) {
				LinkedTo->IsToPathAroundBlockage = true;
				LinkedTo->BlockagePathDelay = Rule->BlockagePathDelay;
			}
			if (LinkedTo->PathDelay != 0) {
				return(false);
			}

			Coord const attempt_dest = DestinationCoord;
			AbstractClass * const attempt_nav = LinkedTo->NavCom;
			bool const blocked = LinkedTo->IsToPathAroundBlockage && LinkedTo->BlockagePathDelay == 0;
			bool const found = LinkedTo->Basic_Path(attempt_dest.As_Cell(), 0, blocked ? 2 : 1);
			LinkedTo->PathDelay = Rule->PathDelay * TICKS_PER_MINUTE;
			if (!found) {
				if (!Is_Still_Owned()) {
					return(false);
				}
				if (MoveRecovery::Was_Rerouted_On_Path_Failure(
					LinkedTo->NavCom != NULL,
					DestinationCoord != COORD_NONE,
					LinkedTo->NavCom != attempt_nav || DestinationCoord != attempt_dest)) {
					return(false);
				}
				if (!LinkedTo->Is_In_Same_Zone(attempt_dest)) {
					Stop_Now(true);
				} else {
					LinkedTo->On_Movement_Blocked();
				}
			}
			return(false);
		}

		if (move == MOVE_CLOSED_GATE) {
			Map.Try_Open_Gate(LinkedTo, next_cell);
			LinkedTo->TryTryAgain = FootClass::PATH_RETRY;
			return(false);
		}

		if (move == MOVE_DESTROYABLE || move == MOVE_FRIENDLY_DESTROYABLE) {
			if (first_pass) {
				LinkedTo->Path[0] = FACING_NONE;
				LinkedTo->PathDelay = 0;
				return(Start_Next_Step(false));
			}
			ObjectClass * object = Map[next_cell].Cell_Object();
			if (object != NULL && !LinkedTo->House->Is_Ally(object)) {
				LinkedTo->Override_Mission(MISSION_ATTACK, object, NULL);
			} else if (Map[next_cell].Overlay != OVERLAY_NONE && OverlayTypes[Map[next_cell].Overlay]->IsWall) {
				LinkedTo->Override_Mission(MISSION_ATTACK, &Map[next_cell], NULL);
			}
			return(false);
		}

		if (move == MOVE_CLOAK) {
			Map[next_cell].Shimmer();
			if (first_pass) {
				LinkedTo->Path[0] = FACING_NONE;
				LinkedTo->PathDelay = 0;
				return(Start_Next_Step(false));
			}
			return(false);
		}

		LinkedTo->Path[0] = FACING_NONE;
		Stop_Now(true);
		return(false);
	}

	Coord next_coord = next_cell.As_Coord();
	next_coord.Z = Map.Get_Height_GL(next_coord);

	if (!Map[next_coord].Goodie_Check(LinkedTo) && !LinkedTo->IsInLimbo) {
		if (!Is_Still_Owned()) {
			return(false);
		}
		LinkedTo->Path[0] = FACING_NONE;
		Stop_Now(true);
		return(false);
	}

	if (!Is_Still_Owned() || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) {
		return(false);
	}

	HeadToCoord = next_coord;
	if (LinkedTo->IsLocked) {
		LinkedTo->Set_Occupy_Bit(HeadToCoord);
	}

	DirType const desired = ::Direction(LinkedTo->Center_Coord(), HeadToCoord);
	LinkedTo->PrimaryFacing.Set_ROT(LinkedTo->TClass->ROT);
	LinkedTo->PrimaryFacing.Set_Desired(desired);
	LinkedTo->IsNewNavCom = false;
	return(true);
}


bool ShipLocomotionClass::Advance_Current_Step(void)
{
	if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) {
		return(false);
	}

	if (LinkedTo->Is_Immobilized()) {
		IsReallyMoving = false;
		LinkedTo->Set_Speed(0.0);
		LinkedTo->IsNewNavCom = false;
		return(false);
	}

	Cell const target_cell = HeadToCoord.As_Cell();
	if (!Map.In_Radar(target_cell) || Map[target_cell].Land_Type() != LAND_WATER) {
		LinkedTo->Path[0] = FACING_NONE;
		Stop_Now(true);
		return(false);
	}

	DirType const desired = ::Direction(LinkedTo->Center_Coord(), HeadToCoord);
	LinkedTo->PrimaryFacing.Set_ROT(LinkedTo->TClass->ROT);
	LinkedTo->PrimaryFacing.Set_Desired(desired);

	int const facing_diff = abs(LinkedTo->PrimaryFacing.Difference(desired).Facing);
	if (facing_diff > 0x2000) {
		IsReallyMoving = false;
		LinkedTo->Set_Speed(0.0);
		return(false);
	}

	LinkedTo->Set_Speed(1.0);
	int const speed = LinkedTo->Current_Speed();
	if (speed <= 0) {
		IsReallyMoving = false;
		return(false);
	}

	int const dist = Distance(Point2D(LinkedTo->PositionCoord), Point2D(HeadToCoord));
	if (dist <= speed) {
		LinkedTo->Mark(MARK_UP);
		if (LinkedTo->IsLocked) {
			LinkedTo->Clear_Occupy_Bit(HeadToCoord);
		}
		if (LinkedTo->Path[0] == FACING_NONE) {
			LinkedTo->Path[1] = FACING_NONE;
		}
		LinkedTo->Advance_Path(1);
		LinkedTo->Set_Coord(HeadToCoord);
		LinkedTo->LastPathingCell = target_cell;
		LinkedTo->IsOnBridge = false;
		LinkedTo->Set_Height_AGL(0);
		LinkedTo->IsToPathAroundBlockage = false;
		HeadToCoord = COORD_NONE;
		LinkedTo->Mark(MARK_DOWN);

		if (LinkedTo->Path[0] == FACING_NONE || DestinationCoord == COORD_NONE) {
			LinkedTo->Set_Speed(0.0);
			IsReallyMoving = false;
		}

		LinkedTo->Per_Cell_Process(PCP_END);
		if (!Is_Still_Owned()) {
			if (LinkedTo != NULL && LinkedTo->IsActive && !LinkedTo->IsInLimbo && !LinkedTo->IsFalling) {
				LinkedTo->Mark(MARK_DOWN);
			}
			return(false);
		}

		if (LinkedTo->IsActive && !LinkedTo->IsInLimbo && !LinkedTo->IsFalling) {
			if (DestinationCoord == COORD_NONE || LinkedTo->PositionCell == DestinationCoord.As_Cell()) {
				Stop_Now(DestinationCoord != COORD_NONE);
				return(false);
			}
			return(true);
		}
		return(false);
	}

	DirType const step_dir = ::Direction(LinkedTo->PositionCoord, HeadToCoord);
	Coord new_coord = Move_Coord(LinkedTo->PositionCoord, step_dir, speed);
	new_coord.Z = Map.Get_Height_GL(new_coord);

	Cell const old_cell = LinkedTo->Get_Coord().As_Cell();
	Cell const new_cell = new_coord.As_Cell();
	if (old_cell != new_cell) {
		if (!Map.In_Radar(new_cell) || Map[new_cell].Land_Type() != LAND_WATER) {
			LinkedTo->Path[0] = FACING_NONE;
			Stop_Now(true);
			return(false);
		}
		LinkedTo->Mark(MARK_UP);
		LinkedTo->Set_Coord(new_coord);
		LinkedTo->IsOnBridge = false;
		LinkedTo->Set_Height_AGL(0);
		LinkedTo->Mark(MARK_DOWN);
	} else {
		bool const was_down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->Set_Coord(new_coord);
		LinkedTo->IsOnBridge = false;
		LinkedTo->Set_Height_AGL(0);
		LinkedTo->IsDown = was_down;
	}

	IsReallyMoving = true;
	LinkedTo->IsNewNavCom = false;
	return(false);
}


void ShipLocomotionClass::Movement_AI(bool first_pass)
{
	if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling || !IsPowered) {
		IsReallyMoving = false;
		return;
	}

	// A ship keeps to the water, and the cell lists it under the deck or on it by this flag.
	if (LinkedTo->IsOnBridge) {
		LinkedTo->Mark(MARK_UP);
		LinkedTo->IsOnBridge = false;
		LinkedTo->Set_Height_AGL(0);
		LinkedTo->Mark(MARK_DOWN);
	}

	if (HeadToCoord == COORD_NONE) {
		if (!Start_Next_Step(first_pass)) {
			return;
		}
	}

	if (HeadToCoord != COORD_NONE && Advance_Current_Step() && first_pass) {
		if (Is_Still_Owned() && DestinationCoord != COORD_NONE && HeadToCoord == COORD_NONE) {
			if (Start_Next_Step(true)) {
				IsReallyMoving = true;
			}
		}
	}
}


boolean STDMETHODCALLTYPE ShipLocomotionClass::Process(void)
{
	LocomotorHold hold(this);

	Movement_AI(true);
	if (!Is_Still_Owned()) {
		return(false);
	}

	if (Is_Moving_Now() && (Frame % 10) == 0 && Rule->Wake != NULL) {
		if (LinkedTo != NULL && !LinkedTo->IsOnBridge && Map[LinkedTo->Get_Coord()].Land_Type() == LAND_WATER) {
			new AnimClass(Rule->Wake, LinkedTo->PositionCoord);
		}
	}

	return(Is_Moving());
}
