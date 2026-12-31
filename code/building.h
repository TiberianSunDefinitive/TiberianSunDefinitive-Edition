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

/* $Header: /CounterStrike/BUILDING.H 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : BUILDING.H                                                   *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 14, 1994                                               *
 *                                                                                             *
 *                  Last Update : April 14, 1994   [JLB]                                       *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "builtype.h"
#include "laserfence.h"
#include "rect.h"
#include "techno.h"

#include "banim.hh"
#include "bstate.hh"
#include "check.hh"

#define	MAX_DOOR_STAGE			18	// # of frames of door opening on weapons factory
#define	DOOR_OPEN_STAGE			9	// frame on which the door is entirely open
#define	MAX_REPAIR_ANIM_STAGE	5	// # of stages of anim for repair center cycling
#define BUILDING_UPGRADE_MAX	3
#define MAX_FIRESTORM_WALL_FRAMES 15

class BuildingLightClass;
class LightSourceClass;
class BuildingTypeClass;
class ConvertClass;
template<class T>
class DynamicVectorClass;
class FoggedObjectClass;

bool Building_Uses_Gpu_3D_Light(BuildingTypeClass const * bclass, bool gpu_lights);

/****************************************************************************
**	For each instance of a building in the game, there is one of
**	these structures. This structure holds information that is specific
**	and dynamic for a particular building.
*/
class BuildingClass : public TechnoClass
{
		typedef TechnoClass BASECLASS;

	public:

		/*
		**	This points to the control data that gives this building its characteristics.
		*/
		BuildingTypeClass * Class;

		/*
		**	If this building is in the process of producing something, then this
		**	will point to the factory manager.
		*/
		FactoryClass * Factory;

		/*
		**	Special countdown to destruction value. If the building is destroyed,
		**	it won't actually be removed from the map until this value reaches
		**	zero. This delay is for cosmetic reasons.
		*/
		CDTimerClass<FrameTimerClass> CountDown;

		/*
		**	This is the current animation processing state that the building is
		**	in.
		*/
		BStateType BState;
		BStateType QueueBState;

		/*
		**	For multiplayer games, this keeps track of the last house to damage
		**	this building, so if it burns to death or otherwise gradually dies,
		**	proper credit can be given for the kill.
		*/
		HousesType WhoLastHurtMe;

		/*
		**	This is the saboteur responsible for this building's destruction.
		*/
		AbstractClass * WhomToRepay;

		/*
		**	This is a record of the last strength of the building. Every so often,
		**	it will compare this strength to the current strength. If there is a
		**	discrepancy, then the owner power is adjusted accordingly.
		*/
		int LastStrength;

		/*
		**	This is a target id of an animation we're keeping track of.  Examples
		**	of this usage are the advanced tech center, which needs to know
		**	when the sputdoor animation has reached a certain stage.
		*/
		AbstractClass * AnimToTrack;

		/*
		**	This is the countdown timer that regulates placement retry logic
		**	for factory type buildings.
		*/
		CDTimerClass<FrameTimerClass> PlacementDelay;

		/*
		 * These are the animations this building currently has running, one slot per BAnimType.
		 */
		AnimClass * Anims[BANIM_COUNT];

		/*
		 * These are the building types installed in this building as upgrades, in the order
		 * they were added. Each carries the extra weapon, power, and super weapon it grants.
		 */
		BuildingTypeClass const * Upgrades[BUILDING_UPGRADE_MAX];

		/*
		 * This is the super weapon being launched from this building, so that a silo serving
		 * both the nuclear and the chemical missile fires the right one. If -1, none has fired.
		 */
		int LastSuperWeaponIndex;

		/*
		 * This is the lettered turret variant that this building displays. A turret drawn as
		 * artwork rather than as a voxel has one variant per facing group, and this picks
		 * between them. If -1, then no turret is up at all.
		 */
		int TurretIndex;

		/*
		 * If this building carries a spotlight, then this points to the light that sweeps the
		 * ground in front of it. Its sweep behavior can be changed by a trigger.
		 */
		BuildingLightClass *BuildingLight;

