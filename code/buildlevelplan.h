/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "buildlevel.h"
#include "coord.h"

#include <string>
#include <vector>

class BuildingTypeClass;
class CellClass;
class HouseClass;
class Surface;


/*
 * Building foundation terrain levelling under the Definitive rules (RuleGate::Building_Levels;
 * Rule->BuildingLevels): an ordinary structure placed by a human player on sloped ground levels
 * its entire Occupy_List foundation onto one flat height before placement, using the pavement
 * levelling rule (pavelevel.h, buildlevel.h), for a percentage surcharge on its cost
 * (Rule->BuildingLevelCostPercent) paid on placement. Ground becomes clear terrain (no pavement
 * laid). Compatible with deferred placement over friendly or allied mobile units (buildplan.h).
 *
 * Simulation functions read synced state only; nothing is kept between frames, so no runtime
 * state is saved. Interface and display state is local and render-only.
 */
namespace BuildLevelPlan
{
	struct Result {
		PaveLevel::Grid Grid;
		BuildingLevel::Plan Plan;
		int X0 = 0;
		int Y0 = 0;
		int X1 = -1;
		int Y1 = -1;
		int Price = 0;
		std::vector<unsigned char> UnitsCell;	// Per bounding-box cell: held only by movable own/allied units.
	};

	// Simulation.
	bool Is_Eligible(BuildingTypeClass const * type);
	bool Can_Use(HouseClass const * house, BuildingTypeClass const * type);
	bool Cell_Levelable(Cell const & cell);
	bool Cell_Levelable_Fog(Cell const & cell);
	void Build(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint, bool allow_units, Result & out, bool hide = false);
	// 0: placeable now (stock-flat or legally levelable); 1: held only by movable own/allied units; 2: blocked.
	int Footprint_State(HouseClass const * house, BuildingTypeClass const * type, Cell const & footprint);
	bool Can_Afford_Place(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint, bool allow_units);
	// Levels the foundation and charges the percentage surcharge before Unlimbo. Returns false only when credits are short.
	bool Level_Footprint(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint);

	// Interface and display (render only).
	void Draw_Ground(Surface & composite);
	void Draw_Hint(Surface & composite);
	bool Cursor_Active(BuildingTypeClass const * type);
	bool Cursor_Cell_Ok(CellClass const & cell);
	bool Cursor_Cell_Waits_For_Units(CellClass const & cell);
	// -1 cut (amber), +1 fill (blue), 0 normal (green).
	int Cursor_Cell_Level_Dir(CellClass const & cell);
	bool Cursor_Affordable(void);
	bool Explainer(std::string & title, std::string & stats, std::string & body);
	void Clear(void);
}
