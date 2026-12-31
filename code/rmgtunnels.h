/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgroads.h"
#include "tunnelset.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

// Rules of the random map generator for road tunnels: how a mouth lies in a cliff, which two mouths face each other through
// a hill, how the lanes run between them, and which tunnel is worth its place.
//
// Whole numbers only, and every choice comes from the caller's roll(min, max), as in rmgundergrowth.h.

namespace RMGTunnels
{
	using RMGRoads::EAST;
	using RMGRoads::Is_Along_X;
	using RMGRoads::Kind;
	using RMGRoads::NORTH;
	using RMGRoads::Offset;
	using RMGRoads::SIDES;
	using RMGRoads::SOUTH;
	using RMGRoads::Size;
	using RMGRoads::WEST;

	using TunnelSet::Shape;

	using TunnelSet::OUTSIDE;

	constexpr int FAR_ROAD = 48;		// second search when the near roads are absent or cut off
	constexpr int FAR_LENGTH = 68;

	constexpr int CLEAR = 2;		// rows of free level ground before a mouth
	constexpr int LEVELS = 4;		// a full cliff

	constexpr int LENGTH_LEAST = 6;		// steps from the one mouth to the other
	constexpr int LENGTH_MOST = 64;
	constexpr int ACROSS_MOST = 16;		// so far may the mouths lie beside each other
	constexpr int STRAIGHT = 3;		// steps straight on behind each mouth
	constexpr int WAY_SAVED = 15;		// cells a tunnel saves at least
	constexpr int FROM_START = 18;		// cells from a mouth to the nearest start
	constexpr int APART = 24;		// and to the mouth of another tunnel
	constexpr int APART_ALIKE = 70;	// or of one of the same kind
	constexpr int SHARE_CHANGE = 25;	// the part, as one in so many, of the map that may become nearer to one player

	/*
	 * A place for a mouth. Side is where it opens to, X, Y the upper corner of the rim it takes: as many cells in a row as the
	 * mouth is wide. Those are the same on every side of a symmetric map, turned as the rest of it.
	 */
	struct Spot
	{
		int Side = WEST;
		int X = 0;
		int Y = 0;

		bool operator==(Spot const & other) const { return(Side == other.Side && X == other.X && Y == other.Y); }
	};

	constexpr Size Rim(Shape const & shape, int side)
	{
		return(Is_Along_X(side) ? Size{1, shape.Wide()} : Size{shape.Wide(), 1});
	}

	// A cell of a mouth from its corner, by row and place along the cliff as in TunnelSet::Shape.
	constexpr Offset Cell_Of(int side, int out, int along)
	{
		switch (side) {
		case WEST: return {-out, along};
		case EAST: return {out, along};
		case NORTH: return {along, -out};
		default: return {along, out};
		}
	}

	// Where a lane goes underground, and the cell before the mouth that leads to it.
	constexpr int Floor_Of(int side)
	{
		constexpr int FLOORS[SIDES] = {TunnelSet::OPEN_NORTH, TunnelSet::OPEN_EAST, TunnelSet::OPEN_SOUTH, TunnelSet::OPEN_WEST};
		return(FLOORS[side]);
	}

	constexpr Offset Way_In(int side, int lane)
	{
		return(Cell_Of(side, Shape::Row_In(Floor_Of(side)), 1 + lane));
	}

	constexpr Offset Approach(int side, int lane)
	{
		return(Cell_Of(side, OUTSIDE, 1 + lane));
	}

	// The tile of a mouth: where its first cell lies and how large it is, with the cells that the mouth does not cover.
	struct Block
	{
		Offset At;
		Size Is;
	};

	constexpr Block Block_Of(Shape const & shape, int side)
	{
		bool const is_in = Shape::Is_Open_To_View(Floor_Of(side));
		int const rows = is_in ? 3 : 2;
		return {Cell_Of(side, is_in ? -1 : 1, 0), Is_Along_X(side) ? Size{rows, shape.Wide()} : Size{shape.Wide(), rows}};
	}

