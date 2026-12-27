/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgroadside.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// Rules of the random map generator for small towns and for the buildings that stand alone: the buildings a theater's
// control file lists, the streets of a town, the lots along them and which building takes which lot.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgundergrowth.h.

namespace RMGTown
{
	using RMGRoadside::Step;
	using RMGRoadside::Turned;
	using RMGRoadside::Way;
	using RMGUndergrowth::Offset;

	// Where a building stands, as bits. The first five are places of a town.
	constexpr unsigned MAIN = 1;			// on its main street
	constexpr unsigned SIDE = 2;			// on a side street
	constexpr unsigned CORNER = 4;			// on the main street, where a side street leaves it
	constexpr unsigned END = 8;				// the last one of the main street
	constexpr unsigned BEHIND = 16;			// behind the others
	constexpr unsigned SHORE = 32;			// alone from here on: by the water
	constexpr unsigned CAPE = 64;			// with water on most sides, or over a sea cliff
	constexpr unsigned WOOD = 128;			// near water or a road, among trees
	constexpr unsigned ROAD = 256;			// beside a road
	constexpr unsigned RIM = 512;			// on high ground over a cliff
	constexpr unsigned YARD = 1024;			// no building but a terrain object, round the one in the wood
	constexpr unsigned IN_TOWN = MAIN | SIDE | CORNER | END | BEHIND;

	constexpr int LINES = 150;				// the buildings a table may have
	constexpr int SETBACK = 1;				// the free cells between a house and its street
	constexpr int FEWEST_HOUSES = 8;
	constexpr int MOST_HOUSES = 16;
	constexpr int SHORTEST_STREET = 12;
	constexpr int LONGEST_STREET = 26;
	constexpr int ALIKE_ROOM = 3;			// Two of a kind have at least this many cells between them.

	// One line of the table: a building type, or a terrain object for the place YARD.
	struct Building
	{
		std::string Name;
		std::string Kind;		// the same building with its front to another side has the same kind
		Way Front = Way::ANY;	// the side of the map its front looks to
		unsigned Places = 0;
		int Weight = 0;			// how often it is taken, against the others that fit
		int Most = 1;			// how many of the kind a town or a large map has
		int Width = 0;			// its cells on the map, which the type gives; 0 for one that cannot be built
		int Height = 0;
	};

	using Table = std::vector<Building>;

	/*
	 * Reads a line of the table: name, kind, front, places, weight, most. It comes from a file anyone may have
	 * written, so whatever is not exactly that is refused.
	 */
	inline bool Read_Building(std::string_view text, Building & building)
	{
		using namespace RMGUndergrowth;
		constexpr std::string_view PLACES[] = {"main", "side", "corner", "end", "behind", "shore", "cape", "wood", "road", "rim", "yard"};
		constexpr std::string_view FRONTS[] = {"N", "E", "S", "W"};

		if (std::count(text.begin(), text.end(), ',') != 5) return(false);
		std::string_view const name = Next_Part(text, ',');
		std::string_view const kind = Next_Part(text, ',');
		if (!Is_Word(name) || !Is_Word(kind)) return(false);
		building = Building();
		building.Name = name;
		building.Kind = kind;
		std::string_view const front = Next_Part(text, ',');
		std::string_view const * const side = std::find(std::begin(FRONTS), std::end(FRONTS), front);
		if (side == std::end(FRONTS) && front != "-") return(false);
		building.Front = side == std::end(FRONTS) ? Way::ANY : (Way)(side - std::begin(FRONTS));
		building.Places = Read_Bits(Next_Part(text, ','), PLACES);
		building.Weight = Read_Number(Next_Part(text, ','));
		building.Most = Read_Number(Next_Part(text, ','));
		return(building.Places != 0 && building.Weight >= 1 && building.Weight <= 100 && building.Most >= 1 && building.Most <= 20);
	}

	// True for sawmill building IDs (PTMILLS, PTMILLE, or a theater's PTSAW* sawmill).
	inline bool Is_Sawmill_Name(std::string_view name)
	{
		return(name.rfind("PTMILL", 0) == 0 || name.rfind("PTSAW", 0) == 0);
	}

