/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "badlandsfloodruntime.h"

#include "airharvloco.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "classlist.h"
#include "crc.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "house.h"
#include "houstype.h"
#include "ilocos.h"
#include "inline.h"
#include "ion.h"
#include "jumpjetconfig.h"
#include "matrix3d.h"
#include "renderinterp.h"
#include "rules.h"
#include "savestream.h"
#include "session.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"
#include "voc.h"

#include "layer.hh"

#include <algorithm>
#include <cmath>


AirHarvLocomotionClass::AirHarvLocomotionClass(void) :
	BASECLASS(),
	HeadToCoord(COORD_NONE),
	CurrentState(AirHarv::STATE_PRE_TAKEOFF),
	PreTakeoffTick(0),
	TakeoffBaseZ(0),
	TargetLandingZ(0),
	FlightLevel(0),
	Facing(Rule != NULL ? Rule->JumpjetTurnRate : 5),
	CurrentSpeed(0.0),
	TargetSpeed(0.0),
	CurrentWobble(0.0),
	IsMoving(false),
	IsLanding(false),
	IsDockLanding(false),
	IsHoldingHover(false),
	Piggybacker(NULL)
{
}


AirHarvLocomotionClass::~AirHarvLocomotionClass(void)
{
}


HRESULT STDMETHODCALLTYPE AirHarvLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) {
		return E_POINTER;
	}
	*retval = CLSID_AirHarvLocomotion;
	return S_OK;
}


HRESULT STDMETHODCALLTYPE AirHarvLocomotionClass::QueryInterface(REFIID riid, LPVOID * ppvObject)
{
	HRESULT result = BASECLASS::QueryInterface(riid, ppvObject);
	if (result == E_NOINTERFACE) {
		if (riid == IID_IPiggyback) {
			*ppvObject = static_cast<IPiggyback *>(this);
			AddRef();
			result = S_OK;
		}
	}
	return result;
}


HRESULT STDMETHODCALLTYPE AirHarvLocomotionClass::Link_To_Object(void * object)
{
	HRESULT const hr = BASECLASS::Link_To_Object(object);
	if (SUCCEEDED(hr) && LinkedTo != NULL && LinkedTo->TClass != NULL) {
		Facing.Set_ROT(Effective_Turn_Rate());
		Facing.Set(LinkedTo->PrimaryFacing.Current());
	}
	return hr;
}


void AirHarvLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeadToCoord);
	stream.Serialize(CurrentState);
	stream.Serialize(PreTakeoffTick);
	stream.Serialize(TakeoffBaseZ);
	stream.Serialize(TargetLandingZ);
	stream.Serialize(FlightLevel);
	stream.Serialize(Facing);
	stream.Serialize(CurrentSpeed);
	stream.Serialize(TargetSpeed);
	stream.Serialize(CurrentWobble);
	stream.Serialize(IsMoving);
	stream.Serialize(IsLanding);
	stream.Serialize(IsDockLanding);
	stream.Serialize(IsHoldingHover);

	bool haspiggy = (Piggybacker != NULL);
	stream.Serialize(haspiggy);
	if (haspiggy) {
		if (stream.Is_Saving()) {
			IPersistStreamPtr persist(Piggybacker);
			OleSaveToStream(persist, stream.Get_Stream());
		} else {
			if (FAILED(Load_Object(stream.Get_Stream(), IID_ILocomotion, reinterpret_cast<LPVOID *>(&Piggybacker)))) {
				stream.Fail();
			}
		}
	}
}


void AirHarvLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	crc(HeadToCoord.X);
	crc(HeadToCoord.Y);
	crc(HeadToCoord.Z);
	crc(CurrentState);
	crc(PreTakeoffTick);
	crc(TakeoffBaseZ);
	crc(TargetLandingZ);
	crc(FlightLevel);
	crc(IsMoving);
	crc(IsLanding);
	crc(IsDockLanding);
	crc(IsHoldingHover);
}


HRESULT STDMETHODCALLTYPE AirHarvLocomotionClass::Begin_Piggyback(ILocomotion * pointer)
{
	if (pointer == NULL) {
		return E_POINTER;
	}
	if (Piggybacker == NULL) {
		Piggybacker = pointer;
		return S_OK;
	}
	return E_FAIL;
}


HRESULT STDMETHODCALLTYPE AirHarvLocomotionClass::End_Piggyback(ILocomotion ** pointer)
{
	if (pointer == NULL) {
		return E_POINTER;
	}
	if (Piggybacker != NULL) {
		*pointer = Piggybacker;
		Piggybacker.Detach();
		return S_OK;
	}
	return S_FALSE;
}


boolean STDMETHODCALLTYPE AirHarvLocomotionClass::Is_Ok_To_End(void)
{
	return !IsMoving && CurrentState != AirHarv::STATE_PERCHED && Piggybacker != NULL && LinkedTo != NULL && LinkedTo->HeightAGL == 0;
}


HRESULT STDMETHODCALLTYPE AirHarvLocomotionClass::Piggyback_CLSID(GUID * classid)
{
	if (classid == NULL) {
		return E_POINTER;
	}
	IPersistPtr ptr = Piggybacker != NULL ? IPersistPtr(Piggybacker) : IPersistPtr(this);
	if (ptr == NULL) {
		return E_FAIL;
	}
	return ptr->GetClassID(classid);
}


boolean STDMETHODCALLTYPE AirHarvLocomotionClass::Is_Moving(void)
{
	return IsMoving;
}


boolean STDMETHODCALLTYPE AirHarvLocomotionClass::Is_Moving_Now(void)
{
	return IsMoving && CurrentState != AirHarv::STATE_PERCHED && CurrentState != AirHarv::STATE_HOVERING;
}


Coord STDMETHODCALLTYPE AirHarvLocomotionClass::Destination(void)
{
	return IsMoving ? HeadToCoord : COORD_NONE;
}


