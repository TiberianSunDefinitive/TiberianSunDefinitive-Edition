/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "wheel.h"

#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "ilocos.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "overlay.h"
#include "overlay.hh"
#include "overtype.h"
#include "railtraffic.h"
#include "reversemove.h"
#include "roadtraffic.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "tag.h"
#include "tube.hh"
#include "unit.h"
#include "unittype.h"
#include "vehicledynamics.h"
#include "wheelturn.h"

#include <algorithm>
#include <cassert>


namespace
{
	// Car-mode tuning, in leptons and leptons per tick.
	constexpr int FULL_SPEED_RADIUS = WheeledTurn::CAR_FULL_SPEED_RADIUS;	// Turns at least this wide are taken at full speed.
	constexpr int CORNER_FLOOR_Q8 = WheeledTurn::CAR_CORNER_FLOOR_Q8;		// Keep crisp cornering speed on tight bends.
	constexpr int STOP_DISTANCE = WheeledTurn::CAR_STOP_DISTANCE;			// Distance a car needs to stop from full speed.
	constexpr int LOOKAHEAD_STEP = 8;
	constexpr int SHARP_TURN = 0x4000;			// Turns wider than 90 degrees are not driven as a curve.
	constexpr int STANDING_TURN = 0x2000;		// A standing turn wider than 45 degrees uses a three-point turn.
	constexpr int REBUILD_RADIUS = 160;			// A curve rebuilt part way along a step turns no tighter than this at its end.
	constexpr int PASS_TURN = 0x6000;			// Corners up to 135 degrees are driven through on an arc.
	constexpr int HOOK_TURN = 0x5000;			// A move starting 112.5 degrees or more off the hull may back into its first cell...
	constexpr int HOOK_EXIT = 0x3000;			// ...when the route then turns no more than 67.5 degrees off that step's line.
	constexpr int TURN_SLACK = 0x0200;			// A hull this close to a turn limit counts as within it.
	constexpr int U_TURN_BEHIND = 0x6000;		// A first step within 45 degrees of straight behind may become a U-turn...
	constexpr int U_TURN_FLOOR_Q8 = 96;		// A U-turn's hairpin may slow to under 40% speed.
	constexpr int U_TURN_AIM = 0x0800;			// ...when the hull points within 11.25 degrees of one of the eight directions.
	constexpr int TINY_TURN = 0x0B00;			// Facing changes below about 15 degrees keep the stock turn.
	constexpr int AIM_ARRIVAL = 0x3000;			// A stop may arrive up to 67.5 degrees off its step to face a target.
	constexpr int CAR_PIVOT_RADIUS = 28;		// A car pivots about its front axle.

	CarPath::Vec2 To_Vec(Coord const & coord)
	{
		return(CarPath::Vec2{coord.X, coord.Y});
	}

	Coord Cell_Centre_Coord(Coord const & coord)
	{
		return(Coord((coord.X / CELL_LEPTON_W) * CELL_LEPTON_W + CELL_LEPTON_W / 2, (coord.Y / CELL_LEPTON_H) * CELL_LEPTON_H + CELL_LEPTON_H / 2, coord.Z));
	}

	int Corner_Frac_Q8(int radius, int floor_q8 = CORNER_FLOOR_Q8)
	{
		std::int64_t const frac = CarPath::Isqrt(std::int64_t(std::max(0, radius)) * 65536 / FULL_SPEED_RADIUS);
		return(static_cast<int>(std::clamp<std::int64_t>(frac, floor_q8, 256)));
	}

	void Wheeled_Surface_And_Mass_Q8(FootClass const * linked, int & out_mu_q8, int & out_eff_weight_q8)
	{
		out_mu_q8 = VehicleDynamics::Q8;
		out_eff_weight_q8 = VehicleDynamics::Q8;
		if (linked == nullptr || linked->TClass == nullptr) {
			return;
		}
		int const base_w_q8 = static_cast<int>(std::lround(static_cast<double>(linked->TClass->Weight) * VehicleDynamics::Q8));
		int cargo_fill_q8 = 0;
		bool is_harv = false;
		bool is_trans = false;
		if (linked->RTTI == RTTI_UNIT) {
			UnitClass const * u = static_cast<UnitClass const *>(linked);
			if (u->Class != nullptr) {
				is_harv = u->Class->IsToHarvest;
				is_trans = (u->Class->Max_Passengers() > 0);
				if (is_harv && u->Class->Capacity > 0) {
					cargo_fill_q8 = std::clamp((u->Storage.Get_Total_Amount() * VehicleDynamics::Q8) / u->Class->Capacity, 0, VehicleDynamics::Q8);
				} else if (is_trans) {
					cargo_fill_q8 = std::clamp((u->Cargo.Total_Size() * VehicleDynamics::Q8) / u->Class->Max_Passengers(), 0, VehicleDynamics::Q8);
				}
			}
		}
		out_eff_weight_q8 = VehicleDynamics::Effective_Weight_Q8(base_w_q8, cargo_fill_q8, is_harv, is_trans);

		int wetness = 0;
		int snow = 0;
		if (IonStormClass::Weather_Is_Active()) {
			wetness = IonStormClass::Sim_Wetness();
			snow = IonStormClass::Sim_Snow_Cover();
		}
		VehicleDynamics::SurfaceKind surf = VehicleDynamics::SurfaceKind::Clear;
		if (linked->IsOnBridge) {
			surf = VehicleDynamics::SurfaceKind::Road;
		} else {
			LandType const land = Map[linked->PositionCoord].Land_Type();
			if (land == LAND_ROAD || land == LAND_TUNNEL) {
				surf = VehicleDynamics::SurfaceKind::Road;
			} else if (land == LAND_ICE) {
				surf = VehicleDynamics::SurfaceKind::Ice;
			} else if (land == LAND_ROUGH || land == LAND_BEACH || land == LAND_WEEDS) {
				surf = VehicleDynamics::SurfaceKind::Rough;
			} else if (wetness > 250 || snow > 250) {
				surf = VehicleDynamics::SurfaceKind::MudOrSnow;
			}
		}
		out_mu_q8 = VehicleDynamics::Surface_Friction_Q8(surf, wetness, snow);
	}

	// Mirrors only the cell-trigger and active laser-fence checks from FootClass::Per_Cell_Process(PCP_END)
	// so a curved step never runs full end-of-cell side effects (deploy, capture, transport entry) mid-curve.
	void Fire_Intermediate_Cell_Triggers(FootClass * unit, Cell const & cell)
	{
		if (unit == nullptr || !unit->IsActive || unit->IsInLimbo || !Map.In_Radar(cell)) {
			return;
		}
		CellClass * cellptr = &Map[cell];
		bool const is_ambient = (unit->RTTI == RTTI_UNIT && (RoadTraffic::Is_Managed_Unit(unit->Fetch_ID()) || RailTraffic::Is_Managed_Unit(unit->Fetch_ID())))
			|| (unit->RTTI == RTTI_INFANTRY && RoadTraffic::Is_Managed_Infantry(unit->Fetch_ID()));
		if (unit->Cloak != CLOAKED && !is_ambient) {
			TagClass * tag = cellptr->Tag;
			int const x = cell.X;
			int const y = cell.Y;
			if (((!cellptr->IsUnderBridge && !cellptr->WasUnderBridge) || unit->IsOnBridge) && tag != nullptr) {
				tag->Spring(TEVENT_PLAYER_ENTERED, unit, cell);
				if (!unit->IsActive || unit->IsInLimbo) {
					return;
				}
			}
			if (cellptr->IsHorizontalLine) {
				for (int index = 0; index < Map.MapRect.Width; index++) {
					tag = Map[Cell(index + Map.MapRect.X, y)].Tag;
					if (tag != nullptr && tag->Is_Cross_Horizontal()) {
						tag->Spring(TEVENT_CROSS_HORIZONTAL, unit, cell);
						if (!unit->IsActive || unit->IsInLimbo) {
							return;
						}
					}
				}
			}
			if (cellptr->IsVerticalLine) {
				for (int index = 0; index < Map.MapRect.Height; index++) {
					tag = Map[Cell(x, index + Map.MapRect.Y)].Tag;
					if (tag != nullptr && tag->Is_Cross_Vertical()) {
						tag->Spring(TEVENT_CROSS_VERTICAL, unit, cell);
						if (!unit->IsActive || unit->IsInLimbo) {
							return;
						}
					}
				}
			}
			for (MapTriggerID = 0; MapTriggerID < MapTags.Count(); MapTriggerID++) {
				tag = MapTags[MapTriggerID];
				if (tag != nullptr && tag->Is_Enters_Zone()) {
					if (Map.Is_Same_Cell_Zone(tag->Get_Position(), cell, unit->TClass->MZone, Map[tag->Get_Position()].IsUnderBridge, unit->Is_Moving_Onto_Bridge())) {
						tag->Spring(TEVENT_ENTERS_ZONE, unit, cell);
						if (!unit->IsActive || unit->IsInLimbo) {
							return;
						}
					}
				}
			}
		}
		BuildingClass * building = cellptr->Cell_Building();
		if (building != nullptr && building->Class->IsLaserFence && building->LaserFenceFrame < 8) {
			RTTIType const rtti = unit->RTTI;
			if (rtti > RTTI_NONE && (rtti <= RTTI_AIRCRAFT || rtti == RTTI_INFANTRY) && unit->Strength > 0) {
				unit->Take_Damage(unit->Strength, 0, Rule->C4Warhead, building, true, true);
			}
		}
	}
}


