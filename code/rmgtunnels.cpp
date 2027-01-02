/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's road tunnels: finds two stretches of cliff on both sides of a hill, puts a mouth into each and
// joins both to the roads. The rules are in rmgtunnels.h, the numbers of the pieces in tunnelset.h.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "rmgplace.h"
#include "rmgroadlay.h"
#include "rmgtravel.h"
#include "rmgrails.h"
#include "rmgtunnels.h"
#include "smudge.hh"
#include "tube.h"

#include "ramp.hh"

#include <algorithm>
#include <vector>


namespace {

using namespace RMGPlace;
using namespace RMGTunnels;
using RMGRoads::Gate;
using RMGRoads::Order;
using RMGRoads::Plan;
using RMGTravel::Footing;
using RMGTravel::Link;
using RMGTravel::Travel;

int const PLACE_TRIES = 40;		// Places whose way round is measured,
int const PLAN_TRIES = 16;		// and those of them that roads are looked for.
int const POOR_TRIES = 6;			// Places that save less than they should, tried when no other took a tunnel.
int const TRIED_NEAR = 3;			// A place so near to one that is no good is none either.
int const ROAD_REACH = 26;		// A road so near to a mouth is joined.
int const ROAD_MOST = 42;
int const ACROSS_COST = 2;		// What a step across the hill counts more than one straight through it.
int const BEND_COST = 8;			// What it counts that a tunnel comes out round a corner of the hill.
int const CORNER_COST = 6;		// What a corner of the cliff right beside a mouth counts.
int const KEPT_BESIDE = 5;			// Cells between two tunnels.
int const KEPT_AHEAD = 5;			// Rows before a mouth that stay free of trees and hills.

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}


Cell Plus(Spot const & spot, Offset const & at)
{
	return(Cell(spot.X + at.X, spot.Y + at.Y));
}


int Copies(void)
{
	return(RMGSymmetry::Copy_Count(Symmetry()));
}


Spot Copy_Of_Spot(Shape const & shape, Spot const & spot, int copy)
{
	Size const size = Rim(shape, spot.Side);
	Cell const at = Copy_Of(Cell(spot.X, spot.Y), size.Width, size.Height, copy);
	return {RMGRoads::Turned(spot.Side, copy), at.X, at.Y};
}


// ---- Where a mouth can be ----

// The straight pieces of the plain cliff set that are one cell long, by the side to which they fall.
constexpr int SINGLES[SIDES] = {25, 17, 7, 37};

// The straight piece of the plain cliff set on a cell, by the side to which it falls.
int Edge_Of_Cliff(CellClass const & ground)
{
	constexpr struct { int First; int Side; } STRAIGHTS[SIDES] = {{4, SOUTH}, {14, EAST}, {22, NORTH}, {34, WEST}};
	if (IsometricTileTypeClass::CliffSet == ISOTILE_INVALID) {
		return(RMGRoads::NO_SIDE);
	}
	int const piece = (int)ground.ITType - (int)IsometricTileTypeClass::CliffSet;
	for (auto const & straight : STRAIGHTS) {
		if (piece >= straight.First && piece < straight.First + SIDES) {
			return(straight.Side);
		}
	}
	return(RMGRoads::NO_SIDE);
}


bool Is_Bare(CellClass const & ground)
{
	return(ground.Overlay == OVERLAY_NONE && ground.Smudge == SMUDGE_NONE && ground.Cell_Occupier() == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck);
}


