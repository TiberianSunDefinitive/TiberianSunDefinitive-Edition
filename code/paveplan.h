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
#include "pavelevel.h"
#include "paveremove.h"

#include <string>

class BuildingTypeClass;
class CellClass;
class HouseClass;
class Surface;


/*
 * Pavement under the Definitive rules (RuleGate::Pavement_Levels; docs pavement.md), for a
 * building type with ToTile and PaveLevels=yes carried by a human player.
 *
 * The brush starts at one cell and a cell costs the cameo price (BuildingTypeClass::Cost_Of: the pad's
 * price divided by its cells), so a click lays the one cell under the pointer and a drag lays the
 * rectangle, each paved cell paid at the cell price; nothing is charged beyond the cells laid.
 *
 * Click. A PAVE_PLAN event with PLAN_CLICK carries the one cell. It hands the finished pad back to
 * the factory (a full refund) and charges the cell, so the cell costs the cameo price in all, plus
 * PaveLevelCost if the ground is levelled. The pad is spent and the cursor ends.
 *
 * Drag. A PAVE_PLAN event carries the drag's two cells; Plan_Event levels and paves the rectangle
 * between them (at most PaveMaxSpan a side) at the height of the start cell. The level fee is paid
 * first, then the paved cells in row order as far as the credits reach; the cells past them stay
 * unpaved and are shown red. The pad stays on the cursor.
 *
 * Level_Pad is the stock placement's levelling for a pad laid whole by a PLACE event (a path the
 * mouse no longer takes): it charges the rest of the sixteen cells beyond the one bought.
 *
 * Both also pave the cells under the house's own structures (Under_Ok), as they lie: such a cell is
 * never levelled, its corners stay fixed, and the structure is not touched. Allies', enemies' and
 * neutral structures keep their ground.
 *
 * Remove. Holding Alt while the pad is carried turns the brush into Remove Pavement: the stroke
 * (PLAN_REMOVE) clears the pavement instead (paveremove.h): the type's tile and its edge pieces go
 * back to bare ground at the cell price, no ground moves, pavement under a wall or structure stays,
 * and the pad stays on the cursor (a click is a one-cell stroke). A type with PaveRemove=yes
 * (kept for older rules and saves) always removes and is never placed whole.
 *
 * The plan (pavelevel.h) reads the event, the house and the map only. Nothing is kept between
 * frames, so there is nothing to save; the interface state is local.
 */
namespace PavePlan
{
	struct Result {
		PaveLevel::Grid Grid;
		PaveLevel::Plan Plan;
		int X0 = 0;
		int Y0 = 0;
		int X1 = -1;
		int Y1 = -1;
		int Target = 0;
		int Price = 0;
		int Under = 0;
		std::vector<unsigned char> UnderCell;
	};

	// PAVE_PLAN flags: the stroke is a click, which hands the carried pad back and pays by the cell for what it lays.
	int const PLAN_CLICK = PaveRemove::FLAG_CLICK;
	// PAVE_PLAN flags: the stroke clears pavement (Alt held, or a PaveRemove= type); never with PLAN_CLICK.
	int const PLAN_REMOVE = PaveRemove::FLAG_REMOVE;

	// Simulation.
	bool Is_Remove_Type(BuildingTypeClass const * type);
	bool Is_Pavement(CellClass const & cell, BuildingTypeClass const * type);
	bool Under_Ok(HouseClass const * house, BuildingTypeClass const * type, CellClass const & cell);
	bool In_Reach(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell);
	bool Pad_Ready(HouseClass const * house, BuildingTypeClass const * type);
	void Build(HouseClass * house, BuildingTypeClass const * type, Cell const & from, Cell const & to, int target, bool click, Result & out);
	void Build_Remove(HouseClass * house, BuildingTypeClass const * type, Cell const & from, Cell const & to, Result & out);
	bool Level_Pad(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint);
	void Plan_Event(HouseClass * house, int type, int flags, Cell const & from, Cell const & to);
	// Bench only (viewdiag.cpp SoilDemo): levels the rectangle as a drag of the type would, without paving or paying.
	// Returns the cells levelled.
	int Bench_Level(HouseClass * house, BuildingTypeClass const * type, Cell const & from, Cell const & to);

	// Interface and display (render only).
	bool Brush_Active(void);
	bool Brush_Removing(void);
	void Mouse_Press(Cell const & footprint);
	bool Mouse_Release(Cell const & footprint);
	bool Cancel_Drag(void);
	void Abort_Drag(void);
	bool Is_Dragging(void);
	bool Cursor_Cell_Ok(CellClass const & cell);
	void Draw_Ground(Surface & composite);
	void Draw_Hint(Surface & composite);
	BuildingTypeClass const * Brush_Type(void);
	bool Brush_Cells(int & x0, int & y0, int & x1, int & y1);
	bool Explainer(std::string & title, std::string & stats, std::string & body);
	void Clear(void);
}
