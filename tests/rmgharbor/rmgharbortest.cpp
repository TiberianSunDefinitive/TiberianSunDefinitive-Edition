/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's small harbors on a made-up island: which pieces a harbor is laid from, that nothing it
// lays closes a way on land or water, and that every side of a symmetric map gets the same one.

#include "rmgharbor.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

using namespace RMGHarbor;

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

constexpr int SIZE = 160;			// cells of the map along each side
constexpr int FIRST = 40;			// the first and the last cell of the island
constexpr int LAST = 119;
constexpr int SUM = SIZE - 1;

// A square island with a straight shore on all four sides, of pieces two cells long or of single ones.
Board Island(bool is_long)
{
	Board board(0, 0, SIZE, SIZE);
	for (int y = 0; y < SIZE; y++) {
		for (int x = 0; x < SIZE; x++) {
			Ground & ground = board.Cells[board.Index(x, y)];
			ground.Is = Land::WATER;
			ground.IsOpenWater = true;
			if (x >= FIRST && x <= LAST && y >= FIRST && y <= LAST) {
				ground.Is = Land::GROUND;
				ground.IsOpenWater = false;
				ground.IsFree = true;
				ground.IsReached = true;
			}
		}
	}
	for (int order = 0; order < SIDES; order++) {
		Way const water = WATERS[order];
		bool const is_along_x = water == Way::SOUTH || water == Way::NORTH;
		bool const is_plus = water == Way::SOUTH || water == Way::EAST;
		for (int along = FIRST + 2; along < LAST - 1; along++) {
			for (int out = 0; out < 2; out++) {
				// The island ends in the row before the shore, whose outer row is water.
				int const across = is_plus ? LAST + out : FIRST - out;
				Ground & ground = is_along_x ? board.Cells[board.Index(along, across)] : board.Cells[board.Index(across, along)];
				int const deep = is_plus ? out : 1 - out;
				int const half = is_long ? along % 2 : 0;
				int const length = is_long ? 2 : 1;
				ground.Is = out == 0 ? Land::BEACH : Land::WATER;
				ground.IsOpenWater = false;
				ground.Shore = (signed char)(order * 8 + (is_long ? 0 : 3));
				ground.SubTile = (unsigned char)(is_along_x ? deep * length + half : half * 2 + deep);
			}
		}
	}
	return board;
}

Table Things(void)
{
	Table table;
	for (char const * const line : {"BOATX,boat,x,moored,10", "BOATY,boat,y,moored,10", "WRECKX,wreck,x,sunk,10", "WRECKY,wreck,y,sunk,10",
		"SHEDS,shed,S,shed,10", "SHEDE,shed,E,shed,10", "SHEDN,shed,N,shed,10", "SHEDW,shed,W,shed,10", "POTS,pots,-,gear,10", "SKIFF,skiff,-,beach+inland,10"}) {
		Item item;
		if (!Read_Item(line, item)) continue;
		bool const is_large = item.Kind == "wreck";
		int const length = is_large ? 3 : item.Kind == "boat" || item.Kind == "shed" ? 2 : 1;
		item.Width = item.Faces == Way::Y ? 1 : length;
		item.Height = item.Faces == Way::X ? 1 : length;
		table.push_back(item);
	}
	return table;
}

Put const * Put_At(Harbor const & harbor, Offset const & at)
{
	for (Put const & put : harbor.Puts) {
		if (put.X == at.X && put.Y == at.Y) return &put;
	}
	return nullptr;
}

Fault Try(Board const & board, std::vector<Offset> const & starts, Frame const & frame, Plan const & plan, Harbor & harbor)
{
	Table const table = Things();
	Builder builder(board, table, starts, frame, -1);
	Fault fault = builder.Lay(plan);
	if (fault == Fault::NONE) fault = builder.Check(plan);
	harbor = builder.Result();
	return fault;
}

bool Is_Piece(Put const * put, int set, int piece)
{
	return put != nullptr && put->Set == set && put->Piece == piece;
}

}

