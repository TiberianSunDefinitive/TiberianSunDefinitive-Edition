/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's coasts: which tiles a dry river turns into, how often maps get a sea or a
// dry river, how a shore is divided and dressed, and that nothing laid on it closes a way.

#include "rmgcoast.h"

#include <climits>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace RMGCoast;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

struct Source
{
	std::uint32_t State;
	unsigned operator()(unsigned lo, unsigned hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + State % (hi - lo + 1);
	}
};

// The numbers the sets have in the theatre's control file.
TileSet const Shore = {108, 42};
TileSet const Water = {333, 14};
TileSet const Banks = {1032, 42};
TileSet const Bed = {1074, 14};

void Check_Dry_Pair()
{
	Check(Is_Dry_Pair(Shore, Water, Banks, Bed), "the sets of the theatre are a pair");
	Check(!Is_Dry_Pair(Shore, Water, TileSet(), TileSet()), "no sets, no pair");
	Check(!Is_Dry_Pair(Shore, Water, Banks, TileSet()) && !Is_Dry_Pair(Shore, Water, TileSet(), Bed), "one set alone is no pair");
	Check(!Is_Dry_Pair(TileSet(), Water, Banks, Bed) && !Is_Dry_Pair(Shore, TileSet(), Banks, Bed), "a theater without a shore or water has none");
	Check(!Is_Dry_Pair(Shore, Water, {1032, 41}, Bed) && !Is_Dry_Pair(Shore, Water, Banks, {1074, 13}), "a set with a tile too few is refused");
	Check(!Is_Dry_Pair(Shore, Water, {1032, 0}, Bed) && !Is_Dry_Pair(Shore, Water, {1032, -42}, Bed), "a set without tiles is refused");
	Check(!Is_Dry_Pair(Shore, Water, {-5, 42}, Bed), "a set before the first tile is refused");
	Check(!Is_Dry_Pair(Shore, Water, Shore, Bed) && !Is_Dry_Pair(Shore, Water, Banks, Water), "a wet set is no dry one");
	Check(!Is_Dry_Pair(Shore, Water, Banks, {1073, 14}) && !Is_Dry_Pair(Shore, Water, {149, 42}, Bed), "sets that share a tile are refused");
	Check(Is_Dry_Pair(Shore, Water, {1032, 60}, {1100, 20}), "tiles too many do no harm");
}

void Check_Twins()
{
	bool banks = true;
	for (int i = 0; i < Shore.Count; i++) banks = banks && Dry_Twin(108 + i, Shore, Water, Banks, Bed) == 108 + i + 924;
	bool bed = true;
	for (int i = 0; i < Water.Count; i++) bed = bed && Dry_Twin(333 + i, Shore, Water, Banks, Bed) == 333 + i + 741;
	Check(banks, "every shore piece turns into its bank");
	Check(bed, "every water tile turns into its bed");

	bool none = true;
	int const others[] = {-1, 0, 107, 150, 332, 347, 167, 540, 1032, 1074, INT_MAX, INT_MIN};
	for (int tile : others) none = none && Dry_Twin(tile, Shore, Water, Banks, Bed) == NO_TILE;
	Check(none, "falls, cliffs, plain ground and nonsense have no twin");
}

