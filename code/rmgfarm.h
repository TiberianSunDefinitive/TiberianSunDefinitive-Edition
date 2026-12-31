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
#include <cstdlib>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Rules of the random map generator for farms: the buildings and things a theater's control file lists, how a farm lies
// beside its road, which tile of the field sets each cell of a field takes, and what stands on it.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgundergrowth.h.

bool RMG_Wants_Farms(void);

namespace RMGFarm
{
	using RMGRoadside::SIDES;
	using RMGRoadside::Step;
	using RMGRoadside::Way;
	using RMGUndergrowth::Offset;

	constexpr int LINES = 150;				// the buildings and things a table may have
	constexpr int SHORTEST_TRACK = 12;
	constexpr int LONGEST_TRACK = 20;
	constexpr int FEWEST_FIELDS = 2;
	constexpr int MOST_FIELDS = 6;
	constexpr int MOST_THINGS = 25;			// besides fences, hop poles and apple trees
	constexpr int MOST_FENCE = 45;			// cells of it
	constexpr int MEADOW = 2;				// the free cells between two fields
	constexpr int LEAST_FOR_HEADLAND = 5;	// cells along its rows
	constexpr int BARN_AT = 3;				// So far from the track stands the barn; the cells between are free with those round both.

	// Sides of a cell, one bit each in the order of Way.
	constexpr unsigned Bit(Way side)
	{
		return(1u << (int)side);
	}

	constexpr Way Opposite(Way side)
	{
		return((Way)(((int)side + 2) % SIDES));
	}

	constexpr unsigned ALONG_X = Bit(Way::EAST) | Bit(Way::WEST);
	constexpr unsigned ALONG_Y = Bit(Way::NORTH) | Bit(Way::SOUTH);

	constexpr unsigned Along(bool is_y)
	{
		return(is_y ? ALONG_Y : ALONG_X);
	}

	constexpr unsigned Turned_Sides(unsigned sides, int copy)
	{
		unsigned turned = 0;
		for (int side = 0; side < SIDES; side++) {
			if ((sides & Bit((Way)side)) != 0) turned |= Bit(RMGRoadside::Turned((Way)side, copy));
		}
		return(turned);
	}


	enum class Kind : unsigned char
	{
		BARN, SILO, HOUSE,			// buildings
		TRACTOR, PLOUGH, WAGON, BALE, SCARECROW, TROUGH, PIPE, MUCK,
		FENCE, DOWN, END, CORNER, GATE, HEDGE,		// DOWN is a fence that has fallen
		POLE, APPLE,
		COUNT
	};

	constexpr bool Is_Building(Kind kind)
	{
		return(kind <= Kind::HOUSE);
	}

	// One line of the table: a building type, or a terrain object.
	struct Line
	{
		std::string Name;
		Kind Is = Kind::COUNT;
		unsigned Sides = 0;		// the front of a building, the way a thing lies, the sides a fence goes on to; 0 for one that fits all
		int Width = 0;			// the cells of a building on the map, which the type gives; 0 for one that cannot be built
		int Height = 0;
	};

	using Table = std::vector<Line>;

	/*
	 * Reads a line of the table: name, kind, side. A side is one of the map for the front of a building, x or y for what lies
	 * along an axis, and - for what fits all. The last post of a fence has the side it stands at. A corner has the side its
	 * picture is named by: S joins the fences to the north and the east, and each quarter of a turn moves both on. The line
	 * comes from a file anyone may have written, so whatever is not exactly that is refused.
	 */
	inline bool Read_Line(std::string_view text, Line & line)
	{
		using namespace RMGUndergrowth;
		constexpr std::string_view KINDS[(int)Kind::COUNT] = {"barn", "silo", "house", "tractor", "plough", "wagon", "bale", "scarecrow", "trough", "pipe", "muck",
			"fence", "down", "end", "corner", "gate", "hedge", "pole", "apple"};
		constexpr std::string_view WAYS[] = {"N", "E", "S", "W", "x", "y", "-"};

		if (std::count(text.begin(), text.end(), ',') != 2) return(false);
		std::string_view const name = Next_Part(text, ',');
		std::string_view const * const kind = std::find(std::begin(KINDS), std::end(KINDS), Next_Part(text, ','));
		std::string_view const * const way = std::find(std::begin(WAYS), std::end(WAYS), Next_Part(text, ','));
		if (!Is_Word(name) || kind == std::end(KINDS) || way == std::end(WAYS)) return(false);
		line = Line();
		line.Name = name;
		line.Is = (Kind)(kind - std::begin(KINDS));
		Way const side = (Way)(way - std::begin(WAYS));
		bool const is_side = side <= Way::WEST;
		if (Is_Building(line.Is)) {
			line.Sides = is_side ? Bit(side) : 0;
			return(is_side || side == Way::ANY);
		}
		if (line.Is == Kind::END) {
			line.Sides = is_side ? Bit(Opposite(side)) : 0;
			return(is_side);
		}
		if (line.Is == Kind::CORNER) {
			line.Sides = is_side ? Bit(Opposite(side)) | Bit((Way)(((int)side + 3) % SIDES)) : 0;
			return(is_side);
		}
		bool const needs_axis = line.Is == Kind::FENCE || line.Is == Kind::DOWN || line.Is == Kind::GATE || line.Is == Kind::HEDGE || line.Is == Kind::POLE;
		line.Sides = side == Way::X ? ALONG_X : side == Way::Y ? ALONG_Y : 0;
		return(!is_side && (side != Way::ANY || !needs_axis));
	}

