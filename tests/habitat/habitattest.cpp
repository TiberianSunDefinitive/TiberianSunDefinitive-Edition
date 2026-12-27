/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The habitat lock on small made-up maps, and the frame layout of the sprite animals.

#include "habitat.h"
#include "rmgmountain.h"
#include "wildframes.h"
#include "wildglow.h"
#include "wildrules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


using namespace Habitat;


/*
 * A map drawn in letters: '.' low ground, 'H' high ground, 'C' cliff rock, 'w' water, 'b' beach, 's' swamp, 'S' swamp
 * water, 'p' pavement, 'h' a house, 'D' a dam in the water, 'r' rock, '/' a ramp, ' ' off the map.
 */
struct MapType
{
	int Stride;
	std::vector<CellKinds> Cells;

	explicit MapType(std::vector<std::string> const & rows) : Stride(int(rows.size()))
	{
		std::vector<Ground> ground(std::size_t(Stride) * Stride);
		for (int y = 0; y < Stride; y++) {
			for (int x = 0; x < Stride; x++) {
				char const c = x < int(rows[y].size()) ? rows[y][x] : ' ';
				Ground & g = ground[std::size_t(y) * Stride + x];
				g.IsInside = c != ' ';
				g.IsWater = c == 'w' || c == 'S' || c == 'D';
				g.IsBeach = c == 'b';
				g.IsRock = c == 'r' || c == 'C';
				g.IsCliff = c == 'C';
				g.IsRamp = c == '/';
				g.IsSwamp = c == 's' || c == 'S';
				g.IsPaved = c == 'p';
				g.IsTown = c == 'h';
				g.IsFalls = c == 'D';
				g.Height = c == 'H' ? 4 : 0;
			}
		}
		Cells = Classify(ground, Stride);
	}

	CellKinds At(int x, int y) const { return(Cells[std::size_t(y) * Stride + x]); }
	bool Has(int x, int y, unsigned kind) const { return((At(x, y).Kinds & kind) != 0); }
};


bool Stands(Terms const & terms, CellKinds const & cell, bool water, bool storm = false, bool snow = false)
{
	Conditions now;
	now.IsStorm = storm;
	now.IsSnowTheater = snow;
	now.IsWaterNow = water;
	return(Fits(terms, cell, now));
}


void Test_Parsing(void)
{
	int unknown = -1;
	Terms terms = Parse("Shore, swamp ,FALLS", &unknown);
	Check(terms.IsLocked && terms.Kinds == (KIND_SHORE | KIND_SWAMP | KIND_FALLS) && unknown == 0, "a list with spaces and any case is read");
	Check(Parse("Water").Kinds == KIND_WATER && Parse("OpenWater").Kinds == KIND_OPEN_WATER, "Water and OpenWater are different kinds");
	Check(Parse("CliffEdge").Kinds == KIND_CLIFF_EDGE && Parse("Urban").Kinds == KIND_URBAN && Parse("Air").Kinds == KIND_AIR, "the other kinds are read");
	Check(!Parse("").IsLocked && !Parse(" , ").IsLocked && !Parse("none").IsLocked, "an empty list and none bind a type to nothing");
	terms = Parse("Watr", &unknown);
	Check(terms.IsLocked && terms.Kinds == 0 && unknown == 1, "a list of unknown names still locks the type and is counted");
	CellKinds everything;
	everything.Kinds = 0x7F;
	Check(!Stands(terms, everything, true), "a type locked to no known kind stands nowhere");
	Check(Clamp_Range(0) == 1 && Clamp_Range(5) == 5 && Clamp_Range(200) == MAX_RANGE, "HabitatRange is kept between 1 and 15");
}


