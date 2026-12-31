/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "halfcliff.h"
#include "rmgroads.h"

#include <algorithm>
#include <array>
#include <map>
#include <vector>

// Rules of the random map generator for the ways of a map's countryside: the roads that join its villages and bridges, the
// ways that run along the sea on a wall, and the walls that hold a half cliff where a road runs by.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgundergrowth.h.

namespace RMGWays
{
	using RMGRoads::Bit;
	using RMGRoads::EAST;
	using RMGRoads::Kind;
	using RMGRoads::NORTH;
	using RMGRoads::Offset;
	using RMGRoads::Opposite;
	using RMGRoads::SOUTH;
	using RMGRoads::Step;
	using RMGRoads::WEST;

	constexpr int JOIN_REACH = 45;		// cells between two places that a road joins, at most
	constexpr int JOIN_LEAST = 6;		// the length of such a road, in cells
	constexpr int JOIN_MOST = 62;
	constexpr int PATH_MOST = 34;		// a longer one is no footpath
	constexpr bool Takes_Traffic(Kind kind)
	{
		return(kind == Kind::WIDE || kind == Kind::NARROW);
	}

	constexpr int VILLAGE_LEAST = 8;	// cells of road that make a village

	// How many places of a map of this size roads join: one to three.
	constexpr int Roads_For_Map(int width, int height)
	{
		int const cells = width * height;
		return(cells < 5000 ? 1 : cells < 11000 ? 2 : 3);
	}

	// What a road is made of that joins two places: two of three are paved, and paths stay short.
	template<class Roll>
	Kind Choose_Kind(int cells, Roll && roll)
	{
		bool const is_path = roll(0, 2) == 0;
		return(is_path && cells <= PATH_MOST ? Kind::PATH : Kind::NARROW);
	}


	// ---- Coast ways ----

	constexpr int WAY_LEAST = 8;		// pieces of shore a coast way is long
	constexpr int WAY_MOST = 45;
	constexpr int ROAD_LEAST = 14;		// a shorter one is always a footpath
	constexpr int WAY_APART = 20;		// cells between two of them
	constexpr int WAY_FROM_START = 14;	// and between one and a start
	constexpr int WORKS_APART = 6;		// pieces from one with steps or a fallen wall to the next

	/*
	 * A piece of the shore set as a way runs over it: the piece's size, the cells of the way from one end to the other, and the
	 * sides on which it leaves the first and the last of them. All other cells lie on the side of the water.
	 */
	struct ShorePiece
	{
		int Width;
		int Height;
		int Count;
		Offset Way[3];
		int Ends[2];
	};

