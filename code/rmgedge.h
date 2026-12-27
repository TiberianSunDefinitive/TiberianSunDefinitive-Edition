/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "mapbounds.h"
#include "rmgmountain.h"

#include <algorithm>
#include <vector>

// Rules of the random map generator for the land beyond the edge of the playable area: how much of it a map has, what
// of it can be seen, where ranges, massifs and giants stand round the playable area, and how thick the woods are.
//
// Whole numbers only; every choice comes from the caller's roll(min, max), which takes both ends in, so a seed gives
// the same map on every machine.

namespace RMGEdge
{
	using MapBounds::CellArea;
	using RMGMountain::BOX;
	using RMGMountain::Box;
	using RMGMountain::Range;
	using RMGMountain::Sides;
	using RMGMountain::Table;

	// The land round the playable area, in cells of the map file's Size. The view reaches less far (MapBounds::SCENERY_REACH).
	struct Margins
	{
		int Side = 9;
		int Top = 16;
		int Bottom = 12;

		constexpr int Sum(void) const { return(2 * Side + Top + Bottom); }
	};

	// What every random map had before.
	constexpr Margins LEAST = {2, 5, 7};

	// The margins of a map with land beyond its edge. One that would outgrow the largest width and height together gets less.
	constexpr Margins Margins_For(int width, int height, int most)
	{
		Margins margins;
		while (width + height + margins.Sum() > most && margins.Sum() > LEAST.Sum()) {
			margins.Side = std::max(margins.Side - 1, LEAST.Side);
			margins.Top = std::max(margins.Top - 1, LEAST.Top);
			margins.Bottom = std::max(margins.Bottom - 1, LEAST.Bottom);
		}
		return(margins);
	}


	// How far a cell lies beyond the playable area as the view shows it: columns past its left or right side, rows above or
	// below it, 0 where it does not lie past that side. High ground is drawn up the screen, so the rows go by the height.
	struct Past
	{
		int Columns = 0;
		int Above = 0;
		int Below = 0;

		constexpr bool Is_Outside(void) const { return(Columns > 0 || Above > 0 || Below > 0); }
	};

	constexpr Past Past_Of(CellArea const & area, int x, int y, int height)
	{
		int const column = x - y;
		int const row = x + y - height;
		Past past;
		past.Columns = std::max({area.FirstColumn - column, column - area.LastColumn, 0});
		past.Above = std::max(area.FirstRow - row, 0);
		past.Below = std::max(row - area.LastRow, 0);
		return(past);
	}

	constexpr int COLUMN = MapBounds::TILE_W / 2;	// pixels at 1x from one column to the next,
	constexpr int ROW = MapBounds::TILE_H / 2;		// and from one row to the next

	// Can something that rises so many pixels above its cell be seen there, with the view as far out as it goes and the haze behind it?
	// `top_reach` is the map's own upper scenery reach (MapBounds::Scenery_Reach_For_Margin on SIDE_TOP), defaulting to legacy 312 px.
	constexpr bool Is_Seen(Past const & past, int rise, int top_reach = MapBounds::SCENERY_TOP_LEGACY_REACH)
	{
		return((past.Columns - 2) * COLUMN < MapBounds::SCENERY_REACH[MapBounds::SIDE_LEFT] + MapBounds::SCENERY_FADE
			&& past.Above * ROW < top_reach + MapBounds::SCENERY_FADE
			&& (past.Below - 1) * ROW - rise < MapBounds::SCENERY_REACH[MapBounds::SIDE_BOTTOM] + MapBounds::SCENERY_FADE);
	}

	// How many pixels something may rise above the middle of its cell. Below the playable area it must not cover any of that.
	constexpr int ANY_RISE = 1000;

	constexpr int Highest(Past const & past)
	{
		return(past.Below > 0 && past.Columns == 0 ? (past.Below - 1) * ROW : ANY_RISE);
	}


	// Does all of a box lie beyond the edge? The cells may rise above the level it stands on.
	template<class Rise>
	constexpr bool Is_Outside(CellArea const & area, Box const & box, int level, Rise && rise)
	{
		for (int y = 0; y < box.Height; y++) {
			for (int x = 0; x < box.Width; x++) {
				if (!Past_Of(area, box.X + x, box.Y + y, level + rise(x, y)).Is_Outside()) return(false);
			}
		}
		return(true);
	}

	constexpr bool Is_Outside(CellArea const & area, Box const & box, int level)
	{
		return(Is_Outside(area, box, level, [](int, int) { return(0); }));
	}


