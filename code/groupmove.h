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
#include <cstdint>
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

enum RoleRank : int
{
	RANK_NONE = -1,
	RANK_ASSAULT = 0,		// Front (clicked end): armed heavy/medium armor, AFVs, walkers, cyborgs
	RANK_SKIRMISHER = 1,	// Second line: infantry, light recon, light skirmishers
	RANK_FIRE_SUPPORT = 2,	// Third line: LRFS, minimum range >= 512, or primary range >= 1920
	RANK_UTILITY = 3,		// Rear (toward centroid): unarmed, healers/repairers, harvesters, MCV, support
	RANK_COUNT = 4
};

constexpr int LRFS_MIN_RANGE_LEPTONS = 512;
constexpr int LRFS_RANGE_LEPTONS = 1920;

struct UnitFacts
{
	bool HasCombatWeapon = false;	// Equipped weapon with positive Attack
	bool IsUtilityRole = false;		// Harvester/weeder/MCV/EMP/engineer/agent/thief/civilian/support
	bool IsLRFSCategory = false;	// Category=LRFS (CATEGORY_ARTY)
	int PrimaryRange = 0;			// Primary weapon range in leptons
	int PrimaryMinRange = 0;		// Primary weapon minimum range in leptons
	bool IsHeavyArmor = false;		// ARMOR_STEEL or ARMOR_CONCRETE
	bool IsAFV = false;				// CATEGORY_AFV or CATEGORY_IFV
	bool IsWalker = false;			// Mech/Walk locomotor
	bool IsCyborg = false;			// Infantry IsCyborg
};

// Pure deterministic integer 4-rank classifier used for organized group movement.
constexpr int Classify_Rank(UnitFacts const & facts)
{
	if (!facts.HasCombatWeapon || facts.IsUtilityRole) {
		return RANK_UTILITY;
	}
	if (facts.IsLRFSCategory || facts.PrimaryMinRange >= LRFS_MIN_RANGE_LEPTONS || facts.PrimaryRange >= LRFS_RANGE_LEPTONS) {
		return RANK_FIRE_SUPPORT;
	}
	if (facts.IsHeavyArmor || facts.IsWalker || facts.IsCyborg || facts.IsAFV) {
		return RANK_ASSAULT;
	}
	return RANK_SKIRMISHER;
}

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
	int Rank = RANK_NONE;	// Tactical role rank 0..3 (-1 = unranked / legacy shape).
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


template<class World>
bool Zones_Match(World const & world, int index, CellXY from, bool from_bridge, CellXY to, bool to_bridge)
{
	if constexpr (requires { world.Same_Zone(index, from, from_bridge, to, to_bridge); }) {
		return world.Same_Zone(index, from, from_bridge, to, to_bridge);
	} else {
		return world.Zone(index, from, from_bridge) == world.Zone(index, to, to_bridge);
	}
}


template<class World>
bool Mover_Ignores_Height(World const & world, int index)
{
	if constexpr (requires { world.Ignores_Height(index); }) {
		return world.Ignores_Height(index);
	} else {
		return false;
	}
}


inline int Integer_Sqrt(int value)
{
	int root = 0;
	while ((root + 1) * (root + 1) <= value) {
		root++;
	}
	return root;
}