Coord STDMETHODCALLTYPE AirHarvLocomotionClass::Head_To_Coord(void)
{
	if (CurrentState == AirHarv::STATE_PERCHED) {
		return LinkedTo != NULL ? LinkedTo->PositionCoord : COORD_NONE;
	}
	return HeadToCoord != COORD_NONE ? HeadToCoord : (LinkedTo != NULL ? LinkedTo->PositionCoord : COORD_NONE);
}


MoveType STDMETHODCALLTYPE AirHarvLocomotionClass::Can_Enter_Cell(Cell)
{
	return MOVE_OK;
}


int STDMETHODCALLTYPE AirHarvLocomotionClass::Apparent_Speed(void)
{
	return Effective_Speed();
}


Matrix3D STDMETHODCALLTYPE AirHarvLocomotionClass::Draw_Matrix(int * key)
{
	Matrix3D base = BASECLASS::Draw_Matrix(key);
	float pitch;
	float roll;
	float bob;
	if (key != NULL && RenderInterp::Flight_Pose(LinkedTo, pitch, roll, bob)) {
		*key = -1;
		base.Rotate_Y(pitch);
		base.Rotate_X(roll);
		return base;
	}
	pitch = AirHarv::Flight_Pitch_Rad(CurrentState, CurrentSpeed, static_cast<double>(Effective_Speed()));
	if (pitch > 0.001f) {
		if (key != NULL) {
			*key = -1;
		}
		// Nose pitches gently downward into forward cruise flight.
		base.Rotate_Y(pitch);
	}
	return base;
}


Matrix3D STDMETHODCALLTYPE AirHarvLocomotionClass::Shadow_Matrix(int * key)
{
	return BASECLASS::Shadow_Matrix(key);
}


Point2D STDMETHODCALLTYPE AirHarvLocomotionClass::Shadow_Point(void)
{
	if (LinkedTo == NULL) {
		return Point2D(0, 0);
	}
	int const drop = std::max(0, LinkedTo->PositionCoord.Z - Surface_Z_Below(LinkedTo->PositionCoord));
	return Point2D(0, TacticalMap->Z_Lepton_To_Pixel(drop));
}


int STDMETHODCALLTYPE AirHarvLocomotionClass::Z_Adjust(void)
{
	if (CurrentState == AirHarv::STATE_PRE_TAKEOFF) {
		return 0;
	}
	if (GpuSprite_Skip_Cpu && GpuTerrain_True_Colour_Frame() && LinkedTo != NULL && TacticalMap != NULL) {
		// In 3D mesh mode, use the physically true depth-key lift matching fs_gpumesh.sc's
		// Mesh_Key_Lift so wheels sit cleanly on the 3D helipad without bleeding through rig towers.
		return AirHarv::True_3D_Z_Adjust(TacticalMap->Z_Lepton_To_Pixel(std::max(0, LinkedTo->HeightAGL)));
	}
	if (CurrentState == AirHarv::STATE_PERCHED) {
		return -64;
	}
	return -96;
}


LayerType STDMETHODCALLTYPE AirHarvLocomotionClass::In_Which_Layer(void)
{
	if (LinkedTo == NULL) {
		return LAYER_GROUND;
	}
	if (CurrentState == AirHarv::STATE_PERCHED) {
		return LAYER_TOP;
	}
	int height = LinkedTo->HeightAGL;
	if (!LinkedTo->IsOnBridge && Map.Is_Valid(LinkedTo->Get_Coord().As_Cell())) {
		Coord const cur_pos = LinkedTo->Get_Coord();
		CellClass const & cur_cell = Map[cur_pos];
		int const deck_h = cur_cell.IsUnderBridge ? cur_cell.Bridge_Height_Leptons(cur_pos) : 0;
		if (deck_h > 0 && height >= deck_h) {
			height -= deck_h;
		}
	}
	if (CurrentState == AirHarv::STATE_PRE_TAKEOFF && height <= 0) {
		return LAYER_GROUND;
	}
	if (height <= 0) {
		return LAYER_GROUND;
	}
	if (IsDockLanding && CurrentState == AirHarv::STATE_DESCENDING) {
		return LAYER_TOP;
	}
	if (height < Effective_Cruise_Height() / 2) {
		return LAYER_AIR;
	}
	return LAYER_TOP;
}


void STDMETHODCALLTYPE AirHarvLocomotionClass::Do_Turn(DirType coord)
{
	Facing.Set(coord);
	if (LinkedTo != NULL) {
		LinkedTo->PrimaryFacing.Set(coord);
	}
}


boolean STDMETHODCALLTYPE AirHarvLocomotionClass::Power_On(void)
{
	if (Piggybacker != NULL) {
		Piggybacker->Power_On();
	}
	return BASECLASS::Power_On();
}


boolean STDMETHODCALLTYPE AirHarvLocomotionClass::Power_Off(void)
{
	if (Piggybacker != NULL) {
		Piggybacker->Power_Off();
	}
	return BASECLASS::Power_Off();
}


void STDMETHODCALLTYPE AirHarvLocomotionClass::Mark_All_Occupation_Bits(int mark)
{
	if (mark == MARK_UP && LinkedTo != NULL && HeadToCoord != COORD_NONE && IsLanding && !IsDockLanding) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
		IsLanding = false;
	}
}


void AirHarvLocomotionClass::Begin_Perched(Coord const & pad_coord)
{
	HeadToCoord = pad_coord;
	TakeoffBaseZ = pad_coord.Z;
	TargetLandingZ = pad_coord.Z;
	FlightLevel = Effective_Cruise_Height();
	CurrentState = AirHarv::STATE_PERCHED;
	PreTakeoffTick = AirHarv::PRE_TAKEOFF_TICKS;
	CurrentSpeed = 0.0;
	TargetSpeed = 0.0;
	CurrentWobble = 0.0;
	IsMoving = false;
	IsLanding = false;
	IsDockLanding = true;
	IsHoldingHover = false;
	if (LinkedTo != NULL) {
		Facing.Set_ROT(Effective_Turn_Rate());
		Facing.Set(LinkedTo->PrimaryFacing.Current());
	}
}


