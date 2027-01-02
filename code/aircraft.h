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

/* $Header: /CounterStrike/AIRCRAFT.H 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : AIRCRAFT.H                                                   *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : July 22, 1994                                                *
 *                                                                                             *
 *                  Last Update : November 28, 1994 [JLB]                                      *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "carryallrules.h"
#include "foot.h"
#include "iflyctrl.h"

class AircraftTypeClass;
class UnitClass;


/*
**	This aircraft class is used for all flying sentient objects. This includes fixed wing
**	aircraft as well as helicopters. It excludes bullets even though some bullets might
**	be considered to be "flying" in a loose interpretatin of the word.
*/
class AircraftClass : public FootClass, public IFlyControl
{
		typedef FootClass BASECLASS;

	public:
		/*
		**	This is a pointer to the class control structure for the aircraft.
		*/
		AircraftTypeClass * Class;

		//-----------------------------------------------------------------------------
		AircraftClass(AircraftTypeClass const * type = NULL, HouseClass * house = NULL);
		virtual ~AircraftClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;
		virtual HRESULT STDMETHODCALLTYPE Load(IStream * stream) override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Post_Load(void) override;

		virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, LPVOID * ppvObject) override;
		virtual ULONG STDMETHODCALLTYPE AddRef(void) override;
		virtual ULONG STDMETHODCALLTYPE Release(void) override;

		/*
		 * IFlyControl methods.
		 */
		virtual LONG STDMETHODCALLTYPE Landing_Altitude(void) override;
		virtual LONG STDMETHODCALLTYPE Landing_Direction(void) override;
		virtual BOOL STDMETHODCALLTYPE Is_Loaded(void) override;
		virtual LONG STDMETHODCALLTYPE Is_Strafe(void) override;
		virtual LONG STDMETHODCALLTYPE Is_Locked(void) override;

		virtual void Init(void) override;
		virtual void Detach(AbstractClass const * target, bool all = true) override;

		virtual bool Commence(void) override;
		virtual bool Ready_To_Commence(void) override;

		virtual int Do_MISSION_ATTACK(void) override;
		virtual int Do_MISSION_UNLOAD(void) override;
		virtual int Do_MISSION_HUNT(void) override;
		virtual int Do_MISSION_RETREAT(void) override;
		virtual int Do_MISSION_MOVE(void) override;
		virtual int Do_MISSION_ENTER(void) override;
		virtual int Do_MISSION_GUARD(void) override;
		bool Near_Friendly_Structure(void) const;
		bool Holds_Hover(void) const;
		bool Is_Over_Open_Water(void) const;
		bool Is_Picking_Up_Unit(void) const;
		bool Refuses_Landing_Here(void) const;
		void Start_Water_Hover(void);
		int Water_Hover_Ticks(void) const { return(WaterHoverTicks); }
		virtual int Do_MISSION_GUARD_AREA(void) override;
		virtual int Do_MISSION_PATROL(void) override;

		virtual void Assign_Destination(AbstractClass * target, bool = true) override;
		virtual void Assign_Target(AbstractClass * target) override;

		/*
		**	Query functions.
		*/
		virtual RTTIType Fetch_RTTI(void) const override;
		virtual void Compute_CRC(CRCEngine &) const override;
		virtual LayerType In_Which_Layer(void) const override;
		virtual bool On_Ground(void) const override;
		virtual bool In_Air(void) const override;
		virtual bool Considered_Vehicle(void) const override;
		UnitClass * Toted_Vehicle(void) const;
		int Drawn_Lift(void) const;
		int Clear_Lift(void) const;
		static bool Load_Shadow(UnitClass const & load, Point2D & pixel, float & rest_x, float & rest_y);
		static void Clear_Drawn_Lift(void);
		bool Has_Toted_Vehicle(void) const;
		bool Is_Low_Loaded_Carryall(void) const;
		virtual DirType Turret_Facing(void) const override;
		virtual MoveType Can_Enter_Cell(CellClass const * cell, FacingType facing = FACING_NONE, int cell_height = -1, CellClass const * = 0, bool = true) const override;
		virtual ObjectTypeClass const * Class_Of(void) const override;
		virtual char const * Full_Name(void) const override;
		virtual ActionType What_Action(ObjectClass const *, bool disallow_force = false) const override;
		virtual ActionType What_Action(Cell const &, bool check_fog = false, bool disallow_force = false) const override;
		virtual FacingType Desired_Load_Dir(ObjectClass * passenger, Cell & moveto) const override;
		AbstractClass * Good_Fire_Location(AbstractClass * target) const;
		bool Cell_Seems_Ok(Cell const & cell, bool landing=false) const;
		Dir256 Pose_Dir(void) const;
		AbstractClass * Good_LZ(void) const;
		virtual DirType Fire_Direction(void) const override;
		virtual bool Can_Player_Fire(void) const override;
		bool Can_Engage_Air(void) const;
		bool Engage_Air_Threat(void);
		bool Is_HTOL_Air_Attack(void) const;
		bool Is_HTOL_Air_Chasing(void) const;
		bool Is_HTOL_Air_Breaking_Off(void) const;
		int Active_Attack_Weapon(void) const { return(ActiveWeapon); }
		bool Target_Hidden_Unfirable(void) const;
		bool Fires_While_Moving(void);
		bool Can_Shoot_In_Motion(void);
		virtual FireErrorType Can_Fire(AbstractClass * target, int which) const override;
		virtual bool Can_Deploy_Now(void) const override;
		virtual bool Should_Delete_Off_Map(void) override;

		/*
		**	Landing zone support functionality.
		*/
		virtual bool Is_LZ_Clear(AbstractClass * target) const override;
		AbstractClass * New_LZ(AbstractClass * oldlz) const;
		BuildingClass * Find_Free_Airstrip(void) const;
		bool HTOL_Return_To_Base(Coord const & fallback_anchor = COORD_NONE);

		/*
		**	Object entry and exit from the game system.
		*/
		virtual bool Unlimbo(Coord const & , Dir256 facing = DIR_N) override;

		/*
		**	Display and rendering support functionality. Supports imagery and how
		**	object interacts with the map and thus indirectly controls rendering.
		*/
		virtual void Look(bool incremental=false, bool=false) override;
		virtual int Look_Range(void) const override;
		bool Is_Rotorcraft(void) const;
		void Process_Rotor_Wash(void);
		void Draw_Rotors(Point2D const & xy, Rect const & cliprect) const;
		virtual int Exit_Object(TechnoClass *) override;
		virtual void Draw_It(Point2D const & point, Rect const & cliprect) const override;

		/*
		**	User I/O.
		*/
		virtual bool Active_Click_With(ActionType action, ObjectClass * object, bool) override;
		virtual bool Active_Click_With(ActionType action, Cell const & cell, bool) override;
		virtual void Player_Assign_Mission(MissionType mission, AbstractClass * target=NULL, AbstractClass * destination=NULL) override;
		void Queue_Flight(AbstractClass * destination);

		/*
		**	Combat related.
		*/
		virtual ResultType Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced=false, bool=false) override;
		virtual BulletClass * Fire_At(AbstractClass * target, int which) override;
		virtual void Reduce_Ammunition(void) override;
		void Spend_Pending_Ammo(void);
		int Effective_Salvo_Shots(void);
		bool Crash(TechnoClass * source);

		/*
		**	AI.
		*/
		int Paradrop_Cargo(void);
		void Drop_Off_Cargo(void);
		virtual bool Eject_Passenger(FootClass * passenger) override;
		virtual void AI(void) override;
		virtual bool Enter_Idle_Mode(bool initial = false, bool = true) override;
		virtual RadioMessageType Receive_Message(RadioClass * from, RadioMessageType message, intptr_t & param) override;
		virtual void Scatter(Coord const & threat, bool forced=false, bool nokidding=false) override;

		/*
		**	Scenario and debug support.
		*/