	constexpr int SHORE_PIECES = HalfCliff::WALL_COPIES;	// the last two of the set have no way
	constexpr ShorePiece SHORES[SHORE_PIECES] = {
		{2, 2, 2, {{0, 0}, {1, 0}}, {WEST, EAST}},
		{2, 2, 2, {{0, 0}, {1, 0}}, {WEST, EAST}},
		{2, 2, 2, {{0, 0}, {1, 0}}, {WEST, EAST}},
		{1, 2, 1, {{0, 0}}, {WEST, EAST}},
		{2, 3, 3, {{0, 0}, {1, 0}, {1, 1}}, {WEST, EAST}},
		{2, 3, 3, {{0, 1}, {0, 0}, {1, 0}}, {WEST, EAST}},
		{2, 2, 1, {{0, 0}}, {WEST, NORTH}},
		{2, 2, 1, {{0, 0}}, {WEST, NORTH}},
		{2, 2, 2, {{0, 0}, {0, 1}}, {NORTH, SOUTH}},
		{2, 2, 2, {{0, 0}, {0, 1}}, {NORTH, SOUTH}},
		{2, 2, 2, {{0, 0}, {0, 1}}, {NORTH, SOUTH}},
		{2, 1, 1, {{0, 0}}, {NORTH, SOUTH}},
		{3, 2, 3, {{1, 0}, {0, 0}, {0, 1}}, {NORTH, SOUTH}},
		{3, 2, 3, {{0, 0}, {0, 1}, {1, 1}}, {NORTH, SOUTH}},
		{2, 2, 1, {{0, 1}}, {WEST, SOUTH}},
		{2, 2, 1, {{0, 1}}, {WEST, SOUTH}},
		{2, 2, 2, {{0, 1}, {1, 1}}, {WEST, EAST}},
		{2, 2, 2, {{0, 1}, {1, 1}}, {WEST, EAST}},
		{2, 2, 2, {{0, 1}, {1, 1}}, {WEST, EAST}},
		{1, 2, 1, {{0, 1}}, {WEST, EAST}},
		{2, 3, 3, {{0, 2}, {1, 2}, {1, 1}}, {WEST, EAST}},
		{2, 3, 3, {{0, 1}, {0, 2}, {1, 2}}, {WEST, EAST}},
		{2, 2, 1, {{1, 1}}, {EAST, SOUTH}},
		{2, 2, 1, {{1, 1}}, {EAST, SOUTH}},
		{2, 2, 2, {{1, 0}, {1, 1}}, {NORTH, SOUTH}},
		{2, 2, 2, {{1, 0}, {1, 1}}, {NORTH, SOUTH}},
		{2, 2, 2, {{1, 0}, {1, 1}}, {NORTH, SOUTH}},
		{2, 1, 1, {{1, 0}}, {NORTH, SOUTH}},
		{3, 2, 3, {{1, 0}, {2, 0}, {2, 1}}, {NORTH, SOUTH}},
		{3, 2, 3, {{2, 0}, {2, 1}, {1, 1}}, {NORTH, SOUTH}},
		{2, 2, 1, {{1, 0}}, {NORTH, EAST}},
		{2, 2, 1, {{1, 0}}, {NORTH, EAST}},
		{2, 2, 3, {{1, 0}, {0, 0}, {0, 1}}, {EAST, SOUTH}},
		{2, 2, 3, {{1, 0}, {0, 0}, {0, 1}}, {EAST, SOUTH}},
		{2, 2, 3, {{0, 0}, {0, 1}, {1, 1}}, {NORTH, EAST}},
		{2, 2, 3, {{0, 0}, {0, 1}, {1, 1}}, {NORTH, EAST}},
		{2, 2, 3, {{1, 0}, {1, 1}, {0, 1}}, {NORTH, WEST}},
		{2, 2, 3, {{1, 0}, {1, 1}, {0, 1}}, {NORTH, WEST}},
		{2, 2, 3, {{0, 0}, {1, 0}, {1, 1}}, {WEST, SOUTH}},
		{2, 2, 3, {{0, 0}, {1, 0}, {1, 1}}, {WEST, SOUTH}}
	};

	constexpr bool Is_Straight(int piece)
	{
		return(piece >= 0 && piece < 32 && piece % 8 < 4);
	}

	// A straight one of one cell. A way ends on such a one, and only these have steps or a fallen wall: the others, two cells
	// long, are cut in two for that.
	constexpr bool Is_Single(int piece)
	{
		return(piece >= 0 && piece < 32 && piece % 8 == 3);
	}

	// Where the shore turns a corner: at a cape or in a bay.
	constexpr bool Is_Corner(int piece)
	{
		return(piece >= 32 || piece % 8 >= 6);
	}

	// The side of a straight piece on which the land lies.
	constexpr int Inland(int piece)
	{
		constexpr int SIDES_OF_LAND[4] = {NORTH, WEST, SOUTH, EAST};
		return(SIDES_OF_LAND[piece / 8]);
	}

	// The numbers in the wall sets of the pieces that take the place of a straight one of one cell. Side: where the wall goes on.
	constexpr int End_Piece(int piece, int side)
	{
		return(HalfCliff::WALL_ENDS + piece / 8 * 2 + (side == NORTH || side == WEST ? 0 : 1));
	}

	enum class Work : unsigned char { PLAIN, STEPS, BROKEN };

