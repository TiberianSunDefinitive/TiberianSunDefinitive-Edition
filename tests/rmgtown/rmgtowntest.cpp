/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's small towns: what is read from a control file, which building takes another one's
// place on a copy of the map, how the streets run, and which building stands where beside them.

#include "rmgtown.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using namespace RMGTown;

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

struct Line
{
	char const * Text;
	int Width;
	int Height;
};

// A table like the Pacific Northwest's: some kinds have every side, some two, some none.
Table Make_Table()
{
	static Line const LINES_OF_TABLE[] = {
		{"STORS,store,S,main,10,1", 3, 2}, {"STORE,store,E,main,10,1", 2, 3}, {"STORN,store,N,main,10,1", 3, 2}, {"STORW,store,W,main,10,1", 2, 3},
		{"MOTLS,motel,S,main,8,1", 4, 2}, {"MOTLE,motel,E,main,8,1", 2, 4}, {"MOTLN,motel,N,main,8,1", 4, 2}, {"MOTLW,motel,W,main,8,1", 2, 4},
		{"FUELS,fuel,S,main,8,1", 3, 2}, {"FUELE,fuel,E,main,8,1", 2, 3},
		{"FIRES,fire,S,corner,10,1", 3, 2}, {"FIREE,fire,E,corner,10,1", 2, 3},
		{"HOUSS,house,S,main+side,10,5", 2, 2}, {"HOUSE,house,E,main+side,10,5", 2, 2}, {"HOUSN,house,N,main+side,10,5", 2, 2}, {"HOUSW,house,W,main+side,10,5", 2, 2},
		{"BUNGS,bungalow,S,main+side,10,5", 2, 2}, {"BUNGE,bungalow,E,main+side,10,5", 2, 2}, {"BUNGN,bungalow,N,main+side,10,5", 2, 2}, {"BUNGW,bungalow,W,main+side,10,5", 2, 2},
		{"SHOP,shop,S,main,4,2", 2, 2}, {"POD,pod,-,side,3,2", 2, 2}, {"CHURCH,chapel,-,end,10,1", 2, 2}, {"TANK,tank,-,behind,10,1", 1, 1},
		{"MILLS,mill,S,wood,10,2", 4, 3}, {"MILLE,mill,E,wood,10,2", 3, 4}, {"LOST,lost,S,main,10,1", 0, 0},
	};
	Table table;
	for (Line const & line : LINES_OF_TABLE) {
		Building building;
		if (Read_Building(line.Text, building)) {
			building.Width = line.Width;
			building.Height = line.Height;
			table.push_back(building);
		}
	}
	return table;
}

int Find(Table const & table, std::string const & name)
{
	for (int i = 0; i < (int)table.size(); i++) {
		if (table[i].Name == name) return i;
	}
	return -1;
}

bool Is_Refused(std::string const & line)
{
	Building building;
	return !Read_Building(line, building);
}

