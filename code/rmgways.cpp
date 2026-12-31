/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's ways across country: runs roads and footpaths along the sea on walls, joins villages, bridges and
// lonely houses, and holds half cliffs by walls where a road runs by. The rules are in rmgways.h, the roads themselves in
// rmgroads.cpp.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "gamemode.h"
#include "rmgplace.h"
#include "rmgroadlay.h"
#include "rmgroadnet.h"
#include "rmgtravel.h"
#include "rmgways.h"
#include "session.h"
#include "smudge.hh"

#include "ramp.hh"

#include <algorithm>
#include <climits>
#include <vector>


namespace {

using namespace RMGPlace;
using namespace RMGRoads;
using namespace RMGTravel;

int const JOIN_TRIES = 60;			// Pairs of places a road is looked for.
int const COAST_TRIES = 60;		// Places by the sea whose ends are looked at,
int const SHORTCUT_TRIES = 5;		// and how many are given up because they would save too much of a way.
int const FOOT_TRIES = 40;			// Parts of half cliffs a road is tried along,
int const FOOT_AWAY = 2;			// so many cells from the rim.
int const FOOT_END = 48;			// What an end on free ground costs, against a road to join.
int const LINK_REACH = 12;			// A road so near to the end of a coast way or a wall is joined.
int const LINK_MOST = 24;
int const SETTLED_REACH = 6;		// Houses and roads so near to a shore make it worth more.
int const SQUEEZED_REACH = 5;		// The same for rock behind it.
int const EDGE_RUN = 3;			// Cells a road goes on beyond the edge of the playable map.
int const LONELY = 6;				// Cells round a building without a road.

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}


bool Is_Modern_RoadNet(void)
{
	return(Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT);
}


Cell Beside(Cell const & cell, int side, int cells = 1)
{
	return(cell + Cell(Step(side).X * cells, Step(side).Y * cells));
}


int Copies(void)
{
	return(RMGSymmetry::Copy_Count(Symmetry()));
}


bool Is_Set_There(int further, int pieces)
{
	return(IsometricTileTypeClass::FurtherSetCounts[further] >= pieces);
}


// Does one player get to another by a much shorter way than before, or at all where there was none?
bool Has_Shortcut(Travel const & before, Travel const & after)
{
	for (int from = 0; from < (int)before.Starts.size(); from++) {
		for (int to = from + 1; to < (int)before.Starts.size(); to++) {
			int const old = before.Between(from, to);
			int const now = after.Between(from, to);
			if ((old < 0 && now >= 0) || RMGWays::Is_Shortcut(old, now)) {
				return(true);
			}
		}
	}
	return(false);
}


// ---- The coast ways ----

struct CoastWay
{
	Kind Is = Kind::PATH;
	std::vector<Cell> Cells;		// of the way on the wall, on every side of the map
	std::vector<Cell> Links;		// of the roads at its ends
	std::vector<std::vector<Cell>> Sides;	// the same, for each side of a symmetric map by itself
	std::vector<Cell> Ends;			// where these begin, on the side that decides
};

struct Coast
{
	std::vector<RMGWays::Shore> Shores;
	std::vector<std::vector<RMGWays::Link>> Rows;
	std::vector<std::vector<RMGWays::Spot>> Spots;
};


// Is this a shore of a lake or the sea, from the plain set? Piece is its number, counted from 0.
bool Is_Plain_Shore(Cell const & cell, int & piece)
{
	if (!My_In_Radar(cell)) {
		return(false);
	}
	WaterBodyType const body = MapRegionClass::Get_Cell_Data(cell).WaterBody;
	piece = (int)Map[cell].ITType - (int)IsometricTileTypeClass::ShorePieces;
	return(piece >= 0 && piece < RMGWays::SHORE_PIECES && (body == WATER_BODY_LAKE || body == WATER_BODY_SEA));
}


// Is this very piece here as a whole?
bool Is_Whole(Cell const & at, int piece)
{
	int const width = RMGWays::SHORES[piece].Width;
	for (int i = 0; i < width * RMGWays::SHORES[piece].Height; i++) {
		int other;
		Cell const cell = at + Cell(i % width, i / width);
		if (!Is_Plain_Shore(cell, other) || other != piece || Map[cell].SubTile != i) {
			return(false);
		}
	}
	return(true);
}


// May a wall take the place of this cell of a shore? Not before a boathouse. On a symmetric map its copies count as well.
bool Is_Free_Shore(Cell const & cell, std::vector<Cell> const & starts)
{
	for (int copy = 0; copy < Copies(); copy++) {
		Cell const place = Copy_Of(cell, 1, 1, copy);
		int piece;
		if (!Is_Plain_Shore(place, piece) || !Map.In_Local_Radar(place) || Nearest(place, starts) <= RMGWays::WAY_FROM_START || RMG_Is_Waterfront(place)) {
			return(false);
		}
		CellClass const & ground = Map[place];
		if (ground.Overlay != OVERLAY_NONE || ground.Smudge != SMUDGE_NONE || ground.Cell_Occupier() != NULL || ground.IsUnderBridge || ground.IsBridgeDeck || ground.Height != Map[cell].Height) {
			return(false);
		}
	}
	return(true);
}


RMGWays::Spot Look_At_Shore(RMGWays::Shore const & shore, std::vector<Cell> const & starts)
{
	RMGWays::ShorePiece const & piece = RMGWays::SHORES[shore.Piece];
	RMGWays::Spot spot;
	spot.IsStraight = RMGWays::Is_Straight(shore.Piece);
	spot.IsCorner = RMGWays::Is_Corner(shore.Piece);
	spot.IsFree = true;
	for (int i = 0; i < piece.Width * piece.Height && spot.IsFree; i++) {
		spot.IsFree = Is_Free_Shore(Cell(shore.X + i % piece.Width, shore.Y + i / piece.Width), starts);
	}
	if (!spot.IsFree) {
		return(spot);
	}
	for (int i = 0; i < piece.Count; i++) {
		Cell const way(shore.X + piece.Way[i].X, shore.Y + piece.Way[i].Y);
		for (int side = 0; side < SIDES && !spot.IsSqueezed; side++) {
			for (int away = 1; away <= SQUEEZED_REACH; away++) {
				Cell const behind = Beside(way, side, away);
				if (!My_In_Radar(behind) || Map[behind].Is_Tile_With_Water()) {
					break;
				}
				if (Map[behind].Land_Type() == LAND_ROCK) {
					spot.IsSqueezed = true;
					break;
				}
			}
		}
	}
	Cell const way(shore.X + piece.Way[0].X, shore.Y + piece.Way[0].Y);
	for (int y = -SETTLED_REACH; y <= SETTLED_REACH && !spot.IsSettled; y++) {
		for (int x = -SETTLED_REACH; x <= SETTLED_REACH && !spot.IsSettled; x++) {
			Cell const other = way + Cell(x, y);
			spot.IsSettled = My_In_Radar(other) && (Map[other].Land_Type() == LAND_ROAD || Map[other].Cell_Building() != NULL);
		}
	}
	return(spot);
}


// The shore piece of the plain set that lies on this cell, or only the half of it, where it can be cut in two.
RMGWays::Shore Shore_At(Cell const & cell, bool is_half)
{
	int piece;
	Is_Plain_Shore(cell, piece);
	int const width = RMGWays::SHORES[piece].Width;
	RMGWays::Shore const whole = {piece, cell.X - Map[cell].SubTile % width, cell.Y - Map[cell].SubTile / width};
	if (!is_half || !RMGWays::Is_Straight(piece) || RMGWays::Is_Single(piece)) {
		return(whole);
	}
	std::array<RMGWays::Shore, 2> const halves = RMGWays::Halves_Of(whole);
	bool const is_second = halves[1].X > whole.X ? cell.X >= halves[1].X : cell.Y >= halves[1].Y;
	return(halves[is_second ? 1 : 0]);
}


/*
 * The shores on the other sides of a symmetric map were cut into pieces for themselves. A wall that takes their place too can
 * only begin and end where these meet, or in the middle of a straight one, and none may reach out from under it.
 */
void Look_At_Other_Sides(Coast & coast)
{
	struct Seat
	{
		int Row = -1;
		int Place = 0;
	};
	auto for_all_cells = [](RMGWays::Shore const & shore, auto && what) {
		int const width = RMGWays::SHORES[shore.Piece].Width;
		for (int i = 0; i < width * RMGWays::SHORES[shore.Piece].Height; i++) {
			what(Cell(shore.X + i % width, shore.Y + i / width));
		}
	};

	std::vector<Seat> seats((size_t)MapCellStride * MapCellStride);
	for (int row = 0; row < (int)coast.Rows.size(); row++) {
		for (int place = 0; place < (int)coast.Rows[row].size(); place++) {
			for_all_cells(coast.Shores[coast.Rows[row][place].Of], [&](Cell const & cell) { seats[Index(cell)] = {row, place}; });
		}
	}
	for (int row = 0; row < (int)coast.Rows.size(); row++) {
		std::vector<RMGWays::Spot> & spots = coast.Spots[row];
		for (int place = 0; place < (int)spots.size(); place++) {
			for (int copy = 1; copy < Copies() && spots[place].IsFree; copy++) {
				for_all_cells(coast.Shores[coast.Rows[row][place].Of], [&](Cell const & cell) {
					int first = place;
					int last = place;
					for_all_cells(Shore_At(Copy_Of(cell, 1, 1, copy), true), [&](Cell const & other) {
						Cell const back = Copy_Of(other, 1, 1, copy);
						if (!My_In_Radar(back) || seats[Index(back)].Row != row) {
							spots[place].IsFree = false;
							return;
						}
						first = std::min(first, seats[Index(back)].Place);
						last = std::max(last, seats[Index(back)].Place);
					});
					for (int seam = first + 1; seam <= last; seam++) {
						spots[seam].IsTied = true;
					}
				});
			}
		}
	}
}


void Find_Coast(Coast & coast, std::vector<Cell> const & starts)
{
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		int piece;
		if (Is_Plain_Shore(cptr->CellID, piece) && cptr->SubTile == 0 && Is_Whole(cptr->CellID, piece)) {
			coast.Shores.push_back({piece, cptr->CellID.X, cptr->CellID.Y});
		}
	}
	coast.Rows = RMGWays::Rows_Of(coast.Shores);
	for (std::vector<RMGWays::Link> const & row : coast.Rows) {
		std::vector<RMGWays::Spot> spots;
		for (RMGWays::Link const & link : row) {
			spots.push_back(Look_At_Shore(coast.Shores[link.Of], starts));
		}
		coast.Spots.push_back(spots);
	}
	Look_At_Other_Sides(coast);
}