		/*
		 * This is the delay that a gate holds itself open for. It is restarted while anything
		 * stands in the gateway, so that the gate cannot close on what is passing through.
		 */
		ProgressTimerClass<FrameTimerClass> GateTimer;

		/*
		 * If this building tints the terrain around it, then this points to the light source
		 * doing so. It is switched off whenever the building loses power.
		 */
		LightSourceClass *LightSource;

		/*
		 * This is the shape frame that a laser fence section displays. Frames 8 and 12 are the
		 * dormant fence, which can be walked and shot through; the rest are live and kill
		 * whatever shares the cell. On a fence post it is instead a bitfield of the sides that
		 * carried fence, so that the runs can be laid down again afterwards.
		 */
		int LaserFenceFrame;

		/*
		 * The game frames a laser fence section laid during play still has to rise before its run may go live
		 * (laserfence.h); 0 once risen, and always 0 on any other building.
		 */
		int LaserFenceRise;

		/*
		 * This is the shape frame that a firestorm wall section displays. The low bits pick the
		 * artwork joining the section to its neighbors, and 32 is added while the house has its
		 * firestorm defense switched on -- which is also what makes the wall lethal.
		 */
		int FirestormWallFrame;

		/*
		 * This is a second animation stager, for sequences the building's own stager is already
		 * busy with -- an electric turret charging up, or the tick timing of a repair bay.
		 */
		StageClass BuildingStage;

		/*
		 * These record the rectangle that Get_Render_Rect last handed out, along with the
		 * building coordinate and tactical scroll offset it was computed for. The rectangle is
		 * asked for repeatedly, so it is only recomputed once one of those inputs has moved.
		 */
		Rect LastRenderRect;
		Coord LastRenderCoord;
		Point2D LastRenderOffset;

		/*
		 * If this building is switched on, then this flag will be true. A building switched off
		 * draws no power and performs no service until it is switched back on.
		 */
		bool IsOn;

		/*
		 * If this building should always be identified by its real name, then this flag will be
		 * true. An enemy structure is otherwise glossed over with generic help text.
		 */
		bool IsNominal;

		/*
		**	This building should be rebuilt if it is destroyed. This is in spite
		**	of the condition of the prebuilt base list.
		*/
		bool IsToRebuild;

		/*
		**	Is the building allowed to repair itself?
		*/
		bool IsToRepair;

		/*
		**	If the computer owns this building, then it is allowed to sell it if
		**	the situation warrants it. In the other case, it cannot sell the
		**	building regardless of conditions.
		*/
		bool IsAllowedToSell;

		/*
		**	If the building is at a good point to change orders, then this
		**	flag will be set to true.
		*/
		bool IsReadyToCommence;

		/*
		**	If repair is currently in progress and this flag is true, then a wrench graphic
		**	will be overlaid on the building to give visual feedback for the repair process.
		*/
		bool IsWrenchVisible;

		/*
		**	This flag is set when a commando has raided the building and planted
		**	plastic explosives.  When the CommandoCountDown timer expires, the
		**	building takes massive damage.
		*/
		bool IsGoingToBlow;

		/*
		**	If this building was destroyed by some method that would prevent
		**	survivors, then this flag will be true.
		*/
		bool IsSurvivorless;

		/*
		**	These state control variables are used by the obelisk for the charging
		**	animation.
		*/
		bool IsCharging;
		bool IsCharged;

		/*
		**	A building that has been captured will not contain the full compliment
		**	of crew. This is true even if it subsequently gets captured back.
		*/
		bool IsCaptured;

		/*
		**	If Grand_Opening was already called for this building, then this
		**	flag will be true. By utilizing this flag, multiple inadvertant
		**	calls to Grand_Opening won't cause problems.
		*/
		bool HasOpened;

		/*
		**	The current target was given by a human's order (outside the campaign), so the structure does not leave
		**	it for another by itself (DefenceTarget::Looks_Again). Any other change of target clears it.
		*/
		bool IsTargetOrdered;

		/*
		 * A rival's spy has hijacked the Ion Cannon of this Upgrade Center (RuleGate::Spy_Ion_Hijack):
		 * the owner's next Ion Cannon strikes this building, wherever it was aimed. The owner is not
		 * told. Cleared by that strike and by any change of owner.
		 */
		bool IsIonHijacked;