void WheeledLocomotionClass::Clear_Transient_Turn_State(void)
{
	HasSeg = false;
	SegDistance = 0;
	SegSpeedRem = 0;
	SegHeadTo = COORD_NONE;
	SegNext = FACING_NONE;
	SegReverse = false;
	SegStarted = false;
	CarOwnsTrack = false;
	AutoReverseCell = NULL;
	InTurn = false;
	Kind = TurnKind::THREE_POINT;
	TurnLeg = 0;
	TurnDistance = 0;
	PivotTick = 0;
	PivotTicks = 0;
	PivotRadius = 0;
	SegToCentre = true;
	SegDestNone = false;
	LastStep = FACING_NONE;
	Hook = false;
	UTurnSteps = 0;
	UTurnArrive16 = 0;
	UTurnCross = FACING_NONE;
	LastIntermediateTriggerCell = CELL_NONE;
}


HRESULT STDMETHODCALLTYPE WheeledLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) {
		return(E_POINTER);
	}

	*retval = CLSID_WheeledLocomotion;
	return(S_OK);
}


void WheeledLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);
	auto serialize_curve = [&stream](CarPath::Curve & curve) {
		for (int i = 0; i < 4; i++) {
			stream.Serialize(curve.P[i].X);
			stream.Serialize(curve.P[i].Y);
		}
		stream.Serialize(curve.Order);
		stream.Serialize(curve.Reverse);
		stream.Serialize(curve.Length);
		for (int i = 0; i <= CarPath::LUT_STEPS; i++) {
			stream.Serialize(curve.Lut[i]);
		}
	};
	if (stream.Version() >= SaveStamps::Audit_State_And_CRC) {
		for (int i = 0; i < 2; i++) {
			serialize_curve(Seg.Leg[i]);
		}
		stream.Serialize(Seg.Count);
		stream.Serialize(Seg.Length);
		stream.Serialize(Seg.From_Cell.X);
		stream.Serialize(Seg.From_Cell.Y);
		stream.Serialize(Seg.To_Cell.X);
		stream.Serialize(Seg.To_Cell.Y);
		stream.Serialize(SegOrigin.X);
		stream.Serialize(SegOrigin.Y);
		stream.Serialize(SegDistance);
		stream.Serialize(SegSpeedRem);
		stream.Serialize(HasSeg);
		stream.Serialize(SegHeadTo);
		stream.Serialize(SegNext);
		stream.Serialize(SegReverse);
		stream.Serialize(SegStarted);
		stream.Serialize(CarOwnsTrack);
		stream.Serialize(SegToCentre);
		stream.Serialize(SegDestNone);
		stream.Serialize(LastStep);
		stream.Serialize(Hook);
		stream.Serialize(HookHull16);
		stream.Serialize(UTurnSteps);
		stream.Serialize(UTurnArrive16);
		stream.Serialize(UTurnCross);
		for (int i = 0; i < 3; i++) {
			serialize_curve(Turn.Leg[i]);
		}
		stream.Serialize(Turn.Count);
		stream.Serialize(Kind);
		Cell auto_rev_cell = (AutoReverseCell != nullptr) ? AutoReverseCell->CellID : CELL_NONE;
		stream.Serialize(auto_rev_cell);
		if (stream.Is_Loading()) {
			AutoReverseCell = (auto_rev_cell != CELL_NONE && Map.In_Radar(auto_rev_cell)) ? &Map[auto_rev_cell] : nullptr;
			InMoveStart = false;
			LastIntermediateTriggerCell = CELL_NONE;
		}
		if (stream.Version() >= SaveStamps::Turns_Posts_Pads) {
			stream.Serialize(InTurn);
			stream.Serialize(TurnLeg);
			stream.Serialize(TurnDistance);
			stream.Serialize(TurnTarget16);
			stream.Serialize(PivotFrom16);
			stream.Serialize(PivotTicks);
			stream.Serialize(PivotTick);
			stream.Serialize(PivotRadius);

			// The legs driven are the ones the turn has.
			if (stream.Is_Loading() && InTurn && Kind != TurnKind::PIVOT
				&& (Turn.Count < 1 || Turn.Count > int(ARRAY_SIZE(Turn.Leg)) || TurnLeg < 0 || TurnLeg >= Turn.Count)) {
				InTurn = false;
			}
		}
	} else if (stream.Is_Loading()) {
		Clear_Transient_Turn_State();

		// A straight step saved part way along is finished as a car step, rebuilt from where the car stands.
		if (Car_Mode_Allowed() && TrackNumber >= 0 && TrackNumber < FACING_COUNT * FACING_COUNT && !IsOnShortTrack
			&& (TrackControl[TrackNumber].Track == 1 || TrackControl[TrackNumber].Track == 2)) {
			CarOwnsTrack = true;
			SegStarted = TrackIndex > 0;
		}
	}
}


bool WheeledLocomotionClass::Car_Mode_Allowed(void)
{
	return(Rulesets::Is_Definitive());
}


bool WheeledLocomotionClass::Use_Car_Turning(void) const
{
	if (!Car_Mode_Allowed() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo) {
		return(false);
	}
	if (LinkedTo->CurrentTube >= TUBE_FIRST || LinkedTo->HeightAGL > 0 || LinkedTo->IsFalling
		|| LinkedTo->TClass->IsTrain || LinkedTo->IsTethered) {
		return(false);
	}
	// A track the car itself did not start (a factory exit, a refinery dock) runs as stock.
	if (TrackNumber != -1 && !Is_Normal_Movement_Track(TrackNumber)) {
		return(false);
	}
	return(true);
}