// The cells of a stretch of shore on a copy of the map: all of them, or only those of the way, from its one end to the other.
std::vector<Cell> Cells_Of_Stretch(Coast const & coast, RMGWays::Stretch const & stretch, int copy, bool is_way)
{
	std::vector<Cell> cells;
	for (int i = stretch.From; i <= stretch.To; i++) {
		RMGWays::Shore const & shore = coast.Shores[coast.Rows[stretch.Row][i].Of];
		RMGWays::ShorePiece const & piece = RMGWays::SHORES[shore.Piece];
		int const count = is_way ? piece.Count : piece.Width * piece.Height;
		for (int n = 0; n < count; n++) {
			Offset const at = is_way ? piece.Way[coast.Rows[stretch.Row][i].IsBack ? count - 1 - n : n] : Offset{n % piece.Width, n / piece.Width};
			cells.push_back(Copy_Of(Cell(shore.X + at.X, shore.Y + at.Y), 1, 1, copy));
		}
	}
	return(cells);
}


struct OldTile
{
	Cell At;
	int Tile;
	int SubTile;
};


/*
 * Lays the pieces of a coast way, on every side of the map. Gives the way's cells, and what was there before, in the order in
 * which it went.
 */
std::vector<Cell> Lay_Wall(Coast const & coast, RMGWays::Stretch const & stretch, Kind kind, std::vector<OldTile> & old)
{
	int const first = HalfCliff::FURTHER_SETS[kind == Kind::PATH ? HalfCliff::FURTHER_SEA_PATHS : HalfCliff::FURTHER_SEA_WALLS].FirstTile;
	std::vector<RMGWays::Link> const & row = coast.Rows[stretch.Row];
	std::vector<bool> is_straight;
	for (int i = stretch.From; i <= stretch.To; i++) {
		is_straight.push_back(RMGWays::Is_Straight(coast.Shores[row[i].Of].Piece));
	}
	std::vector<RMGWays::WallPiece> const pieces = RMGWays::Pieces_Of(coast.Shores, row, stretch, RMGWays::Choose_Works(is_straight, Roll));
	auto lay = [&](Cell const & at, int tile, int piece) {
		int const width = RMGWays::SHORES[piece].Width;
		for (int n = 0; n < width * RMGWays::SHORES[piece].Height; n++) {
			Cell const cell = at + Cell(n % width, n / width);
			old.push_back({cell, (int)Map[cell].ITType, (int)Map[cell].SubTile});
			Set_Tile(cell, tile, n);
		}
	};

	std::vector<Cell> way;
	for (int copy = 0; copy < Copies(); copy++) {
		// Of a piece of this side that an end of the way cuts in two, the other half stays shore.
		std::vector<Cell> const cells = Cells_Of_Stretch(coast, stretch, copy, false);
		std::vector<RMGWays::Shore> loose;
		for (Cell const & cell : cells) {
			RMGWays::Shore const whole = Shore_At(cell, false);
			RMGWays::Shore const own = Shore_At(cell, true);
			if (own.Piece == whole.Piece || cell != Cell(own.X, own.Y)) {
				continue;
			}
			for (RMGWays::Shore const & half : RMGWays::Halves_Of(whole)) {
				if (std::find(cells.begin(), cells.end(), Cell(half.X, half.Y)) == cells.end()) {
					loose.push_back(half);
				}
			}
		}
		for (RMGWays::Shore const & half : loose) {
			lay(Cell(half.X, half.Y), IsometricTileTypeClass::ShorePieces + half.Piece, half.Piece);
		}

		for (int i = 0; i < (int)pieces.size(); i++) {
			RMGWays::WallPiece const & piece = pieces[i];
			RMGWays::ShorePiece const & own = RMGWays::SHORES[piece.On.Piece];
			int const twin = copy == 0 ? piece.On.Piece : RMGWays::Turned_Shore(piece.On.Piece, copy);
			bool const is_last = i + 1 == (int)pieces.size();
			int number = RMGWays::Work_Piece(twin, piece.Is);
			if (i == 0 || is_last) {
				number = RMGWays::End_Piece(twin, Turned(RMGWays::Side_Of_Link(piece.On, {0, piece.IsBack}, is_last), copy));
			}
			Cell const at = Copy_Of(Cell(piece.On.X, piece.On.Y), own.Width, own.Height, copy);
			lay(at, first + number, twin);
			for (int n = 0; n < RMGWays::SHORES[twin].Count; n++) {
				way.push_back(at + Cell(RMGWays::SHORES[twin].Way[n].X, RMGWays::SHORES[twin].Way[n].Y));
			}
		}
	}
	return(way);
}


// Adds anchor gates within reach of `center` for vehicular link stitching: buildings, bridges, and map-edge portals.
void Add_Anchor_Gates_Near(std::vector<Gate> & gates, Kind kind, Cell const & center, int reach, Travel const * travel, bool & out_has_edge)
{
	out_has_edge = false;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || building->Class->IsBridgeRepairHut) {
			continue;
		}
		Cell const at = building->Get_Coord().As_Cell();
		if (std::max(abs(at.X - center.X), abs(at.Y - center.Y)) > reach) {
			continue;
		}
		int const width = building->Class->Width();
		int const height = building->Class->Height();
		for (int y = -2; y <= height + 1; y++) {
			for (int x = -2; x <= width + 1; x++) {
				bool const is_side = (x == -2 || x == width + 1) != (y == -2 || y == height + 1);
				Cell const spot = at + Cell(x, y);
				if (is_side && My_In_Radar(spot) && (travel == NULL || travel->Is_Reached(spot))) {
					Add_Ends(gates, spot);
				}
			}
		}
	}
	int const min_x = std::max(0, center.X - reach);
	int const max_x = std::min((int)MapCellStride - 1, center.X + reach);
	int const min_y = std::max(0, center.Y - reach);
	int const max_y = std::min((int)MapCellStride - 1, center.Y + reach);
	for (int y = min_y; y <= max_y; y++) {
		for (int x = min_x; x <= max_x; x++) {
			Cell const cell(x, y);
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
				continue;
			}
			CellClass const & ground = Map[cell];
			if (Overlay_Is_Any_Low_Bridge(ground.Overlay) && Low_Bridge_Family(ground.Overlay) != LowBridgeFamily::Wide && ground.OverlayData == 0
				&& (kind != Kind::WIDE || Low_Bridge_Family(ground.Overlay) == LowBridgeFamily::Narrow)) {
				bool const is_x = Low_Bridge_Is_EW(ground.Overlay);
				for (int const side : {is_x ? WEST : NORTH, is_x ? EAST : SOUTH}) {
					Cell const head = Beside(cell, side);
					if (My_In_Radar(head) && !Overlay_Is_Any_Low_Bridge(Map[head].Overlay) && (travel == NULL || travel->Is_Reached(head))) {
						Add_Open(gates, head, side);
					}
				}
			}
			for (int side = 0; side < SIDES; side++) {
				Cell const out = Beside(cell, side, EDGE_RUN);
				if (!Map.In_Local_Radar(Beside(cell, side)) && My_In_Radar(out) && (travel == NULL || travel->Is_Reached(cell))) {
					int const wide = Cells_Wide(kind);
					if (wide == 1 || (My_In_Radar(out + Cell(1, 0)) && My_In_Radar(out + Cell(0, 1)) && My_In_Radar(out + Cell(1, 1)))) {
						Add_Ends(gates, out, Bit(Opposite(side)));
						out_has_edge = true;
					}
				}
			}
		}
	}
}


/*
 * The road that leads away from an end of a coast way: to a road close by, or (legacy/footpath) out to open ground that every player reaches.
 */
bool Plan_Link(Kind kind, Cell const & end, int inland, Travel const & travel, std::vector<Cell> const & keep_off, Plan & plan)
{
	Cell const first = Beside(end, inland);
	if (!My_In_Radar(first) || Map[first].Height != Map[end].Height || Map[first].Ramp != RAMP_NONE) {
		return(false);
	}
	bool const modern_vehicular = Is_Modern_RoadNet() && kind != Kind::PATH;
	int const reach = modern_vehicular ? 20 : LINK_REACH;
	Order order;
	order.Is = kind;
	order.KeepOff = keep_off;
	order.Least = 2;
	order.Most = modern_vehicular ? 32 : LINK_MOST;
	order.AllowWaterBridges = modern_vehicular;
	Add_Open(order.From, first, inland);

	std::vector<Cell> roads = Roads_In(Rect(first.X - reach, first.Y - reach, 2 * reach + 1, 2 * reach + 1));
	roads.erase(std::remove_if(roads.begin(), roads.end(), [&](Cell const & road) { return(!travel.Is_Reached(road)); }), roads.end());
	Add_Joints(order.To, kind, roads);
	Add_Beside_Roads(order.To, kind, roads);
	if (!order.To.empty() && Plan_Road(order, plan)) {
		return(true);
	}

	if (modern_vehicular) {
		// Vehicular links never terminate in open ground: try valid anchors (buildings, bridges, map edge), else lay nothing.
		return(Plan_To_Anchor(order, first, reach, travel, plan));
	}

	order.To.clear();
	int const away = Roll(3, 7);
	for (int y = -away; y <= away; y++) {
		for (int x = -away; x <= away; x++) {
			Cell const cell = first + Cell(x, y);
			int const inwards = x * Step(inland).X + y * Step(inland).Y;
			if (std::max(abs(x), abs(y)) == away && inwards >= 2 && travel.Is_Reached(cell)) {
				Add_Ends(order.To, cell);
			}
		}
	}
	return(Plan_Road(order, plan));
}


/*
 * Lays the ways along the sea and the lakes: the shore becomes a wall with a road or a footpath on it, from one straight piece
 * to another, and a road leads away from both ends.
 */