		/*
		 * If the animations this building is running are the damaged versions, then this flag
		 * will be true. Taking damage then restarts them only if the form must actually change.
		 */
		bool IsDamagedAnims;

		/*
		 * If this building is being shown as a remembered "fogged" picture rather than drawn
		 * live, then this flag will be true. The building itself must not then draw, be
		 * selected, or plot on the radar, since the player is only seeing what was last seen.
		 */
		bool IsFogged;

		/*
		**	If this building is currently spending money to repair itself, then
		**	this flag is true. It will automatically be set to false when the building
		**	has reached full strength, when money is exhausted, or if the player
		**	specifically stops the repair process.
		*/
		bool IsRepairing;
		bool Holds_Unpaid_Repair(void) const;

		/*
		 * If this building's type has buildup animation data, then this flag will be true. A
		 * building without it can never be sold, since there is no animation to play the sale
		 * through. It is answered once, when the building is created, to spare the file read.
		 */
		bool HasBuildupData;

		/*
		 * If this building is on the house power grid, then this flag will be true. It is
		 * cleared while the building is switched off or stunned by an EM pulse, and its light
		 * source, cloaking field, laser fence, and powered animations then all stay shut down.
		 */
		bool IsPoweredOn;

		/*
		 * This is which way a cloak generator's field is moving -- 1 while it grows outward, -1
		 * while it collapses back, and 0 once it has settled. It moves one ring of cells a frame.
		 */
		char CloakGeneratorState;

		/*
		 * This is how far a cloak generator's field currently reaches, expressed in cells.
		 */
		char CurrentCloakRadius;

		/*
		 * This is how far this building has faded from sight, from 0 (solid) to 15 (invisible).
		 * A cloaking building steps it up a level per frame and an uncloaking one steps it back.
		 */
		char TranslucencyLevel;

		/*
		 * This is the lighting level the building was last drawn at (1000 is normal light).
		 * It is kept so that the animations attached to the building can be drawn to match.
		 */
		unsigned short Brightness;

		/*
		 * This is the number of upgrades installed in this building. It doubles as the cursor
		 * into the Upgrades list, so the last upgrade added is the first to be sold or lost.
		 */
		char UpgradeLevel;

		/*
		 * This is the gate animation frame that was last displayed. A gate asks for a redraw
		 * only when this changes, rather than on every frame of the door's travel.
		 */
		char GateFrame;

		/*
		 * The build queue number this factory building owns while the house builds in a queue per
		 * factory (RuleGate::Build_Queues): queue n of its kind is the building that carries n.
		 * It is given once, saved, and never renumbered; zero means none.
		 */
		int QueueNumber;

		/*
		 * Per-post custom color preset index for light posts (lamppost.h): 0 follows the global
		 * option or rules tint, 1..7 pick a custom preset cycled by click or Deploy.
		 */
		unsigned char LampColor;

		int LastFlameSpawnFrame;

		bool IsRubble;

		// Prevents FreeUnitOnCapture= structures from spawning additional free units on recapture.
		bool IsCaptureFreeUnitSpawned;

		/*
		 * Runtime multi-pad dock table for buildings with NumberOfDocks > 1. Older saves lack it:
		 * Post_Load_Multi_Docks gives the pads out again by where the aircraft are bound for.
		 */
		RadioClass * DockSlots[MultiDock::MAX_SLOTS] = {};
		int DockReloadTimers[MultiDock::MAX_SLOTS] = {};

		/*---------------------------------------------------------------------
		**	Constructors, Destructors, and overloaded operators.
		*/
		BuildingClass(BuildingTypeClass const * type = NULL, HouseClass * house = NULL);
		virtual ~BuildingClass(void) override;

		virtual HRESULT STDMETHODCALLTYPE GetClassID(CLSID * retval) override;
		virtual HRESULT STDMETHODCALLTYPE Load(IStream * stream) override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Post_Load(void) override;

		/*---------------------------------------------------------------------
		**	Member function prototypes.
		*/

		BuildingTypeClass::AnimControlType const * Fetch_Anim_Control(void) {return(&Class->Anims[BState]);};