void Check_Reading()
{
	Building building;
	Check(Read_Building("PTSTORS,store,S,main+side,10,2", building) && building.Name == "PTSTORS" && building.Kind == "store" && building.Front == Way::SOUTH
		&& building.Places == (MAIN | SIDE) && building.Weight == 10 && building.Most == 2, "a line gives name, kind, front, places, weight and most");
	Check(Read_Building(" CITY22 , chapel , - , end , 5 , 1 ", building) && building.Front == Way::ANY && building.Places == END, "blanks do not matter, and a building may have no front");
	Check(Read_Building("A,b,N,shore,1,1", building) && building.Front == Way::NORTH && building.Places == SHORE && Read_Building("A,b,E,yard,1,1", building)
		&& building.Front == Way::EAST && building.Places == YARD && Read_Building("A,b,W,rim,1,1", building) && building.Front == Way::WEST && building.Places == RIM, "every side and place is known");
	Check(Is_Refused("") && Is_Refused(",,,,,") && Is_Refused("PTSTORS") && Is_Refused("PTSTORS,store,S,main,10") && Is_Refused("PTSTORS,store,S,main,10,2,3"),
		"a line with too few or too many parts is refused");
	Check(Is_Refused("A STORE,store,S,main,10,2") && Is_Refused("ABCDEFGHIJKLMNOP,store,S,main,10,2") && Is_Refused("PTSTORS,,S,main,10,2") && Is_Refused("%s%n,store,S,main,10,2"),
		"so is a name no type can have");
	Check(Is_Refused("P,s,X,main,1,1") && Is_Refused("P,s,s,main,1,1") && Is_Refused("P,s,,main,1,1") && Is_Refused("P,s,S,town,1,1") && Is_Refused("P,s,S,,1,1") && Is_Refused("P,s,S,main+,1,1"),
		"a side or a place nobody knows");
	Check(Is_Refused("P,s,S,main,0,1") && Is_Refused("P,s,S,main,101,1") && Is_Refused("P,s,S,main,1,0") && Is_Refused("P,s,S,main,1,21") && Is_Refused("P,s,S,main,-1,1") && Is_Refused("P,s,S,main,1,99999999999"),
		"and a number out of its range");
	Check(Is_Refused("P,s,S," + std::string(20000, '+') + ",1,1") && Is_Refused(std::string(20000, 'P') + ",s,S,main,1,1") && Is_Refused(std::string(20000, ',')), "a very long line does no harm");
}

void Check_Twins()
{
	Table const table = Make_Table();
	auto twin = [&](char const * name, int copy) {
		int const line = Find_Twin(table, Find(table, name), copy);
		return line < 0 ? std::string() : table[line].Name;
	};
	Check(twin("STORS", 0) == "STORS" && twin("STORS", 1) == "STORN" && twin("STORS", 2) == "STORE" && twin("STORS", 3) == "STORW", "the copies of a building look to the other sides");
	Check(twin("MOTLE", 1) == "MOTLW" && twin("MOTLE", 2) == "MOTLS" && twin("MOTLE", 3) == "MOTLN", "with its size turned too");
	Check(twin("CHURCH", 1) == "CHURCH" && twin("CHURCH", 3) == "CHURCH", "one without a front is its own twin");
	Check(twin("FUELS", 1).empty() && twin("FUELS", 2) == "FUELE" && twin("FUELS", 3).empty(), "a side that nobody has drawn gives none");

	std::vector<int> const one = Whole_Lines(table, 1);
	std::vector<int> const two = Whole_Lines(table, 2);
	std::vector<int> const four = Whole_Lines(table, 4);
	auto has = [&](std::vector<int> const & lines, char const * name) { return std::count(lines.begin(), lines.end(), Find(table, name)) == 1; };
	Check(has(one, "FUELS") && has(one, "MILLE") && !has(one, "LOST"), "a map without copies has every building the rules know");
	Check(!has(two, "FUELS") && !has(two, "SHOP") && has(two, "STORW") && has(two, "TANK") && !has(four, "MILLS") && has(four, "MOTLN"),
		"a map with copies has those with a twin on each of them");
}

void Check_Numbers()
{
	Check(Town_Size(0, 0) == FEWEST_HOUSES && Town_Size(1000000, 100) == MOST_HOUSES && Town_Size(60000, 40) > Town_Size(20000, 40) && Town_Size(60000, 80) > Town_Size(60000, 20),
		"a town grows with the map and with the settlements asked for");
	Check(Lonely_Count(2, 20000) == 1 && Lonely_Count(2, 50000) == 2 && Lonely_Count(1, 50000) == 1, "a small map has one of each that stands alone");
}

// Do two boxes share a cell?
bool Is_Over(int ax, int ay, int awidth, int aheight, int bx, int by, int bwidth, int bheight)
{
	return ax < bx + bwidth && bx < ax + awidth && ay < by + bheight && by < ay + aheight;
}