// The level at the foot of the cliff where such a mouth can be put, -1 where none can.
int Look_At_Spot(Shape const & shape, Spot const & spot, std::vector<Cell> const & starts)
{
	auto at = [&](int out, int along) { return(Plus(spot, Cell_Of(spot.Side, out, along))); };
	Cell const rim = at(0, 0);
	if (!My_In_Radar(rim)) {
		return(-1);
	}
	int const low = Map[rim].Height - LEVELS;
	int const stone = spot.Side == EAST || spot.Side == SOUTH ? 1 : 0;		// The rows of rock at the foot.
	for (int along = 0; along < shape.Wide(); along++) {
		for (int out = 0; out <= stone; out++) {
			Cell const cell = at(out, along);
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell) || RMG_Is_By_Planned_Rail(cell) || Edge_Of_Cliff(Map[cell]) != spot.Side || Map[cell].Height != (out == 0 ? low + LEVELS : low) || !Is_Bare(Map[cell])) {
				return(-1);
			}
		}
	}
	// Behind a mouth that goes into the hill the ground is flat, for its roof is.
	bool const is_in = Shape::Is_Open_To_View(Floor_Of(spot.Side));
	for (int out = is_in ? -2 : -1; out < 0; out++) {
		for (int along = is_in ? -1 : 0; along < shape.Wide() + (is_in ? 1 : 0); along++) {
			Cell const cell = at(out, along);
			if (!My_In_Radar(cell) || (is_in ? Map[cell].Height != low + LEVELS : Map[cell].Height < low + LEVELS)) {
				return(-1);
			}
			if (is_in && out == -1 && shape.Is_Lane(along) && (!Map[cell].Is_Tile_Clear() || Map[cell].Ramp != RAMP_NONE || !Is_Bare(Map[cell]))) {
				return(-1);
			}
		}
	}
	for (int along = 0; along < shape.Wide(); along++) {
		for (int out = stone + 1; out < OUTSIDE + CLEAR; out++) {
			Cell const cell = at(out, along);
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
				return(-1);
			}
			CellClass const & ground = Map[cell];
			if (!ground.Is_Tile_Clear() || ground.Ramp != RAMP_NONE || ground.Height != low || !Is_Bare(ground)) {
				return(-1);
			}
			if (out > OUTSIDE && shape.Is_Lane(along) && RMGPlace::Is_Land_Closed(ground.Land_Type())) {
				return(-1);
			}
		}
	}
	return(Nearest(at(OUTSIDE, shape.Wide() / 2), starts) >= FROM_START ? low : -1);
}


// At how many of its two ends does the straight cliff stop with a mouth?
int Corners_Beside(Shape const & shape, Spot const & spot)
{
	int corners = 0;
	for (int const along : {-1, shape.Wide()}) {
		Cell const cell = Plus(spot, Cell_Of(spot.Side, 0, along));
		corners += My_In_Radar(cell) && Edge_Of_Cliff(Map[cell]) == spot.Side ? 0 : 1;
	}
	return(corners);
}


struct Tunnel
{
	Shape Is;
	bool IsRock = false;
	Spot Mouths[2];		// the one to the west or the north first
	Way Through;
	int Low = 0;
	int Order = 0;
};


bool Join(Tunnel & tunnel)
{
	return(Match(tunnel.Mouths[0], tunnel.Mouths[1], tunnel.Through) || Match_Corner(tunnel.Is, tunnel.Mouths[0], tunnel.Mouths[1], tunnel.Through));
}


// The lane of the last mouth to which a lane of the first one leads.
int Lane_Out(Tunnel const & tunnel, int lane)
{
	return(tunnel.Through.IsCorner ? Lane_Round(tunnel.Is, tunnel.Mouths[0], tunnel.Mouths[1], lane) : lane);
}


std::vector<int> Steps_Of_Lane(Tunnel const & tunnel, int lane, bool is_back)
{
	return(tunnel.Through.IsCorner ? Steps_Round(tunnel.Is, tunnel.Mouths[0], tunnel.Mouths[1], lane, is_back) : Steps_Of(tunnel.Mouths[0].Side, tunnel.Through, is_back));
}


// The cells over a tunnel that comes out round a corner, without the first and the last so many: every lane with the rock beside it.
std::vector<Cell> Cells_Round(Tunnel const & tunnel, int without)
{
	std::vector<Cell> cells;
	for (int lane = 0; lane < tunnel.Is.Lanes; lane++) {
		std::vector<int> const steps = Steps_Of_Lane(tunnel, lane, false);
		Cell cell = Plus(tunnel.Mouths[0], Way_In(tunnel.Mouths[0].Side, lane));
		for (int i = 0; i <= (int)steps.size(); i++) {
			if (i >= without && i <= (int)steps.size() - without) {
				for (int y = -1; y <= 1; y++) {
					for (int x = -1; x <= 1; x++) {
						cells.push_back(cell + Cell(x, y));
					}
				}
			}
			if (i < (int)steps.size()) {
				cell = Adjacent_Cell(cell, (FacingType)steps[i]);
			}
		}
	}
	return(cells);
}


// The cells over a tunnel after so many steps from the way in of its first mouth.
Cell Over(Tunnel const & tunnel, int step, int along)
{
	int const across = along + Across_At(tunnel.Through, step);
	return(Plus(tunnel.Mouths[0], tunnel.Mouths[0].Side == WEST ? Offset{step - 1, across} : Offset{across, step - 1}));
}