std::vector<CoastWay> Lay_Coast_Ways(void)
{
	std::vector<CoastWay> ways;
	bool const has_roads = Is_Set_There(HalfCliff::FURTHER_SEA_WALLS, HalfCliff::SEA_WALL_COUNT);
	if (!has_roads && !Is_Set_There(HalfCliff::FURTHER_SEA_PATHS, HalfCliff::SEA_WALL_COUNT)) {
		return(ways);
	}

	Travel before;
	before.Starts = Start_Cells();
	Coast coast;
	Find_Coast(coast, before.Starts);
	std::vector<RMGWays::Stretch> stretches;
	for (int row = 0; row < (int)coast.Rows.size(); row++) {
		RMGWays::Add_Stretches(stretches, row, coast.Spots[row], Roll);
	}
	std::stable_sort(stretches.begin(), stretches.end(), [](RMGWays::Stretch const & a, RMGWays::Stretch const & b) { return(a.Score > b.Score); });
	int const wanted = std::max(1, RMGWays::Ways_For_Coast((int)coast.Shores.size()) / Copies());
	if (stretches.empty()) {
		DebugString("[WAYS] coast: %d pieces of shore in %d rows, no room for a way\n", (int)coast.Shores.size(), (int)coast.Rows.size());
		return(ways);
	}

	before.Measure();
	Travel travel = before;
	std::vector<unsigned char> is_bad_end(coast.Shores.size());		// Ends without a way out.
	std::vector<Cell> laid;
	int tries = 0;
	int shortcuts = 0;
	for (RMGWays::Stretch const & stretch : stretches) {
		if ((int)ways.size() >= wanted || tries >= COAST_TRIES || shortcuts >= SHORTCUT_TRIES) {
			break;
		}
		std::vector<RMGWays::Link> const & row = coast.Rows[stretch.Row];
		RMGWays::Shore const & first = coast.Shores[row[stretch.From].Of];
		RMGWays::Shore const & last = coast.Shores[row[stretch.To].Of];
		if (is_bad_end[row[stretch.From].Of] != 0 || is_bad_end[row[stretch.To].Of] != 0) {
			continue;
		}

		// Far enough from the others, and from its own copies.
		std::vector<Cell> const own = Cells_Of_Stretch(coast, stretch, 0, true);
		std::vector<Cell> others = laid;
		for (int copy = 1; copy < Copies(); copy++) {
			std::vector<Cell> const cells = Cells_Of_Stretch(coast, stretch, copy, true);
			others.insert(others.end(), cells.begin(), cells.end());
		}
		if (std::any_of(own.begin(), own.end(), [&](Cell const & cell) { return(Nearest(cell, others) <= RMGWays::WAY_APART); })) {
			continue;
		}

		tries++;
		Kind const kind = !has_roads ? Kind::PATH : !Is_Set_There(HalfCliff::FURTHER_SEA_PATHS, HalfCliff::SEA_WALL_COUNT) ? Kind::NARROW : RMGWays::Choose_Coast_Kind(stretch.To - stretch.From + 1, Roll);
		Plan plans[2];
		if (!Plan_Link(kind, own.front(), RMGWays::Inland(first.Piece), travel, std::vector<Cell>(), plans[0])) {
			is_bad_end[row[stretch.From].Of] = 1;
			continue;
		}
		if (!Plan_Link(kind, own.back(), RMGWays::Inland(last.Piece), travel, Cells_Of(plans[0]), plans[1])) {
			is_bad_end[row[stretch.To].Of] = 1;
			continue;
		}

		CoastWay way;
		way.Is = kind;
		std::vector<OldTile> old;
		way.Cells = Lay_Wall(coast, stretch, kind, old);
		Travel after;
		after.Measure();
		if (Has_Shortcut(before, after)) {
			for (size_t i = old.size(); i > 0; i--) {
				Set_Tile(old[i - 1].At, old[i - 1].Tile, old[i - 1].SubTile);
			}
			shortcuts++;
			continue;
		}
		travel = after;
		for (OldTile const & tile : old) {
			MapRegionClass::CellData::Set_Inviolate(tile.At);
		}
		for (Cell const & cell : way.Cells) {
			for (int y = -2; y <= 2; y++) {
				for (int x = -2; x <= 2; x++) {
					RMG_Clear_Beach(cell + Cell(x, y));
				}
			}
		}
		way.Sides.resize(Copies());
		for (Plan const & plan : plans) {
			std::vector<Cell> const cells = Lay_Road(plan);
			if (!cells.empty()) {
				way.Links.insert(way.Links.end(), cells.begin(), cells.end());
				size_t const own = cells.size() / way.Sides.size();
				for (size_t copy = 0; copy < way.Sides.size(); copy++) {
					way.Sides[copy].insert(way.Sides[copy].end(), cells.begin() + own * copy, cells.begin() + own * (copy + 1));
				}
				way.Ends.push_back(cells.front());
			}
		}
		laid.insert(laid.end(), way.Cells.begin(), way.Cells.end());
		ways.push_back(way);
		DebugString("[WAYS] coast %s of %d pieces from %d,%d to %d,%d, score %d, its ends lead on for %d and %d cells\n", kind == Kind::PATH ? "path" : "road", stretch.To - stretch.From + 1,
			own.front().X, own.front().Y, own.back().X, own.back().Y, stretch.Score, plans[0].Length, plans[1].Length);
	}

	DebugString("[WAYS] coast: %d pieces of shore in %d rows, %d places, %d tried, %d ends without a way out, %d shortcuts, %d pairs of starts apart, %d of %d ways on each side\n", (int)coast.Shores.size(),
		(int)coast.Rows.size(), (int)stretches.size(), tries, (int)std::count(is_bad_end.begin(), is_bad_end.end(), (unsigned char)1), shortcuts,
		(int)std::count(before.Far.begin(), before.Far.end(), -1) / 2, (int)ways.size(), wanted);
	for (int from = 0; from < (int)before.Starts.size() && !ways.empty(); from++) {
		for (int to = from + 1; to < (int)before.Starts.size(); to++) {
			if (before.Between(from, to) != travel.Between(from, to)) {
				DebugString("[WAYS] start %d to start %d: %d before, %d now\n", from, to, before.Between(from, to), travel.Between(from, to));
			}
		}
	}
	return(ways);
}


/*
 * Keeps the woods, which are planted later, out of the narrow places between the ends of the coast ways and the starts next to
 * them. In open country a tank goes round a wood.
 */
void Keep_Ends_Open(std::vector<CoastWay> const & ways)
{
	int const NARROW = 3;		// Rock or water so near to the way makes a place narrow.

	if (ways.empty()) {
		return;
	}
	std::vector<Footing> footing = Look_At_Footing();
	for (CoastWay const & way : ways) {
		for (Cell const & cell : way.Cells) {
			footing[Index(cell)].IsOpen = false;		// Each end by itself, not along the wall to the other one.
		}
	}
	auto is_narrow = [&](Cell const & cell) {
		for (int y = -NARROW; y <= NARROW; y++) {
			for (int x = -NARROW; x <= NARROW; x++) {
				if (My_In_Radar(cell + Cell(x, y)) && !footing[Index(cell + Cell(x, y))].IsOpen) {
					return(true);
				}
			}
		}
		return(false);
	};

	int kept = 0;
	std::vector<Cell> const starts = Start_Cells();
	for (CoastWay const & way : ways) {
		for (Cell const & end : way.Ends) {
			std::vector<int> const distances = Distances_From(end, footing);
			Cell at = end;
			for (Cell const & start : starts) {
				if (distances[Index(start)] >= 0 && (at == end || distances[Index(start)] < distances[Index(at)])) {
					at = start;
				}
			}
			while (at != end) {
				bool const is_kept = is_narrow(at);
				kept += is_kept ? 1 : 0;
				Cell next = at;
				for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
					Cell const beside = Adjacent_Cell(at, (FacingType)dir);
					if (!My_In_Radar(beside) || !Is_Step(footing[Index(at)], footing[Index(beside)])) {
						continue;
					}
					for (int copy = 0; copy < Copies() && is_kept; copy++) {
						MapRegionClass::CellData::Set_Inviolate(Copy_Of(beside, 1, 1, copy));
					}
					if (distances[Index(beside)] >= 0 && distances[Index(beside)] < distances[Index(next)]) {
						next = beside;
					}
				}
				if (next == at) {
					break;
				}
				at = next;
			}
		}
	}
	DebugString("[WAYS] ends of the coast ways: %d cells of narrow ground kept open\n", kept);
}


// ---- Half cliffs ----

struct RimCell
{
	Cell At;
	int Piece;		// counted from 0, of the half cliff set
};


// The piece of the plain half cliff set on a cell.
int Half_Cliff_Piece(Cell const & cell)
{
	if (!My_In_Radar(cell) || IsometricTileTypeClass::HalfCliffSet == ISOTILE_INVALID) {
		return(NO_PIECE);
	}
	int const piece = (int)Map[cell].ITType - (int)IsometricTileTypeClass::HalfCliffSet;
	return(piece >= 0 && piece < HalfCliff::WALL_COPIES ? piece : NO_PIECE);
}


bool Is_Rim_Cell(Cell const & cell)
{
	int const piece = Half_Cliff_Piece(cell);
	return(piece != NO_PIECE && RMGWays::Is_Rim(piece, Map[cell].SubTile));
}


/*
 * The rims of the half plateaus, cell after cell, each one from ramp to ramp. At the corner that points to the viewer the rim
 * goes on across a stone at the foot.
 */
std::vector<std::vector<RimCell>> Find_Rims(void)
{
	auto is_foot_stone = [](Cell const & cell) {
		int const piece = Half_Cliff_Piece(cell);
		return(piece >= 11 && piece < 14);
	};
	auto neighbours = [&](Cell const & cell) {
		std::vector<Cell> cells;
		for (int side = 0; side < SIDES; side++) {
			if (Is_Rim_Cell(Beside(cell, side))) {
				cells.push_back(Beside(cell, side));
			}
		}
		if (is_foot_stone(Beside(cell, EAST)) && Is_Rim_Cell(cell + Cell(1, -1))) {
			cells.push_back(cell + Cell(1, -1));
		}
		if (is_foot_stone(Beside(cell, SOUTH)) && Is_Rim_Cell(cell + Cell(-1, 1))) {
			cells.push_back(cell + Cell(-1, 1));
		}
		return(cells);
	};

	std::vector<std::vector<RimCell>> rims;
	std::vector<unsigned char> is_used((size_t)MapCellStride * MapCellStride);
	for (int pass = 0; pass < 2; pass++) {
		// The rims with an end first, each from there; what is left goes round a whole plateau.
		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell cell = cptr->CellID;
			if (!Is_Rim_Cell(cell) || is_used[Index(cell)] != 0 || (pass == 0 && neighbours(cell).size() > 1)) {
				continue;
			}
			std::vector<RimCell> rim;
			for (bool is_more = true; is_more;) {
				is_used[Index(cell)] = 1;
				rim.push_back({cell, Half_Cliff_Piece(cell)});
				is_more = false;
				for (Cell const & next : neighbours(cell)) {
					if (is_used[Index(next)] == 0) {
						cell = next;
						is_more = true;
						break;
					}
				}
			}
			rims.push_back(rim);
		}
	}
	return(rims);
}


/*
 * Does a road run by here, on the rim or at the foot, with no more than one cell between? The cells of a road that is only
 * planned count as well.
 */