	constexpr int Work_Piece(int piece, Work work)
	{
		return(work == Work::STEPS ? HalfCliff::SEA_WALL_STEPS + piece / 8 : work == Work::BROKEN ? HalfCliff::SEA_WALL_BROKEN + piece / 8 : piece);
	}

	/*
	 * The piece that takes the place of another on a copy of a symmetric map (RMGSymmetry): the one whose way runs over the
	 * same cells turned. Of several such it is the one in the same place among them.
	 */
	inline int Turned_Shore(int piece, int copy)
	{
		constexpr int SUM = 100;
		constexpr RMGSymmetry::Mode MODE = RMGSymmetry::Mode::FourWay;
		auto is_alike = [](ShorePiece const & a, ShorePiece const & b, int turn) {
			bool const is_swapped = (turn & 2) != 0;
			if (a.Count != b.Count || a.Width != (is_swapped ? b.Height : b.Width) || a.Height != (is_swapped ? b.Width : b.Height)) return(false);
			RMGSymmetry::Point const corner = RMGSymmetry::Transform_Footprint({0, 0}, a.Width, a.Height, SUM, MODE, turn);
			for (int order = 0; order < 2; order++) {
				bool is_same = RMGRoads::Turned(a.Ends[0], turn) == b.Ends[order] && RMGRoads::Turned(a.Ends[1], turn) == b.Ends[1 - order];
				for (int i = 0; i < a.Count && is_same; i++) {
					RMGSymmetry::Point const at = RMGSymmetry::Transform_Cell({a.Way[i].X, a.Way[i].Y}, SUM, MODE, turn);
					Offset const other = b.Way[order == 0 ? i : a.Count - 1 - i];
					is_same = at.X - corner.X == other.X && at.Y - corner.Y == other.Y;
				}
				if (is_same) return(true);
			}
			return(false);
		};

		int place = 0;
		for (int other = 0; other < piece; other++) {
			if (is_alike(SHORES[piece], SHORES[other], 0)) place++;
		}
		std::vector<int> found;
		for (int other = 0; other < SHORE_PIECES; other++) {
			if (is_alike(SHORES[piece], SHORES[other], copy)) found.push_back(other);
		}
		return(found.empty() ? -1 : found[place % found.size()]);
	}


	// A shore piece where it lies: its number, counted from 0, and its upper corner.
	struct Shore
	{
		int Piece;
		int X;
		int Y;
	};

	// The pieces of one cell into which a straight one of two cells can be cut, in the order of its way.
	inline std::array<Shore, 2> Halves_Of(Shore const & shore)
	{
		int const family = shore.Piece / 8;
		Offset const along = Step(family % 2 == 0 ? EAST : SOUTH);
		return {Shore{family * 8 + 3, shore.X, shore.Y}, Shore{family * 8 + 3, shore.X + along.X, shore.Y + along.Y}};
	}

	// One of a row of pieces. With IsBack set the row runs over it from its last cell to its first.
	struct Link
	{
		int Of = 0;			// its place in the list of shores
		bool IsBack = false;
	};

	constexpr Offset Way_Cell(Shore const & shore, int cell)
	{
		Offset const at = SHORES[shore.Piece].Way[cell];
		return {shore.X + at.X, shore.Y + at.Y};
	}

	// Where a row leaves one of its pieces: at its end, or, for IsStart, where it comes in.
	constexpr int Side_Of_Link(Shore const & shore, Link const & link, bool is_start)
	{
		return(SHORES[shore.Piece].Ends[link.IsBack == is_start ? 1 : 0]);
	}