void Test_Water(void)
{
	MapType const map({
		"..........",
		".bwwwwwww.",
		".bwwwwwww.",
		".bwwwwwww.",
		".bwwwwwww.",
		".bwwwwwww.",
		".bwwwwwww.",
		".bwwwwwww.",
		"..........",
		"..........",
	});
	Check(map.Has(5, 4, KIND_WATER) && map.Has(5, 4, KIND_OPEN_WATER) && !map.Has(5, 4, KIND_SHORE), "the middle of a lake is open water");
	Check(map.Has(2, 4, KIND_WATER) && map.Has(2, 4, KIND_SHORE) && !map.Has(2, 4, KIND_OPEN_WATER), "water beside the beach is shore");
	Check(!map.Has(3, 4, KIND_SHORE) && !map.Has(3, 4, KIND_OPEN_WATER), "water two cells from the beach is neither shore nor open");
	Check(map.Has(4, 4, KIND_OPEN_WATER), "water three cells from the beach is open");
	Check(map.Has(1, 4, KIND_SHORE) && !map.Has(1, 4, KIND_WATER), "beach is shore and not water");
	Check(!map.Has(0, 4, KIND_SHORE) && map.At(0, 4).Kinds == KIND_AIR, "ground behind the beach has no kind but air");

	Terms const water = Parse("Water");
	Terms const shore = Parse("Shore");
	Check(Stands(water, map.At(5, 4), true) && !Stands(water, map.At(1, 4), false) && !Stands(water, map.At(0, 4), false), "a water animal stands in water only");
	Check(Stands(shore, map.At(1, 4), false) && Stands(shore, map.At(2, 4), true) && !Stands(shore, map.At(5, 4), true), "a shore animal stands on the beach and in the shallows");
	Check(!Stands(water, map.At(5, 4), false), "water that a low bridge covers is closed to it");
	Check(!Stands(shore, map.At(1, 4), true), "beach that is under water now is closed too");

	MapType const edge({ "wwwww", "wwwww", "wwwww", "wwwww", "wwwww" });
	Check(edge.Has(0, 0, KIND_OPEN_WATER) && edge.Has(2, 2, KIND_OPEN_WATER), "the map's edge is not land");
}


void Test_Swamp(void)
{
	MapType const map({ "....", ".ss.", ".sS.", "...." });
	Terms const swamp = Parse("Swamp");
	Check(Stands(swamp, map.At(1, 1), false) && Stands(swamp, map.At(2, 2), true), "swamp counts dry and wet");
	Check(!Stands(swamp, map.At(0, 0), false), "ground beside a swamp is not swamp");
}


void Test_Falls(void)
{
	std::vector<std::string> rows(20, std::string(20, 'w'));
	rows[10][2] = 'D';
	rows[10][4] = '.';
	rows[3][2] = 's';
	MapType const map(rows);
	Terms falls = Parse("Falls");
	Check(falls.Range == 5, "HabitatRange is 5 cells by default");
	Check(Stands(falls, map.At(7, 10), true) && !Stands(falls, map.At(8, 10), true), "water within 5 cells of a dam is falls, the sixth cell is not");
	Check(!Stands(falls, map.At(4, 10), false), "dry ground beside the falls is not");
	Check(!Stands(falls, map.At(2, 3), false), "swamp seven cells away is out of the default range");
	falls.Range = Clamp_Range(7);
	Check(Stands(falls, map.At(2, 3), false), "and inside a range of 7");
	Check(!Stands(falls, map.At(7, 15), true) && map.At(7, 15).FallCells == 8, "distance runs in a circle, rounded up");
}


/*
 * The Pacific Northwest's own sets: twelve bogs from tile 1000 on and five mountain blocks behind them, of which the second is
 * a waterfall, the fourth a spring and the third has no line in the control file.
 */