bool AirHarvLocomotionClass::Resolve_Ground_Landing_Spot(Coord const & desired, Coord & resolved) const
{
	if (LinkedTo == NULL) {
		return false;
	}
	Cell desired_cell = desired.As_Cell();
	if (!Map.In_Local_Radar(desired_cell)) {
		return false;
	}

	auto cell_landable = [this](Cell const & c) -> bool {
		if (!Map.In_Local_Radar(c)) {
			return false;
		}
		CellClass const & cell = Map[c];
		if (cell.Is_Overlay_Elevated_Rail()) {
			return false;
		}
		if (BadlandsFlood::Is_Closed(c) && !(cell.IsUnderBridge && cell.IsBridgeTraversable)) return false;
		if (cell.Land_Type() == LAND_WATER || cell.Land_Type() == LAND_ROCK || cell.Land_Type() == LAND_WALL) {
			return false;
		}
		if (cell.Cell_Building() != NULL) {
			return false;
		}
		if (cell.Cell_Unit() != NULL && cell.Cell_Unit() != LinkedTo) {
			return false;
		}
		return Ground[cell.Land_Type()].Cost[LinkedTo->TClass->Speed] > 0.0;
	};

	Cell chosen = CELL_NONE;
	if (cell_landable(desired_cell)) {
		chosen = desired_cell;
	} else {
		chosen = Map.Nearby_Location(desired_cell, LinkedTo->TClass->Speed, -1, MZONE_NORMAL, false, Point2D(1, 1), false, true, false, true, desired_cell);
		if (chosen != CELL_NONE && !cell_landable(chosen)) {
			chosen = CELL_NONE;
		}
	}
	if (chosen == CELL_NONE) {
		// Fallback outward spiral for any landable cell if the immediate area is crowded.
		for (int r = 1; r <= 12 && chosen == CELL_NONE; r++) {
			for (int dy = -r; dy <= r && chosen == CELL_NONE; dy++) {
				for (int dx = -r; dx <= r && chosen == CELL_NONE; dx++) {
					if (std::abs(dx) != r && std::abs(dy) != r) {
						continue;
					}
					Cell const c = desired_cell + Cell(static_cast<short>(dx), static_cast<short>(dy));
					if (cell_landable(c)) {
						chosen = c;
					}
				}
			}
		}
	}
	if (chosen == CELL_NONE) {
		return false;
	}

	resolved = chosen.As_Coord();
	resolved.Z = Map.Get_Height_GL(resolved);
	if (Map[chosen].IsUnderBridge && !Map[chosen].Is_Overlay_Elevated_Rail()) {
		resolved.Z += Map[chosen].Bridge_Height_Leptons(resolved);
	}
	return true;
}


void AirHarvLocomotionClass::Fly_To(Coord const & to, bool dock_landing, bool holding_hover)
{
	if (LinkedTo == NULL || to == COORD_NONE) {
		return;
	}

	Coord target = to;
	if (!dock_landing && !holding_hover) {
		Coord resolved = COORD_NONE;
		if (!Resolve_Ground_Landing_Spot(to, resolved)) {
			// Nowhere to land: hold at cruise altitude over the requested spot.
			holding_hover = true;
			target.Z = Map.Get_Height_GL(to);
		} else {
			target = resolved;
		}
	}

	// Avoid resetting ascent, cruise, or holding hover when repeatedly directed to the same point.
	if (IsMoving && CurrentState != AirHarv::STATE_PERCHED
		&& IsDockLanding == dock_landing && IsHoldingHover == holding_hover
		&& HeadToCoord != COORD_NONE && Point2D(HeadToCoord).Distance_To(Point2D(target)) <= 16) {
		HeadToCoord = target;
		TargetLandingZ = dock_landing ? target.Z : Map.Get_Height_GL(target);
		if (!dock_landing && Map.Is_Valid(target.As_Cell()) && Map[target].IsUnderBridge && !Map[target].Is_Overlay_Elevated_Rail()) {
			TargetLandingZ += Map[target].Bridge_Height_Leptons(target);
		}
		return;
	}

	if (IsLanding && !IsDockLanding && HeadToCoord != COORD_NONE) {
		LinkedTo->Clear_Occupy_Bit(HeadToCoord);
		IsLanding = false;
	}

	HeadToCoord = target;
	IsDockLanding = dock_landing;
	IsHoldingHover = holding_hover;
	TargetLandingZ = dock_landing ? target.Z : Map.Get_Height_GL(target);
	if (!dock_landing && Map.Is_Valid(target.As_Cell()) && Map[target].IsUnderBridge && !Map[target].Is_Overlay_Elevated_Rail()) {
		TargetLandingZ += Map[target].Bridge_Height_Leptons(target);
	}
	FlightLevel = Effective_Cruise_Height();
	Facing.Set_ROT(Effective_Turn_Rate());

	bool const on_ground = (LinkedTo->HeightAGL <= 0);
	bool const already_perched = (CurrentState == AirHarv::STATE_PERCHED);

	if (already_perched) {
		// Already sitting on the rig's helipad: collector is already stowed, climb straight away.
		if (dock_landing && Point2D(LinkedTo->PositionCoord).Distance_To(Point2D(target)) < 32
			&& std::abs(LinkedTo->PositionCoord.Z - TargetLandingZ) <= 16) {
			IsMoving = false;
			return;
		}
		TakeoffBaseZ = LinkedTo->PositionCoord.Z;
		CurrentState = AirHarv::STATE_ASCENDING;
		IsMoving = true;
		if (LinkedTo->TClass->AuxSound1 != VOC_NONE) {
			Sound_Effect(LinkedTo->TClass->AuxSound1, LinkedTo->PositionCoord);
		}
	} else if (on_ground && !IsMoving) {
		TakeoffBaseZ = LinkedTo->PositionCoord.Z;
		PreTakeoffTick = 0;
		CurrentState = AirHarv::STATE_PRE_TAKEOFF;
		Facing.Set(LinkedTo->PrimaryFacing.Current());
		CurrentSpeed = 0.0;
		TargetSpeed = 0.0;
		IsMoving = true;
		if (LinkedTo->TClass->AuxSound1 != VOC_NONE) {
			Sound_Effect(LinkedTo->TClass->AuxSound1, LinkedTo->PositionCoord);
		}
	} else {
		IsMoving = true;
		if (CurrentState == AirHarv::STATE_DESCENDING || CurrentState == AirHarv::STATE_HOVERING) {
			if (Point2D(LinkedTo->PositionCoord).Distance_To(Point2D(target)) > 32) {
				CurrentState = (LinkedTo->HeightAGL < FlightLevel / 2) ? AirHarv::STATE_ASCENDING : AirHarv::STATE_CRUISING;
			} else if (!holding_hover) {
				CurrentState = AirHarv::STATE_DESCENDING;
			}
		}
	}
}


