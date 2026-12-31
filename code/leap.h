/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "cliffleap.h"
#include "ipiggy.h"
#include "loco.h"


class CRCEngine;

/*
 * Carries a CliffLeap= vehicle up or down a cliff on a whole-number arc (cliffleap.h). It is borrowed for the one
 * leap, like the drop pod, and hands the vehicle's own locomotor back on landing.
 */
class LeapLocomotionClass : public LocomotionClass, public IPiggyback
{
		typedef LocomotionClass BASECLASS;

	public:
		LeapLocomotionClass(void);
		virtual ~LeapLocomotionClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;
		void Compute_CRC(CRCEngine & crc) const;

		virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID * ppvObject) override;
		virtual ULONG STDMETHODCALLTYPE AddRef(void) override {return(BASECLASS::AddRef());}
		virtual ULONG STDMETHODCALLTYPE Release(void) override {return(BASECLASS::Release());}

		virtual boolean STDMETHODCALLTYPE Is_Moving(void) override;
		virtual Coord STDMETHODCALLTYPE Destination(void) override;
		virtual Coord STDMETHODCALLTYPE Head_To_Coord(void) override;
		virtual void STDMETHODCALLTYPE Move_To(Coord to) override;
		virtual void STDMETHODCALLTYPE Stop_Moving(void) override;
		virtual boolean STDMETHODCALLTYPE Power_On(void) override;
		virtual boolean STDMETHODCALLTYPE Power_Off(void) override;
		virtual boolean STDMETHODCALLTYPE Process(void) override;
		virtual LayerType STDMETHODCALLTYPE In_Which_Layer(void) override;
		virtual Matrix3D STDMETHODCALLTYPE Draw_Matrix(int * key) override;
		virtual int STDMETHODCALLTYPE Apparent_Speed(void) override;

		virtual HRESULT STDMETHODCALLTYPE Begin_Piggyback(ILocomotion * pointer) override;
		virtual HRESULT STDMETHODCALLTYPE End_Piggyback(ILocomotion ** pointer) override;
		virtual boolean STDMETHODCALLTYPE Is_Ok_To_End(void) override;
		virtual HRESULT STDMETHODCALLTYPE Piggyback_CLSID(GUID * classid) override;
		virtual boolean STDMETHODCALLTYPE Is_Piggybacking(void) override {return(Piggybacker != NULL);}

		// Aims the leap from where the object stands to the landing coordinate.
		void Launch(Coord const & to);

		// The locomotor that waits below this one, if there is any.
		ILocomotion * Carried(void) const {return(Piggybacker.GetInterfacePtr());}

	private:
		bool Is_Hover_Piggyback(void);
		int Target_Hover_AGL(void);
		bool Is_Spring(void) const;
		CliffLeap::Flight Flight_Plan(void) const;
		Coord Coord_At(CliffLeap::Flight const & flight, int tick) const;
		void Land(void);
		void Hurt_On_Landing(void);
		bool Is_Landing_Blocked(Cell const & cell) const;
		Cell Free_Landing_Beside(Cell const & cell) const;

		/*
		 * Where the leap started and where it lands, both on the ground (Z is the ground height).
		 */
		Coord From;
		Coord To;

		/*
		 * Game ticks into the leap, and how many it lasts. Tick 0 is spent turning to face the landing.
		 */
		int Tick;
		int Ticks;

		/*
		 * How far above the straight line from take-off to landing the arc peaks, in leptons.
		 */
		int Apex;

		/*
		 * The vehicle's own locomotor, handed back on landing.
		 */
		ILocomotionPtr Piggybacker;
};
