/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's farms: what is read from a control file, which tile takes another one's place on a
// copy of the map, how the tiles of a field meet, and that a farm keeps to its ground.

#include "rmgfarm.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <set>
#include <utility>
#include <vector>

using namespace RMGFarm;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-96s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

struct Source
{
	std::uint32_t State;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + (int)(State % (std::uint32_t)(hi - lo + 1));
	}
};

struct Entry
{
	char const * Text;
	int Width;
	int Height;
};

Table Make_Table()
{
	static Entry const ENTRIES[] = {
		{"BARNS,barn,S", 2, 3}, {"BARNE,barn,E", 3, 2}, {"BARNN,barn,N", 2, 3}, {"BARNW,barn,W", 3, 2}, {"SILO,silo,-", 1, 1},
		{"HOUSS,house,S", 2, 2}, {"HOUSE,house,E", 2, 2}, {"HOUSN,house,N", 2, 2}, {"HOUSW,house,W", 2, 2},
		{"BUNGS,house,S", 2, 1}, {"BUNGE,house,E", 1, 2}, {"BUNGN,house,N", 2, 1}, {"BUNGW,house,W", 1, 2},
		{"FENX1,fence,x", 0, 0}, {"FENX2,fence,x", 0, 0}, {"FENY1,fence,y", 0, 0}, {"FENY2,fence,y", 0, 0},
		{"ENDE,end,E", 0, 0}, {"ENDN,end,N", 0, 0}, {"ENDW,end,W", 0, 0}, {"ENDS,end,S", 0, 0},
		{"CORE,corner,E", 0, 0}, {"CORN,corner,N", 0, 0}, {"CORW,corner,W", 0, 0}, {"CORS,corner,S", 0, 0},
		{"BAL1,bale,-", 0, 0}, {"BAL2,bale,-", 0, 0}, {"TRC1,tractor,x", 0, 0}, {"TRC2,tractor,y", 0, 0},
	};
	Table table;
	for (Entry const & entry : ENTRIES) {
		Line line;
		if (Read_Line(entry.Text, line)) {
			line.Width = entry.Width;
			line.Height = entry.Height;
			table.push_back(line);
		}
	}
	return table;
}

std::vector<Crop> const ALL_CROPS = {Crop::PLOUGH, Crop::STUBBLE, Crop::CABBAGE, Crop::FALLOW, Crop::BOG, Crop::HOPS, Crop::ORCHARD};
int const SUM = 200;		// the middle of the map that copies are turned round, twice

// Where a cell lies on a copy, as RMGSymmetry has it.
Offset Turned_Cell(int x, int y, int copy)
{
	if (copy >= 2) std::swap(x, y);
	return (copy & 1) != 0 ? Offset{SUM - x, SUM - y} : Offset{x, y};
}

Box Turned_Box(Box const & box, int copy)
{
	Offset const a = Turned_Cell(box.X, box.Y, copy);
	Offset const b = Turned_Cell(box.X + box.Width - 1, box.Y + box.Height - 1, copy);
	return Box{std::min(a.X, b.X), std::min(a.Y, b.Y), std::abs(a.X - b.X) + 1, std::abs(a.Y - b.Y) + 1};
}