bool Is_Road_Near(RimCell const & rim, std::vector<Cell> const & planned)
{
	int const edge = RMGWays::Edge_Of(rim.Piece);
	int const feet = edge == SOUTH || edge == EAST ? 1 : 0;
	for (int foot = 0; foot <= feet; foot++) {
		Cell const from = foot == 0 ? rim.At : Beside(rim.At, edge);
		if (!Roads_In(Rect(from.X - 2, from.Y - 2, 5, 5)).empty() || (!planned.empty() && Nearest(from, planned) <= 2)) {
			return(true);
		}
	}
	return(false);
}


std::vector<RMGWays::RimSpot> Spots_Of(std::vector<RimCell> const & rim, std::vector<Cell> const & planned = std::vector<Cell>())
{
	std::vector<RMGWays::RimSpot> spots;
	for (RimCell const & cell : rim) {
		spots.push_back({RMGWays::Edge_Of(cell.Piece), Is_Road_Near(cell, planned)});
	}
	return(spots);
}


// Puts pieces of one cell in the place of one that is two cells long.
void Split_Edge(std::vector<RimCell> & rim, int at)
{
	int const edge = RMGWays::Edge_Of(rim[at].Piece);
	int const single = RMGWays::Single_Of(edge);
	if (rim[at].Piece == single) {
		return;
	}
	int const sub = Map[rim[at].At].SubTile;
	bool const is_x = edge == NORTH || edge == SOUTH;
	int const width = edge == WEST ? 1 : 2;
	Cell const start = rim[at].At - Cell(sub % width, sub / width);
	for (int half = 0; half < 2; half++) {
		Cell const place = start + (is_x ? Cell(half, 0) : Cell(0, half));
		Set_Tile(place, IsometricTileTypeClass::HalfCliffSet + single, 0);
		if (edge == SOUTH || edge == EAST) {
			Set_Tile(Beside(place, edge), IsometricTileTypeClass::HalfCliffSet + single, 1);
		}
		for (RimCell & cell : rim) {
			if (cell.At == place) {
				cell.Piece = single;
			}
		}
	}
}


// Puts a piece of the walls in the place of one of the half cliffs, all of its cells that are there.
void Set_Wall(Cell const & at, int piece, int wall)
{
	int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_RETAINING_WALLS].FirstTile;
	IsometricTileTypeClass * const type = IsometricTileTypes[IsometricTileTypeClass::HalfCliffSet + piece];
	if (!type->Load_Tile_Image() || type->Width <= 0) {
		return;
	}
	int const width = type->Width;
	int const cells = width * type->Height;
	int const sub = Map[at].SubTile;
	Cell const start = at - Cell(sub % width, sub / width);
	for (int n = 0; n < cells; n++) {
		Cell const cell = start + Cell(n % width, n / width);
		if (Half_Cliff_Piece(cell) == piece && Map[cell].SubTile == n) {
			Set_Tile(cell, first + wall, n);
		}
	}
}


// Turns the half cliffs by which a road runs into walls.
void Raise_Walls(void)
{
	if (!Is_Set_There(HalfCliff::FURTHER_RETAINING_WALLS, HalfCliff::RETAINING_WALL_COUNT)) {
		return;
	}
	int walls = 0;
	int cells = 0;
	int stairs = 0;
	int broken = 0;
	std::vector<std::vector<RimCell>> rims = Find_Rims();
	for (std::vector<RimCell> & rim : rims) {
		std::vector<RMGWays::Arc> const arcs = RMGWays::Arcs_Of(Spots_Of(rim));
		for (RMGWays::Arc const & arc : arcs) {
			Split_Edge(rim, arc.From);
			Split_Edge(rim, arc.To);

			// Stairs and fallen parts stand on the edges whose face is in sight, in pieces of one cell.
			std::vector<bool> is_face;
			for (int i = arc.From; i <= arc.To; i++) {
				int const edge = RMGWays::Edge_Of(rim[i].Piece);
				is_face.push_back(edge == SOUTH || edge == EAST);
			}
			std::vector<RMGWays::Work> const works = RMGWays::Choose_Works(is_face, Roll);
			for (int i = arc.From; i <= arc.To; i++) {
				if (works[i - arc.From] != RMGWays::Work::PLAIN) {
					Split_Edge(rim, i);
				}
			}

			for (int i = arc.From; i <= arc.To; i++) {
				if (Half_Cliff_Piece(rim[i].At) == NO_PIECE) {
					continue;		// The second cell of a piece that is done.
				}
				int const edge = RMGWays::Edge_Of(rim[i].Piece);
				RMGWays::Work const work = works[i - arc.From];
				int wall = rim[i].Piece;
				if (i == arc.From || i == arc.To) {
					// The wall goes on to where the next cell of the rim lies.
					Cell const next = rim[i == arc.From ? i + 1 : i - 1].At;
					bool const is_x = edge == NORTH || edge == SOUTH;
					bool const is_less = is_x ? next.X < rim[i].At.X : next.Y < rim[i].At.Y;
					wall = RMGWays::Wall_End(edge, is_x ? (is_less ? WEST : EAST) : (is_less ? NORTH : SOUTH));
				} else if (work != RMGWays::Work::PLAIN) {
					wall = RMGWays::Wall_Work(edge, work);
					(work == RMGWays::Work::STEPS ? stairs : broken)++;
				}
				Set_Wall(rim[i].At, rim[i].Piece, wall);
				if (i > arc.From && rim[i].At.X != rim[i - 1].At.X && rim[i].At.Y != rim[i - 1].At.Y) {
					Cell const stone(std::max(rim[i].At.X, rim[i - 1].At.X), std::max(rim[i].At.Y, rim[i - 1].At.Y));
					if (Half_Cliff_Piece(stone) != NO_PIECE) {
						Set_Wall(stone, Half_Cliff_Piece(stone), Half_Cliff_Piece(stone));
					}
				}
			}
			walls++;
			cells += arc.To - arc.From + 1;
			DebugString("[WAYS] wall of %d cells from %d,%d to %d,%d\n", arc.To - arc.From + 1, rim[arc.From].At.X, rim[arc.From].At.Y, rim[arc.To].At.X, rim[arc.To].At.Y);
		}
	}
	RMG_Renew_Half_Cliffs();
	DebugString("[WAYS] walls: %d of %d cells on %d rims, %d stairs, %d fallen\n", walls, cells, (int)rims.size(), stairs, broken);
}


/*
 * Lays roads along the foot of half cliffs, so that a map has walls: round a part of the plateau, a cell off its foot, and joined
 * to roads that lie near to its ends.
 */
void Lay_Foot_Roads(void)
{
	if (!Is_Set_There(HalfCliff::FURTHER_RETAINING_WALLS, HalfCliff::RETAINING_WALL_COUNT)) {
		return;
	}
	struct Foot
	{
		std::vector<Cell> Rim;		// the cells of a rim that the road follows
		int Of;				// the number of that rim
		int Turn;
	};
	auto away = [](Cell const & a, Cell const & b) { return(std::max(abs(a.X - b.X), abs(a.Y - b.Y))); };

	std::vector<std::vector<RimCell>> const rims = Find_Rims();
	std::vector<unsigned char> is_done(rims.size());
	std::vector<Foot> feet;
	for (int of = 0; of < (int)rims.size(); of++) {
		std::vector<RMGWays::RimSpot> const spots = Spots_Of(rims[of]);
		int const turn = Roll(0, 99);
		for (RMGWays::Arc const & part : RMGWays::Parts_Of(spots)) {
			if (!Is_Own_Half(rims[of][(part.From + part.To) / 2].At)) {
				continue;
			}
			// The walls that face the viewer first.
			Foot foot;
			foot.Of = of;
			foot.Turn = turn - 5 * RMGWays::Faces_In(spots, part);
			for (int i = part.From; i <= part.To; i++) {
				foot.Rim.push_back(rims[of][i].At);
			}
			feet.push_back(foot);
		}
	}
	std::stable_sort(feet.begin(), feet.end(), [](Foot const & a, Foot const & b) { return(a.Turn < b.Turn); });

	int const wanted = std::max(1, RMGWays::Roads_For_Map(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight) / Copies());
	int laid = 0;
	int tries = 0;
	for (Foot const & foot : feet) {
		if (laid >= wanted || tries >= FOOT_TRIES) {
			break;
		}
		if (is_done[foot.Of] != 0) {
			continue;
		}
		tries++;

		// The low ground two cells from the rim. A place at an end of it is dearer the farther along the rim it lies.
		Order order;
		order.Is = Roll(0, 2) == 0 ? Kind::PATH : Kind::NARROW;
		bool const modern_vehicular = Is_Modern_RoadNet() && order.Is != Kind::PATH;
		order.Least = RMGWays::FOOT_LEAST;
		int const count = (int)foot.Rim.size();
		for (Cell const & rim : foot.Rim) {
			for (int y = -FOOT_AWAY; y <= FOOT_AWAY; y++) {
				for (int x = -FOOT_AWAY; x <= FOOT_AWAY; x++) {
					Cell const cell = rim + Cell(x, y);
					if (!My_In_Radar(cell) || Map[cell].Height >= Map[rim].Height || Nearest(cell, foot.Rim) != FOOT_AWAY || std::find(order.Liked.begin(), order.Liked.end(), cell) != order.Liked.end()) {
						continue;
					}
					order.Liked.push_back(cell);
					if (!modern_vehicular) {
						int first = count;
						int last = 0;
						for (int i = 0; i < count; i++) {
							if (away(cell, foot.Rim[i]) == FOOT_AWAY) {
								first = std::min(first, i);
								last = i;
							}
						}
						if (last <= 2 * FOOT_AWAY) {
							Add_Ends(order.From, cell, ALL_SIDES, FOOT_END + 2 * last);
						}
						if (count - 1 - first <= 2 * FOOT_AWAY) {
							Add_Ends(order.To, cell, ALL_SIDES, FOOT_END + 2 * (count - 1 - first));
						}
					}
				}
			}
		}
		if (std::any_of(order.Liked.begin(), order.Liked.end(), [](Cell const & cell) { return(Map[cell].Land_Type() == LAND_ROAD); })) {
			continue;		// There is one already.
		}

		Order joined = order;
		bool has_edge = false;
		auto add_roads = [&](std::vector<Gate> & gates, Cell const & end) {
			int const reach = modern_vehicular ? 20 : LINK_REACH;
			std::vector<Cell> roads = Roads_In(Rect(end.X - reach, end.Y - reach, 2 * reach + 1, 2 * reach + 1));
			roads.erase(std::remove_if(roads.begin(), roads.end(), [&](Cell const & road) { return(away(road, end) >= away(road, foot.Rim[count / 2])); }), roads.end());
			Add_Joints(gates, order.Is, roads);
			Add_Beside_Roads(gates, order.Is, roads);
			if (modern_vehicular) {
				bool edge_here = false;
				Add_Anchor_Gates_Near(gates, order.Is, end, reach, NULL, edge_here);
				has_edge = has_edge || edge_here;
			}
		};
		add_roads(joined.From, foot.Rim.front());
		add_roads(joined.To, foot.Rim.back());
		order.Most = RMGWays::FOOT_MOST;
		joined.Most = RMGWays::FOOT_MOST + (modern_vehicular ? 24 : LINK_REACH);
		joined.MayLeave = has_edge;
		joined.AllowWaterBridges = modern_vehicular;
		Plan plan;
		if (modern_vehicular) {
			if (joined.From.empty() || joined.To.empty() || !Plan_Road(joined, plan)) {
				continue;
			}
		} else if (!Plan_Road(joined, plan) && !Plan_Road(order, plan)) {
			continue;
		}
		std::vector<Cell> const cells = Cells_Of(plan);
		int const along = RMGWays::Cells_Held(Spots_Of(rims[foot.Of], cells)) - RMGWays::Cells_Held(Spots_Of(rims[foot.Of]));
		if (along < RMGWays::WALL_LEAST) {
			continue;		// It would run by corners only, and get no wall.
		}
		if (Lay_Road(plan).empty()) continue;
		is_done[foot.Of] = 1;
		laid++;
		DebugString("[WAYS] %s of %d cells along the foot of a half cliff, for a wall of %d cells, from %d,%d to %d,%d\n", order.Is == Kind::PATH ? "path" : "road", plan.Length, along,
			plan.Pieces.front().X, plan.Pieces.front().Y, plan.Pieces.back().X, plan.Pieces.back().Y);
	}
	DebugString("[WAYS] %d parts of %d half cliffs long enough for a road, %d looked at, %d of %d roads laid along them\n", (int)feet.size(), (int)rims.size(), tries, laid, wanted);
}