void Test_Own_Sets(void)
{
	RMGMountain::Table table;
	struct { int Place; char const * Line; } const lines[] = { { 1, "range,WE,-,10" }, { 2, "fall,WE,-,5" }, { 4, "spring,WE,-,1" }, { 5, "crag,-,-,5" } };
	for (auto const & line : lines) {
		RMGMountain::Block block;
		if (RMGMountain::Read_Block(line.Place, line.Line, block)) {
			table.push_back(block);
		}
	}
	Check(table.size() == 4, "the four lines are blocks");
	OwnSets sets;
	sets.SwampFirst = 1000;
	sets.SwampCount = 12;
	sets.MountainFirst = 1012;
	sets.MountainCount = 5;
	sets.IsFalls = RMGMountain::Flowing_Blocks(table, sets.MountainCount);
	Check(sets.IsFalls == std::vector<bool>({ false, true, false, true, false }), "a waterfall and a spring are the blocks something runs out of");
	Check(RMGMountain::Flowing_Blocks(table, 3) == std::vector<bool>({ false, true, false }) && RMGMountain::Flowing_Blocks(table, 0).empty(), "a set shorter than its lines keeps to its own tiles");

	auto const ground_of = [&](int tile, OwnSets const & own) {
		Ground ground;
		ground.IsInside = true;
		Add_Own_Sets(ground, tile, own);
		return(ground);
	};
	Check(ground_of(1000, sets).IsSwamp && ground_of(1011, sets).IsSwamp && !ground_of(1011, sets).IsCliff, "the first and the last bog are swamp");
	Check(!ground_of(999, sets).IsSwamp && !ground_of(1012, sets).IsSwamp, "the tiles before and after them are not");
	Check(ground_of(1012, sets).IsCliff && !ground_of(1012, sets).IsFalls, "a straight piece of a range is cliff and no waterfall");
	Check(ground_of(1013, sets).IsCliff && ground_of(1013, sets).IsFalls && ground_of(1015, sets).IsFalls, "a waterfall and a spring are cliff and falls");
	Check(ground_of(1014, sets).IsCliff && !ground_of(1014, sets).IsFalls, "a tile without a line is cliff only");
	Check(!ground_of(1017, sets).IsCliff && !ground_of(-1, sets).IsCliff && !ground_of(-1, sets).IsSwamp, "behind the set and without a tile there is nothing");
	Ground const plain = ground_of(0, OwnSets());
	Check(!plain.IsSwamp && !plain.IsCliff && !plain.IsFalls && !ground_of(-1, OwnSets()).IsCliff, "a theater without sets of its own is unchanged");
	Ground old;
	old.IsFalls = true;
	Add_Own_Sets(old, 1012, sets);
	Check(old.IsFalls, "what a cell was stays");

	// A river that runs out of the mountain in the left column, twelve cells long, and a bog beside its end.
	int const stride = 14;
	std::vector<Ground> ground(std::size_t(stride) * stride);
	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			Ground & cell = ground[std::size_t(y) * stride + x];
			cell.IsInside = true;
			cell.IsWater = y == 6 && x > 1;
			cell.IsRock = x < 2 && y >= 4 && y <= 8;
			Add_Own_Sets(cell, cell.IsRock ? 1013 : (y == 9 && x == 5 ? 1003 : 0), sets);
		}
	}
	std::vector<CellKinds> const cells = Classify(ground, stride);
	Terms const falls = Parse("Falls");
	Terms const swamp = Parse("Swamp");
	Check(Stands(falls, cells[6 * stride + 6], true) && !Stands(falls, cells[6 * stride + 7], true), "the river below a mountain's waterfall is falls for 5 cells");
	Check(Stands(swamp, cells[9 * stride + 5], false) && Stands(falls, cells[9 * stride + 5], false), "a bog beside it is swamp, and falls too");
	Check(!Stands(swamp, cells[9 * stride + 6], false), "the ground beside the bog is neither");
}


void Test_Cliff_Edge(void)
{
	MapType const map({
		"HHHHHHH",
		"HHHHHHH",
		"CCCCCCC",
		"CCCCCCC",
		".......",
		".......",
		".......",
	});
	Terms const edge = Parse("CliffEdge");
	Check(Stands(edge, map.At(3, 1), false), "ground above a cliff is its edge");
	Check(!Stands(edge, map.At(3, 0), false), "the second row back is not");
	Check(!Stands(edge, map.At(3, 4), false), "the foot of the cliff is not");
	Check(!Stands(edge, map.At(3, 2), false), "the rock is not");
	MapType const flat({ "....", ".CC.", "....", "...." });
	Check(!flat.Has(1, 0, KIND_CLIFF_EDGE), "rock without a drop has no edge");
}


