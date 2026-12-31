/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "infantryphysics.h"
#include "ipiggy.h"
#include "loco.h"

class CRCEngine;
class TechnoClass;

// Temporary piggyback locomotor carrying infantry along a deterministic integer
// knockback, blast launch, or allied side-step trajectory (infantryphysics.h).
class KnockbackLocomotionClass : public LocomotionClass, public IPiggyback
{
		typedef LocomotionClass BASECLASS;

	public:
		KnockbackLocomotionClass(void);
		virtual ~KnockbackLocomotionClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;
		void Compute_CRC(CRCEngine & crc) const;

		virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID * ppvObject) override;
		virtual ULONG STDMETHODCALLTYPE AddRef(void) override { return(BASECLASS::AddRef()); }
		virtual ULONG STDMETHODCALLTYPE Release(void) override { return(BASECLASS::Release()); }

		virtual boolean STDMETHODCALLTYPE Is_Moving(void) override;
		virtual Coord STDMETHODCALLTYPE Destination(void) override;
		virtual Coord STDMETHODCALLTYPE Head_To_Coord(void) override;
		virtual void STDMETHODCALLTYPE Move_To(Coord to) override;
		virtual void STDMETHODCALLTYPE Stop_Moving(void) override;
		virtual boolean STDMETHODCALLTYPE Power_On(void) override;
		virtual boolean STDMETHODCALLTYPE Power_Off(void) override;
		virtual boolean STDMETHODCALLTYPE Process(void) override;
		virtual LayerType STDMETHODCALLTYPE In_Which_Layer(void) override;
		virtual int STDMETHODCALLTYPE Apparent_Speed(void) override;

		virtual HRESULT STDMETHODCALLTYPE Begin_Piggyback(ILocomotion * pointer) override;
		virtual HRESULT STDMETHODCALLTYPE End_Piggyback(ILocomotion ** pointer) override;
		virtual boolean STDMETHODCALLTYPE Is_Ok_To_End(void) override;
		virtual HRESULT STDMETHODCALLTYPE Piggyback_CLSID(GUID * classid) override;
		virtual boolean STDMETHODCALLTYPE Is_Piggybacking(void) override { return(Piggybacker != NULL); }

		void Launch(InfantryPhysics::KnockbackState const & state, int source_house, int source_id, Coord const & resume_dest);
		void Reimpulse(InfantryPhysics::KnockbackState const & state, int source_house, int source_id);
		InfantryPhysics::KnockbackState const & Get_State(void) const { return(State); }

		// The locomotor that waits below this one, if there is any.
		ILocomotion * Carried(void) const { return(Piggybacker.GetInterfacePtr()); }

	private:
		TechnoClass * Resolve_Source(void) const;
		void Handle_Ground_Touch(int ground_z, Cell const & cur_cell);
		void Land(void);
		Coord Find_Landing_Spot(Cell const & start_cell) const;

		InfantryPhysics::KnockbackState State;
		int PeakZ;
		int SourceHouse;
		int SourceID;
		Coord ResumeDest;
		bool GroundTouchHandled;
		ILocomotionPtr Piggybacker;
};
