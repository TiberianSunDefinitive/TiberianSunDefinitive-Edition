/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's roads of single pieces: looks where one may run on the map, and lays it, by the rules of
// rmgroads.h. The passes of the generator use this through rmgroadlay.h.

#include "always.h"

#include "rmgroadlay.h"

#include "_map.h"
#include "building.h"
#include "cell.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "mapgen.h"
#include "narrowhigh.h"
#include "overlay.hh"
#include "rmgcity.h"
#include "rmgcoast.h"
#include "rmgnearcells.h"
#include "gamemode.h"
#include "rmgplace.h"
#include "scenario.h"
#include "session.h"
#include "smudge.hh"

#include "ramp.hh"

#include <algorithm>
#include <vector>


namespace RMGRoads
{

namespace {

using namespace RMGPlace;

static_assert((int)Kind::WIDE == HalfCliff::FURTHER_WIDE_ROADS && (int)Kind::NARROW == HalfCliff::FURTHER_NARROW_ROADS && (int)Kind::PATH == HalfCliff::FURTHER_FOOTPATHS);

int const START_SHUT = 3;		// Cells round a start that no road touches,
int const START_REACH = 9;		// and so near to one it is dear.
int const DEAR_START = 10;
int const DEAR_TIBERIUM = 6;		// Two cells from it, or nearer.
int const DEAR_TREE = 3;
int const DEAR_BEACH = 3;
int const DEAR_HOUSE = 5;		// Right beside a building.
int const DEAR_ROAD = 8;		// Right beside another road,
int const DEAR_ROAD_NEAR = 2;		// and with a cell between them.
int const NOT_LIKED = 3;
int const VERGE = 3;			// Cells without road that the pieces of a dirt road have at their sides, at most,
int const DEAR_VERGE = 2;		// and what each one between two roads costs.
int const FIELD_MARGIN = 14;		// Cells round the ends of a road in which its way may lie.


int Copies(void)
{
	return(RMGSymmetry::Copy_Count(Symmetry()));
}


struct PlannedSpan
{
	Rect Area;
	bool Horizontal;
};


bool Collect_Spans(Plan const & plan, std::vector<PlannedSpan> & spans)
{
	std::vector<Rect> planned;
	for (BridgeSpan const & span : plan.Bridges) {
		for (int copy = 0; copy < Copies(); ++copy) {
			BridgeSpan const own = Turned(span, Symmetry_Sum(), Symmetry(), copy);
			Rect const rect(own.X, own.Y, own.Width, own.Height);
			bool const horizontal = Is_Along_X(own.Dir);
			auto const same = std::find_if(spans.begin(), spans.end(), [&](PlannedSpan const & other) {
				Rect const & r = other.Area;
				return r.X == rect.X && r.Y == rect.Y && r.Width == rect.Width && r.Height == rect.Height;
			});
			if (same != spans.end()) {
				if (same->Horizontal != horizontal) return false;
				continue;
			}
			if (!RMG_Can_Stamp_Water_Bridge(rect, horizontal, planned)) return false;
			spans.push_back({rect, horizontal});
			planned.push_back(rect);
		}
	}
	return true;
}


// Is this cell road of any make? A bridge is none, nor is a quay or a wharf, and the way on a sea wall can be joined only at its ends.
bool Is_Any_Road(Cell const & cell)
{
	if (!My_In_Radar(cell)) {
		return(false);
	}
	CellClass const & ground = Map[cell];
	int const set = IsometricTileTypeClass::Further_Set(ground.ITType);
	if (ground.Is_Tile_Pavement() || ground.Is_Tile_Misc_Pavement()
		|| Is_In_Tiles(ground, IsometricTileTypeClass::ClearToPaveLat, LAT_TILES)
		|| set == HalfCliff::FURTHER_QUARANTINE_PAD) return false;
	// Even a clear cell at the fading tip belongs to the approach. Keep abutments, piers and rail out of the road net.
	if (ground.Is_Tile_Narrow_Bridge()) return(NarrowHigh::Piece(ground) == NarrowHigh::PIECE_ROAD);
	return(ground.Land_Type() == LAND_ROAD && !ground.IsUnderBridge && !ground.IsBridgeDeck && !Overlay_Is_Any_Low_Bridge(ground.Overlay)
		&& !HalfCliff::Is_Airport_Ground(set)
		&& set != HalfCliff::FURTHER_SEA_WALLS && set != HalfCliff::FURTHER_SEA_PATHS && set != HalfCliff::FURTHER_QUAYS && set != HalfCliff::FURTHER_WHARVES
		&& !HalfCliff::Is_Curved_Ramp(set));
}


// Ground that a road can be laid on: plain, level or a simple slope, with nothing on it. Beside a cliff only where the road is wanted there.
bool Is_Open(Cell const & cell, bool may_leave, bool may_touch_cliff, bool along_cliffs, int & extra)
{
	if (!My_In_Radar(cell) || (!may_leave && !Map.In_Local_Radar(cell))) {
		return(false);
	}
	CellClass const & ground = Map[cell];
	if (HalfCliff::Is_Curved_Ramp(IsometricTileTypeClass::Further_Set(ground.ITType))) {
		return(false);
	}
	if (RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y) || RMG_Is_Tokyo_Plaza_Cell(cell.X, cell.Y)) return false;
	if (!may_touch_cliff && RMG_Is_Urban_Setback(cell.X, cell.Y) && ground.Ramp == RAMP_NONE) {
		bool approach = false;
		for (int side = 0; side < 4 && !approach; ++side) {
			for (int d = 1; d <= 2; ++d) {
				Cell const other = cell + Cell(Step(side).X * d, Step(side).Y * d);
				if (!My_In_Radar(other) || Map[other].Is_Tile_Cliff()) break;
				if (Map[other].Is_Tile_Ramp() && Map[other].Ramp >= RAMP_WEST && Map[other].Ramp <= RAMP_SOUTH
					&& (Map[other].Ramp & 1) == (side & 1)) {
					approach = true;
					break;
				}
			}
		}
		if (!approach) {
			if (!along_cliffs) return(false);
			// The town keeps two or three cells free for buildings. A road can pass with one level cell to spare.
			for (int y = -1; y <= 1; y++) {
				for (int x = -1; x <= 1; x++) {
					Cell const beside = cell + Cell(x, y);
					if (!My_In_Radar(beside) || Map[beside].Height != ground.Height || Map[beside].Is_Tile_Cliff()) return(false);
				}
			}
			extra = 5;
		}
	}
	bool const sidewalk = ground.Ramp == RAMP_NONE && !ground.WasUnderBridge
		&& (ground.Is_Tile_Pavement() || Is_In_Tiles(ground, IsometricTileTypeClass::ClearToPaveLat, LAT_TILES))
		&& MapRegionClass::CellData::Is_Not_Inviolate(cell);
	return((ground.Is_Tile_Clear() || ground.Is_Tile_Ramp() || sidewalk) && ground.Ramp <= RAMP_SOUTH && ground.Overlay == OVERLAY_NONE && ground.Smudge == SMUDGE_NONE
		&& ground.Cell_Occupier() == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck && !RMG_Is_On_Farm(cell) && !RMG_Is_On_Airport(cell));
}


// What speaks against a road over an open cell: a beach that is planned here, and Tiberium, trees, houses and other roads close by.
int Dear_At(Cell const & cell)
{
	int const beach = MapRegionClass::Get_Cell_Data(cell).Beach != RMGCoast::Coast::NONE ? DEAR_BEACH : 0;
	bool is_tiberium = false;
	bool is_tree = false;
	bool is_house = false;
	int road = 0;
	for (int y = -2; y <= 2; y++) {
		for (int x = -2; x <= 2; x++) {
			Cell const other = cell + Cell(x, y);
			if (!My_In_Radar(other)) {
				continue;
			}
			bool const is_beside = abs(x) <= 1 && abs(y) <= 1;
			is_tiberium = is_tiberium || Map[other].Tiberium_Type_Here() != TIBERIUM_NONE;
			is_tree = is_tree || (is_beside && Map[other].Cell_Terrain(false) != NULL);
			is_house = is_house || (is_beside && Map[other].Cell_Building() != NULL);
			if (Map[other].Land_Type() == LAND_ROAD && Is_Any_Road(other)) {
				road = std::max(road, is_beside ? DEAR_ROAD : DEAR_ROAD_NEAR);
			}
		}
	}
	return(beach + (is_tiberium ? DEAR_TIBERIUM : 0) + (is_tree ? DEAR_TREE : 0) + (is_house ? DEAR_HOUSE : 0) + road);
}


// A cell as a road sees it. On a symmetric map every copy of the cell has to be alike, and the dearest counts.
Ground Look_At(Cell const & cell, std::vector<Cell> const & starts, bool may_leave, bool may_touch_cliff, bool along_cliffs)
{
	Ground ground;
	if (!My_In_Radar(cell)) {
		return(ground);
	}
	CellClass const & own = Map[cell];
	ground.Height = own.Height;
	ground.High = (signed char)(own.Ramp == RAMP_NONE || own.Ramp > RAMP_SOUTH ? NO_SIDE : own.Ramp & 3);
	int cost = 1;
	for (int copy = 0; copy < Copies(); copy++) {
		Cell const place = Copy_Of(cell, 1, 1, copy);
		int const near_start = Nearest(place, starts);
		int extra = 0;
		if (!Is_Open(place, may_leave, may_touch_cliff, along_cliffs, extra) || near_start <= START_SHUT || Map[place].Height != own.Height) {
			return(ground);
		}
		int const ramp = Map[place].Ramp;
		if (Turned(ground.High, copy) != (ramp == RAMP_NONE ? NO_SIDE : ramp & 3)) {
			return(ground);
		}
		int rail_penalty = 0;
		if (RMG_Is_Planned_Rail(place)) {
			bool const ns = RMG_Can_Road_Cross_Rail(place, Turned(NORTH, copy));
			bool const ew = RMG_Can_Road_Cross_Rail(place, Turned(EAST, copy));
			if (!ns && !ew) return(ground);
			int const crossing = ns ? NORTH : EAST;
			if (ground.Crossing != NO_SIDE && ground.Crossing != crossing) return(ground);
			ground.Crossing = (signed char)crossing;
			rail_penalty = 14;
		}
		cost = std::max(cost, 1 + extra + Dear_At(place) + rail_penalty + (near_start <= START_REACH ? DEAR_START : 0));
	}
	ground.Cost = (unsigned char)cost;
	return(ground);
}


void Look_Over(Field & field, Order const & order)
{
	std::vector<unsigned char> is_shut(field.Cells.size());
	std::vector<unsigned char> is_liked(field.Cells.size());
	std::vector<unsigned char> is_by_cliff(field.Cells.size());
	auto mark = [&](std::vector<Cell> const & cells, std::vector<unsigned char> & marks) {
		for (Cell const & cell : cells) {
			for (int copy = 0; copy < Copies(); copy++) {
				Cell const place = Copy_Of(cell, 1, 1, copy);
				if (field.Is_In(place.X, place.Y)) {
					marks[&field.At(place.X, place.Y) - &field.Cells[0]] = 1;
				}
			}
		}
	};
	mark(order.KeepOff, is_shut);
	mark(order.Liked, is_liked);
	mark(order.ByCliff, is_by_cliff);

	bool const allow_bridges = order.AllowWaterBridges && order.Is != Kind::PATH
		&& Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT;
	std::vector<Cell> existing_bridges;
	if (allow_bridges) {
		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			if (Overlay_Is_Any_Low_Bridge(cptr->Overlay) || cptr->Is_Tile_High_Bridge() || cptr->IsBridgeDeck || cptr->IsUnderBridge
				|| IsometricTileTypeClass::Further_Set(cptr->ITType) == HalfCliff::FURTHER_SMALL_BRIDGES) {
				existing_bridges.push_back(cptr->CellID);
			}
		}
	}