	/*
	 * Puts pieces of shore into rows whose ways meet from end to end. A row round a lake or an island is cut where the list
	 * begins with it.
	 */
	inline std::vector<std::vector<Link>> Rows_Of(std::vector<Shore> const & shores)
	{
		std::map<std::array<int, 3>, std::array<int, 2>> ends;
		for (int i = 0; i < (int)shores.size(); i++) {
			ShorePiece const & piece = SHORES[shores[i].Piece];
			for (int end = 0; end < 2; end++) {
				Offset const at = Way_Cell(shores[i], end == 0 ? 0 : piece.Count - 1);
				ends.emplace(std::array<int, 3>{at.Y, at.X, piece.Ends[end]}, std::array<int, 2>{i, end});
			}
		}
		// The piece behind an end of another one, as it is run over from there.
		auto beyond = [&](Link const & link, bool is_start, Link & next) {
			Shore const & shore = shores[link.Of];
			ShorePiece const & piece = SHORES[shore.Piece];
			int const side = Side_Of_Link(shore, link, is_start);
			Offset const at = Way_Cell(shore, piece.Ends[0] == side ? 0 : piece.Count - 1);
			auto const found = ends.find(std::array<int, 3>{at.Y + Step(side).Y, at.X + Step(side).X, Opposite(side)});
			if (found == ends.end()) return(false);
			next.Of = found->second[0];
			next.IsBack = (found->second[1] == 1) != is_start;
			return(true);
		};

		std::vector<std::vector<Link>> rows;
		std::vector<unsigned char> is_used(shores.size());
		for (int i = 0; i < (int)shores.size(); i++) {
			if (is_used[i] != 0) continue;
			std::vector<Link> before;
			std::vector<Link> row(1, Link{i, false});
			is_used[i] = 1;
			Link next;
			for (Link at = row[0]; beyond(at, false, next) && is_used[next.Of] == 0; at = next) {
				is_used[next.Of] = 1;
				row.push_back(next);
			}
			for (Link at = row[0]; beyond(at, true, next) && is_used[next.Of] == 0; at = next) {
				is_used[next.Of] = 1;
				before.push_back(next);
			}
			std::reverse(before.begin(), before.end());
			before.insert(before.end(), row.begin(), row.end());
			rows.push_back(before);
		}
		return(rows);
	}


	// How many coast ways a map gets, by the pieces of shore its lakes and its sea have.
	constexpr int Ways_For_Coast(int pieces)
	{
		return(pieces < 100 ? 1 : pieces < 250 ? 2 : pieces < 500 ? 3 : 4);
	}

	// A piece of a row as the choice of a place sees it.
	struct Spot
	{
		bool IsFree = false;		// nothing keeps a way off it
		bool IsStraight = false;
		bool IsCorner = false;
		bool IsTied = false;		// no way ends between the piece before and this one, for on another side of the map one lies across
		bool IsSqueezed = false;	// a cliff or a mountain stands a few cells behind it
		bool IsSettled = false;		// houses or roads lie near
	};

	// A way that could be: from one piece of a row to another, both counted in.
	struct Stretch
	{
		int Row;
		int From;
		int To;
		int Score;
	};

	constexpr int FOR_SQUEEZED = 60;
	constexpr int FOR_SETTLED = 30;
	constexpr int FOR_CORNERS = 16;
	constexpr int FOR_ROADS = 6;
	constexpr int FOR_CHANCE = 12;

	// Adds every way a row has room for. Between a mountain and the water it is worth most, then by a village.
	template<class Roll>
	void Add_Stretches(std::vector<Stretch> & stretches, int row, std::vector<Spot> const & spots, Roll && roll)
	{
		for (int from = 0; from < (int)spots.size(); from++) {
			if (!spots[from].IsFree || !spots[from].IsStraight || spots[from].IsTied) continue;
			int squeezed = 0;
			int settled = 0;
			int corners = 0;
			for (int to = from; to < (int)spots.size() && to < from + WAY_MOST && spots[to].IsFree; to++) {
				squeezed += spots[to].IsSqueezed ? 1 : 0;
				settled += spots[to].IsSettled ? 1 : 0;
				corners += spots[to].IsCorner ? 1 : 0;
				int const pieces = to - from + 1;
				if (pieces < WAY_LEAST || !spots[to].IsStraight || (to + 1 < (int)spots.size() && spots[to + 1].IsTied)) continue;
				int const score = FOR_SQUEEZED * squeezed / pieces + FOR_SETTLED * settled / pieces + std::min(FOR_CORNERS, FOR_CORNERS * 5 * corners / pieces)
					+ (pieces >= ROAD_LEAST ? FOR_ROADS : 0) + roll(0, FOR_CHANCE);
				stretches.push_back({row, from, to, score});
			}
		}
	}