	// The line for a thing of this kind and way. Pick takes one of several that are alike. -1 without any.
	inline int Find_Line(Table const & table, Kind kind, unsigned sides, int pick)
	{
		std::vector<int> lines;
		for (int i = 0; i < (int)table.size(); i++) {
			if (table[i].Is == kind && (table[i].Sides == 0 || table[i].Sides == sides)) lines.push_back(i);
		}
		return(lines.empty() ? -1 : lines[pick % (int)lines.size()]);
	}

	/*
	 * The line of the building that takes the place of another one on a copy of the map (RMGSymmetry). The first of a kind
	 * with one front goes with the first with another, and so on, so a control file lists the sides of every house in the
	 * same order. A building without a front is its own twin. -1 without one.
	 */
	inline int Find_Twin(Table const & table, int line, int copy)
	{
		Line const & own = table[line];
		unsigned const sides = Turned_Sides(own.Sides, copy);
		int const width = copy >= 2 ? own.Height : own.Width;
		int const height = copy >= 2 ? own.Width : own.Height;
		int before = 0;
		for (int i = 0; i < line; i++) {
			if (table[i].Is == own.Is && table[i].Sides == own.Sides) before++;
		}
		for (int i = 0; i < (int)table.size(); i++) {
			if (table[i].Is != own.Is || table[i].Sides != sides || before-- > 0) continue;
			return(table[i].Width == width && table[i].Height == height ? i : -1);
		}
		return(-1);
	}

	// The buildings that can be put up on every copy of the map.
	inline std::vector<int> Whole_Lines(Table const & table, int copies)
	{
		std::vector<int> lines;
		for (int line = 0; line < (int)table.size(); line++) {
			bool is_whole = Is_Building(table[line].Is) && table[line].Width > 0 && table[line].Height > 0;
			for (int copy = 1; copy < copies; copy++) is_whole = is_whole && Find_Twin(table, line, copy) >= 0;
			if (is_whole) lines.push_back(line);
		}
		return(lines);
	}

	// How many farms a map has at most, by its longer side and what the control file asks for on one of ordinary size.
	constexpr int Farms_For_Map(int longer_side, int per_map)
	{
		return(per_map * (longer_side <= 180 ? 1 : longer_side <= 260 ? 2 : 3));
	}


	// What a field is. The last three are the region's own: flooded beds, hop poles on given-up ground, and apple trees on meadow.
	enum class Crop : unsigned char { PLOUGH, STUBBLE, CABBAGE, FALLOW, BOG, HOPS, ORCHARD };

	// The sets of the farm by their distance from HalfCliff::FURTHER_PLOUGH_X. Of each field the set behind it has the rows along y.
	constexpr int SET_PLOUGH = 0;
	constexpr int SET_STUBBLE = 2;
	constexpr int SET_CABBAGE = 4;
	constexpr int SET_FALLOW = 6;
	constexpr int SET_TRACKS = 8;
	constexpr int SET_BOG = 9;
	constexpr int SET_COUNT = 10;

	// So many tiles of each of them the generator uses.
	constexpr int PIECES_OF_SET[SET_COUNT] = {21, 21, 21, 21, 13, 13, 13, 13, 32, 22};

