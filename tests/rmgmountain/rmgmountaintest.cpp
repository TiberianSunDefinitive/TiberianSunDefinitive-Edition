/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's mountains: what is read from a control file, that every range is closed and
// joined, which blocks it is built of, the shore a range by the water needs, and that no start is cut off.

#include "rmgmountain.h"
#include "rmgsymmetry.h"

#include <cstdint>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace RMGMountain;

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
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + (int)(State % (std::uint32_t)(hi - lo + 1));
	}
};

// The first set of mountains as its control file lists it.
char const * const LINES[] = {
	"range,WE,-,10", "range,WE,-,8", "range,WE,-,2", "fall,WE,-,5", "range,NS,-,10", "range,NS,-,8",
	"end,W,-,5", "end,E,-,5", "end,N,-,5", "end,S,-,5", "corner,WS,-,5", "corner,ES,-,5", "corner,WN,-,5", "corner,EN,-,5",
	"spur,WES,-,5", "massif,-,-,5", "massif,-,-,6", "massif,-,-,6", "crag,-,-,8", "needle,-,-,5", "crag,-,-,2",
	"stack,-,-,4", "stack,-,-,6", "stack,-,-,8", "slide,-,-,5", "taken,WE,-,1", "taken,NS,-,1", "spring,WE,-,1",
	"coast,WE,S,5", "coast,NS,E,5", "headland,W,ES,5",
};

// The blocks that came later: the other sides of coasts, headlands, spurs and falls.
char const * const LATER_LINES[] = {
	"coast,WE,N,5", "coast,NS,W,5", "headland,E,WN,5", "headland,N,ES,5", "headland,S,WN,5", "spur,WEN,-,5", "spur,ENS,-,5", "spur,WNS,-,5",
	"fall,NS,-,5", "fall,WE,N,5", "fall,NS,W,5",
};

Table Read_All()
{
	Table table;
	int place = 0;
	for (char const * line : LINES) {
		Block block;
		if (Read_Block(++place, line, block)) table.push_back(block);
	}
	return table;
}

Table Read_Later()
{
	Table table = Read_All();
	int place = (int)table.size();
	for (char const * line : LATER_LINES) {
		Block block;
		if (Read_Block(++place, line, block)) table.push_back(block);
	}
	return table;
}

bool Is_Refused(int place, std::string const & line)
{
	Block block;
	return !Read_Block(place, line, block);
}