void Check_Reading()
{
	Line line;
	Check(Make_Table().size() == 29, "every line of a good table is read");
	Check(Read_Line(" BARN , barn , E ", line) && line.Name == "BARN" && line.Is == Kind::BARN && line.Sides == Bit(Way::EAST), "a barn has a front");
	Check(Read_Line("F,fence,y", line) && line.Sides == ALONG_Y, "a fence lies along an axis");
	Check(Read_Line("F,end,E", line) && line.Sides == Bit(Way::WEST), "the last post toward the east goes on to the west");
	Check(Read_Line("F,corner,S", line) && line.Sides == (Bit(Way::NORTH) | Bit(Way::EAST)), "corner S joins the north and the east");
	Check(Read_Line("F,corner,E", line) && line.Sides == (Bit(Way::WEST) | Bit(Way::NORTH)), "corner E joins the west and the north");
	Check(Read_Line("F,corner,N", line) && line.Sides == (Bit(Way::SOUTH) | Bit(Way::WEST)), "corner N joins the south and the west");
	Check(Read_Line("F,corner,W", line) && line.Sides == (Bit(Way::EAST) | Bit(Way::SOUTH)), "corner W joins the east and the south");
	bool is_refused = true;
	for (char const * text : {"", "A", "A,barn", "A,barn,S,1", "A,barn,x", "A,fence,-", "A,fence,N", "A,end,x", "A,corner,-", "A,cow,-", "A,bale,N", ",bale,-",
		"A NAME,bale,-", "ANAMETHATISTOOLONG,bale,-", "A,bale,", "A,,-"}) {
		is_refused = is_refused && !Read_Line(text, line);
	}
	Check(is_refused, "whatever is not exactly a line is refused");
}


void Check_Twins()
{
	Table table = Make_Table();
	Check(Whole_Lines(table, 4).size() == 13, "a building with every front stands on every copy of the map");
	Check(table[Find_Twin(table, 0, 1)].Name == "BARNN" && table[Find_Twin(table, 0, 2)].Name == "BARNE" && table[Find_Twin(table, 0, 3)].Name == "BARNW", "a barn turns with the map");
	Check(table[Find_Twin(table, 9, 2)].Name == "BUNGE", "and a house stays the same house");
	Check(Find_Twin(table, 4, 3) == 4, "a silo is its own twin");
	table.erase(table.begin() + 3);
	Check(Whole_Lines(table, 1).size() == 12 && Whole_Lines(table, 2).size() == 11 && Whole_Lines(table, 4).size() == 9, "a missing front leaves out those that need it");
	Check(Find_Line(table, Kind::FENCE, ALONG_X, 7) >= 0 && table[Find_Line(table, Kind::FENCE, ALONG_X, 7)].Name == "FENX2"
		&& table[Find_Line(table, Kind::FENCE, ALONG_Y, 7)].Name == "FENY2", "one of several fences has its sister on a turned copy");
	Check(Find_Line(table, Kind::HEDGE, ALONG_X, 0) == -1, "what the table does not have is not found");
}