void Check_Streets()
{
	bool is_long = true, is_wide = true, is_apart = true, is_joined = true, is_middle = true;
	int bends = 0, crossings = 0;
	for (unsigned seed = 1; seed <= 400; seed++) {
		Source roll{seed * 2654435761u};
		int const houses = FEWEST_HOUSES + (int)(seed % (MOST_HOUSES - FEWEST_HOUSES + 1));
		Layout const layout = Draw_Streets(100, 50, houses, roll);
		int length = 0;
		for (int i = 0; i < (int)layout.Streets.size(); i++) {
			Street const & street = layout.Streets[i];
			is_wide = is_wide && street.Width == (i < layout.Mains ? 2 : 1);
			length += i < layout.Mains ? street.Length : 0;
			for (int k = 0; k < i; k++) {
				Street const & other = layout.Streets[k];
				is_apart = is_apart && !Is_Over(street.X, street.Y, street.Size_X(), street.Size_Y(), other.X, other.Y, other.Size_X(), other.Size_Y());
			}
			if (i > 0) {
				// One end touches the main street with its whole width.
				bool const is_x = street.Axis == Way::X;
				bool is_touching = false;
				for (int const at : {-1, street.Length}) {
					bool is_whole = true;
					for (int lane = 0; lane < street.Width; lane++) {
						int const x = street.X + (is_x ? at : lane);
						int const y = street.Y + (is_x ? lane : at);
						bool is_main = false;
						for (int k = 0; k < std::min(i, layout.Mains); k++) is_main = is_main || layout.Streets[k].Has(x, y);
						is_whole = is_whole && is_main;
					}
					is_touching = is_touching || is_whole;
				}
				is_joined = is_joined && is_touching;
			}
		}
		is_long = is_long && length >= SHORTEST_STREET && length <= LONGEST_STREET;
		is_middle = is_middle && layout.Has(100, 50);
		bends += layout.Mains == 2 ? 1 : 0;
		crossings += layout.Streets.size() == 3 && layout.Mains == 1 && (layout.Streets[1].X == layout.Streets[2].X || layout.Streets[1].Y == layout.Streets[2].Y) ? 1 : 0;
	}
	Check(is_long, "a main street has 12 to 26 cells");
	Check(is_wide, "and is two of them wide, a side street one");
	Check(is_apart, "no street lies on another");
	Check(is_joined, "every other street begins at the main street");
	Check(is_middle, "the town lies round its middle");
	Check(bends > 60 && bends < 220 && crossings > 15, "some main streets bend, and some have a crossing");
}

void Check_Paving()
{
	bool is_whole = true, is_joined = true, is_ended = true, is_bent = true;
	for (unsigned seed = 1; seed <= 400; seed++) {
		Source roll{seed * 2654435761u};
		Layout const layout = Draw_Streets(100, 50, FEWEST_HOUSES + (int)(seed % (MOST_HOUSES - FEWEST_HOUSES + 1)), roll);
		std::vector<Paving> const pieces = Pave(layout);
		int cells = 0, wanted = 0, ends = 0, bends = 0;
		for (Street const & street : layout.Streets) wanted += street.Length * street.Width;
		for (Paving const & piece : pieces) {
			int const wide = piece.IsMain ? 2 : 1;
			int const width = piece.Open == (Bit(Way::EAST) | Bit(Way::WEST)) ? 1 : wide;
			int const height = piece.Open == (Bit(Way::NORTH) | Bit(Way::SOUTH)) ? 1 : wide;
			int sides = 0;
			for (Way const side : {Way::NORTH, Way::EAST, Way::SOUTH, Way::WEST}) {
				bool const is_open = (piece.Open & Bit(side)) != 0;
				sides += is_open ? 1 : 0;
				int const x = side == Way::EAST ? piece.X + width : side == Way::WEST ? piece.X - 1 : piece.X;
				int const y = side == Way::SOUTH ? piece.Y + height : side == Way::NORTH ? piece.Y - 1 : piece.Y;
				is_joined = is_joined && (!is_open || layout.Has(x, y));
			}
			for (int i = 0; i < width * height; i++) is_whole = is_whole && layout.Has(piece.X + i % width, piece.Y + i / width);
			cells += width * height;
			ends += sides == 1 ? 1 : 0;
			bends += sides == 2 && width == height && wide == 2 ? 1 : 0;
		}
		is_whole = is_whole && cells == wanted;
		is_ended = is_ended && ends == 2 + (int)layout.Streets.size() - layout.Mains;
		is_bent = is_bent && bends == layout.Mains - 1;
	}
	Check(is_whole, "the pieces of the streets cover them and nothing else");
	Check(is_joined, "a piece goes on where it is open");
	Check(is_ended, "the main street has an end on both sides, a side street one");
	Check(is_bent, "a bent street has one bend");
}