void STDMETHODCALLTYPE AirHarvLocomotionClass::Move_To(Coord to)
{
	if (LinkedTo == NULL) {
		return;
	}
	if (to == COORD_NONE) {
		Stop_Moving();
		return;
	}

	bool dock_landing = false;
	if (LinkedTo->NavCom != NULL && LinkedTo->NavCom->RTTI == RTTI_BUILDING) {
		BuildingClass const * bldg = static_cast<BuildingClass const *>(LinkedTo->NavCom);
		if (bldg->Class != NULL && bldg->Class->IsAerialRefinery) {
			dock_landing = true;
			to = bldg->Docking_Coord();
		}
	}
	Fly_To(to, dock_landing, false);
}


void STDMETHODCALLTYPE AirHarvLocomotionClass::Stop_Moving(void)
{
	if (LinkedTo == NULL || !IsMoving) {
		return;
	}
	if (CurrentState == AirHarv::STATE_PERCHED) {
		IsMoving = false;
		CurrentSpeed = 0.0;
		TargetSpeed = 0.0;
		return;
	}
	if (CurrentState == AirHarv::STATE_PRE_TAKEOFF && LinkedTo->HeightAGL <= 0) {
		IsMoving = false;
		HeadToCoord = COORD_NONE;
		CurrentSpeed = 0.0;
		TargetSpeed = 0.0;
		LocomotorHold hold(this);
		if (Piggybacker != NULL) {
			End_Piggyback(&LinkedTo->Locomotion);
		}
		return;
	}

	// Airborne: settle onto the nearest safe dry land cell instead of hanging over water.
	Coord resolved = COORD_NONE;
	if (Resolve_Ground_Landing_Spot(LinkedTo->PositionCoord, resolved)) {
		Fly_To(resolved, false, false);
	} else {
		IsHoldingHover = true;
		TargetSpeed = 0.0;
		CurrentState = AirHarv::STATE_HOVERING;
	}
}


boolean STDMETHODCALLTYPE AirHarvLocomotionClass::Process(void)
{
	if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->Strength <= 0) {
		IsMoving = false;
		CurrentSpeed = 0.0;
		TargetSpeed = 0.0;
		return false;
	}

	LocomotorHold hold(this);
	LayerType const prev_layer = In_Which_Layer();

	if (CurrentState == AirHarv::STATE_PERCHED) {
		Process_Perched();
		if (Is_Still_Owned() && LinkedTo != NULL && LinkedTo->IsActive && !LinkedTo->IsInLimbo && In_Which_Layer() != prev_layer) {
			Map.Submit(LinkedTo);
		}
		return false;
	}

	if (!IsMoving) {
		return false;
	}

	if (CurrentState != AirHarv::STATE_PRE_TAKEOFF) {
		Movement_AI();
		if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo) {
			return false;
		}
	}

	switch (CurrentState) {
		case AirHarv::STATE_PRE_TAKEOFF:
			Process_Pre_Takeoff();
			break;
		case AirHarv::STATE_ASCENDING:
			Process_Ascent();
			break;
		case AirHarv::STATE_CRUISING:
			Process_Cruise();
			break;
		case AirHarv::STATE_HOVERING:
			Process_Hover();
			break;
		case AirHarv::STATE_DESCENDING:
			Process_Descent();
			break;
		default:
			break;
	}

	if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo) {
		return false;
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
			LinkedTo->Revealed(PlayerPtr);
		}
	}

	if (In_Which_Layer() != prev_layer) {
		Map.Submit(LinkedTo);
	}
	return false;
}


void AirHarvLocomotionClass::Process_Pre_Takeoff(void)
{
	if (LinkedTo->StunDuration > 0 || !Is_Powered() || IonStormClass::Is_Ion_Storm_Active()) {
		return;
	}
	PreTakeoffTick++;
	if (PreTakeoffTick >= AirHarv::PRE_TAKEOFF_TICKS) {
		LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
		LinkedTo->IsOnBridge = false;
		TakeoffBaseZ = LinkedTo->PositionCoord.Z;
		FlightLevel = Effective_Cruise_Height();
		CurrentState = AirHarv::STATE_ASCENDING;
	}
}


BuildingClass * AirHarvLocomotionClass::Active_Aerial_Dock(void) const
{
	if (LinkedTo == NULL) {
		return NULL;
	}
	TechnoClass * contact = LinkedTo->Contact_With_Whom();
	if (contact != NULL && contact->RTTI == RTTI_BUILDING) {
		BuildingClass * b = static_cast<BuildingClass *>(contact);
		if (b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->Class != NULL && b->Class->IsAerialRefinery) {
			return b;
		}
	}
	if (LinkedTo->NavCom != NULL && LinkedTo->NavCom->RTTI == RTTI_BUILDING) {
		BuildingClass * b = static_cast<BuildingClass *>(LinkedTo->NavCom);
		if (b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->Class != NULL && b->Class->IsAerialRefinery) {
			return b;
		}
	}
	return NULL;
}


