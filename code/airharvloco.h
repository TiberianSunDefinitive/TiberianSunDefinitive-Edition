/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "airharv.h"
#include "facing.h"
#include "ipiggy.h"
#include "loco.h"

class BuildingClass;
class CRCEngine;

/*
 * Piggyback VTOL flight locomotor for AerialHarvester= vehicles (e.g. OH-07 Orca Harvester).
 * The vehicle harvests on wheels using its native ground locomotor, piggybacks this locomotor
 * to fly to an offshore aerial refinery (or across water/cliffs/long distances), perches on
 * the rig's elevated helipad to unload, and hands control back to the ground locomotor on
 * landing back in a field.
 */
class AirHarvLocomotionClass : public LocomotionClass, public IPiggyback
{
		typedef LocomotionClass BASECLASS;

	public:
		AirHarvLocomotionClass(void);
		virtual ~AirHarvLocomotionClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;
		virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID * ppvObject) override;
		virtual ULONG STDMETHODCALLTYPE AddRef(void) override { return BASECLASS::AddRef(); }
		virtual ULONG STDMETHODCALLTYPE Release(void) override { return BASECLASS::Release(); }

		virtual void Serialize(SaveStreamClass & stream) override;
		void Compute_CRC(CRCEngine & crc) const;

		virtual HRESULT STDMETHODCALLTYPE Link_To_Object(void * object) override;
		virtual boolean STDMETHODCALLTYPE Is_Moving(void) override;
		virtual boolean STDMETHODCALLTYPE Is_Moving_Now(void) override;
		virtual Coord STDMETHODCALLTYPE Destination(void) override;
		virtual Coord STDMETHODCALLTYPE Head_To_Coord(void) override;
		virtual MoveType STDMETHODCALLTYPE Can_Enter_Cell(Cell cell) override;
		virtual boolean STDMETHODCALLTYPE Is_To_Have_Shadow(void) override { return true; }
		virtual Matrix3D STDMETHODCALLTYPE Draw_Matrix(int * key) override;
		virtual Matrix3D STDMETHODCALLTYPE Shadow_Matrix(int * key) override;
		virtual Point2D STDMETHODCALLTYPE Shadow_Point(void) override;
		virtual int STDMETHODCALLTYPE Z_Adjust(void) override;
		virtual LayerType STDMETHODCALLTYPE In_Which_Layer(void) override;
		virtual int STDMETHODCALLTYPE Apparent_Speed(void) override;
		virtual boolean STDMETHODCALLTYPE Process(void) override;
		virtual void STDMETHODCALLTYPE Move_To(Coord to) override;
		virtual void STDMETHODCALLTYPE Stop_Moving(void) override;
		virtual void STDMETHODCALLTYPE Do_Turn(DirType coord) override;
		virtual boolean STDMETHODCALLTYPE Power_On(void) override;
		virtual boolean STDMETHODCALLTYPE Power_Off(void) override;
		virtual void STDMETHODCALLTYPE Mark_All_Occupation_Bits(int mark) override;

		virtual HRESULT STDMETHODCALLTYPE Begin_Piggyback(ILocomotion * pointer) override;
		virtual HRESULT STDMETHODCALLTYPE End_Piggyback(ILocomotion ** pointer) override;
		virtual boolean STDMETHODCALLTYPE Is_Ok_To_End(void) override;
		virtual HRESULT STDMETHODCALLTYPE Piggyback_CLSID(GUID * classid) override;
		virtual boolean STDMETHODCALLTYPE Is_Piggybacking(void) override { return Piggybacker != NULL; }

		// Starts or redirects a flight. dock_landing lands at to.Z on an aerial refinery pad;
		// holding_hover cruises to to and hovers at cruise height waiting for a busy pad.
		void Fly_To(Coord const & to, bool dock_landing, bool holding_hover);

		// Initializes the craft parked on an aerial refinery helipad (e.g. free capture spawn).
		void Begin_Perched(Coord const & pad_coord);

		bool Is_Perched(void) const { return CurrentState == AirHarv::STATE_PERCHED; }
		bool Is_Holding_Hover(void) const { return IsHoldingHover && CurrentState == AirHarv::STATE_HOVERING; }
		int Flight_State(void) const { return CurrentState; }
		int Pose_Frame(void) const;
		float Downwash_Strength(void) const;

		// The height of the ground, the bridge or the dock's roof under a place of the harvester.
		int Surface_Z_Below(Coord const & at) const;

	private:
		void Process_Pre_Takeoff(void);
		void Process_Ascent(void);
		void Process_Cruise(void);
		void Process_Hover(void);
		void Process_Descent(void);
		void Process_Perched(void);
		void Movement_AI(void);
		void Finish_Ground_Landing(void);
		bool Resolve_Ground_Landing_Spot(Coord const & desired, Coord & resolved) const;
		int Desired_Terrain_Clearance(void) const;
		BuildingClass * Active_Aerial_Dock(void) const;
		BuildingClass const * Nearest_Blocking_Aerial_Refinery(Coord const & dest, BuildingClass const * ignore_dock) const;

		int Effective_Turn_Rate(void) const;
		int Effective_Speed(void) const;
		double Effective_Climb(void) const;
		int Effective_Cruise_Height(void) const;
		double Effective_Acceleration(void) const;
		double Effective_Wobble_Step(void) const;
		int Effective_Wobble_Deviation(void) const;

		Coord HeadToCoord;
		int CurrentState;
		int PreTakeoffTick;
		int TakeoffBaseZ;
		int TargetLandingZ;
		int FlightLevel;
		FacingClass Facing;
		double CurrentSpeed;
		double TargetSpeed;
		double CurrentWobble;
		bool IsMoving;
		bool IsLanding;
		bool IsDockLanding;
		bool IsHoldingHover;
		ILocomotionPtr Piggybacker;
};
