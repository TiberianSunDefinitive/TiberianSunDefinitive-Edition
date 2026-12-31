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

/* $Header: /CounterStrike/INFANTRY.H 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : INFANTRY.H                                                   *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : August 15, 1994                                              *
 *                                                                                             *
 *                  Last Update : August 15, 1994   [JLB]                                      *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "_infantr.h"
#include "foot.h"

#include "do.hh"
#include "fear.hh"


class InfantryClass : public FootClass
{
		typedef FootClass BASECLASS;

	public:
		InfantryTypeClass * Class;

		/*
		**	If the infantry is undergoing some choreographed animation sequence, then
		**	this holds the particular sequence number. The frame of animation is kept
		**	track of by the regular frame tracking system. When performing an animation
		**	sequence, the infantry cannot perform anything else (even move).
		*/
		DoType Doing;

		/*
		**	Certain infantry will either perform some comment or say something after an
		**	amount of time has expired subsequent to an significant event. This is the
		**	timer the counts down.
		*/
		CDTimerClass<FrameTimerClass> Comment;

		/*
		**	The fear rating of this infantry unit. The more afraid the infantry, the more
		**	likely it is to panic and seek cover.
		*/
		FearType Fear;

		/*
		 * If this infantry has gone berzerk, then this flag will be true. A berzerk soldier
		 * no longer spares its allies when picking targets, so it attacks whatever is nearby.
		 */
		bool IsBerzerk;

		/*
		**	If this civilian is actually a technician, then this flag will be true.
		**	It should only be set for the civilian type infantry. Typically, the
		**	technician appears after a building is destroyed.
		*/
		bool IsTechnician;

		/*
		**	If the infantry just performed some feat, then it may respond with an action.
		**	This flag will be true if an action is to be performed when the Comment timer
		**	has expired.
		*/
		bool IsStoked;

		/*
		**	This flag indicates if the infantry unit is prone. Prone infantry become that way
		**	when they are fired upon. Infantry in the prone position are less vulnerable to
		**	combat.
		*/
		bool IsProne;

		/*
		 * The player's Prone order holds this infantry down (proneorder.h; Definitive rules only). It
		 * lies down when it can, crawls when moving and does not get up until the hold is released.
		 */
		bool IsHoldingProne = false;

		/*
		 * Fire on the move (Definitive rules, [General] InfantryFireOnMove). MoveFireCell is the
		 * destination of a move order kept while the soldier stands for one shot, NULL otherwise.
		 * MoveFireFrame is the frame the stop began, or while walking the first frame another stop
		 * may begin. IsMoveFireShot says the shot of the current stop has started. Saved from save
		 * format 0x00022D.
		 */
		CellClass * MoveFireCell = nullptr;
		int MoveFireFrame = 0;
		bool IsMoveFireShot = false;

		/*
		 * The land mines this soldier has left to lay (InfantryTypeClass::MineType), filled up again in a barracks.
		 */
		int Mines = 0;
		int Flares = 0;

		/*
		**	If the infantry is allowed to move one cell from one zone to another, then this
		**	flag will be true. It exists only so that when a bridge is destroyed, the bomb
		**	placer is allowed to run from the destroyed bridge cell back onto a real cell.
		*/
		bool IsZoneCheat;

		/*
		**	This flag is set for the dogs, when they launch into bullet mode.
		**	it's to remember if the unit was selected, and if it was, then
		**	when the dog is re-enabled, he'll reselect himself.
		*/
		bool WasSelected;

		/*
		 * This is how long this infantry remains paralyzed by a webbing warhead, in game
		 * frames. While it counts down the infantry cannot move and struggles in place.
		 */
		CDTimerClass<FrameTimerClass> ProneStruggleTimer;

		// Developer log only; never saved and never read by the simulation.
		int AnimWatchDoing;
		int AnimWatchSince;
		bool AnimWatchReported;

		/*
		 * This is the countdown between map reveals for a moving infantry. Revealing the
		 * shroud is expensive, so a walking soldier only looks around once a second.
		 */
		CDTimerClass<FrameTimerClass> LookTimer;

		/*---------------------------------------------------------------------
		**	Constructors, Destructors, and overloaded operators.
		*/
		InfantryClass(InfantryTypeClass const * type = NULL, HouseClass * house = NULL);
		virtual ~InfantryClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;
		virtual HRESULT STDMETHODCALLTYPE Load(IStream * stream) override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Post_Load(void) override;

		/*---------------------------------------------------------------------
		**	Member function prototypes.
		*/
		virtual void Init(void) override;

		virtual void Assign_Destination(AbstractClass *, bool=true) override;
		void Take_Soldier_Variant(void);

		/*
		**	Query functions.
		*/
		virtual RTTIType Fetch_RTTI(void) const override;
		virtual void Compute_CRC(CRCEngine &) const override;
		virtual bool Is_Ready_To_Random_Animate(void) const override;
		virtual void const * Get_Image_Data(void) const override;
		int Shape_Number(void) const;
		int Shape_Slot(void) const;
		int Render_Shape_Number(void) const;
		bool Has_Glide_Art(void) const;
		bool Has_Own_Shadows(ShapeSet const * image) const;
		bool Is_Gliding(void) const;
		virtual ObjectTypeClass const * Class_Of(void) const override;
		virtual const char * Full_Name(void) const override;

		// Is the disguise what the local player sees? Only enemies do; the owner and allies see the real soldier.
		bool Is_Disguise_Shown(void) const;

		// What the local player sees, disguise included: the type and house to draw, and the flags for one of its images.
		InfantryTypeClass const * Shown_Class(void) const;
		HouseClass const * Shown_House(void) const;
		ShapeFlags_Type Sidecar_Flags(ShapeSet const * image) const;

		/*
		**	Object entry and exit from the game system.
		*/
		virtual bool Unlimbo(Coord const & coord, Dir256 facing) override;
		virtual bool Paradrop(Coord const & coord) override;
		virtual bool Limbo(void) override;
		virtual void Detach(AbstractClass const * target, bool all) override;

		/*
		**	Display and rendering support functionality. Supports imagery and how
		**	object interacts with the map and thus indirectly controls rendering.
		*/
		virtual void Draw_It(Point2D const & point, Rect const & cliprect) const override;

		/*
		**	User I/O.
		*/
		virtual bool Active_Click_With(ActionType action, ObjectClass * object, bool) override;
		virtual bool Active_Click_With(ActionType action, Cell const & cell, bool) override;

		/*
		**	Combat related.
		*/
		virtual ActionType What_Action(ObjectClass const *, bool disallow_force = false) const override;
		virtual ActionType What_Action(Cell const &, bool check_fog = false, bool disallow_force = false) const override;
		virtual BulletClass * Fire_At(AbstractClass * target, int which) override;
		virtual ResultType Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source=0, bool forced=false, bool=false) override;
		virtual FireErrorType Can_Fire(AbstractClass * target, int which) const override;
		virtual void Assign_Target(AbstractClass *) override;
		virtual void Set_Occupy_Bit(Coord const & coord) override;
		virtual void Clear_Occupy_Bit(Coord const & coord) override;
		virtual bool Is_Renovator(void) const override;

		virtual void On_Movement_Blocked(void) override;
		virtual bool JumpJet_To_Walk(void) override;

		/*
		**	Driver control support functions. These are used to control cell
		**	occupation flags and driver instructions.
		*/
		virtual bool Stop_Driver(void) override;
		virtual bool Start_Driver(Coord & coord) override;

		/*
		**	AI.
		*/
		virtual void AI(void) override;
		void Fear_AI(void);

		// Does Tiberium hurt this soldier (alive, not proof, not a healer)?
		bool Is_Hurt_By_Tiberium(void) const;

		// A cell with no Tiberium next to the given one for a soldier that Tiberium hurts to end a move on, or the given cell.
		Cell Clear_Of_Tiberium(Cell const & cell) const;

		// Steps an idle soldier off a damaging Tiberium cell (Rule->AvoidTiberium); true if it ordered a move.
		bool Tiberium_Step_Off(void);

		// Can the Prone order hold this soldier down: a crawling type with lying-down art that walks on the ground and does not panic?
		bool Can_Hold_Prone(void) const;

		// Holds the soldier down or releases it; a soldier that cannot hold is always released.
		void Set_Hold_Prone(bool hold);

		// Does this soldier lay land mines, and can he lay one where he stands now?
		bool Is_Mine_Layer(void) const;
		bool Can_Lay_Mine(void) const;
		bool Is_Flare_Carrier(void) const;
		bool Can_Deploy_Flare(void) const;
		bool Deploy_Flare(void);
		virtual bool Can_Deploy_Now(void) const override;

		// A cyborg that has lost its legs crawls until it is refitted.
		bool Is_Legless(void) const;

		bool Is_Visited_Barracks(BuildingClass const * building) const;

		// Would walking into this barracks do the soldier any good: mines to pick up, or legs to get back?
		bool Wants_Barracks(BuildingClass const * building) const;

		// Is this a player's armed soldier on a move order that stops to shoot at enemies in range (InfantryFireOnMove)?
		bool Fires_On_Move(void) const;
		virtual AbstractClass * Greatest_Threat(ThreatType threat, Coord const & coord, bool) const override;
		virtual bool Ready_To_Commence(void) override;
		virtual int Do_MISSION_ATTACK(void) override;
		virtual int Do_MISSION_GUARD(void) override;
		virtual int Do_MISSION_GUARD_AREA(void) override;
		bool Is_Wild_Fiend_At_Home(void) const;
		int Wild_Fiend_AI(int delay);
		virtual int Do_MISSION_MOVE(void) override;
		virtual int Do_MISSION_UNLOAD(void) override;
		virtual void Berzerk(void) override;
		virtual void Start_Fear(void) override;
		virtual void Stop_Fear(void) override;
		virtual void Do_Idle(int which) override;
		bool Edge_Of_World_AI(void);
		void Firing_AI(void);
		void Doing_AI(void);
		void Movement_AI(void);
		void Tunnel_AI(void);
		bool Theft_AI(void);
		bool Lay_Mine(void);
		void Visit_Barracks(BuildingClass * building);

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

		/*
		**	Movement and animation.
		*/
		virtual bool Do_Action(DoType todo, bool force=false, bool randomize=false);
		virtual bool Random_Animate(void) override;
		virtual MoveType Can_Enter_Cell(CellClass const * cell, FacingType dir = FACING_NONE, int cell_height = -1, CellClass const * = 0, bool = true) const override;
		virtual void Per_Cell_Process(PCPType why) override;
		virtual bool Enter_Idle_Mode(bool initial=false, bool=true) override;
		virtual void Scatter(Coord const & threat, bool forced=false, bool nokidding=false) override;
		virtual Coord Turret_Coord(int which=0) const override;
		virtual bool Is_Immobilized(void) const override;
		virtual int Current_Speed(void) override;
		virtual void Approach_Target(void) override;
		virtual void Stop_Movement_Animation(void) override;
		bool Is_JumpJet(void) const;
		bool Should_JumpJet_Fly(Cell const & from, Cell const & to);

		/*
		**	Translation table to convert facing into infantry shape number. This special
		**	table is needed since several facing stages are reused and flipped about the Y
		**	axis.
		*/
		static int const HumanShape[32];

	private:

		static DoStruct const MasterDoControls[DO_COUNT];

		/*
		 * This is the name of the scenario INI section that the preplaced infantry are
		 * read from and written back out to.
		 */
		static char const * const INI_Name;
};


// The HD sheet NAMEHD.SHP of an animation that shows a soldier (burning, or caught in a web), or NULL where there is
// none, it does not fit or the classic look is on. For drawing only: the simulation counts the stock sheet's frames.
ShapeSet const * Infantry_Anim_Sheet(AnimTypeClass const & type);

// The same for a dead soldier's body on the ground, NAMEGDI.SHP or NAMENOD.SHP by the house it belonged to.
ShapeSet const * Infantry_Corpse_Sheet(AnimClass const & anim);

namespace InfantryFrames { struct Table; }
// The HD sheet of an infantry type for a wearer ID (civilian/GDI side), or NULL where none fits or classic look is on.
ShapeSet const * Infantry_Visual_Sheet(InfantryTypeClass const & type, int wearer_id, InfantryFrames::Table const ** in_betweens = NULL);


inline InfantryClass * AbstractClass::As_InfantryClass(void)
{
	return(dynamic_cast<InfantryClass *>(this));
}


inline InfantryClass const * AbstractClass::As_InfantryClass(void) const
{
	return(dynamic_cast<InfantryClass const *>(this));
}