BuildingClass const * AirHarvLocomotionClass::Nearest_Blocking_Aerial_Refinery(Coord const & dest, BuildingClass const * ignore_dock) const
{
	if (LinkedTo == NULL || dest == COORD_NONE) {
		return NULL;
	}
	Coord const pos = LinkedTo->PositionCoord;
	BuildingClass const * best = NULL;
	int best_dist = 1024;
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || b == ignore_dock || !b->IsActive || b->IsInLimbo || b->Strength <= 0
			|| b->Class == NULL || !b->Class->IsAerialRefinery) {
			continue;
		}
		Coord const center = b->Center_Coord();
		int const d = Point2D(pos).Distance_To(Point2D(center));
		if (d >= best_dist) {
			continue;
		}
		Coord const pad = b->Docking_Coord();
		int wp_x = dest.X;
		int wp_y = dest.Y;
		if (AirHarv::Compute_Rig_Avoidance_Waypoint(pos.X, pos.Y, dest.X, dest.Y, center.X, center.Y, pad.X, pad.Y, wp_x, wp_y)) {
			best_dist = d;
			best = b;
		}
	}
	return best;
}


void AirHarvLocomotionClass::Process_Ascent(void)
{
	int const target_z = std::max(TakeoffBaseZ + Effective_Cruise_Height() / 2, Desired_Terrain_Clearance() + FlightLevel);
	int const climb_above_start = LinkedTo->PositionCoord.Z - TakeoffBaseZ;

	if (LinkedTo->PositionCoord.Z >= target_z) {
		CurrentState = AirHarv::STATE_CRUISING;
		return;
	}
	bool const from_elevated_dock = (TakeoffBaseZ > Map.Get_Height_GL(LinkedTo->PositionCoord) + 64);
	int const climb_delta = target_z - TakeoffBaseZ;
	int const vertical_gate = from_elevated_dock
		? std::min(AirHarv::DOCK_TAKEOFF_VERTICAL_LEPTONS, std::max(1, climb_delta))
		: (climb_delta / 4);
	if (climb_above_start >= vertical_gate && HeadToCoord != COORD_NONE) {
		Coord steer = HeadToCoord;
		if (BuildingClass const * blocker = Nearest_Blocking_Aerial_Refinery(HeadToCoord, IsDockLanding ? Active_Aerial_Dock() : NULL)) {
			Coord const center = blocker->Center_Coord();
			Coord const pad = blocker->Docking_Coord();
			int wp_x = HeadToCoord.X;
			int wp_y = HeadToCoord.Y;
			if (AirHarv::Compute_Rig_Avoidance_Waypoint(LinkedTo->PositionCoord.X, LinkedTo->PositionCoord.Y,
				HeadToCoord.X, HeadToCoord.Y, center.X, center.Y, pad.X, pad.Y, wp_x, wp_y)) {
				steer = Coord(wp_x, wp_y, LinkedTo->PositionCoord.Z);
			}
		}
		TargetSpeed = Effective_Speed();
		Facing.Set_Desired(DirType().Direction(LinkedTo->PositionCoord, steer));
	} else if (from_elevated_dock) {
		TargetSpeed = 0.0;
	}
}


void AirHarvLocomotionClass::Process_Cruise(void)
{
	Coord position = LinkedTo->PositionCoord;
	Coord steer = HeadToCoord;
	bool detouring = false;
	BuildingClass * dock = IsDockLanding ? Active_Aerial_Dock() : NULL;
	if (IsDockLanding && dock != NULL) {
		Coord const pad = dock->Docking_Coord();
		HeadToCoord = pad;
		TargetLandingZ = pad.Z;
		Coord const center = dock->Center_Coord();
		int wp_x = pad.X;
		int wp_y = pad.Y;
		detouring = AirHarv::Compute_Rig_Approach_Waypoint(
			position.X, position.Y, pad.X, pad.Y, center.X, center.Y, wp_x, wp_y);
		steer = Coord(wp_x, wp_y, position.Z);
	} else if (!IsDockLanding) {
		if (BuildingClass const * blocker = Nearest_Blocking_Aerial_Refinery(HeadToCoord, NULL)) {
			Coord const center = blocker->Center_Coord();
			Coord const pad = blocker->Docking_Coord();
			int wp_x = HeadToCoord.X;
			int wp_y = HeadToCoord.Y;
			detouring = AirHarv::Compute_Rig_Avoidance_Waypoint(
				position.X, position.Y, HeadToCoord.X, HeadToCoord.Y, center.X, center.Y, pad.X, pad.Y, wp_x, wp_y);
			steer = Coord(wp_x, wp_y, position.Z);
		}
	}

	Facing.Set_Desired(DirType().Direction(position, steer));

	int const distance = Point2D(position).Distance_To(Point2D(HeadToCoord));
	if (distance < 24) {
		CurrentSpeed = 0.0;
		TargetSpeed = 0.0;
		position.X = HeadToCoord.X;
		position.Y = HeadToCoord.Y;
		bool const down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->Set_Coord(position);
		LinkedTo->IsDown = down;

		if (IsHoldingHover) {
			CurrentState = AirHarv::STATE_HOVERING;
		} else {
			if (IsDockLanding && dock != NULL) {
				Coord const center = dock->Center_Coord();
				int const pad_dir256 = AirHarv::Pad_Landing_Dir256(HeadToCoord.X - center.X, HeadToCoord.Y - center.Y);
				Facing.Set_Desired(DirType(static_cast<Dir256>(pad_dir256)));
			}
			if (LinkedTo->TClass->AuxSound2 != VOC_NONE) {
				Sound_Effect(LinkedTo->TClass->AuxSound2, LinkedTo->PositionCoord);
			}
			CurrentState = AirHarv::STATE_DESCENDING;
		}
	} else if (detouring) {
		int const cur_d = static_cast<int>(Facing.Current().As_Dir256());
		int const want_d = static_cast<int>(DirType().Direction(position, steer).As_Dir256());
		bool const sharp_turn = !AirHarv::Is_Heading_Aligned_For_Dock(cur_d, want_d, 24);
		TargetSpeed = Effective_Speed() * (sharp_turn ? 0.45 : 0.78);
	} else if (distance < CELL_LEPTON / 2) {
		TargetSpeed = Effective_Speed() * 0.35;
	} else if (distance < CELL_LEPTON) {
		TargetSpeed = Effective_Speed() * 0.6;
	} else {
		TargetSpeed = Effective_Speed();
		FlightLevel = Effective_Cruise_Height();
	}
}