	NearCells const by_bridge(existing_bridges, BRIDGE_APART - 1);
	std::vector<Cell> const starts = Start_Cells();
	for (size_t i = 0; i < field.Cells.size(); i++) {
		Cell const cell(field.X + (int)i % field.Width, field.Y + (int)i / field.Width);
		Ground & ground = field.Cells[i];
		ground = Look_At(cell, starts, order.MayLeave, is_by_cliff[i] != 0, order.AlongCliffs);
		if (is_shut[i] != 0) {
			ground.Cost = 0;
			ground.NearBridge = true;
		} else if (ground.Cost != 0 && !order.Liked.empty() && is_liked[i] == 0) {
			ground.Cost += NOT_LIKED;
		}
		if (allow_bridges && My_In_Radar(cell)) {
			bool near_bridge = is_shut[i] != 0;
			for (int copy = 0; copy < Copies() && !near_bridge; copy++) {
				Cell const place = Copy_Of(cell, 1, 1, copy);
				if (!My_In_Radar(place) || !Map.In_Local_Radar(place) || MapRegionClass::Get_Cell_Data(place).Inviolate
					|| Nearest(place, starts) <= START_SHUT || by_bridge.Is_Near(place)) {
					near_bridge = true;
				}
			}
			ground.NearBridge = near_bridge;
			if (ground.Cost == 0 && !near_bridge) {
				CellClass const & own = Map[cell];
				bool all_water = own.Is_Tile_With_Water() && own.Ramp == RAMP_NONE;
				bool const is_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
				for (int copy = 0; copy < Copies() && all_water; copy++) {
					Cell const place = Copy_Of(cell, 1, 1, copy);
					CellClass const & pc = Map[place];
					all_water = My_In_Radar(place) && Map.In_Local_Radar(place)
						&& pc.Is_Tile_With_Water() && pc.Ramp == RAMP_NONE && pc.Height == own.Height
						&& pc.Overlay == OVERLAY_NONE && pc.Smudge == SMUDGE_NONE && pc.Cell_Occupier() == NULL
						&& !pc.IsUnderBridge && !pc.IsBridgeDeck && !MapRegionClass::Get_Cell_Data(place).Inviolate
						&& (!is_tokyo || !RMG_Is_By_Planned_Rail(place));
				}
				if (all_water) {
					ground.IsWater = true;
					ground.Height = own.Height;
					ground.High = NO_SIDE;
				}
			}
		}
	}
}