void Check_Rows()
{
	Row row;
	row.X = 10;
	row.Y = 20;
	row.Along = Way::EAST;
	row.Front = Way::SOUTH;
	Offset const south = Lot(row, 3, 3, 2);
	row.Front = Way::NORTH;
	Offset const north = Lot(row, 3, 3, 2);
	Check(south.X == 13 && south.Y == 17 && north.X == 13 && north.Y == 22, "a house stands one free cell off its street");
	row.Along = Way::NORTH;
	row.Front = Way::EAST;
	Offset const east = Lot(row, 2, 2, 3);
	row.Front = Way::WEST;
	Offset const west = Lot(row, 2, 2, 3);
	Check(east.X == 7 && east.Y == 16 && west.X == 12 && west.Y == 16, "whichever way the row is walked");

	Layout layout;
	layout.Streets.push_back({0, 0, Way::X, 20, 2});
	layout.Streets.push_back({8, 2, Way::Y, 10, 1});
	layout.Mains = 1;
	int corners = 0, mains = 0, cells = 0;
	bool is_clear = true;
	for (Row const & found : Find_Rows(layout)) {
		corners += found.IsCorner ? 1 : 0;
		mains += found.IsMain ? 1 : 0;
		for (int at = 0; at < found.Length; at++) {
			int const x = found.X + Step(found.Along).X * at;
			int const y = found.Y + Step(found.Along).Y * at;
			cells++;
			is_clear = is_clear && layout.Has(x, y) && !layout.Has(x - Step(found.Front).X, y - Step(found.Front).Y);
		}
	}
	Check(corners == 4 && mains == 4 && is_clear, "a street that is met by another has a row on each side of it");
	Check(cells == 20 + 7 + 10 + 9 + 9, "and none before its mouth");
}

struct Counts
{
	int Towns = 0;
	int Full = 0;
	int Corners = 0;
	int Ends = 0;
	int Tanks = 0;
	int Hiding = 0;
	int Shops = 0;
	int Gaps = 0;
};