	/*
	 * The line of the building that takes the place of another one on a copy of the map (RMGSymmetry): its front turned
	 * with the copy, and its size where x and y are changed. A building is its own twin where that changes nothing.
	 * -1 without one.
	 */
	inline int Find_Twin(Table const & table, int line, int copy)
	{
		Building const & own = table[line];
		Way const front = Turned(own.Front, copy);
		int const width = copy >= 2 ? own.Height : own.Width;
		int const height = copy >= 2 ? own.Width : own.Height;
		if (own.Front == front && own.Width == width && own.Height == height) return(line);
		for (int i = 0; i < (int)table.size(); i++) {
			Building const & other = table[i];
			if (other.Kind == own.Kind && other.Places == own.Places && other.Front == front && other.Width == width && other.Height == height) return(i);
		}
		return(-1);
	}

	// The lines that can be built on every copy of the map.
	inline std::vector<int> Whole_Lines(Table const & table, int copies)
	{
		std::vector<int> lines;
		for (int line = 0; line < (int)table.size(); line++) {
			bool is_whole = table[line].Width > 0 && table[line].Height > 0;
			for (int copy = 1; copy < copies; copy++) is_whole = is_whole && Find_Twin(table, line, copy) >= 0;
			if (is_whole) lines.push_back(line);
		}
		return(lines);
	}

	// How many buildings a town has, by the cells of the map and the settlements asked for, 0 to 100.
	constexpr int Town_Size(int cells, int cities)
	{
		return(std::clamp(6 + cells / 12000 + cities / 20, FEWEST_HOUSES, MOST_HOUSES));
	}

	// How many of a kind that stands alone a map has.
	constexpr int Lonely_Count(int most, int cells)
	{
		return(cells >= 40000 ? most : std::min(most, 1));
	}


	// A straight stretch of street: its cell with the smallest x and y, the axis it runs along, and its size.
	struct Street
	{
		int X = 0;
		int Y = 0;
		Way Axis = Way::X;
		int Length = 0;
		int Width = 1;			// two cells for the main street

		constexpr int Size_X(void) const { return(Axis == Way::X ? Length : Width); }
		constexpr int Size_Y(void) const { return(Axis == Way::X ? Width : Length); }
		constexpr bool Has(int x, int y) const { return(x >= X && y >= Y && x < X + Size_X() && y < Y + Size_Y()); }
	};

	// The streets of a town: the main street in one stretch or in two that share a corner, then the side streets.
	struct Layout
	{
		std::vector<Street> Streets;
		int Mains = 0;

		bool Has(int x, int y) const
		{
			return(std::any_of(Streets.begin(), Streets.end(), [x, y](Street const & street) { return(street.Has(x, y)); }));
		}
	};

	/*
	 * Draws the streets of a town for so many houses, its middle at x, y. The second stretch of a bent main street
	 * begins behind the corner, whose four cells belong to the first.
	 */
	template<class Roll>
	Layout Draw_Streets(int x, int y, int houses, Roll && roll)
	{
		Layout layout;
		int const length = std::clamp(4 + houses + (int)roll(0, 4), SHORTEST_STREET, LONGEST_STREET);
		bool const is_bent = roll(1, 3) == 1;
		int const sides = houses >= 12 ? 2 : houses >= 10 ? (int)roll(1, 2) : 1;
		int const first = is_bent ? length * 3 / 5 : length;		// cells of the first stretch
		bool const is_down = roll(0, 1) == 1;						// the side the bend, or the first side street, goes to
		auto side_street = [&](int at, bool is_low) {
			int const reach = (int)roll(8, 12);
			return(Street{at, is_low ? -reach : 2, Way::Y, reach, 1});
		};

		layout.Streets.push_back({0, 0, Way::X, first, 2});
		layout.Mains = 1;
		if (is_bent) {
			int const rest = length - first;
			layout.Streets.push_back({first - 2, is_down ? 2 : -rest, Way::Y, rest, 2});
			layout.Mains = 2;
			layout.Streets.push_back(side_street(first / 2 + (int)roll(-1, 1), is_down));
			if (sides == 2) layout.Streets.push_back({first, is_down ? 2 + rest / 2 : -1 - rest / 2, Way::X, (int)roll(8, 12), 1});
		} else if (sides == 1) {
			layout.Streets.push_back(side_street(length / 2 + (int)roll(-2, 2), is_down));
		} else if (roll(1, 3) == 1) {
			int const at = length / 2 + (int)roll(-2, 2);
			layout.Streets.push_back(side_street(at, is_down));
			layout.Streets.push_back(side_street(at, !is_down));
		} else {
			layout.Streets.push_back(side_street(length / 3 + (int)roll(-1, 1), is_down));
			layout.Streets.push_back(side_street(length - 1 - length / 3 + (int)roll(-1, 1), !is_down));
		}

		bool const is_turned = roll(0, 1) == 1;
		bool const is_mirrored = roll(0, 1) == 1;
		int const middle = first / 2;
		for (Street & street : layout.Streets) {
			if (is_mirrored) street.X = first - street.X - street.Size_X();
			street.X -= middle;
			if (is_turned) {
				std::swap(street.X, street.Y);
				street.Axis = street.Axis == Way::X ? Way::Y : Way::X;
			}
			street.X += x;
			street.Y += y;
		}
		return(layout);
	}