void Test_Urban(void)
{
	std::vector<std::string> rows(12, std::string(12, '.'));
	rows[5][5] = 'h';
	rows[10][10] = 'p';
	rows[5][7] = 'w';
	rows[4][5] = 'r';
	MapType const map(rows);
	Terms const urban = Parse("Urban");
	Check(Stands(urban, map.At(8, 5), false) && !Stands(urban, map.At(9, 5), false), "ground within 3 cells of a house is urban");
	Check(Stands(urban, map.At(7, 7), false) && !Stands(urban, map.At(8, 8), false), "in a circle");
	Check(Stands(urban, map.At(10, 10), false) && !Stands(urban, map.At(11, 11), false), "pavement counts for its own cell only");
	Check(!Stands(urban, map.At(7, 5), true) && !Stands(urban, map.At(5, 4), false), "water and rock beside the house do not count");
}


void Test_Conditions(void)
{
	MapType const map({ "ww ", "www", "bbb" });
	Terms air = Parse("Air");
	Check(Stands(air, map.At(0, 2), false) && Stands(air, map.At(0, 0), true) && Stands(air, map.At(0, 0), false), "an animal of the air stands anywhere on the map");
	Check(!Stands(air, map.At(2, 0), false), "but not off it");
	air.IsStormOnly = true;
	Check(!Stands(air, map.At(0, 0), true) && Stands(air, map.At(0, 0), true, true), "a storm animal exists only in a storm");
	bool any = false;
	for (char const * list : { "Water", "OpenWater", "Shore", "Swamp", "Falls", "CliffEdge", "Urban", "Air" }) {
		for (CellKinds cell : map.Cells) {
			cell.Kinds |= 0x7F;
			cell.FallCells = 0;
			any = any || Stands(Parse(list), cell, true, true, true);
		}
	}
	Check(!any, "no habitat exists in the Snow theater, storm or not");
	Check(Stands(Terms(), CellKinds(), false, false, true), "a type without Habitat= is never held back, in snow or off the map");
}


void Test_Frames(void)
{
	using namespace WildFrames;
	Check(Start_Stand(8, 8) == 64 && Start_Firing(8, 8, 8) == 128 && Start_Hide(8, 8, 8, 6) == 176, "walk 8, stand 8 and fire 6 frames in 8 facings");
	Check(Start_Death(8, 8, 8, 6, 0) + 12 == 188, "an animal that does not hide has 188 body frames");
	Check(Start_Death(8, 8, 8, 6, 6) + 12 == 236, "one that hides has 236");
	Check(Stand_Step(0, 0, 8) == 0 && Stand_Step(3, 0, 8) == 0 && Stand_Step(4, 0, 8) == 1 && Stand_Step(32, 0, 8) == 0, "the standing loop steps every 4 frames");
	Check(Stand_Step(0, 3, 8) == 3 && Stand_Step(100, 0, 1) == 0 && Stand_Step(100, 5, 0) == 0, "it is offset per animal, and one picture does not move");
	Check(Fire_Step(11, 6) == 0 && Fire_Step(10, 6) == 0 && Fire_Step(9, 6) == 1 && Fire_Step(0, 6) == 5, "the attack runs from its first picture to its last");

	int depth = 0;
	int frames = 0;
	while (depth < 6 && frames < 100) depth = Next_Depth(depth, true, unsigned(++frames), 6);
	Check(depth == 6 && frames == 24 && Hide_Step(depth, 6) == 5, "hiding takes 24 frames and ends on the last picture");
	Check(Next_Depth(6, true, 28, 6) == 6 && Next_Depth(6, false, 28, 6) == 5 && Next_Depth(6, false, 29, 6) == 6, "it stays hidden, and comes up one step at a time");
	Check(Hide_Step(1, 6) == 0 && Next_Depth(0, false, 28, 6) == 0 && Next_Depth(3, true, 28, 0) == 0, "the first step shows the first picture; a type without the block never hides");
}