void STDMETHODCALLTYPE WheeledLocomotionClass::Do_Turn(DirType coord)
{
	assert(LinkedTo->IsActive);

	if (TrackNumber == -1 && LinkedTo->CurrentTube < TUBE_FIRST && !LinkedTo->IsInLimbo && LinkedTo->HeightAGL == 0) {
		FacingType const cur_face = LinkedTo->PrimaryFacing.Current().As_Dir8();
		int const cur16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
		int const want16 = coord.As_Int() & 0xFFFF;

		if (Use_Car_Turning()) {
			int const delta = CarPath::Delta16(cur16, want16);
			bool drives_aim_turn = false;
			if (!InMoveStart && Can_Back_And_Fill() && LinkedTo != NULL && LinkedTo->RTTI == RTTI_UNIT) {
				UnitTypeClass const * ut = static_cast<UnitClass const *>(LinkedTo)->Class;
				if (ut != NULL && (!ut->IsTurretEquipped || ut->IsLockTurret) && ut->TurretArc > 0) {
					int const cone = std::max(STANDING_TURN, ReverseMove::Arc_From_Degrees(ut->TurretArc));
					drives_aim_turn = std::abs(delta) > cone;
				}
			}
			if (((InMoveStart && std::abs(delta) > STANDING_TURN) || drives_aim_turn) && Can_Back_And_Fill()) {
				Coord const centre = LinkedTo->PositionCoord;
				CarPath::ThreePointTurn const turn = CarPath::Plan_Fitted_Three_Point_Turn(To_Vec(centre), cur16, want16);
				if (turn.Count > 0) {
					if (Book_Own_Cell(centre)) {
						Turn = turn;
						Kind = TurnKind::THREE_POINT;
						TurnLeg = 0;
						TurnDistance = 0;
						TurnTarget16 = want16;
						InTurn = true;
						LinkedTo->PrimaryFacing.Set_Desired(LinkedTo->PrimaryFacing.Current());
						return;
					}
					if (!LinkedTo->IsActive) {
						return;
					}
				}
			}

			// Every other turn on the spot (aiming a fixed gun, a script, a motorcycle) pivots in the stock turn time.
			if (std::abs(delta) > TINY_TURN) {
				if (Start_Pivot(want16)) {
					return;
				}
				if (!LinkedTo->IsActive) {
					return;
				}
			}
		} else {
			FacingType const next_face = WheeledTurn::Next_Short_Track_Facing(cur16, want16);
			if (next_face != FACING_NONE && next_face != cur_face) {
				int const track_index = WheeledTurn::Short_Track_Control_Index(cur_face, next_face);
				if (track_index >= 0 && track_index < ARRAY_SIZE(TrackControl) && TrackControl[track_index].StartTrack != 0) {
					if (Start_Short_Track(track_index, LinkedTo->PositionCoord)) {
						return;
					}
					if (!LinkedTo->IsActive) {
						return;
					}
				}
			}
		}
	}

	BASECLASS::Do_Turn(coord);
}


/*
 * A facing set straight on a stationary car's hull (a fixed gun aiming, a script, an unload) is
 * driven as a pivot instead of a turn on the spot. When the pivot cannot be booked the stock turn
 * carries on.
 */
boolean STDMETHODCALLTYPE WheeledLocomotionClass::Process(void)
{
	if (TrackNumber == -1 && !InMoveStart && LinkedTo != NULL && LinkedTo->IsActive && !LinkedTo->IsInLimbo
		&& LinkedTo->PrimaryFacing.Is_Rotating() && LinkedTo->StunDuration <= 0 && Use_Car_Turning()) {
		int const cur16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
		int const want16 = LinkedTo->PrimaryFacing.Desired().As_Int() & 0xFFFF;

		// The whole turn decides, not what is left of it: the stock turn may already have stepped once.
		if (std::abs(static_cast<short>(LinkedTo->PrimaryFacing.Turn_Arc())) > TINY_TURN && cur16 != want16) {
			LocomotorHold hold(this);
			bool started_turn = false;
			int const delta = CarPath::Delta16(cur16, want16);
			if (Can_Back_And_Fill() && LinkedTo->RTTI == RTTI_UNIT) {
				UnitTypeClass const * ut = static_cast<UnitClass const *>(LinkedTo)->Class;
				if (ut != NULL && (!ut->IsTurretEquipped || ut->IsLockTurret) && ut->TurretArc > 0) {
					int const cone = std::max(STANDING_TURN, ReverseMove::Arc_From_Degrees(ut->TurretArc));
					if (std::abs(delta) > cone) {
						Coord const centre = LinkedTo->PositionCoord;
						CarPath::ThreePointTurn const turn = CarPath::Plan_Fitted_Three_Point_Turn(To_Vec(centre), cur16, want16);
						if (turn.Count > 0 && Book_Own_Cell(centre)) {
							Turn = turn;
							Kind = TurnKind::THREE_POINT;
							TurnLeg = 0;
							TurnDistance = 0;
							TurnTarget16 = want16;
							InTurn = true;
							LinkedTo->PrimaryFacing.Set_Desired(LinkedTo->PrimaryFacing.Current());
							started_turn = true;
						} else if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive) {
							return(false);
						}
					}
				}
			}
			if (!started_turn) {
				Start_Pivot(want16);
			}
			if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive) {
				return(false);
			}
		}
	}
	return(BASECLASS::Process());
}


int WheeledLocomotionClass::Pivot_Radius(void) const
{
	return(CAR_PIVOT_RADIUS);
}


// Books the vehicle's own cell with a short track, which the car-mode turns then drive themselves.
bool WheeledLocomotionClass::Book_Own_Cell(Coord const & centre)
{
	FacingType const cur_face = LinkedTo->PrimaryFacing.Current().As_Dir8();
	for (int i = 0; i < FACING_COUNT; i++) {
		int const idx = WheeledTurn::Short_Track_Control_Index(cur_face, static_cast<FacingType>(i));
		if (TrackControl[idx].StartTrack != 0) {
			return(Start_Short_Track(idx, centre));
		}
	}
	return(false);
}


bool WheeledLocomotionClass::Start_Pivot(int want16)
{
	int const cur16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
	int const delta = CarPath::Delta16(cur16, want16);
	if (delta == 0 || !Book_Own_Cell(LinkedTo->PositionCoord)) {
		return(false);
	}
	Kind = TurnKind::PIVOT;
	PivotFrom16 = cur16;
	PivotTicks = CarPath::Pivot_Ticks(delta, LinkedTo->TClass->ROT);
	PivotTick = 0;
	Coord const cell_centre = Cell_Centre_Coord(LinkedTo->PositionCoord);
	int const room_x = CarPath::HALF_CELL - 4 - std::abs(LinkedTo->PositionCoord.X - cell_centre.X);
	int const room_y = CarPath::HALF_CELL - 4 - std::abs(LinkedTo->PositionCoord.Y - cell_centre.Y);
	PivotRadius = std::clamp(Pivot_Radius(), 0, std::max(0, std::min(room_x, room_y)));
	TurnTarget16 = want16;
	InTurn = true;
	LinkedTo->PrimaryFacing.Set(DirType(cur16));
	return(true);
}


bool WheeledLocomotionClass::Drive_Pivot(bool just_started)
{
	if (!just_started) {
		PivotTick++;
	}
	if (PivotTick < PivotTicks) {
		int const t = (PivotTick * CarPath::T_ONE) / std::max(1, PivotTicks);
		return(!Move_To_Pose(CarPath::Pivot_Pose(To_Vec(HeadToCoord), PivotFrom16, TurnTarget16, t, PivotRadius), false));
	}
	return(Finish_Turn());
}


void STDMETHODCALLTYPE WheeledLocomotionClass::Stop_Moving(void)
{
	// A car brakes into the cell it is entering (Allowed_Speed_Q8) instead of cutting to a crawl.
	bool const car = Use_Car_Turning() && !IsOnShortTrack;
	double const target = TargetSpeed;
	BASECLASS::Stop_Moving();
	if (car) {
		TargetSpeed = target;
	}
	if (TrackNumber == -1) {
		Clear_Transient_Turn_State();
	}
}


void STDMETHODCALLTYPE WheeledLocomotionClass::Force_Track(int track, Coord coord)
{
	Clear_Transient_Turn_State();
	BASECLASS::Force_Track(track, coord);
}


boolean STDMETHODCALLTYPE WheeledLocomotionClass::Will_Jump_Tracks(void)
{
	if (Use_Car_Turning()) {
		return(false);
	}
	return(BASECLASS::Will_Jump_Tracks());
}


bool WheeledLocomotionClass::Should_Jump_Tracks(void) const
{
	return(true);
}


void WheeledLocomotionClass::On_Track_Started(void)
{
	HasSeg = false;
	SegDistance = 0;
	SegStarted = false;
	LastIntermediateTriggerCell = CELL_NONE;
}


void WheeledLocomotionClass::On_Track_Cleared(void)
{
	HasSeg = false;
	SegDistance = 0;
	SegSpeedRem = 0;
	SegStarted = false;
	InTurn = false;
	LastIntermediateTriggerCell = CELL_NONE;
}