	// A piece of a street: its cell with the smallest x and y, and the sides on which the street goes on, one bit each in the
	// order of Way. A straight piece is one cell long, an end or a bend as long as the street is wide.
	struct Paving
	{
		int X = 0;
		int Y = 0;
		unsigned Open = 0;
		bool IsMain = false;
	};

	constexpr unsigned Bit(Way side)
	{
		return(1u << (int)side);
	}

	/*
	 * The pieces of a town's streets: an end where a street comes to nothing, a bend at the corner of the main street, and
	 * straight ones between them. A side street has no end where it opens onto the main street.
	 */
	inline std::vector<Paving> Pave(Layout const & layout)
	{
		std::vector<Paving> pieces;
		for (int i = 0; i < (int)layout.Streets.size(); i++) {
			Street const & street = layout.Streets[i];
			bool const is_x = street.Axis == Way::X;
			bool const is_main = i < layout.Mains;
			auto cell = [&](int along, int across) { return(is_x ? Offset{street.X + along, street.Y + across} : Offset{street.X + across, street.Y + along}); };
			int from = 0;
			int to = street.Length;
			for (bool const is_high : {false, true}) {
				Offset const beyond = cell(is_high ? street.Length : -1, 0);
				if (layout.Has(beyond.X, beyond.Y)) continue;
				int const first = is_high ? street.Length - street.Width : 0;
				unsigned open = is_x ? Bit(is_high ? Way::WEST : Way::EAST) : Bit(is_high ? Way::NORTH : Way::SOUTH);
				for (int k = 0; k < layout.Mains && is_main; k++) {
					if (k == i) continue;
					Offset const low = cell(first, -1);
					Offset const high = cell(first, street.Width);
					if (layout.Streets[k].Has(low.X, low.Y)) open |= Bit(is_x ? Way::NORTH : Way::WEST);
					if (layout.Streets[k].Has(high.X, high.Y)) open |= Bit(is_x ? Way::SOUTH : Way::EAST);
				}
				pieces.push_back({cell(first, 0).X, cell(first, 0).Y, open, is_main});
				(is_high ? to : from) = is_high ? first : street.Width;
			}
			for (int along = from; along < to; along++) {
				pieces.push_back({cell(along, 0).X, cell(along, 0).Y, is_x ? Bit(Way::EAST) | Bit(Way::WEST) : Bit(Way::NORTH) | Bit(Way::SOUTH), is_main});
			}
		}
		return(pieces);
	}


	// One side of a stretch of street, walked along its edge from a crossing or from the middle outward.
	struct Row
	{
		int X = 0;				// the cell of the street's edge it begins at
		int Y = 0;
		Way Along = Way::EAST;	// the side it goes to
		Way Front = Way::SOUTH;	// the side its houses look to
		int Length = 0;
		bool IsMain = false;
		bool IsCorner = false;	// Does it begin at a crossing?
		int At = 0;				// how much of it has been walked
		bool IsShut = false;	// Does nothing more fit?

		constexpr bool Is_Along_X(void) const { return(Along == Way::EAST || Along == Way::WEST); }
	};