// ---- Roads that join places ----

// Something a road leads to.
struct Place
{
	enum class What : unsigned char { VILLAGE, COAST, HOUSE, BRIDGE, EDGE, COUNT };
	What Is = What::VILLAGE;
	std::vector<Cell> Cells;		// where it is
	std::vector<Cell> Roads;		// what a road can join there
	std::vector<Gate> Heads;		// where one can begin
	int Net = 0;				// places with the same number are joined
};

char const * Name_Of(Place const & place)
{
	constexpr char const * NAMES[(int)Place::What::COUNT] = {"a village", "a coast way", "a house", "a bridge", "the edge"};
	return(NAMES[(int)place.Is]);
}


int Cells_Between(Place const & a, Place const & b)
{
	int least = INT_MAX;
	for (Cell const & cell : a.Cells) {
		least = std::min(least, Nearest(cell, b.Cells));
	}
	return(least);
}


// The villages: fields of road cells that hang together, those that are large enough. In the order of the map.
// When include_all_vehicular is set (modern RoadNet), every pre-existing RMGRoads (WIDE/NARROW) component
// (including compact hamlets from Generate_Rural_Areas) is registered regardless of size.
void Find_Villages(std::vector<Place> & places, bool include_all_vehicular = false)
{
	std::vector<unsigned char> is_seen((size_t)MapCellStride * MapCellStride);
	for (Cell const & first : Roads_In(Rect(0, 0, MapCellStride, MapCellStride))) {
		if (include_all_vehicular && Map[first].Is_Tile_Footpath()) continue;
		if (is_seen[Index(first)] != 0) {
			continue;
		}
		std::vector<Cell> roads(1, first);
		is_seen[Index(first)] = 1;
		for (size_t i = 0; i < roads.size(); i++) {
			Cell const cell = roads[i];
			for (Cell const & next : Roads_In(Rect(cell.X - 1, cell.Y - 1, 3, 3))) {
				if (include_all_vehicular && Map[next].Is_Tile_Footpath()) continue;
				if (is_seen[Index(next)] == 0) {
					is_seen[Index(next)] = 1;
					roads.push_back(next);
				}
			}
		}
		Road road;
		bool const is_bridge = Find_Road(first, road) && road.IsAtBridge;
		bool is_rmg_vehicular = false;
		if (include_all_vehicular && !is_bridge) {
			for (Cell const & c : roads) {
				Road r;
				if (Find_Road(c, r) && !r.IsAtBridge && (r.Is == Kind::WIDE || r.Is == Kind::NARROW)) {
					is_rmg_vehicular = true;
					break;
				}
			}
		}
		if (is_bridge || is_rmg_vehicular || (int)roads.size() >= RMGWays::VILLAGE_LEAST) {
			Place place;
			place.Is = is_bridge ? Place::What::BRIDGE : Place::What::VILLAGE;
			place.Roads = roads;
			places.push_back(place);
		}
	}
}


// The ends of the low bridges of one and two lanes, where a road can run up to the planks.
void Find_Bridges(std::vector<Place> & places)
{
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (!Overlay_Is_Any_Low_Bridge(cptr->Overlay) || Low_Bridge_Family(cptr->Overlay) == LowBridgeFamily::Wide || cptr->OverlayData != 0) {
			continue;
		}
		bool const is_two = Low_Bridge_Family(cptr->Overlay) == LowBridgeFamily::Narrow;
		bool const is_x = Low_Bridge_Is_EW(cptr->Overlay);
		for (int const side : {is_x ? WEST : NORTH, is_x ? EAST : SOUTH}) {
			Cell const head = Beside(cptr->CellID, side);
			if (!My_In_Radar(head) || Overlay_Is_Any_Low_Bridge(Map[head].Overlay)) {
				continue;
			}
			Place place;
			place.Is = Place::What::BRIDGE;
			place.Cells.push_back(head);
			Add_Open(place.Heads, head, side);
			if (is_two) {
				Add_Open(place.Heads, head + (is_x ? Cell(0, 1) : Cell(1, 0)), side);
			}
			places.push_back(place);
		}
	}
}


// Houses and works that stand by themselves, away from every road.
void Find_Lonely_Houses(std::vector<Place> & places)
{
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || building->Class->IsBridgeRepairHut) {
			continue;
		}
		Cell const at = building->Get_Coord().As_Cell();
		int const width = building->Class->Width();
		int const height = building->Class->Height();
		if (!My_In_Radar(at) || !Roads_In(Rect(at.X - LONELY, at.Y - LONELY, width + 2 * LONELY, height + 2 * LONELY)).empty()) {
			continue;
		}
		Place place;
		place.Is = Place::What::HOUSE;
		place.Cells.push_back(at);
		for (int y = -2; y <= height + 1; y++) {
			for (int x = -2; x <= width + 1; x++) {
				bool const is_side = (x == -2 || x == width + 1) != (y == -2 || y == height + 1);
				if (is_side) {
					Add_Ends(place.Heads, at + Cell(x, y));
				}
			}
		}
		places.push_back(place);
	}
}


// The edge of the playable map: a road runs out of it.
void Find_Edge(std::vector<Place> & places)
{
	Place place;
	place.Is = Place::What::EDGE;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!Map.In_Local_Radar(cell)) {
			continue;
		}
		for (int side = 0; side < SIDES; side++) {
			if (!Map.In_Local_Radar(Beside(cell, side)) && My_In_Radar(Beside(cell, side, EDGE_RUN))) {
				place.Cells.push_back(cell);
				Add_Ends(place.Heads, Beside(cell, side, EDGE_RUN), Bit(Opposite(side)));
			}
		}
	}
	places.push_back(place);
}


std::vector<Gate> Gates_Of(Place const & place, Kind kind)
{
	std::vector<Gate> gates = place.Heads;
	// A single lane can leave either plank. Two lanes must start at the first plank of a two-lane deck.
	if (kind == Kind::WIDE) {
		std::erase_if(gates, [](Gate const & gate) {
			if (gate.Is != Gate::What::OPEN) return(false);
			Cell const at = Beside(Cell(gate.X, gate.Y), Opposite(gate.Side));
			return(My_In_Radar(at) && Overlay_Is_Any_Low_Bridge(Map[at].Overlay)
				&& (Low_Bridge_Family(Map[at].Overlay) == LowBridgeFamily::Single || Map[at].OverlayData != 0));
		});
	}
	Add_Joints(gates, kind, place.Roads);
	Add_Beside_Roads(gates, kind, place.Roads);
	return(gates);
}


// Joins two places. Gives how long the road is, 0 without one.
int Join(Place const & from, Place const & to, int cells)
{
	Order order;
	order.Is = RMGWays::Choose_Kind(cells, Roll);
	order.From = Gates_Of(from, order.Is);
	order.To = Gates_Of(to, order.Is);
	order.Least = RMGWays::JOIN_LEAST;
	order.Most = RMGWays::JOIN_MOST;
	order.MayLeave = to.Is == Place::What::EDGE;
	Plan plan;
	if (!Plan_Road(order, plan)) {
		return(0);
	}
	if (Lay_Road(plan).empty()) return(0);
	DebugString("[WAYS] %s of %d cells from %s to %s, %d pieces from %d,%d to %d,%d\n", order.Is == Kind::PATH ? "path" : "road", plan.Length, Name_Of(from), Name_Of(to),
		(int)plan.Pieces.size(), plan.Pieces.front().X, plan.Pieces.front().Y, plan.Pieces.back().X, plan.Pieces.back().Y);
	return(plan.Length);
}