void Add_New(std::vector<Gate> & gates, Gate const & gate)
{
	bool const is_known = std::any_of(gates.begin(), gates.end(), [&](Gate const & other) {
		return(other.Is == gate.Is && other.X == gate.X && other.Y == gate.Y && other.Side == gate.Side);
	});
	if (!is_known) {
		gates.push_back(gate);
	}
}


// Which piece of a road lies here, NO_PIECE without one. The roads at the elevated bridges have only their first pieces.
int Piece_At(Cell const & cell, Road & road)
{
	constexpr int AT_BRIDGES[NarrowHigh::TILES - NarrowHigh::PIECE_ROAD] = {0, 12, 14, 1, 13, 11};

	if (!My_In_Radar(cell)) {
		return(NO_PIECE);
	}
	CellClass const & ground = Map[cell];
	int const set = IsometricTileTypeClass::Further_Set(ground.ITType);
	IsometricTileType const twin = IsometricTileTypeClass::Plain_Twin(ground.ITType);
	int const bridge = IsometricTileTypeClass::NarrowBridgeSet < 0 ? -1 : (int)twin - (int)IsometricTileTypeClass::NarrowBridgeSet;
	int piece;
	if (set >= 0 && set < KINDS) {
		road.Is = (Kind)set;
		road.IsAtBridge = false;
		piece = (int)ground.ITType - HalfCliff::FURTHER_SETS[set].FirstTile;
	} else if (bridge >= 0 && bridge < NarrowHigh::RAIL_FIRST && bridge % NarrowHigh::TILES >= NarrowHigh::PIECE_ROAD) {
		road.Is = bridge < NarrowHigh::TILES ? Kind::WIDE : Kind::NARROW;
		road.IsAtBridge = true;
		piece = AT_BRIDGES[bridge % NarrowHigh::TILES - NarrowHigh::PIECE_ROAD];
	} else {
		return(NO_PIECE);
	}
	if (piece >= PATH_PIECES) {
		return(NO_PIECE);
	}
	road.Extent = Piece_Size(piece, Cells_Wide(road.Is));
	if (road.IsAtBridge) {
		auto const * type = IsometricTileTypes[ground.ITType];
		type->Get_Image_Data();
		road.Extent = {type->Width, type->Height};
		if (road.Extent.Width <= 0 || road.Extent.Height <= 0) return(NO_PIECE);
	}
	int const width = road.Extent.Width;
	road.At = cell - Cell(ground.SubTile % width, ground.SubTile / width);
	road.Open = Open_Sides(piece);
	road.IsSlope = Is_Slope(piece);
	return(piece);
}