	constexpr Way Opposite(Way side)
	{
		return((Way)(((int)side + 2) % RMGRoadside::SIDES));
	}

	// The cell with the smallest x and y of a building that stands at this cell of a row.
	constexpr Offset Lot(Row const & row, int at, int width, int height)
	{
		Offset const along = Step(row.Along);
		Offset const back = Step(Opposite(row.Front));
		int const reach = (row.Is_Along_X() ? width : height) - 1;
		int const near_x = row.X + along.X * at + back.X * (SETBACK + 1);
		int const near_y = row.Y + along.Y * at + back.Y * (SETBACK + 1);
		int const far_x = near_x + along.X * reach + back.X * (width - 1);
		int const far_y = near_y + along.Y * reach + back.Y * (height - 1);
		return(Offset{std::min(near_x, far_x), std::min(near_y, far_y)});
	}

	// The rows of a town. A side of a street is cut where another one meets it, and walked from there.
	inline std::vector<Row> Find_Rows(Layout const & layout)
	{
		std::vector<Row> rows;
		for (int i = 0; i < (int)layout.Streets.size(); i++) {
			Street const & street = layout.Streets[i];
			bool const is_x = street.Axis == Way::X;
			for (Way const front : {is_x ? Way::NORTH : Way::WEST, is_x ? Way::SOUTH : Way::EAST}) {
				Offset const back = Step(Opposite(front));
				int const edge = (back.X + back.Y > 0) ? street.Width - 1 : 0;
				auto cell = [&](int at) { return(is_x ? Offset{street.X + at, street.Y + edge} : Offset{street.X + edge, street.Y + at}); };
				auto is_cut = [&](int at) {
					for (int next = at - 1; next <= at + 1; next++) {
						if (layout.Has(cell(next).X + back.X, cell(next).Y + back.Y)) return(true);
					}
					return(false);
				};
				auto add = [&](int from, int to, bool is_corner) {		// from this cell to that one, both of them in it
					Row row;
					row.X = cell(from).X;
					row.Y = cell(from).Y;
					row.Along = is_x ? (to >= from ? Way::EAST : Way::WEST) : (to >= from ? Way::SOUTH : Way::NORTH);
					row.Front = front;
					row.Length = std::abs(to - from) + 1;
					row.IsMain = i < layout.Mains;
					row.IsCorner = is_corner;
					rows.push_back(row);
				};
				for (int at = 0; at < street.Length; at++) {
					if (is_cut(at)) continue;
					int const from = at;
					while (at + 1 < street.Length && !is_cut(at + 1)) at++;
					bool const is_low = from > 0 || is_cut(-1);
					bool const is_high = at < street.Length - 1 || is_cut(street.Length);
					int const middle = (from + at) / 2;
					if (is_low && !is_high) {
						add(from, at, true);
					} else if (is_high && !is_low) {
						add(at, from, true);
					} else if (at > from) {
						add(is_low ? from : middle, is_low ? middle : from, is_low);
						add(is_low ? at : middle + 1, is_low ? middle + 1 : at, is_low);
					}
				}
			}
		}
		return(rows);
	}


	// The ground of a town while it is planned.
	class Ground
	{
	public:
		enum Use : unsigned char { CLOSED, OPEN, GARDEN, STREET, HOUSE };
		static constexpr int SIZE = 72;

		// Asks is_open(x, y) once for every cell that a town with its middle there may reach.
		template<class IsOpen>
		Ground(int x, int y, IsOpen && is_open) : X(x - SIZE / 2), Y(y - SIZE / 2), Uses(SIZE * SIZE, CLOSED)
		{
			for (int row = 0; row < SIZE; row++) {
				for (int col = 0; col < SIZE; col++) {
					if (is_open(X + col, Y + row)) Uses[row * SIZE + col] = OPEN;
				}
			}
		}

		Use At(int x, int y) const { return(Is_Inside(x, y) ? Uses[(y - Y) * SIZE + (x - X)] : CLOSED); }

		void Set(int x, int y, Use use)
		{
			if (Is_Inside(x, y)) Uses[(y - Y) * SIZE + (x - X)] = use;
		}

	private:
		int X;
		int Y;
		std::vector<Use> Uses;

