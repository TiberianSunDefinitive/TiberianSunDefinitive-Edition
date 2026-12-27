/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "rtti.hh"

class BuildingClass;
class BuildingTypeClass;
class CellClass;
class HouseClass;
class SaveStreamClass;
class Surface;


/*
 * Construction planning under the Definitive rules (RuleGate::Smart_Walls, RuleGate::Place_Over_Units).
 *
 * Wall plans. The wall cursor is the stock one (concrete, Firestorm sections, sandbags, laser
 * fence posts: any type whose ToOverlay is a wall, IsFirestormWall or IsLaserFencePost). A plain
 * click is the stock click. A left drag lays a straight run along the longer axis; Ctrl+drag lays
 * a box outline; Ctrl+click rings the base's build area for the type, open for a gate where it
 * passes nearest the click. A drag, box or ring leaves the wall on the cursor; a right click puts
 * it away and hands it back when a plan was sent with it. Where the stock click would be refused
 * but a plan of the one cell would be accepted, the cell is shown and sent as a one-cell plan.
 * The plan is drawn as the placement cursor's own cells with one short label (count and price).
 *
 * The plan travels as one WALL_PLAN event; every machine works out the same cells from the event
 * and the synced map (Plan_Cells), queues the ones that can take a wall and lays them one section
 * every three frames, each drawn rising out of the ground (wallrise.h); a fence post waits the
 * stock purchase time of its type. A line is what one stock purchase lays (wallcost.h) and is
 * paid once as its first section goes up; it waits while credits are short. The wall's cameo
 * shows the plan like a stock build: count, one clock sweep over the plan, ON HOLD;
 * a right click on it holds the plan, a second cancels it, a left click resumes it. The house's
 * own units on a planned cell are ordered off; other units are waited for.
 *
 * Deferred placement. A PLACE event whose foundation is blocked only by the house's own or allied
 * mobile units (not deploying, not immobilized) orders those units off and keeps
 * the placement; the structure is placed by itself once the cells are clear, or dropped after
 * DEFER_FRAMES with the finished structure left ready on the sidebar.
 *
 * The queues are simulation state: saved, in the game CRC and changed only from events and AI.
 */
namespace BuildPlan
{
	enum WallPlanMode : unsigned char {
		WALLPLAN_LINE,
		WALLPLAN_BOX,
		WALLPLAN_PERIMETER,
		WALLPLAN_CANCEL,		// Erase every job of the house.
		WALLPLAN_HOLD,			// Hold the house's unpaid jobs of the type.
		WALLPLAN_RESUME,		// Release them.
		WALLPLAN_CANCEL_TYPE,	// Erase the house's unpaid jobs of the type; paid cells stay.
		WALLPLAN_MODE_COUNT
	};

	// The values travel in WALL_PLAN events and replays.
	static_assert(WALLPLAN_CANCEL == 3, "WALL_PLAN mode values are fixed");
	static_assert(WALLPLAN_HOLD == 4, "WALL_PLAN mode values are fixed");
	static_assert(WALLPLAN_RESUME == 5, "WALL_PLAN mode values are fixed");
	static_assert(WALLPLAN_CANCEL_TYPE == 6, "WALL_PLAN mode values are fixed");

	// Flags a WALL_PLAN event's mode may carry: which axis a path runs along first (no sender sets them now).
	int const WALLPLAN_MODE_MASK = 0x0F;
	int const WALLPLAN_X_FIRST = 0x10;
	int const WALLPLAN_Y_FIRST = 0x20;

	bool Is_Wall_Type(BuildingTypeClass const * type);

	// The structure counts as its house's base for the proximity check of a structure placed near it (wallreach.h).
	bool Is_Base_Structure(BuildingClass const * building);

	// The structure lets the specified house build adjacent to it (own base or eligible mutual ally).
	bool Is_Build_Anchor_For(BuildingClass const * building, HouseClass const * house);

	// The structure would stand within its Adjacent= reach of the house's base; the cursor and the placement order both ask this.
	bool Is_Near_Base(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell);

	// Simulation.
	void Wall_Plan_Event(HouseClass * house, int type, int mode, Cell const & from, Cell const & to);
	bool Units_Block_Only(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell);
	void Defer_Place(HouseClass * house, RTTIType rtti, BuildingTypeClass const * type, Cell const & cell);
	void Forget_Deferred(HouseClass const * house, RTTIType rtti);
	void AI(void);
	void Clear(void);
	void Serialize(SaveStreamClass & stream);
	unsigned CRC(void);
	bool Is_Active(void);

	// Interface and display (render only).
	bool Cell_Waits_For_Units(CellClass const & cell, BuildingTypeClass const * type);
	void Mouse_Press(Cell const & cell);
	bool Mouse_Release(Cell const & cell);
	bool Is_Dragging(void);
	bool Cancel_Drag(void);
	void Abort_Drag(void);
	void Cursor_Put_Away(void);
	void Place_Sent(void);
	bool Run_Shown(void);
	bool Cameo_State(BuildingTypeClass const * type, int & lines, int & stage, bool & hold);
	bool Cameo_Click(BuildingTypeClass const * type, bool right);
	unsigned Cameo_Key(void);
	void Draw_Ground(Surface & composite);
	void Draw_Cursor(Surface & composite);
}