		/*
		**	Query functions.
		*/
		virtual RTTIType Fetch_RTTI(void) const override;
		virtual void Compute_CRC(CRCEngine &) const override;
		virtual void const * Get_Image_Data(void) const override;
		virtual int How_Many_Survivors(void) const override;
		virtual void Scatter_Incoming_Infantry(void) const override;
		virtual int Get_Collateral_Damage(void) const override;
		virtual int Get_Z_Adjust(void) const override;
		virtual bool Is_Move_Override(void) const override;
		virtual DirType Turret_Facing(void) const override;
		virtual bool Is_Ready_To_Cloak(void) const override;
		virtual bool Should_Uncloak(void) const override;
		virtual DirType Barrel_Pitch(AbstractClass * target) const override;
		virtual Cell Find_Exit_Cell(TechnoClass const * techno) const override;
		Cell Factory_Exit_Cell(class UnitClass const * unit) const;
		virtual Coord Turret_Coord(int which=0) const override;
		virtual InfantryTypeClass const * Crew_Type(void) const override;
		virtual int Pip_Count(void) const override;
		virtual bool Can_Player_Move(void) const override;
		bool Can_Redeploy_Yard(void) const;
		bool Is_Engineer_Capturable_Ally(HouseClass const * capturer) const;
		virtual ActionType What_Action(ObjectClass const * target, bool disallow_force = false) const override;
		virtual ActionType What_Action(Cell const & cell, bool check_fog = false, bool disallow_force = false) const override;
		virtual bool Can_Repair(void) const override;
		virtual bool Can_Demolish(void) const override;
		bool Can_Upgrade(BuildingTypeClass const * upgrade, HouseClass const * upgrader) const;
		bool Add_Upgrade(void);
		bool Remove_Upgrade(void);
		void Sell_All_Upgrades(void);
		virtual ObjectTypeClass const * Class_Of(void) const override;
		virtual char const * Full_Name(void) const override;
		virtual DirType Fire_Direction(void) const override;
		virtual bool Considered_Vehicle(void) const override;
		virtual bool Is_Radar_Visible(DetectedType & detected) const override;
		int Set_Turret_Frame(void);
		void Set_Turret_Index(int index);
		int Shape_Number(void) const;
		int Power_Output(void) const;
		int Power_Drain(void) const;
		Cell Check_Point(CheckPointType cp) const;
		bool Is_Powered_On(void) const;
		BuildingTypeClass const * Weapon_Source_Type(int which) const;
		bool Is_Upgrade_Powered_On(BuildingTypeClass const * upgrade) const;
		bool Is_Upgrade_Powered_On(void) const;
		bool Is_Weapon_Powered_On(int which=0) const;
		bool Has_Powered_Or_Draining_Upgrade(void) const;
		bool Supplies_Power(void) const;
		bool Owner_May_Toggle_Power(void) const;
		bool Offers_Power_Button(void) const;
		bool Powered_Anims_Held(void) const;
		static bool Is_Ambient_Anim_Slot(int slot);
		bool Ambient_Anims_Held(int slot) const;
		bool Lights_Dark(void) const;
		SuperWeaponType Fetch_Super_Weapon(void) const;
		SuperWeaponType Fetch_Super_Weapon2(void) const;
		SuperWeaponType Fetch_Super_Weapon3(void) const;
		bool Should_Fog(void) const;
		Matrix3D Get_Barrel_Matrix(void) const;