void Test_Behavior_Names(void)
{
	using namespace WildRules;
	Check(Parse_Behavior("Shock") == BEHAVIOR_SHOCK && Parse_Behavior("ambush") == BEHAVIOR_AMBUSH && Parse_Behavior("PACK") == BEHAVIOR_PACK, "behaviors are read in any case");
	Check(Parse_Behavior("") == BEHAVIOR_NONE && Parse_Behavior("Growl") == BEHAVIOR_NONE, "an unknown behavior is none");
}


void Test_Director_Numbers(void)
{
	using namespace WildRules;
	Check(Species_Number(1200, 120, 8, 30) == 8 && Species_Number(600, 120, 8, 30) == 5, "one animal for each share of the habitat, up to the most of its kind");
	Check(Species_Number(119, 120, 8, 30) == 0 && Species_Number(0, 120, 8, 30) == 0, "a habitat too small for one stays empty");
	Check(Species_Number(600, 120, 8, 0) == 0 && Species_Number(600, 120, 8, 60) == 8 && Species_Number(480, 120, 8, 15) == 2, "the setting's strength scales it, and off means none");
	Check(Species_Number(600, 0, 8, 30) == 0 && Species_Number(600, 120, 0, 30) == 0, "a type without the director's keys is never placed");
	Check(Species_Number(60000, 1, 8, 100) == 8, "a whole map of water does not overflow");

	Check(Pack_Size(8, 3, 4, 3) == 3 && Pack_Size(5, 3, 4, 3) == 3 && Pack_Size(4, 3, 4, 3) == 4 && Pack_Size(2, 3, 4, 3) == 0, "a pack is whole or missing");
	Check(Pack_Size(3, 1, 2, 1) == 1 && Pack_Size(1, 1, 2, 2) == 1 && Pack_Size(0, 1, 1, 1) == 0, "animals that live alone need no pack");

	std::vector<int> numbers{ 8, 4, 2, 5, 4, 8 };
	Trim(numbers, 18);
	int sum = 0;
	for (int const number : numbers) sum += number;
	Check(sum == 18 && numbers[2] == 2 && numbers[0] <= 4 && numbers[5] <= 4, "the largest kinds give way first");
	Check(Is_Near(0, 0, 6) && Is_Near(3, -4, 6) && !Is_Near(6, 0, 6) && !Is_Near(-5, 5, 6), "distance between packs is round");
	std::vector<int> few{ 3, 0, 1 };
	Trim(few, 18);
	Check(few[0] == 3 && few[1] == 0 && few[2] == 1, "a map below the limit keeps all");
}


void Test_Shock(void)
{
	using namespace WildRules;
	std::vector<bool> lake(49, true);
	std::vector<int> open = Conduct(lake, 3);
	Check(open[24] == 0 && open[25] == 1 && open[0] == 3 && open[6] == 3, "in open water the shock reaches every cell within its radius");

	// A wall of land beside the animal, with a gap at the bottom.
	std::vector<bool> wall = lake;
	for (int y = 0; y < 6; y++) wall[y * 7 + 4] = false;
	std::vector<int> const round = Conduct(wall, 3);
	Check(round[3 * 7 + 5] == -1 && round[4] == -1 && round[3 * 7 + 2] == 1, "land stops it");
	Check(round[6 * 7 + 4] == 3 && round[6 * 7 + 5] == -1, "the way round counts, not the distance through the air");

	std::vector<bool> shore = lake;
	shore[24] = false;
	Check(Conduct(shore, 3)[25] == -1, "on land there is no shock");
	Check(Conduct(lake, 2)[0] == -1, "a square of the wrong size conducts nothing");
	Check(Shock_Damage(40, 0) == 40 && Shock_Damage(40, 1) == 20 && Shock_Damage(40, 3) == 5 && Shock_Damage(3, 3) == 1 && Shock_Damage(40, -1) == 0, "it halves with every cell");
}