void AirHarvLocomotionClass::Process_Hover(void)
{
	TargetSpeed = 0.0;
	if (!IsHoldingHover && HeadToCoord != COORD_NONE) {
		if (Point2D(LinkedTo->PositionCoord).Distance_To(Point2D(HeadToCoord)) > 32) {
			CurrentState = AirHarv::STATE_CRUISING;
		} else {
			CurrentState = AirHarv::STATE_DESCENDING;
		}
	}
}


void AirHarvLocomotionClass::Process_Descent(void)
{
	if (IsDockLanding) {
		// Verify the aerial refinery we are landing on is still alive and accepts this craft.
		TechnoClass * contact = LinkedTo->Contact_With_Whom();
		BuildingClass * dock = (contact != NULL && contact->RTTI == RTTI_BUILDING)
			? static_cast<BuildingClass *>(contact)
			: NULL;
		bool const unit_passive = LinkedTo->House != NULL && LinkedTo->House->Class != NULL && LinkedTo->House->Class->IsMultiplayPassive;
		bool const dock_ok = dock != NULL && dock->IsActive && !dock->IsInLimbo && dock->Strength > 0
			&& AirHarv::Can_Dock_At_Aerial_Refinery(true, unit_passive, dock->Class->IsAerialRefinery, true, dock->House->Is_Ally(LinkedTo->House));
		if (!dock_ok) {
			IsDockLanding = false;
			IsHoldingHover = false;
			Stop_Moving();
			return;
		}

		Coord const pad = dock->Docking_Coord();
		Coord const center = dock->Center_Coord();
		HeadToCoord = pad;
		TargetLandingZ = pad.Z;
		int const pad_dir256 = AirHarv::Pad_Landing_Dir256(pad.X - center.X, pad.Y - center.Y);
		DirType const pad_dir(static_cast<Dir256>(pad_dir256));
		Facing.Set_Desired(pad_dir);
		bool const heading_aligned = AirHarv::Is_Heading_Aligned_For_Dock(
			static_cast<int>(Facing.Current().As_Dir256()), pad_dir256);

		if (heading_aligned && LinkedTo->PositionCoord.Z <= TargetLandingZ + 4) {
			LinkedTo->Mark(MARK_UP);
			LinkedTo->Set_Coord(pad);
			Facing.Set(pad_dir);
			LinkedTo->PrimaryFacing.Set(pad_dir);
			LinkedTo->Mark(MARK_DOWN);
			LinkedTo->Set_Speed(0.0);
			CurrentSpeed = 0.0;
			TargetSpeed = 0.0;
			CurrentWobble = 0.0;
			IsMoving = false;
			IsLanding = false;
			CurrentState = AirHarv::STATE_PERCHED;
			LinkedTo->NavCom = NULL;
			LinkedTo->Look();
			if (LinkedTo->Transmit_Message(RADIO_IM_IN, dock) != RADIO_ROGER) {
				LinkedTo->Assign_Mission(MISSION_UNLOAD);
			}
			if (Is_Still_Owned() && LinkedTo != NULL && LinkedTo->IsActive && !LinkedTo->IsInLimbo) {
				LinkedTo->Set_Mission_Timer(1);
			}
		}
		return;
	}

	// Ground landing on a Tiberium or clear land cell.
	Cell const dest_cell = HeadToCoord.As_Cell();
	CellClass * cellptr = &Map[dest_cell];
	bool const flooded = BadlandsFlood::Is_Closed(dest_cell) && !(cellptr->IsUnderBridge && cellptr->IsBridgeTraversable);
	if (flooded && IsLanding) {
		Mark_All_Occupation_Bits(MARK_UP);
		IsLanding = false;
	}
	bool const blocked = flooded || !Map.In_Local_Radar(dest_cell)
		|| cellptr->Is_Overlay_Elevated_Rail()
		|| cellptr->Land_Type() == LAND_WATER
		|| cellptr->Cell_Building() != NULL
		|| (cellptr->Cell_Unit() != NULL && cellptr->Cell_Unit() != LinkedTo);

	if (blocked && !IsLanding) {
		Coord alt = COORD_NONE;
		if (Resolve_Ground_Landing_Spot(HeadToCoord, alt)) {
			HeadToCoord = alt;
			TargetLandingZ = alt.Z;
			CurrentState = AirHarv::STATE_CRUISING;
			return;
		}
		IsHoldingHover = true;
		CurrentState = AirHarv::STATE_HOVERING;
		return;
	}

	if (!IsLanding) {
		IsLanding = true;
		LinkedTo->Set_Occupy_Bit(HeadToCoord);
	}

	int const deck_h = (cellptr->IsUnderBridge && !cellptr->Is_Overlay_Elevated_Rail())
		? cellptr->Bridge_Height_Leptons(HeadToCoord) : 0;
	int const ground_z = Map.Get_Height_GL(HeadToCoord) + deck_h;
	TargetLandingZ = ground_z;

	if (LinkedTo->PositionCoord.Z <= ground_z + 4) {
		Finish_Ground_Landing();
	}
}


void AirHarvLocomotionClass::Finish_Ground_Landing(void)
{
	FootClass * owner = LinkedTo;
	Coord landing = HeadToCoord;
	CellClass const & cell = Map[landing];
	int const ground_z = Map.Get_Height_GL(landing);
	bool const on_deck = cell.IsUnderBridge && !cell.Is_Overlay_Elevated_Rail();
	landing.Z = ground_z + (on_deck ? cell.Bridge_Height_Leptons(landing) : 0);

	owner->Set_Speed(0.0);
	owner->Mark(MARK_UP);
	owner->Set_Coord(landing);
	owner->IsOnBridge = on_deck;
	owner->Mark(MARK_DOWN);

	HeadToCoord = COORD_NONE;
	IsMoving = false;
	IsLanding = false;
	IsDockLanding = false;
	IsHoldingHover = false;
	CurrentSpeed = 0.0;
	TargetSpeed = 0.0;
	CurrentWobble = 0.0;

	if (Piggybacker != NULL) {
		End_Piggyback(&owner->Locomotion);
		if (owner->Locomotion != NULL) {
			owner->Locomotion->Force_New_Slope(cell.Ramp);
		}
	}

	owner->NavCom = NULL;
	owner->Per_Cell_Process(PCP_END);
	if (owner->IsActive && !owner->IsInLimbo && !owner->IsFalling) {
		owner->Set_Mission_Timer(1);
		owner->Look();
		Map.Submit(owner);
	}
}