void Check_Reading()
{
	Table const table = Read_All();
	Check(table.size() == sizeof(LINES) / sizeof(LINES[0]), "every line of the first set is read");
	Check(table[14].What == Kind::SPUR && table[14].Joints == (WEST | EAST | SOUTH) && table[14].Weight == 5, "a line gives kind, joints and weight");
	Check(table[30].What == Kind::HEADLAND && table[30].Joints == WEST && table[30].Water == (EAST | SOUTH), "and the sides in the water");
	Block block;
	Check(Read_Later().size() == table.size() + sizeof(LATER_LINES) / sizeof(LATER_LINES[0]), "so is every one that came later");
	Check(Read_Block(1, "fall,WE,N,5", block) && block.Water == NORTH && Read_Block(1, "fall,NS,W,5", block) && block.Water == WEST, "a fall may have its foot in the north or in the west");
	Check(Read_Block(1, "fall,WE,S,5", block) && block.Water == 0 && Read_Block(1, "fall,NS,E,5", block) && block.Water == 0, "in the south and in the east it needs no word");
	Check(Is_Refused(1, "fall,WE,W,5") && Is_Refused(1, "fall,WE,NS,5") && Is_Refused(1, "fall,W,N,5"), "but not at a joint, nor on two sides");
	Check(Read_Block(43, "giant,-,-,4", block) && block.What == Kind::GIANT && block.Joints == 0 && block.Weight == 4 && (Bit(Kind::GIANT) & DRY_RANGE) == 0,
		"a giant beyond the edge is a block of its own and no part of a range");
	Check(Is_Refused(1, "giant,WE,-,4") && Is_Refused(1, "giant,-,S,4") && Is_Refused(1, "giant"), "it joins nothing and stands in no water");
	Check(Read_Block(1, " range , WE , - , 10 ", block) && block.Weight == 10, "blanks do not matter");
	Check(Is_Refused(1, "") && Is_Refused(1, ",,,") && Is_Refused(1, "range") && Is_Refused(1, "range,WE,-") && Is_Refused(1, "range,WE,-,5,5"),
		"a line with too few or too many parts is refused");
	Check(Is_Refused(1, "volcano,-,-,5") && Is_Refused(1, "Range,WE,-,5") && Is_Refused(1, "rang,WE,-,5"), "so is a kind nobody knows");
	Check(Is_Refused(1, "range,WX,-,5") && Is_Refused(1, "range,WW,-,5") && Is_Refused(1, "range,we,-,5") && Is_Refused(1, "range,WEWE,-,5")
		&& Is_Refused(1, "range,,-,5") && Is_Refused(1, "range,--,-,5") && Is_Refused(1, "spur,WENSW,-,5"), "sides that are none, or twice the same");
	Check(Is_Refused(1, "range,WE,-,0") && Is_Refused(1, "range,WE,-,-5") && Is_Refused(1, "range,WE,-,101") && Is_Refused(1, "range,WE,-,99999999999")
		&& Is_Refused(1, "range,WE,-,5x") && Is_Refused(1, "range,WE,-,") && Is_Refused(1, "range,WE,-,0x5"), "a weight that is no number from 1 to 100");
	Check(Is_Refused(1, "range,WS,-,5") && Is_Refused(1, "corner,WE,-,5") && Is_Refused(1, "end,WE,-,5") && Is_Refused(1, "end,-,-,5") && Is_Refused(1, "spur,WE,-,5")
		&& Is_Refused(1, "massif,W,-,5") && Is_Refused(1, "stack,WE,-,5"), "joints that do not go with the kind");
	Check(Is_Refused(1, "range,WE,S,5") && Is_Refused(1, "coast,WE,-,5") && Is_Refused(1, "coast,WE,W,5") && Is_Refused(1, "headland,W,WS,5") && Is_Refused(1, "headland,W,-,5"),
		"and water where the kind has none, or a joint is");
	Check(Is_Refused(0, "range,WE,-,5") && Is_Refused(-3, "range,WE,-,5") && Is_Refused(PLACES + 1, "range,WE,-,5"), "a place no set has");
	Check(Is_Refused(1, std::string(20000, ',')) && Is_Refused(1, std::string(20000, 'W') + ",WE,-,5") && Is_Refused(1, "range," + std::string(20000, 'W') + ",-,5"), "a very long line does no harm");

	Check(Can_Run(table, ALONG_X) && Can_Run(table, ALONG_Y) && !Can_Run(table, WEST | SOUTH), "the first set has ranges both ways");
	Table no_end = table;
	std::erase_if(no_end, [](Block const & line) { return line.What == Kind::END && line.Joints == EAST; });
	Check(!Can_Run(no_end, ALONG_X) && Can_Run(no_end, ALONG_Y), "without one of the ends there are none that way");
	Check(!Can_Run(Table(), ALONG_X), "an empty table has none at all");
}

void Check_Sides()
{
	Check(Opposite(WEST | SOUTH) == (EAST | NORTH) && Opposite(ALONG_X) == ALONG_X && Opposite(0) == 0, "half a turn changes every side for the one across");
	Check(Swapped(WEST) == NORTH && Swapped(EAST) == SOUTH && Swapped(ALONG_X) == ALONG_Y && Swapped(Swapped(WEST | SOUTH)) == (WEST | SOUTH), "swapping X and Y turns west into north and east into south");
}

// Is every joint met by the one across, or leads off the map, and does no box lie on another?
bool Is_Whole(Range const & range)
{
	std::set<std::pair<int, int>> places;
	for (Box const & box : range) {
		if (!places.insert({box.X, box.Y}).second || box.Joints == 0) return false;
		for (Sides side = WEST; side <= SOUTH; side <<= 1) {
			if ((box.Joints & side) == 0) {
				if (box.Out & side) return false;
				continue;
			}
			int const next = Neighbour(range, box, side);
			if ((box.Out & side) ? next >= 0 : (next < 0 || (range[next].Joints & Opposite(side)) == 0)) return false;
		}
	}
	return true;
}

Fit Open_Ground(int, int)
{
	return Fit::YES;
}

