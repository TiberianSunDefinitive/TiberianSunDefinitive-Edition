/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "always.h"

#include "rect.h"

class HouseClass;
class BuildingTypeClass;
class Cell;

/// <summary>
/// The town plan a computer house with a planned base (see aipersonality.h) builds to, in the
/// manner of the hand made bases of the campaign missions.
/// The ground around the construction yard is divided into square blocks with roads between
/// them. Each block is a district with one purpose, and a structure goes into the district
/// for its kind, packed in rows:
///   - the construction yard block in the middle, with production beside it and in front,
///   - power at the back, away from the enemy,
///   - refineries and silos on one flank, technology on the other,
///   - the airfield at a front corner.
/// "Front" is the side of the base that faces the other sides' starting positions. When a
/// district fills up, the structure spills into the nearest block with room. Each block is
/// paved, together with the roads around it, when its first structure goes up.
/// Everything here is derived from the construction yard's position and the map, so there
/// is nothing to save.
/// </summary>
namespace UrbanPlan
{
	constexpr int BLOCK = 9;		// Cells along the side of a district.
	constexpr int ROAD = 2;			// Cells of road between districts.
	constexpr int PITCH = BLOCK + ROAD;
	constexpr int RINGS = 2;		// Rings of districts around the construction yard's.

	/// The cell to build a structure at, or Cell(0,0) if the plan has no room for it.
	/// For Definitive new computer seats, prefers road-free, layout-valid slots within each block and
	/// falls back to the first road/layout-conflicting legal slot only when no clean slot fits.
	Cell Place(HouseClass * house, BuildingTypeClass * type);

	/// Is the cell inside the ground the plan covers?
	bool Covers(HouseClass const * house, Cell const & cell);

	/// The district a cell lies in, roads included. False if the plan does not cover it.
	bool Tile_Rect(HouseClass const * house, Cell const & cell, Rect & tile);
}