void Check_Plans()
{
	Source roll{12345};
	int const maps = 30000;
	int sea = 0;
	int two = 0;
	int rivers = 0;
	int dry = 0;
	bool edges = true;
	bool mouths = true;
	bool joined = true;
	for (int i = 0; i < maps; i++) {
		WaterPlan const plan = Plan_Water(50 + i % 51, false, true, roll);
		sea += plan.SeaEdge != NO_TILE;
		two += plan.SeaEdge2 != NO_TILE;
		rivers += plan.HasRiver;
		dry += plan.IsDry;
		edges = edges && plan.SeaEdge >= NO_TILE && plan.SeaEdge < EDGE_COUNT && plan.SeaEdge2 < EDGE_COUNT
			&& (plan.SeaEdge2 == NO_TILE || plan.SeaEdge2 == (plan.SeaEdge + 1) % EDGE_COUNT);
		bool from_sea = false;
		if (plan.SeaEdge != NO_TILE && plan.HasRiver) {
			from_sea = plan.RiverEdge == plan.SeaEdge || plan.RiverEdge == plan.SeaEdge2;
			mouths = mouths && plan.RiverEdge >= 0 && plan.RiverEdge < EDGE_COUNT && from_sea != plan.IsDry;
		}
		edges = edges && (plan.HasRiver || !plan.IsDry);
		joined = joined && plan.Is_River_From_Sea() == from_sea;
	}
	Check(sea > maps * 45 / 100 && sea < maps * 55 / 100, "half of the wet maps lie by the sea");
	Check(two > sea / 5 && two < sea * 2 / 5, "some of them have it on two sides");
	Check(edges, "the sides of the sea lie next to each other");
	Check(mouths, "a river with water starts in the sea, a dry one away from it");
	Check(joined, "a river that starts in the sea, and no other, is one body of water with it");
	Check(dry > rivers * 30 / 100 && dry < rivers * 37 / 100, "one river in three is dry");

	bool inland = true;
	bool no_dry = true;
	bool symmetric = true;
	bool no_river = true;
	for (int i = 0; i < maps; i++) {
		inland = inland && Plan_Water(49, false, true, roll).SeaEdge == NO_TILE;
		no_dry = no_dry && !Plan_Water(80, false, false, roll).IsDry;
		WaterPlan const twin = Plan_Water(80, true, true, roll);
		symmetric = symmetric && twin.SeaEdge2 == NO_TILE && (!twin.IsDry || twin.SeaEdge == NO_TILE || twin.RiverEdge == (twin.SeaEdge + 1) % EDGE_COUNT);
		no_river = no_river && !Plan_Water(20, false, true, roll).HasRiver;
	}
	Check(inland, "below the middle of the water setting there is no sea");
	Check(no_dry, "without the tiles no river is dry");
	Check(symmetric, "a symmetric map plans one side, a dry river comes from beside the sea");
	Check(no_river, "a map with little water has no river");

	Source a{99};
	Source b{99};
	bool same = true;
	for (int i = 0; i < 1000; i++) {
		WaterPlan const one = Plan_Water(i % 101, i % 2 == 0, true, a);
		WaterPlan const other = Plan_Water(i % 101, i % 2 == 0, true, b);
		same = same && one.HasRiver == other.HasRiver && one.IsDry == other.IsDry && one.SeaEdge == other.SeaEdge && one.SeaEdge2 == other.SeaEdge2 && one.RiverEdge == other.RiverEdge;
	}
	Check(same && a.State == b.State, "the same random numbers give the same plan and take the same number of them");
	Source c{77};
	Source d{77};
	Plan_Water(0, false, false, c);
	Plan_Water(100, true, true, d);
	Check(c.State == d.State, "every map takes the same number of random numbers for its plan");
}