// Is every house of this town where the rules want it?
template<class IsOpen>
bool Is_Good_Town(Table const & table, std::vector<int> const & lines, Town const & town, int most, IsOpen && is_open, Counts & counts)
{
	for (int i = 0; i < (int)town.Houses.size(); i++) {
		House const & house = town.Houses[i];
		Building const & building = table[house.Line];
		if (std::find(lines.begin(), lines.end(), house.Line) == lines.end() || (building.Places & IN_TOWN) == 0) return false;
		for (int y = 0; y < building.Height; y++) {
			for (int x = 0; x < building.Width; x++) {
				if (!is_open(house.X + x, house.Y + y) || town.Streets.Has(house.X + x, house.Y + y)) return false;
			}
		}
		// Every cell of a front looks over one free cell to a street.
		if (building.Front != Way::ANY) {
			auto is_free = [&](int x, int y) {
				return std::none_of(town.Houses.begin(), town.Houses.end(), [&](House const & other) {
					return x >= other.X && y >= other.Y && x < other.X + table[other.Line].Width && y < other.Y + table[other.Line].Height;
				}) && !town.Streets.Has(x, y) && is_open(x, y);
			};
			std::vector<int> const ahead = Look_Ahead(house.X, house.Y, building.Width, building.Height, building.Front, 3,
				[&](int x, int y) { return town.Streets.Has(x, y); }, is_free);
			if (!std::all_of(ahead.begin(), ahead.end(), [](int cells) { return cells == SETBACK + 1; })) return false;
		}
		bool is_main = false, is_side = false;
		for (int k = 0; k < (int)town.Streets.Streets.size(); k++) {
			Street const & street = town.Streets.Streets[k];
			if (Room_Between(house.X, house.Y, building.Width, building.Height, street.X, street.Y, street.Size_X(), street.Size_Y()) == SETBACK) {
				(k < town.Streets.Mains ? is_main : is_side) = true;
			}
		}
		if ((building.Places & BEHIND) != 0 ? (is_main || is_side) : !((building.Places & (MAIN | CORNER | END)) != 0 && is_main) && !((building.Places & SIDE) != 0 && is_side)) return false;
		counts.Corners += building.Places == CORNER ? 1 : 0;
		counts.Ends += building.Places == END ? 1 : 0;
		counts.Tanks += building.Places == BEHIND ? 1 : 0;
		counts.Hiding += building.Places == BEHIND && std::any_of(town.Houses.begin(), town.Houses.end(), [&](House const & other) {
			for (int cells = -3; cells <= 3; cells++) {
				if (cells != 0 && Is_Over(house.X + cells, house.Y + cells, 1, 1, other.X, other.Y, table[other.Line].Width, table[other.Line].Height)) return true;
			}
			return false;
		}) ? 1 : 0;
		counts.Shops += building.Places == MAIN ? 1 : 0;

		int alike = 1;
		for (int k = 0; k < i; k++) {
			House const & other = town.Houses[k];
			Building const & type = table[other.Line];
			int const room = Room_Between(house.X, house.Y, building.Width, building.Height, other.X, other.Y, type.Width, type.Height);
			if (Is_Over(house.X, house.Y, building.Width, building.Height, other.X, other.Y, type.Width, type.Height)) return false;
			if (type.Kind == building.Kind) {
				alike++;
				if (room < ALIKE_ROOM) return false;
			}
			counts.Gaps += room == 0 ? 1 : 0;
		}
		if (alike > building.Most) return false;
	}
	counts.Towns++;
	counts.Full += (int)town.Houses.size() == most ? 1 : 0;
	return (int)town.Houses.size() <= most;
}

void Check_Towns()
{
	Table const table = Make_Table();
	for (int const copies : {1, 4}) {
		std::vector<int> const lines = Whole_Lines(table, copies);
		auto is_open = [](int, int) { return true; };
		Counts counts;
		bool is_good = true, is_big = true;
		for (unsigned seed = 1; seed <= 300; seed++) {
			Source roll{seed * 2654435761u + copies};
			int const houses = FEWEST_HOUSES + (int)(seed % (MOST_HOUSES - FEWEST_HOUSES + 1));
			Town const town = Plan_Town(table, lines, 200, 300, houses, is_open, roll);
			is_good = is_good && Is_Good_Town(table, lines, town, houses, is_open, counts);
			is_big = is_big && (int)town.Houses.size() >= houses - 3;
		}
		Check(is_good, copies == 1 ? "on open ground every house has its front to a street and room round it" : "and so it is on a map with copies");
		Check(is_big && counts.Full > counts.Towns * 2 / 3, "a town is as big as it was asked to be");
		Check(counts.Tanks == counts.Towns && counts.Ends == counts.Towns && counts.Shops > counts.Towns * 3 / 2, "with its shops, its chapel and its tank");
		Check(counts.Hiding == 0, "which hides no house");
		Check(copies == 1 ? counts.Corners > counts.Towns * 2 / 3 : counts.Corners == 0, "and the fire hall at a corner, where it has a twin");
		Check(counts.Gaps > 0, "some houses touch");
	}
}