	template<class Roll>
	Kind Choose_Coast_Kind(int pieces, Roll && roll)
	{
		return(pieces >= ROAD_LEAST && roll(0, 99) < 60 ? Kind::NARROW : Kind::PATH);
	}

	/*
	 * Which pieces of a wall get steps or have fallen down, by the places that can have a piece for it: about one in ten and one in
	 * fifteen, never two near to each other and none at the ends.
	 */
	template<class Roll>
	std::vector<Work> Choose_Works(std::vector<bool> const & is_place, Roll && roll)
	{
		std::vector<Work> works(is_place.size(), Work::PLAIN);
		for (int i = 2 + roll(0, 4); i < (int)is_place.size() - 2; i++) {
			if (!is_place[i]) continue;
			works[i] = roll(0, 4) < 3 ? Work::STEPS : Work::BROKEN;
			i += WORKS_APART - 1 + roll(0, 3);
		}
		return(works);
	}

	// A piece of a way as it is laid: the shore it takes the place of, how the way runs over it, and what is on it.
	struct WallPiece
	{
		Shore On;
		bool IsBack;
		Work Is;
	};

	// The pieces of a way from one end to the other, both of them pieces of one cell.
	inline std::vector<WallPiece> Pieces_Of(std::vector<Shore> const & shores, std::vector<Link> const & row, Stretch const & stretch, std::vector<Work> const & works)
	{
		std::vector<WallPiece> pieces;
		for (int i = stretch.From; i <= stretch.To; i++) {
			Shore const & shore = shores[row[i].Of];
			Work const work = works[i - stretch.From];
			if (Is_Single(shore.Piece) || !Is_Straight(shore.Piece) || (i != stretch.From && i != stretch.To && work == Work::PLAIN)) {
				pieces.push_back({shore, row[i].IsBack, work});
				continue;
			}
			std::array<Shore, 2> const halves = Halves_Of(shore);
			pieces.push_back({halves[row[i].IsBack ? 1 : 0], row[i].IsBack, work});
			pieces.push_back({halves[row[i].IsBack ? 0 : 1], row[i].IsBack, Work::PLAIN});
		}
		return(pieces);
	}

	// Does ground newly opened make the shortest way between two starts shorter by more than a fifth?
	constexpr bool Is_Shortcut(int before, int after)
	{
		return(before > 0 && after * 5 < before * 4);
	}


	// ---- Walls that hold a half cliff ----

	constexpr int WALL_LEAST = 5;		// cells of a cliff's rim by which a road has to run
	constexpr int WALL_GAP = 2;		// a wall goes on where it runs by again after so many
	constexpr int FOOT_ROADS = 3;		// roads a map gets for the sake of a wall
	constexpr int FOOT_LEAST = 8;		// and how long they are
	constexpr int FOOT_MOST = 30;
	constexpr int FOOT_RIM = 20;		// cells of a rim such a road follows, at most
	constexpr int FOOT_SHIFT = 4;		// from one part of a rim that is tried to the next

	// The side to which a straight piece of the half cliff set falls, by its number counted from 0. NO_SIDE for the corners.
	constexpr int Edge_Of(int piece)
	{
		return(piece >= 4 && piece < 8 ? SOUTH : piece >= 14 && piece < 18 ? EAST : piece >= 22 && piece < 26 ? NORTH : piece >= 34 && piece < 38 ? WEST : RMGRoads::NO_SIDE);
	}