bool WheeledLocomotionClass::Should_Snap_Turn_Before_Move(DirType body) const
{
	if (Use_Car_Turning()) {
		// A little slack, so a hull a few units past a right angle after a curve still drives on.
		int const cur16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
		return(std::abs(CarPath::Delta16(cur16, body.As_Int() & 0xFFFF)) > SHARP_TURN + TURN_SLACK && !Hook_Fits(body));
	}
	return(BASECLASS::Should_Snap_Turn_Before_Move(body));
}


/*
 * A move that starts far behind the hull, when the route then bends gently away, backs into its first
 * cell lined up with that step and drives on forward from there (a reverse hook), instead of turning
 * round on the spot first. A route that carries straight on backwards still needs a three-point turn:
 * one cell of reversing leaves no room to swing round. With room to come round forwards it does that.
 */
bool WheeledLocomotionClass::Hook_Fits(DirType body) const
{
	if (!Can_Back_And_Fill() || LinkedTo->Is_Reversing() || LinkedTo->TClass->IsTrain || LinkedTo->RTTI != RTTI_UNIT
		|| !static_cast<UnitClass const *>(LinkedTo)->Class->IsReverse) {
		return(false);
	}
	FacingType const step = LinkedTo->Path[0];
	if (step < FACING_FIRST || step >= FACING_COUNT || Map[Adjacent_Cell(LinkedTo->Get_Cell(), step)].Tube != TUBE_NONE) {
		return(false);
	}
	int const cur16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
	int const step16 = WheeledTurn::Facing8_To_Dir16(step);
	if (std::abs(CarPath::Delta16(cur16, body.As_Int() & 0xFFFF)) < HOOK_TURN) {
		return(false);
	}
	FacingType const next = LinkedTo->Path[1];
	if (next == FACING_COUNT || (next >= FACING_FIRST && next < FACING_COUNT
		&& std::abs(CarPath::Delta16(CarPath::Wrap16(step16 + 0x8000), WheeledTurn::Facing8_To_Dir16(next))) > HOOK_EXIT)) {
		return(false);
	}
	return(!Has_Way_Round());
}


/*
 * A target a step or two straight behind is reached by backing up, through the stock reverse-move
 * order, where there is no room to come round or that takes clearly longer. The whole remaining path has to lie behind the hull. A
 * reverse this class started is withdrawn again when a replan no longer fits that rule.
 */
void WheeledLocomotionClass::Before_Reverse_Decision(void)
{
	if (!Use_Car_Turning()) {
		return;
	}
	bool const eligible = Auto_Reverse_Fits(AutoReverseCell != NULL && LinkedTo->ReverseCell == AutoReverseCell);

	// Only a reverse this class set is its to withdraw; a reverse-move order the player gave is left alone.
	if (AutoReverseCell != NULL && LinkedTo->ReverseCell != AutoReverseCell) {
		AutoReverseCell = NULL;
	}
	if (AutoReverseCell != NULL) {
		if (!eligible) {
			LinkedTo->ReverseCell = NULL;
			AutoReverseCell = NULL;
		}
	} else if (eligible && LinkedTo->ReverseCell == NULL) {
		LinkedTo->ReverseCell = static_cast<CellClass *>(LinkedTo->NavCom);
		AutoReverseCell = LinkedTo->ReverseCell;
	}
}


bool WheeledLocomotionClass::Auto_Reverse_Fits(bool begun) const
{
	if (!Can_Back_And_Fill()) {
		return(false);
	}
	if (LinkedTo->NavCom == NULL || LinkedTo->NavCom->RTTI != RTTI_CELL) {
		return(false);
	}
	if (LinkedTo->CurrentMission != MISSION_MOVE && LinkedTo->MissionQueue != MISSION_MOVE) {
		return(false);
	}
	if (!LinkedTo->Can_Reverse()) {
		return(false);
	}
	FacingType const hull = LinkedTo->PrimaryFacing.Current().As_Dir8();
	FacingType const behind = static_cast<FacingType>(ReverseMove::Flip8(hull));
	int steps = 0;
	for (int i = 0; i < ARRAY_SIZE(LinkedTo->Path) && LinkedTo->Path[i] != FACING_NONE; i++) {
		FacingType const step = LinkedTo->Path[i];
		if (step < FACING_FIRST || step >= FACING_COUNT || std::abs(WheeledTurn::Signed_Octant_Diff(behind, step)) > 1) {
			return(false);
		}
		steps++;
	}
	return(steps >= 1 && steps <= 2 && std::abs(WheeledTurn::Signed_Octant_Diff(hull, LinkedTo->Path[0])) > 2
		&& (begun || !Has_Way_Round() || Is_Sooner_Back(LinkedTo->Get_Cell(), LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF)));
}


bool WheeledLocomotionClass::Start_Of_Move(bool & stop_processing, bool retry, bool force_straight)
{
	if (!Use_Car_Turning()) {
		CarOwnsTrack = false;
		return(BASECLASS::Start_Of_Move(stop_processing, retry, force_straight));
	}

	// Every car move is one straight cell step; the curve between centres replaces the stock curve tracks.
	bool const was_in_move_start = InMoveStart;
	InMoveStart = true;
	bool const result = BASECLASS::Start_Of_Move(stop_processing, retry, true);
	InMoveStart = was_in_move_start;
	CarOwnsTrack = (TrackNumber != -1 && !IsOnShortTrack);
	if (!CarOwnsTrack || LinkedTo == NULL || !LinkedTo->IsActive) {
		return(result);
	}

	// A step begun from a pass point off the centre still heads for the next centre.
	if (HeadToCoord != COORD_NONE) {
		HeadToCoord = Cell_Centre_Coord(HeadToCoord);
	}

	// A forward step far behind the hull was let through by Should_Snap_Turn_Before_Move as a reverse hook.
	int const hull16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
	FacingType const step = static_cast<FacingType>(std::clamp(TrackNumber / FACING_COUNT, 0, FACING_COUNT - 1));
	int const step16 = WheeledTurn::Facing8_To_Dir16(step);
	if (Can_Back_And_Fill() && !LinkedTo->IsReverseDriving && std::abs(CarPath::Delta16(hull16, step16)) >= HOOK_TURN) {
		LinkedTo->IsReverseDriving = true;
		Hook = true;
		HookHull16 = CarPath::Wrap16(step16 + 0x8000);
		HasSeg = false;
	}
	return(result);
}


/*
 * Runs once the path is known and the first step chosen, before the cell is booked: a first step
 * straight behind becomes the first step of a forward U-turn.
 */
bool WheeledLocomotionClass::Handle_Pre_Move_Turn(bool & stop_processing, bool retry, bool force_straight, FacingType & facing, Coord & dest, bool & out_result)
{
	if (Use_Car_Turning() && TrackNumber == -1 && !LinkedTo->IsReverseDriving && facing == LinkedTo->Path[0] && Try_U_Turn()) {
		facing = LinkedTo->Path[0];
		dest = Adjacent_Cell(LinkedTo->PositionCoord, facing);
	}
	return(BASECLASS::Handle_Pre_Move_Turn(stop_processing, retry, force_straight, facing, dest, out_result));
}


/*
 * A route whose first step lies straight behind the hull is begun as a forward U-turn instead: one
 * step out to a free cell beside the hull and one step diagonally back onto the route, both driven
 * as curves. Returns whether the path was changed. Without a free cell beside, or when a reverse
 * hook fits, the path is left alone and the stock decision (hook, three-point turn, pivot) applies.
 */
bool WheeledLocomotionClass::Try_U_Turn(void)
{
	FacingType out = FACING_NONE;
	FacingType cross = FACING_NONE;
	bool to_right = false;
	if (!Find_U_Turn(out, cross, to_right) || Hook_Fits(DirType(WheeledTurn::Facing8_To_Dir16(LinkedTo->Path[0])))) {
		return(false);
	}

	// The two new steps replace the first one; the tail beyond the array is planned again later.
	int const count = ARRAY_SIZE(LinkedTo->Path);
	for (int i = count - 1; i >= 2; i--) {
		LinkedTo->Path[i] = LinkedTo->Path[i - 1];
	}
	LinkedTo->Path[0] = out;
	LinkedTo->Path[1] = cross;
	LinkedTo->Path[count - 1] = FACING_NONE;
	UTurnSteps = 2;
	UTurnCross = cross;
	UTurnArrive16 = CarPath::Wrap16(WheeledTurn::Facing8_To_Dir16(out) + (to_right ? 0x4000 : -0x4000));
	return(true);
}