	/*
	 * The tiles of a field. Its border runs through the middles of cell sides, so the corners of a cell that lie in the field
	 * say which of the first 13 it takes. In 14 to 17 the rows turn towards a side, in 18 to 21 they do so at the border.
	 */
	constexpr int FULL = 1;
	constexpr int SHAPES = 13;
	constexpr int TURN = 14;
	constexpr int TURN_AT_BORDER = 18;
	constexpr Offset CORNERS[SIDES] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};		// north, east, south, west
	constexpr unsigned CORNERS_OF_SHAPE[SHAPES + 1] = {0, 15, 12, 9, 3, 6, 4, 8, 1, 2, 14, 13, 11, 7};
	constexpr Way TURNS[SIDES] = {Way::EAST, Way::SOUTH, Way::WEST, Way::NORTH};

	struct BorderTurn
	{
		unsigned Corners;
		Way Side;
	};
	constexpr BorderTurn BORDER_TURNS[2][SIDES] = {
		{{12, Way::EAST}, {12, Way::WEST}, {3, Way::EAST}, {3, Way::WEST}},
		{{6, Way::SOUTH}, {6, Way::NORTH}, {9, Way::SOUTH}, {9, Way::NORTH}},
	};

	// The tile with these corners in the field. 0 where there is none: two that lie across from each other are no border.
	constexpr int Shape_Of(unsigned corners)
	{
		for (int piece = 1; piece <= SHAPES; piece++) {
			if (CORNERS_OF_SHAPE[piece] == corners) return(piece);
		}
		return(0);
	}

	constexpr int Turn_Piece(Way side)
	{
		for (int i = 0; i < SIDES; i++) {
			if (TURNS[i] == side) return(TURN + i);
		}
		return(0);
	}

	constexpr int Border_Turn_Piece(bool is_y, unsigned corners, Way side)
	{
		for (int i = 0; i < SIDES; i++) {
			if (BORDER_TURNS[is_y][i].Corners == corners && BORDER_TURNS[is_y][i].Side == side) return(TURN_AT_BORDER + i);
		}
		return(0);
	}

	/*
	 * The tiles of the tracks, by the sides that are open: straight, bend, end, branch. A track begins with a mouth at the
	 * road on one side. A ditch has the first ten of those shapes, and passes under a track in a pipe. A drowned hollow is
	 * three cells wide and deep.
	 */
	constexpr int WAYS = 14;
	constexpr int WAYS_OF_DITCH = 10;
	constexpr unsigned SIDES_OF_WAY[WAYS + 1] = {0, 10, 5, 9, 3, 6, 12, 2, 8, 4, 1, 14, 11, 7, 13};
	constexpr int MOUTH = 15;				// and one more for each side in the order of Way
	constexpr int DITCH = 18;				// so many before the first ditch
	constexpr int PIPE = 29;				// along x, and behind it along y
	constexpr int HOLLOW = 31;				// in rows along x, and behind it along y
	constexpr int HOLLOW_SIZE = 3;

	constexpr int Way_Piece(unsigned sides)
	{
		for (int piece = 1; piece <= WAYS; piece++) {
			if (SIDES_OF_WAY[piece] == sides) return(piece);
		}
		return(0);
	}

	/*
	 * The tiles of the flooded beds: the first 13 as in a field, with the dyke at the border. Then a dyke across the bed along
	 * x and y, the same with a sluice, that dyke where it meets the outer one, and where two cross.
	 */
	constexpr int DYKE = 14;
	constexpr int SLUICE = 16;
	constexpr int DYKE_MEETS = 18;
	constexpr int DYKES_CROSS = 22;
	constexpr unsigned CORNERS_OF_MEETING[SIDES] = {6, 9, 12, 3};		// the first two along x

	constexpr int Meeting_Piece(unsigned corners)
	{
		for (int i = 0; i < SIDES; i++) {
			if (CORNERS_OF_MEETING[i] == corners) return(DYKE_MEETS + i);
		}
		return(0);
	}


	// A cell of a farm: the set, by its distance from the first one, the tile from 1, and the cell of that tile.
	struct Ground
	{
		int X = 0;
		int Y = 0;
		int Set = 0;
		int Piece = 0;
		int Part = 0;
	};

	// The corners of a cell on a copy of the map. Half a turn changes all of them, x and y those to the east and the west.
	constexpr int Turned_Corner(int corner, int copy)
	{
		constexpr int COPIES[4][SIDES] = {{0, 1, 2, 3}, {2, 3, 0, 1}, {0, 3, 2, 1}, {2, 1, 0, 3}};
		return(COPIES[copy & 3][corner]);
	}

	constexpr unsigned Turned_Corners(unsigned corners, int copy)
	{
		unsigned turned = 0;
		for (int corner = 0; corner < SIDES; corner++) {
			if ((corners & (1u << corner)) != 0) turned |= 1u << Turned_Corner(corner, copy);
		}
		return(turned);
	}

	// What lies on a copy of the map (RMGSymmetry) in the place of this cell. The place itself is the caller's.
	constexpr Ground Turned_Ground(Ground ground, int copy)
	{
		int const swap = copy >= 2 ? 1 : 0;
		int const piece = ground.Piece;
		if (ground.Set < SET_TRACKS) {
			bool const is_y = (ground.Set & 1) != 0;
			ground.Set ^= swap;
			if (piece <= SHAPES) {
				ground.Piece = Shape_Of(Turned_Corners(CORNERS_OF_SHAPE[piece], copy));
			} else if (piece < TURN_AT_BORDER) {
				ground.Piece = Turn_Piece(RMGRoadside::Turned(TURNS[piece - TURN], copy));
			} else {
				BorderTurn const & turn = BORDER_TURNS[is_y][piece - TURN_AT_BORDER];
				ground.Piece = Border_Turn_Piece(is_y != (swap != 0), Turned_Corners(turn.Corners, copy), RMGRoadside::Turned(turn.Side, copy));
			}
		} else if (ground.Set == SET_BOG) {
			if (piece <= SHAPES) {
				ground.Piece = Shape_Of(Turned_Corners(CORNERS_OF_SHAPE[piece], copy));
			} else if (piece < DYKE_MEETS) {
				ground.Piece = DYKE + ((piece - DYKE) ^ swap);
			} else if (piece < DYKES_CROSS) {
				ground.Piece = Meeting_Piece(Turned_Corners(CORNERS_OF_MEETING[piece - DYKE_MEETS], copy));
			}
		} else if (piece <= WAYS) {
			ground.Piece = Way_Piece(Turned_Sides(SIDES_OF_WAY[piece], copy));
		} else if (piece < MOUTH + SIDES) {
			ground.Piece = MOUTH + (int)RMGRoadside::Turned((Way)(piece - MOUTH), copy);
		} else if (piece < PIPE) {
			ground.Piece = DITCH + Way_Piece(Turned_Sides(SIDES_OF_WAY[piece - DITCH], copy));
		} else if (piece < HOLLOW) {
			ground.Piece = PIPE + ((piece - PIPE) ^ swap);
		} else {
			int x = ground.Part % HOLLOW_SIZE;
			int y = ground.Part / HOLLOW_SIZE;
			if ((copy & 1) != 0) {
				x = HOLLOW_SIZE - 1 - x;
				y = HOLLOW_SIZE - 1 - y;
			}
			ground.Piece = HOLLOW + ((piece - HOLLOW) ^ swap);
			ground.Part = swap != 0 ? x * HOLLOW_SIZE + y : y * HOLLOW_SIZE + x;
		}
		return(ground);
	}


	struct Box
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;

		constexpr bool Has(int x, int y) const { return(x >= X && y >= Y && x < X + Width && y < Y + Height); }
	};

	// Do two of them have fewer than so many free cells between them?
	constexpr bool Touches(Box const & a, Box const & b, int gap)
	{
		return(a.X < b.X + b.Width + gap && b.X < a.X + a.Width + gap && a.Y < b.Y + b.Height + gap && b.Y < a.Y + a.Height + gap);
	}

	struct Field
	{
		Crop Is = Crop::PLOUGH;
		bool IsAlongY = false;		// Do its rows run along y?
		Box Area;
		int CutCorner = -1;			// the corner that is cut off, in the order of CORNERS
		int Cut = 0;				// and by how many cells

		// Where it lies from the track: on the side of the yard or on the other one, beside the track or behind the first fields,
		// how far along the track it begins, and how far from the track it begins and ends.
		bool IsByYard = false;
		bool IsBehind = false;
		int Start = 0;
		int Near = 0;
		int Far = 0;
		bool HasDitch = false;
	};

	// Does this corner of the cells lie in the field?
	constexpr bool Is_Inside(Field const & field, int x, int y)
	{
		int const left = x - field.Area.X;
		int const top = y - field.Area.Y;
		int const right = field.Area.Width - left;
		int const low = field.Area.Height - top;
		if (left <= 0 || top <= 0 || right <= 0 || low <= 0) return(false);
		int const from_corner[SIDES] = {left + top, right + top, right + low, left + low};
		return(field.CutCorner < 0 || from_corner[field.CutCorner] > field.Cut + 1);
	}

	constexpr unsigned Corners_Inside(Field const & field, int x, int y)
	{
		unsigned corners = 0;
		for (int corner = 0; corner < SIDES; corner++) {
			if (Is_Inside(field, x + CORNERS[corner].X, y + CORNERS[corner].Y)) corners |= 1u << corner;
		}
		return(corners);
	}

	/*
	 * The tiles of a field. At both ends of its rows lies a headland, ploughed the other way, by the field's box: at a cut
	 * corner the rows simply run out. A given-up field has none, and that of the cabbages is bare soil. An orchard has no tiles.
	 */
	inline std::vector<Ground> Tiles_Of(Field const & field)
	{
		std::vector<Ground> tiles;
		if (field.Is == Crop::ORCHARD) return(tiles);
		Box const & area = field.Area;
		bool const is_y = field.IsAlongY;
		int const length = is_y ? area.Height : area.Width;
		int const width = is_y ? area.Width : area.Height;
		bool const is_old = field.Is == Crop::FALLOW || field.Is == Crop::HOPS;
		bool const has_headland = !is_old && field.Is != Crop::BOG && length >= LEAST_FOR_HEADLAND;
		int const own = field.Is == Crop::PLOUGH ? SET_PLOUGH : field.Is == Crop::STUBBLE ? SET_STUBBLE : field.Is == Crop::CABBAGE ? SET_CABBAGE : SET_FALLOW;
		int const headland = field.Is == Crop::STUBBLE ? SET_STUBBLE : SET_PLOUGH;
		for (int y = area.Y; y < area.Y + area.Height; y++) {
			for (int x = area.X; x < area.X + area.Width; x++) {
				unsigned const corners = Corners_Inside(field, x, y);
				Ground tile{x, y, own + (is_y ? 1 : 0), Shape_Of(corners), 0};
				if (tile.Piece == 0) continue;
				int const along = is_y ? y - area.Y : x - area.X;
				int const across = is_y ? x - area.X : y - area.Y;
				if (field.Is == Crop::BOG) {
					tile.Set = SET_BOG;
					if (along == length / 2) {			// One dyke lies across the bed, with a sluice in the middle.
						bool const is_dyke_y = !is_y;
						int const meeting = Meeting_Piece(corners);
						if (tile.Piece == FULL) {
							tile.Piece = (across == width / 2 ? SLUICE : DYKE) + (is_dyke_y ? 1 : 0);
						} else if (meeting != 0 && (meeting >= DYKE_MEETS + 2) == is_dyke_y) {
							tile.Piece = meeting;
						}
					}
				} else if (has_headland && (along == 0 || along == length - 1)) {
					tile.Set = headland + (is_y ? 0 : 1);
				} else if (has_headland && (along == 1 || along == length - 2)) {
					Way const side = is_y ? (along == 1 ? Way::NORTH : Way::SOUTH) : (along == 1 ? Way::WEST : Way::EAST);
					int const at_border = Border_Turn_Piece(is_y, corners, side);
					tile.Set = headland + (is_y ? 1 : 0);
					tile.Piece = tile.Piece == FULL ? Turn_Piece(side) : at_border != 0 ? at_border : tile.Piece;
				}
				tiles.push_back(tile);
			}
		}
		return(tiles);
	}


	struct House
	{
		int Line = 0;
		Box Area;
	};

	// Something that stands on a cell. Pick chooses between lines that are alike, on a turned copy of the map as well.
	struct Thing
	{
		Kind Is = Kind::COUNT;
		int X = 0;
		int Y = 0;
		unsigned Sides = 0;
		int Pick = 0;
	};

	/*
	 * A farm: a track that leads straight off a road, the yard beside its beginning, and fields on both sides of it. A place
	 * on it is counted from the first cell of the track: along the track, and across it with the yard on the higher side.
	 */
	struct Farm
	{
		int X = 0;
		int Y = 0;
		Way Out = Way::NORTH;		// the side the track goes to
		Way Yard = Way::EAST;		// the side of it the yard is on
		int Length = 0;
		int Spur = 0;				// the cell of the track where a way leaves for the barn
		std::vector<Box> Boxes;		// the ground of the track, the buildings and the fields, in this order
		std::vector<House> Houses;	// the barn first
		std::vector<Field> Fields;
		std::vector<Ground> Tiles;
		std::vector<Thing> Things;

		Offset At(int across, int along) const
		{
			Offset const out = Step(Out);
			Offset const yard = Step(Yard);
			return(Offset{X + yard.X * across + out.X * along, Y + yard.Y * across + out.Y * along});
		}

		Box Around(int across, int along, int wide, int deep) const
		{
			Offset const a = At(across, along);
			Offset const b = At(across + wide - 1, along + deep - 1);
			return(Box{std::min(a.X, b.X), std::min(a.Y, b.Y), std::abs(a.X - b.X) + 1, std::abs(a.Y - b.Y) + 1});
		}

		Ground const * Tile_At(int x, int y) const
		{
			auto const found = std::find_if(Tiles.begin(), Tiles.end(), [x, y](Ground const & tile) { return(tile.X == x && tile.Y == y); });
			return(found == Tiles.end() ? nullptr : &*found);
		}

		bool Has_Thing(int x, int y) const
		{
			return(std::any_of(Things.begin(), Things.end(), [x, y](Thing const & thing) { return(thing.X == x && thing.Y == y); }));
		}

		// Is this a cell of a building, or one so near to it?
		bool Is_By_House(int x, int y, int gap) const
		{
			return(std::any_of(Houses.begin(), Houses.end(), [x, y, gap](House const & house) { return(Touches(house.Area, Box{x, y, 1, 1}, gap)); }));
		}

		void Put_Tile(Ground const & tile)
		{
			auto const found = std::find_if(Tiles.begin(), Tiles.end(), [&tile](Ground const & other) { return(tile.X == other.X && tile.Y == other.Y); });
			if (found == Tiles.end()) {
				Tiles.push_back(tile);
			} else {
				*found = tile;
			}
		}
	};

	template<class Roll>
	void Shuffle(std::vector<Crop> & crops, Roll && roll)
	{
		for (int i = (int)crops.size() - 1; i > 0; i--) std::swap(crops[i], crops[roll(0, i)]);
	}

	// What a farm has at the least. The small one is for ground that houses, water and slopes cut up.
	struct Measures
	{
		int Track;
		int Fields;
	};

	constexpr Measures USUAL = {SHORTEST_TRACK, FEWEST_FIELDS};
	constexpr Measures SMALL = {7, 1};


	template<class IsOpen>
	int Track_Room(Farm const & farm, IsOpen && is_open)
	{
		int length = 0;
		for (bool is_going = true; is_going && length < LONGEST_TRACK; length += is_going ? 1 : 0) {
			for (int across = -1; across <= 1; across++) {
				Offset const cell = farm.At(across, length);
				is_going = is_going && is_open(cell.X, cell.Y);
			}
		}
		return(length);
	}

	/*
	 * Plans the track, the buildings and the fields of a farm that begins at this cell beside a road. Is_Open says whether a
	 * cell is free and as high as this one. False where the farm has no room. Crops are what fields there can be, whole the
	 * buildings, by their lines. No kind of the four usual fields comes twice before each has come once, the rows run both ways,
	 * and at most one field is of the region's own kinds.
	 */
	template<class IsOpen, class Roll>
	bool Plan_Farm(Farm & farm, Table const & table, std::vector<int> const & whole, std::vector<Crop> const & crops, int wanted, IsOpen && is_open, Roll && roll,
		Measures const & least = USUAL)
	{
		farm.Boxes.clear();
		farm.Houses.clear();
		farm.Fields.clear();
		farm.Tiles.clear();
		farm.Things.clear();

		// One free cell beside the track is enough, so its box is the exception.
		auto is_free = [&](Box const & area, int gap) {
			for (int i = 0; i < (int)farm.Boxes.size(); i++) {
				if (Touches(area, farm.Boxes[i], i == 0 ? 1 : gap)) return(false);
			}
			for (int y = area.Y - 1; y <= area.Y + area.Height; y++) {
				for (int x = area.X - 1; x <= area.X + area.Width; x++) {
					if (!is_open(x, y)) return(false);
				}
			}
			return(true);
		};

		int const length = Track_Room(farm, is_open);
		if (length < least.Track) return(false);
		farm.Length = (int)roll(least.Track, length);
		farm.Boxes.push_back(farm.Around(0, 0, 1, farm.Length));

		// The buildings look to the track. The house stands near the road, the barn behind it, the silo at the barn's far corner.
		bool const is_x = farm.Yard == Way::EAST || farm.Yard == Way::WEST;
		auto build = [&](Kind kind, int across, int along, bool is_last_row, int & wide, int & deep) {
			std::vector<int> lines;
			for (int const line : whole) {
				if (table[line].Is == kind && (table[line].Sides == 0 || table[line].Sides == Bit(Opposite(farm.Yard)))) lines.push_back(line);
			}
			if (lines.empty()) return(false);
			int const line = lines[roll(0, (int)lines.size() - 1)];
			wide = is_x ? table[line].Width : table[line].Height;
			deep = is_x ? table[line].Height : table[line].Width;
			Box const area = farm.Around(across, along - (is_last_row ? deep - 1 : 0), wide, deep);
			if (!is_free(area, 1)) return(false);
			farm.Boxes.push_back(area);
			farm.Houses.push_back({line, area});
			return(true);
		};
		int wide = 0;
		int deep = 0;
		int along = (int)roll(1, 2);
		bool const has_home = build(Kind::HOUSE, 2, along, false, wide, deep);
		if (has_home) along += deep + 2;
		bool has_barn = false;
		while (!has_barn && along + 3 < farm.Length) {
			has_barn = build(Kind::BARN, BARN_AT, along, false, wide, deep);
			if (!has_barn) along++;
		}
		if (!has_barn) return(false);
		farm.Spur = along + deep / 2;
		int const yard_end = along + deep;
		int const silo_at = BARN_AT + wide + 1;
		build(Kind::SILO, silo_at, yard_end - 1, true, wide, deep);
		if (has_home) std::swap(farm.Houses[0], farm.Houses[1]);

		std::vector<Crop> usual;
		std::vector<Crop> special;
		for (Crop const crop : crops) (crop <= Crop::FALLOW ? usual : special).push_back(crop);
		if (usual.empty()) return(false);
		Shuffle(usual, roll);
		std::vector<Crop> order = usual;
		if (!special.empty() && roll(1, 2) == 1) {
			int const at = (int)roll(1, std::min(3, (int)order.size()));
			order.insert(order.begin() + at, special[roll(0, (int)special.size() - 1)]);
		}
		while ((int)order.size() < wanted) {
			Shuffle(usual, roll);
			order.insert(order.end(), usual.begin(), usual.end());
		}

		bool const is_first_y = roll(0, 1) == 1;
		bool const is_track_y = !is_x;
		int behind[2] = {};
		auto grow = [&](bool is_by_yard, bool is_behind, int start) {
			int const near_edge = is_behind ? behind[is_by_yard] : 2;
			int far_edge = near_edge;
			for (int at = start; at < farm.Length - 2 && (int)farm.Fields.size() < wanted; at++) {
				int const number = (int)farm.Fields.size();
				Field field;
				field.Is = order[number];
				field.IsAlongY = number < 2 ? is_first_y != (number == 1) : roll(0, 1) == 1;
				int rows = (int)roll(7, 10);
				int const across = (int)roll(6, 9);
				if (field.Is == Crop::FALLOW && roll(1, 2) == 1) rows -= 2;
				for (int less = 0; less < 4; less++) {
					int const long_side = std::max(rows - less, LEAST_FOR_HEADLAND);
					int const short_side = std::max(across - less, LEAST_FOR_HEADLAND);
					int const field_wide = field.IsAlongY == is_track_y ? short_side : long_side;
					int const field_deep = field.IsAlongY == is_track_y ? long_side : short_side;
					Box const area = farm.Around(is_by_yard ? near_edge : -near_edge - field_wide + 1, at, field_wide, field_deep);
					if (!is_free(area, MEADOW)) continue;
					field.Area = area;
					field.IsByYard = is_by_yard;
					field.IsBehind = is_behind;
					field.Start = at;
					field.Near = near_edge;
					field.Far = near_edge + field_wide;
					if (roll(1, 3) == 1) {
						field.CutCorner = (int)roll(0, SIDES - 1);
						field.Cut = (int)roll(2, 3);
					}
					farm.Boxes.push_back(area);
					farm.Fields.push_back(field);
					far_edge = std::max(far_edge, field.Far);
					at += field_deep + MEADOW - 1;
					break;
				}
			}
			behind[is_by_yard] = far_edge + MEADOW;
		};
		int const start = (int)roll(1, 3);
		grow(false, false, start);
		grow(true, false, yard_end + MEADOW);
		grow(false, true, start);
		grow(true, true, yard_end + MEADOW);
		return((int)farm.Fields.size() >= least.Fields);
	}


	/*
	 * A fence or a hedge along the side of a field that looks to the track, with a gate in it, and sometimes along the next
	 * side as well. It stands in the cells beside the field. A side with a ditch gets none.
	 */
	template<class IsOpen, class Roll>
	void Fence_Fields(Farm & farm, bool has_hedge, IsOpen && is_open, Roll && roll)
	{
		int cells = 0;
		for (Field const & field : farm.Fields) {
			if (roll(1, 4) == 1) continue;
			Box const & area = field.Area;
			Way const to_track = field.IsByYard ? Opposite(farm.Yard) : farm.Yard;
			std::vector<Way> sides = {to_track};
			if (roll(1, 2) == 1) sides.push_back(!field.HasDitch && roll(0, 1) == 1 ? Opposite(farm.Out) : farm.Out);
			bool const is_hedge = has_hedge && roll(1, 4) == 1;

			auto has = [&sides](Way side) { return(std::find(sides.begin(), sides.end(), side) != sides.end()); };
			bool const has_corner = sides.size() == 2;
			int length = has_corner ? 1 : 0;
			for (Way const side : sides) length += side == Way::NORTH || side == Way::SOUTH ? area.Width : area.Height;
			if (cells + length > MOST_FENCE) continue;

			auto put = [&](Kind kind, int x, int y, unsigned joins) {
				int const pick = (int)roll(0, 9999);
				if (farm.Tile_At(x, y) != nullptr || farm.Has_Thing(x, y) || farm.Is_By_House(x, y, 0) || !is_open(x, y)) return;
				farm.Things.push_back({kind, x, y, joins, pick});
				cells++;
			};
			for (Way const side : sides) {
				bool const is_along_x = side == Way::NORTH || side == Way::SOUTH;
				Way const low = is_along_x ? Way::WEST : Way::NORTH;
				Way const high = Opposite(low);
				int const count = is_along_x ? area.Width : area.Height;
				int const gate = side == to_track ? (int)roll(2, count - 3) : -1;
				for (int i = 0; i < count; i++) {
					int const x = is_along_x ? area.X + i : side == Way::WEST ? area.X - 1 : area.X + area.Width;
					int const y = !is_along_x ? area.Y + i : side == Way::NORTH ? area.Y - 1 : area.Y + area.Height;
					if (is_hedge) {
						if (i != gate) put(Kind::HEDGE, x, y, Bit(low) | Bit(high));
						continue;
					}
					bool const is_low_end = i == 0 && !has(low);
					bool const is_high_end = i == count - 1 && !has(high);
					if (is_low_end || is_high_end) {
						put(Kind::END, x, y, Bit(is_low_end ? high : low));
					} else if (i == gate) {
						put(Kind::GATE, x, y, Bit(low) | Bit(high));
					} else {
						put(roll(1, 10) == 1 ? Kind::DOWN : Kind::FENCE, x, y, Bit(low) | Bit(high));
					}
				}
			}
			if (has_corner) {
				int const x = has(Way::WEST) ? area.X - 1 : area.X + area.Width;
				int const y = has(Way::NORTH) ? area.Y - 1 : area.Y + area.Height;
				put(is_hedge ? Kind::HEDGE : Kind::CORNER, x, y, is_hedge ? ALONG_X : Bit(Opposite(sides[0])) | Bit(Opposite(sides[1])));
			}
		}
	}


	// What was left on the fields and by the barn.
	template<class IsOpen, class Roll>
	void Leave_Things(Farm & farm, IsOpen && is_open, Roll && roll)
	{
		int count = 0;
		auto put = [&](Kind kind, Offset cell, unsigned sides) {
			int const pick = (int)roll(0, 9999);
			bool const is_counted = kind != Kind::POLE && kind != Kind::APPLE;
			if ((is_counted && count >= MOST_THINGS) || farm.Has_Thing(cell.X, cell.Y)) return(false);
			farm.Things.push_back({kind, cell.X, cell.Y, sides, pick});
			if (is_counted) count++;
			return(true);
		};

		bool has_tractor = false;
		bool has_wagon = false;
		for (Field const & field : farm.Fields) {
			Box const & area = field.Area;
			std::vector<Offset> full;
			for (int y = area.Y + 1; y < area.Y + area.Height - 1; y++) {
				for (int x = area.X + 1; x < area.X + area.Width - 1; x++) {
					Ground const * const tile = farm.Tile_At(x, y);
					if (Shape_Of(Corners_Inside(field, x, y)) == FULL && (tile == nullptr || tile->Set != SET_TRACKS)) full.push_back({x, y});
				}
			}
			if (full.empty()) continue;
			auto some = [&](void) { return(full[roll(0, (int)full.size() - 1)]); };
			auto is_full = [&full](Offset cell) { return(std::any_of(full.begin(), full.end(), [cell](Offset const & other) { return(other.X == cell.X && other.Y == cell.Y); })); };
			unsigned const rows = Along(field.IsAlongY);
			Offset const next = field.IsAlongY ? Offset{0, 1} : Offset{1, 0};
			switch (field.Is) {
				case Crop::PLOUGH:
					if (!has_tractor) {
						has_tractor = true;
						Offset const cell = some();
						Offset const back{cell.X - next.X, cell.Y - next.Y};
						if (put(Kind::TRACTOR, cell, rows) && is_full(back)) put(Kind::PLOUGH, back, rows);
					} else if (roll(1, 2) == 1) {
						Offset const cell = some();
						int const pipes = (int)roll(2, 4);
						for (int i = 0; i < pipes; i++) {
							Offset const pipe{cell.X + next.X * i, cell.Y + next.Y * i};
							if (is_full(pipe)) put(Kind::PIPE, pipe, rows);
						}
					}
					break;
				case Crop::STUBBLE: {
					if (!has_wagon) put(Kind::WAGON, some(), rows);
					has_wagon = true;
					int const bales = (int)roll(4, 7);
					for (int i = 0; i < bales; i++) put(Kind::BALE, some(), 0);
					break;
				}
				case Crop::CABBAGE:
					put(Kind::SCARECROW, some(), 0);
					break;
				case Crop::FALLOW:
					if (roll(1, 2) == 1) {
						Offset const cell = some();
						put(Kind::PLOUGH, cell, Along(roll(0, 1) == 1));
					}
					break;
				case Crop::HOPS:			// Rows of poles, a free one between two of them.
					for (Offset const & cell : full) {
						int const across = field.IsAlongY ? cell.X - area.X : cell.Y - area.Y;
						if (across % 2 == 1 && roll(1, 9) > 1) put(Kind::POLE, cell, rows);
					}
					break;
				case Crop::ORCHARD:			// Every second cell both ways, so that nobody is stopped.
					for (Offset const & cell : full) {
						if ((cell.X - area.X) % 2 == 1 && (cell.Y - area.Y) % 2 == 1 && roll(1, 6) > 1) put(Kind::APPLE, cell, 0);
					}
					break;
				default:
					break;
			}
		}

		Box const & barn = farm.Houses.front().Area;
		std::vector<Offset> beside;
		for (int y = barn.Y - 1; y <= barn.Y + barn.Height; y++) {
			for (int x = barn.X - 1; x <= barn.X + barn.Width; x++) {
				if (!farm.Is_By_House(x, y, 0) && farm.Tile_At(x, y) == nullptr && is_open(x, y)) beside.push_back({x, y});
			}
		}
		for (Kind const kind : {Kind::MUCK, Kind::TROUGH, Kind::BALE}) {
			if (!beside.empty() && (kind != Kind::BALE || roll(1, 2) == 1)) put(kind, beside[roll(0, (int)beside.size() - 1)], 0);
		}
	}


	/*
	 * Fills a planned farm in: the tiles of its fields, the track with the way to the barn, ditches along the side of a field
	 * that looks to the road, drowned hollows in ploughed soil, and the things. Has_mouth is set where the track begins at the
	 * road itself.
	 */
	template<class IsOpen, class Roll>
	void Dress_Farm(Farm & farm, bool has_mouth, bool has_hedge, IsOpen && is_open, Roll && roll)
	{
		for (Field const & field : farm.Fields) {
			std::vector<Ground> const tiles = Tiles_Of(field);
			farm.Tiles.insert(farm.Tiles.end(), tiles.begin(), tiles.end());
		}

		auto put = [&farm](int across, int along, int piece) {
			Offset const cell = farm.At(across, along);
			farm.Put_Tile({cell.X, cell.Y, SET_TRACKS, piece, 0});
		};
		Way const back = Opposite(farm.Out);
		Way const from_yard = Opposite(farm.Yard);
		for (int along = 0; along < farm.Length; along++) {
			unsigned const sides = (along > 0 ? Bit(back) : 0u) | (along < farm.Length - 1 ? Bit(farm.Out) : 0u);
			put(0, along, along == 0 && has_mouth ? MOUTH + (int)back : Way_Piece(sides));
		}
		put(0, farm.Spur, Way_Piece(Bit(farm.Out) | Bit(back) | Bit(farm.Yard)));
		for (int across = 1; across < BARN_AT; across++) {
			put(across, farm.Spur, Way_Piece(Bit(from_yard) | (across < BARN_AT - 1 ? Bit(farm.Yard) : 0u)));
		}

		int const MOST_DITCHES = 2;
		int ditches = 0;
		for (int i = 0; i < (int)farm.Fields.size(); i++) {
			Field & field = farm.Fields[i];
			int const along = field.Start - 1;
			if (field.IsBehind || ditches == MOST_DITCHES || along < 2 || along >= farm.Length - 1 || std::abs(along - farm.Spur) < 2 || roll(1, 2) == 1) continue;
			int const turn = field.IsByYard ? 1 : -1;
			auto is_free = [&](int across) {
				Offset const cell = farm.At(across * turn, along);
				if (farm.Is_By_House(cell.X, cell.Y, 1) || !is_open(cell.X, cell.Y) || (across != 0 && farm.Tile_At(cell.X, cell.Y) != nullptr)) return(false);
				return(std::none_of(farm.Fields.begin(), farm.Fields.end(), [cell](Field const & other) { return(other.Area.Has(cell.X, cell.Y)); }));
			};
			bool is_clear = true;
			for (int across = -1; across < field.Far; across++) is_clear = is_clear && is_free(across);
			if (!is_clear) continue;
			int const last = is_free(-2) ? -2 : -1;
			Way const toward = field.IsByYard ? from_yard : farm.Yard;
			for (int across = field.Far - 1; across >= last; across--) {
				unsigned const sides = (across > last ? Bit(toward) : 0u) | (across < field.Far - 1 ? Bit(Opposite(toward)) : 0u);
				bool const is_along_y = toward == Way::NORTH || toward == Way::SOUTH;
				put(across * turn, along, across == 0 ? PIPE + (is_along_y ? 1 : 0) : DITCH + Way_Piece(sides));
			}
			field.HasDitch = true;
			ditches++;
		}

		for (Field const & field : farm.Fields) {
			if (field.Is != Crop::PLOUGH || roll(1, 3) != 1) continue;
			int const left = field.Area.X + (int)roll(2, std::max(field.Area.Width - HOLLOW_SIZE - 2, 2));
			int const top = field.Area.Y + (int)roll(2, std::max(field.Area.Height - HOLLOW_SIZE - 2, 2));
			bool is_full = true;
			for (int part = 0; part < HOLLOW_SIZE * HOLLOW_SIZE; part++) {
				Ground const * const tile = farm.Tile_At(left + part % HOLLOW_SIZE, top + part / HOLLOW_SIZE);
				is_full = is_full && tile != nullptr && tile->Set == SET_PLOUGH + (field.IsAlongY ? 1 : 0) && tile->Piece == FULL;
			}
			for (int part = 0; part < HOLLOW_SIZE * HOLLOW_SIZE && is_full; part++) {
				farm.Put_Tile({left + part % HOLLOW_SIZE, top + part / HOLLOW_SIZE, SET_TRACKS, HOLLOW + (field.IsAlongY ? 1 : 0), part});
			}
		}

		Fence_Fields(farm, has_hedge, is_open, roll);
		Leave_Things(farm, is_open, roll);
	}
}