void Check_Courses()
{
	Table const table = Read_All();
	Source roll{4711};
	bool is_whole = true;
	bool is_long = true;
	bool is_built = true;
	bool is_varied = true;
	int turns = 0;
	for (int n = 0; n < 2000; n++) {
		Course course;
		course.X = 100;
		course.Y = 100;
		course.Along = (n & 1) ? EAST : SOUTH;
		course.Aside = (n & 1) ? ((n & 2) ? NORTH : SOUTH) : ((n & 2) ? WEST : EAST);
		course.Wanted = 2 + n % 6;
		course.IsOneWay = (n & 4) != 0;
		Range range = Draw_Course(table, course, Open_Ground, roll);
		is_whole = is_whole && Is_Whole(range);
		is_long = is_long && (int)range.size() == course.Wanted;
		if (course.IsOneWay) is_whole = is_whole && Side_Count(range[0].Joints) == 1;
		for (Box const & box : range) turns += Side_Count(box.Joints) == 2 && !Is_Straight(box.Joints) ? 1 : 0;

		is_built = is_built && Choose_Blocks(table, range, DRY_RANGE, roll);
		for (Box const & box : range) {
			is_built = is_built && box.Block >= 0 && table[box.Block].Joints == box.Joints && (Bit(table[box.Block].What) & DRY_RANGE) != 0;
			for (Sides side = WEST; side <= SOUTH; side <<= 1) {
				int const next = (box.Joints & side) ? Neighbour(range, box, side) : -1;
				is_varied = is_varied && (next < 0 || range[next].Block != box.Block);
			}
		}
	}
	Check(is_whole, "every joint of a range is met by another");
	Check(is_long, "on open ground a range is as long as asked for");
	Check(turns > 1000, "ranges turn");
	Check(is_built, "every box gets a block with its joints, and none with crystals or water");
	Check(is_varied, "no block stands beside itself");

	Course straight;
	straight.Turning = 0;
	straight.Wanted = 6;
	straight.IsOneWay = true;
	Range const line = Draw_Course(table, straight, Open_Ground, roll);
	Check(line.size() == 6 && line.back().Y == 0 && line.back().X == 5 * BOX, "a range that is not to turn runs straight");

	// A map of thirty cells: the range leaves it, or stops at the wall.
	auto map = [](int x, int y) { return x + BOX <= 0 || y + BOX <= 0 || x >= 30 || y >= 30 ? Fit::OUTSIDE : (x == 16 && y < 24) ? Fit::NO : Fit::YES; };
	bool is_ending = true;
	int out = 0;
	for (int n = 0; n < 500; n++) {
		Course course;
		course.X = 0;
		course.Y = 8;
		course.Wanted = 12;
		Range range = Draw_Course(table, course, map, roll);
		is_ending = is_ending && Is_Whole(range) && Choose_Blocks(table, range, DRY_RANGE, roll);
		for (Box const & box : range) {
			is_ending = is_ending && map(box.X, box.Y) == Fit::YES;
			out += box.Out != 0 ? 1 : 0;
		}
	}
	Check(is_ending && out > 100, "a range that leaves the map stays open there, one before a wall is closed");
	Check(Draw_Course(table, Course(), [](int, int) { return Fit::NO; }, roll).empty(), "without ground there is no range");

	Table few;
	for (Block const & block : table) {
		if (block.What == Kind::RANGE || block.What == Kind::END) few.push_back(block);
	}
	bool is_straight = true;
	for (int n = 0; n < 200; n++) {
		Range const range = Draw_Course(few, Course(), Open_Ground, roll);
		is_straight = is_straight && !range.empty() && Is_Whole(range);
		for (Box const & box : range) is_straight = is_straight && (Side_Count(box.Joints) == 1 || Is_Straight(box.Joints));
	}
	Check(is_straight, "without corners in the table ranges do not turn");

	Range bent = Draw_Course(table, straight, Open_Ground, roll);
	bent[2].Joints = WEST | SOUTH;
	Check(!Choose_Blocks(few, bent, DRY_RANGE, roll), "a box nothing fits is reported");
	Table one = {Block{1, Kind::RANGE, ALONG_X, 0, 5}, Block{2, Kind::END, WEST, 0, 5}, Block{3, Kind::END, EAST, 0, 5}};
	Range same = Draw_Course(one, straight, Open_Ground, roll);
	Check(same.size() == 6 && Choose_Blocks(one, same, DRY_RANGE, roll), "one straight piece alone still makes a range");
}