void Check_Sea()
{
	bool depth = true;
	for (int extent = 0; extent < 400; extent++) {
		for (int water = 0; water <= 100; water += 10) {
			for (int edges = 1; edges <= 2; edges++) {
				int const deep = Sea_Depth(extent, water, edges);
				depth = depth && deep >= 0 && deep <= (extent < 4 ? 1 : extent / 4);
			}
		}
	}
	Check(depth, "the sea takes at most a quarter of a map's extent on average");
	Check(Sea_Depth(100, 100, 1) == 22 && Sea_Depth(100, 50, 1) == 12 && Sea_Depth(100, 100, 2) == 14, "its depth follows the water setting and the number of sides");
	Check(Sea_Depth(100, INT_MAX / 2, 1) == 22 && Sea_Depth(100, -1000, 1) == 12, "a setting out of range changes nothing");

	Source roll{4711};
	bool within = true;
	bool lively = true;
	for (int map = 0; map < 200; map++) {
		int const length = 1 + map * 2;
		int const deep = 6 + map % 20;
		SeaLine const line(length, deep, roll);
		int least = INT_MAX;
		int most = INT_MIN;
		for (int place = -50; place < length + 50; place++) {
			int const half = line.Half_Depth(place);
			within = within && half >= deep * 2 / 3 && half <= deep * 7 / 2;
			least = half < least ? half : least;
			most = half > most ? half : most;
		}
		lively = lively && (length < 60 || most - least >= deep / 3);
	}
	Check(within, "a coast line stays within its bounds, off its ends as well");
	Check(lively, "a coast line has bays and headlands");

	bool steady = true;
	SeaLine const line(200, 15, roll);
	for (int place = 1; place < 200; place++) {
		int const step = line.Half_Depth(place) - line.Half_Depth(place - 1);
		steady = steady && step <= 8 && step >= -8;
	}
	Check(steady, "a coast line has no walls in it");
	SeaLine const empty(-5, -5, roll);
	Check(empty.Half_Depth(INT_MAX) >= 0 && empty.Half_Depth(INT_MIN) >= 0, "a line without length answers all the same");
}

std::vector<ShoreCell> Make_Line(std::vector<std::pair<int, int>> const & cells)
{
	std::vector<ShoreCell> line;
	for (auto const & [x, y] : cells) {
		ShoreCell cell;
		cell.X = x;
		cell.Y = y;
		line.push_back(cell);
	}
	return line;
}

// Are the stretches as they are to be? Nothing lost, each of one kind with fitting widths, none too long or too short.
bool Is_Split_Well(std::vector<std::pair<int, int>> const & cells, std::vector<ShoreCell> const & line, int stretches)
{
	std::set<std::pair<int, int>> const wanted(cells.begin(), cells.end());
	std::set<std::pair<int, int>> found;
	std::vector<int> length(stretches, 0);
	std::vector<Coast> kind(stretches, Coast::NONE);
	for (ShoreCell const & cell : line) {
		found.insert({cell.X, cell.Y});
		if (cell.Stretch < 0 || cell.Stretch >= stretches || cell.Kind == Coast::NONE) return false;
		if (cell.Width < Band_Min(cell.Kind) || cell.Width > Band_Max(cell.Kind)) return false;
		if (length[cell.Stretch]++ == 0) kind[cell.Stretch] = cell.Kind;
		if (kind[cell.Stretch] != cell.Kind) return false;
	}
	return wanted == found && line.size() == cells.size();
}