#ifdef _DEBUG
		virtual void Debug_Dump(MonoClass *mono) const override;
#endif

		/*
		**	File I/O.
		*/
		static void Read_INI(CCINIClass const & ini);
		static void Write_INI(CCINIClass & ini);

	public:

		/*
		 * If this aircraft has fired during its current attack run, then this flag will be
		 * true. The ammunition is deducted when the run ends rather than at each shot, so a
		 * strafing pass costs one round however many shots it fires.
		 */
		bool IsToSpendAmmo;
		int SalvoShotsRemaining;

		// Owning aircraft spawner (carrier) while bound to its launch bay.
		TechnoClass * SpawnOwner;

		/*
		**	If this is a passenger carrying aircraft then this flag will be set. This is
		**	necessary because once the passengers are unloaded, the fact that it was a
		**	passenger carrier must still be known.
		*/
		bool Passenger;

		/// Unused
		bool IsKamikaze;

		/// Unused
		bool field_35B;

		/*
		 * If this aircraft is committed to a strafing run, then this flag will be true. It
		 * is reported to the locomotor through Is_Locked so the aircraft will hold its
		 * heading, and it keeps the aircraft from commencing a new order until the run ends.
		 */
		bool IsLockedStraight;

	private:
		/*
		**	This timer controls when the aircraft will reveal the terrain around itself.
		**	When this timer expires and this aircraft has a sight range, then the
		**	look around process will occur.
		*/
		CDTimerClass<FrameTimerClass> SightTimer;

		/*
		**	Most attack aircraft can make several attack runs. This value contains the
		**	number of attack runs the aircraft has left. When this value reaches
		**	zero then the aircraft is technically out of ammo.
		*/
		int AttacksRemaining;

		/*
		 * If the aircraft is at a good point to change orders, then this
		 * flag will be set to true.
		 */
		bool IsReadyToCommence;

		/*
		 * Consecutive game frames the current target has been one this aircraft cannot fire
		 * on. When it reaches Rule->AircraftGiveUpFrames the target is dropped.
		 */
		int CantFireFrames;

		/*
		 * The weapon (0 primary, 1 secondary) the attack mission uses for the current pass.
		 * It changes only when a new attack location is picked, because the locomotor reads
		 * it through Is_Strafe and must see the same answer for a whole pass.
		 */
		int ActiveWeapon;

		// Ticks left of hovering over water it was sent onto (hoverhold.h), Definitive rules only; 0 = none.
		int WaterHoverTicks;

		// Diagnostic only: the game frame of the last "cannot fire" log line. Not saved or checksummed.
		int CantFireLogFrame;

		// True when an HTOL aircraft is actively seeking an airstrip dock (RTB / lost strip), false when ordered to loiter.
		bool HTOLWantsDock;

		bool Is_Target_Unfirable(void) const;
		bool Weapon_Can_Hit(AbstractClass * target, int which) const;
		bool Secondary_Engages_Air(void) const;
		int Pick_Attack_Weapon(void) const;
		WeaponTypeClass const * Active_Weapon(void) const;
		void Log_Cant_Fire(char const * state);

		int Do_MISSION_MOVE_Carryall(void);
		bool Has_Queued_Flight(void) const;
		bool Fly_To_Next_Queued(void);
		bool Passes_Queued_Point(void);
		bool Is_Busy_Dock_For_Me(BuildingClass const * building) const;
		int Do_MISSION_MOVE_Normal(void);

		/*
		 * This is the name of the scenario INI section that lists the aircraft to be
		 * placed upon the map when the scenario begins.
		 */
		static char const * const INI_NAME;
};


inline AircraftClass * AbstractClass::As_AircraftClass(void)
{
	return(dynamic_cast<AircraftClass *>(this));
}


inline AircraftClass const * AbstractClass::As_AircraftClass(void) const
{
	return(dynamic_cast<AircraftClass const *>(this));
}


bool Counts_As_Civ_Evac(ObjectClass const * candidate);