	// The straight piece one cell long that falls to this side. The others on a straight edge are two long.
	constexpr int Single_Of(int edge)
	{
		constexpr int SINGLES[RMGRoads::SIDES] = {25, 17, 7, 37};
		return(SINGLES[edge]);
	}

	// The end of a wall on such an edge. Side: where the wall goes on.
	constexpr int Wall_End(int edge, int side)
	{
		constexpr int ENDS[RMGRoads::SIDES] = {4, 2, 0, 6};
		return(HalfCliff::WALL_ENDS + ENDS[edge] + (side == NORTH || side == WEST ? 0 : 1));
	}

	// The wall with a stair and the one that has fallen, on the two edges whose face is in sight; NO_PIECE on the others.
	constexpr int Wall_Work(int edge, Work work)
	{
		if (work == Work::PLAIN || (edge != SOUTH && edge != EAST)) return(RMGRoads::NO_PIECE);
		return(48 + (work == Work::BROKEN ? 2 : 0) + (edge == EAST ? 1 : 0));
	}

	/*
	 * Is this cell of a piece on the rim, as high as the ground behind it? The others are rock at the foot. Only for the pieces a
	 * half plateau of the generator is made of.
	 */
	constexpr bool Is_Rim(int piece, int cell)
	{
		if (piece >= 11 && piece < 14) return(false);
		if (piece >= 4 && piece < 7) return(cell < 2);
		if (piece >= 14 && piece < 17) return(cell % 2 == 0);
		return(cell == 0 || (piece >= 22 && piece < 25) || (piece >= 34 && piece < 37));
	}

	// A cell of the rim, one after the other round a plateau.
	struct RimSpot
	{
		int Edge;			// the side to which the cliff falls here, NO_SIDE at a corner
		bool IsNear;		// a road runs by
	};

	struct Arc
	{
		int From;
		int To;
	};

	// The parts of a rim that get a wall, both ends counted in. They begin and end on a straight edge.
	inline std::vector<Arc> Arcs_Of(std::vector<RimSpot> const & rim)
	{
		std::vector<Arc> arcs;
		int const count = (int)rim.size();
		for (int i = 0; i < count; i++) {
			if (!rim[i].IsNear) continue;
			int by_road = 0;
			int last = i;
			for (int k = i; k < count && k - last <= WALL_GAP + 1; k++) {
				if (rim[k].IsNear) {
					by_road++;
					last = k;
				}
			}
			Arc arc = {i, last};
			while (arc.From < arc.To && rim[arc.From].Edge == RMGRoads::NO_SIDE) arc.From++;
			while (arc.To > arc.From && rim[arc.To].Edge == RMGRoads::NO_SIDE) arc.To--;
			if (by_road >= WALL_LEAST && arc.To - arc.From + 1 >= WALL_LEAST) arcs.push_back(arc);
			i = last;
		}
		return(arcs);
	}

	// How many cells of a rim the walls hold.
	inline int Cells_Held(std::vector<RimSpot> const & rim)
	{
		int cells = 0;
		for (Arc const & arc : Arcs_Of(rim)) cells += arc.To - arc.From + 1;
		return(cells);
	}

	// How many cells of this part of a rim have their face in sight.
	inline int Faces_In(std::vector<RimSpot> const & rim, Arc const & arc)
	{
		return((int)std::count_if(rim.begin() + arc.From, rim.begin() + arc.To + 1, [](RimSpot const & spot) { return(spot.Edge == SOUTH || spot.Edge == EAST); }));
	}

	// The parts of a rim a road can be laid along, each as long as it may be. None of a rim that is too short.
	inline std::vector<Arc> Parts_Of(std::vector<RimSpot> const & rim)
	{
		std::vector<Arc> parts;
		int const length = std::min((int)rim.size(), FOOT_RIM);
		int const last = (int)rim.size() - length;
		for (int from = 0; length >= FOOT_LEAST && from < last + FOOT_SHIFT; from += FOOT_SHIFT) {
			int const at = std::min(from, last);
			parts.push_back({at, at + length - 1});
		}
		return(parts);
	}
}