// Is there hill enough over a tunnel, all the way between its mouths?
bool Is_Under_Hill(Tunnel const & tunnel)
{
	auto is_hill = [&](Cell const & cell) { return(My_In_Radar(cell) && Map[cell].Height >= tunnel.Low + LEVELS && !Map[cell].Is_Tile_With_Water()); };
	if (tunnel.Through.IsCorner) {
		std::vector<Cell> const cells = Cells_Round(tunnel, 2);
		return(std::all_of(cells.begin(), cells.end(), is_hill));
	}
	for (int step = 1; step < tunnel.Through.Length; step++) {
		for (int along = 0; along < tunnel.Is.Wide(); along++) {
			if (!is_hill(Over(tunnel, step, along))) {
				return(false);
			}
		}
	}
	return(true);
}


// The tunnels on all sides of the map, each of them once: one through the middle of a map can be its own copy.
std::vector<Tunnel> Copies_Of(Tunnel const & tunnel)
{
	std::vector<Tunnel> copies;
	for (int copy = 0; copy < Copies(); copy++) {
		Tunnel other = tunnel;
		other.Mouths[0] = Copy_Of_Spot(tunnel.Is, tunnel.Mouths[0], copy);
		other.Mouths[1] = Copy_Of_Spot(tunnel.Is, tunnel.Mouths[1], copy);
		if (!Join(other)) {
			std::swap(other.Mouths[0], other.Mouths[1]);
			if (!Join(other)) {
				return(std::vector<Tunnel>());
			}
		}
		bool const is_known = std::any_of(copies.begin(), copies.end(), [&](Tunnel const & known) { return(known.Mouths[0] == other.Mouths[0] && known.Mouths[1] == other.Mouths[1]); });
		if (!is_known) {
			copies.push_back(other);
		}
	}
	return(copies);
}


std::vector<Cell> Cells_Of_Mouth(Shape const & shape, Spot const & spot)
{
	std::vector<Cell> cells;
	for (int row = -1; row < OUTSIDE; row++) {
		for (int along = 0; along < shape.Wide(); along++) {
			if (shape.Has_Cell(Floor_Of(spot.Side), row, along)) {
				cells.push_back(Plus(spot, Cell_Of(spot.Side, row, along)));
			}
		}
	}
	return(cells);
}


Cell Before(Tunnel const & tunnel, int mouth)
{
	return(Plus(tunnel.Mouths[mouth], Approach(tunnel.Mouths[mouth].Side, tunnel.Is.Lanes / 2)));
}


// The cells over a tunnel, from mouth to mouth.
std::vector<Cell> Cells_Over(Tunnel const & tunnel)
{
	if (tunnel.Through.IsCorner) {
		return(Cells_Round(tunnel, 0));
	}
	std::vector<Cell> cells;
	for (int step = 0; step <= tunnel.Through.Length; step++) {
		for (int along = 0; along < tunnel.Is.Wide(); along++) {
			cells.push_back(Over(tunnel, step, along));
		}
	}
	return(cells);
}


// Do the copies of a tunnel lie apart, above the ground and below it?
bool Are_Apart(std::vector<Tunnel> const & copies)
{
	for (size_t i = 0; i < copies.size(); i++) {
		std::vector<Cell> const own = Cells_Over(copies[i]);
		for (size_t k = i + 1; k < copies.size(); k++) {
			for (Cell const & cell : Cells_Over(copies[k])) {
				if (Nearest(cell, own) <= KEPT_BESIDE) {
					return(false);
				}
			}
		}
	}
	return(true);
}


/*
 * All places for a tunnel of one kind on the map, those that are short and straight first and the rest left to chance. On a
 * symmetric map there has to be room on every side.
 */
std::vector<Tunnel> Find_Places_For_Tunnels(Shape const & shape, bool is_rock, std::vector<Cell> const & starts)
{
	struct Seen
	{
		Spot At;
		int Low;
	};
	std::vector<Seen> spots;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		int const side = Edge_Of_Cliff(*cptr);
		if (side == RMGRoads::NO_SIDE) {
			continue;
		}
		Spot const spot = {side, cptr->CellID.X, cptr->CellID.Y};
		int const low = Look_At_Spot(shape, spot, starts);
		if (low < 0) {
			continue;
		}
		bool is_all = true;
		for (int copy = 1; copy < Copies() && is_all; copy++) {
			is_all = Look_At_Spot(shape, Copy_Of_Spot(shape, spot, copy), starts) == low;
		}
		if (is_all) {
			spots.push_back({spot, low});
		}
	}

	std::vector<Tunnel> tunnels;
	for (Seen const & first : spots) {
		for (Seen const & last : spots) {
			Tunnel tunnel;
			tunnel.Is = shape;
			tunnel.IsRock = is_rock;
			tunnel.Mouths[0] = first.At;
			tunnel.Mouths[1] = last.At;
			tunnel.Low = first.Low;
			if (first.Low != last.Low || !Join(tunnel) || !Is_Under_Hill(tunnel)) {
				continue;
			}
			tunnel.Order = tunnel.Through.Length + ACROSS_COST * abs(tunnel.Through.Across) + CORNER_COST * (Corners_Beside(shape, first.At) + Corners_Beside(shape, last.At)) + (tunnel.Through.IsCorner ? BEND_COST : 0) + Roll(0, 12);
			tunnels.push_back(tunnel);
		}
	}
	std::stable_sort(tunnels.begin(), tunnels.end(), [](Tunnel const & a, Tunnel const & b) { return(a.Order < b.Order); });
	DebugString("[TUNNELS] %s: %d places for a mouth, %d pairs through a hill\n", is_rock ? "rock" : "concrete", (int)spots.size(), (int)tunnels.size());
	return(tunnels);
}


