/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/SUPER.H 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SUPER.H                                                      *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : 07/28/95                                                     *
 *                                                                                             *
 *                  Last Update : July 28, 1995 [JLB]                                          *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "abstract.h"
#include "ftimer.h"
#include "timer.h"

class SuperWeaponTypeClass;
class HouseClass;
class FootClass;
class ObjectClass;

class SuperClass : public AbstractClass
{
		typedef AbstractClass BASECLASS;

	public:
		SuperClass(void);
		SuperClass(SuperWeaponTypeClass * type, HouseClass * owner);
		virtual ~SuperClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual int What_Am_I(void) const override {return(SuperClass::Fetch_RTTI());};

		virtual RTTIType Fetch_RTTI(void) const override {return(RTTI_SUPERWEAPON);}

		virtual void Compute_CRC(CRCEngine & crc) const override;

		void Detach(AbstractClass const * target, bool all);

		bool Suspend(bool on);
		bool Enable(bool onetime = false, bool player=false, bool quiet=false);
		void Forced_Charge(bool player=false);
		void Restore_Charge(int parts, int of);
		void Place(Cell const & cell, bool player);
		void Drop_Pods(Cell const & cell) const;
		int Drop_Pod_Payload(Cell const & cell) const;
		int Launch_Support_Aircraft(Cell const & cell, AbstractClass * target) const;
		bool Launch_Support_Transport(Cell const & cell) const;
		static bool Is_Support_Loaner(FootClass const * foot);
		static Cell Support_Exit_Cell(Cell const & from);
		static Cell Start_Side_Cell(HouseClass const * house, Cell const & fallback);
		static Cell Support_Arrival_Cell(HouseClass const * house, Cell const & target);
		static bool Support_Arrives_From_Edge(SuperWeaponTypeClass const * type);
		static bool Is_Borrowed_Dropship(ObjectClass const * object);
		static bool Is_Shielded_Dropship(ObjectClass const * object);
		static bool Support_Loaner_AI(FootClass * foot);
		static AbstractClass * Support_Next_Target(FootClass const * foot);
		static Cell Support_Landing_Cell(SuperWeaponTypeClass const * type, Cell const & want);
		static Cell Drop_Pod_Landing_Cell(SuperWeaponTypeClass const * type, Cell const & want);
		static void Support_Leaves(FootClass const * foot);
		static void Support_Notice(SuperWeaponTypeClass const * type, char const * text);
		void Deactivate_Firestorm(int, bool player) const;
		bool AI(bool player=false);
		bool Remove(void);
		void Impatient_Click(void) const;
		int Anim_Stage(void) const;
		bool Discharged(bool player, Cell const & cell);
		bool Can_Place(void) const;
		bool Is_Storm_Bound(void) const;
		bool Is_Unaffordable(void) const;
		bool Is_Charging(void) const;
		bool Is_Powered(void) const;
		bool Is_Ready(void) const {return(IsReady);}
		bool Is_Charge_Draining(void) const;
		bool Is_Present(void) const {return(IsPresent);}
		bool Is_One_Time(void) const {return(IsOneTime && IsPresent);}

		/*
		 * A radar scan's reveal wave (scanwave.h). Scan_Wave_AI runs once a game frame for every super weapon, present
		 * or not, and opens the shroud behind the front; Scan_Wave reports a wave in flight for its front to be drawn.
		 */
		void Scan_Wave_AI(void);
		bool Scan_Wave(Coord & coord, int & radius, int & elapsed, int & frames) const;

		char const * State_String(void) const;

	public:
		/*
		 * This points to the type class that describes this super weapon -- its recharge
		 * time, its cameo, and the action it performs when it is unleashed.
		 */
		SuperWeaponTypeClass *Class;

		bool Recharge(bool player=false);

		/*
		 * This is the house that owns this super weapon and that is credited as the
		 * attacker for whatever the weapon unleashes.
		 */
		HouseClass * House;

		CDTimerClass<FrameTimerClass> Control;

	public:
		/*
		 * If this super weapon lasts only as long as the house owns a building that grants
		 * it, then this flag will be true. A trigger action can clear it to hand the weapon
		 * over permanently.
		 */
		bool NeedsBuilding;
	private:
		bool IsPresent;
		bool IsOneTime;
		bool IsReady;
		bool IsSuspended;

		int OldStage;

		/*
		 * This is where a charge drain weapon (such as the firestorm defense) sits in its
		 * cycle. Such a weapon charges to full, stays ready until it is switched on, and
		 * then drains back down while it is running instead of discharging in one shot.
		 */
		enum {
			SUSPENDED = -1,
			CHARGING,
			READY,
			FIRESTORM_ON
		} ChargeDrainState;

		/*
		 * The radar scan wave in flight: the point and radius the scan reveals, the game frame it landed on (-1 when no
		 * wave is in flight) and the frames the wave takes. Saved from SaveStamps::Scan_Wave on. ScanUnmapped is the
		 * local player's unmapped cell count at landing, for the debug log only.
		 */
		Coord ScanCoord;
		int ScanRadius;
		int ScanFrame;
		int ScanFrames;
		int ScanUnmapped;

		void Scan_Reveal(int radius);
		void Scan_Wave_Finish(void);

		enum {
			ANIMATION_STAGES=54
		};
};