void Check_Bad_Ground()
{
	Table const table = Make_Table();
	std::vector<int> const lines = Whole_Lines(table, 1);
	Counts counts;
	bool is_good = true, is_none = true, is_same = true;
	int built = 0, shortened = 0;
	for (unsigned seed = 1; seed <= 300; seed++) {
		auto is_open = [seed](int x, int y) {
			unsigned const block = (unsigned)(x / 5) * 7919u + (unsigned)(y / 5) * 104729u + seed * 31u;
			return ((block * 2654435761u) >> 24) > 40;
		};
		Source roll{seed * 2654435761u};
		Source again = roll;
		Town const town = Plan_Town(table, lines, 200, 300, 14, is_open, roll);
		Town const twin = Plan_Town(table, lines, 200, 300, 14, is_open, again);
		is_good = is_good && Is_Good_Town(table, lines, town, 14, is_open, counts);
		is_same = is_same && town.Houses.size() == twin.Houses.size() && std::equal(town.Houses.begin(), town.Houses.end(), twin.Houses.begin(),
			[](House const & a, House const & b) { return a.Line == b.Line && a.X == b.X && a.Y == b.Y; });
		for (Street const & street : town.Streets.Streets) {
			for (int y = street.Y; y < street.Y + street.Size_Y(); y++) {
				for (int x = street.X; x < street.X + street.Size_X(); x++) is_good = is_good && is_open(x, y);
			}
		}
		built += town.Houses.empty() ? 0 : 1;
		shortened += town.Houses.empty() ? 0 : town.Streets.Streets.size() == (size_t)town.Streets.Mains ? 1 : 0;

		Town const nothing = Plan_Town(table, lines, 200, 300, 14, [](int, int) { return false; }, roll);
		Town const nobody = Plan_Town(table, {}, 200, 300, 14, [](int, int) { return true; }, roll);
		is_none = is_none && nothing.Houses.empty() && nothing.Streets.Streets.empty() && nobody.Houses.empty();
	}
	Check(is_good, "on broken ground no house and no street covers a closed cell");
	Check(is_same, "the same rolls give the same town");
	Check(built > 10 && shortened > 0, "a town is built where its main street has room, without the side streets that have none");
	Check(is_none, "no ground or no buildings, no town");
}