// ---- The ways ----

// What a drive from before the one mouth to before the other costs.
int Cost_Through(Tunnel const & tunnel)
{
	return(5 * (tunnel.Through.Length + 2 * OUTSIDE));
}


// The map with these tunnels in it, as a tank sees it: rock where the mouths are, and the lanes from one to the other.
void Dig(std::vector<Tunnel> const & tunnels, std::vector<Footing> & footing, std::vector<Link> & links)
{
	for (Tunnel const & tunnel : tunnels) {
		for (Spot const & mouth : tunnel.Mouths) {
			for (Cell const & cell : Cells_Of_Mouth(tunnel.Is, mouth)) {
				footing[Index(cell)].IsOpen = false;
			}
		}
		for (int lane = 0; lane < tunnel.Is.Lanes; lane++) {
			for (Spot const & mouth : tunnel.Mouths) {
				footing[Index(Plus(mouth, Approach(mouth.Side, lane)))].IsOpen = true;		// CellClass::Land_Behind_Cliff
			}
			Cell const first = Plus(tunnel.Mouths[0], Approach(tunnel.Mouths[0].Side, lane));
			Cell const last = Plus(tunnel.Mouths[1], Approach(tunnel.Mouths[1].Side, Lane_Out(tunnel, lane)));
			links.push_back({first, last, Cost_Through(tunnel)});
			links.push_back({last, first, Cost_Through(tunnel)});
		}
	}
}


enum class Harm { NONE, CLOSED, SHORTER, SHARE };

// Is every place that a player reached before still reached, and is no player better off than the others?
Harm Harm_Done(Travel const & before, Travel const & after, std::vector<Cell> const & built)
{
	std::vector<int> cells;
	for (Cell const & cell : built) {
		cells.push_back(Index(cell));
	}
	std::sort(cells.begin(), cells.end());
	for (size_t i = 0; i < before.Reached.size(); i++) {
		if (after.Reached[i] < before.Reached[i] && !std::binary_search(cells.begin(), cells.end(), (int)i)) {
			return(Harm::CLOSED);
		}
	}
	for (int from = 0; from < (int)before.Starts.size(); from++) {
		for (int to = from + 1; to < (int)before.Starts.size(); to++) {
			if (!Is_Fair_Way(before.Between(from, to), after.Between(from, to))) {
				return(Harm::SHORTER);
			}
		}
	}
	return(Are_Fair_Shares(before.Nearest, after.Nearest) ? Harm::NONE : Harm::SHARE);
}


/*
 * The road that leads away from a mouth: to a road, a place or the map edge.
 */
bool Plan_Way_Out(Kind kind, Tunnel const & tunnel, int end, Travel const & travel, std::vector<Cell> const & keep_off, Plan & plan, bool & is_joined)
{
	Order order;
	order.Is = kind;
	order.KeepOff = keep_off;
	order.Least = 3;
	order.AlongCliffs = kind == Kind::NARROW;
	Spot const & mouth = tunnel.Mouths[end];
	RMGRoads::Add_Open(order.From, Plus(mouth, Approach(mouth.Side, 0)), mouth.Side, 0);
	// The mouth stands in a cliff and keeps these cells for its road.
	for (int out = OUTSIDE; out < OUTSIDE + KEPT_AHEAD; out++) {
		for (int lane = 0; lane < tunnel.Is.Lanes; lane++) {
			order.ByCliff.push_back(Plus(mouth, Cell_Of(mouth.Side, out, 1 + lane)));
		}
	}

	Cell const middle = Before(tunnel, end);
	for (int reach : {ROAD_REACH, FAR_ROAD}) {
		order.Most = reach == ROAD_REACH ? ROAD_MOST : FAR_LENGTH;
		std::vector<Cell> roads = RMGRoads::Roads_In(Rect(middle.X - reach, middle.Y - reach, 2 * reach + 1, 2 * reach + 1));
		roads.erase(std::remove_if(roads.begin(), roads.end(), [&](Cell const & road) {
			return(!travel.Is_Reached(road) || Nearest(road, keep_off) == 0);
		}), roads.end());
		order.To.clear();
		RMGRoads::Add_Joints(order.To, kind, roads);
		RMGRoads::Add_Beside_Roads(order.To, kind, roads);
		is_joined = !order.To.empty() && Plan_Road(order, plan);
		if (is_joined) {
			return(true);
		}
	}

	order.Most = 38;
	return(RMGRoads::Plan_To_Anchor(order, middle, 24, travel, plan));
}