// Does this very piece lie on every side of a symmetric map?
bool Is_On_All_Sides(Road const & road, int piece)
{
	Size const size = road.Extent;
	for (int copy = 1; copy < Copies(); copy++) {
		Road other;
		Cell const place = Copy_Of(road.At, size.Width, size.Height, copy);
		if (Piece_At(place, other) != Turned_Piece(piece, copy) || other.Is != road.Is || other.At != place || other.IsAtBridge != road.IsAtBridge) {
			return(false);
		}
	}
	return(true);
}


// How many cells without road the piece of a dirt road has on this side of a road cell.
int Verge_At(Cell const & cell, int side)
{
	int cells = 0;
	for (; cells < VERGE; cells++) {
		Cell const next(cell.X + Step(side).X * (cells + 1), cell.Y + Step(side).Y * (cells + 1));
		if (!My_In_Radar(next) || Map[next].ITType != Map[cell].ITType || Map[next].Height != Map[cell].Height || Is_Any_Road(next)) {
			break;
		}
	}
	return(cells);
}


bool Is_Level_Run(Cell const & cell, Kind kind, int piece)
{
	Road road;
	return(Piece_At(cell, road) == piece && road.Is == kind);
}

}


bool Is_Kind_There(Kind kind)
{
	return(IsometricTileTypeClass::FurtherSetCounts[(int)kind] >= (kind == Kind::PATH ? PATH_PIECES : MEETS));
}