void Check_Numbers()
{
	Check(Farms_For_Map(110, 1) == 1 && Farms_For_Map(180, 1) == 1 && Farms_For_Map(181, 1) == 2 && Farms_For_Map(260, 1) == 2 && Farms_For_Map(350, 1) == 3, "larger maps have more farms");
	Check(Farms_For_Map(350, 0) == 0, "none where the control file wants none");
	bool is_paired = true;
	for (int piece = 1; piece <= SHAPES; piece++) is_paired = is_paired && Shape_Of(CORNERS_OF_SHAPE[piece]) == piece;
	for (int piece = 1; piece <= WAYS; piece++) is_paired = is_paired && Way_Piece(SIDES_OF_WAY[piece]) == piece;
	Check(is_paired && Shape_Of(5) == 0 && Shape_Of(10) == 0 && Shape_Of(0) == 0 && Way_Piece(15) == 0, "every tile has its own corners or sides");
	// The numbers of the tiles as the artists have them (farm_set.json).
	int const half[SHAPES + 1] = {0, 1, 4, 5, 2, 3, 8, 9, 6, 7, 12, 13, 10, 11};
	int const mirror[SHAPES + 1] = {0, 1, 5, 4, 3, 2, 6, 9, 8, 7, 10, 13, 12, 11};
	bool is_right = true;
	for (int piece = 1; piece <= SHAPES; piece++) {
		is_right = is_right && Turned_Ground({0, 0, SET_PLOUGH, piece, 0}, 1).Piece == half[piece] && Turned_Ground({0, 0, SET_PLOUGH, piece, 0}, 2).Piece == mirror[piece];
	}
	Check(is_right, "the borders of a field turn as the table of the art says");
	Check(Turned_Ground({0, 0, SET_CABBAGE, 1, 0}, 1).Set == SET_CABBAGE && Turned_Ground({0, 0, SET_CABBAGE, 1, 0}, 2).Set == SET_CABBAGE + 1
		&& Turned_Ground({0, 0, SET_CABBAGE + 1, 1, 0}, 3).Set == SET_CABBAGE, "rows change their set with x and y only");
	Check(Turned_Ground({0, 0, SET_TRACKS, 3, 0}, 1).Piece == 5 && Turned_Ground({0, 0, SET_TRACKS, 7, 0}, 1).Piece == 8 && Turned_Ground({0, 0, SET_TRACKS, 7, 0}, 2).Piece == 9
		&& Turned_Ground({0, 0, SET_TRACKS, 11, 0}, 2).Piece == 13 && Turned_Ground({0, 0, SET_TRACKS, MOUTH, 0}, 1).Piece == MOUTH + 2, "bends, ends, branches and mouths of a track");
	Check(Turned_Ground({0, 0, SET_TRACKS, 19, 0}, 2).Piece == 20 && Turned_Ground({0, 0, SET_TRACKS, 29, 0}, 3).Piece == 30 && Turned_Ground({0, 0, SET_TRACKS, 29, 0}, 1).Piece == 29, "ditches and pipes");
	Check(Turned_Ground({0, 0, SET_TRACKS, 31, 1}, 1).Part == 7 && Turned_Ground({0, 0, SET_TRACKS, 31, 1}, 2).Part == 3 && Turned_Ground({0, 0, SET_TRACKS, 31, 1}, 3).Part == 5
		&& Turned_Ground({0, 0, SET_TRACKS, 31, 1}, 2).Piece == 32, "a hollow stays whole");
	Check(Turned_Ground({0, 0, SET_BOG, 18, 0}, 1).Piece == 19 && Turned_Ground({0, 0, SET_BOG, 18, 0}, 2).Piece == 20 && Turned_Ground({0, 0, SET_BOG, 18, 0}, 3).Piece == 21
		&& Turned_Ground({0, 0, SET_BOG, 16, 0}, 2).Piece == 17 && Turned_Ground({0, 0, SET_BOG, 22, 0}, 3).Piece == 22, "dykes of a flooded bed");
	bool is_there = true;
	bool is_back = true;
	for (int set = 0; set < SET_COUNT; set++) {
		for (int piece = 1; piece <= PIECES_OF_SET[set]; piece++) {
			for (int copy = 0; copy < 4; copy++) {
				Ground const turned = Turned_Ground({0, 0, set, piece, 0}, copy);
				is_there = is_there && turned.Piece >= 1 && turned.Piece <= PIECES_OF_SET[turned.Set];
				// Half a turn and the change of x and y undo themselves, and so do both together.
				Ground const again = Turned_Ground(turned, copy);
				is_back = is_back && again.Set == set && again.Piece == piece && again.Part == 0;
			}
		}
	}
	Check(is_there, "every tile has a turned one that is there");
	Check(is_back, "a tile turned twice is itself");
}


// Fields of every kind, size and way, with each corner cut.
template<class Work>
void For_All_Fields(Work && work)
{
	for (Crop const crop : ALL_CROPS) {
		for (int size = 0; size < 36; size++) {
			for (int corner = -1; corner < SIDES; corner++) {
				for (int cut = 2; cut <= 3; cut++) {
					Field field;
					field.Is = crop;
					field.IsAlongY = size % 2 == 1;
					field.Area = {40, 50, 5 + size % 6, 5 + size / 6};
					field.CutCorner = corner;
					field.Cut = corner < 0 ? 0 : cut;
					work(field);
				}
			}
		}
	}
}