int main()
{
	Check(ROAD_TO_QUAY >= 20, "a quay can reach across twenty clear cells");
	// The table.
	Item item;
	Check(Read_Item("SEINEMX,seinem,x,moored,10", item) && item.Name == "SEINEMX" && item.Kind == "seinem" && item.Faces == Way::X && item.Places == MOORED && item.Weight == 10, "a boat of the table");
	Check(Read_Item("TROLLBY,trollb,y,beach+inland,10", item) && item.Places == (BEACH | INLAND) && Read_Item("POTS,pots,-,gear,8", item) && item.Faces == Way::ANY, "places are joined, and a thing may have no side");
	Check(!Read_Item("SEINEMX,seinem,X,moored,10", item) && !Read_Item("SEINEMX,seinem,x,port,10", item) && !Read_Item("SEINEMX,seinem,x,moored,0", item) && !Read_Item("SEINEMX,seinem,x,moored", item)
		&& !Read_Item("SEINEMX,seinem,x,moored,10,1", item) && !Read_Item(",seinem,x,moored,10", item), "whatever is written another way is refused");
	Check(Things().size() == 10, "the things of this test");

	// The shore.
	auto beside = [](int shore, int subtile) {
		Ground ground;
		ground.Shore = (signed char)shore;
		ground.SubTile = (unsigned char)subtile;
		return Water_Beside(ground);
	};
	Check(beside(3, 0) == Way::SOUTH && beside(3, 1) == Way::ANY && beside(11, 0) == Way::EAST && beside(11, 1) == Way::ANY && beside(19, 0) == Way::ANY && beside(19, 1) == Way::NORTH
		&& beside(27, 0) == Way::ANY && beside(27, 1) == Way::WEST, "the cell of land in a shore of one cell");
	Check(beside(0, 1) == Way::SOUTH && beside(0, 2) == Way::ANY && beside(8, 2) == Way::EAST && beside(8, 1) == Way::ANY && beside(16, 3) == Way::NORTH && beside(24, 1) == Way::WEST && beside(4, 0) == Way::ANY && beside(-1, 0) == Way::ANY,
		"and in one of two, but not in a bend");

	// The frame.
	bool is_turned = true;
	for (Way const water : WATERS) {
		for (int const dir : {1, -1}) {
			Frame const frame = {50, 70, water, dir};
			is_turned = is_turned && frame.Side(0, 1) == water && frame.Side(0, -1) == Turned(water, 1) && frame.Side(1, 0) == Turned(frame.Side(-1, 0), 1);
			for (int copy = 0; copy < 4; copy++) {
				Frame const own = Copy_Of(frame, SUM, RMGSymmetry::Mode::FourWay, copy);
				for (int cell = 0; cell < 100; cell++) {
					Offset const at = frame.At(cell % 10 - 5, cell / 10 - 3);
					Offset const there = own.At(cell % 10 - 5, cell / 10 - 3);
					RMGSymmetry::Point const wanted = RMGSymmetry::Transform_Cell({at.X, at.Y}, SUM, RMGSymmetry::Mode::FourWay, copy);
					is_turned = is_turned && wanted.X == there.X && wanted.Y == there.Y;
				}
				is_turned = is_turned && own.Water == Turned(water, copy);
			}
		}
	}
	Check(is_turned, "a frame turned to another side of the map takes all its cells along");

	// The drawings.
	Design design;
	Check(!Draw(Sort::VILLAGE, 4, 5, false, design) && Draw(Sort::VILLAGE, 5, 5, false, design) && Draw(Sort::CANNERY, 3, 5, true, design) && !Draw(Sort::CANNERY, 2, 5, true, design), "a quay needs three cells of shore, and its ends one each");
	Check(Draw(Sort::LANDING, 1, 5, false, design) && !Draw(Sort::LANDING, 9, 5, true, design), "a landing needs one, and no wall");

	// A village on the south shore.
	Harbor harbor;
	std::vector<Offset> const starts = {{80, 80}};
	Frame const south = {60, LAST, Way::SOUTH, 1};
	Draw(Sort::VILLAGE, 6, 5, false, design);
	Check(Try(Island(false), starts, south, design.Core, harbor) == Fault::NONE && harbor.Puts.size() == 23, "a quay with its wharf");
	Check(Is_Piece(Put_At(harbor, south.At(0, 0)), HalfCliff::FURTHER_SEA_WALLS, 41) && Is_Piece(Put_At(harbor, south.At(5, 1)), HalfCliff::FURTHER_SEA_WALLS, 40), "the ends of its wall, each toward the wall");
	Check(Is_Piece(Put_At(harbor, south.At(1, 0)), HalfCliff::FURTHER_QUAYS, 0) && Is_Piece(Put_At(harbor, south.At(2, 1)), HalfCliff::FURTHER_QUAYS, 4) && Put_At(harbor, south.At(2, 1))->Is.Ramp == 2
		&& Put_At(harbor, south.At(2, 1))->Is.Is == Land::GROUND && Put_At(harbor, south.At(1, 1))->Is.Is == Land::WATER, "the slope to the deck rises toward the sea");
	Check(Is_Piece(Put_At(harbor, south.At(2, 2)), HalfCliff::FURTHER_WHARVES, 5) && Is_Piece(Put_At(harbor, south.At(2, 6)), HalfCliff::FURTHER_WHARVES, 3) && Is_Piece(Put_At(harbor, south.At(2, 5)), HalfCliff::FURTHER_WHARVES, 7)
		&& Put_At(harbor, south.At(2, 2))->Is.Level == 1, "a piece of the deck for the sides it goes on to, one level up");

	Check(Try(Island(true), starts, {61, LAST, Way::SOUTH, 1}, design.Core, harbor) == Fault::NONE && harbor.Puts.size() == 27
		&& Is_Piece(Put_At(harbor, {60, LAST}), PLAIN_SHORE, 3) && Is_Piece(Put_At(harbor, {67, LAST + 1}), PLAIN_SHORE, 3), "the halves left over of longer pieces of shore are filled");

	Draw(Sort::LANDING, 1, 5, false, design);
	Plan landing = design.Core;
	landing.Fronts.push_back({2, Front::RAMP});
	landing.Rafts.push_back({2, 5, Raft::GANGWAY_PLUS});
	bool is_piece = true;
	int const heads[SIDES] = {8, 9, 10, 11};
	for (int order = 0; order < SIDES; order++) {
		Way const water = WATERS[order];
		int const across = water == Way::SOUTH || water == Way::EAST ? LAST : FIRST;
		bool const is_along_x = water == Way::SOUTH || water == Way::NORTH;
		Frame const frame = {is_along_x ? 80 : across, is_along_x ? across : 80, water, 1};
		is_piece = is_piece && Try(Island(true), {}, frame, landing, harbor) == Fault::NONE;
		is_piece = is_piece && Is_Piece(Put_At(harbor, frame.At(0, 0)), HalfCliff::FURTHER_QUAYS, heads[order]) && Is_Piece(Put_At(harbor, frame.At(3, 1)), HalfCliff::FURTHER_QUAYS, 12 + order)
			&& Is_Piece(Put_At(harbor, frame.At(3, 5)), HalfCliff::FURTHER_FLOATS, 2 + (is_along_x ? 3 : 0));
	}
	Check(is_piece, "a landing with its boat ramp and a float on every side of the island");

	// What a harbor may not do.
	Draw(Sort::VILLAGE, 6, 5, false, design);
	Check(Try(Island(false), {{62, LAST - 10}}, south, design.Core, harbor) == Fault::START, "none near a start");
	Board board = Island(false);
	board.Cells[board.Index(62, LAST)].Front = 0;
	Check(Try(board, starts, south, design.Core, harbor) == Fault::FRONT, "nor before a house by the water");
	board = Island(false);
	board.Cells[board.Index(62, LAST)].IsBarred = true;
	Check(Try(board, starts, south, design.Core, harbor) == Fault::SHORE, "nor on the way along the sea");
	board = Island(false);
	board.Cells[board.Index(66, LAST)].IsWall = true;
	Check(Try(board, starts, south, design.Core, harbor) == Fault::MEETS, "nor with an end before a wall that goes on");
	board = Island(false);
	board.Cells[board.Index(62, LAST + 4)].IsOpenWater = false;
	Check(Try(board, starts, south, design.Core, harbor) == Fault::WATER, "nor over what is no open water");
	board = Island(false);
	for (int x = 0; x < SIZE; x++) {
		for (int y = LAST + 9; y < SIZE; y++) {
			board.Cells[board.Index(x, y)].Is = Land::CLOSED;
		}
	}
	Check(Try(board, starts, south, design.Core, harbor) == Fault::SHIPS, "nor where it leaves ships no way three cells wide");
	board = Island(false);
	for (int x = 0; x < SIZE; x++) {
		for (int y = LAST + 7; y < SIZE; y++) {
			board.Cells[board.Index(x, y)].Is = Land::CLOSED;
		}
	}
	Check(Try(board, starts, south, design.Core, harbor) == Fault::WATER, "a deck needs one cell of open water before the opposite bank");
	board = Island(false);
	for (int x = 58; x < 70; x++) {
		board.Cells[board.Index(x, LAST - 1)].Is = Land::CLOSED;
	}
	Check(Try(board, starts, south, design.Core, harbor) == Fault::LOST, "nor where its quay cannot be reached");
	board = Island(false);
	board.Cells[board.Index(south.At(1, 3).X, south.At(1, 3).Y)].Level = 1;
	Check(Try(board, starts, south, design.Core, harbor) == Fault::EDGE, "and its deck is left by its slope alone");
	Plan plan = design.Core;
	plan.Mole = {{3, 3}, {3, 4}};
	Check(Try(Island(false), starts, south, plan, harbor) == Fault::SHORE, "a breakwater must start at the shore");
	plan.Mole = {{3, 2}, {3, 3}, {3, 4}};
	Check(Try(Island(false), starts, south, plan, harbor) == Fault::NONE
		&& Is_Piece(Put_At(harbor, south.At(3, 2)), HalfCliff::FURTHER_BREAKWATERS, 1)
		&& Is_Piece(Put_At(harbor, south.At(3, 3)), HalfCliff::FURTHER_BREAKWATERS, 1)
		&& Is_Piece(Put_At(harbor, south.At(3, 4)), HalfCliff::FURTHER_BREAKWATERS, 6),
		"the root connects north to shore and south to the mole, with a north-facing tip");
	plan.Mole.push_back({3, 5});
	Check(Try(Island(false), starts, south, plan, harbor) == Fault::PIECES, "a breakwater cannot occupy the deck");

	// The search on a map with four sides.
	Country country;
	country.Area = Island(true);
	country.Starts = {{60, 60}, {99, 99}};
	country.Settled = {{70, 110}};
	country.Mode = RMGSymmetry::Mode::FourWay;
	country.Sum = SUM;
	Table const table = Things();
	for (Sort const sort : {Sort::VILLAGE, Sort::LANDING}) {
		Report report;
		std::vector<Harbor> const harbors = Find_Harbor(country, table, sort, report, Source{8502});
		bool is_alike = harbors.size() == 4;
		for (int copy = 1; copy < (int)harbors.size(); copy++) {
			is_alike = is_alike && harbors[copy].Objects.size() == harbors[0].Objects.size() && !harbors[0].Objects.empty() && harbors[copy].Puts.size() == harbors[0].Puts.size();
			for (Put const & put : harbors[0].Puts) {
				RMGSymmetry::Point const at = RMGSymmetry::Transform_Cell({put.X, put.Y}, SUM, country.Mode, copy);
				Put const * const own = Put_At(harbors[copy], {at.X, at.Y});
				is_alike = is_alike && own != nullptr && own->Set == put.Set && own->Is.Is == put.Is.Is && own->Is.Level == put.Is.Level;
			}
			for (int i = 0; is_alike && i < (int)harbors[0].Objects.size(); i++) {
				Object const & object = harbors[0].Objects[i];
				Object const & other = harbors[copy].Objects[i];
				RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({object.X, object.Y}, table[object.Line].Width, table[object.Line].Height, SUM, country.Mode, copy);
				is_alike = at.X == other.X && at.Y == other.Y && table[object.Line].Kind == table[other.Line].Kind;
			}
		}
		Check(is_alike, sort == Sort::VILLAGE ? "the same village on every side of a symmetric map" : "and the same landing");

		Report again;
		std::vector<Harbor> const seconds = Find_Harbor(country, table, sort, again, Source{8502});
		bool is_same = seconds.size() == harbors.size() && again.Tried == report.Tried;
		for (int i = 0; is_same && i < (int)harbors.size(); i++) {
			is_same = seconds[i].At.X == harbors[i].At.X && seconds[i].At.Y == harbors[i].At.Y && seconds[i].Objects.size() == harbors[i].Objects.size();
		}
		Check(is_same, "one seed gives one harbor");
	}
	Report report;
	Check(Find_Harbor(country, table, Sort::CANNERY, report, Source{8502}).empty() && report.Sites == 0, "no wharf of a cannery without one");
	country.Taken = {{60, LAST}, {60, FIRST}, {FIRST, 60}, {LAST, 60}, {99, LAST}, {99, FIRST}, {FIRST, 99}, {LAST, 99}};
	Check(Find_Harbor(country, table, Sort::LANDING, report, Source{8502}).empty(), "nor a second harbor near the first");
	Check(Most_Harbors(10000, 1) == 1 && Most_Harbors(20000, 1) == 2 && Most_Harbors(40000, 1) == 3 && Most_Harbors(40000, 4) == 1, "how many harbors a map may have");

	// Tokyo Blue-Zone Metropolitan Super-Port [Harbors] contract table & Style::TOKYO layouts.
	Check(Parse_Style("") == Style::COASTAL && Parse_Style("Coastal") == Style::COASTAL
		&& Parse_Style("Tokyo") == Style::TOKYO && Parse_Style(" metro ") == Style::TOKYO
		&& LINES == 128, "Parse_Style resolves Coastal default and Tokyo metropolitan super-port style");

	Table tk_table;
	char const * const tk_lines[] = {
		"TKPTUGX,tkptug,x,moored,30", "TKPTUGY,tkptug,y,moored,30",
		"TKPPATX,tkppat,x,moored,35", "TKPPATY,tkppat,y,moored,35",
		"TKPFERX,tkpfer,x,moored,35", "TKPFERY,tkpfer,y,moored,35",
		"TKPFDRX,tkpfdr,x,moored+sunk,30", "TKPFDRY,tkpfdr,y,moored+sunk,30",
		"TKPBRGX,tkpbrg,x,sunk,35", "TKPBRGY,tkpbrg,y,sunk,35",
		"TKPBUOY1,tkpbuoy1,-,sunk,20", "TKPBUOY2,tkpbuoy2,-,sunk,20",
		"TKPCN1X,tkpcn1,x,inland+beach,35", "TKPCN1Y,tkpcn1,y,inland+beach,35",
		"TKPCN2X,tkpcn2,x,inland+beach,30", "TKPCN2Y,tkpcn2,y,inland+beach,30",
		"TKPRFRX,tkprfr,x,inland,25", "TKPRFRY,tkprfr,y,inland,25",
		"TKPGEAR1,tkpgear1,-,gear,35", "TKPGEAR2,tkpgear2,-,gear+beach,30",
		"TKPGEAR3,tkpgear3,-,gear+beach,30", "TKPBOLR1,tkpbolr1,-,gear,25",
		"TKPFLG01,tkpflg01,-,gear+inland,30",
		"TKPCN3X,tkpcn3,x,inland,35", "TKPCN3Y,tkpcn3,y,inland,35",
		"TKPRFR2X,tkprfr2,x,inland,28", "TKPRFR2Y,tkprfr2,y,inland,28",
		"TKPLNG1X,tkplng1,x,gear+inland,26", "TKPLNG1Y,tkplng1,y,gear+inland,26",
		"TKPCARX,tkpcar,x,moored+sunk,40", "TKPCARY,tkpcar,y,moored+sunk,40",
		"TKPSEC1X,tkpsec1,x,gear+inland,22", "TKPSEC1Y,tkpsec1,y,gear+inland,22",
		"TKPRAD01,tkprad01,-,gear+inland,26",
		"TKPSHDS,tkpshd,S,shed,35", "TKPSHDE,tkpshd,E,shed,35", "TKPSHDN,tkpshd,N,shed,35", "TKPSHDW,tkpshd,W,shed,35",
		"TKPCOLS,tkpcol,S,ice,35",  "TKPCOLE,tkpcol,E,ice,35",  "TKPCOLN,tkpcol,N,ice,35",  "TKPCOLW,tkpcol,W,ice,35",
		"TKPFULS,tkpful,-,fuel,35",
		"TKPCRNS,tkpcrn,S,crane,35", "TKPCRNE,tkpcrn,E,crane,35", "TKPCRNN,tkpcrn,N,crane,35", "TKPCRNW,tkpcrn,W,crane,35",
		"TKPLITS,tkplit,-,light,35",
		"TKPHRBS,tkphrb,S,landmark+inland,35", "TKPHRBE,tkphrb,E,landmark+inland,35", "TKPHRBN,tkphrb,N,landmark+inland,35", "TKPHRBW,tkphrb,W,landmark+inland,35",
		"TKPCNTS,tkpcnt,S,inland,24", "TKPCNTE,tkpcnt,E,inland,24", "TKPCNTN,tkpcnt,N,inland,24", "TKPCNTW,tkpcnt,W,inland,24",
		"TKPFRYS,tkpfry,S,terminal+inland,35", "TKPFRYE,tkpfry,E,terminal+inland,35", "TKPFRYN,tkpfry,N,terminal+inland,35", "TKPFRYW,tkpfry,W,terminal+inland,35",
		"TKPGNTS,tkpgnt,S,gantry+inland,35", "TKPGNTE,tkpgnt,E,gantry+inland,35", "TKPGNTN,tkpgnt,N,gantry+inland,35", "TKPGNTW,tkpgnt,W,gantry+inland,35",
		"TKPRTGS,tkprtg,S,yard+inland,30", "TKPRTGE,tkprtg,E,yard+inland,30", "TKPRTGN,tkprtg,N,yard+inland,30", "TKPRTGW,tkprtg,W,yard+inland,30",
		"TKPSLOS,tkpslo,S,silo+inland,30", "TKPSLOE,tkpslo,E,silo+inland,30", "TKPSLON,tkpslo,N,silo+inland,30", "TKPSLOW,tkpslo,W,silo+inland,30",
		"TKPGATS,tkpgat,S,gate+inland,30", "TKPGATE,tkpgat,E,gate+inland,30", "TKPGATN,tkpgat,N,gate+inland,30", "TKPGATW,tkpgat,W,gate+inland,30",
		"TKPPWRS,tkppwr,x,power+inland,28", "TKPPWRE,tkppwr,y,power+inland,28",
		"TKPDRYS,tkpdry,x,yard+inland,30", "TKPDRYE,tkpdry,y,yard+inland,30"
	};
	bool tk_parse_ok = true;
	unsigned tk_metro_bits = 0;
	for (char const * const ln : tk_lines) {
		Item tk_it;
		if (!Read_Item(ln, tk_it)) {
			tk_parse_ok = false;
			continue;
		}
		tk_metro_bits |= tk_it.Places;
		bool const ns = (tk_it.Faces == Way::EAST || tk_it.Faces == Way::WEST || tk_it.Faces == Way::Y);
		if (tk_it.Kind == "tkpcar") {
			tk_it.Width = ns ? 2 : 7;
			tk_it.Height = ns ? 7 : 2;
		} else if (tk_it.Kind == "tkpfdr") {
			tk_it.Width = ns ? 2 : 5;
			tk_it.Height = ns ? 5 : 2;
		} else if (tk_it.Kind == "tkpgnt") {
			tk_it.Width = ns ? 5 : 3;
			tk_it.Height = ns ? 3 : 5;
		} else if (tk_it.Kind == "tkprtg" || tk_it.Kind == "tkpcn3") {
			tk_it.Width = ns ? 3 : 4;
			tk_it.Height = ns ? 4 : 3;
		} else if (tk_it.Kind == "tkpshd" || tk_it.Kind == "tkpcol" || tk_it.Kind == "tkpcn1") {
			tk_it.Width = 2; tk_it.Height = 2;
		} else if (tk_it.Kind == "tkpbrg" || tk_it.Kind == "tkpfry" || tk_it.Kind == "tkpcnt"
			|| tk_it.Kind == "tkpgat" || tk_it.Kind == "tkpdry") {
			tk_it.Width = ns ? 2 : 4;
			tk_it.Height = ns ? 4 : 2;
		} else if (tk_it.Kind == "tkpfer" || tk_it.Kind == "tkppat") {
			tk_it.Width = ns ? 1 : 4;
			tk_it.Height = ns ? 4 : 1;
		} else if (tk_it.Kind == "tkphrb" || tk_it.Kind == "tkpslo" || tk_it.Kind == "tkppwr" || tk_it.Kind == "tkpcn2" || tk_it.Kind == "tkprfr2") {
			tk_it.Width = ns ? 2 : 3;
			tk_it.Height = ns ? 3 : 2;
		} else if (tk_it.Kind == "tkptug") {
			tk_it.Width = ns ? 1 : 3;
			tk_it.Height = ns ? 3 : 1;
		} else if (tk_it.Kind == "tkprfr" || tk_it.Kind == "tkplng1") {
			tk_it.Width = ns ? 1 : 2;
			tk_it.Height = ns ? 2 : 1;
		} else {
			tk_it.Width = 1; tk_it.Height = 1;
		}
		tk_table.push_back(tk_it);
	}
	constexpr unsigned ALL_METRO_BITS = GANTRY | TERMINAL | SILO | GATE | POWER | YARD_WORK | LANDMARK;
	Check(tk_parse_ok && tk_table.size() == 80 && (tk_metro_bits & ALL_METRO_BITS) == ALL_METRO_BITS,
		"Tokyo Metropolitan [Harbors] 80-item catalog parses cleanly with all 7 metro place bits");

	// Verify oriented lookup across all 4 shores for key Tokyo maritime & metro footprints (7x2, 5x2, 4x1, 3x5, 4x3).
	bool tk_orient_ok = true;
	auto find_idx = [&](char const * nm) {
		for (int i = 0; i < (int)tk_table.size(); i++) {
			if (tk_table[i].Name == nm) return i;
		}
		return -1;
	};
	for (Way const w : WATERS) {
		Frame const f = {80, 80, w, 1};
		bool const along_x = (w == Way::SOUTH || w == Way::NORTH);
		int const gnt = Find_Line(tk_table, find_idx("TKPGNTS"), {GANTRY, true, 0, 0, 3, 5}, f);
		int const rtg = Find_Line(tk_table, find_idx("TKPRTGS"), {YARD_WORK, true, 0, 0, 3, 4}, f);
		int const car = Find_Line(tk_table, find_idx("TKPCARX"), {MOORED, true, 0, 0, 4, 7}, f);
		int const fdr = Find_Line(tk_table, find_idx("TKPFDRX"), {MOORED, false, 0, 0, 3, 5}, f);
		int const pat = Find_Line(tk_table, find_idx("TKPPATX"), {MOORED, false, 0, 0, 2, 4}, f);
		tk_orient_ok = tk_orient_ok
			&& gnt >= 0 && tk_table[gnt].Width == (along_x ? 3 : 5) && tk_table[gnt].Height == (along_x ? 5 : 3)
			&& rtg >= 0 && tk_table[rtg].Width == (along_x ? 4 : 3) && tk_table[rtg].Height == (along_x ? 3 : 4)
			&& car >= 0 && tk_table[car].Width == (along_x ? 7 : 2) && tk_table[car].Height == (along_x ? 2 : 7)
			&& fdr >= 0 && tk_table[fdr].Width == (along_x ? 2 : 5) && tk_table[fdr].Height == (along_x ? 5 : 2)
			&& pat >= 0 && tk_table[pat].Width == (along_x ? 1 : 4) && tk_table[pat].Height == (along_x ? 4 : 1);
	}
	Check(tk_orient_ok, "Tokyo maritime and gantry footprints (7x2, 5x2, 4x1, 3x5, 4x3) orient on all 4 shores");

	// A quay goes where a road is near, however much better the houses speak for another place, and not where it was refused.
	{
		Country lone;
		lone.Area = Island(true);
		lone.Starts = {{80, 80}};
		lone.Settled = {{70, 112}};
		lone.Sum = SUM;
		Report seen;
		std::vector<Harbor> const by_houses = Find_Harbor(lone, table, Sort::VILLAGE, seen, Source{8502});
		for (int x = 60; x < 100; x++) {
			lone.Area.Cells[lone.Area.Index(x, FIRST + 5)].IsRoad = true;
		}
		std::vector<Harbor> const by_road = Find_Harbor(lone, table, Sort::VILLAGE, seen, Source{8502});
		Check(!by_houses.empty() && by_houses[0].At.Y == LAST && !by_road.empty() && by_road[0].At.Y == FIRST, "a village goes where a road is near");
		if (!by_road.empty()) {
			lone.Refused.push_back({by_road[0].At.X, by_road[0].At.Y});
			std::vector<Harbor> const other = Find_Harbor(lone, table, Sort::VILLAGE, seen, Source{8502});
			Check(!other.empty() && Cells_To({other[0].At.X, other[0].At.Y}, lone.Refused) >= 6, "and not to a place that was refused");
		}
	}

	Country tk_country;
	tk_country.Area = Island(true);
	tk_country.Starts = {{65, 65}, {94, 94}};
	tk_country.Settled = {{70, 110}};
	tk_country.Canneries = {{{FIRST + 2, 79}, 0}, {{SUM - (FIRST + 2), SUM - 79}, 1}, {{79, FIRST + 2}, 2}, {{SUM - 79, SUM - (FIRST + 2)}, 3}};
	tk_country.Mode = RMGSymmetry::Mode::FourWay;
	tk_country.Sum = SUM;
	Board walled_island = Island(true);
	for (Ground & g : walled_island.Cells) {
		if (g.Shore >= 0) g.IsWall = true;
	}
	bool tk_sorts_ok = true;
	for (Sort const s : {Sort::VILLAGE, Sort::CANNERY, Sort::LANDING}) {
		tk_country.Area = (s == Sort::LANDING) ? Island(true) : walled_island;
		Report tk_rep;
		std::vector<Harbor> const tk_h = Find_Harbor(tk_country, tk_table, s, tk_rep, Source{9201}, Style::TOKYO);
		size_t const min_objs = (s == Sort::LANDING) ? 3u : 7u;
		if (tk_h.size() != 4 || tk_h[0].Objects.size() < min_objs) {
			std::printf("  [diag] tokyo sort=%d got=%zu objs=%zu sites=%d tried=%d poor=%d\n",
				(int)s, tk_h.size(), tk_h.empty() ? 0u : tk_h[0].Objects.size(), tk_rep.Sites, tk_rep.Tried, tk_rep.Poor);
			tk_sorts_ok = false;
		}
	}
	Check(tk_sorts_ok, "Tokyo Metropolitan super-ports lay FourWay symmetric copies with rich metro infrastructure");

	std::printf("%s\n", Failures == 0 ? "all ok" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