Sets Sets::From_Theater(void)
{
	Sets sets;
	sets.HasWide = Is_Kind_There(Kind::WIDE);
	sets.HasNarrow = Is_Kind_There(Kind::NARROW);
	sets.HasPath = Is_Kind_There(Kind::PATH);
	return(sets);
}


bool Find_Road(Cell const & cell, Road & road)
{
	return(Piece_At(cell, road) != NO_PIECE);
}


void Add_Ends(std::vector<Gate> & gates, Cell const & at, unsigned sides, int cost)
{
	for (int side = 0; side < SIDES; side++) {
		if ((sides & Bit(side)) != 0) {
			Add_New(gates, {Gate::What::END, at.X, at.Y, side, cost, 0});
		}
	}
}


void Add_Open(std::vector<Gate> & gates, Cell const & at, int side, int cost)
{
	Add_New(gates, {Gate::What::OPEN, at.X, at.Y, side, cost, 0});
}


std::vector<Cell> Roads_In(Rect const & area)
{
	std::vector<Cell> roads;
	for (int y = area.Y; y < area.Y + area.Height; y++) {
		for (int x = area.X; x < area.X + area.Width; x++) {
			Cell const cell(x, y);
			if (Is_Any_Road(cell)) {
				roads.push_back(cell);
			}
		}
	}
	return(roads);
}