void Check_Fields()
{
	bool is_whole = true;
	bool has_two_ways = true;
	bool is_same = true;
	For_All_Fields([&](Field const & field) {
		std::vector<Ground> const tiles = Tiles_Of(field);
		if (field.Is == Crop::ORCHARD) {
			is_whole = is_whole && tiles.empty();
			return;
		}
		std::set<std::pair<int, int>> cells;
		bool other_rows = false;
		for (Ground const & tile : tiles) {
			cells.insert({tile.X, tile.Y});
			is_whole = is_whole && field.Area.Has(tile.X, tile.Y) && tile.Piece >= 1 && tile.Piece <= PIECES_OF_SET[tile.Set];
			other_rows = other_rows || (tile.Set != SET_BOG && (tile.Set & 1) != (field.IsAlongY ? 1 : 0));
		}
		// No side of a cell that the border crosses lies open: the cell beyond it is of the field as well.
		for (Ground const & tile : tiles) {
			for (int side = 0; side < SIDES; side++) {
				Offset const step = Step((Way)side);
				bool const is_crossed = Is_Inside(field, tile.X + CORNERS[side].X, tile.Y + CORNERS[side].Y)
					|| Is_Inside(field, tile.X + CORNERS[(side + 1) % SIDES].X, tile.Y + CORNERS[(side + 1) % SIDES].Y);
				is_whole = is_whole && (!is_crossed || cells.count({tile.X + step.X, tile.Y + step.Y}) == 1);
			}
		}
		is_whole = is_whole && cells.size() == tiles.size();
		bool const is_old = field.Is == Crop::FALLOW || field.Is == Crop::HOPS || field.Is == Crop::BOG;
		has_two_ways = has_two_ways && other_rows == !is_old;
		if (field.Is == Crop::BOG) return;			// The dyke in an even bed is not in its middle.
		for (int copy = 1; copy < 4; copy++) {
			Field turned = field;
			turned.Area = Turned_Box(field.Area, copy);
			turned.IsAlongY = field.IsAlongY != (copy >= 2);
			turned.CutCorner = field.CutCorner < 0 ? -1 : Turned_Corner(field.CutCorner, copy);
			std::set<std::vector<int>> there;
			std::set<std::vector<int>> here;
			for (Ground const & tile : Tiles_Of(turned)) there.insert({tile.X, tile.Y, tile.Set, tile.Piece});
			for (Ground const & tile : tiles) {
				Ground const other = Turned_Ground(tile, copy);
				Offset const cell = Turned_Cell(tile.X, tile.Y, copy);
				here.insert({cell.X, cell.Y, other.Set, other.Piece});
			}
			is_same = is_same && there == here;
		}
	});
	Check(is_whole, "a field is whole, keeps to its box and has its border all round");
	Check(has_two_ways, "a headland lies across the rows of every field that is still worked, and of no other");
	Check(is_same, "the tiles of a turned field are the turned tiles of the field");

	Field cabbage;
	cabbage.Is = Crop::CABBAGE;
	cabbage.Area = {0, 0, 8, 7};
	auto tile_at = [](Field const & field, int x, int y) {
		for (Ground const & tile : Tiles_Of(field)) {
			if (tile.X == x && tile.Y == y) return tile;
		}
		return Ground();
	};
	Check(tile_at(cabbage, 0, 3).Set == SET_PLOUGH + 1 && tile_at(cabbage, 1, 3).Set == SET_PLOUGH && tile_at(cabbage, 1, 3).Piece == 16 && tile_at(cabbage, 6, 3).Piece == 14
		&& tile_at(cabbage, 2, 3).Set == SET_CABBAGE && tile_at(cabbage, 2, 3).Piece == FULL, "the headland of the cabbages is bare soil");
	Check(tile_at(cabbage, 1, 0).Piece == 19 && tile_at(cabbage, 6, 0).Piece == 18 && tile_at(cabbage, 1, 6).Piece == 21 && tile_at(cabbage, 6, 6).Piece == 20, "and turns at the border");
	Field bog = cabbage;
	bog.Is = Crop::BOG;
	Check(tile_at(bog, 4, 3).Piece == 17 && tile_at(bog, 4, 2).Piece == 15 && tile_at(bog, 4, 0).Piece == 20 && tile_at(bog, 4, 6).Piece == 21, "a dyke with a sluice lies across a flooded bed");
}