	/*
	 * Sets a box beyond the top, the left or the right side. `along` is where it begins there: the column of its left corner
	 * at the top, the row of its upper corner at the sides. So many rows or columns stay free between the edge and the
	 * corner next to it, one more where the cells want it so.
	 */
	constexpr Box Set_Box(CellArea const & area, int side, int along, int room, int width, int height, int level)
	{
		int sum = along;
		int column = 0;
		switch (side) {
			case MapBounds::SIDE_TOP:
				column = along + height - 1;
				sum = area.FirstRow - 1 + level - room - (width - 1) - (height - 1);
				sum -= (sum ^ column) & 1;
				break;
			case MapBounds::SIDE_LEFT:
				column = area.FirstColumn - 1 - room - (width - 1);
				column -= (sum ^ column) & 1;
				break;
			default:
				column = area.LastColumn + 1 + room + (height - 1);
				column += (sum ^ column) & 1;
				break;
		}
		Box box;
		box.X = (sum + column) / 2;
		box.Y = (sum - column) / 2;
		box.Width = width;
		box.Height = height;
		return(box);
	}

	// Sets a box before the upper left or the upper right corner of the playable area, with a flat side to it.
	constexpr Box Set_Corner(CellArea const & area, int side, int width, int height, int level, int shift)
	{
		int const row = area.FirstRow + level;
		Box box;
		box.Width = width;
		box.Height = height;
		if (side == MapBounds::SIDE_LEFT) {
			box.X = (row + area.FirstColumn + 1) / 2 - width;
			box.Y = (row - area.FirstColumn) / 2 - height / 2 + shift;
		} else {
			box.X = (row + area.LastColumn) / 2 - width / 2 + shift;
			box.Y = (row - area.LastColumn + 1) / 2 - height;
		}
		return(box);
	}

	// Where a box ends along a side: the column of its right corner at the top, the row of its lower corner at the sides.
	constexpr int End_Of(int side, Box const & box)
	{
		int const right = box.X + box.Width - 1;
		return(side == MapBounds::SIDE_TOP ? right - box.Y : right + box.Y + box.Height - 1);
	}


	// The two headings a range takes in turn along a side, to the right at the top and down the others: one brings it
	// nearer to the playable area, the other leads away from it.
	struct Way
	{
		Sides In;
		Sides Out;
	};

	constexpr Way Way_Along(int side)
	{
		switch (side) {
			case MapBounds::SIDE_TOP:	return(Way{RMGMountain::EAST, RMGMountain::NORTH});
			case MapBounds::SIDE_LEFT:	return(Way{RMGMountain::EAST, RMGMountain::SOUTH});
			default:					return(Way{RMGMountain::SOUTH, RMGMountain::EAST});
		}
	}

	constexpr int LANES = 3;		// Ranges run up to so many lanes from the edge, BOX rows or columns apart.

	/*
	 * Draws a range along a side from its first box on. A range too short to be one comes back empty.
	 */
	template<class Fits, class Roll>
	Range Draw_Rim_Range(Table const & table, int side, Box const & first, int lane, int wanted, Fits && fits, Roll && roll)
	{
		auto is_known = [&](Sides joints) {
			return(RMGMountain::Side_Count(joints) == 1 ? RMGMountain::Has(table, RMGMountain::Bit(RMGMountain::Kind::END), joints, 0)
				: RMGMountain::Has(table, RMGMountain::Bit(RMGMountain::Kind::RANGE) | RMGMountain::Bit(RMGMountain::Kind::CORNER), joints, 0));
		};

		Way const way = Way_Along(side);
		Range range(1, first);
		for (bool is_longer = true; is_longer && (int)range.size() < wanted; ) {
			bool const wants_in = lane >= LANES - 1 || (lane > 0 && (int)roll(0, 99) < 65);
			is_longer = false;
			for (int tries = 0; tries < 2 && !is_longer; tries++) {
				bool const is_in = wants_in == (tries == 0);
				Sides const heading = is_in ? way.In : way.Out;
				int const next_lane = lane + (is_in ? -1 : 1);
				Sides const joints = range.back().Joints | heading;
				if (next_lane < 0 || next_lane >= LANES || !is_known(joints) || !is_known(RMGMountain::Opposite(heading))) continue;

				Box next;
				next.X = range.back().X + RMGMountain::Step_X(heading) * BOX;
				next.Y = range.back().Y + RMGMountain::Step_Y(heading) * BOX;
				next.Joints = RMGMountain::Opposite(heading);
				if (!fits(next)) continue;
				range.back().Joints = joints;
				range.push_back(next);
				lane = next_lane;
				is_longer = true;
			}
		}
		if (range.size() < 2) range.clear();
		return(range);
	}