// Selects 2..4 symmetric map-edge highway portals via Find_Edge geometry (extending EDGE_RUN=3 cells past In_Local_Radar, bounded by My_In_Radar).
void Find_Edge_Portals(std::vector<Place> & places, int wanted_portals)
{
	struct EdgeSpot
	{
		Cell Inside;
		Cell Outside;
		int Side = NORTH;
		int Score = 0;
	};

	std::vector<Cell> const starts = Start_Cells();
	std::vector<Cell> inland_centers;
	for (Place const & p : places) {
		if (!p.Cells.empty()) {
			inland_centers.push_back(p.Cells[p.Cells.size() / 2]);
		}
	}

	auto is_edge_open = [&](Cell const & cell, int side) {
		for (int step = 0; step <= EDGE_RUN; step++) {
			Cell const at = Beside(cell, side, step);
			if (!My_In_Radar(at)) return(false);
			CellClass const & g = Map[at];
			if ((!g.Is_Tile_Clear() && !g.Is_Tile_Ramp()) || g.Ramp > RAMP_SOUTH || g.Overlay != OVERLAY_NONE
				|| g.Smudge != SMUDGE_NONE || g.Cell_Occupier() != NULL || g.IsUnderBridge || g.IsBridgeDeck) {
				return(false);
			}
			if (step > 0 && g.Height != Map[cell].Height) return(false);
		}
		return(Nearest(cell, starts) > 8);
	};

	std::vector<EdgeSpot> all_spots;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!Map.In_Local_Radar(cell)) continue;
		for (int side = 0; side < SIDES; side++) {
			if (Map.In_Local_Radar(Beside(cell, side))) continue;
			if (!My_In_Radar(Beside(cell, side, EDGE_RUN))) continue;
			if (!is_edge_open(cell, side)) continue;
			all_spots.push_back({cell, Beside(cell, side, EDGE_RUN), side, 0});
		}
	}
	if (all_spots.empty()) return;

	int const copies = Copies();
	int const diag = RMGRoadNet::Map_Diagonal(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight);
	int const min_apart = std::max(24, diag / 4);

	std::vector<EdgeSpot> canonical;
	for (EdgeSpot spot : all_spots) {
		if (copies > 1 && !Is_Own_Half(spot.Inside)) continue;
		bool all_copies_ok = true;
		for (int copy = 1; copy < copies && all_copies_ok; copy++) {
			Cell const tc = Copy_Of(spot.Inside, 1, 1, copy);
			int const ts = Turned(spot.Side, copy);
			all_copies_ok = Map.In_Local_Radar(tc) && !Map.In_Local_Radar(Beside(tc, ts)) && is_edge_open(tc, ts);
		}
		if (!all_copies_ok) continue;
		int near_inland = inland_centers.empty() ? 0 : Nearest(spot.Inside, inland_centers);
		spot.Score = near_inland + Roll(0, 12);
		canonical.push_back(spot);
	}
	if (canonical.empty()) return;
	std::stable_sort(canonical.begin(), canonical.end(), [](EdgeSpot const & a, EdgeSpot const & b) {
		return(a.Score < b.Score);
	});

	int const canonical_wanted = std::max(1, (wanted_portals + copies - 1) / copies);
	std::vector<EdgeSpot> chosen;
	for (int pass = 0; pass < 2 && (int)chosen.size() < canonical_wanted; pass++) {
		for (EdgeSpot const & spot : canonical) {
			if ((int)chosen.size() >= canonical_wanted) break;
			bool ok = true;
			for (EdgeSpot const & prev : chosen) {
				if (pass == 0 && prev.Side == spot.Side) {
					ok = false;
					break;
				}
				for (int copy = 0; copy < copies && ok; copy++) {
					Cell const prev_c = Copy_Of(prev.Inside, 1, 1, copy);
					if (RMGRoadNet::Euclidean_Distance(spot.Inside.X, spot.Inside.Y, prev_c.X, prev_c.Y) < min_apart) {
						ok = false;
					}
				}
			}
			if (ok) chosen.push_back(spot);
		}
	}

	// Build a distinct portal Place for each chosen canonical spot and each of its symmetry copies.
	for (EdgeSpot const & root : chosen) {
		std::vector<Cell> emitted;
		for (int copy = 0; copy < copies; copy++) {
			Cell const center = Copy_Of(root.Inside, 1, 1, copy);
			int const side = Turned(root.Side, copy);
			if (std::find(emitted.begin(), emitted.end(), center) != emitted.end()) continue;
			emitted.push_back(center);

			Place portal;
			portal.Is = Place::What::EDGE;
			portal.Cells.push_back(center);
			for (EdgeSpot const & s : all_spots) {
				if (s.Side != side) continue;
				if (std::max(abs(s.Inside.X - center.X), abs(s.Inside.Y - center.Y)) <= 5) {
					Add_Ends(portal.Heads, s.Outside, Bit(Opposite(s.Side)));
				}
			}
			if (!portal.Heads.empty()) {
				places.push_back(portal);
			}
		}
	}
}


// Computes land + narrow-water-bridgeable component IDs so settlements across 2..8-cell rivers share a component.
std::vector<int> Compute_Bridgeable_Components(void)
{
	std::vector<Footing> const footing = Look_At_Footing();
	size_t const total = (size_t)MapCellStride * MapCellStride;
	std::vector<int> comp(total, -1);
	int next_comp = 0;
	std::vector<Cell> queue;

	for (int y = 0; y < (int)MapCellStride; y++) {
		for (int x = 0; x < (int)MapCellStride; x++) {
			Cell const start(x, y);
			int const idx = Index(start);
			if (comp[idx] >= 0 || !footing[idx].IsOpen || !Map.In_Local_Radar(start)) continue;
			comp[idx] = next_comp;
			queue.clear();
			queue.push_back(start);
			for (size_t qi = 0; qi < queue.size(); qi++) {
				Cell const cur = queue[qi];
				Footing const & fc = footing[Index(cur)];
				for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
					Cell const next = Adjacent_Cell(cur, (FacingType)dir);
					if (!My_In_Radar(next)) continue;
					int const nidx = Index(next);
					if (comp[nidx] >= 0) continue;
					if (Is_Step(fc, footing[nidx])) {
						comp[nidx] = next_comp;
						queue.push_back(next);
					}
				}
				// Allow hopping across cardinal narrow flat water (2..8 cells) to unite opposing banks.
				if (Map[cur].Ramp == RAMP_NONE && Map[cur].Is_Tile_Clear()) {
					int const level = Map[cur].Height;
					for (int side = 0; side < SIDES; side++) {
						Offset const st = Step(side);
						int water = 0;
						Cell probe = cur + Cell(st.X, st.Y);
						while (water < BRIDGE_WATER_MAX && My_In_Radar(probe) && Map[probe].Is_Tile_With_Water() && Map[probe].Height == level) {
							water++;
							probe = probe + Cell(st.X, st.Y);
						}
						if (water >= BRIDGE_WATER_MIN && water <= BRIDGE_WATER_MAX && My_In_Radar(probe)
							&& Map[probe].Height == level && Map[probe].Ramp == RAMP_NONE && footing[Index(probe)].IsOpen) {
							int const pidx = Index(probe);
							if (comp[pidx] < 0) {
								comp[pidx] = next_comp;
								queue.push_back(probe);
							}
						}
					}
				}
			}
			next_comp++;
		}
	}
	return(comp);
}


// Classifies a Place into an RMGRoadNet AnchorKind (towns with WIDE streets -> TOWN, compact hamlets -> HAMLET, etc.).
RMGRoadNet::AnchorKind Anchor_Kind_Of(Place const & place)
{
	switch (place.Is) {
	case Place::What::BRIDGE: return(RMGRoadNet::AnchorKind::BRIDGE);
	case Place::What::COAST: return(RMGRoadNet::AnchorKind::COAST);
	case Place::What::HOUSE: return(RMGRoadNet::AnchorKind::HOUSE);
	case Place::What::EDGE: return(RMGRoadNet::AnchorKind::PORTAL);
	case Place::What::VILLAGE:
	default:
		for (Cell const & c : place.Roads) {
			Road road;
			if (Find_Road(c, road) && road.Is == Kind::WIDE) {
				return(RMGRoadNet::AnchorKind::TOWN);
			}
			if (Map[c].Is_Tile_Paved_Road()) {
				return(RMGRoadNet::AnchorKind::TOWN);
			}
		}
		return(RMGRoadNet::AnchorKind::HAMLET);
	}
}


int Join_Modern(Place const & from, Place const & to, Kind preferred_kind, int max_length, std::vector<Cell> * laid = nullptr)
{
	Kind const kinds[2] = {preferred_kind, preferred_kind == Kind::WIDE ? Kind::NARROW : Kind::WIDE};
	int const attempts = preferred_kind == Kind::WIDE || from.Is == Place::What::BRIDGE || to.Is == Place::What::BRIDGE ? 2 : 1;
	for (int k = 0; k < attempts; k++) {
		Kind const kind = kinds[k];
		if (!Is_Kind_There(kind)) continue;
		Order order;
		order.Is = kind;
		order.From = Gates_Of(from, kind);
		order.To = Gates_Of(to, kind);
		if (kind == Kind::WIDE) {
			// Ensure 2-wide edge portal heads stay inside radar bounds.
			auto prune_wide = [](std::vector<Gate> & gates) {
				gates.erase(std::remove_if(gates.begin(), gates.end(), [](Gate const & g) {
					return(g.Is == Gate::What::END && (!My_In_Radar(Cell(g.X + 1, g.Y + 1)) || !My_In_Radar(Cell(g.X, g.Y))));
				}), gates.end());
			};
			prune_wide(order.From);
			prune_wide(order.To);
		}
		auto refused = [&](char const * why) {
			if (k + 1 == attempts && !from.Cells.empty() && !to.Cells.empty()) {
				DebugString("[ROADNET] refused %s at %d,%d to %s at %d,%d, %d lanes: %s\n", Name_Of(from),
					from.Cells.front().X, from.Cells.front().Y, Name_Of(to), to.Cells.front().X, to.Cells.front().Y, Cells_Wide(kind), why);
			}
		};
		if (order.From.empty() || order.To.empty()) {
			refused(order.From.empty() ? "no departure" : "no arrival");
			continue;
		}
		order.AlongCliffs = kind == Kind::NARROW;
		order.Least = 3;
		order.Most = max_length;
		order.MayLeave = (from.Is == Place::What::EDGE || to.Is == Place::What::EDGE);
		order.AllowWaterBridges = true;
		Plan plan;
		if (Plan_Road(order, plan)) {
			std::vector<Cell> const cells = Lay_Road(plan);
			if (cells.empty()) {
				refused("bridge rejected on laying");
				continue;
			}
			if (laid != nullptr) *laid = cells;
			DebugString("[ROADNET] %s of %d cells (%d bridges) from %s to %s, %d pieces from %d,%d to %d,%d\n",
				kind == Kind::WIDE ? "wide trunk" : "narrow road", plan.Length, (int)plan.Bridges.size(),
				Name_Of(from), Name_Of(to), (int)plan.Pieces.size(),
				plan.Pieces.front().X, plan.Pieces.front().Y, plan.Pieces.back().X, plan.Pieces.back().Y);
			return(plan.Length);
		}
		refused(plan.Refusal ? plan.Refusal : "no road set");
	}
	return(0);
}


/*
 * Modern cohesive vehicular road network planner (Definitive + Mended + !Session.IsWDT):
 * replaces the 1-3 road / 1 edge-exit limit with RMGRoadNet MST + 1-2 chordal loops and 2-4 symmetric edge portals.
 */