bool WheeledLocomotionClass::Find_U_Turn(FacingType & out, FacingType & cross, bool & to_right) const
{
	FacingType const back = LinkedTo->Path[0];
	if (back < FACING_FIRST || back >= FACING_COUNT || DestinationCoord == COORD_NONE) {
		return(false);
	}
	if (LinkedTo->Is_Reversing() || LinkedTo->IsOnBridge || LinkedTo->TClass->IsTrain || LinkedTo->StunDuration > 0) {
		return(false);
	}
	int const hull16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
	FacingType const hull8 = WheeledTurn::Dir16_To_Facing8(hull16);
	int const back16 = WheeledTurn::Facing8_To_Dir16(back);
	if (std::abs(CarPath::Delta16(hull16, WheeledTurn::Facing8_To_Dir16(hull8))) > U_TURN_AIM
		|| std::abs(CarPath::Delta16(hull16, back16)) < U_TURN_BEHIND) {
		return(false);
	}

	Cell const here = LinkedTo->Get_Cell();
	Cell const target = Adjacent_Cell(here, back);
	int const step_side = ((hull8 & 1) == 0) ? 2 : 1;
	bool const tokyo_lht = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
	int const sides[2] = { tokyo_lht ? step_side : -step_side, tokyo_lht ? -step_side : step_side };
	for (int side : sides) {
		out = WheeledTurn::Wrap_Facing_Step(hull8, side);
		Cell const beside = Adjacent_Cell(here, out);
		int const dx = target.X - beside.X;
		int const dy = target.Y - beside.Y;
		cross = FACING_NONE;
		for (int f = FACING_FIRST; f < FACING_COUNT; f++) {
			if (WheeledTurn::Facing_Offset_X(static_cast<FacingType>(f)) == dx && WheeledTurn::Facing_Offset_Y(static_cast<FacingType>(f)) == dy) {
				cross = static_cast<FacingType>(f);
			}
		}
		if (cross == FACING_NONE || !Map.In_Local_Radar(beside)) {
			continue;
		}
		CellClass * cellptr = &Map[beside];
		if (cellptr->Tube != TUBE_NONE || cellptr->IsUnderBridge
			|| !WheeledTurn::UTurn_Side_Cell_Safe(cellptr->Tag != NULL, cellptr->IsHorizontalLine, cellptr->IsVerticalLine)
			|| LinkedTo->Can_Enter_Cell(cellptr, out, LinkedTo->Get_Cell_Height()) != MOVE_OK) {
			continue;
		}
		if (LinkedTo->RTTI == RTTI_UNIT && RoadTraffic::Is_Managed_Unit(LinkedTo->Fetch_ID())
			&& !RoadTraffic::Is_Drivable_Road_Cell(beside)) {
			continue;
		}
		to_right = side > 0;
		return(true);
	}
	return(false);
}


/*
 * Whether a car has the room to come round forwards: on a U-turn, or, where its hull points askew or traffic is just passing beside it, on a
 * three-point turn in its own cell. Traffic keeps to its roads and goes on as it did (roadtraffic.h).
 */
bool WheeledLocomotionClass::Has_Way_Round(void) const
{
	FacingType out;
	FacingType cross;
	bool to_right;
	int const id = LinkedTo->Fetch_ID();
	return((!RoadTraffic::Is_Managed_Unit(id) || RoadTraffic::Allow_Turnaround(id))
		&& (Find_U_Turn(out, cross, to_right) || BASECLASS::Has_Room_To_Turn()));
}


bool WheeledLocomotionClass::Comes_Round_On_U_Turn(void) const
{
	FacingType out;
	FacingType cross;
	bool to_right;
	return(Use_Car_Turning() && Find_U_Turn(out, cross, to_right));
}


// How the ground holds it and what it weighs with its load, for the estimate of its times (DriveLocomotionClass::Is_Sooner_Back).
void DriveLocomotionClass::Surface_And_Mass_Q8(int & mu_q8, int & weight_q8) const
{
	Wheeled_Surface_And_Mass_Q8(LinkedTo, mu_q8, weight_q8);
}


// A car comes round on a U-turn, or by backing into its first cell where the route bends away from there and it cannot do otherwise.
bool WheeledLocomotionClass::Can_Come_Round(void)
{
	if (!Use_Car_Turning()) {
		return(BASECLASS::Can_Come_Round());
	}
	return(Try_U_Turn() || Has_Way_Round() || Hook_Fits(DirType(WheeledTurn::Facing8_To_Dir16(LinkedTo->Path[0]))));
}


// Is the step after the one under way backed as well: under a reverse order, or on the way out of a tight place?
bool WheeledLocomotionClass::Backs_Next_Step(void) const
{
	if (LinkedTo->Is_Reversing() && LinkedTo->ReverseCell != NULL) {
		return(true);
	}
	if (!LinkedTo->IsReverseDriving || Hook || !Is_Normal_Movement_Track(TrackNumber) || !May_Back_Out()) {
		return(false);
	}
	return(BackOut::Backs_On(static_cast<FacingType>(TrackNumber / FACING_COUNT), LinkedTo->Path, ARRAY_SIZE(LinkedTo->Path)));
}


// The hull heading the car will need for its next step: backwards along it while it goes on backing.
int WheeledLocomotionClass::Next_Hull16(FacingType next) const
{
	int const out16 = WheeledTurn::Facing8_To_Dir16(next);
	return(Backs_Next_Step() ? CarPath::Wrap16(out16 + 0x8000) : out16);
}


bool WheeledLocomotionClass::Must_Stop_At_Head_To(int hull_arrive16) const
{
	FacingType const next = LinkedTo->Path[0];
	if (next == FACING_COUNT) {
		return(true);
	}
	if (next < FACING_FIRST || next >= FACING_COUNT) {
		return(DestinationCoord == COORD_NONE || DestinationCoord.As_Cell() == HeadToCoord.As_Cell());
	}

	if (Rule != NULL && Rule->IsVehicleDynamics && LinkedTo->House != NULL && !LinkedTo->IsTethered && HeadToCoord != COORD_NONE) {
		Cell const ahead_cell = Adjacent_Cell(HeadToCoord, next).As_Cell();
		if (Map.In_Radar(ahead_cell)) {
			CellClass const & ahead = Map[ahead_cell];
			bool const on_bridge_deck = ahead.IsUnderBridge && (LinkedTo->IsOnBridge || Map[HeadToCoord].Height == ahead.Height + ahead.Bridge_Height_Levels());
			UnitClass const * leader = ahead.Cell_Unit(on_bridge_deck);
			if (leader != NULL && leader != LinkedTo && LinkedTo->House->Is_Ally(leader)
				&& leader->Locomotion != NULL && !leader->Locomotion->Is_Moving_Now()) {
				return(true);
			}
		}
	}

	// Changing between reverse and forward gear needs a stop.
	if (LinkedTo->IsReverseDriving != Backs_Next_Step()) {
		return(true);
	}
	return(std::abs(CarPath::Delta16(hull_arrive16, Next_Hull16(next))) > SHARP_TURN);
}


// The heading toward the target a stopping fixed gun should arrive facing, if it has one.
bool WheeledLocomotionClass::Fixed_Gun_Target_Heading(int & heading16) const
{
	if (LinkedTo->TarCom == NULL || LinkedTo->RTTI != RTTI_UNIT || LinkedTo->IsReverseDriving) {
		return(false);
	}
	UnitTypeClass const * type = static_cast<UnitClass const *>(LinkedTo)->Class;
	if (type->IsTurretEquipped && !type->IsLockTurret) {
		return(false);
	}
	Coord const target = LinkedTo->TarCom->Center_Coord();
	int const dx = target.X - HeadToCoord.X;
	int const dy = target.Y - HeadToCoord.Y;
	if (dx == 0 && dy == 0) {
		return(false);
	}
	heading16 = CarPath::Heading_Of(dx, dy);
	return(true);
}