		/*
		**	Coordinate inquiry functions. These are used for both display and
		**	combat purposes.
		*/
		virtual Coord Target_Coord(void) const override;
		virtual Coord Docking_Coord(void) const override;
		bool Is_Multi_Dock(void) const;
		int Dock_Capacity(void) const;
		int Find_Dock_Slot(RadioClass const * obj) const;
		int Find_Free_Dock_Slot(void) const;
		int Count_Occupied_Docks(void) const;
		bool Has_Free_Dock(RadioClass const * requester = NULL) const;
		bool Is_In_Dock_Contact(RadioClass const * obj) const;
		bool Establish_Dock_Contact(RadioClass * obj, int preferred_slot = -1);
		void Release_Dock_Slot(RadioClass const * obj);
		void Release_All_Docks(bool non_allies_only = false);
		void Rebuild_Dock_Slot_From_Load(RadioClass * obj);
		static void Post_Load_Multi_Docks(void);
		Coord Docking_Coord_For_Slot(int slot) const;
		Coord Docking_Coord_For(RadioClass const * visitor) const;
		void Multi_Dock_Reload_AI(void);
		virtual Coord Render_Coord(void) const override;
		virtual Coord Fire_Coord(int which) const override;
		virtual Coord Center_Coord(void) const override;
		virtual Coord Destination_Coord(void) const override;
		virtual int Sort_Y(void) const override;
		virtual Coord Exit_Coord(void) const override;

		Coord Voxel_Fire_Coord(int which, bool just_fired) const;

		/*
		**	Object entry and exit from the game system.
		*/
		virtual void Init(void) override;
		virtual void Detach(AbstractClass const * target, bool all) override;
		virtual void Detach_All(bool all=true) override;
		virtual void Grand_Opening(bool captured = false);
		virtual void Update_Buildables(void);
		virtual MoveType Can_Enter_Cell(CellClass const * cell, FacingType dir = FACING_NONE, int cell_height = -1, CellClass const * = 0, bool = true) const override;
		virtual bool Unlimbo(Coord const & , Dir256 dir = DIR_N) override;
		virtual bool Limbo(void) override;
		void Reserve_Base_Area(bool=false);
		void Release_Base_Area(void);

		/*
		**	Display and rendering support functionality. Supports imagery and how
		**	object interacts with the map and thus indirectly controls rendering.
		*/
		virtual VisualType Visual_Character(bool raw = false, HouseClass const * = NULL) const override;
		virtual void Set_Occupy_Bit(Coord const & coord) override;
		virtual void Clear_Occupy_Bit(Coord const & coord) override;
		virtual int Exit_Object(TechnoClass * base) override;
		virtual bool Render(Rect &, bool forced, bool extras_only) const override;
		virtual void Draw_It(Point2D const & point, Rect const & cliprect) const override;
		virtual void Editor_Draw_It(Point2D const & point, Rect const & cliprect) const override;
		virtual bool Mark(MarkType mark=MARK_CHANGE) override;
		virtual Rect Get_Render_Rect(void) override;
		virtual void Draw_Radial_Indicator(void) const override;
		virtual void Draw_Pips(Point2D const & bottomleft, Point2D const & center, Rect const & rect) const override;
		void Draw_Overlays(Point2D const & point, Rect const & cliprect) const;
		// One rule for the readouts under a building (power figures, queue number): the place and the text size.
		static constexpr float READOUT_TEXT_SIZE = 9.5f;
		Point2D Readout_Point(Point2D const & point) const;
		void Begin_Mode(BStateType bstate);
		virtual void Draw_Extras(Point2D &point, Rect &rect);
		virtual DirType Aim_Direction(AbstractClass * target) const;
		void Make_Fogged(DynamicVectorClass<FoggedObjectClass *> * fogged_objects = NULL, CellClass * cellptr = NULL, bool fade = false);
		void Charge_Turret(void);
		void Discharge_Turret(void);

		/*
		**	User I/O.
		*/
		virtual bool Active_Click_With(ActionType action, ObjectClass * object, bool) override;
		virtual bool Active_Click_With(ActionType action, Cell const & cell, bool) override;
		virtual void Clicked_As_Target(int = 7) override;

