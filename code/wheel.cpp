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
#include "cell.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "ilocos.h"
#include "inline.h"
#include "overtype.h"
#include "reversemove.h"
#include "rules.h"
#include "savestream.h"
#include "tube.hh"
#include "unit.h"
#include "unittype.h"
#include "wheelturn.h"

#include <algorithm>
#include <cassert>


namespace
{
	// Car-mode tuning, in leptons and leptons per tick.
	constexpr int FULL_SPEED_RADIUS = 256;		// Turns at least this wide are taken at full speed.
	constexpr int CORNER_FLOOR_Q8 = 64;			// Never slower than a quarter speed for a corner.
	constexpr int STOP_DISTANCE = 96;			// Distance a car needs to stop from full speed.
	constexpr int LOOKAHEAD_STEP = 8;
	constexpr int TURN_SPEED_Q8 = 112;			// Three-point turn legs run at under half speed.
	constexpr int SHARP_TURN = 0x4000;			// Turns wider than 90 degrees are not driven as a curve.
	constexpr int STANDING_TURN = 0x2000;		// A standing turn wider than 45 degrees uses a three-point turn.
	constexpr int REBUILD_RADIUS = 160;			// A curve rebuilt part way along a step turns no tighter than this at its end.

	CarPath::Vec2 To_Vec(Coord const & coord)
	{
		return(CarPath::Vec2{coord.X, coord.Y});
	}

	int Corner_Frac_Q8(int radius)
	{
		std::int64_t const frac = CarPath::Isqrt(std::int64_t(std::max(0, radius)) * 65536 / FULL_SPEED_RADIUS);
		return(static_cast<int>(std::clamp<std::int64_t>(frac, CORNER_FLOOR_Q8, 256)));
	}
}