void WheeledLocomotionClass::Build_Segment(void)
{
	bool const reverse = LinkedTo->IsReverseDriving;
	int const hull16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
	int const travel16 = reverse ? CarPath::Wrap16(hull16 + 0x8000) : hull16;

	CarPath::Vec2 const from = To_Vec(LinkedTo->PositionCoord);
	CarPath::Vec2 const to = To_Vec(HeadToCoord);
	if (!SegStarted) {
		SegOrigin = from;
	} else if (!HasSeg) {
		// Loaded part way along a step: TrackNumber is the straight track facing * 9, so the step began one cell back.
		FacingType const facing = static_cast<FacingType>(std::clamp(TrackNumber / FACING_COUNT, 0, FACING_COUNT - 1));
		SegOrigin = CarPath::Vec2{
			to.X - WheeledTurn::Facing_Offset_X(facing) * CarPath::CELL,
			to.Y - WheeledTurn::Facing_Offset_Y(facing) * CarPath::CELL};
	}

	// The geometry belongs to the step (cell to cell), so a rebuild part way along keeps the target it had.
	CarPath::Vec2 const prev = CarPath::Cell_Centre_Of(SegOrigin);
	int const step16 = CarPath::Heading_Of(to.X - prev.X, to.Y - prev.Y, travel16);
	FacingType const step_face = static_cast<FacingType>(std::clamp(TrackNumber / FACING_COUNT, 0, FACING_COUNT - 1));

	FacingType const next = LinkedTo->Path[0];
	bool const has_next = next >= FACING_FIRST && next < FACING_COUNT;
	CarPath::Vec2 const after = has_next ? To_Vec(Adjacent_Cell(HeadToCoord, next)) : to;
	FacingType const next2 = has_next ? LinkedTo->Path[1] : FACING_NONE;
	bool const prev_corner = LastStep < FACING_FIRST || LastStep >= FACING_COUNT || LastStep != step_face;
	bool const next_corner = next2 >= FACING_FIRST && next2 < FACING_COUNT && next2 != next;
	CarPath::Pose const pass = CarPath::Pass_Pose(prev, to, has_next, after, prev_corner, next_corner, PASS_TURN);
	CarPath::Vec2 target = pass.At;
	int arrive16 = pass.Heading16;
	if (UTurnSteps == 2) {
		if (has_next && next == UTurnCross && !reverse) {
			target = CarPath::Along(to, CarPath::Wrap16(step16 + 0x8000), 32);
			arrive16 = UTurnArrive16;
		} else {
			UTurnSteps = 0;
		}
	}

	// A car that has to stop arrives on the centre pointing along its step, or toward the target of a fixed gun.
	int const hull_arrive16 = reverse ? CarPath::Wrap16(arrive16 + 0x8000) : arrive16;
	bool const stop = Hook || Must_Stop_At_Head_To(hull_arrive16) || DestinationCoord == COORD_NONE;
	if (stop) {
		target = to;
		arrive16 = step16;
		int aim16 = 0;
		if (Hook) {
			arrive16 = CarPath::Wrap16(HookHull16 + 0x8000);
		} else if (!SegStarted && Fixed_Gun_Target_Heading(aim16)) {
			// Only a step planned from its start has the room to swing toward a target on the way in.
			arrive16 = CarPath::Wrap16(step16 + std::clamp(CarPath::Delta16(step16, aim16), -AIM_ARRIVAL, AIM_ARRIVAL));
		}
	}

	/*
	 * A rebuild late in a step has little room left, so the arrival heading stays close to the line to
	 * the target: whatever turning is left is done on the next step instead of as an S-bend here.
	 */
	if (SegStarted) {
		if (target != to) {
			int const pass_chord = CarPath::Length(target.X - from.X, target.Y - from.Y);
			int const pass_chord16 = CarPath::Heading_Of(target.X - from.X, target.Y - from.Y, travel16);
			int const pass_limit = (pass_chord * 10430) / (2 * REBUILD_RADIUS);
			if (pass_chord < 64 || std::abs(CarPath::Delta16(travel16, pass_chord16)) > pass_limit) {
				target = to;
				arrive16 = CarPath::Arrival_Heading(prev, to, has_next, after);
			}
		}
		int const chord = CarPath::Length(target.X - from.X, target.Y - from.Y);
		int const chord16 = CarPath::Heading_Of(target.X - from.X, target.Y - from.Y, travel16);
		int const limit = (chord * 10430) / REBUILD_RADIUS;
		arrive16 = CarPath::Wrap16(chord16 + std::clamp(CarPath::Delta16(chord16, arrive16), -limit, limit));
	}

	Seg = CarPath::Plan_Segment(from, travel16, target, arrive16, reverse);
	SegDistance = 0;
	SegHeadTo = HeadToCoord;
	SegNext = next;
	SegReverse = reverse;
	SegToCentre = (target == to);
	SegDestNone = (DestinationCoord == COORD_NONE);
	HasSeg = true;
}


/*
 * The speed the car may hold now, as a fraction of full speed scaled by 256: low enough to take every
 * corner ahead on this segment, and to stop on the centre when it has to stop there.
 */
int WheeledLocomotionClass::Allowed_Speed_Q8(void) const
{
	std::int64_t best = std::int64_t(256) * 256;
	int const hull_arrive16 = CarPath::Sample(Seg, Seg.Length).Heading16;
	int const end_room = Seg.Length - SegDistance;

	bool const use_veh_dyn = (Rule != NULL && Rule->IsVehicleDynamics && LinkedTo != NULL && !LinkedTo->IsTethered);
	int mu_q8 = VehicleDynamics::Q8;
	int eff_w_q8 = VehicleDynamics::Q8;
	int stop_dist = STOP_DISTANCE;
	if (use_veh_dyn) {
		Wheeled_Surface_And_Mass_Q8(LinkedTo, mu_q8, eff_w_q8);
		stop_dist = VehicleDynamics::Wheeled_Stop_Distance(STOP_DISTANCE, mu_q8, eff_w_q8);
	}

	for (int ahead = 0; ahead <= stop_dist && SegDistance + ahead <= Seg.Length; ahead += LOOKAHEAD_STEP) {
		// A U-turn may still slow down to U_TURN_FLOOR_Q8 on tighter bends such as diagonal U-turns.
		int const radius = CarPath::Radius_At(Seg, SegDistance + ahead);
		int const floor_q8 = (UTurnSteps > 0) ? U_TURN_FLOOR_Q8 : CORNER_FLOOR_Q8;
		int corner_q8 = Corner_Frac_Q8(radius, floor_q8);
		if (use_veh_dyn) {
			corner_q8 = VehicleDynamics::Wheeled_Corner_Cap_Q8(corner_q8, mu_q8, floor_q8);
		}
		std::int64_t const corner = corner_q8;
		std::int64_t const reach = corner * corner + (std::int64_t(ahead) * 65536) / stop_dist;
		best = std::min(best, reach);
	}
	if (SegToCentre && (Must_Stop_At_Head_To(hull_arrive16) || DestinationCoord == COORD_NONE || Hook)) {
		best = std::min<std::int64_t>(best, (std::int64_t(std::max(0, end_room)) * 65536) / stop_dist);

		// The last few leptons are covered at a third of what is left per tick, so the car settles instead of stopping dead.
		std::int64_t const settle = (std::int64_t(std::max(0, end_room)) * 256) / (3 * std::max(1, LinkedTo->Get_Max_Speed()));
		best = std::min(best, settle * settle);
	}
	return(static_cast<int>(std::clamp<std::int64_t>(CarPath::Isqrt(best), 0, 256)));
}


