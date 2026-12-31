/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "carpath.h"
#include "drive.h"

class CellClass;


/*
**	Wheeled ground vehicle locomotion (CLSID_WheeledLocomotion).
**	With car mode on (Definitive ruleset, across campaign, skirmish, and multiplayer), the
**	vehicle still reserves and enters one cell at a time, but drives curves from its actual
**	position and heading (carpath.h) instead of the stock point tracks: through a cell it does not
**	stop in it follows an arc across the corner, and it stops only on cell centres. A sharp turn at
**	a move start becomes a reverse hook or a three-point turn, and a facing set on the stationary
**	hull (aiming a fixed gun) becomes a pivot about its front wheels lasting the stock turn time.
**	Without car mode (Classic and CnCNet rulesets) it behaves as DriveLocomotionClass and turns on
**	the spot with the stock three-point short tracks.
*/
class WheeledLocomotionClass : public DriveLocomotionClass
{
		typedef DriveLocomotionClass BASECLASS;

	public:
		WheeledLocomotionClass(void) = default;
		virtual ~WheeledLocomotionClass(void) override = default;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual boolean STDMETHODCALLTYPE Process(void) override;
		virtual void STDMETHODCALLTYPE Do_Turn(DirType coord) override;
		virtual void STDMETHODCALLTYPE Stop_Moving(void) override;
		virtual void STDMETHODCALLTYPE Force_Track(int track, Coord coord) override;
		virtual boolean STDMETHODCALLTYPE Will_Jump_Tracks(void) override;

		// Whether car mode is active for this match (Definitive ruleset; deterministic across all peers).
		static bool Car_Mode_Allowed(void);

		// Whether it is turning on the spot.
		bool Is_Turning(void) const { return(InTurn); }

	protected:
		virtual bool Should_Jump_Tracks(void) const override;
		virtual bool Use_Car_Turning(void) const override;
		virtual void On_Track_Started(void) override;
		virtual void On_Track_Cleared(void) override;
		virtual bool Should_Snap_Turn_Before_Move(DirType body) const override;
		virtual bool While_Moving(bool just_started = false) override;
		virtual bool Start_Of_Move(bool & stop_processing, bool retry = true, bool force_straight = false) override;
		virtual bool Handle_Pre_Move_Turn(bool & stop_processing, bool retry, bool force_straight, FacingType & facing, Coord & dest, bool & out_result) override;
		virtual void Before_Reverse_Decision(void) override;
		virtual bool Can_Come_Round(void) override;

		// Distance in leptons from the centre to the point a turn on the spot pivots about.
		virtual int Pivot_Radius(void) const;

	private:
		enum class TurnKind : unsigned char
		{
			THREE_POINT,
			PIVOT
		};

		void Clear_Transient_Turn_State(void);
		bool Book_Own_Cell(Coord const & centre);
		bool Start_Pivot(int want16);
		bool Drive_Pivot(bool just_started);
		bool Finish_Turn(void);
		bool Hook_Fits(DirType body) const;
		bool Find_U_Turn(FacingType & out, FacingType & cross, bool & to_right) const;
		bool Try_U_Turn(void);
		bool Has_Way_Round(void) const;
		virtual bool Comes_Round_On_U_Turn(void) const override;
		bool Fixed_Gun_Target_Heading(int & heading16) const;
		void Build_Segment(void);
		bool Must_Stop_At_Head_To(int arrive16) const;
		int Allowed_Speed_Q8(void) const;
		void Apply_Car_Speed(void);
		bool Move_To_Pose(CarPath::Pose const & pose, bool first_step);
		bool Finish_Segment(int leftover);
		bool Drive_Three_Point_Turn(bool just_started);
		bool Settle_Short_Track(void);
		bool Auto_Reverse_Fits(bool begun) const;
		int Next_Hull16(FacingType next) const;
		bool Backs_Next_Step(void) const;

		/*
		**	Motion state. What an older save lacks of it is rebuilt from the saved position, facing, head-to
		**	cell and path.
		*/
		CarPath::Segment Seg;
		CarPath::Vec2 SegOrigin;
		int SegDistance = 0;
		int SegSpeedRem = 0;			// Exact fractional remainder for CAR_STEP_NUM/CAR_STEP_DEN scaling.
		bool HasSeg = false;
		Coord SegHeadTo;
		FacingType SegNext = FACING_NONE;
		bool SegReverse = false;
		bool SegStarted = false;
		bool CarOwnsTrack = false;		// The current step was started in car mode and is driven to its end that way.
		CellClass * AutoReverseCell = nullptr;	// The ReverseCell this class set, not one from a reverse-move order.
		bool InMoveStart = false;			// Inside Start_Of_Move, so a Do_Turn call is a turn the move needs.
		bool SegToCentre = true;			// The current segment ends on the head-to centre rather than a pass point.
		bool SegDestNone = false;			// DestinationCoord was COORD_NONE when the segment was built.
		FacingType LastStep = FACING_NONE;	// Facing of the step completed before this one, if known.
		bool Hook = false;					// This reverse step is the first half of a reverse hook.
		int HookHull16 = 0;					// Hull heading the reverse hook ends on.
		int UTurnSteps = 0;					// Steps of a U-turn still to drive.
		int UTurnArrive16 = 0;				// Exit heading at the side cell of a forward U-turn.
		FacingType UTurnCross = FACING_NONE;	// Second step of the U-turn (replan cancels it if changed).
		Cell LastIntermediateTriggerCell = Cell(0, 0);	// Transient guard against re-firing a curve cell trigger.

		CarPath::ThreePointTurn Turn;
		TurnKind Kind = TurnKind::THREE_POINT;
		int TurnLeg = 0;
		int TurnDistance = 0;
		int TurnTarget16 = 0;
		int PivotFrom16 = 0;
		int PivotTicks = 0;
		int PivotTick = 0;
		int PivotRadius = 0;
		bool InTurn = false;
};