inline int Round_Div(int64_t num, int64_t den)
{
	return (num >= 0) ? int((num + den / 2) / den) : -int((-num + den / 2) / den);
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
	bool const clicked_bridge = world.Under_Bridge(clicked);
	CellXY fallback_cell = clicked;

	for (int tries = 0; tries < STOCK_STEPS; tries++) {
		pos = pos + dir;
		CellXY const trycell{ (int)pos.X, (int)pos.Y };

		if (!world.In_Radar(trycell)) {
			break;
		}

		bool const under = world.Under_Bridge(trycell);
		if (!Zones_Match(world, index, clicked, clicked_bridge, trycell, under)) {
			blocked = true;
		} else if (Taken(taken, trycell)) {
			fallback_cell = trycell;
		} else {
			int const level = world.Height(trycell) + (under ? bridge_levels : 0);
			if (!Mover_Ignores_Height(world, index) && std::abs(height - level) > HEIGHT_REACH) {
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
bool Formation_Fits(World const & world, int index, CellXY c, CellXY clicked, bool clicked_bridge, int height, std::vector<CellXY> const & taken, int bridge_levels)
{
	if (!world.In_Radar(c) || Taken(taken, c)) {
		return false;
	}
	if (!Zones_Match(world, index, clicked, clicked_bridge, c, world.Under_Bridge(c))
		|| (!Mover_Ignores_Height(world, index) && !Height_Fits(world, c, height, bridge_levels))) {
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
	bool const clicked_bridge = world.Under_Bridge(clicked);
	fallback = false;
	if (Formation_Fits(world, index, spot, clicked, clicked_bridge, height, taken, bridge_levels)) {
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
				if (!Formation_Fits(world, index, c, clicked, clicked_bridge, height, taken, bridge_levels)) {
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


// True when movers span at least two valid tactical ranks 0..3.
inline bool Has_Mixed_Ranks(std::vector<Mover> const & movers)
{
	int mask = 0;
	for (Mover const & m : movers) {
		if (m.Rank >= 0 && m.Rank < RANK_COUNT) {
			mask |= (1 << m.Rank);
		}
	}
	return (mask & (mask - 1)) != 0;
}


/*
 * Four-rank organized echelon placement: Assault (0) at front toward clicked, Skirmishers (1),
 * Fire Support (2), Utility (3) at rear toward centroid along (clicked - center). Within each row
 * units are sorted laterally by (pos - center) dot right in exact integer math so paths never cross.
 */
template<class World>
std::vector<Assignment> Organized_Plan(World const & world, std::vector<Mover> const & movers, CellXY clicked, CellXY anchor_cell, int bridge_levels)
{
	int const count = int(movers.size());
	std::vector<Assignment> orders;
	orders.reserve(size_t(count));

	int64_t sum_x = 0;
	int64_t sum_y = 0;
	for (Mover const & m : movers) {
		sum_x += int64_t(m.Position.X);
		sum_y += int64_t(m.Position.Y);
	}

	int64_t fwd_x = int64_t(clicked.X) * int64_t(count) - sum_x;
	int64_t fwd_y = int64_t(clicked.Y) * int64_t(count) - sum_y;
	if (fwd_x == 0 && fwd_y == 0) {
		for (Mover const & m : movers) {
			fwd_x += int64_t(m.Heading.X - m.Position.X);
			fwd_y += int64_t(m.Heading.Y - m.Position.Y);
		}
	}
	if (fwd_x == 0 && fwd_y == 0) {
		fwd_y = -1;
	}
	int64_t const right_x = -fwd_y;
	int64_t const right_y = fwd_x;
	int64_t const axis_max = std::max(std::abs(fwd_x), std::abs(fwd_y));

	struct Rep
	{
		int Index = 0;
		int Rank = RANK_SKIRMISHER;
		int64_t Lateral = 0;
		int64_t Forward = 0;
	};

	std::vector<std::vector<int>> followers;
	followers.resize(size_t(count));
	std::vector<Rep> reps[RANK_COUNT];
	std::vector<bool> grouped(size_t(count), false);

	for (int i = 0; i < count; i++) {
		if (grouped[size_t(i)]) {
			continue;
		}
		grouped[size_t(i)] = true;
		int const rank = (movers[size_t(i)].Rank >= 0 && movers[size_t(i)].Rank < RANK_COUNT) ? movers[size_t(i)].Rank : RANK_SKIRMISHER;
		for (int j = i + 1; j < count; j++) {
			if (!grouped[size_t(j)] && movers[size_t(i)].Position == movers[size_t(j)].Position) {
				int const jrank = (movers[size_t(j)].Rank >= 0 && movers[size_t(j)].Rank < RANK_COUNT) ? movers[size_t(j)].Rank : RANK_SKIRMISHER;
				if (jrank == rank) {
					followers[size_t(i)].push_back(j);
					grouped[size_t(j)] = true;
				}
			}
		}
		int64_t const dx = int64_t(movers[size_t(i)].Position.X) * int64_t(count) - sum_x;
		int64_t const dy = int64_t(movers[size_t(i)].Position.Y) * int64_t(count) - sum_y;
		Rep rep;
		rep.Index = i;
		rep.Rank = rank;
		rep.Lateral = dx * right_x + dy * right_y;
		rep.Forward = dx * fwd_x + dy * fwd_y;
		reps[rank].push_back(rep);
	}

	int const max_cols = std::max(5, Integer_Sqrt(count) + 1);
	struct Slot
	{
		int Mover = 0;
		int Row = 0;
		int Col = 0;
		CellXY Spot;
	};
	std::vector<Slot> slots;
	slots.reserve(size_t(count));

	int row_idx = 0;
	for (int rank = 0; rank < RANK_COUNT; rank++) {
		std::vector<Rep> & bucket = reps[rank];
		if (bucket.empty()) {
			continue;
		}
		// Place frontmost units in front sub-rows first when a large rank wraps, then sort each sub-row left-to-right.
		if (int(bucket.size()) > max_cols) {
			std::sort(bucket.begin(), bucket.end(), [&](Rep const & a, Rep const & b) {
				if (a.Forward != b.Forward) return a.Forward > b.Forward;
				if (a.Lateral != b.Lateral) return a.Lateral < b.Lateral;
				return a.Index < b.Index;
			});
		}
		for (size_t start = 0; start < bucket.size(); start += size_t(max_cols)) {
			size_t const end = std::min(bucket.size(), start + size_t(max_cols));
			std::sort(bucket.begin() + ptrdiff_t(start), bucket.begin() + ptrdiff_t(end), [&](Rep const & a, Rep const & b) {
				if (a.Lateral != b.Lateral) return a.Lateral < b.Lateral;
				if (a.Forward != b.Forward) return a.Forward > b.Forward;
				CellXY const & pa = movers[size_t(a.Index)].Position;
				CellXY const & pb = movers[size_t(b.Index)].Position;
				if (pa.Y != pb.Y) return pa.Y < pb.Y;
				if (pa.X != pb.X) return pa.X < pb.X;
				return a.Index < b.Index;
			});

			int const row_len = int(end - start);
			int const mid = (row_len - 1) / 2;
			std::vector<int> visit_order;
			visit_order.reserve(size_t(row_len));
			visit_order.push_back(mid);
			for (int d = 1; int(visit_order.size()) < row_len; d++) {
				if (mid - d >= 0) visit_order.push_back(mid - d);
				if (mid + d < row_len) visit_order.push_back(mid + d);
			}

			for (int k : visit_order) {
				int const col = k - mid;
				int const dx = Round_Div(int64_t(row_idx) * (-fwd_x) + int64_t(col) * right_x, axis_max);
				int const dy = Round_Div(int64_t(row_idx) * (-fwd_y) + int64_t(col) * right_y, axis_max);
				slots.push_back(Slot{ bucket[start + size_t(k)].Index, row_idx, col, CellXY{ clicked.X + dx, clicked.Y + dy } });
			}
			row_idx++;
		}
	}

	std::vector<CellXY> taken;
	taken.reserve(size_t(count));
	int const click_height = world.Height(clicked) + bridge_levels * (world.Under_Bridge(clicked) ? 1 : 0);
	bool const click_bridge = world.Under_Bridge(clicked);

	for (size_t s = 0; s < slots.size(); s++) {
		Slot const & slot = slots[s];
		int const mover_idx = slot.Mover;
		CellXY assigned = clicked;
		bool anchor = false;
		bool fallback = false;

		if (s == 0 && Formation_Fits(world, mover_idx, clicked, clicked, click_bridge, click_height, taken, bridge_levels)) {
			assigned = clicked;
			anchor = true;
		} else if (s == 0 && world.Can_Stop(mover_idx, clicked, click_height)) {
			assigned = clicked;
			anchor = true;
		} else {
			assigned = Formation_Search(world, mover_idx, movers[size_t(mover_idx)], clicked, anchor_cell, slot.Spot, taken, bridge_levels, fallback);
		}

		Assignment a;
		a.Mover = mover_idx;
		a.Target = assigned;
		a.Anchor = anchor;
		orders.push_back(a);
		taken.push_back(assigned);
		orders.back().Fallback = fallback;

		for (int f_idx : followers[size_t(mover_idx)]) {
			Assignment f;
			f.Mover = f_idx;
			f.Target = assigned;
			f.Follower = true;
			orders.push_back(f);
		}
	}
	return orders;
}


/*
 * The orders for the whole group. anchor_cell: the cell the anchor stands in (the first mover is
 * the anchor unless another unit is as near the centre). formation false: the stock spread (each
 * unit keeps its direction from the anchor but not its distance). formation true: mixed-rank
 * armies organize into 4 ranks from clicked back toward center sorted laterally by dot(right),
 * while same-rank groups keep their offset shape.
 */
template<class World>
std::vector<Assignment> Plan(World const & world, std::vector<Mover> const & movers, CellXY clicked, CellXY anchor_cell, bool formation, int bridge_levels)
{
	if (formation && Has_Mixed_Ranks(movers)) {
		return Organized_Plan(world, movers, clicked, anchor_cell, bridge_levels);
	}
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