	// Lets another range branch off towards the edge, where the table has the blocks and there is room.
	template<class Fits, class Roll>
	void Add_Rim_Spur(Table const & table, Range & range, Fits && fits, Roll && roll)
	{
		std::vector<Box> places;
		for (Box const & box : range) {
			for (Sides side = RMGMountain::WEST; side <= RMGMountain::SOUTH; side <<= 1) {
				if (!RMGMountain::Is_Straight(box.Joints) || (box.Joints & side) != 0
					|| !RMGMountain::Has(table, RMGMountain::Bit(RMGMountain::Kind::SPUR), box.Joints | side, 0)
					|| !RMGMountain::Has(table, RMGMountain::Bit(RMGMountain::Kind::END), RMGMountain::Opposite(side), 0)) {
					continue;
				}
				Box branch;
				branch.X = box.X + RMGMountain::Step_X(side) * BOX;
				branch.Y = box.Y + RMGMountain::Step_Y(side) * BOX;
				branch.Joints = RMGMountain::Opposite(side);
				bool const is_apart = std::all_of(range.begin(), range.end(), [&](Box const & other) {
					int const far_x = std::abs(other.X - branch.X);
					int const far_y = std::abs(other.Y - branch.Y);
					return((other.X == box.X && other.Y == box.Y) || std::max(far_x, far_y) > BOX || (far_x == BOX && far_y == BOX));
				});
				if (is_apart && fits(branch)) places.push_back(branch);
			}
		}
		if (places.empty()) return;
		Box const branch = places[(int)roll(0, (int)places.size() - 1)];
		range[RMGMountain::Neighbour(range, branch, branch.Joints)].Joints |= RMGMountain::Opposite(branch.Joints);
		range.push_back(branch);
	}


	// A block that can stand alone beyond the edge.
	struct Stand
	{
		int Line = -1;			// its line in the table
		int Width = 0;
		int Height = 0;
		int Weight = 0;
	};

	// Picks one by the weights, not the last one again if there is another. -1 without any.
	template<class Roll>
	int Pick_Stand(std::vector<Stand> const & stands, int last, Roll && roll)
	{
		int total = 0;
		for (Stand const & stand : stands) total += stand.Line != last ? stand.Weight : 0;
		if (total <= 0) return(stands.empty() ? -1 : 0);
		int pick = (int)roll(0, total - 1);
		for (int n = 0; n < (int)stands.size(); n++) {
			if (stands[n].Line == last) continue;
			pick -= stands[n].Weight;
			if (pick < 0) return(n);
		}
		return(-1);
	}

	constexpr int MOST_GIANTS = 4;		// different ones on a map, since each has a large picture
	constexpr int GIANTS = 24;			// Of a hundred things in a row so many are giants,
	constexpr int MASSIFS = 24;			// and so many massifs; the others are ranges.
	constexpr int GLADES = 30;			// After so many of a hundred the woods get room.