		bool Is_Inside(int x, int y) const { return(x >= X && y >= Y && x < X + SIZE && y < Y + SIZE); }
	};

	struct House
	{
		int Line = 0;
		int X = 0;				// its cell with the smallest x and y
		int Y = 0;
	};

	struct Town
	{
		Layout Streets;
		std::vector<House> Houses;
	};

	// The cells that lie between two boxes, counted along the longer side: 0 where they touch.
	constexpr int Room_Between(int ax, int ay, int awidth, int aheight, int bx, int by, int bwidth, int bheight)
	{
		return(std::max({bx - ax - awidth, ax - bx - bwidth, by - ay - aheight, ay - by - bheight, 0}));
	}

	// Fills the lots of a town.
	template<class Roll>
	class Builder
	{
	public:
		Builder(Table const & table, std::vector<int> const & lines, Ground const & ground, Layout const & layout, Roll & roll) :
			Kinds(table), Lines(lines), Land(ground), Rows(Find_Rows(layout)), Draw(roll)
		{
			for (Street const & street : layout.Streets) {
				for (int y = street.Y; y < street.Y + street.Size_Y(); y++) {
					for (int x = street.X; x < street.X + street.Size_X(); x++) Land.Set(x, y, Ground::STREET);
				}
			}
		}

		std::vector<House> Fill(int houses)
		{
			Build_Corner();
			Build_End();
			int const behind = Has_Place(BEHIND) ? 1 : 0;
			Build_Rows(MAIN, SIDE, houses / 2);
			for (Row & row : Rows) row.IsShut = false;
			Build_Rows(MAIN | SIDE, 0, houses - behind);
			if (behind > 0 && !Built.empty()) Build_Behind();
			return(Built);
		}

	private:
		Table const & Kinds;
		std::vector<int> const & Lines;
		Ground Land;
		std::vector<Row> Rows;
		std::vector<House> Built;
		Roll & Draw;

		bool Has_Place(unsigned place) const
		{
			return(std::any_of(Lines.begin(), Lines.end(), [this, place](int line) { return((Kinds[line].Places & place) != 0); }));
		}

		// One of the rows a test takes, by chance.
		template<class Test>
		std::vector<int> Shuffled_Rows(Test && test)
		{
			std::vector<int> found;
			for (int i = 0; i < (int)Rows.size(); i++) {
				if (test(Rows[i])) found.push_back(i);
			}
			for (int i = (int)found.size() - 1; i > 0; i--) std::swap(found[i], found[Draw(0, i)]);
			return(found);
		}

		// May another one of this kind stand here?
		bool Is_Wanted(Building const & building, int x, int y) const
		{
			int count = 0;
			for (House const & house : Built) {
				Building const & other = Kinds[house.Line];
				if (other.Kind != building.Kind) continue;
				if (++count >= building.Most
					|| Room_Between(x, y, building.Width, building.Height, house.X, house.Y, other.Width, other.Height) < ALIKE_ROOM) {
					return(false);
				}
			}
			return(true);
		}

		bool Is_Room(Building const & building, Row const & row, int at) const
		{
			int const reach = row.Is_Along_X() ? building.Width : building.Height;
			if (at < 0 || at + reach > row.Length) return(false);
			Offset const lot = Lot(row, at, building.Width, building.Height);
			for (int y = -1; y <= building.Height; y++) {
				for (int x = -1; x <= building.Width; x++) {
					Ground::Use const use = Land.At(lot.X + x, lot.Y + y);
					bool const is_inside = x >= 0 && y >= 0 && x < building.Width && y < building.Height;
					if (use == Ground::STREET || (is_inside && use != Ground::OPEN)) return(false);
				}
			}
			Offset const along = Step(row.Along);
			Offset const back = Step(Opposite(row.Front));
			for (int i = 0; i < reach; i++) {
				Ground::Use const use = Land.At(row.X + along.X * (at + i) + back.X, row.Y + along.Y * (at + i) + back.Y);
				if (use != Ground::OPEN && use != Ground::GARDEN) return(false);
			}
			return(Is_Wanted(building, lot.X, lot.Y));
		}