void Check_Stretches()
{
	Source roll{2026};
	bool whole = true;
	bool lengths = true;
	bool differ = true;
	int count[4] = {};
	for (int map = 0; map < 300; map++) {
		// An open shore with a bend in it.
		std::vector<std::pair<int, int>> cells;
		int const length = 8 + map;
		for (int i = 0; i < length; i++) cells.push_back({100 + (i < length / 2 ? i : length / 2), 50 + (i < length / 2 ? 0 : i - length / 2)});
		std::vector<ShoreCell> line = Make_Line(cells);
		int const stretches = Split_Shore(line, roll);
		whole = whole && Is_Split_Well(cells, line, stretches);

		std::vector<int> size(stretches, 0);
		std::vector<Coast> kind(stretches, Coast::NONE);
		for (ShoreCell const & cell : line) {
			size[cell.Stretch]++;
			kind[cell.Stretch] = cell.Kind;
			count[(int)cell.Kind]++;
		}
		for (int s = 0; s < stretches; s++) {
			lengths = lengths && size[s] >= STRETCH_MIN && size[s] < STRETCH_MAX + STRETCH_MIN;
			differ = differ && (s == 0 || kind[s] != kind[s - 1]);
		}
	}
	Check(whole, "every cell of a shore gets one kind of beach and a width that fits it");
	Check(lengths, "a stretch is 8 to 20 cells long, a rest shorter than that joins the one before");
	Check(differ, "a stretch differs from the one before it");
	Check(count[1] > count[2] && count[1] > count[3] && count[2] > 0 && count[3] > 0, "sand is the most common, stones and rock are there too");

	// A lake: a closed shore two cells wide at the corners, and an islet of its own.
	std::vector<std::pair<int, int>> lake;
	for (int i = 0; i < 40; i++) {
		lake.push_back({i, 0});
		lake.push_back({i, 39});
		if (i > 0 && i < 39) {
			lake.push_back({0, i});
			lake.push_back({39, i});
		}
	}
	lake.push_back({20, 20});
	std::vector<ShoreCell> line = Make_Line(lake);
	int const stretches = Split_Shore(line, roll);
	Check(Is_Split_Well(lake, line, stretches), "the shore of a lake is divided as a whole, an islet's as well");

	std::vector<ShoreCell> none;
	Check(Split_Shore(none, roll) == 0 && none.empty(), "a map without a shore has no stretches");

	std::vector<ShoreCell> first = Make_Line(lake);
	std::vector<ShoreCell> second = Make_Line(lake);
	Source a{5};
	Source b{5};
	Split_Shore(first, a);
	Split_Shore(second, b);
	bool same = first.size() == second.size();
	for (std::size_t i = 0; same && i < first.size(); i++) {
		same = first[i].X == second[i].X && first[i].Y == second[i].Y && first[i].Kind == second[i].Kind && first[i].Width == second[i].Width;
	}
	Check(same, "the same random numbers divide a shore the same way");
}

// The pieces of both beach sets: r rough, k rock and c clear ground, a blank for none.
char const * const SHAPES[] = {
	"kkr kkk rkk", "rkkr kkkk", "rk kk kk kr", "kk rk", "kkk", "k k k", "kk kr", "cc cc", "ccc", "r r r", "kk", "rkr kkk",
	"rrr rrr rrr", "rrrr rrrr rrr", "rrrr rrr", "kkkk kkkk kk", "kk kkk kkk kk", "cc cc", "rkr krk", "rk kr rk", "rrr rkr rrr", "rkkr kkkk rkk", "rr rr", "rkr kkr",
	"rrr rrr", "ccc cc", "kr kk", "rrr"
};

bool Is_Closed(int piece)
{
	return std::string(SHAPES[piece]).find('k') != std::string::npos;
}

bool Is_Big(int piece)
{
	int cells = 0;
	for (char const * c = SHAPES[piece]; *c != '\0'; c++) cells += *c != ' ' ? 1 : 0;
	return cells >= 6;
}