void Join_Places_RoadNet(std::vector<CoastWay> const & ways)
{
	std::vector<Place> places;
	Find_Villages(places, true);

	// The roads at both ends of a coast way are one place, for the way joins them. The field of road at one end alone is no village
	// beside it, and one that reaches further is joined to it already.
	std::vector<Place> coasts;
	for (CoastWay const & way : ways) {
		if (!RMGWays::Takes_Traffic(way.Is)) continue;
		for (std::vector<Cell> const & links : way.Sides) {
			if (links.empty()) continue;
			Place place;
			place.Is = Place::What::COAST;
			place.Roads = links;
			coasts.push_back(place);
		}
	}
	auto shared = [](Place const & place, Place const & coast) {
		return(std::count_if(place.Roads.begin(), place.Roads.end(), [&](Cell const & cell) { return(std::find(coast.Roads.begin(), coast.Roads.end(), cell) != coast.Roads.end()); }));
	};
	std::erase_if(places, [&](Place const & place) {
		return(place.Is == Place::What::VILLAGE && std::any_of(coasts.begin(), coasts.end(), [&](Place const & coast) { return(shared(place, coast) == (std::ptrdiff_t)place.Roads.size()); }));
	});
	std::vector<std::pair<int, int>> at_coast;
	int const villages = (int)places.size();
	for (Place const & coast : coasts) {
		for (int i = 0; i < villages; i++) {
			if (shared(places[i], coast) > 0) at_coast.push_back({(int)places.size(), i});
		}
		places.push_back(coast);
	}
	Find_Lonely_Houses(places);
	Find_Bridges(places);

	for (Place & place : places) {
		int const step = std::max(1, (int)place.Roads.size() / 60);
		for (int k = 0; k < (int)place.Roads.size(); k += step) {
			place.Cells.push_back(place.Roads[k]);
		}
	}

	int const wanted_portals = RMGRoadNet::Edge_Portal_Count(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, Symmetry());
	Find_Edge_Portals(places, wanted_portals);
	if (places.size() < 2) {
		return;
	}

	std::vector<int> const comp = Compute_Bridgeable_Components();
	auto place_component = [&](Place const & place) {
		for (Cell const & c : place.Cells) {
			if (My_In_Radar(c) && comp[Index(c)] >= 0) return(comp[Index(c)]);
			for (int y = -2; y <= 2; y++) {
				for (int x = -2; x <= 2; x++) {
					Cell const nb = c + Cell(x, y);
					if (My_In_Radar(nb) && comp[Index(nb)] >= 0) return(comp[Index(nb)]);
				}
			}
		}
		return(-1);
	};

	std::vector<RMGRoadNet::Anchor> anchors;
	anchors.reserve(places.size());
	for (int i = 0; i < (int)places.size(); i++) {
		Place const & place = places[i];
		long long sx = 0;
		long long sy = 0;
		for (Cell const & c : place.Cells) {
			sx += c.X;
			sy += c.Y;
		}
		int const cx = place.Cells.empty() ? 0 : (int)(sx / (long long)place.Cells.size());
		int const cy = place.Cells.empty() ? 0 : (int)(sy / (long long)place.Cells.size());
		RMGRoadNet::Anchor anchor;
		anchor.Id = i;
		anchor.Kind = Anchor_Kind_Of(place);
		anchor.X = cx;
		anchor.Y = cy;
		anchor.Component = place_component(place);
		anchor.IsCanonical = std::any_of(place.Cells.begin(), place.Cells.end(), Is_Own_Half);
		anchors.push_back(anchor);
	}

	int const diag = RMGRoadNet::Map_Diagonal(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight);
	int const max_len = RMGRoadNet::Max_Road_Length(diag);
	std::vector<RMGRoadNet::PlannedEdge> const planned = RMGRoadNet::Plan_Network(
		anchors, RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, Symmetry(), Symmetry_Sum());

	int const n_places = (int)places.size();
	int const copies = Copies();
	std::vector<std::array<int, 4>> const twins = RMGRoadNet::Resolve_Twins(anchors, Symmetry(), Symmetry_Sum());
	std::vector<int> laid_parent(n_places);
	std::vector<bool> comp_network(n_places, false);
	for (int i = 0; i < n_places; i++) {
		laid_parent[i] = i;
		if (places[i].Is == Place::What::EDGE || places[i].Is == Place::What::BRIDGE) {
			comp_network[i] = true;
		}
	}
	auto find_laid = [&](int x) {
		while (laid_parent[x] != x) {
			laid_parent[x] = laid_parent[laid_parent[x]];
			x = laid_parent[x];
		}
		return(x);
	};
	auto mark_laid_orbit = [&](int u, int v) {
		bool const connects_settlements = (places[u].Is != Place::What::HOUSE && places[v].Is != Place::What::HOUSE);
		for (int copy = 0; copy < copies; copy++) {
			int const tu = twins[u][copy];
			int const tv = twins[v][copy];
			if (tu >= 0 && tu < n_places && tv >= 0 && tv < n_places && tu != tv) {
				int const ru = find_laid(tu);
				int const rv = find_laid(tv);
				bool const net = comp_network[ru] || comp_network[rv] || connects_settlements;
				if (ru != rv) laid_parent[rv] = ru;
				comp_network[find_laid(tu)] = net;
			}
		}
	};

	for (auto const & [coast, village] : at_coast) {
		mark_laid_orbit(coast, village);
	}
	std::vector<int> by_coast(n_places);
	for (int i = 0; i < n_places; i++) {
		by_coast[i] = find_laid(i);
	}

	int laid = 0;
	int chords_laid = 0;

	// The roads laid so far, one entry for each side of a symmetric map, with a place each belongs to.
	struct LaidRoad
	{
		int At;
		std::vector<Cell> Cells;
	};
	std::vector<LaidRoad> laid_roads;
	std::vector<bool> has_road(n_places, false);

	// A place with the roads that lead there already, those of them on the side of another place. A house and a way out of the
	// map get one road of their own; the next one joins it, or it would begin on the other side of the house and lead on nowhere.
	auto with_roads = [&](int i, int towards) {
		int const REACH = 8;
		Place place = places[i];
		int const away = REACH + RMGRoadNet::Euclidean_Distance(anchors[i].X, anchors[i].Y, anchors[towards].X, anchors[towards].Y);
		for (LaidRoad const & road : laid_roads) {
			if (find_laid(road.At) != find_laid(i)) continue;
			for (Cell const & cell : road.Cells) {
				if (std::max(abs(cell.X - anchors[towards].X), abs(cell.Y - anchors[towards].Y)) <= away) place.Roads.push_back(cell);
			}
		}
		if (has_road[i] && (place.Is == Place::What::HOUSE || place.Is == Place::What::EDGE)) {
			place.Heads.clear();
		}
		return(place);
	};
	auto lay = [&](int from, Place const & start, Place const & goal, Kind kind) {
		std::vector<Cell> cells;
		if (Join_Modern(start, goal, kind, max_len, &cells) == 0) {
			return(std::vector<Cell>());
		}
		laid++;
		size_t const own = cells.size() / copies;
		for (int copy = 0; copy < copies; copy++) {
			laid_roads.push_back({twins[from][copy], std::vector<Cell>(cells.begin() + own * copy, cells.begin() + own * (copy + 1))});
			has_road[twins[from][copy]] = true;
		}
		cells.resize(own);
		return(cells);
	};
	auto join = [&](int from, int to, Kind kind) {
		// A loop within the net runs from place to place, else it would join itself.
		bool const is_loop = find_laid(from) == find_laid(to);
		if (lay(from, is_loop ? places[from] : with_roads(from, to), is_loop ? places[to] : with_roads(to, from), kind).empty()) {
			return(false);
		}
		for (int copy = 0; copy < copies; copy++) {
			has_road[twins[to][copy]] = true;
		}
		mark_laid_orbit(from, to);
		return(true);
	};

	std::vector<RMGRoadNet::PlannedEdge> between_houses;
	std::vector<RMGRoadNet::PlannedEdge> without_way;
	for (RMGRoadNet::PlannedEdge const & edge : planned) {
		if (by_coast[edge.From] == by_coast[edge.To]) {
			continue;
		}
		if (places[edge.From].Is == Place::What::HOUSE && places[edge.To].Is == Place::What::HOUSE) {
			between_houses.push_back(edge);
			continue;
		}
		if (join(edge.From, edge.To, edge.RoadKind)) {
			if (edge.IsChord) chords_laid++;
		} else if (!edge.IsChord) {
			without_way.push_back(edge);
		}
	}

	// Where a planned road found no way, its places look for one to the nearest places of the network, or to a road that already
	// leads there. All of these are the goals of one search. Roads laid here may open a way for others, so there are two rounds.
	constexpr int ROAD_REACH = 48;
	int retried = 0;
	int retried_laid = 0;
	auto retry = [&](int place, int tried) {
		if (copies > 1 && !anchors[place].IsCanonical) {
			return(false);
		}
		std::vector<int> nets(n_places);
		std::vector<bool> in_net(n_places);
		for (int i = 0; i < n_places; i++) {
			nets[i] = find_laid(i);
			in_net[i] = comp_network[nets[i]];
		}
		std::vector<int> const goals = RMGRoadNet::Next_Places(anchors, nets, in_net, place, tried, max_len);
		// An isolated group may still be near the middle of a long road. Check that road even if both towns are out of reach.
		Place target;
		if (!goals.empty()) target = places[goals[0]];
		std::vector<std::pair<int, std::vector<Cell>>> reached;		// what lies where, to tell afterwards which was taken
		for (int goal : goals) {
			Place const & at = places[goal];
			if (goal != goals.front()) {
				target.Roads.insert(target.Roads.end(), at.Roads.begin(), at.Roads.end());
				target.Heads.insert(target.Heads.end(), at.Heads.begin(), at.Heads.end());
				if (at.Is == Place::What::EDGE) target.Is = at.Is;
			}
			std::vector<Cell> cells = at.Cells;
			cells.insert(cells.end(), at.Roads.begin(), at.Roads.end());
			for (Gate const & gate : at.Heads) cells.push_back(Cell(gate.X, gate.Y));
			reached.push_back({goal, cells});
		}
		for (LaidRoad const & road : laid_roads) {
			if (nets[road.At] == nets[place] || !in_net[road.At]) continue;
			std::vector<Cell> cells;
			for (Cell const & cell : road.Cells) {
				if (std::max(abs(cell.X - anchors[place].X), abs(cell.Y - anchors[place].Y)) <= ROAD_REACH) cells.push_back(cell);
			}
			target.Roads.insert(target.Roads.end(), cells.begin(), cells.end());
			if (!cells.empty()) reached.push_back({road.At, cells});
		}

		if (reached.empty()) return(false);
		if (goals.empty()) target.Cells = {target.Roads.front()};
		retried++;
		int const nearest_goal = reached.front().first;
		std::vector<Cell> const cells = lay(place, with_roads(place, nearest_goal), target, RMGRoadNet::Edge_Road_Kind(anchors[place].Kind, anchors[nearest_goal].Kind));
		if (cells.empty()) {
			return(false);
		}
		int nearest = INT_MAX;
		int joined = nearest_goal;
		for (auto const & [at, there] : reached) {
			for (Cell const & cell : there) {
				int const away = std::max(abs(cell.X - cells.back().X), abs(cell.Y - cells.back().Y));
				if (away < nearest) {
					nearest = away;
					joined = at;
				}
			}
		}
		mark_laid_orbit(place, joined);
		// Its goals belonged to the network, so it does now.
		for (int copy = 0; copy < copies; copy++) {
			comp_network[find_laid(twins[place][copy])] = true;
		}
		retried_laid++;
		return(true);
	};
	for (int round = 0; round < 2 && !without_way.empty(); round++) {
		int const before = retried_laid;
		for (auto edge = without_way.begin(); edge != without_way.end();) {
			int const from = edge->From;
			int const to = edge->To;
			if (find_laid(from) != find_laid(to)) {
				bool const is_from_in = comp_network[find_laid(from)];
				bool const is_to_in = comp_network[find_laid(to)];
				if (!is_from_in) retry(from, to);
				if (!is_to_in) retry(to, from);
				if (is_from_in && is_to_in && !retry(from, to)) retry(to, from);
			}
			bool const is_done = comp_network[find_laid(from)] && comp_network[find_laid(to)];
			edge = is_done ? without_way.erase(edge) : edge + 1;
		}
		if (retried_laid == before) {
			break;
		}
	}

	// Ensure every pre-existing village/hamlet, and every shore road, not yet linked into a multi-settlement network or map-edge portal
	// (including hamlets that only linked to an adjacent lonely house) actively links into the network or edge.
	auto is_settled = [&](Place const & place) {
		Road road;
		return(place.Is == Place::What::VILLAGE
			|| (place.Is == Place::What::COAST && !place.Roads.empty() && Find_Road(place.Roads.front(), road) && road.Is != Kind::PATH));
	};
	int hamlet_rescues = 0;
	std::vector<Place> fallback_edge;
	for (int i = 0; i < n_places; i++) {
		if (!is_settled(places[i]) || comp_network[find_laid(i)]) continue;
		if (copies > 1 && !anchors[i].IsCanonical) continue;

		// Build candidate non-house targets sorted by distance (preferring already-connected network anchors and portals).
		struct RescueCand { int Idx; int Score; };
		std::vector<RescueCand> cands;
		for (int j = 0; j < n_places; j++) {
			if (j == i || places[j].Is == Place::What::HOUSE || find_laid(j) == find_laid(i)) continue;
			if (anchors[i].Component >= 0 && anchors[j].Component >= 0 && anchors[i].Component != anchors[j].Component) continue;
			int const d = RMGRoadNet::Euclidean_Distance(anchors[i].X, anchors[i].Y, anchors[j].X, anchors[j].Y);
			if (d < 4 || d > max_len) continue;
			int const bonus = (comp_network[find_laid(j)] ? 0 : 25) + (places[j].Is == Place::What::EDGE ? 10 : 0);
			cands.push_back({j, d + bonus});
		}
		std::stable_sort(cands.begin(), cands.end(), [](RescueCand const & a, RescueCand const & b) {
			if (a.Score != b.Score) return(a.Score < b.Score);
			return(a.Idx < b.Idx);
		});

		bool connected = false;
		int const max_tries = std::min((int)cands.size(), 6);
		for (int t = 0; t < max_tries && !connected; t++) {
			int const j = cands[t].Idx;
			Kind const rkind = RMGRoadNet::Edge_Road_Kind(anchors[i].Kind, anchors[j].Kind);
			if (join(i, j, rkind)) {
				hamlet_rescues++;
				connected = true;
			}
		}
		if (!connected) {
			if (fallback_edge.empty()) {
				Find_Edge(fallback_edge);
			}
			if (!fallback_edge.empty() && Join_Modern(places[i], fallback_edge[0], Kind::NARROW, max_len) > 0) {
				laid++;
				hamlet_rescues++;
				for (int copy = 0; copy < copies; copy++) {
					int const ti = twins[i][copy];
					if (ti >= 0 && ti < n_places) comp_network[find_laid(ti)] = true;
				}
			}
		}
	}

	// Give a chain with no road a way in before working along it. Never lay a road between two cut-off houses.
	int const limit = retried + 4;
	for (auto const & edge : between_houses) {
		if (retried >= limit) break;
		if (!comp_network[find_laid(edge.From)] && !comp_network[find_laid(edge.To)]) {
			if (!retry(edge.From, edge.To)) retry(edge.To, edge.From);
		}
	}

	// Lone houses are joined outwards from the network. Two of them cut off from it get no road between them, as it would lead nowhere.
	bool is_growing = true;
	while (is_growing) {
		is_growing = false;
		for (auto edge = between_houses.begin(); edge != between_houses.end();) {
			if (!comp_network[find_laid(edge->From)] && !comp_network[find_laid(edge->To)]) {
				++edge;
				continue;
			}
			if (join(edge->From, edge->To, edge->RoadKind)) {
				if (edge->IsChord) chords_laid++;
				is_growing = true;
			}
			edge = between_houses.erase(edge);
		}
	}

	DebugString("[ROADNET] %d anchors (%d portals wanted), %d planned edges, %d laid (%d chordal loops, %d of %d on another try, %d hamlet rescues), %d between cut-off houses left out, diag=%d max_len=%d\n",
		(int)anchors.size(), wanted_portals, (int)planned.size(), laid, chords_laid, retried_laid, retried, hamlet_rescues, (int)between_houses.size(), diag, max_len);
	int reached = 0;
	int cells = 0;
	for (int i = 0; i < n_places; i++) reached += comp_network[find_laid(i)] ? 1 : 0;
	for (LaidRoad const & road : laid_roads) cells += (int)road.Cells.size();
	DebugString("[ROADNET] %d of %d places are on the network, %d cells of road\n", reached, n_places, cells);
}