		// The buildings of these places, and of none of those, that fit this lot.
		std::vector<int> Fitting(unsigned places, unsigned others, Row const & row, int at) const
		{
			std::vector<int> found;
			for (int const line : Lines) {
				Building const & building = Kinds[line];
				if ((building.Places & places) != 0 && (building.Places & others) == 0 && RMGRoadside::Is_Facing(building.Front, row.Front, Way::ANY)
					&& Is_Room(building, row, at)) {
					found.push_back(line);
				}
			}
			return(found);
		}

		int Choose(std::vector<int> const & lines)
		{
			int total = 0;
			for (int const line : lines) total += Kinds[line].Weight;
			if (total <= 0) return(-1);
			int pick = (int)Draw(0, total - 1);
			for (int const line : lines) {
				pick -= Kinds[line].Weight;
				if (pick < 0) return(line);
			}
			return(-1);
		}

		// Puts a building down. The ground in front of it and behind it stays its garden.
		void Put(int line, Offset const & lot, Way front)
		{
			Building const & building = Kinds[line];
			for (int y = 0; y < building.Height; y++) {
				for (int x = 0; x < building.Width; x++) Land.Set(lot.X + x, lot.Y + y, Ground::HOUSE);
			}
			if (front != Way::ANY) {
				bool const is_x = front == Way::NORTH || front == Way::SOUTH;
				for (int i = 0; i < (is_x ? building.Width : building.Height); i++) {
					for (int const across : {-1, is_x ? building.Height : building.Width}) {
						int const x = lot.X + (is_x ? i : across);
						int const y = lot.Y + (is_x ? across : i);
						if (Land.At(x, y) == Ground::OPEN) Land.Set(x, y, Ground::GARDEN);
					}
				}
			}
			Built.push_back({line, lot.X, lot.Y});
		}

		void Put(int line, Row const & row, int at)
		{
			Put(line, Lot(row, at, Kinds[line].Width, Kinds[line].Height), row.Front);
		}

		void Build_Corner(void)
		{
			for (int const i : Shuffled_Rows([](Row const & row) { return(row.IsMain && row.IsCorner); })) {
				int const line = Choose(Fitting(CORNER, 0, Rows[i], 0));
				if (line >= 0) {
					Put(line, Rows[i], 0);
					Rows[i].At = Rows[i].Is_Along_X() ? Kinds[line].Width : Kinds[line].Height;
					return;
				}
			}
		}

		// The last house of the main street stands beside its end, so that a road can go on from there.
		void Build_End(void)
		{
			for (int const i : Shuffled_Rows([](Row const & row) { return(row.IsMain); })) {
				Row & row = Rows[i];
				for (int at = row.Length - 1; at >= row.At && at >= row.Length - 6; at--) {
					int const line = Choose(Fitting(END, 0, row, at));
					if (line >= 0) {
						Put(line, row, at);
						row.Length = at;
						return;
					}
				}
			}
		}

		/*
		 * Builds along the streets until there are so many houses, always on the row that has been walked least, so that a
		 * town is densest round its crossings. A side street comes a little before the main street.
		 */
		void Build_Rows(unsigned places, unsigned others, int houses)
		{
			while ((int)Built.size() < houses) {
				int least = INT_MAX;
				for (Row const & row : Rows) {
					if (!row.IsShut && Is_Taken(row, places, others)) least = std::min(least, row.At + (row.IsMain ? 3 : 0));
				}
				if (least == INT_MAX) return;
				std::vector<int> const next = Shuffled_Rows([&](Row const & row) {
					return(!row.IsShut && Is_Taken(row, places, others) && row.At + (row.IsMain ? 3 : 0) == least);
				});
				Build_Next(Rows[next[0]], places, others);
			}
		}

		// Do these places have anything for this row?
		static bool Is_Taken(Row const & row, unsigned places, unsigned others)
		{
			return((places & ~others & (row.IsMain ? MAIN : SIDE)) != 0);
		}

		void Build_Next(Row & row, unsigned places, unsigned others)
		{
			int at = row.At + (row.At > 0 ? (int)Draw(0, 2) : 0);
			if (row.At > 0 && Draw(1, 8) == 1) at += 3;		// a lot nobody has built on
			for (; at < row.Length; at++) {
				int const line = Choose(Fitting(places & (row.IsMain ? MAIN : SIDE), others, row, at));
				if (line >= 0) {
					Put(line, row, at);
					row.At = at + (row.Is_Along_X() ? Kinds[line].Width : Kinds[line].Height);
					return;
				}
			}
			row.IsShut = true;
		}