// ---- Laying it ----

// Of a piece of cliff two cells long that a mouth cuts in two, the half beside the mouth becomes a piece of one cell.
void Mend_Cliff(Spot const & mouth, int along)
{
	Cell const rim = Plus(mouth, Cell_Of(mouth.Side, 0, along));
	if (!My_In_Radar(rim) || Edge_Of_Cliff(Map[rim]) != mouth.Side) {
		return;
	}
	int const single = IsometricTileTypeClass::CliffSet + SINGLES[mouth.Side];
	bool const is_x = Is_Along_X(mouth.Side);
	int const width = is_x ? (mouth.Side == EAST ? 2 : 1) : 2;
	int const sub = Map[rim].SubTile;
	bool const is_first = (is_x ? sub / width : sub % width) == 0;
	// The cells along the cliff count to the south and to the east, as those of a piece do.
	if ((int)Map[rim].ITType == single || (along < 0) != is_first) {
		return;
	}
	Set_Tile(rim, single, 0);
	if (mouth.Side == EAST || mouth.Side == SOUTH) {
		Set_Tile(Plus(mouth, Cell_Of(mouth.Side, 1, along)), single, 1);
	}
}


void Lay_Tunnel(Tunnel const & tunnel, int first_tile)
{
	Shape const & shape = tunnel.Is;
	for (Spot const & mouth : tunnel.Mouths) {
		int const floor = Floor_Of(mouth.Side);
		Block const block = Block_Of(shape, mouth.Side);
		for (int i = 0; i < block.Is.Width * block.Is.Height; i++) {
			Place const place = Place_Of(shape, mouth.Side, i);
			if (!shape.Has_Cell(floor, place.Row, place.Along)) {
				continue;
			}
			Cell const cell = Plus(mouth, Cell_Of(mouth.Side, place.Row, place.Along));
			Map[cell].Height = (char)(tunnel.Low + (shape.Is_High(floor, place.Row, place.Along) ? LEVELS : 0));
			Set_Tile(cell, first_tile + floor, i);
		}
		for (int lane = 0; lane < shape.Lanes; lane++) {
			Map[Plus(mouth, Approach(mouth.Side, lane))].Recalc_Attributes();		// The mouth keeps it open.
		}
		Mend_Cliff(mouth, -1);
		Mend_Cliff(mouth, shape.Wide());
		for (Cell const & cell : Cells_Of_Mouth(shape, mouth)) {
			MapRegionClass::CellData::Set_Inviolate(cell);
		}
		for (int out = -3; out < OUTSIDE + KEPT_AHEAD; out++) {
			for (int along = -2; along < shape.Wide() + 2; along++) {
				Cell const cell = Plus(mouth, Cell_Of(mouth.Side, out, along));
				if (!My_In_Radar(cell)) {
					continue;
				}
				MapRegionClass::Get_Cell_Data(cell).HillFlat = true;
				RMG_Clear_Beach(cell);
				if (out >= 0 && along >= 0 && along < shape.Wide()) {
					MapRegionClass::CellData::Set_Inviolate(cell);
				}
			}
		}
	}

	// The ground made a tube for every way in, without a step yet.
	for (int end = 0; end < 2; end++) {
		Spot const & mouth = tunnel.Mouths[end];
		for (int lane = 0; lane < shape.Lanes; lane++) {
			Cell const in = Plus(mouth, Way_In(mouth.Side, end == 0 ? lane : Lane_Out(tunnel, lane)));
			int const tube = Map[in].Tube;
			if (tube < 0 || tube >= Tubes.Count() || (Cell)Tubes[tube]->Enter != in) {
				DebugString("[TUNNELS] ERROR: no way in at %d,%d\n", in.X, in.Y);
				continue;
			}
			for (int facing : Steps_Of_Lane(tunnel, lane, end == 1)) {
				Tubes[tube]->Add_Direction((FacingType)facing);
			}
		}
	}
}


