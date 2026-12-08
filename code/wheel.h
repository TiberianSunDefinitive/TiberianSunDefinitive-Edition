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
**	vehicle still reserves and enters one cell at a time and stops on cell centres, but drives
**	a curve from its actual position and heading to each next centre (carpath.h) instead of the
**	stock point tracks. Turns over 90 degrees become a short reverse or a three-point turn in its
**	own cell. Without car mode (Classic and CnCNet rulesets) it behaves as DriveLocomotionClass
**	and turns on the spot with the stock three-point short tracks.
**	Shares the exact serialized state layout of DriveLocomotionClass.
*/
class WheeledLocomotionClass : public DriveLocomotionClass
{
		typedef DriveLocomotionClass BASECLASS;

	public:
		WheeledLocomotionClass(void) = default;
		virtual ~WheeledLocomotionClass(void) override = default;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual void STDMETHODCALLTYPE Do_Turn(DirType coord) override;
		virtual void STDMETHODCALLTYPE Stop_Moving(void) override;
		virtual void STDMETHODCALLTYPE Force_Track(int track, Coord coord) override;
		virtual boolean STDMETHODCALLTYPE Will_Jump_Tracks(void) override;

		// Whether car mode is active for this match (Definitive ruleset; deterministic across all peers).
		static bool Car_Mode_Allowed(void);

	protected:
		virtual bool Should_Jump_Tracks(void) const override;
		virtual bool Use_Car_Turning(void) const override;
		virtual void On_Track_Started(void) override;
		virtual void On_Track_Cleared(void) override;
		virtual bool Should_Snap_Turn_Before_Move(DirType body) const override;
		virtual bool While_Moving(bool just_started = false) override;
		virtual bool Start_Of_Move(bool & stop_processing, bool retry = true, bool force_straight = false) override;
		virtual void Before_Reverse_Decision(void) override;

	private:
		void Clear_Transient_Turn_State(void);
		void Build_Segment(void);
		bool Must_Stop_At_Head_To(int arrive16) const;
		int Allowed_Speed_Q8(void) const;
		void Apply_Car_Speed(void);
		bool Move_To_Pose(CarPath::Pose const & pose, bool first_step);
		bool Finish_Segment(int leftover);
		bool Drive_Three_Point_Turn(bool just_started);
		bool Settle_Short_Track(void);
		bool Auto_Reverse_Fits(void) const;
		int Next_Hull16(FacingType next) const;

		/*
		**	Runtime-only motion state, rebuilt from the saved position, facing, head-to cell and path
		**	when missing, so the serialized layout stays identical to DriveLocomotionClass.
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

		CarPath::ThreePointTurn Turn;
		int TurnLeg = 0;
		int TurnDistance = 0;
		int TurnTarget16 = 0;
		bool InTurn = false;
};