void WheeledLocomotionClass::Apply_Car_Speed(void)
{
	TechnoTypeClass const * tclass = LinkedTo->TClass;
	int const allowed_q8 = Allowed_Speed_Q8();
	double const cap = allowed_q8 / 256.0;
	double target = std::min(TargetSpeed, cap);
	if (LinkedTo->IsCrushing) {
		target = std::min(target, 0.2);
	}
	if (LinkedTo->IsSinking) {
		target = std::min(target, 0.1);
	}

	if (!tclass->IsAccelerates) {
		LinkedTo->Set_Speed(target);
		return;
	}

	if (Rule != NULL && Rule->IsVehicleDynamics && !LinkedTo->IsTethered) {
		int mu_q8 = VehicleDynamics::Q8;
		int eff_w_q8 = VehicleDynamics::Q8;
		Wheeled_Surface_And_Mass_Q8(LinkedTo, mu_q8, eff_w_q8);

		int grade_delta = 0;
		if (HeadToCoord != COORD_NONE) {
			grade_delta = Map.Get_Height_GL(HeadToCoord) - Map.Get_Height_GL(LinkedTo->PositionCoord);
		}
		VehicleDynamics::DriveStepInput din{};
		if (tclass->Locomotor == CLSID_MotorcycleLocomotion) {
			din.Chassis = VehicleDynamics::ChassisKind::Motorcycle;
		} else {
			din.Chassis = (tclass->Weight >= 2.2f)
				? VehicleDynamics::ChassisKind::HeavyWheeled
				: VehicleDynamics::ChassisKind::LightWheeled;
		}
		din.CurSpeedQ8 = static_cast<int>(std::lround(LinkedTo->Speed * VehicleDynamics::Q8));
		din.FlatTargetQ8 = static_cast<int>(std::lround(TargetSpeed * VehicleDynamics::Q8));
		din.GradeDeltaLep = grade_delta;
		din.UphillRuleQ8 = static_cast<int>(std::lround(Rule->WheeledUphill * VehicleDynamics::Q8));
		din.DownhillRuleQ8 = static_cast<int>(std::lround(Rule->WheeledDownhill * VehicleDynamics::Q8));
		din.EffectiveWeightQ8 = eff_w_q8;
		din.SurfaceMuQ8 = mu_q8;
		bool const stopping = SegToCentre && (DestinationCoord == COORD_NONE || Hook
			|| Must_Stop_At_Head_To(CarPath::Sample(Seg, Seg.Length).Heading16));
		din.TrackCapQ8 = TargetSpeed > 0.0 ? allowed_q8 : 0;
		din.StopDistLep = stopping ? std::max(0, Seg.Length - SegDistance) : -1;
		din.SlowdownDistance = STOP_DISTANCE;
		din.IsCrushing = LinkedTo->IsCrushing;
		din.IsSinking = LinkedTo->IsSinking;

		int const next_q8 = VehicleDynamics::Step_Drive_Speed_Q8(din);
		LinkedTo->Set_Speed(static_cast<double>(next_q8) / static_cast<double>(VehicleDynamics::Q8));
	} else {
		double const speed = LinkedTo->Speed;
		if (speed < target) {
			LinkedTo->Set_Speed(std::min(target, speed + tclass->AccelerationFactor));
		} else if (speed > target) {
			// Braking follows the stop curve; a cap that appears suddenly (a new order) is met within a few ticks.
			double const brake = std::max(0.05, speed * 0.25);
			LinkedTo->Set_Speed(std::max(target, speed - brake));
		}
	}

	// Never so slow that Current_Speed() truncates to zero before the car lands: callers read that as stopped.
	for (int i = 0; i < 16 && TargetSpeed > 0.0 && SegDistance < Seg.Length && LinkedTo->Current_Speed() <= 0 && LinkedTo->Speed < 1.0; i++) {
		LinkedTo->Set_Speed(LinkedTo->Speed + 1.0 / std::max(1, LinkedTo->Get_Max_Speed()));
	}
}


/*
 * Puts the car at a pose on its curve, keeping the stock bookkeeping for leaving and entering cells.
 * Returns false when the unit was destroyed or removed on the way.
 */
bool WheeledLocomotionClass::Move_To_Pose(CarPath::Pose const & pose, bool first_step)
{
	if (first_step && !IsOnShortTrack && LinkedTo->Occupies_Cells()) {
		LinkedTo->Clear_Occupy_Bit(LinkedTo->PositionCoord);
		LinkedTo->IsOccupyingCell = false;
		LinkedTo->IsToPathAroundBlockage = false;
	}

	Cell const oldcell = LinkedTo->PositionCoord.As_Cell();
	Cell const newcell = Coord(pose.At.X, pose.At.Y, 0).As_Cell();

	if (oldcell != newcell) {
		CellClass * oldcellptr = &Map[oldcell];
		CellClass * newcellptr = &Map[newcell];
		LinkedTo->Mark(MARK_UP);

		// The bridge state and height are settled before the unit is marked down, so it books the right deck.
		if (newcellptr->Height == oldcellptr->Height - BRIDGE_CELL_HEIGHT && newcellptr->IsUnderBridge && !newcellptr->Is_Overlay_Elevated_Rail()) {
			LinkedTo->IsOnBridge = true;
		}
		if (!newcellptr->IsUnderBridge && oldcellptr->IsUnderBridge) {
			LinkedTo->IsOnBridge = false;
		}
		Coord newcoord(pose.At.X, pose.At.Y, 0);
		newcoord.Z = Map.Get_Height_GL(newcoord) + (LinkedTo->IsOnBridge ? BRIDGE_LEPTON_HEIGHT : 0);
		LinkedTo->PositionCoord = newcoord;
		if (!LinkedTo->IsActive) return(false);
		LinkedTo->Mark(MARK_DOWN);

		if (newcellptr->Overlay != OVERLAY_NONE) {
			OverlayTypeClass * otype = OverlayTypes[newcellptr->Overlay];
			if (IsRocking && (LinkedTo->TClass->IsCrusher || LinkedTo->Has_Ability(ABILITY_CRUSHER)) && otype->HeapID == OVERLAY_SANDBAG_WALL) {
				LinkedTo->IsCrushing = true;
				if (LinkedTo->TClass->IsTiltsWhenCrushes) {
					LinkedTo->RockingForwardsPerFrame = LinkedTo->IsReverseDriving ? 0.02f : -0.02f;
				}
			}
		}

		bool const is_head_to = (HeadToCoord != COORD_NONE && newcell == HeadToCoord.As_Cell());
		bool const is_origin = (SegStarted && newcell == Coord(SegOrigin.X, SegOrigin.Y, 0).As_Cell());
		if (!IsOnShortTrack && WheeledTurn::Needs_Intermediate_Cell_Triggers(true, is_head_to, is_origin, newcell == LastIntermediateTriggerCell)) {
			LastIntermediateTriggerCell = newcell;
			Fire_Intermediate_Cell_Triggers(LinkedTo, newcell);
			if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) {
				return(false);
			}
		}
	} else {
		bool const down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->PositionCoord = Coord(pose.At.X, pose.At.Y, LinkedTo->PositionCoord.Z);
		LinkedTo->IsDown = down;
	}
	if (!LinkedTo->IsActive) {
		return(false);
	}

	bool const down = LinkedTo->IsDown;
	LinkedTo->IsDown = false;
	LinkedTo->HeightAGL = 0;
	LinkedTo->IsDown = down;

	LinkedTo->PrimaryFacing.Set(DirType(pose.Heading16));
	return(true);
}


/*
 * The car has reached the centre of the cell it was heading to. This is the stock end-of-track
 * sequence, without the instant stop: the speed was already brought down on the way in.
 */