// Farms on ground of several forms, from every side of a road.
void Check_Farms()
{
	Table const table = Make_Table();
	std::vector<int> const whole = Whole_Lines(table, 4);
	int planned = 0;
	int crowded = 0;
	bool is_apart = true;
	bool is_open_ground = true;
	bool is_mixed = true;
	bool is_measured = true;
	bool has_yard = true;
	bool is_single = true;
	bool is_joined = true;
	bool is_repeated = true;
	std::set<int> kinds;
	for (int run = 0; run < 1200; run++) {
		Source roll{(std::uint32_t)run * 2654435761u + 7u};
		int const room = 14 + run % 24;		// how far the open ground reaches
		auto is_open = [room, run](int x, int y) {
			return std::abs(x - 100) <= room && std::abs(y - 100) <= room && !(run % 5 == 0 && (x * 7 + y * 13) % 211 == 0);
		};
		Farm farm;
		farm.X = 100;
		farm.Y = 100;
		farm.Out = (Way)(run % SIDES);
		farm.Yard = (Way)((run % SIDES + (run / 4 % 2 == 0 ? 1 : 3)) % SIDES);
		int const wanted = 2 + run % 5;
		if (!Plan_Farm(farm, table, whole, ALL_CROPS, wanted, is_open, roll)) {
			crowded++;
			continue;
		}
		planned++;
		Dress_Farm(farm, run % 2 == 0, false, is_open, roll);

		is_measured = is_measured && farm.Length >= SHORTEST_TRACK && farm.Length <= LONGEST_TRACK && (int)farm.Fields.size() >= FEWEST_FIELDS && (int)farm.Fields.size() <= wanted;
		for (std::size_t i = 0; i < farm.Boxes.size(); i++) {
			for (std::size_t k = 0; k < i; k++) is_apart = is_apart && !Touches(farm.Boxes[i], farm.Boxes[k], 1);
		}
		for (std::size_t i = 0; i < farm.Fields.size(); i++) {
			for (std::size_t k = 0; k < i; k++) is_apart = is_apart && !Touches(farm.Fields[i].Area, farm.Fields[k].Area, MEADOW);
		}
		has_yard = has_yard && !farm.Houses.empty() && table[farm.Houses.front().Line].Is == Kind::BARN && table[farm.Houses.front().Line].Sides == Bit(Opposite(farm.Yard));
		is_mixed = is_mixed && farm.Fields[0].IsAlongY != farm.Fields[1].IsAlongY && farm.Fields[0].Is != farm.Fields[1].Is;
		int special = 0;
		for (Field const & field : farm.Fields) {
			special += field.Is > Crop::FALLOW ? 1 : 0;
			kinds.insert((int)field.Is);
		}
		is_mixed = is_mixed && special <= 1;

		std::set<std::pair<int, int>> cells;
		for (Ground const & tile : farm.Tiles) {
			is_single = is_single && cells.insert({tile.X, tile.Y}).second && !farm.Is_By_House(tile.X, tile.Y, 0);
			is_open_ground = is_open_ground && is_open(tile.X, tile.Y);
			is_measured = is_measured && tile.Piece >= 1 && tile.Piece <= PIECES_OF_SET[tile.Set];
			// A way or a ditch goes on wherever it is open, but at the road.
			unsigned const open = tile.Set != SET_TRACKS || tile.Piece >= PIPE ? 0u
				: tile.Piece > DITCH ? SIDES_OF_WAY[tile.Piece - DITCH] : tile.Piece >= MOUTH ? Bit(farm.Out) : SIDES_OF_WAY[tile.Piece];
			for (int side = 0; side < SIDES; side++) {
				if ((open & Bit((Way)side)) == 0) continue;
				Ground const * const next = farm.Tile_At(tile.X + Step((Way)side).X, tile.Y + Step((Way)side).Y);
				is_joined = is_joined && next != nullptr && next->Set == SET_TRACKS;
			}
		}
		std::set<std::pair<int, int>> stands;
		int things = 0;
		int fence = 0;
		for (Thing const & thing : farm.Things) {
			is_single = is_single && stands.insert({thing.X, thing.Y}).second && !farm.Is_By_House(thing.X, thing.Y, 0);
			is_open_ground = is_open_ground && is_open(thing.X, thing.Y);
			if (thing.Is >= Kind::FENCE && thing.Is <= Kind::HEDGE) {
				fence++;
				is_single = is_single && cells.count({thing.X, thing.Y}) == 0;
			} else if (thing.Is < Kind::FENCE) {
				things++;
			}
		}
		is_measured = is_measured && things <= MOST_THINGS && fence <= MOST_FENCE;

		Source again{(std::uint32_t)run * 2654435761u + 7u};
		Farm twin;
		twin.X = farm.X;
		twin.Y = farm.Y;
		twin.Out = farm.Out;
		twin.Yard = farm.Yard;
		is_repeated = is_repeated && Plan_Farm(twin, table, whole, ALL_CROPS, wanted, is_open, again);
		Dress_Farm(twin, run % 2 == 0, false, is_open, again);
		is_repeated = is_repeated && twin.Tiles.size() == farm.Tiles.size() && twin.Things.size() == farm.Things.size() && again.State == roll.State;
	}
	std::printf("%d farms, %d without room\n", planned, crowded);
	Check(planned > 300 && crowded > 0, "farms find room, and none is forced where there is not enough");
	Check(has_yard, "every farm has its barn, which looks to the track");
	Check(is_apart, "track, buildings and fields keep apart");
	Check(is_open_ground, "nothing lies on ground that is not free");
	Check(is_single, "no cell is taken twice, and no fence stands in a field");
	Check(is_mixed, "the first fields differ in kind and way, and at most one is of the region's own");
	Check(is_joined, "tracks and ditches have no gaps");
	Check(is_measured, "a farm keeps to its measures");
	Check(kinds.size() == ALL_CROPS.size(), "every kind of field grows somewhere");
	Check(is_repeated, "the same numbers give the same farm");

	Farm farm;
	farm.X = 100;
	farm.Y = 100;
	Source roll{99u};
	auto everywhere = [](int, int) { return true; };
	Check(!Plan_Farm(farm, table, whole, ALL_CROPS, 4, [](int x, int) { return x < 100; }, roll), "there is no farm without room for its track");
	Check(!Plan_Farm(farm, table, {}, ALL_CROPS, 4, everywhere, roll), "nor without a barn");
	Check(!Plan_Farm(farm, table, whole, {}, 4, everywhere, roll), "nor without fields");

	auto pocket = [](int x, int y) { return x >= 98 && x < 116 && y >= 91 && y < 109; };
	int large = 0;
	int small = 0;
	bool is_inside = true;
	for (int number = 0; number < 400; number++) {
		farm.X = 98 + 1;
		farm.Out = Way::EAST;
		farm.Yard = number % 2 == 0 ? Way::NORTH : Way::SOUTH;
		large += Plan_Farm(farm, table, whole, ALL_CROPS, 4, [](int x, int y) { return x >= 98 && x < 109 && y >= 91 && y < 109; }, roll) ? 1 : 0;
		if (!Plan_Farm(farm, table, whole, ALL_CROPS, 2, pocket, roll, SMALL)) continue;
		small++;
		for (Box const & box : farm.Boxes) {
			is_inside = is_inside && pocket(box.X, box.Y) && pocket(box.X + box.Width - 1, box.Y + box.Height - 1);
		}
		is_inside = is_inside && !farm.Fields.empty() && !farm.Houses.empty() && farm.Length >= SMALL.Track;
	}
	Check(large == 0 && small > 0 && is_inside, "a small farm with one field fits where a track of the usual length does not");
}

}

int main()
{
	Farm lane;
	lane.X = lane.Y = 4;
	lane.Out = Way::EAST;
	lane.Yard = Way::SOUTH;
	Check(Track_Room(lane, [](int x, int y) { return(x != 10 || y != 3); }) == 6,
		"an obstruction beside the seventh row disqualifies a track");
	Check_Reading();
	Check_Twins();
	Check_Numbers();
	Check_Fields();
	Check_Farms();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
