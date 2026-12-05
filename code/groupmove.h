/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "vector3.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

/*
 * Where each unit of a group ordered to move on open ground is sent (DisplayClass::Active_Click,
 * the move preview in moveprev.h). Runs only on the machine of the player who clicks: the cells
 * travel as ordinary order events, one per unit, so the floating point of the stock spread never
 * reaches another machine. Nothing here reads or writes game state; the map is read through a
 * World object:
 *
 *	bool In_Radar(CellXY) const;			// Map.In_Local_Radar(cell, true)
 *	bool Under_Bridge(CellXY) const;
 *	int Height(CellXY) const;				// the cell's ground level
 *	int Zone(int mover, CellXY, bool under_bridge) const;
 *	bool Can_Stop(int mover, CellXY, int height) const;	// Can_Enter_Cell gives < MOVE_FRIENDLY_DESTROYABLE or MOVE_TEMP
 *
 * Movers come sorted as Active_Click sorts them: the anchor (the unit nearest the group's centre)
 * first, the rest by their distance from it.
 */
namespace GroupMove
{

struct CellXY
{
	int X = 0;
	int Y = 0;
};

inline bool operator==(CellXY const & a, CellXY const & b) { return a.X == b.X && a.Y == b.Y; }
inline bool operator!=(CellXY const & a, CellXY const & b) { return !(a == b); }

struct Mover
{
	CellXY Position;	// The cell it stands in.
	CellXY Heading;		// The cell of its next step, or its own cell when idle (FootClass::Destination_Coord).
};

/*
 * One order, in the order they are given. Anchor: the first, to the clicked cell. Follower: a unit
 * standing in the cell of the unit ordered just before it, sent to the same cell without a search.
 * Every other order also sets the unit's waypoint offset (target less the clicked cell). Fallback:
 * no free cell was found and the target is the clicked cell or a cell another unit already took.
 */
struct Assignment
{
	int Mover = 0;
	CellXY Target;
	bool Anchor = false;
	bool Follower = false;
	bool Fallback = false;
};

constexpr int STOCK_STEPS = 6;			// Cells the stock spread walks out from the click.
constexpr int HEIGHT_REACH = 2;			// Levels a target may differ from the clicked cell's.
constexpr int FORMATION_SEARCH = 3;		// Rings searched round a formation spot that is not free.

// The rules both spreads share: the cell is seen, in the clicked cell's zone and near its height.
template<class World>
bool Height_Fits(World const & world, CellXY c, int height, int bridge_levels)
{
	int const level = world.Height(c) + (world.Under_Bridge(c) ? bridge_levels : 0);
	return std::abs(height - level) <= HEIGHT_REACH;
}


inline bool Taken(std::vector<CellXY> const & taken, CellXY c)
{
	return std::find(taken.begin(), taken.end(), c) != taken.end();
}


/*
 * The stock search for one unit: from the clicked cell, step toward the side of the anchor the
 * unit is on, at most STOCK_STEPS cells, and take the first free cell of the same zone near the
 * clicked cell's height. A transcription of the loop Active_Click ran before this module (the
 * cell flag it marked taken cells with is the taken list here, and its stray path finder call,
 * whose result was dropped, is gone).
 */
template<class World>
CellXY Stock_Search(World const & world, int index, Mover const & mover, CellXY clicked, CellXY anchor_cell,
	std::vector<CellXY> const & taken, int bridge_levels, bool & fallback)
{
	int const height = world.Height(clicked) + bridge_levels * (world.Under_Bridge(clicked) ? 1 : 0);

	Vector3 pos(clicked.X + 0.5, clicked.Y + 0.5, 0);
	Vector3 dir(float(mover.Heading.X - anchor_cell.X), float(mover.Heading.Y - anchor_cell.Y), 0.0f);
	float const len = dir.Length();
	dir = (len != 0.0) ? dir / len : dir;

	bool blocked = false;
	int const zone = world.Zone(index, clicked, true);
	CellXY fallback_cell = clicked;

	for (int tries = 0; tries < STOCK_STEPS; tries++) {
		pos = pos + dir;
		CellXY const trycell{ (int)pos.X, (int)pos.Y };

		if (!world.In_Radar(trycell)) {
			break;
		}

		bool const under = world.Under_Bridge(trycell);
		int const tryzone = world.Zone(index, trycell, under);
		if (tryzone != zone) {
			blocked = true;
		} else if (Taken(taken, trycell)) {
			fallback_cell = trycell;
		} else {
			int const level = world.Height(trycell) + (under ? bridge_levels : 0);
			if (std::abs(height - level) > HEIGHT_REACH) {
				break;
			}
			if (world.Can_Stop(index, trycell, height)) {
				if (blocked) {
					break;
				}
				fallback = false;
				return trycell;
			}
			blocked = true;
		}
	}
	fallback = true;
	return fallback_cell;
}


/*
 * Shape-keeping spot: the unit's offset from the anchor, laid at the clicked cell. A group spread
 * wider than Formation_Reach is drawn in toward the anchor, keeping its shape.
 */
inline int Formation_Reach(int count)
{
	int root = 1;
	while (root * root < count) {
		root++;
	}
	return root + 2;
}


inline int Scaled_Offset(int offset, int reach, int spread)
{
	if (spread <= reach || spread == 0) {
		return offset;
	}
	int const num = offset * reach * 2;
	int const den = spread * 2;
	return (num >= 0) ? (num + spread) / den : -((-num + spread) / den);
}


template<class World>
bool Formation_Fits(World const & world, int index, CellXY c, int zone, int height, std::vector<CellXY> const & taken, int bridge_levels)
{
	if (!world.In_Radar(c) || Taken(taken, c)) {
		return false;
	}
	if (world.Zone(index, c, world.Under_Bridge(c)) != zone || !Height_Fits(world, c, height, bridge_levels)) {
		return false;
	}
	return world.Can_Stop(index, c, height);
}


/*
 * The formation search for one unit: its spot if free, else the free cell nearest the spot within
 * FORMATION_SEARCH rings (ties: nearer the click, then the first in ring order), else the stock
 * search.
 */
template<class World>
CellXY Formation_Search(World const & world, int index, Mover const & mover, CellXY clicked, CellXY anchor_cell, CellXY spot,
	std::vector<CellXY> const & taken, int bridge_levels, bool & fallback)
{
	int const height = world.Height(clicked) + bridge_levels * (world.Under_Bridge(clicked) ? 1 : 0);
	int const zone = world.Zone(index, clicked, true);
	fallback = false;
	if (Formation_Fits(world, index, spot, zone, height, taken, bridge_levels)) {
		return spot;
	}
	for (int ring = 1; ring <= FORMATION_SEARCH; ring++) {
		bool found = false;
		CellXY best;
		int best_spot = 0;
		int best_click = 0;
		for (int dy = -ring; dy <= ring; dy++) {
			for (int dx = -ring; dx <= ring; dx++) {
				if (std::abs(dx) != ring && std::abs(dy) != ring) {
					continue;
				}
				CellXY const c{ spot.X + dx, spot.Y + dy };
				if (!Formation_Fits(world, index, c, zone, height, taken, bridge_levels)) {
					continue;
				}
				int const to_spot = dx * dx + dy * dy;
				int const to_click = (c.X - clicked.X) * (c.X - clicked.X) + (c.Y - clicked.Y) * (c.Y - clicked.Y);
				if (!found || to_spot < best_spot || (to_spot == best_spot && to_click < best_click)) {
					found = true;
					best = c;
					best_spot = to_spot;
					best_click = to_click;
				}
			}
		}
		if (found) {
			return best;
		}
	}
	return Stock_Search(world, index, mover, clicked, anchor_cell, taken, bridge_levels, fallback);
}


/*
 * The orders for the whole group. anchor_cell: the cell the anchor stands in (the first mover is
 * the anchor unless another unit is as near the centre). formation false: the stock spread (each
 * unit keeps its direction from the anchor but not its distance). formation true: each unit keeps
 * its offset from the anchor, so the group keeps its shape and spacing. The first mover always
 * takes the clicked cell, and a unit standing in the cell of the unit ordered before it always
 * follows it there.
 */
template<class World>
std::vector<Assignment> Plan(World const & world, std::vector<Mover> const & movers, CellXY clicked, CellXY anchor_cell, bool formation, int bridge_levels)
{
	std::vector<Assignment> orders;
	int const count = int(movers.size());
	if (count == 0) {
		return orders;
	}
	orders.reserve(movers.size());
	std::vector<CellXY> taken;
	taken.reserve(movers.size());
	std::vector<bool> issued(movers.size(), false);

	int spread = 0;
	if (formation) {
		for (Mover const & m : movers) {
			spread = std::max(spread, std::max(std::abs(m.Position.X - anchor_cell.X), std::abs(m.Position.Y - anchor_cell.Y)));
		}
	}
	int const reach = Formation_Reach(count);

	for (int index = 0; index < count; index++) {
		CellXY assigned = clicked;

		if (index == 0) {
			Assignment a;
			a.Mover = 0;
			a.Target = clicked;
			a.Anchor = true;
			orders.push_back(a);
			taken.push_back(clicked);
			issued[0] = true;
		} else if (!issued[index]) {
			bool fallback = false;
			if (formation) {
				CellXY const spot{
					clicked.X + Scaled_Offset(movers[index].Position.X - anchor_cell.X, reach, spread),
					clicked.Y + Scaled_Offset(movers[index].Position.Y - anchor_cell.Y, reach, spread)
				};
				assigned = Formation_Search(world, index, movers[index], clicked, anchor_cell, spot, taken, bridge_levels, fallback);
			} else {
				assigned = Stock_Search(world, index, movers[index], clicked, anchor_cell, taken, bridge_levels, fallback);
			}
			Assignment a;
			a.Mover = index;
			a.Target = assigned;
			a.Fallback = fallback;
			orders.push_back(a);
			taken.push_back(assigned);
			issued[index] = true;
		}

		for (int scan = index + 1; scan < count; scan++) {
			if (!issued[scan] && movers[index].Position == movers[scan].Position) {
				Assignment a;
				a.Mover = scan;
				a.Target = assigned;
				a.Follower = true;
				orders.push_back(a);
				issued[scan] = true;
			}
		}
	}
	return orders;
}

}	// namespace GroupMove