void Test_Ways(void)
{
	using namespace WildRules;
	// A lake of 7 x 7 cells, cut in two by a spit of land in column 3 that may have a gap.
	std::vector<bool> lake(49, true);
	for (int y = 0; y < 7; y++) lake[y * 7 + 3] = false;
	auto const water = [&](int x, int y, int) { return(bool(lake[y * 7 + x])); };
	std::vector<bool> const cut = Walk(7, 1, 3, water);
	Check(cut[3 * 7 + 1] && cut[0] && cut[6 * 7 + 2] && !cut[3 * 7 + 3], "an animal gets to every cell of its own water");
	Check(!cut[3 * 7 + 5] && !cut[6], "the water behind a spit of land is out of its reach, though it is habitat too");
	lake[6 * 7 + 3] = true;
	Check(Walk(7, 1, 3, water)[3 * 7 + 5], "a gap far off lets it through");

	// Two rings of pavement that meet at a corner only, and a rule against cutting corners.
	std::vector<bool> const corner{ true, true, false, true, true, false, false, false, true };
	auto const paved = [&](int x, int y, int facing) {
		Step const step = Facing_Step(facing);
		return(corner[y * 3 + x] && (step.X == 0 || step.Y == 0 || (corner[y * 3 + x - step.X] && corner[(y - step.Y) * 3 + x])));
	};
	Check(Walk(3, 0, 0, paved)[4] && !Walk(3, 0, 0, paved)[8], "the direction of a step is judged too");

	// A river that steps down one level at row 2: nobody swims up or down the fall.
	auto const river = [](int, int y, int facing) { return((y < 2) == (y - Facing_Step(facing).Y < 2)); };
	Check(Walk(5, 2, 4, river)[2 * 5] && !Walk(5, 2, 4, river)[1 * 5 + 2], "the pool below a waterfall is cut off from the river above");

	Check(Walk(7, 9, 3, water) == std::vector<bool>(49) && Walk(0, 0, 0, water).empty(), "from outside the square nothing is reached");
}


void Test_Storm_Number(void)
{
	using namespace WildRules;
	Check(Storm_Number(5, 6, 0, 0, 6) == 5 && Storm_Number(6, 4, 0, 0, 6) == 4, "a storm brings a pack, up to the most of its kind");
	Check(Storm_Number(6, 6, 4, 4, 6) == 2 && Storm_Number(6, 6, 6, 6, 6) == 0, "those that are still there count");
	Check(Storm_Number(6, 6, 0, 5, 6) == 1 && Storm_Number(3, 2, 5, 9, 6) == 0, "all kinds of a storm share one limit");
}


void Test_Growing_And_Slowing(void)
{
	using namespace WildRules;
	Check(Is_Grown(100, 200, 3000, 2700), "one that lived through the storm and is old enough grows up");
	Check(!Is_Grown(300, 200, 9000, 2700), "one born during the storm does not");
	Check(!Is_Grown(100, 200, 2000, 2700) && !Is_Grown(100, -1, 9000, 2700), "nor a young one, nor one without a storm");
	Check(Slowed(10, 50) == 5 && Slowed(10, 0) == 10 && Slowed(1, 99) == 1 && Slowed(0, 50) == 0, "a slowed unit still moves, a standing one still stands");
}


void Test_Wind(void)
{
	using namespace WildRules;
	Check(Drift_Step(0, 1024).X == 0 && Drift_Step(0, 1024).Y == -18 && Drift_Step(2, 0).X == 9 && Drift_Step(2, 0).Y == 0, "the wind sets the way and the speed");
	Check(Drift_Step(3, 1024).X == 12 && Drift_Step(3, 1024).Y == 12 && Drift_Step(7, 1024).X == -12 && Drift_Step(7, 1024).Y == -12, "a slanting wind is no faster");
	Check(Follow_Height(300, 700, 10) == 310 && Follow_Height(300, 295, 10) == 295 && Follow_Height(300, 0, 5) == 295, "a cliff lifts a drifting animal bit by bit");
}