		void Build_Behind(void)
		{
			std::vector<int> lines;
			for (int const line : Lines) {
				if ((Kinds[line].Places & BEHIND) != 0) lines.push_back(line);
			}
			int const line = Choose(lines);
			std::vector<Offset> spots;
			for (House const & house : Built) {
				Building const & building = Kinds[house.Line];
				for (int y = -2; y <= building.Height + 1; y++) {
					for (int x = -2; x <= building.Width + 1; x++) {
						if (Is_Yard(house.X + x, house.Y + y, Kinds[line])) spots.push_back({house.X + x, house.Y + y});
					}
				}
			}
			std::vector<Offset> seen;
			for (Offset const & spot : spots) {
				if (!Is_Hiding(spot.X, spot.Y)) seen.push_back(spot);
			}
			if (!seen.empty()) spots = seen;
			if (!spots.empty()) Put(line, spots[Draw(0, (int)spots.size() - 1)], Way::ANY);
		}

		// Would something tall here hide a house, or be hidden by one? Straight up and down the screen x and y change alike.
		bool Is_Hiding(int x, int y) const
		{
			for (int cells = 1; cells <= 3; cells++) {
				for (int const way : {-1, 1}) {
					for (Offset const & side : {Offset{0, 0}, Offset{1, 0}, Offset{0, 1}}) {
						if (Land.At(x + way * (cells + side.X), y + way * (cells + side.Y)) == Ground::HOUSE) return(true);
					}
				}
			}
			return(false);
		}

		// Is there room for something that wants to stand off the streets, with a free cell all round it?
		bool Is_Yard(int x, int y, Building const & building) const
		{
			for (int row = -3; row < building.Height + 3; row++) {
				for (int col = -3; col < building.Width + 3; col++) {
					Ground::Use const use = Land.At(x + col, y + row);
					bool const is_inside = row >= 0 && col >= 0 && row < building.Height && col < building.Width;
					bool const is_near = row >= -1 && col >= -1 && row <= building.Height && col <= building.Width;
					if (use == Ground::STREET || (is_near && use == Ground::HOUSE) || (is_inside && use != Ground::OPEN)) return(false);
				}
			}
			return(true);
		}
	};

	/*
	 * Plans a town with its middle at x, y: its streets and the houses beside them, at most so many. A side street is as
	 * long as it finds open ground. Without room for the main street there is no house at all.
	 */
	template<class IsOpen, class Roll>
	Town Plan_Town(Table const & table, std::vector<int> const & lines, int x, int y, int houses, IsOpen && is_open, Roll && roll)
	{
		Town town;
		Layout layout = Draw_Streets(x, y, houses, roll);
		for (int i = 0; i < layout.Mains; i++) {
			Street const & street = layout.Streets[i];
			for (int row = street.Y; row < street.Y + street.Size_Y(); row++) {
				for (int col = street.X; col < street.X + street.Size_X(); col++) {
					if (!is_open(col, row)) return(town);
				}
			}
		}
		for (int i = layout.Mains; i < (int)layout.Streets.size(); i++) {
			Street & street = layout.Streets[i];
			bool const is_x = street.Axis == Way::X;
			Offset const before = is_x ? Offset{street.X - 1, street.Y} : Offset{street.X, street.Y - 1};
			bool const is_forward = std::any_of(layout.Streets.begin(), layout.Streets.begin() + layout.Mains,
				[&before](Street const & main) { return(main.Has(before.X, before.Y)); });
			int length = 0;
			while (length < street.Length) {
				int const at = is_forward ? length : street.Length - 1 - length;
				if (!is_open(street.X + (is_x ? at : 0), street.Y + (is_x ? 0 : at))) break;
				length++;
			}
			if (!is_forward) (is_x ? street.X : street.Y) += street.Length - length;
			street.Length = length;
		}
		layout.Streets.erase(std::remove_if(layout.Streets.begin() + layout.Mains, layout.Streets.end(),
			[](Street const & street) { return(street.Length < 6); }), layout.Streets.end());

		town.Streets = layout;
		town.Houses = Builder<std::remove_reference_t<Roll>>(table, lines, Ground(x, y, is_open), layout, roll).Fill(houses);
		return(town);
	}