	// Which row and which place along the cliff a cell of the tile is.
	struct Place
	{
		int Row;
		int Along;
	};

	constexpr Place Place_Of(Shape const & shape, int side, int sub)
	{
		Block const block = Block_Of(shape, side);
		int const x = block.At.X + sub % block.Is.Width;
		int const y = block.At.Y + sub / block.Is.Width;
		switch (side) {
		case WEST: return {-x, y};
		case EAST: return {x, y};
		case NORTH: return {-y, x};
		default: return {y, x};
		}
	}


	// ---- The way through the hill ----

	// Length counts the steps from the way in of the first mouth to that of the other, Across how far that lies to the side.
	struct Way
	{
		int Length = 0;
		int Across = 0;
		bool IsCorner = false;
	};

	// Do these mouths face away from each other, so that a tunnel can join them? The first opens to the west or the north.
	constexpr bool Match(Spot const & first, Spot const & last, Way & way)
	{
		bool const is_x = first.Side == WEST;
		if (!(is_x && last.Side == EAST) && !(first.Side == NORTH && last.Side == SOUTH)) return(false);
		way.Length = is_x ? last.X - first.X : last.Y - first.Y;
		way.Across = is_x ? last.Y - first.Y : last.X - first.X;
		int const across = way.Across < 0 ? -way.Across : way.Across;
		return(way.Length >= LENGTH_LEAST && way.Length <= LENGTH_MOST && across <= ACROSS_MOST && across <= way.Length - 2 * STRAIGHT);
	}

	// How far a lane lies to the side after so many steps. The steps across a corner are in the middle.
	constexpr int Across_At(Way const & way, int step)
	{
		int const across = way.Across < 0 ? -way.Across : way.Across;
		int const before = (way.Length - across) / 2;
		int const cells = step <= before ? 0 : step - before >= across ? across : step - before;
		return(way.Across < 0 ? -cells : cells);
	}

	/*
	 * A tunnel can also come out round a corner of the hill, on the side next to the one where it goes in. The first of its
	 * mouths opens to the west or the east. A lane goes straight in, then across the corner, and straight out.
	 */
	constexpr int Lane_Round(Shape const & shape, Spot const & first, Spot const & last, int lane)
	{
		// The lane next to the corner stays next to it.
		return((first.Side == WEST) == (last.Side == NORTH) ? lane : shape.Lanes - 1 - lane);
	}

	constexpr Offset Round_Corner(Shape const & shape, Spot const & first, Spot const & last, int lane)
	{
		Offset const in = Way_In(first.Side, lane);
		Offset const out = Way_In(last.Side, Lane_Round(shape, first, last, lane));
		int const x = last.X + out.X - first.X - in.X;
		int const y = last.Y + out.Y - first.Y - in.Y;
		return {first.Side == WEST ? x : -x, last.Side == SOUTH ? y : -y};
	}

	// The same from rim to rim. This is alike on every copy of a map, which the ways in are not: those of two sides lie before
	// the cliff, those of the others behind it.
	constexpr Offset Round_Rims(Shape const & shape, Spot const & first, Spot const & last, int lane)
	{
		Offset const corner = Round_Corner(shape, first, last, lane);
		return {corner.X - Shape::Row_In(Floor_Of(first.Side)), corner.Y - Shape::Row_In(Floor_Of(last.Side))};
	}

	constexpr int Steps_Across(Offset const & rims)
	{
		return((rims.X < rims.Y ? rims.X : rims.Y) - STRAIGHT - 1);
	}

	constexpr bool Match_Corner(Shape const & shape, Spot const & first, Spot const & last, Way & way)
	{
		if (!Is_Along_X(first.Side) || Is_Along_X(last.Side)) return(false);
		way = Way();
		way.IsCorner = true;
		for (int lane = 0; lane < shape.Lanes; lane++) {
			Offset const rims = Round_Rims(shape, first, last, lane);
			if (Steps_Across(rims) < 1) return(false);
			int const length = rims.X + rims.Y - Steps_Across(rims);
			way.Length = length > way.Length ? length : way.Length;
		}
		return(way.Length >= LENGTH_LEAST && way.Length <= LENGTH_MOST);
	}