void Check_Taking_Out()
{
	Table const table = Read_All();
	Source roll{99};
	Course course;
	course.Turning = 0;
	course.Wanted = 6;
	course.IsOneWay = true;
	Range range = Draw_Course(table, course, Open_Ground, roll);
	Choose_Blocks(table, range, DRY_RANGE, roll);
	Range middle = range;
	Take_Out(middle, 2);
	Check(middle.size() == 5 && middle[1].Joints == WEST && middle[2].Joints == EAST && middle[1].Block < 0 && middle[2].Block < 0 && middle[0].Block >= 0, "the neighbours of a box taken out become ends");
	Check(Choose_Blocks(table, middle, DRY_RANGE, roll) && table[middle[1].Block].What == Kind::END && table[middle[2].Block].What == Kind::END, "and get the block of one");
	Range second = range;
	Take_Out(second, 1);
	Check(second.size() == 4, "a box left without a joint goes too");
	Range gone = range;
	while (!gone.empty()) Take_Out(gone, 0);
	Take_Out(gone, 0);
	Take_Out(range, 17);
	Take_Out(range, -1);
	Check(range.size() == 6, "a box that is not there cannot be taken out");
}

bool Is_Same(Point const & a, Point const & b)
{
	return a.X == b.X && a.Y == b.Y;
}

Point Beyond(Point const & from, Point const & to)
{
	return Point{2 * to.X - from.X, 2 * to.Y - from.Y};
}