/*
 * The pieces on both sides of a straight one that becomes a junction stay straight ones, so that no two junctions lie side by side.
 */
void Add_Joints(std::vector<Gate> & gates, Kind kind, std::vector<Cell> const & roads, int cost)
{
	int const wide = Cells_Wide(kind);
	for (Cell const & cell : roads) {
		Road road;
		int const piece = Piece_At(cell, road);
		if (piece == NO_PIECE || piece >= SLOPES || road.Is != kind || road.At != cell || road.Open == ALL_SIDES || !Is_On_All_Sides(road, piece)) {
			continue;
		}
		bool crossing = false;
		for (int i = 0; i < wide * wide && !crossing; i++) {
			crossing = RMG_Is_Planned_Rail(cell + Cell(i % wide, i / wide));
		}
		if (crossing) continue;
		if (piece <= 1) {
			Cell const step = piece == 0 ? Cell(1, 0) : Cell(0, 1);
			bool is_straight = true;
			for (int along = -1; along <= wide && is_straight; along++) {
				is_straight = Is_Level_Run(cell + Cell(step.X * along, step.Y * along), kind, piece);
			}
			if (!is_straight) {
				continue;
			}
		}
		for (int side = 0; side < SIDES; side++) {
			if ((road.Open & Bit(side)) == 0) {
				if (road.IsAtBridge && piece > 1) {
					Add_New(gates, Bridge_Joint(cell.X, cell.Y, road.Extent, wide, road.Open, side, cost));
				} else {
					Add_New(gates, {Gate::What::JOINT, cell.X, cell.Y, side, cost, road.Open});
				}
			}
		}
	}
}


void Add_Beside_Roads(std::vector<Gate> & gates, Kind kind, std::vector<Cell> const & roads, int cost)
{
	int const wide = Cells_Wide(kind);
	bool const is_tokyo = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
	for (Cell const & cell : roads) {
		if (is_tokyo && RMG_Is_Planned_Rail(cell)) {
			continue;
		}
		Road road;
		int const piece = Piece_At(cell, road);
		if (!Is_Any_Road(cell) || Map[cell].Ramp != RAMP_NONE || (piece != NO_PIECE && (road.Is == kind || (road.IsAtBridge && kind != Kind::PATH)))) {
			continue;
		}
		if (is_tokyo && piece != NO_PIECE) {
			bool touches_rail = false;
			for (int ry = 0; ry < road.Extent.Height && !touches_rail; ry++) {
				for (int rx = 0; rx < road.Extent.Width && !touches_rail; rx++) {
					touches_rail = RMG_Is_Planned_Rail(road.At + Cell(rx, ry));
				}
			}
			if (touches_rail) continue;
		}
		bool is_there = true;
		for (int copy = 1; copy < Copies() && is_there; copy++) {
			is_there = piece == NO_PIECE ? Is_Any_Road(Copy_Of(cell, 1, 1, copy)) : Is_On_All_Sides(road, piece);
		}
		for (int side = 0; side < SIDES; side++) {
			if (piece != NO_PIECE && (road.Open & Bit(side)) != 0) {
				continue;
			}
			int const verge = piece == NO_PIECE ? Verge_At(cell, side) : 0;
			if (kind != Kind::PATH && (verge != 0 || Map[cell].Is_Tile_Dirt_Road() || Map[cell].Is_Tile_Footpath())) continue;
			Cell const last(cell.X + Step(side).X * verge, cell.Y + Step(side).Y * verge);
			Cut const first = Cut_From(last.X, last.Y, side, 1);
			if (kind == Kind::NARROW && piece != NO_PIECE && road.Is == Kind::WIDE && piece <= 1 && is_there) {
				Add_New(gates, {Gate::What::OPEN, first.X, first.Y, side, cost, 0});
			} else if (kind == Kind::PATH && is_there && verge == 0) {
				Add_New(gates, {Gate::What::MEET, first.X, first.Y, side, cost, 0});
			} else {
				Offset const block = Block_Ahead({last.X, last.Y, side}, wide);
				for (int across = 0; across < wide; across++) {
					Add_New(gates, {Gate::What::END, block.X - (Is_Along_X(side) ? 0 : across), block.Y - (Is_Along_X(side) ? across : 0), side, cost + verge * DEAR_VERGE, 0});
				}
			}
		}
	}
}