/*
 * Joins the places of the map that lie near to each other, villages first. On a symmetric map a road has copies, so one of its
 * places lies on the side that decides for the others.
 */
void Join_Places(int wanted, std::vector<CoastWay> const & ways)
{
	if (Is_Modern_RoadNet()) {
		Join_Places_RoadNet(ways);
		return;
	}
	constexpr int WAIT[(int)Place::What::COUNT] = {0, 10, 25, 30, 45};		// How much later a place's turn comes.
	struct Pair
	{
		int From;
		int To;
		int Cells;
		int Order;
	};

	std::vector<Place> places;
	Find_Villages(places);
	for (CoastWay const & way : ways) {
		Place place;
		place.Is = Place::What::COAST;
		place.Roads = way.Links;
		places.push_back(place);
	}
	Find_Lonely_Houses(places);
	Find_Bridges(places);
	Find_Edge(places);

	auto is_own = [](Place const & place) { return(std::any_of(place.Cells.begin(), place.Cells.end(), Is_Own_Half)); };
	std::vector<Pair> pairs;
	for (int i = 0; i < (int)places.size(); i++) {
		places[i].Net = i;
		// A few cells of a large place tell where it is.
		int const step = std::max(1, (int)places[i].Roads.size() / 60);
		for (int k = 0; k < (int)places[i].Roads.size(); k += step) {
			places[i].Cells.push_back(places[i].Roads[k]);
		}
	}
	for (int i = 0; i < (int)places.size(); i++) {
		for (int k = i + 1; k < (int)places.size(); k++) {
			bool const is_edge = places[k].Is == Place::What::EDGE;
			if ((is_edge && places[i].Is != Place::What::VILLAGE && places[i].Is != Place::What::COAST) || (!is_own(places[i]) && (is_edge || !is_own(places[k])))) {
				continue;
			}
			int const cells = Cells_Between(places[i], places[k]);
			if (cells <= RMGWays::JOIN_REACH) {
				pairs.push_back({i, k, cells, Roll(0, 60) + WAIT[(int)places[i].Is] + WAIT[(int)places[k].Is]});
			}
		}
	}
	std::stable_sort(pairs.begin(), pairs.end(), [](Pair const & a, Pair const & b) { return(a.Order < b.Order); });

	int laid = 0;
	int tries = 0;
	bool is_out = false;
	for (Pair const & pair : pairs) {
		Place & from = places[pair.From];
		Place & to = places[pair.To];
		bool const is_edge = to.Is == Place::What::EDGE;
		if (laid >= wanted || tries >= JOIN_TRIES) {
			break;
		}
		if (from.Net == to.Net || (is_edge && is_out)) {
			continue;
		}
		tries++;
		if (Join(from, to, pair.Cells) == 0) {
			continue;
		}
		laid++;
		is_out = is_out || is_edge;
		int const old = to.Net;
		for (Place & place : places) {
			if (!is_edge && place.Net == old) {
				place.Net = from.Net;
			}
		}
	}
	DebugString("[WAYS] %d places, %d pairs near to each other, %d looked at, %d of %d roads laid\n", (int)places.size(), (int)pairs.size(), tries, laid, wanted);
}

}


bool RMGRoads::Plan_To_Anchor(Order & order, Cell const & center, int reach, RMGTravel::Travel const & travel, Plan & plan)
{
	order.To.clear();
	Add_Anchor_Gates_Near(order.To, order.Is, center, reach, &travel, order.MayLeave);
	return(!order.To.empty() && Plan_Road(order, plan));
}


/*
 * Lays the ways along the sea, the roads and paths across country, and the walls beside them. Runs before the hills, which
 * leave the ground beside a road level, and before the plants, which go round it. It draws from a random stream of its own: a
 * theater without the pieces gives the maps it gave before.
 */
void RMG_Lay_Ways(unsigned terrain_seed)
{
	if (Session.IsWDT) {
		return;
	}
	if (Is_Modern_RoadNet()) {
		if (!RMGRoads::Sets::From_Theater().Ready()) {
			return;
		}
	} else if (!Is_Kind_There(Kind::NARROW) || !Is_Kind_There(Kind::PATH)) {
		return;
	}
	Stream = Random2Class(terrain_seed ^ 0x57415953u);
	std::vector<CoastWay> const ways = Lay_Coast_Ways();
	Lay_Foot_Roads();
	Join_Places(std::max(1, RMGWays::Roads_For_Map(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight) / Copies()), ways);
	Raise_Walls();
	Keep_Ends_Open(ways);
}