void Check_Alone()
{
	auto is_open = [](int, int y) { return y < 20; };
	auto is_water = [](int x, int y) { return y >= (x < 12 ? 20 : 22); };
	std::vector<int> const near_water = Look_Ahead(9, 17, 3, 3, Way::SOUTH, 2, is_water, is_open);
	Check(near_water == std::vector<int>{1, 1, 1} && Is_Before(near_water, 1, 2), "a building with its front at the water stands before it");
	Check(Look_Ahead(11, 17, 3, 3, Way::SOUTH, 4, is_water, is_open) == std::vector<int>{1, 5, 5}, "closed ground between them ends the view");
	auto is_all = [](int, int) { return true; };
	Check(Look_Ahead(11, 17, 3, 3, Way::SOUTH, 4, is_water, is_all) == std::vector<int>{1, 3, 3} && Look_Ahead(9, 17, 3, 3, Way::NORTH, 4, is_water, is_all) == std::vector<int>{5, 5, 5},
		"the view goes the way the front looks");
	Check(Look_Ahead(5, 5, 2, 3, Way::EAST, 3, [](int x, int) { return x == 9; }, is_all) == std::vector<int>{3, 3, 3}
		&& Look_Ahead(5, 5, 2, 3, Way::WEST, 3, [](int x, int) { return x == 3; }, is_all) == std::vector<int>{2, 2, 2}, "to the east and the west too");
	Check(!Is_Before({}, 1, 2) && Is_Before({1, 2}, 1, 2) && !Is_Before({1, 2, 2}, 1, 2) && !Is_Before({1, 1, 3}, 1, 2) && !Is_Before({1, 2, 2}, 2, 3), "half of the front has to be near, and all of it close");
	Check(Is_In_Front(5, 5, 2, 3, Way::EAST, 4, 7, 4) && Is_In_Front(5, 5, 2, 3, Way::EAST, 4, 10, 8) && !Is_In_Front(5, 5, 2, 3, Way::EAST, 4, 11, 6)
		&& !Is_In_Front(5, 5, 2, 3, Way::EAST, 4, 7, 9) && !Is_In_Front(5, 5, 2, 3, Way::EAST, 4, 6, 6), "the ground before a front looking east");
	Check(Is_In_Front(5, 5, 2, 3, Way::NORTH, 4, 5, 1) && Is_In_Front(5, 5, 2, 3, Way::SOUTH, 4, 7, 8) && Is_In_Front(5, 5, 2, 3, Way::WEST, 4, 1, 7)
		&& !Is_In_Front(5, 5, 2, 3, Way::NORTH, 4, 5, 8) && !Is_In_Front(5, 5, 2, 3, Way::ANY, 4, 5, 4), "and to the other sides");
	Check(Seen_Around(0, 0, 5, [](int x, int) { return x >= 4; }) == 3 && Seen_Around(0, 0, 3, [](int x, int) { return x >= 4; }) == 0 && Seen_Around(0, 0, 1, is_all) == 8,
		"water is counted in eight directions");
	Check(Room_Between(0, 0, 2, 2, 2, 0, 2, 2) == 0 && Room_Between(0, 0, 2, 2, 5, 3, 1, 1) == 3 && Room_Between(5, 3, 1, 1, 0, 0, 2, 2) == 3, "the room between two buildings is that of their longer side");
}

// The Cities setting has a say over its whole range, on snow maps and on mirrored ones.
void Check_Counts()
{
	Check(Villages(0) == 0 && Villages(-5) == 0, "no cities, no villages");
	Check(Villages(1) == 1 && Villages(5) == 2, "a low setting gives a village or two");
	Check(Villages(30) == 10, "the usual setting keeps its ten tries");
	Check(Villages(100) == 20, "the highest gives twenty");
	bool rising = true;
	for (int cities = 0; cities < 100; cities++) {
		rising = rising && Villages(cities + 1) >= Villages(cities);
	}
	Check(rising, "more cities never give fewer villages");

	int const copies = 2;
	Check(Mirrored_Groups(Town_Hundredths(0), copies) == 0 && Mirrored_Groups(Town_Hundredths(0), 4) == 0,
		"no cities, no towns on a mirrored map either");
	Check(Mirrored_Groups(Town_Hundredths(1), copies) == 1, "the lowest setting above that gives one pair");
	Check(Mirrored_Groups(Town_Hundredths(30), copies) == 1, "and so does the usual one");
	Check(Mirrored_Groups(Town_Hundredths(100), copies) == 2, "and has two pairs at the highest");
	Check(Mirrored_Groups(Town_Hundredths(100), 4) == 1, "four towns on a four-way map are one group");
	Check(Mirrored_Groups(0, 2) == 0, "nothing stays nothing");
	Check(Mirrored_Groups(1000, 1) == 10, "without symmetry the count is the count");
}

}

int main()
{
	Check_Reading();
	Check_Twins();
	Check_Numbers();
	Check_Streets();
	Check_Paving();
	Check_Rows();
	Check_Towns();
	Check_Bad_Ground();
	Check_Alone();
	Check_Counts();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