// Has the theater this set, with pieces of the right size?
bool Is_Set_There(int further)
{
	if (IsometricTileTypeClass::FurtherSetCounts[further] < TunnelSet::FLOORS) {
		return(false);
	}
	for (int side = 0; side < SIDES; side++) {
		Size const size = Block_Of(TunnelSet::Shape_Of_Further(further), side).Is;
		IsometricTileTypeClass * type = IsometricTileTypes[HalfCliff::FURTHER_SETS[further].FirstTile + Floor_Of(side)];
		if (!type->Load_Tile_Image() || type->Width != size.Width || type->Height != size.Height) {
			DebugString("[TUNNELS] ERROR: the tiles of [TileSet%04d] are missing or have another size\n", HalfCliff::FURTHER_SETS[further].Set);
			return(false);
		}
	}
	return(true);
}

}


/*
 * Lays the road tunnels, few on any map. Runs when the cliffs, the villages and the roads across country stand, and before the
 * hills and the plants, which keep off its mouths; a pass that turns cliffs into slopes comes after it. It draws from a random
 * stream of its own: a theater without the pieces, and a map without a place for a tunnel, stay as they were.
 */
void RMG_Lay_Tunnels(unsigned terrain_seed)
{
	bool const has_built = RandomMapGen.SeedData.Biome != BIOME_BADLANDS && Is_Set_There(HalfCliff::FURTHER_LIT_ROAD_TUNNELS) && RMGRoads::Is_Kind_There(Kind::WIDE);
	bool const has_rock = Is_Set_There(HalfCliff::FURTHER_ROCK_ROAD_TUNNELS) && RMGRoads::Is_Kind_There(Kind::NARROW) && RMGRoads::Is_Kind_There(Kind::PATH);
	if (!has_built && !has_rock) {
		return;
	}
	Stream = Random2Class(terrain_seed ^ 0x54554E4Eu);
	std::vector<Cell> const starts = Start_Cells();
	std::vector<Tunnel> places[2];		// built of concrete, and hewn into rock
	if (has_built) {
		places[0] = Find_Places_For_Tunnels(TunnelSet::Shape_Of_Further(HalfCliff::FURTHER_LIT_ROAD_TUNNELS), false, starts);
	}
	if (has_rock) {
		places[1] = Find_Places_For_Tunnels(TunnelSet::Shape_Of_Further(HalfCliff::FURTHER_ROCK_ROAD_TUNNELS), true, starts);
	}
	if (places[0].empty() && places[1].empty()) {
		return;
	}

	std::vector<Footing> const footing = RMGTravel::Look_At_Footing();
	std::vector<Tunnel> laid;
	std::vector<Cell> built;
	Travel before;
	before.Measure(footing, std::vector<Link>(), true);
	int const wanted = std::max(1, Tunnels_For_Map(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight) / Copies());
	int count = 0;
	int measured = 0;
	int tries = 0;
	int harms[4] = {};
	auto is_near = [](Tunnel const & a, Tunnel const & b, int cells) {
		return(std::max(abs(a.Mouths[0].X - b.Mouths[0].X), abs(a.Mouths[0].Y - b.Mouths[0].Y)) <= cells
			&& std::max(abs(a.Mouths[1].X - b.Mouths[1].X), abs(a.Mouths[1].Y - b.Mouths[1].Y)) <= cells);
	};

	std::vector<std::pair<int, Tunnel>> poor;		// what a place saves that is not worth it, and the place
	int saved = WAY_SAVED;

	// Lays the tunnel, on every side of the map, when it is of use, does nobody harm, and roads find their way to it.
	auto try_place = [&](Tunnel const & place) {
		std::vector<Tunnel> const copies = Copies_Of(place);
		if (copies.empty() || !Are_Apart(copies)) {
			return(false);
		}
		for (Tunnel const & other : laid) {
			int const apart = place.IsRock == other.IsRock ? APART_ALIKE : APART;
			for (int mouth = 0; mouth < 2; mouth++) {
				if (Nearest(Before(place, mouth), {Before(other, 0), Before(other, 1)}) < apart) {
					return(false);
				}
			}
			std::vector<Cell> const over = Cells_Over(other);
			for (Cell const & cell : Cells_Over(place)) {
				if (Nearest(cell, over) <= KEPT_BESIDE) {
					return(false);
				}
			}
		}
		Cell const ends[2] = {Before(place, 0), Before(place, 1)};
		if (!before.Is_Reached(ends[0]) && !before.Is_Reached(ends[1])) {
			return(false);
		}

		// The way round, with the tunnels that are there already.
		measured++;
		std::vector<Footing> dug = footing;
		std::vector<Link> links;
		Dig(laid, dug, links);
		for (Spot const & mouth : place.Mouths) {
			for (int lane = 0; lane < place.Is.Lanes; lane++) {
				dug[Index(Plus(mouth, Approach(mouth.Side, lane)))].IsOpen = true;		// Behind a cliff they are closed until the mouth is there.
			}
		}
		int const round = RMGTravel::Distances_From(ends[0], dug, links)[Index(ends[1])];
		int const through = Cost_Through(place);
		if (!Is_Worth(place.Is, round, through, saved)) {
			if (round >= 0 && Is_Worth(place.Is, round, through, LEAST_SAVED)) {
				poor.emplace_back(round - through, place);
			}
			return(false);
		}
		Dig(copies, dug, links);
		std::vector<Cell> now_built = built;
		for (Tunnel const & tunnel : copies) {
			for (Spot const & mouth : tunnel.Mouths) {
				std::vector<Cell> const cells = Cells_Of_Mouth(tunnel.Is, mouth);
				now_built.insert(now_built.end(), cells.begin(), cells.end());
			}
		}
		Travel after;
		after.Measure(dug, links, true);
		Harm const harm = after.Is_Reached(ends[0]) && after.Is_Reached(ends[1]) ? Harm_Done(before, after, now_built) : Harm::CLOSED;
		if (harm != Harm::NONE) {
			harms[(int)harm]++;
			return(false);
		}

		tries++;
		bool const is_own_copy = Copies() > 1 && copies.size() < (size_t)Copies();		// One road does for both mouths.
		bool const is_path = Roll(0, 1) == 0;
		std::vector<Plan> plans;
		int joined = 0;
		bool is_planned = false;
		Kind kind = Kind::NARROW;
		for (int turn = 0; turn < (place.IsRock ? 2 : 1) && !is_planned; turn++) {
			std::vector<Cell> keep_off = now_built;
			plans.clear();
			joined = 0;
			is_planned = true;
			kind = Road_To(place.IsRock, is_path != (turn == 1));
			for (int end = 0; end < (is_own_copy ? 1 : 2) && is_planned; end++) {
				Plan plan;
				bool is_joined = false;
				is_planned = Plan_Way_Out(kind, place, end, after, keep_off, plan, is_joined);
				joined += is_joined ? 1 : 0;
				if (is_planned) {
					std::vector<Cell> const cells = Cells_Of(plan);
					keep_off.insert(keep_off.end(), cells.begin(), cells.end());
					plans.push_back(plan);
				}
			}
		}
		if (!is_planned) {
			return(false);
		}

		int const further = place.IsRock ? HalfCliff::FURTHER_ROCK_ROAD_TUNNELS : HalfCliff::FURTHER_LIT_ROAD_TUNNELS;
		for (Tunnel const & tunnel : copies) {
			Lay_Tunnel(tunnel, HalfCliff::FURTHER_SETS[further].FirstTile);
			laid.push_back(tunnel);
		}
		for (Plan const & plan : plans) {
			Lay_Road(plan);
		}
		built = now_built;
		DebugString("[TUNNELS] %s tunnel of %d steps, %d across%s, from %d,%d to %d,%d, %d on the map, %s, %d of %d ways out join a road, the way round took %d and takes %d\n",
			place.IsRock ? "rock" : "concrete", place.Through.Length, place.Through.Across, place.Through.IsCorner ? ", round a corner" : "", ends[0].X, ends[0].Y, ends[1].X, ends[1].Y, (int)copies.size(),
			kind == Kind::WIDE ? "road of two lanes" : kind == Kind::PATH ? "path" : "road of one lane", joined, (int)plans.size(), round, Cost_Through(place));
		for (int start = 0; start < (int)before.Starts.size(); start++) {
			DebugString("[TUNNELS] start %d: %d cells nearest before, %d now\n", start, before.Nearest[start], after.Nearest[start]);
		}
		return(true);
	};

	std::vector<Tunnel> given_up;
	while (count < wanted) {
		bool const is_rock_first = Is_Rock_First(count, !laid.empty() && laid.back().IsRock, Roll);
		bool is_laid = false;
		for (int turn = 0; turn < 2 && !is_laid; turn++) {
			for (Tunnel const & place : places[is_rock_first != (turn == 1) ? 1 : 0]) {
				if (measured >= PLACE_TRIES || tries >= PLAN_TRIES) {
					break;
				}
				if (std::any_of(given_up.begin(), given_up.end(), [&](Tunnel const & other) { return(place.IsRock == other.IsRock && is_near(place, other, TRIED_NEAR)); })) {
					continue;
				}
				is_laid = try_place(place);
				if (is_laid) {
					break;
				}
				given_up.push_back(place);
			}
		}
		if (!is_laid) {
			break;
		}
		count++;
	}
	int again = 0;
	if (count == 0 && !poor.empty()) {
		std::stable_sort(poor.begin(), poor.end(), [](std::pair<int, Tunnel> const & a, std::pair<int, Tunnel> const & b) { return(a.first > b.first); });
		saved = LEAST_SAVED;
		for (; count == 0 && again < (int)poor.size() && again < POOR_TRIES; again++) {
			count += try_place(poor[(size_t)again].second) ? 1 : 0;
		}
	}
	DebugString("[TUNNELS] %d places save %d to %d cells, %d of them tried\n", (int)poor.size(), LEAST_SAVED, WAY_SAVED - 1, again);
	DebugString("[TUNNELS] %d places measured, %d would close ground, %d shorten a way too much, %d favour a player, %d tried, %d of %d tunnels on each side\n", measured, harms[(int)Harm::CLOSED], harms[(int)Harm::SHORTER], harms[(int)Harm::SHARE], tries, count, wanted);
}