bool Plan_Road(Order const & order, Plan & plan)
{
	plan = Plan();
	if (!Is_Kind_There(order.Is) || order.From.empty()) {
		return(false);
	}

	// Only the places within reach, so that the ground to look over stays small on a map of any size.
	auto cells_between = [](Gate const & a, Gate const & b) { return(abs(a.X - b.X) + abs(a.Y - b.Y)); };
	std::vector<Gate> goals;
	std::vector<int> numbers;
	for (int i = 0; i < (int)order.To.size(); i++) {
		if (std::any_of(order.From.begin(), order.From.end(), [&](Gate const & gate) { return(cells_between(gate, order.To[i]) < order.Most); })) {
			goals.push_back(order.To[i]);
			numbers.push_back(i);
		}
	}
	if (goals.empty()) {
		plan.Refusal = "out of reach";
		return(false);
	}
	int left = order.From[0].X;
	int top = order.From[0].Y;
	int right = left;
	int bottom = top;
	auto widen = [&](std::vector<Gate> const & gates) {
		for (Gate const & gate : gates) {
			left = std::min(left, gate.X);
			top = std::min(top, gate.Y);
			right = std::max(right, gate.X);
			bottom = std::max(bottom, gate.Y);
		}
	};
	widen(order.From);
	widen(goals);
	left = std::max(left - FIELD_MARGIN, 0);
	top = std::max(top - FIELD_MARGIN, 0);
	right = std::min(right + FIELD_MARGIN, (int)MapCellStride - 1);
	bottom = std::min(bottom + FIELD_MARGIN, (int)MapCellStride - 1);

	Field field(left, top, right - left + 1, bottom - top + 1);
	Look_Over(field, order);
	bool const allow_bridges = order.AllowWaterBridges && order.Is != Kind::PATH
		&& Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT;
	bool found = Find_Way(field, order.Is, order.From, goals, order.Most, plan, allow_bridges) && plan.Length >= order.Least;
	std::vector<PlannedSpan> spans;
	if (found && !Collect_Spans(plan, spans)) {
		plan = Plan();
		found = Find_Way(field, order.Is, order.From, goals, order.Most, plan, false) && plan.Length >= order.Least;
	}
	if (!found) {
		char const * why = plan.Refusal ? plan.Refusal : plan.Length < order.Least ? "too short" : "bridge spacing";
		plan = Plan();
		plan.Refusal = why;
		return(false);
	}
	Join_Approach(plan.Pieces, order.From[plan.From], Cells_Wide(plan.Is), true);
	Join_Approach(plan.Pieces, goals[plan.To], Cells_Wide(plan.Is), false);
	plan.To = numbers[plan.To];

	// The road of one side of a symmetric map keeps away from the others.
	std::vector<Cell> const cells = Cells_Of(plan);
	size_t const own = cells.size() / Copies();
	for (size_t i = 0; i < own; i++) {
		for (size_t k = own; k < cells.size(); k++) {
			if (abs(cells[i].X - cells[k].X) + abs(cells[i].Y - cells[k].Y) <= 1) {
				plan = Plan();
				plan.Refusal = "overlaps its copy";
				return(false);
			}
		}
	}
	return(true);
}


std::vector<Cell> Cells_Of(Plan const & plan)
{
	std::vector<Cell> cells;
	int const wide = Cells_Wide(plan.Is);
	for (int copy = 0; copy < Copies(); copy++) {
		for (Piece const & piece : plan.Pieces) {
			Piece const own = Turned(piece, wide, Symmetry_Sum(), Symmetry(), copy);
			Size const size = Piece_Size(own.Number, wide);
			for (int i = 0; i < size.Width * size.Height; i++) {
				cells.push_back(Cell(own.X + i % size.Width, own.Y + i / size.Width));
			}
		}
	}
	return(cells);
}


