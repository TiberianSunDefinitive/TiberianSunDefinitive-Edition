/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "urbanplan.h"

#include "_map.h"
#include "aibase.h"
#include "aibasectl.h"
#include "aifix.h"
#include "builtype.h"
#include "cell.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "map.h"
#include "object.h"
#include "roadtraffic.h"
#include "scenario.h"
#include "session.h"
#include "techno.h"
#include "terrain.h"

#include <cstdlib>

namespace
{
	enum DistrictType {
		DISTRICT_PRODUCTION,
		DISTRICT_POWER,
		DISTRICT_ECONOMY,
		DISTRICT_TECH,
		DISTRICT_AIR,
		DISTRICT_COUNT
	};

	struct BlockType
	{
		int X;
		int Y;
	};

	/*
	**	Where each district goes, best choice first, for a base whose front is +Y. The
	**	construction yard's own block is (0,0).
	*/
	constexpr int CHOICES = 3;
	BlockType const Districts[DISTRICT_COUNT][CHOICES] = {
		{{ 0,  0}, { 0,  1}, {-1,  1}},		// Production: around the yard and in front of it.
		{{ 0, -1}, { 1, -1}, {-1, -1}},		// Power: the back row.
		{{-1,  0}, {-1,  1}, {-1, -1}},		// Economy: one flank.
		{{ 1,  0}, { 1, -1}, { 1,  1}},		// Technology: the other flank.
		{{ 1,  1}, { 0,  1}, { 1,  0}},		// Airfield: a front corner.
	};

	/// How far the yard's block reaches back from the yard's own cell, so the yard sits in
	/// the middle of it rather than in a corner.
	constexpr int YARD_INSET = 3;

	DistrictType District_Of(BuildingTypeClass const * type)
	{
		if (type->IsHelipad || type->IsAirstrip) {
			return(DISTRICT_AIR);
		}
		if (type->Power > 0) {
			return(DISTRICT_POWER);
		}
		if (type->IsRefinery || type->IsWeeder) {
			return(DISTRICT_ECONOMY);
		}
		if (type->IsConstructionYard || type->ToBuild != RTTI_NONE) {
			return(DISTRICT_PRODUCTION);
		}
		return(DISTRICT_TECH);
	}

	/// Quarter turns that bring the plan's front (+Y) round to face the other sides.
	int Facing_Turns(HouseClass const * house)
	{
		Cell center = house->Base.PlacementCenter;
		int dx = 0;
		int dy = 0;
		int count = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * other = Houses[index];
			if (other == NULL || other == house || other->SpawnWaypoint < 0 || house->Is_Ally(other)) {
				continue;
			}
			if (other->Class != NULL && other->Class->IsMultiplayPassive) {
				continue;
			}
			Cell start = Scen->Get_Waypoint_Cell((WAYPOINT)other->SpawnWaypoint);
			dx += start.X - center.X;
			dy += start.Y - center.Y;
			count++;
		}
		if (count == 0) {
			return(0);
		}
		if (std::abs(dy) >= std::abs(dx)) {
			return(dy >= 0 ? 0 : 2);
		}
		return(dx > 0 ? 3 : 1);
	}

	BlockType Turned(BlockType block, int turns)
	{
		switch (turns & 3) {
			default:
			case 0: return(block);
			case 1: return(BlockType{-block.Y, block.X});
			case 2: return(BlockType{-block.X, -block.Y});
			case 3: return(BlockType{block.Y, -block.X});
		}
	}

	Cell Block_Origin(Cell const & center, BlockType block)
	{
		return(Cell(center.X - YARD_INSET + block.X * UrbanPlan::PITCH, center.Y - YARD_INSET + block.Y * UrbanPlan::PITCH));
	}

	int Floor_Div(int value, int by)
	{
		int q = value / by;
		if ((value % by) != 0 && value < 0) {
			q--;
		}
		return(q);
	}

	/// <summary>
	/// Is a plot unusable only because the house's own or allied units are standing on it?
	/// Such a plot is still the right place to build: the placement code tells the units to
	/// clear off and tries again (BuildingTypeClass::Flush_For_Placement), so the plan does
	/// not have to give the spot up and put the structure somewhere it does not belong.
	/// </summary>
	bool Only_Friendly_Units_In_Way(HouseClass * house, BuildingTypeClass * type, Cell const & pos)
	{
		bool any_units = false;
		Cell const * offset = type->Occupy_List(true);
		while (offset != NULL && *offset != REFRESH_EOL) {
			Cell cell = pos + *offset++;
			if (!Map.In_Radar(cell) || !Map.In_Local_Radar(cell, false)) {
				return(false);
			}
			CellClass const * cptr = &Map[cell];
			LandType land = cptr->Land_Type();
			if (cptr->Ramp != 0 || land == LAND_ROCK || land == LAND_WATER || land == LAND_ICE || land == LAND_TIBERIUM) {
				return(false);
			}
			if (AIFix::Active() && (!cptr->Can_Build_Here() || land == LAND_RAILROAD || land == LAND_TUNNEL
				|| cptr->IsUnderBridge || cptr->Is_Bridge_Here())) {
				return(false);
			}
			if (cptr->Overlay != OVERLAY_NONE || cptr->Cell_Building() != NULL || cptr->Cell_Solid_Terrain() != NULL) {
				return(false);
			}
			for (ObjectClass * object = cptr->Cell_Occupier(); object != NULL; object = object->Next) {
				if (Is_Ground_Cover(object)) {
					continue;
				}
				if (object->RTTI != RTTI_INFANTRY && object->RTTI != RTTI_UNIT && object->RTTI != RTTI_AIRCRAFT) {
					return(false);
				}
				TechnoClass * techno = (TechnoClass *)object;
				if (techno->House == NULL || !techno->House->Is_Ally(house)) {
					return(false);
				}
				any_units = true;
			}
		}
		return(any_units);
	}

	bool Footprint_Touches_Road(Cell const & pos, int width, int height)
	{
		for (int dy = 0; dy < height; dy++) {
			for (int dx = 0; dx < width; dx++) {
				Cell const c(pos.X + dx, pos.Y + dy);
				if (Map.In_Radar(c) && Map[c].Land_Type() == LAND_ROAD) {
					return(true);
				}
			}
		}
		return(false);
	}

	/// The first spot in a block, reading along its rows, that takes the structure.
	/// For Definitive new seats, prefers road-free (on urban maps) and layout-valid slots, recording
	/// the best fallback slot with two-tier priority (URBAN_SOFT road overlap over EXIT_HARD factory
	/// exit-lane blocks) so district placement never stalls or seals a factory door unnecessarily.
	bool Fit_In_Block(HouseClass * house, BuildingTypeClass * type, BlockType block, int base_height, Cell & result, Cell & fallback, AIBase::LayoutReject & fallback_kind)
	{
		Cell origin = Block_Origin(house->Base.PlacementCenter, block);
		int width = type->Width();
		int height = type->Height();
		if (width > UrbanPlan::BLOCK || height > UrbanPlan::BLOCK) {
			return(false);
		}
		bool const prefer_clean = AIBaseControl::Runs(house);
		bool const urban_roads = prefer_clean && !Session.IsWDT
			&& ((Scen != NULL && Scen->Theater == THEATER_TOKYO) || RoadTraffic::Is_Active());

		for (int y = 0; y <= UrbanPlan::BLOCK - height; y++) {
			for (int x = 0; x <= UrbanPlan::BLOCK - width; x++) {
				Cell pos(origin.X + x, origin.Y + y);
				if (!Map.In_Radar(pos) || !Map.In_Radar(Cell(pos.X + width - 1, pos.Y + height - 1))) {
					continue;
				}
				if (!Map.Is_Area_Available(Rect(pos.X, pos.Y, width, height), house->HeapID)) {
					continue;
				}
				if (std::abs(base_height - Map[pos].Height) >= 3) {
					continue;
				}
				if (!type->Legal_Placement(pos, house) && !Only_Friendly_Units_In_Way(house, type, pos)) {
					continue;
				}
				if (prefer_clean) {
					AIBase::LayoutReject reject = AIBaseControl::Layout_Reject_Kind(house, type, pos);
					if (reject == AIBase::LayoutReject::NONE && urban_roads && Footprint_Touches_Road(pos, width, height)) {
						reject = AIBase::LayoutReject::URBAN_SOFT;
					}
					if (reject != AIBase::LayoutReject::NONE) {
						if (AIBase::Better_Layout_Fallback(fallback != Cell(0, 0), fallback_kind, reject)) {
							fallback = pos;
							fallback_kind = reject;
						}
						continue;
					}
				}
				result = pos;
				return(true);
			}
		}
		return(false);
	}
}

