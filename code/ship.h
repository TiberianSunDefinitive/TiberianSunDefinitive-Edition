/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "ipiggy.h"
#include "loco.h"


class CRCEngine;


/*
 * Water-only naval locomotor. Moves ships smoothly from water cell to water cell,
 * rotating the hull toward each step via ROT, staying on the water surface beneath
 * intact bridges, spawning surface wakes, and refusing non-water terrain.
 */
class ShipLocomotionClass : public LocomotionClass, public IPiggyback
{
		typedef LocomotionClass BASECLASS;

	public:
		ShipLocomotionClass(void);
		virtual ~ShipLocomotionClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID * ppvObject) override;
		virtual ULONG STDMETHODCALLTYPE AddRef(void) override {return(BASECLASS::AddRef());}
		virtual ULONG STDMETHODCALLTYPE Release(void) override {return(BASECLASS::Release());}

		virtual boolean STDMETHODCALLTYPE Is_Moving(void) override;
		virtual Coord STDMETHODCALLTYPE Destination(void) override;
		virtual Coord STDMETHODCALLTYPE Head_To_Coord(void) override;
		virtual MoveType STDMETHODCALLTYPE Can_Enter_Cell(Cell cell) override;
		virtual Matrix3D STDMETHODCALLTYPE Draw_Matrix(int * key) override;
		virtual Matrix3D STDMETHODCALLTYPE Shadow_Matrix(int * key) override;
		virtual boolean STDMETHODCALLTYPE Process(void) override;
		virtual void STDMETHODCALLTYPE Move_To(Coord to) override;
		virtual void STDMETHODCALLTYPE Stop_Moving(void) override;
		virtual void STDMETHODCALLTYPE Do_Turn(DirType dir) override;
		virtual void STDMETHODCALLTYPE Force_Immediate_Destination(Coord coord) override;
		virtual void STDMETHODCALLTYPE Force_New_Slope(int ramp) override;
		virtual LayerType STDMETHODCALLTYPE In_Which_Layer(void) override;
		virtual boolean STDMETHODCALLTYPE Is_Moving_Now(void) override;
		virtual int STDMETHODCALLTYPE Apparent_Speed(void) override;
		virtual FireErrorType STDMETHODCALLTYPE Can_Fire(void) override;
		virtual void STDMETHODCALLTYPE Mark_All_Occupation_Bits(int mark) override;
		virtual boolean STDMETHODCALLTYPE Is_Moving_Here(Coord to) override;
		virtual void STDMETHODCALLTYPE Lock(void) override;
		virtual void STDMETHODCALLTYPE Unlock(void) override;

		virtual HRESULT STDMETHODCALLTYPE Begin_Piggyback(ILocomotion * pointer) override;
		virtual HRESULT STDMETHODCALLTYPE End_Piggyback(ILocomotion ** pointer) override;
		virtual boolean STDMETHODCALLTYPE Is_Ok_To_End(void) override;
		virtual HRESULT STDMETHODCALLTYPE Piggyback_CLSID(GUID * classid) override;
		virtual boolean STDMETHODCALLTYPE Is_Piggybacking(void) override {return(Piggybacker != NULL);}

		void Compute_CRC(CRCEngine & crc) const;

	private:
		void Movement_AI(bool first_pass);
		bool Start_Next_Step(bool first_pass);
		bool Advance_Current_Step(void);
		void Stop_Now(bool clear_destination);

		// Final water coordinate this vessel is cruising toward, or COORD_NONE when idle.
		Coord DestinationCoord;

		// Center coordinate of the immediate water cell step under way, or COORD_NONE.
		Coord HeadToCoord;

		// True while either a journey destination or an in-flight cell step remains active.
		bool IsMoving;

		// True only while advancing toward HeadToCoord (not stalled on blockage or turning).
		bool IsReallyMoving;

		// Matches DriveLocomotionClass: permits End_Piggyback handoff once unlocked and stopped.
		bool IsLocomotorUnlocked;

		// Underlying locomotor preserved across piggyback transitions.
		ILocomotionPtr Piggybacker;
};