void WheeledLocomotionClass::Clear_Transient_Turn_State(void)
{
	HasSeg = false;
	SegDistance = 0;
	SegHeadTo = COORD_NONE;
	SegNext = FACING_NONE;
	SegReverse = false;
	SegStarted = false;
	CarOwnsTrack = false;
	AutoReverseCell = NULL;
	InTurn = false;
	TurnLeg = 0;
	TurnDistance = 0;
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
	if (stream.Is_Loading()) {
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
			// Only a turn a move order needs is driven; aiming a fixed gun keeps the stock turn so combat timing is unchanged.
			if (InMoveStart && std::abs(CarPath::Delta16(cur16, want16)) > STANDING_TURN) {
				Coord const centre = LinkedTo->PositionCoord;
				CarPath::ThreePointTurn const turn = CarPath::Plan_Fitted_Three_Point_Turn(To_Vec(centre), cur16, want16);

				// The short track only books the vehicle's own cell; the three-point turn itself is drawn from carpath.h.
				int track_index = -1;
				for (int i = 0; i < FACING_COUNT && track_index < 0; i++) {
					int const idx = WheeledTurn::Short_Track_Control_Index(cur_face, static_cast<FacingType>(i));
					if (TrackControl[idx].StartTrack != 0) {
						track_index = idx;
					}
				}
				if (turn.Count > 0 && track_index >= 0) {
					if (Start_Short_Track(track_index, centre)) {
						Turn = turn;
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
}


void WheeledLocomotionClass::On_Track_Cleared(void)
{
	HasSeg = false;
	SegDistance = 0;
	SegStarted = false;
	InTurn = false;
}


bool WheeledLocomotionClass::Should_Snap_Turn_Before_Move(DirType body) const
{
	if (Use_Car_Turning()) {
		int const cur16 = LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF;
		return(std::abs(CarPath::Delta16(cur16, body.As_Int() & 0xFFFF)) > SHARP_TURN);
	}
	return(BASECLASS::Should_Snap_Turn_Before_Move(body));
}


/*
 * A target a step or two straight behind is reached by backing up, through the stock reverse-move
 * order, rather than by turning round. The whole remaining path has to lie behind the hull. A
 * reverse this class started is withdrawn again when a replan no longer fits that rule.
 */
void WheeledLocomotionClass::Before_Reverse_Decision(void)
{
	if (!Use_Car_Turning()) {
		return;
	}
	bool const eligible = Auto_Reverse_Fits();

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


bool WheeledLocomotionClass::Auto_Reverse_Fits(void) const
{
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
	return(steps >= 1 && steps <= 2 && std::abs(WheeledTurn::Signed_Octant_Diff(hull, LinkedTo->Path[0])) > 2);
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
	return(result);
}


// The hull heading the car will need for its next step: backwards along it while a reverse order holds.
int WheeledLocomotionClass::Next_Hull16(FacingType next) const
{
	int const out16 = WheeledTurn::Facing8_To_Dir16(next);
	bool const reversing = LinkedTo->Is_Reversing() && LinkedTo->ReverseCell != NULL;
	return(reversing ? CarPath::Wrap16(out16 + 0x8000) : out16);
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
	return(std::abs(CarPath::Delta16(hull_arrive16, Next_Hull16(next))) > SHARP_TURN);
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
	// The arrival heading belongs to the step, so a rebuild part way along keeps the one it had.
	CarPath::Vec2 const step_from = SegOrigin;
	int const step16 = CarPath::Heading_Of(to.X - step_from.X, to.Y - step_from.Y, travel16);

	FacingType const next = LinkedTo->Path[0];
	bool const has_next = next >= FACING_FIRST && next < FACING_COUNT;
	CarPath::Vec2 const after = has_next ? To_Vec(Adjacent_Cell(HeadToCoord, next)) : to;
	int arrive16 = CarPath::Arrival_Heading(step_from, to, has_next, after);

	// A car that has to stop for a sharp turn arrives pointing along its step rather than half-turned.
	int const hull_arrive16 = reverse ? CarPath::Wrap16(arrive16 + 0x8000) : arrive16;
	if (has_next && Must_Stop_At_Head_To(hull_arrive16)) {
		arrive16 = step16;
	}

	/*
	 * A rebuild late in a step has little room left, so the arrival heading stays close to the line to
	 * the centre: whatever turning is left is done on the next step instead of as an S-bend here.
	 */
	if (SegStarted) {
		int const chord = CarPath::Length(to.X - from.X, to.Y - from.Y);
		int const chord16 = CarPath::Heading_Of(to.X - from.X, to.Y - from.Y, travel16);
		int const limit = (chord * 10430) / REBUILD_RADIUS;
		arrive16 = CarPath::Wrap16(chord16 + std::clamp(CarPath::Delta16(chord16, arrive16), -limit, limit));
	}

	Seg = CarPath::Plan_Segment(from, travel16, to, arrive16, reverse);
	SegDistance = 0;
	SegHeadTo = HeadToCoord;
	SegNext = next;
	SegReverse = reverse;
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

	for (int ahead = 0; ahead <= STOP_DISTANCE && SegDistance + ahead <= Seg.Length; ahead += LOOKAHEAD_STEP) {
		std::int64_t const corner = Corner_Frac_Q8(CarPath::Radius_At(Seg, SegDistance + ahead));
		std::int64_t const reach = corner * corner + (std::int64_t(ahead) * 65536) / STOP_DISTANCE;
		best = std::min(best, reach);
	}
	if (Must_Stop_At_Head_To(hull_arrive16) || DestinationCoord == COORD_NONE) {
		best = std::min<std::int64_t>(best, (std::int64_t(std::max(0, end_room)) * 65536) / STOP_DISTANCE);

		// The last few leptons are covered at a third of what is left per tick, so the car settles instead of stopping dead.
		std::int64_t const settle = (std::int64_t(std::max(0, end_room)) * 256) / (3 * std::max(1, LinkedTo->Get_Max_Speed()));
		best = std::min(best, settle * settle);
	}
	return(static_cast<int>(std::clamp<std::int64_t>(CarPath::Isqrt(best), 0, 256)));
}


void WheeledLocomotionClass::Apply_Car_Speed(void)
{
	TechnoTypeClass const * tclass = LinkedTo->TClass;
	double const cap = Allowed_Speed_Q8() / 256.0;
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

	double const speed = LinkedTo->Speed;
	if (speed < target) {
		LinkedTo->Set_Speed(std::min(target, speed + tclass->AccelerationFactor));
	} else if (speed > target) {
		// Braking follows the stop curve; a cap that appears suddenly (a new order) is met within a few ticks.
		double const brake = std::max(0.05, speed * 0.25);
		LinkedTo->Set_Speed(std::max(target, speed - brake));
	}

	// Never so slow that Current_Speed() truncates to zero before the car lands: callers read that as stopped.
	for (int i = 0; i < 16 && LinkedTo->Current_Speed() <= 0 && LinkedTo->Speed < 1.0; i++) {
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
		if (newcellptr->Height == oldcellptr->Height - BRIDGE_CELL_HEIGHT && newcellptr->IsUnderBridge) {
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
	} else {
		bool const down = LinkedTo->IsDown;
		LinkedTo->IsDown = false;
		LinkedTo->PositionCoord = HeadToCoord;
		LinkedTo->HeightAGL = 0;
		LinkedTo->IsDown = down;
	}

	Stop_Driver();
	TrackNumber = -1;
	TrackIndex = 0;
	IsOnShortTrack = false;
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
		TargetSpeed = 0.0;
		LinkedTo->Set_Speed(0.0);
	}

	LinkedTo->Per_Cell_Process(PCP_END);
	if (LinkedTo != NULL) {
		LinkedTo->IsReverseDriving = false;
	}
	if (!Is_Still_Owned()) return(true);
	if (LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || LinkedTo->IsFalling) return(true);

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
	int const edge = std::min(TurnDistance, leg.Length - TurnDistance);
	int const ease_q8 = std::clamp(96 + (edge * 256) / std::max(1, leg.Length / 2), 96, 256);
	int const step = std::max(1, (max_speed * TURN_SPEED_Q8 * ease_q8) >> 16);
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
	LinkedTo->IsOccupyingCell = true;
	LinkedTo->IsToPathAroundBlockage = false;
	Stop_Driver();
	TrackNumber = -1;
	TrackIndex = 0;
	IsOnShortTrack = false;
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
		return(InTurn ? Drive_Three_Point_Turn(just_started) : Settle_Short_Track());
	}

	FacingType const next = LinkedTo->Path[0];
	if (next < FACING_NONE || next > FACING_COUNT) {
		LinkedTo->Path[0] = FACING_NONE;
		return(false);
	}

	// A new order changes the step after the head-to cell; the curve is rebuilt from where the car is.
	if (!HasSeg || SegHeadTo != HeadToCoord || SegNext != next || SegReverse != LinkedTo->IsReverseDriving) {
		Build_Segment();
	}

	// The first call after a step starts only carries over what the last step left; speed was set then.
	if (just_started && SpeedAccum <= 0) {
		SpeedAccum = 0;
		return(false);
	}
	if (!just_started) {
		Apply_Car_Speed();
	}

	int const speed = LinkedTo->Current_Speed();
	int step = SpeedAccum + (just_started ? 0 : std::max(1, speed));
	SpeedAccum = 0;
	int const travelled = SegDistance + step;

	if (travelled >= Seg.Length) {
		SegDistance = Seg.Length;
		CarPath::Pose end = CarPath::Sample(Seg, Seg.Length, LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF);
		bool const first = !SegStarted;
		SegStarted = true;
		if (!Move_To_Pose(end, first)) {
			return(false);
		}
		// Whatever is left over carries into the next step, so a run of cells is one continuous drive.
		return(Finish_Segment(std::min(travelled - Seg.Length, std::max(1, speed))));
	}

	SegDistance = travelled;
	CarPath::Pose const pose = CarPath::Sample(Seg, SegDistance, LinkedTo->PrimaryFacing.Current().As_Int() & 0xFFFF);
	bool const first = !SegStarted;
	SegStarted = true;
	TrackIndex = 1;
	if (!Move_To_Pose(pose, first)) {
		return(false);
	}
	return(false);
}