	inline std::vector<int> Steps_Round(Shape const & shape, Spot const & first, Spot const & last, int lane, bool is_back)
	{
		Offset const corner = Round_Corner(shape, first, last, lane);
		int const in = first.Side == WEST ? 2 : 6;
		int const out = last.Side == SOUTH ? 4 : 0;
		int const between = in == 6 && out == 0 ? 7 : (in + out) / 2;
		int const across = Steps_Across(Round_Rims(shape, first, last, lane));
		std::vector<int> steps;
		steps.insert(steps.end(), corner.X - across, in);
		steps.insert(steps.end(), across, between);
		steps.insert(steps.end(), corner.Y - across, out);
		if (is_back) {
			std::reverse(steps.begin(), steps.end());
			for (int & step : steps) step = (step + 4) % 8;
		}
		return(steps);
	}

	// The facings of the steps of a lane, as the numbers of FacingType: there, or back over the same cells.
	inline std::vector<int> Steps_Of(int side, Way const & way, bool is_back)
	{
		bool const is_x = Is_Along_X(side);
		std::vector<int> steps;
		for (int i = 0; i < way.Length; i++) {
			int const step = is_back ? way.Length - 1 - i : i;
			int const turn = Across_At(way, step + 1) - Across_At(way, step);
			// East is 2 and south 4; the next facing goes to the south, or to the west.
			int const facing = is_x ? 2 + turn : 4 - turn;
			steps.push_back(is_back ? (facing + 4) % 8 : facing);
		}
		return(steps);
	}


	// ---- Which tunnel ----

	constexpr int Tunnels_For_Map(int width, int height)
	{
		return(width * height < 11000 ? 1 : 2);
	}

	/*
	 * Distances as in rmgtravel.h, 5 for a cell; -1 where there was no way. A tunnel of one lane never is the only way: when
	 * units meet in its mouth, the others can still drive round the hill.
	 */
	constexpr bool Is_Worth(Shape const & shape, int before, int through, int saved = WAY_SAVED)
	{
		return(before < 0 ? shape.Lanes > 1 : before - through >= 5 * saved);
	}

	// What a tunnel has to save, in cells, on a map where no place saves WAY_SAVED: enough that units still prefer it.
	constexpr int LEAST_SAVED = 6;

	// Does the way from one start to another stay as long as it was, or get shorter by no more than a third?
	constexpr bool Is_Fair_Way(int before, int now)
	{
		return(before < 0 ? now < 0 : now >= 0 && now <= before && now * 3 >= before * 2);
	}

	// Does every player keep the part of the map that lies nearest to them, or nearly?
	inline bool Are_Fair_Shares(std::vector<int> const & before, std::vector<int> const & now)
	{
		std::int64_t old_all = 0;
		std::int64_t new_all = 0;
		for (size_t i = 0; i < before.size(); i++) {
			old_all += before[i];
			new_all += now[i];
		}
		for (size_t i = 0; i < before.size(); i++) {
			if (std::abs(now[i] * old_all - before[i] * new_all) * SHARE_CHANGE > old_all * new_all) return(false);
		}
		return(true);
	}

	/*
	 * The road that leads to a mouth is as wide as its lanes: one of two lanes to a mouth built of concrete, one of a single
	 * lane or a footpath to one hewn into raw rock. Which of the kinds comes first is left to chance, the next is the other.
	 */
	constexpr Kind Road_To(bool is_rock, bool is_path)
	{
		return(!is_rock ? Kind::WIDE : is_path ? Kind::PATH : Kind::NARROW);
	}

	template<class Roll>
	bool Is_Rock_First(int count, bool is_last_rock, Roll && roll)
	{
		int const chance = roll(0, 99);
		return(count == 0 ? chance < 50 : !is_last_rock);
	}
}