		/*
		**	Combat related.
		*/
		virtual void Death_Announcement(TechnoClass const * source=0) const override;
		virtual FireErrorType Can_Fire(AbstractClass *, int which) const override;
		virtual AbstractClass * Greatest_Threat(ThreatType threat, Coord const & coord, bool) const override;
		virtual ResultType Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source=0, bool forced=false, bool=false) override;
		virtual bool Captured(HouseClass * newowner) override;
		virtual WeaponDataStruct const * Get_Class_Weapon_Data(int which=0) const override;
		virtual BulletClass * Fire_At(AbstractClass * target, int which=0) override;
		int Max_Occupants(void) const;
		void Evacuate_Garrison(void);
		void Eject_Garrison(bool revert_owner, bool critical_only = false);
		virtual bool Eject_Passenger(FootClass * passenger) override;
		static bool Is_Garrison_Transfer(void);
		void Hurt_Garrison(int damage, WarheadTypeClass const * warhead, TechnoClass * source);
		int Garrison_Entry_Type(TechnoClass const * occupant) const;	// 0 = refused, 1 = enter, 2 = assault (clear enemy occupants)
		bool Is_Garrison_Firing(void) const;
		int Garrison_Fire_AI(void);
		void Look_For_Better_Target(void);
		void Garrison_Credit_Kill(int points, HouseClass const * victim_house);
		void Draw_Garrison_Look(Point2D const & point, Rect const & cliprect) const;
		using TechnoClass::In_Range;
		virtual bool In_Range(AbstractClass * target, int which=0) const override;
		virtual int Weapon_Range(int which) const override;
		virtual int Rearm_Delay(int which=0) const override;
		virtual bool Is_Turret_Equipped() const override;
		void Update_Radar_Spied(void);
		int Spied_By(HouseClass * house);
		bool Is_Ion_Host(void) const;
		bool Is_Spied_By_Player(void) const;

		void Update_FS_Wall_State(void);
		bool Crossing_Firestorm(ObjectClass * object, bool do_damage);

		int Anti_Air_Defense_Value(void);
		int Anti_Armor_Defense_Value(void);
		int Anti_Infantry_Defense_Value(void);

		/*
		**	AI.
		*/
		void Charging_AI(void);
		void Rotation_AI(void) {}
		void Factory_AI(void);
		void Repair_AI(void);
		void Animation_AI(void);
		virtual bool Revealed(HouseClass * house) override;
		virtual void Repair(int control) override;
		virtual void Sell_Back(int control) override;
		virtual RadioMessageType Receive_Message(RadioClass * from, RadioMessageType message, intptr_t & param) override;
		virtual void AI(void) override;
		virtual void Cloaking_AI(bool fast) override;
		virtual void Assign_Target(AbstractClass * target) override;
		virtual void Do_Destruction(TechnoClass * last_contact, TechnoClass * source, bool forced, Cell const * offset);
		void Turn_Into_Rubble(void);
		virtual bool Toggle_Primary(void);
		virtual unsigned entry_380(void); /// Returns 0. A reserved vtable slot that nothing implements.
		void Turn_On(bool by_owner = false);
		void Turn_Off(bool by_owner = false);
		void Power_On(void);
		void Power_Off(void);
		bool Open_Gate(void);
		void Hold_Gate_Open(void);
		static void Anticipate_Gates(void);
		bool Is_Gate_Open(void) const;
		bool Is_Blocked_By_Occupier(void);
		int Flush_For_Placement(TechnoClass * techno, Cell const & cell);
		void Enable_Cloak_Generator(void);
		void Disable_Cloak_Generator(void);
		void Disable_Sensor_Array(void);
		void Enable_Sensor_Array(void);

		virtual bool Ready_To_Commence(void) override;
		virtual int Do_MISSION_UNLOAD(void) override;
		virtual int Do_MISSION_REPAIR(void) override;
		virtual int Do_MISSION_ATTACK(void) override;
		virtual int Do_MISSION_HARVEST(void) override;
		virtual int Do_MISSION_GUARD(void) override;
		virtual int Do_MISSION_GUARD_AREA(void) override;
		virtual int Do_MISSION_CONSTRUCTION(void) override;
		virtual int Do_MISSION_DECONSTRUCTION(void) override;
		virtual int Do_MISSION_MISSILE(void) override;
		virtual int Do_MISSION_OPEN(void) override;
		bool Can_Be_Undeployed(void);
		bool Should_Enable_AI_Repair(void) const;
		virtual int Apparent_Brightness(int brightness = 1000) const override;
		virtual void Assign_Destination(AbstractClass * target, bool = true) override;
		bool Assign_Rally_Point(Cell const & cell);
		virtual bool Enter_Idle_Mode(bool initial=false,  bool = true) override;
		virtual void Radar_Track(void) override;
		virtual void Radar_Untrack(void) override;
		virtual void Plot_On_Radar(void) const override;

		bool Clear_Weapons_Factory_Bib(void);

		void Init_Laser_Fence(bool rise);
		void Update_Laser_Fence_Connections(int explode);
		BuildingClass * Find_Laser_Fence_Post(FacingType dir, bool connected, int range);
		static void Init_All_Laser_Fences(void);
		void Connect_Laser_Fence(FacingType dir, bool rise);
		LaserFence::PostState Laser_Fence_Post_State(void) const;
		void Laser_Fence_Rise_AI(void);
		void Laser_Fence_Run_Ends(BuildingClass const * posts[2], int gaps[2]) const;
		bool Laser_Fence_Rise_Draw(ShapeSet const * shapefile, Point2D const & drawpoint, Rect const & cliprect, int brightness) const;
		float Laser_Fence_Rise_Glow(float into) const;
		void Disconnect_Laser_Fence(FacingType dir, bool explode);
		static void Unlimbo_Laser_Fence_Helper(Cell const & cell);
		void Init_Laser_Fence_Frame(void);
		void Toggle_Laser_Fence_Post(bool force);

		int Get_Firestorm_Wall_Frame(void);

		void Begin_Anim(BAnimType anim, bool damaged, int delay = 0);
		void Set_Anim_Coords(void);
		void Create_Anim(char const * name, BAnimType anim, bool damaged, int delay);
		void Detach_Anim(AnimClass * anim);
		void End_Anim(BAnimType anim);
		void Set_Anim_Damage_State(bool damaged);
		void Set_Anim_Drawer(ConvertClass * drawer, int brightness);
		void Update_Anim_Appearance(void);
		void Reclaim_Anims(void);
		void Set_Anim_Translucency(int translucency);
		void Restore_Light_Source(void);
		void Update_Light_Source_Tint(void);
		void Refresh_Hidden_Footprint(void);
		bool Anim_Active(BAnimType anim) { return(Anims[anim] != NULL); }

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
		static void Write_All(CCINIClass & ini);
		void Write_INI(CCINIClass & ini);

	private:
		void Drop_Debris(AbstractClass * source = NULL);

		/*
		 * This is the scenario INI section that lists the buildings to place upon the map.
		 */
		static char const * const INI_NAME;
};