	/*
	 * Plans what stands beyond the upper corners, the top and the two sides: a list of ranges, and of blocks that stand
	 * alone, each a range of one box without joints whose block is chosen already. The bottom has none, for they would
	 * cover the ground before them.
	 *
	 * ground(box, plan) tells the level of the free ground a box would have, -1 where it cannot stand: on water, on
	 * uneven ground, inside the playable area or on what is planned already.
	 */
	template<class Ground, class Roll>
	std::vector<Range> Plan_Mountains(Table const & table, std::vector<Stand> const & giants, std::vector<Stand> const & massifs, CellArea const & area, int level, Ground && ground, Roll && roll)
	{
		std::vector<Range> plan;
		int last = -1;
		auto set_alone = [&](Box box, Stand const & stand) {
			box.Block = stand.Line;
			last = stand.Line;
			plan.push_back(Range(1, box));
		};

		for (int const side : {MapBounds::SIDE_LEFT, MapBounds::SIDE_RIGHT}) {
			std::vector<Stand> const & stands = !giants.empty() && (int)roll(0, 99) < 70 ? giants : massifs;
			int const n = Pick_Stand(stands, last, roll);
			bool is_set = n < 0;
			for (int tries = 0; tries < 6 && !is_set; tries++) {
				Box const box = Set_Corner(area, side, stands[n].Width, stands[n].Height, level, (int)roll(-3, 3));
				int const found = ground(box, plan);
				if (found == level) {
					set_alone(box, stands[n]);
					is_set = true;
				} else if (found >= 0) {
					level = found;
				}
			}
		}

		for (int const side : {MapBounds::SIDE_TOP, MapBounds::SIDE_LEFT, MapBounds::SIDE_RIGHT}) {
			bool const is_top = side == MapBounds::SIDE_TOP;

			// High ground begins further down on the map, so the level has to be known first.
			auto place = [&](int along, int room, int width, int height, Box & box) {
				for (int tries = 0; tries < 3; tries++) {
					box = Set_Box(area, side, along, room, width, height, level);
					int const found = ground(box, plan);
					if (found < 0) return(false);
					if (found == level) return(true);
					level = found;
				}
				return(false);
			};
			// What comes next may stand somewhat further back in the row, since a box is widest in its middle.
			auto place_near = [&](int along, int room, int width, int height, Box & box) {
				for (int shift = -BOX; shift <= 2; shift += 2) {
					if (place(along + shift, room, width, height, box)) return(true);
				}
				return(false);
			};
			auto add_alone = [&](std::vector<Stand> const & stands, int along) {
				int const n = Pick_Stand(stands, last, roll);
				Box box;
				if (n < 0 || !place_near(along, (int)roll(0, 2), stands[n].Width, stands[n].Height, box)) return(false);
				set_alone(box, stands[n]);
				return(true);
			};
			auto add_range = [&](int along) {
				int const lane = (int)roll(0, 1);
				int const wanted = (int)roll(2, 6);
				Box first;
				if (!place_near(along, (int)roll(0, 2) + lane * BOX, BOX, BOX, first)) return(false);
				auto fits = [&](Box const & box) { return(ground(box, plan) == level); };
				Range range = Draw_Rim_Range(table, side, first, lane, wanted, fits, roll);
				if (range.empty()) return(false);
				if ((int)roll(0, 99) < 40) Add_Rim_Spur(table, range, fits, roll);
				plan.push_back(range);
				return(true);
			};

			int const end = is_top ? area.LastColumn : area.LastRow + level;
			for (int at = is_top ? area.FirstColumn : area.FirstRow + level; at < end; ) {
				int const draw = (int)roll(0, 99);
				bool const is_added = draw < GIANTS ? add_alone(giants, at) || add_range(at) || add_alone(massifs, at)
					: draw < GIANTS + MASSIFS ? add_alone(massifs, at) || add_range(at)
					: add_range(at) || add_alone(massifs, at);
				if (!is_added) {
					at += 4;
					continue;
				}
				int next = at + 1;
				for (Box const & box : plan.back()) next = std::max(next, End_Of(side, box) + 1);
				at = next + ((int)roll(0, 99) < GLADES ? (int)roll(4, 14) : 0);
			}
		}
		return(plan);
	}


	// How thick the woods beyond the edge are: the chance in percent that a cell gets a tree, by a slow noise from -100 to 100.
	// The first rows and columns are the thickest and have no glades, so that the edge shows.
	constexpr int WOOD_FROM = -55;			// below that lies a glade
	constexpr int GLADE_TREES = 14;
	constexpr int TREE_RISE = 48;			// The tallest tree rises so many pixels above the middle of its cell.

	constexpr int Tree_Chance(Past const & past, int noise)
	{
		if (Highest(past) < TREE_RISE) return(0);
		bool const is_rim = std::max(past.Columns, past.Above) <= 3 && past.Below <= 7;
		if (noise < WOOD_FROM && !is_rim) return(GLADE_TREES);
		return(std::clamp(42 + (noise - WOOD_FROM) / 8 + (is_rim ? 12 : 0), 0, 70));
	}

	// The floor of the woods begins one to three rows or columns beyond the edge, by a quicker noise, or it would end in a straight line.
	constexpr bool Has_Floor(Past const & past, int noise)
	{
		return(std::max({past.Columns, past.Above, past.Below}) > (noise < -25 ? 0 : noise < 25 ? 1 : 2));
	}

	// How many plants grow between the trees: half as many again as inside.
	constexpr int CELLS_FOR_PLANT = 13;
	constexpr int MOST_PLANTS = 500;

	constexpr int Plant_Limit(int cells)
	{
		return(std::clamp(cells / CELLS_FOR_PLANT, 0, MOST_PLANTS));
	}

	// How many smaller rocks lie there, and how many groups of rocks stand in the sea.
	constexpr int Rock_Count(int cells) { return(std::clamp(cells / 160, 0, 40)); }
	constexpr int Stack_Count(int cells) { return(std::clamp(cells / 140, 0, 12)); }

	// How many levels the picture of such a rock may rise above one of its cells: least at its foot, most in its middle.
	constexpr int Rock_Rise(int width, int height, int x, int y)
	{
		int const inside = std::min({x, y, width - 1 - x, height - 1 - y});
		int const deepest = (std::min(width, height) - 1) / 2;
		return((std::max(width, height) + 2) * (inside + 1) / (deepest + 1));
	}
}