// Two sets as one list lay nothing more in the way than the first did alone.
void Check_Both_Sets()
{
	Check(std::size(SHAPES) == (std::size_t)BOTH_BEACH_PIECES && FIRST_BEACH_PIECES == 12, "both sets are known piece by piece");
	bool is_open = true;
	bool is_small = true;
	std::set<int> seen;
	Source roll{808};
	for (Coast const kind : {Coast::SAND, Coast::STONY, Coast::ROCK}) {
		for (Lie const lie : {Lie::ANY, Lie::X, Lie::Y, Lie::SOUTH}) {
			int all[2] = {};
			int closed[2] = {};
			int big[2] = {};
			for (int both = 0; both < 2; both++) {
				for (int piece = 0; piece < (both ? BOTH_BEACH_PIECES : FIRST_BEACH_PIECES); piece++) {
					int const weight = Beach_Weight(piece, kind, lie, both != 0);
					all[both] += weight;
					closed[both] += Is_Closed(piece) ? weight : 0;
					big[both] += Is_Big(piece) ? weight : 0;
				}
			}
			is_open = is_open && closed[1] * all[0] <= closed[0] * all[1];
			is_small = is_small && big[1] * all[0] <= big[0] * all[1];
			for (int i = 0; i < 4000; i++) seen.insert(Pick_Beach_Piece(BOTH_BEACH_PIECES, kind, lie, roll, true));
		}
	}
	Check(is_open, "a second set brings no more closed ground");
	Check(is_small, "nor more big pieces");
	Check(seen.size() == (std::size_t)BOTH_BEACH_PIECES && *seen.begin() == 0, "and every piece of both is used");

	bool is_sand = true;
	bool is_down = true;
	bool is_alike = true;
	for (Coast const kind : {Coast::SAND, Coast::STONY, Coast::ROCK}) {
		for (Lie const lie : {Lie::ANY, Lie::X, Lie::Y, Lie::SOUTH}) {
			for (int const flat : {12, 13, 14}) {
				is_sand = is_sand && (kind == Coast::SAND || Beach_Weight(flat, kind, lie, true) == 0);
			}
			is_down = is_down && (Beach_Weight(24, kind, lie, true) > 0) == (kind != Coast::ROCK && lie == Lie::SOUTH);
		}
		for (int piece = 0; piece < FIRST_BEACH_PIECES + 3; piece++) {
			is_alike = is_alike && Beach_Weight(piece, kind, Lie::SOUTH) == Beach_Weight(piece, kind, Lie::X);
		}
	}
	Check(is_sand, "what the tide leaves wet lies on sand");
	Check(is_down, "roots run down to the water, never up from it");
	Check(is_alike, "the first set alone does not ask on which side the water lies");
}

void Check_Landmarks()
{
	std::vector<int> marks;
	for (int piece = 0; piece < 40; piece++) {
		if (Beach_Row(piece, true).IsLandmark) marks.push_back(piece);
	}
	Check(marks == std::vector<int>{13, 15, 16, 21, 26}, "the large flat, both jams, the great shelf and the sea stack are landmarks");
	bool is_none = true;
	for (int piece = -1; piece < 40; piece++) is_none = is_none && !Beach_Row(piece, false).IsLandmark;
	Check(is_none, "the first set alone has none");

	Source roll{99};
	std::set<int> seen;
	for (int i = 0; i < 20000; i++) {
		seen.insert(Pick_Beach_Piece(BOTH_BEACH_PIECES, i % 2 == 0 ? Coast::ROCK : Coast::SAND, Lie::ANY, roll, true, marks));
	}
	bool is_barred = !seen.empty() && *seen.begin() >= 0;
	for (int const mark : marks) is_barred = is_barred && seen.count(mark) == 0;
	Check(is_barred, "a landmark in view bars another of its kind");
	Check(seen.count(0) == 1 && seen.count(20) == 1, "and nothing else");
	Check(Pick_Beach_Piece(1, Coast::ROCK, Lie::ANY, roll, false, {0}) == NO_TILE, "where all are barred none is picked");

	constexpr Landmark mark{26, 100, 60};
	Check(mark.Is_In_View(100, 60) && mark.Is_In_View(61, 99) && mark.Is_In_View(139, 21) && !mark.Is_In_View(60, 60) && !mark.Is_In_View(140, 60) && !mark.Is_In_View(100, 100) && !mark.Is_In_View(100, 20),
		"a view is forty cells each way");
}