void AirHarvLocomotionClass::Process_Perched(void)
{
	// Keep the craft locked to its rig's helipad. If the rig disappeared or no longer accepts us, lift off.
	bool const unit_passive = LinkedTo->House != NULL && LinkedTo->House->Class != NULL && LinkedTo->House->Class->IsMultiplayPassive;
	TechnoClass * contact = LinkedTo->Contact_With_Whom();
	BuildingClass * dock = (contact != NULL && contact->RTTI == RTTI_BUILDING)
		? static_cast<BuildingClass *>(contact)
		: NULL;

	if (dock != NULL && dock->IsActive && !dock->IsInLimbo && dock->Strength > 0
		&& AirHarv::Can_Dock_At_Aerial_Refinery(true, unit_passive, dock->Class->IsAerialRefinery, true, dock->House->Is_Ally(LinkedTo->House))) {
		return;
	}

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0
			|| !AirHarv::Can_Dock_At_Aerial_Refinery(true, unit_passive, b->Class->IsAerialRefinery, true, b->House->Is_Ally(LinkedTo->House))) {
			continue;
		}
		if (Point2D(b->Docking_Coord()).Distance_To(Point2D(LinkedTo->PositionCoord)) <= 96) {
			return;
		}
	}

	// Only auto-evacuate if sitting over water with no allied rig beneath.
	if (Map.Is_Valid(LinkedTo->Get_Coord().As_Cell()) && Map[LinkedTo->Get_Coord()].Land_Type() == LAND_WATER) {
		IsDockLanding = false;
		Coord safe = COORD_NONE;
		if (Resolve_Ground_Landing_Spot(LinkedTo->PositionCoord, safe)) {
			Fly_To(safe, false, false);
		} else {
			TakeoffBaseZ = LinkedTo->PositionCoord.Z;
			CurrentState = AirHarv::STATE_ASCENDING;
			IsHoldingHover = true;
			IsMoving = true;
		}
	}
}


void AirHarvLocomotionClass::Movement_AI(void)
{
	bool const need_to_mark = (CurrentState != AirHarv::STATE_HOVERING && CurrentState != AirHarv::STATE_CRUISING);
	bool const was_down = LinkedTo->IsDown;

	LinkedTo->Mark(MARK_UP);

	Facing.Set_ROT(Effective_Turn_Rate());
	int const effective_speed = Effective_Speed();
	double const effective_accel = Effective_Acceleration();
	double const effective_climb = Effective_Climb();

	if (TargetSpeed > CurrentSpeed) {
		CurrentSpeed = std::min<double>(CurrentSpeed + effective_accel, static_cast<double>(effective_speed));
	} else if (TargetSpeed < CurrentSpeed) {
		CurrentSpeed = std::max(0.0, CurrentSpeed - effective_accel * 1.5);
	}
	LinkedTo->Set_Speed(JumpjetConfig::Speed_Fraction(CurrentSpeed, effective_speed));

	double const wobble_step = Effective_Wobble_Step();
	if ((CurrentState == AirHarv::STATE_HOVERING || CurrentState == AirHarv::STATE_CRUISING) && wobble_step > 0.0) {
		CurrentWobble += wobble_step;
	} else {
		CurrentWobble = 0.0;
	}

	int desired_z = TargetLandingZ;
	if (CurrentState == AirHarv::STATE_DESCENDING) {
		desired_z = TargetLandingZ;
		if (IsDockLanding) {
			if (BuildingClass const * dock = Active_Aerial_Dock()) {
				Coord const pad = dock->Docking_Coord();
				Coord const center = dock->Center_Coord();
				int const pad_dir256 = AirHarv::Pad_Landing_Dir256(pad.X - center.X, pad.Y - center.Y);
				Facing.Set_Desired(DirType(static_cast<Dir256>(pad_dir256)));
				if (!AirHarv::Is_Heading_Aligned_For_Dock(static_cast<int>(Facing.Current().As_Dir256()), pad_dir256)) {
					desired_z = std::max(LinkedTo->PositionCoord.Z, TargetLandingZ + AirHarv::DOCK_ALIGN_HOLD_LEPTONS);
				}
			}
		}
	} else {
		int const wobble = static_cast<int>(std::sin(CurrentWobble) * Effective_Wobble_Deviation());
		int const clearance = Desired_Terrain_Clearance();
		desired_z = std::max(TakeoffBaseZ + FlightLevel / 2, clearance + FlightLevel) + wobble;
	}

	int z = LinkedTo->PositionCoord.Z;
	int const step = std::max(1, static_cast<int>(std::lround(effective_climb)));
	if (z < desired_z) {
		z = std::min(desired_z, z + step);
	} else if (z > desired_z) {
		z = std::max(desired_z, z - step);
	}
	LinkedTo->Height = z;

	Coord new_coord = Move_Coord(LinkedTo->PositionCoord, Facing.Current(), CurrentSpeed);
	new_coord.Z = z;
	LinkedTo->Set_Coord(new_coord);
	LinkedTo->PrimaryFacing.Set(Facing.Current());

	// Shimmer cloaked objects beneath the flight path.
	int const rad = JumpjetConfig::Effective_Cloak_Detection_Radius(
		LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetCloakDetectionRadius : JumpjetConfig::UNSET_INT,
		Rule->JumpjetCloakDetectionRadius);
	Cell const center = new_coord.As_Cell();
	for (int y = -rad; y <= rad; y++) {
		for (int x = -rad; x <= rad; x++) {
			Cell const c = center + Cell(static_cast<short>(x), static_cast<short>(y));
			if (!Map.Is_Valid(c)) {
				continue;
			}
			CellClass * cellptr = &Map[c];
			for (int bridge = 0; bridge < 2; bridge++) {
				for (ObjectClass * occ = cellptr->Cell_Occupier(bridge != 0); occ != NULL; occ = occ->Next) {
					if (TechnoClass * tech = dynamic_cast<TechnoClass *>(occ)) {
						tech->Do_Shimmer();
					}
				}
			}
		}
	}

	if (Map.Is_Valid(center)) {
		if (BuildingClass * bldg = Map[center].Cell_Building()) {
			if (bldg->Class->IsFirestormWall && bldg->House->FirestormDefenseActivated) {
				bldg->Crossing_Firestorm(LinkedTo, true);
			}
		}
	}

	if (need_to_mark) {
		LinkedTo->Mark(MARK_DOWN);
	} else {
		LinkedTo->IsDown = was_down;
	}
}