bool WheeledLocomotionClass::Finish_Segment(int leftover)
{
	LinkedTo->IsOccupyingCell = true;
	LinkedTo->IsToPathAroundBlockage = false;

	if (HeadToCoord.As_Cell() != LinkedTo->PositionCoord.As_Cell()) {
		LinkedTo->Mark(MARK_UP);
		LinkedTo->PositionCoord = HeadToCoord;
		LinkedTo->HeightAGL = 0;
		LinkedTo->Mark(MARK_DOWN);
	} else if (SegToCentre) {
		bool const down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->PositionCoord = HeadToCoord;
		LinkedTo->HeightAGL = 0;
		LinkedTo->IsDown = down;
	}

	// A step that ended on a pass point leaves the car there, inside the head-to cell.
	Stop_Driver();
	if (TrackNumber >= 0 && TrackNumber < FACING_COUNT * FACING_COUNT) {
		LastStep = static_cast<FacingType>(TrackNumber / FACING_COUNT);
	}
	bool const hooked = Hook;
	Hook = false;
	if (UTurnSteps > 0) {
		UTurnSteps--;
	}
	TrackNumber = -1;
	TrackIndex = 0;
	IsOnShortTrack = false;
	LastIntermediateTriggerCell = CELL_NONE;
	SpeedAccum = leftover;

	bool arrived = false;
	if (LinkedTo->NavCom != NULL && LinkedTo->PositionCell == LinkedTo->NavCom->Destination_Coord().As_Cell()) {
		if (abs(LinkedTo->Destination_Coord().Z - DestinationCoord.Z) < 2 * LEVEL_LEPTON_H) {
			arrived = true;
			DestinationCoord = COORD_NONE;
			Stop_Driver();
			IsDriving = false;
		}
	}
	if (arrived || (DestinationCoord == COORD_NONE && LinkedTo->Path[0] == FACING_NONE)) {
		SpeedAccum = 0;
		SegSpeedRem = 0;
		TargetSpeed = 0.0;
		LinkedTo->Set_Speed(0.0);
	}

	LinkedTo->Per_Cell_Process(PCP_END);
	if (!Is_Still_Owned()) return(true);
	if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) return(true);
	LinkedTo->IsReverseDriving = LinkedTo->IsReverseDriving && !hooked && Is_Moving() && May_Back_Out();

	if (arrived) {
		LinkedTo->ReverseCell = NULL;
		AutoReverseCell = NULL;
		LinkedTo->NavCom = NULL;
		LinkedTo->Path[0] = FACING_NONE;
		if (LinkedTo->RouteQueue.Count() > 0) {
			if (LinkedTo->Advance_Or_Clear_Destination()) {
				return(true);
			}
		} else if (LinkedTo->Mission == MISSION_MOVE && LinkedTo->Enter_Idle_Mode()) {
			return(true);
		}
	}

	if (LinkedTo->Is_Docked_For_Repair()) {
		return(true);
	}
	return(false);
}


bool WheeledLocomotionClass::Drive_Three_Point_Turn(bool just_started)
{
	int const max_speed = std::max(1, LinkedTo->Get_Max_Speed());
	CarPath::Curve const & leg = Turn.Leg[TurnLeg];

	// Each leg eases in and out, because the car stops to change gear between legs.
	int const step = WheeledTurn::Car_Three_Point_Turn_Step(max_speed, TurnDistance, leg.Length);
	TurnDistance += just_started ? 0 : step;

	if (TurnDistance < leg.Length) {
		int const fallback = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
		return(!Move_To_Pose(CarPath::Sample(leg, TurnDistance, fallback), false));
	}

	if (TurnLeg + 1 < Turn.Count) {
		TurnLeg++;
		TurnDistance = 0;
		CarPath::Pose pose = CarPath::Sample(Turn.Leg[TurnLeg - 1], Turn.Leg[TurnLeg - 1].Length);
		return(!Move_To_Pose(pose, false));
	}

	// The turn is over: settle exactly on the centre and the wanted heading, then end like a stock short track.
	return(Finish_Turn());
}


bool WheeledLocomotionClass::Finish_Turn(void)
{
	CarPath::Pose done;
	done.At = To_Vec(HeadToCoord);
	done.Heading16 = TurnTarget16;
	if (!Move_To_Pose(done, false)) {
		return(true);
	}
	LinkedTo->PrimaryFacing.Set_Desired(DirType(TurnTarget16));
	InTurn = false;
	LinkedTo->IsOccupyingCell = true;
	LinkedTo->IsToPathAroundBlockage = false;
	Stop_Driver();
	TrackNumber = -1;
	TrackIndex = 0;
	IsOnShortTrack = false;
	LastIntermediateTriggerCell = CELL_NONE;
	SpeedAccum = 0;
	if (!(Is_Moving() || LinkedTo->Path[0] != FACING_NONE)) {
		TargetSpeed = 0.0;
	}
	LinkedTo->Set_Speed(0.0);
	LinkedTo->Per_Cell_Process(PCP_ROTATION);
	if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) {
		return(true);
	}
	return(false);
}


/*
 * A booked short track with no three-point turn behind it (a game loaded part way through one): end
 * it where the car stands so the next Start_Of_Move plans the turn again.
 */
bool WheeledLocomotionClass::Settle_Short_Track(void)
{
	if (HeadToCoord != COORD_NONE && HeadToCoord.As_Cell() == LinkedTo->PositionCoord.As_Cell()) {
		CarPath::Pose done;
		done.At = To_Vec(HeadToCoord);
		done.Heading16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
		if (!Move_To_Pose(done, false)) {
			return(true);
		}
	}
	LinkedTo->IsOccupyingCell = true;
	LinkedTo->IsToPathAroundBlockage = false;
	Stop_Driver();
	TrackNumber = -1;
	TrackIndex = 0;
	IsOnShortTrack = false;
	LastIntermediateTriggerCell = CELL_NONE;
	SpeedAccum = 0;
	LinkedTo->Set_Speed(0.0);
	LinkedTo->Per_Cell_Process(PCP_ROTATION);
	if (!Is_Still_Owned() || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) {
		return(true);
	}
	return(false);
}


bool WheeledLocomotionClass::While_Moving(bool just_started)
{
	// A car step already under way is driven to its centre even if car mode ends meanwhile; only falling,
	// tubes and limbo hand it back. A stock track (factory exit, a step begun before car mode) stays stock.
	bool const car_step = TrackNumber != -1 && !IsOnShortTrack && CarOwnsTrack
		&& LinkedTo != NULL && LinkedTo->IsActive && !LinkedTo->IsInLimbo && !LinkedTo->IsFalling && LinkedTo->CurrentTube < TUBE_FIRST
		&& !LinkedTo->TClass->IsTrain && !LinkedTo->IsTethered;
	bool const car_turn = TrackNumber != -1 && IsOnShortTrack && Use_Car_Turning();
	if (!car_step && !car_turn) {
		return(BASECLASS::While_Moving(just_started));
	}
	assert(LinkedTo->IsActive);

	if (!IsDriving || (IsRotating && !LinkedTo->TClass->IsTurretEquipped)) {
		SpeedAccum = 0;
		return(false);
	}

	if (car_turn) {
		if (!InTurn) {
			return(Settle_Short_Track());
		}
		return(Kind == TurnKind::PIVOT ? Drive_Pivot(just_started) : Drive_Three_Point_Turn(just_started));
	}

	FacingType const next = LinkedTo->Path[0];
	if (next < FACING_NONE || next > FACING_COUNT) {
		LinkedTo->Path[0] = FACING_NONE;
		return(false);
	}

	// A new order changes the step after the head-to cell; the curve is rebuilt from where the car is.
	if (!HasSeg || SegHeadTo != HeadToCoord || SegNext != next || SegReverse != LinkedTo->IsReverseDriving
		|| SegDestNone != (DestinationCoord == COORD_NONE)) {
		Build_Segment();
	}

	// The first call after a step starts only carries over what the last step left; speed was set then.
	if (just_started && SpeedAccum <= 0) {
		SpeedAccum = 0;
		return(false);
	}
	if (!just_started) {
		double const speed_before = LinkedTo->Speed;
		Apply_Car_Speed();
		Keep_Distance(speed_before);
	}

	int const speed = LinkedTo->Current_Speed();
	int step = SpeedAccum + (just_started ? 0 : WheeledTurn::Car_Step_Advance(speed, SegSpeedRem));
	SpeedAccum = 0;
	int const travelled = SegDistance + step;

	if (travelled >= Seg.Length) {
		SegDistance = Seg.Length;
		CarPath::Pose end = CarPath::Sample(Seg, Seg.Length, LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF);
		bool const first = !SegStarted;
		SegStarted = true;
		if (!Move_To_Pose(end, first)) {
			return(true);
		}
		// Whatever is left over carries into the next step, so a run of cells is one continuous drive.
		return(Finish_Segment(std::min(travelled - Seg.Length, std::max(step, WheeledTurn::Car_Max_Step_Leptons(speed)))));
	}

	SegDistance = travelled;
	CarPath::Pose const pose = CarPath::Sample(Seg, SegDistance, LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF);
	bool const first = !SegStarted;
	SegStarted = true;
	TrackIndex = 1;
	if (!Move_To_Pose(pose, first)) {
		return(true);
	}
	return(false);
}