void Adjust_House_Power(HouseClass * house);
BuildingClass * Find_Unit_Repair_Facility(HouseClass * house, TechnoClass * obj);
extern DynamicVectorClass<BuildingClass *> UnitRepairFacilities;
void Proximity_Mines_AI(void);
void Landmines_AI(void);
bool Pave_Cell(BuildingTypeClass const * type, HouseClass * house, Cell const & cell);

/*
**	RA2/YR tech structures (see building.cpp): a house holding a Hospital=yes building heals all
**	its infantry map-wide, one holding a Tech Mech Bay repairs all its vehicles map-wide, and a
**	Mutant Hovel is the prerequisite of the trainable mutant infantry.
*/
int Tech_Structure_Count(HouseClass const * house, int kind);
bool Tech_Prerequisite_Met(HouseClass const * house, BuildingTypeClass const * btype);
void Tech_Structure_Heal_AI(HouseClass * house);
int Tech_Heal_Indicator(TechnoClass const * techno);
bool Tech_Flag_Replaces_Armory_Anim(BuildingClass const * building);
void Garrison_Look_Dump(void);
enum {
	TECHKIND_HOSPITAL,
	TECHKIND_MECH_BAY,
	TECHKIND_MUTANT_HOVEL
};


inline BuildingClass * AbstractClass::As_BuildingClass(void)
{
	return(dynamic_cast<BuildingClass *>(this));
}


inline BuildingClass const * AbstractClass::As_BuildingClass(void) const
{
	return(dynamic_cast<BuildingClass const *>(this));
}


// A Firestorm wall section draws no selection box, health bar or pips, as an ordinary wall.
inline bool Is_Firestorm_Wall_Section(TechnoClass const * techno)
{
	return(techno != NULL && techno->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(techno)->Class->IsFirestormWall);
}