void Check_Pieces()
{
	Source roll{31337};
	bool fits = true;
	std::set<int> seen;
	Coast const kinds[] = {Coast::SAND, Coast::STONY, Coast::ROCK};
	Lie const lies[] = {Lie::ANY, Lie::X, Lie::Y};
	for (int i = 0; i < 20000; i++) {
		Coast const kind = kinds[i % 3];
		Lie const lie = lies[i / 3 % 3];
		int const piece = Pick_Beach_Piece(12, kind, lie, roll);
		fits = fits && piece >= 0 && piece < 12 && Beach_Weight(piece, kind, lie) > 0;
		seen.insert(piece);
	}
	Check(fits, "a beach gets pieces made for its kind and lying its way");
	Check(seen.size() == 12, "every piece is used");
	Check(Pick_Beach_Piece(0, Coast::SAND, Lie::ANY, roll) == NO_TILE && Pick_Beach_Piece(-7, Coast::SAND, Lie::ANY, roll) == NO_TILE, "no pieces, none picked");
	Check(Pick_Beach_Piece(12, Coast::NONE, Lie::ANY, roll) == NO_TILE, "ground that is no beach gets none");
	Check(Pick_Beach_Piece(3, Coast::SAND, Lie::ANY, roll) == NO_TILE, "a set with none that suits gives none");
	bool many = true;
	for (int i = 0; i < 2000; i++) {
		int const piece = Pick_Beach_Piece(INT_MAX, kinds[i % 3], Lie::ANY, roll);
		many = many && piece >= 0 && piece < 99;
	}
	Check(many, "a set with more pieces than the table knows works too");
	Check_Both_Sets();
	Check_Landmarks();

	bool gaps = true;
	for (int i = 0; i < 2000; i++) {
		int const sand = Piece_Gap(Coast::SAND, roll);
		int const rock = Piece_Gap(Coast::ROCK, roll);
		gaps = gaps && sand >= 10 && sand <= 15 && rock >= 5 && rock <= 8;
	}
	Check(gaps, "a beach gets one piece in 10 to 15 cells of shore, a rocky coast more");
}

// Reads a window from a drawing: # closed, . open, X about to be closed, = a road.
bool Is_Left(std::vector<char const *> const & rows)
{
	int width = 0;
	while (rows[0][width] != '\0') width++;
	WayWindow window(width, (int)rows.size());
	for (int y = 0; y < (int)rows.size(); y++) {
		for (int x = 0; x < width; x++) {
			if (rows[y][x] == '.') window.Set_Open(x, y);
			if (rows[y][x] == 'X') window.Set_Closing(x, y);
			if (rows[y][x] == '=') window.Set_Road(x, y);
		}
	}
	return window.Is_Way_Left();
}

void Check_Ways()
{
	Check(Is_Left({".......", ".......", "..XX...", "..XX...", ".......", "......."}), "a rock on open ground closes nothing");
	Check(!Is_Left({"#...#", "#...#", "#.X.#", "#...#", "#...#"}), "a rock in a lane three cells wide closes it");
	Check(Is_Left({"#.....#", "#.....#", "#..X..#", "#.....#", "#.....#"}), "one in the middle of a lane of five leaves two each side");
	Check(Is_Left({"#...#", "#...#", "#X..#", "#...#", "#...#"}), "one at the side of a lane of three leaves two");
	Check(!Is_Left({"#..#", "#..#", "#X.#", "#..#", "#..#"}), "one at the side of a lane of two leaves too little");
	Check(!Is_Left({"......#", "......#", "###XXX#", "......#", "......#"}), "a row of rock from the water to the cliff closes the beach");
	Check(Is_Left({"....", "....", "####", "....", ".X.."}), "ground that was apart already is not held against it");
	Check(!Is_Left({"...#...", "...#...", "...X...", "...#...", "...#..."}), "a gap in a wall is never filled");
	Check(Is_Left({"......#", ".XXX..#", "=======", "......#", "......#"}) && Is_Left({"#########", "..XXX..##", "=========", "#########"}),
		"a road past what closes is way enough");
	Check(!Is_Left({"#########", "..XXX..##", ".........", "#########"}), "other ground as narrow is not");
	Check(!Is_Left({"...#...", "...X...", "...#...", "===#==="}), "a road that does not lead round it is no help");
	Check(!Is_Left({"...X...", "===X===", "...X..."}), "a road is never closed");

	WayWindow window(0, -3);
	window.Set_Open(0, 0);
	window.Set_Closing(-1, 5);
	Check(window.Is_Way_Left(), "a window without cells answers all the same");
}