std::vector<Cell> Lay_Road(Plan const & plan)
{
	int const wide = Cells_Wide(plan.Is);
	int const first = HalfCliff::FURTHER_SETS[(int)plan.Is].FirstTile;
	std::vector<Cell> const cells = Cells_Of(plan);
	struct OldTile {
		IsometricTileType Tile;
		int SubTile;
	};
	std::vector<OldTile> previous;
	if (!plan.Bridges.empty()) {
		previous.reserve(cells.size());
		for (Cell const & cell : cells) {
			previous.push_back({Map[cell].ITType, Map[cell].SubTile});
		}
	}
	for (int copy = 0; copy < Copies(); copy++) {
		for (Piece const & piece : plan.Pieces) {
			Piece const own = Turned(piece, wide, Symmetry_Sum(), Symmetry(), copy);
			Size const size = Piece_Size(own.Number, wide);
			for (int i = 0; i < size.Width * size.Height; i++) {
				Set_Tile(Cell(own.X + i % size.Width, own.Y + i / size.Width), first + own.Number, i);
			}
		}
	}

	// Check both banks again with the approach tiles in place.
	auto restore_road = [&]() {
		for (size_t i = 0; i < previous.size(); ++i) Set_Tile(cells[i], previous[i].Tile, previous[i].SubTile);
	};
	std::vector<PlannedSpan> spans;
	if (!Collect_Spans(plan, spans)) {
		restore_road();
		return {};
	}
	struct OldOverlay {
		Cell At;
		OverlayType Overlay;
		unsigned char Data;
		bool Inviolate;
	};
	std::vector<OldOverlay> saved;
	int const first_hut = Buildings.Count();
	for (PlannedSpan const & span : spans) {
		Rect const & rect = span.Area;
		// A hut can be two cells off the deck and clears one more cell around it.
		for (int y = rect.Y - 3; y < rect.Y + rect.Height + 3; ++y) {
			for (int x = rect.X - 3; x < rect.X + rect.Width + 3; ++x) {
				Cell const c(x, y);
				if (My_In_Radar(c)) saved.push_back({c, Map[c].Overlay, Map[c].OverlayData, MapRegionClass::Get_Cell_Data(c).Inviolate});
			}
		}
		if (!RMG_Stamp_Water_Bridge(rect, span.Horizontal)) {
			while (Buildings.Count() > first_hut) {
				BuildingClass * const hut = Buildings[Buildings.Count() - 1];
				hut->Limbo();
				delete hut;
			}
			for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
				CellClass & cell = Map[it->At];
				cell.Overlay = it->Overlay;
				cell.OverlayData = it->Data;
				MapRegionClass::Get_Cell_Data(it->At).Inviolate = it->Inviolate;
				cell.Recalc_Attributes(-1);
			}
			restore_road();
			return {};
		}
	}
	for (PlannedSpan const & span : spans) {
		Rect const & rect = span.Area;
		for (int y = rect.Y - 1; y <= rect.Y + rect.Height; ++y) {
			for (int x = rect.X - 1; x <= rect.X + rect.Width; ++x) {
				Cell const around(x, y);
				if (My_In_Radar(around)) {
					MapRegionClass::Get_Cell_Data(around).HillFlat = true;
					RMG_Clear_Beach(around);
				}
			}
		}
	}
	for (Cell const & cell : cells) {
		MapRegionClass::CellData::Set_Inviolate(cell);
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				if (My_In_Radar(cell + Cell(x, y))) {
					MapRegionClass::Get_Cell_Data(cell + Cell(x, y)).HillFlat = true;
					RMG_Clear_Beach(cell + Cell(x, y));
				}
			}
		}
	}
	return(cells);
}

}