void Test_Glow(void)
{
	using namespace WildGlow;
	Check(Darkness(0.0f, 1.0f, false) == 0.0f && Darkness(0.0f, 1.0f, true) == 1.0f && Darkness(0.4f, 0.0f, true) == 0.4f && Darkness(0.2f, 2.0f, true) == 1.0f,
		"only a storm animal glows by day, and only in a storm");

	Check(Rod_Charge(0, 3) == ROD_IDLE && Rod_Charge(3, 3) == 1.0f && Rod_Charge(9, 3) == 1.0f && Rod_Charge(-1, 3) == ROD_IDLE, "a kite glows from its idle light to full");
	Check(Rod_Charge(1, 3) > Rod_Charge(0, 3) && Rod_Charge(2, 3) > Rod_Charge(1, 3) && Rod_Charge(0, 0) == 1.0f, "each bolt makes it brighter");
	Check(Rod_Factor(0, 3, 11, 6, false) == ROD_FLASH && Rod_Factor(0, 3, -1, 6, false) == ROD_IDLE && Rod_Factor(0, 3, 0, 6, false) == ROD_IDLE, "it flashes as it discharges");
	bool falls = true;
	bool calm = true;
	for (int countdown = 11; countdown > 0; countdown--) {
		falls = falls && Rod_Factor(0, 3, countdown, 6, false) > Rod_Factor(0, 3, countdown - 1, 6, false);
		calm = calm && Rod_Factor(0, 3, countdown, 6, true) == ROD_IDLE;
	}
	Check(falls, "the flash only falls");
	Check(calm, "no flash with reduced flashes");

	// A minute of one cyst at 60 pictures a second: the range, and the times it crosses its middle upwards.
	float low = 10.0f;
	float high = 0.0f;
	float most_step = 0.0f;
	float last = Storm_Flicker(0.0, 7, false);
	bool steady = true;
	std::vector<double> rises;
	for (int i = 1; i < 3600; i++) {
		double const at = i / 60.0;
		float const now = Storm_Flicker(at, 7, false);
		low = std::min(low, now);
		high = std::max(high, now);
		most_step = std::max(most_step, std::abs(now - last));
		if (last < FLICKER_STEADY && now >= FLICKER_STEADY) {
			rises.push_back(at);
		}
		last = now;
		steady = steady && Storm_Flicker(at, 7, true) == FLICKER_STEADY;
	}
	Check(low >= FLICKER_LOW && high <= FLICKER_HIGH && high - low > 0.35f, "a cyst's flicker stays in its range and uses it");
	Check(most_step < 0.15f, "it never jumps from one picture to the next");
	double shortest = 60.0;
	double longest = 0.0;
	for (std::size_t i = 1; i < rises.size(); i++) {
		shortest = std::min(shortest, rises[i] - rises[i - 1]);
		longest = std::max(longest, rises[i] - rises[i - 1]);
	}
	Check(rises.size() > 10 && longest > 3.0 * shortest, "it is no regular blink");
	Check(steady, "reduced flashes hold it at the middle");
	float apart = 0.0f;
	for (int i = 0; i < 600; i++) {
		apart = std::max(apart, std::abs(Storm_Flicker(i / 10.0, 7, false) - Storm_Flicker(i / 10.0, 8, false)));
	}
	Check(apart > 0.2f && Storm_Flicker(12.3, 7, false) == Storm_Flicker(12.3, 7, false), "two cysts do not flicker together");
}

}


int main(void)
{
	Test_Parsing();
	Test_Water();
	Test_Swamp();
	Test_Falls();
	Test_Own_Sets();
	Test_Cliff_Edge();
	Test_Urban();
	Test_Conditions();
	Test_Frames();
	Test_Behavior_Names();
	Test_Director_Numbers();
	Test_Shock();
	Test_Ways();
	Test_Storm_Number();
	Test_Growing_And_Slowing();
	Test_Wind();
	Test_Glow();
	std::printf("%s (%d failures)\n", Failures == 0 ? "PASS" : "FAIL", Failures);
	return(Failures == 0 ? 0 : 1);
}