bool UrbanPlan::Covers(HouseClass const * house, Cell const & cell)
{
	Rect tile;
	return(Tile_Rect(house, cell, tile));
}

bool UrbanPlan::Tile_Rect(HouseClass const * house, Cell const & cell, Rect & tile)
{
	if (house == NULL || house->Base.PlacementCenter == Cell(0, 0)) {
		return(false);
	}
	Cell center = house->Base.PlacementCenter;

	// A tile is a block with half the road on every side of it.
	int margin = ROAD / 2;
	int bx = Floor_Div(cell.X - (center.X - YARD_INSET - margin), PITCH);
	int by = Floor_Div(cell.Y - (center.Y - YARD_INSET - margin), PITCH);
	if (std::abs(bx) > RINGS || std::abs(by) > RINGS) {
		return(false);
	}
	Cell origin = Block_Origin(center, BlockType{bx, by});
	tile = Rect(origin.X - margin, origin.Y - margin, PITCH, PITCH);
	return(true);
}

Cell UrbanPlan::Place(HouseClass * house, BuildingTypeClass * type)
{
	if (house == NULL || type == NULL || house->Base.PlacementCenter == Cell(0, 0) || !Map.In_Radar(house->Base.PlacementCenter)) {
		return(Cell(0, 0));
	}

	int turns = Facing_Turns(house);
	int base_height = Map[house->Base.PlacementCenter].Height;
	DistrictType district = District_Of(type);
	Cell result(0, 0);
	Cell fallback(0, 0);
	AIBase::LayoutReject fallback_kind = AIBase::LayoutReject::NONE;

	/*
	**	The district's own blocks first.
	*/
	for (int choice = 0; choice < CHOICES; choice++) {
		if (Fit_In_Block(house, type, Turned(Districts[district][choice], turns), base_height, result, fallback, fallback_kind)) {
			return(result);
		}
	}

	/*
	**	Then any block with room, nearest ring first, so an overflowing district still
	**	lands on the plan.
	*/
	for (int ring = 1; ring <= RINGS; ring++) {
		for (int y = -ring; y <= ring; y++) {
			for (int x = -ring; x <= ring; x++) {
				if (std::abs(x) != ring && std::abs(y) != ring) {
					continue;
				}
				if (Fit_In_Block(house, type, BlockType{x, y}, base_height, result, fallback, fallback_kind)) {
					return(result);
				}
			}
		}
	}

	if (fallback != Cell(0, 0)) {
		return(fallback);
	}
	return(Cell(0, 0));
}