void Check_Shorelines()
{
	Frame frame;
	frame.X = 10;
	frame.Y = 20;
	Check(Is_Same(frame.At(0, 0), {10, 20}) && Is_Same(frame.At(3, 9), {13, 29}) && frame.Ahead() == EAST, "a block with its foot in the south is seen as it lies");
	frame.Foot = EAST;
	Check(Is_Same(frame.At(3, 9), {19, 23}) && frame.Ahead() == SOUTH, "with its foot in the east the range runs south");
	frame.Foot = NORTH;
	frame.IsMirrored = true;
	Check(Is_Same(frame.At(3, 9), {14, 18}) && frame.Ahead() == WEST, "in the north the water lies above, and mirrored the range runs west");
	frame.Foot = WEST;
	Check(Is_Same(frame.At(0, 8), {9, 27}) && frame.Ahead() == NORTH, "and in the west it lies to the left");

	Table const table = Read_All();
	Table const later = Read_Later();
	Source roll{31};
	unsigned const kinds = DRY_RANGE | Bit(Kind::COAST) | Bit(Kind::HEADLAND);
	bool is_whole = true;
	bool is_clean = true;
	bool is_met = true;
	bool is_open = true;
	bool is_turned = true;
	int known[3] = {0, 0, 0};
	int known_later[3] = {0, 0, 0};
	for (int n = 0; n < 4 * 2 * 3 * 2 * 2; n++) {
		WetChain chain;
		chain.View.X = 100;
		chain.View.Y = 100;
		chain.View.Foot = 1u << (n & 3);
		chain.View.IsMirrored = (n & 4) != 0;
		chain.What = (Foothold)(n / 8 % 3);
		chain.Behind = 1 + n / 24 % 2;
		chain.Ahead = chain.What == Foothold::HEADLAND ? 1 : 1 + n / 48;

		Range range = Boxes_Of(chain);
		is_whole = is_whole && Is_Whole(range) && (int)range.size() == chain.Behind + chain.Ahead + 1 && range[chain.Behind].X == 100 && range[chain.Behind].Y == 100;
		if (Is_Known(table, range, kinds)) {
			known[n / 8 % 3]++;
			is_whole = is_whole && Choose_Blocks(table, range, kinds, roll);
			for (Box const & box : range) is_whole = is_whole && table[box.Block].Water == box.Water;
		}
		if (chain.What == Foothold::FALL) {
			known_later[2] += Has(later, Bit(Kind::FALL), range[chain.Behind].Joints, range[chain.Behind].Water);
		} else {
			known_later[n / 8 % 3] += Is_Known(later, range, kinds);
		}

		// The copies of a map turn its boxes as they turn a footprint.
		for (int copy = 0; copy < 4; copy++) {
			using namespace RMGSymmetry;
			auto turned = [&](Box const & box) { return Transform_Footprint({box.X, box.Y}, BOX, BOX, 391, Mode::FourWay, copy); };
			RMGSymmetry::Point const corner = turned(range[chain.Behind]);
			Range const there = Boxes_Of(RMGMountain::Turned(chain, {corner.X, corner.Y}, copy));
			is_turned = is_turned && there.size() == range.size();
			for (std::size_t i = 0; i < range.size() && is_turned; i++) {
				RMGSymmetry::Point const at = turned(range[i]);
				Sides joints = copy >= 2 ? Swapped(range[i].Joints) : range[i].Joints;
				joints = (copy & 1) != 0 ? Opposite(joints) : joints;
				is_turned = there[i].X == at.X && there[i].Y == at.Y && there[i].Joints == joints;
			}
		}

		// 1 is dry, 2 is wet.
		Shoreline const shore = Shoreline_Of(chain);
		std::map<std::pair<int, int>, int> wanted;
		for (Wish const & wish : shore.Wishes) wanted[{wish.At.X, wish.At.Y}] |= wish.IsWater ? 2 : 1;
		for (auto const & cell : wanted) is_clean = is_clean && cell.second != 3;
		auto at = [&](Point const & point) { return wanted.count({point.X, point.Y}) ? wanted[{point.X, point.Y}] : 0; };
		for (Bank const & bank : shore.Banks) {
			is_met = is_met && at(bank.Dry) == 1 && at(bank.Wet) == 1 && at(Beyond(bank.Wet, bank.Dry)) == 1 && at(Beyond(bank.Dry, bank.Wet)) == 2;
			is_met = is_met && std::abs(bank.Dry.X - bank.Wet.X) + std::abs(bank.Dry.Y - bank.Wet.Y) == 1;
		}
		for (Point const & open : shore.Open) is_open = is_open && at(open) == 2;
		is_open = is_open && !shore.Open.empty() && shore.Banks.size() == 2;
	}
	Check(is_whole, "a range by the water is joined and closed, and every block has its water where the range has it");
	Check(is_clean, "no cell is to be dry and wet at once");
	Check(is_met, "a shore meets the block between two dry cells, with land behind them and water before them");
	Check(is_open, "and open water lies before the foot");
	Check(is_turned, "a chain turns with the copy of the map, and its boxes with it");
	Check(known[0] == 2 * 2 * 4 && known[1] == 2 * 2, "the first set has coasts to the south and to the east, and a headland to the south-east");
	Check(known_later[0] == 4 * 2 * 4 && known_later[1] == 4 * 2 * 2 && known_later[2] == 4 * 2 * 4, "with the later blocks they look to every side, and the falls as well");

	WetChain chain;
	Shoreline const coast = Shoreline_Of(chain);
	Check(Is_Same(coast.Banks[0].Dry, {-1, 8}) && Is_Same(coast.Banks[0].Wet, {0, 8}), "the shore of a coast begins at the corner of its block");
	Check(Is_Same(coast.Banks[1].Dry, {9, 8}) && Is_Same(coast.Banks[1].Wet, {8, 8}), "with the water to its west it lies a cell further east, as those shores are drawn");
	chain.View.IsMirrored = true;
	Shoreline const mirrored = Shoreline_Of(chain);
	Check(Is_Same(mirrored.Banks[0].Dry, {9, 8}) && Is_Same(mirrored.Banks[0].Wet, {8, 8}) && Is_Same(mirrored.Banks[1].Dry, {-1, 8}) && Is_Same(mirrored.Banks[1].Wet, {0, 8}),
		"whichever way the range is counted");
	chain.View.Foot = EAST;
	chain.View.IsMirrored = false;
	Shoreline const across = Shoreline_Of(chain);
	Check(Is_Same(across.Banks[0].Dry, {8, -1}) && Is_Same(across.Banks[0].Wet, {8, 0}) && Is_Same(across.Banks[1].Dry, {8, 8}) && Is_Same(across.Banks[1].Wet, {8, 7}),
		"a bank that runs east and west lies at the corner on both sides");

	chain.View.Foot = SOUTH;
	chain.What = Foothold::HEADLAND;
	Shoreline const headland = Shoreline_Of(chain);
	Check(Is_Same(headland.Banks[1].Dry, {16, 0}) && Is_Same(headland.Banks[1].Wet, {16, 1}), "behind a headland the shore begins one cell down its side");
	chain.View.Foot = WEST;
	chain.View.IsMirrored = true;
	Shoreline const northern = Shoreline_Of(chain);
	Check(Is_Same(northern.Banks[1].Dry, {8, -9}) && Is_Same(northern.Banks[1].Wet, {7, -9}), "and behind one that runs north with the sea to its west right at its corner");

	chain.View.Foot = SOUTH;
	chain.View.IsMirrored = false;
	chain.What = Foothold::FALL;
	Shoreline const fall = Shoreline_Of(chain);
	Check(Is_Same(fall.Banks[0].Dry, {2, 8}) && Is_Same(fall.Banks[0].Wet, {3, 8}) && Is_Same(fall.Banks[1].Dry, {7, 8}) && Is_Same(fall.Banks[1].Wet, {6, 8}),
		"the river of a fall leaves between its third and its sixth cell");

	Check(Coast_Count(100, 40, true) == 0 && Coast_Count(8000, 0, true) == 0 && Coast_Count(800, 40, false) == 0, "a pond has no cliffs, nor has a map without any");
	Check(Coast_Count(3000, 40, true) == 1 && Coast_Count(12000, 40, true) == 3 && Coast_Count(2000000000, 100, true) == 3 && Coast_Count(9000, 100, false) == 1,
		"a sea gets one to three, a large lake one");
}