/*
 * What stood on this cell before a mouth took its place. Whoever looks at the pictures of the ground sees the cliff there, for
 * the roof of a mouth, which hides its lanes, is not among them.
 */
bool RMG_Ground_Before_Mouth(Cell const & cell, RMGGroundStruct & ground)
{
	CellClass const & own = Map[cell];
	int const set = IsometricTileTypeClass::Further_Set(own.ITType);
	int const floor = IsometricTileTypeClass::Tunnel_At(own.ITType).Piece;
	if (set < 0 || floor < 0 || IsometricTileTypeClass::CliffSet == ISOTILE_INVALID) {
		return(false);
	}
	if (HalfCliff::Is_ElevRail_Tunnel(set)) {
		bool const is_half = (set >= HalfCliff::FURTHER_ERAIL_TUNA_HALF && set <= HalfCliff::FURTHER_ERAIL_TUNC_HALF)
			|| set == HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF;
		int const drop = is_half ? 2 : LEVELS;
		int side = 0;
		while (side < SIDES && Floor_Of(side) != floor) {
			side++;
		}
		if (side >= SIDES) {
			return(false);
		}
		bool is_cliff = false;
		int cliff_sub = 0;
		int h = 0;
		int foot = 0;
		if (!RMGRails::ElevRail_Mouth_Ground_Info(floor, own.SubTile, own.Height, drop, is_cliff, cliff_sub, h, foot)) {
			return(false);
		}
		ground.IsCliff = is_cliff;
		ground.Tile = is_cliff ? (IsometricTileType)(IsometricTileTypeClass::CliffSet + SINGLES[side]) : ISOTILE_NONE;
		ground.SubTile = cliff_sub;
		ground.Height = h;
		ground.Foot = foot;
		return(true);
	}
	Shape const shape = TunnelSet::Shape_Of_Further(set);
	int side = 0;
	while (Floor_Of(side) != floor) {
		side++;
	}
	Place const place = Place_Of(shape, side, own.SubTile);
	int const low = own.Height - (shape.Is_High(floor, place.Row, place.Along) ? LEVELS : 0);
	bool const is_foot = place.Row == 1 && Shape::Is_Open_To_View(floor);
	ground.IsCliff = place.Row == 0 || is_foot;
	ground.Tile = ground.IsCliff ? (IsometricTileType)(IsometricTileTypeClass::CliffSet + SINGLES[side]) : ISOTILE_NONE;
	ground.SubTile = is_foot ? 1 : 0;
	ground.Height = place.Row <= 0 ? low + LEVELS : low;
	ground.Foot = ground.IsCliff ? low : ground.Height;
	return(true);
}


// The mouths with the ground round them, and the hill over the tunnels.
std::vector<Cell> RMG_Ground_Of_Tunnels(void)
{
	std::vector<Cell> cells;
	auto add = [&](Cell const & middle, int reach) {
		for (int y = -reach; y <= reach; y++) {
			for (int x = -reach; x <= reach; x++) {
				if (My_In_Radar(middle + Cell(x, y))) {
					cells.push_back(middle + Cell(x, y));
				}
			}
		}
	};
	for (int i = 0; i < Tubes.Count(); i++) {
		TubeClass const & tube = *Tubes[i];
		if (IsometricTileTypeClass::Further_Set(Map[tube.Enter].ITType) < 0) {
			continue;
		}
		Cell cell = tube.Enter;
		add(cell, 3);
		for (int step = 0; step < tube.Count; step++) {
			cell = Adjacent_Cell(cell, tube.Dirs[step]);
			add(cell, 1);
		}
	}
	return(cells);
}