	/*
	 * How many cells ahead of each cell of a building's front its goal lies, the water or a road, over open ground alone.
	 * One more than the limit where there is none.
	 */
	template<class IsGoal, class IsOpen>
	std::vector<int> Look_Ahead(int x, int y, int width, int height, Way front, int limit, IsGoal && is_goal, IsOpen && is_open)
	{
		bool const is_x = front == Way::NORTH || front == Way::SOUTH;
		Offset const step = Step(front);
		std::vector<int> ahead;
		for (int i = 0; i < (is_x ? width : height); i++) {
			int const edge_x = is_x ? x + i : (front == Way::EAST ? x + width - 1 : x);
			int const edge_y = is_x ? (front == Way::SOUTH ? y + height - 1 : y) : y + i;
			int cells = 1;
			while (cells <= limit && !is_goal(edge_x + step.X * cells, edge_y + step.Y * cells)) {
				cells = is_open(edge_x + step.X * cells, edge_y + step.Y * cells) ? cells + 1 : limit + 1;
			}
			ahead.push_back(cells);
		}
		return(ahead);
	}

	// Does a building stand right before its goal: half of its front so near at least, and none of it farther than that?
	inline bool Is_Before(std::vector<int> const & ahead, int nearest, int farthest)
	{
		return(!ahead.empty() && std::count(ahead.begin(), ahead.end(), nearest) * 2 >= (int)ahead.size()
			&& std::all_of(ahead.begin(), ahead.end(), [nearest, farthest](int cells) { return(cells >= nearest && cells <= farthest); }));
	}

	// Does a cell lie before a building's front, up to so many cells away and one to each side?
	inline bool Is_In_Front(int x, int y, int width, int height, Way front, int depth, int cell_x, int cell_y)
	{
		bool const is_x = front == Way::NORTH || front == Way::SOUTH;
		int const across = is_x ? cell_x - x : cell_y - y;
		int ahead;
		switch (front) {
			case Way::NORTH: ahead = y - cell_y; break;
			case Way::EAST: ahead = cell_x - (x + width - 1); break;
			case Way::SOUTH: ahead = cell_y - (y + height - 1); break;
			case Way::WEST: ahead = x - cell_x; break;
			default: return(false);
		}
		return(ahead >= 1 && ahead <= depth && across >= -1 && across <= (is_x ? width : height));
	}

	// In how many of the eight directions something lies within reach: water round a cape, low ground under a rim.
	template<class IsGoal>
	int Seen_Around(int x, int y, int reach, IsGoal && is_goal)
	{
		constexpr Offset AROUND[] = {{0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}};
		int seen = 0;
		for (Offset const & way : AROUND) {
			for (int cells = 1; cells <= reach; cells++) {
				if (is_goal(x + way.X * cells, y + way.Y * cells)) {
					seen++;
					break;
				}
			}
		}
		return(seen);
	}

	// How many towns and villages a map gets for its Cities setting.

	// Villages of a snow map, from none at 0 over ten at 30 to twenty at 100. Each is one try; ground that takes no
	// village leaves fewer.
	constexpr int Villages(int cities)
	{
		if (cities <= 0) return(0);
		if (cities <= 30) return((cities + 2) / 3);
		return(10 + (cities - 30) / 7);
	}

	// Towns of the other environments in hundredths: none at 0, about one at the next step, two at 35, four at 100.
	constexpr int Town_Hundredths(int cities)
	{
		if (cities <= 0) return(0);
		return((cities + 32) * 3);
	}

	// On a mirrored map every town stands once on each part. The nearest whole number of such groups, at least one for
	// anything above nothing.
	constexpr int Mirrored_Groups(int hundredths, int copies)
	{
		if (hundredths <= 0) return(0);
		if (copies < 1) copies = 1;
		int const groups = (hundredths + 50 * copies) / (100 * copies);
		return(groups < 1 ? 1 : groups);
	}
}