void Check_Ways()
{
	Table const table = Read_All();
	Source roll{7};
	Ways ground(80, 60);
	for (int y = 0; y < 60; y++) {
		for (int x = 0; x < 80; x++) ground.Set_Open(x, y, 4);
	}
	Link const across = {{40, 5}, {40, 55}};
	Check(ground.Is_Joined(across), "open ground is joined");

	Course course;
	course.X = 0;
	course.Y = 26;
	course.Turning = 0;
	course.Wanted = 10;
	course.IsOneWay = true;
	std::vector<Range> wall = {Draw_Course(table, course, Open_Ground, roll)};
	Choose_Blocks(table, wall[0], DRY_RANGE, roll);
	int const removed = Open_Ways(ground, wall, {across});
	bool is_middle = removed == 1 && wall[0].size() == 9;
	for (Box const & box : wall[0]) is_middle = is_middle && (box.X != 32 || box.Y != 26) ;
	Check(is_middle && Is_Whole(wall[0]), "a range from edge to edge loses the box in the middle of the way");
	Ways after = ground;
	for (Box const & box : wall[0]) after.Close(box);
	Check(after.Is_Joined(across), "and then there is a way");
	Check(Open_Ways(ground, wall, {across}) == 0, "nothing more is taken out");

	Ways narrow(80, 60);
	for (int y = 0; y < 60; y++) {
		for (int x = 0; x < 80; x++) {
			if (y != 30 || x >= 70) narrow.Set_Open(x, y, 4);
		}
	}
	std::vector<Range> plug = {Draw_Course(table, course, Open_Ground, roll)};
	Open_Ways(narrow, plug, {across});
	Ways plugged = narrow;
	for (Box const & box : plug[0]) plugged.Close(box);
	Check(plugged.Is_Joined(across) && plug[0].size() >= 7, "where the only way is at the side, only the boxes in it go");

	std::vector<Range> kept = {Draw_Course(table, course, Open_Ground, roll)};
	Check(Open_Ways(ground, kept, {{{40, 5}, {200, 200}}, {{-4, 2}, {40, 55}}}) == 0 && kept[0].size() == 10, "places that were not joined before ask for nothing");

	Ways stairs(10, 1);
	for (int x = 0; x < 10; x++) stairs.Set_Open(x, 0, x);
	Ways cliff(10, 1);
	for (int x = 0; x < 10; x++) cliff.Set_Open(x, 0, x < 5 ? 0 : 4);
	Check(stairs.Is_Joined({{0, 0}, {9, 0}}) && !cliff.Is_Joined({{0, 0}, {9, 0}}), "a step leads up one level, not a cliff");
	Ways none(0, 0);
	Check(!none.Is_Joined({{0, 0}, {0, 0}}), "a map without cells has no ways");
}

void Check_Counts()
{
	Check(Range_Count(0, 50, 1) == 0 && Range_Count(20000, 0, 1) == 0, "without cliffs there are no mountains");
	Check(Range_Count(8000, 40, 1) == 1 && Range_Count(20000, 40, 1) == 2 && Range_Count(66000, 40, 1) == 6, "one range on a small map, six on a large one");
	Check(Range_Count(66000, 40, 2) == 3 && Range_Count(8000, 40, 4) == 1, "a symmetric map plans those of one copy");
	Check(Range_Count(2000000000, 2000000000, 1) == 12 && Range_Count(66000, 100, 1) == 12, "never more than twelve");
	Check(Lone_Count(66000, 40, 1) == 8 && Lone_Count(8000, 40, 1) == 1 && Lone_Count(-5, 40, 1) == 0, "the massifs that stand alone grow with the map");
}

}


int main()
{
	Check_Reading();
	Check_Sides();
	Check_Courses();
	Check_Taking_Out();
	Check_Shorelines();
	Check_Ways();
	Check_Counts();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