void Check_Swamps()
{
	Check(Swamp_Places(10000, 0, 0, 1) == 0, "a dry and bare map has no pools");
	Check(Swamp_Places(-5, 50, 50, 1) == 0 && Swamp_Places(0, 100, 100, 2) == 0, "nor has one without cells");
	bool grows = true;
	for (int water = 0; water < 100; water += 10) {
		grows = grows && Swamp_Places(20000, water + 10, 50, 1) >= Swamp_Places(20000, water, 50, 1) && Swamp_Places(20000, 50, water + 10, 1) >= Swamp_Places(20000, 50, water, 1);
	}
	Check(grows, "water and vegetation bring more of them");
	Check(Swamp_Places(20000, 60, 60, 2) == Swamp_Places(20000, 60, 60, 1) / 2, "a symmetric map lays half of them, the copies are the rest");
	Check(Swamp_Places(INT_MAX, INT_MAX, INT_MAX, 1) > 0, "numbers out of range do not run over");

	Source roll{8};
	int pairs = 0;
	bool within = true;
	for (int i = 0; i < 10000; i++) {
		int const pools = Swamp_Pools(roll);
		within = within && pools >= 2 && pools <= 3;
		pairs += pools == 2;
	}
	Check(within && pairs > 4700 && pairs < 5300, "a place has two pools or three");

	PoolBox const first{10, 20, 4, 3};
	Check(Pool_Distance(first, 10, 20) == 0 && Pool_Distance(first, 13, 22) == 0 && Pool_Distance(first, 14, 21) == 1 && Pool_Distance(first, 8, 24) == 2, "the way to a pool is counted from its nearest cell");
	Check(Pool_Gap(first, {14, 20, 2, 2}) == 0 && Pool_Gap(first, {15, 20, 2, 2}) == 1 && Pool_Gap({15, 20, 2, 2}, first) == 1 && Pool_Gap(first, {11, 15, 2, 2}) == 3 && Pool_Gap(first, first) == 0,
		"and between two pools their free cells");
	int gaps[5] = {};
	bool is_beside = true;
	for (int i = 0; i < 10000; i++) {
		PoolBox next{0, 0, 2 + i % 3, 2 + i % 2};
		Place_Pool(first, next, roll);
		int const gap = Pool_Gap(first, next);
		is_beside = is_beside && gap >= 1 && gap <= 3 && ((next.X < first.X + first.Width && next.X + next.Width > first.X) || (next.Y < first.Y + first.Height && next.Y + next.Height > first.Y));
		gaps[std::clamp(gap, 0, 4)]++;
	}
	Check(is_beside && gaps[1] > gaps[2] && gaps[2] > gaps[3] && gaps[3] > 1500, "the next pool lies beside one of its sides, one to three cells off");

	std::vector<PoolBox> const pools = {first, {17, 20, 3, 3}};
	bool is_wet = true;
	int behind = 0;
	int away = 0;
	for (int i = 0; i < 1000; i++) {
		is_wet = is_wet && Is_Soaked(pools, 9, 19, roll) && Is_Soaked(pools, 15, 21, roll) && Is_Soaked(pools, 14, 23, roll);
		behind += Is_Soaked(pools, 8, 21, roll);
		away += Is_Soaked(pools, 7, 21, roll) || Is_Soaked(pools, 15, 30, roll);
	}
	Check(is_wet && behind > 400 && behind < 600 && away == 0, "the ground is wet beside the pools and between them, ragged behind, and dry further off");
}

}

int main()
{
	Check_Dry_Pair();
	Check_Twins();
	Check_Plans();
	Check_Sea();
	Check_Stretches();
	Check_Pieces();
	Check_Ways();
	Check_Swamps();
	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return Failures == 0 ? 0 : 1;
}