int AirHarvLocomotionClass::Desired_Terrain_Clearance(void) const
{
	Coord coord = LinkedTo->PositionCoord;
	int height = Map.Is_Valid(coord.As_Cell()) ? Map[coord].Occupier_Height() : 0;
	if (Map.Is_Valid(coord.As_Cell()) && Map[coord].IsUnderBridge) {
		height += Map[coord].Bridge_Height_Leptons(coord);
	}
	if (CurrentSpeed > 0.0) {
		Cell const ahead = Adjacent_Cell(coord.As_Cell(), static_cast<FacingType>(Facing.Current().As_Dir8()));
		if (Map.Is_Valid(ahead)) {
			int adj = Map[ahead].Occupier_Height();
			if (Map[ahead].IsUnderBridge) {
				adj += Map[ahead].Bridge_Height_Leptons(ahead.As_Coord());
			}
			height = std::max(height, adj);
		}
	}
	return height;
}


int AirHarvLocomotionClass::Surface_Z_Below(Coord const & at) const
{
	if (LinkedTo == NULL) {
		return 0;
	}
	if (IsDockLanding && HeadToCoord != COORD_NONE
		&& Point2D(at).Distance_To(Point2D(HeadToCoord)) <= AirHarv::PAD_SURFACE_RADIUS_LEPTONS) {
		return TargetLandingZ;
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0
			|| b->Class == NULL || !b->Class->IsAerialRefinery) {
			continue;
		}
		Coord const pad = b->Docking_Coord();
		if (at.Z >= pad.Z - 32
			&& Point2D(at).Distance_To(Point2D(pad)) <= AirHarv::PAD_SURFACE_RADIUS_LEPTONS) {
			return pad.Z;
		}
	}
	int z = Map.Get_Height_GL(at);
	if (Map.Is_Valid(at.As_Cell()) && Map[at].IsUnderBridge) {
		int const deck_h = Map[at].Bridge_Height_Leptons(at);
		if (deck_h > 0 && at.Z >= z + deck_h) {
			z += deck_h;
		}
	}
	return z;
}


int AirHarvLocomotionClass::Pose_Frame(void) const
{
	int const above = LinkedTo != NULL ? std::max(0, LinkedTo->PositionCoord.Z - Surface_Z_Below(LinkedTo->PositionCoord)) : 0;
	return AirHarv::Flight_Pose_Frame(CurrentState, PreTakeoffTick, above, false, false);
}


float AirHarvLocomotionClass::Downwash_Strength(void) const
{
	int const above = LinkedTo != NULL ? std::max(0, LinkedTo->PositionCoord.Z - Surface_Z_Below(LinkedTo->PositionCoord)) : 0;
	return AirHarv::Downwash_Intensity(CurrentState, above);
}


int AirHarvLocomotionClass::Effective_Turn_Rate(void) const
{
	return JumpjetConfig::Effective_Turn_Rate(
		LinkedTo != NULL && LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetTurnRate : JumpjetConfig::UNSET_INT,
		Rule->JumpjetTurnRate);
}


int AirHarvLocomotionClass::Effective_Speed(void) const
{
	return JumpjetConfig::Effective_Speed(
		LinkedTo != NULL && LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetSpeed : JumpjetConfig::UNSET_INT,
		Rule->JumpjetSpeed);
}


double AirHarvLocomotionClass::Effective_Climb(void) const
{
	return JumpjetConfig::Effective_Climb(
		LinkedTo != NULL && LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetClimb : JumpjetConfig::UNSET_DOUBLE,
		Rule->JumpjetClimb);
}


int AirHarvLocomotionClass::Effective_Cruise_Height(void) const
{
	return JumpjetConfig::Effective_Cruise_Height(
		LinkedTo != NULL && LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetCruiseHeight : JumpjetConfig::UNSET_INT,
		Rule->JumpjetCruiseHeight);
}


double AirHarvLocomotionClass::Effective_Acceleration(void) const
{
	return JumpjetConfig::Effective_Acceleration(
		LinkedTo != NULL && LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetAcceleration : JumpjetConfig::UNSET_DOUBLE,
		Rule->JumpjetAcceleration);
}


double AirHarvLocomotionClass::Effective_Wobble_Step(void) const
{
	bool const no_wobble = LinkedTo != NULL && LinkedTo->TClass != NULL && LinkedTo->TClass->IsJumpjetNoWobbles;
	return JumpjetConfig::Wobble_Step(
		no_wobble,
		LinkedTo != NULL && LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetWobblesPerSecond : JumpjetConfig::UNSET_DOUBLE,
		Rule->JumpjetWobblesPerSecond);
}


int AirHarvLocomotionClass::Effective_Wobble_Deviation(void) const
{
	bool const no_wobble = LinkedTo != NULL && LinkedTo->TClass != NULL && LinkedTo->TClass->IsJumpjetNoWobbles;
	return JumpjetConfig::Effective_Wobble_Deviation(
		no_wobble,
		LinkedTo != NULL && LinkedTo->TClass != NULL ? LinkedTo->TClass->JumpjetWobbleDeviation : JumpjetConfig::UNSET_INT,
		Rule->JumpjetWobbleDeviation);
}
