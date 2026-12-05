/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Group move spread and formation (groupmove.h).

#include "groupmove.h"

#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

using GroupMove::CellXY;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// A small map: ground level, a bridge over the cell, a zone per cell, cells no unit may stop in, the radar edge.
struct GridWorld
{
	int W = 32;
	int H = 32;
	std::vector<int> Level;
	std::vector<bool> Bridge;
	std::vector<int> ZoneId;
	std::vector<bool> Blocked;
	std::vector<bool> Seen;

	GridWorld(void) : Level(W * H, 0), Bridge(W * H, false), ZoneId(W * H, 1), Blocked(W * H, false), Seen(W * H, true) {}

	int At(CellXY c) const { return c.Y * W + c.X; }
	bool Inside(CellXY c) const { return c.X >= 0 && c.Y >= 0 && c.X < W && c.Y < H; }

	bool In_Radar(CellXY c) const { return Inside(c) && Seen[At(c)]; }
	bool Under_Bridge(CellXY c) const { return Inside(c) && Bridge[At(c)]; }
	int Height(CellXY c) const { return Inside(c) ? Level[At(c)] : 0; }
	int Zone(int, CellXY c, bool) const { return Inside(c) ? ZoneId[At(c)] : 0; }
	bool Can_Stop(int, CellXY c, int) const { return Inside(c) && !Blocked[At(c)]; }
};

constexpr int BRIDGE = 4;

/*
 * The loop DisplayClass::Active_Click ran before groupmove.h, kept as it was (the IsToGrowVeins
 * flag is the marks array here), to prove the module gives the same cells.
 */
static std::vector<CellXY> Stock_Spread(GridWorld const & world, std::vector<GroupMove::Mover> const & movers, CellXY cell, CellXY closest_cell)
{
	int const count = int(movers.size());
	std::vector<CellXY> command_cells(movers.size(), cell);
	std::vector<bool> command_issued(movers.size(), false);
	std::vector<bool> marks(world.W * world.H, false);

	for (int index = 0; index < count; index++) {
		CellXY assigned_cell = cell;

		if (index == 0) {
			marks[world.At(cell)] = true;
			command_issued[index] = true;

		} else if (!command_issued[index]) {
			CellXY destcell = movers[index].Heading;
			int height = world.Height(cell) + BRIDGE * world.Under_Bridge(cell);

			Vector3 pos(cell.X + 0.5, cell.Y + 0.5, 0);
			Vector3 dir(destcell.X - closest_cell.X, destcell.Y - closest_cell.Y, 0);
			float len = dir.Length();
			dir = (len != 0.0) ? dir / len : dir;

			int tries = 0;
			bool blocked = false;
			int zone = world.Zone(index, cell, true);

			CellXY trycell;
			CellXY fallback_cell = cell;
			CellXY * chosen = nullptr;

			for (; tries < 6; tries++) {
				pos = pos + dir;
				trycell = CellXY{ (int)pos.X, (int)pos.Y };

				if (!world.In_Radar(trycell)) {
					chosen = &fallback_cell;
					break;
				}

				bool const under = world.Under_Bridge(trycell);
				int tryzone = world.Zone(index, trycell, under);
				bool const can = world.Can_Stop(index, trycell, height);

				if (tryzone != zone) {
					blocked = true;
				} else if (marks[world.At(trycell)]) {
					fallback_cell = trycell;
				} else {
					if (under) {
						if (std::abs(height - world.Height(trycell) - BRIDGE) > 2) {
							chosen = &fallback_cell;
							break;
						}
					}
					if (!under) {
						if (std::abs(height - world.Height(trycell)) > 2) {
							chosen = &fallback_cell;
							break;
						}
					}
					if (can) {
						if (blocked) {
							chosen = &fallback_cell;
						} else {
							trycell = CellXY{ (int)pos.X, (int)pos.Y };
							chosen = &trycell;
						}
						break;
					}
					blocked = true;
				}
			}

			if (tries >= 6) {
				chosen = &fallback_cell;
			}

			assigned_cell = *chosen;
			command_cells[index] = assigned_cell;
			marks[world.At(assigned_cell)] = true;
			command_issued[index] = true;
		}

		for (int scan = index + 1; scan < count; scan++) {
			if (!command_issued[scan]) {
				if (movers[index].Position == movers[scan].Position) {
					command_cells[scan] = assigned_cell;
					command_issued[scan] = true;
				}
			}
		}
	}
	return command_cells;
}


static std::vector<CellXY> Targets(std::vector<GroupMove::Assignment> const & orders, size_t count)
{
	std::vector<CellXY> cells(count, CellXY{ -1, -1 });
	for (GroupMove::Assignment const & a : orders) {
		cells[size_t(a.Mover)] = a.Target;
	}
	return cells;
}


// A random map with hills, a river of another zone, bridges, blocked cells and an unseen corner.
static GridWorld Random_World(std::mt19937 & rng)
{
	GridWorld world;
	std::uniform_int_distribution<int> pct(0, 99);
	std::uniform_int_distribution<int> lvl(0, 5);
	int const blocked_pct = pct(rng) / 3;
	int const hilly = pct(rng);
	int const river = std::uniform_int_distribution<int>(-1, world.W - 1)(rng);
	for (int y = 0; y < world.H; y++) {
		for (int x = 0; x < world.W; x++) {
			int const i = y * world.W + x;
			world.Level[i] = (hilly < 50) ? 0 : ((x / 4 + y / 5) % 2) * lvl(rng);
			world.Blocked[i] = pct(rng) < blocked_pct;
			world.Bridge[i] = pct(rng) < 3;
			if (x == river || x == river + 1) {
				world.ZoneId[i] = 2;
			}
			world.Seen[i] = !(x > 26 && y > 26);
		}
	}
	return world;
}


static std::vector<GroupMove::Mover> Random_Group(std::mt19937 & rng, GridWorld const & world, CellXY & anchor_cell)
{
	std::uniform_int_distribution<int> size(1, 24);
	std::uniform_int_distribution<int> spread(0, 6);
	std::uniform_int_distribution<int> pct(0, 99);
	int const count = size(rng);
	int const radius = spread(rng);
	CellXY const centre{ std::uniform_int_distribution<int>(6, world.W - 7)(rng), std::uniform_int_distribution<int>(6, world.H - 7)(rng) };
	std::uniform_int_distribution<int> offset(-radius, radius);
	std::vector<GroupMove::Mover> movers;
	for (int i = 0; i < count; i++) {
		GroupMove::Mover m;
		m.Position = CellXY{ centre.X + offset(rng), centre.Y + offset(rng) };
		m.Heading = m.Position;
		if (pct(rng) < 30) {
			m.Heading.X += std::uniform_int_distribution<int>(-1, 1)(rng);
			m.Heading.Y += std::uniform_int_distribution<int>(-1, 1)(rng);
		}
		if (i > 0 && pct(rng) < 25) {
			m.Position = movers[size_t(pct(rng)) % movers.size()].Position;	// Infantry sharing a cell.
		}
		movers.push_back(m);
	}
	anchor_cell = movers[0].Position;
	if (pct(rng) < 10 && count > 1) {
		anchor_cell = movers[1].Position;	// The anchor tied with another unit and sorted second.
	}
	return movers;
}


static bool Stock_Matches_Old_Code(void)
{
	std::mt19937 rng(1291);
	int cases = 0;
	int spread_units = 0;
	for (int round = 0; round < 4000; round++) {
		GridWorld const world = Random_World(rng);
		CellXY anchor_cell;
		std::vector<GroupMove::Mover> const movers = Random_Group(rng, world, anchor_cell);
		CellXY const clicked{ std::uniform_int_distribution<int>(0, world.W - 1)(rng), std::uniform_int_distribution<int>(0, world.H - 1)(rng) };

		std::vector<CellXY> const before = Stock_Spread(world, movers, clicked, anchor_cell);
		std::vector<CellXY> const after = Targets(GroupMove::Plan(world, movers, clicked, anchor_cell, false, BRIDGE), movers.size());
		for (size_t i = 0; i < movers.size(); i++) {
			if (before[i] != after[i]) {
				std::printf("  case %d unit %d: old %d,%d new %d,%d\n", round, int(i), before[i].X, before[i].Y, after[i].X, after[i].Y);
				return false;
			}
			spread_units += (before[i] != clicked) ? 1 : 0;
		}
		cases++;
	}
	return cases == 4000 && spread_units > 1000;
}


static bool Every_Unit_Gets_One_Order(void)
{
	std::mt19937 rng(77);
	for (int round = 0; round < 1000; round++) {
		GridWorld const world = Random_World(rng);
		CellXY anchor_cell;
		std::vector<GroupMove::Mover> const movers = Random_Group(rng, world, anchor_cell);
		CellXY const clicked{ 15, 15 };
		for (int formation = 0; formation < 2; formation++) {
			std::vector<GroupMove::Assignment> const orders = GroupMove::Plan(world, movers, clicked, anchor_cell, formation == 1, BRIDGE);
			std::vector<int> seen(movers.size(), 0);
			for (GroupMove::Assignment const & a : orders) {
				seen[size_t(a.Mover)]++;
			}
			for (int n : seen) {
				if (n != 1) {
					return false;
				}
			}
			if (orders.empty() || !orders[0].Anchor || orders[0].Target != clicked) {
				return false;
			}
		}
	}
	return true;
}


static std::vector<GroupMove::Mover> Block(int x0, int y0, int w, int h, int step)
{
	std::vector<GroupMove::Mover> movers;
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			GroupMove::Mover m;
			m.Position = CellXY{ x0 + x * step, y0 + y * step };
			m.Heading = m.Position;
			movers.push_back(m);
		}
	}
	return movers;
}


// Sorted as Active_Click sorts: the unit nearest the centre first.
static void Anchor_First(std::vector<GroupMove::Mover> & movers, CellXY anchor)
{
	for (size_t i = 0; i < movers.size(); i++) {
		if (movers[i].Position == anchor) {
			std::swap(movers[0], movers[i]);
			return;
		}
	}
}


static bool Formation_Keeps_Shape(void)
{
	GridWorld const world;
	std::vector<GroupMove::Mover> movers = Block(4, 4, 3, 3, 1);	// 3 x 3, centre 5,5.
	Anchor_First(movers, CellXY{ 5, 5 });
	CellXY const clicked{ 20, 12 };
	std::vector<CellXY> const cells = Targets(GroupMove::Plan(world, movers, clicked, CellXY{ 5, 5 }, true, BRIDGE), movers.size());
	for (size_t i = 0; i < movers.size(); i++) {
		if (cells[i].X - clicked.X != movers[i].Position.X - 5 || cells[i].Y - clicked.Y != movers[i].Position.Y - 5) {
			return false;
		}
	}
	return true;
}


static bool Formation_Keeps_Spacing(void)
{
	GridWorld const world;
	std::vector<GroupMove::Mover> movers = Block(4, 4, 2, 2, 2);	// Four units two cells apart.
	movers.push_back(GroupMove::Mover{ CellXY{ 5, 5 }, CellXY{ 5, 5 } });
	Anchor_First(movers, CellXY{ 5, 5 });
	CellXY const clicked{ 16, 16 };
	std::vector<CellXY> const cells = Targets(GroupMove::Plan(world, movers, clicked, CellXY{ 5, 5 }, true, BRIDGE), movers.size());
	for (size_t i = 0; i < movers.size(); i++) {
		if (cells[i].X - clicked.X != movers[i].Position.X - 5 || cells[i].Y - clicked.Y != movers[i].Position.Y - 5) {
			return false;
		}
	}
	return true;
}


static bool Formation_Draws_In_A_Scattered_Group(void)
{
	GridWorld const world;
	std::vector<GroupMove::Mover> movers;
	movers.push_back(GroupMove::Mover{ CellXY{ 10, 10 }, CellXY{ 10, 10 } });
	movers.push_back(GroupMove::Mover{ CellXY{ 0, 10 }, CellXY{ 0, 10 } });
	movers.push_back(GroupMove::Mover{ CellXY{ 20, 10 }, CellXY{ 20, 10 } });
	CellXY const clicked{ 16, 16 };
	std::vector<CellXY> const cells = Targets(GroupMove::Plan(world, movers, clicked, CellXY{ 10, 10 }, true, BRIDGE), movers.size());
	int const reach = GroupMove::Formation_Reach(3);
	// The outer two keep their sides and their straight line, drawn in to the reach.
	return cells[1] == CellXY{ clicked.X - reach, clicked.Y } && cells[2] == CellXY{ clicked.X + reach, clicked.Y };
}


static bool Formation_Steps_Round_A_Blocked_Spot(void)
{
	GridWorld world;
	std::vector<GroupMove::Mover> movers = Block(4, 4, 3, 3, 1);
	Anchor_First(movers, CellXY{ 5, 5 });
	CellXY const clicked{ 20, 12 };
	CellXY const lost{ 21, 13 };	// The spot of the unit at 6,6.
	world.Blocked[world.At(lost)] = true;
	std::vector<GroupMove::Assignment> const orders = GroupMove::Plan(world, movers, clicked, CellXY{ 5, 5 }, true, BRIDGE);
	std::vector<CellXY> const cells = Targets(orders, movers.size());
	std::vector<CellXY> used;
	for (size_t i = 0; i < movers.size(); i++) {
		if (cells[i] == lost || GroupMove::Taken(used, cells[i])) {
			return false;
		}
		used.push_back(cells[i]);
		bool const moved = movers[i].Position == CellXY{ 6, 6 };
		int const dx = std::abs(cells[i].X - (clicked.X + movers[i].Position.X - 5));
		int const dy = std::abs(cells[i].Y - (clicked.Y + movers[i].Position.Y - 5));
		if (!moved && (dx != 0 || dy != 0)) {
			return false;
		}
		if (moved && (std::max(dx, dy) != 1)) {
			return false;
		}
	}
	return true;
}


static bool Formation_Keeps_Zone_And_Height(void)
{
	GridWorld world;
	for (int y = 0; y < world.H; y++) {
		world.ZoneId[world.At(CellXY{ 22, y })] = 2;	// A river one cell wide at x 22.
		world.Level[world.At(CellXY{ 18, y })] = 4;		// A ridge at x 18.
	}
	std::vector<GroupMove::Mover> movers = Block(4, 4, 5, 5, 1);
	Anchor_First(movers, CellXY{ 6, 6 });
	CellXY const clicked{ 20, 12 };
	std::vector<GroupMove::Assignment> const orders = GroupMove::Plan(world, movers, clicked, CellXY{ 6, 6 }, true, BRIDGE);
	for (GroupMove::Assignment const & a : orders) {
		if (a.Fallback) {
			continue;
		}
		if (a.Target.X == 22 || a.Target.X == 18) {
			return false;
		}
	}
	return true;
}


static bool Formation_Same_Input_Same_Cells(void)
{
	std::mt19937 rng(5);
	for (int round = 0; round < 200; round++) {
		GridWorld const world = Random_World(rng);
		CellXY anchor_cell;
		std::vector<GroupMove::Mover> const movers = Random_Group(rng, world, anchor_cell);
		CellXY const clicked{ 14, 9 };
		std::vector<CellXY> const a = Targets(GroupMove::Plan(world, movers, clicked, anchor_cell, true, BRIDGE), movers.size());
		std::vector<CellXY> const b = Targets(GroupMove::Plan(world, movers, clicked, anchor_cell, true, BRIDGE), movers.size());
		if (a != b) {
			return false;
		}
	}
	return true;
}


// Apart from the anchor's cell, followers and fallbacks, no two units of a formation share a cell.
static bool Formation_Gives_Free_Cells(void)
{
	std::mt19937 rng(11);
	for (int round = 0; round < 1000; round++) {
		GridWorld const world = Random_World(rng);
		CellXY anchor_cell;
		std::vector<GroupMove::Mover> const movers = Random_Group(rng, world, anchor_cell);
		CellXY const clicked{ 12, 14 };
		std::vector<CellXY> used;
		for (GroupMove::Assignment const & a : GroupMove::Plan(world, movers, clicked, anchor_cell, true, BRIDGE)) {
			if (a.Follower || a.Fallback) {
				continue;
			}
			if (GroupMove::Taken(used, a.Target)) {
				return false;
			}
			used.push_back(a.Target);
		}
	}
	return true;
}


int main()
{
	Check(Stock_Matches_Old_Code(), "the stock spread gives the old Active_Click cells (4000 random cases)");
	Check(Every_Unit_Gets_One_Order(), "every unit gets one order, the anchor first to the clicked cell");
	Check(Formation_Keeps_Shape(), "a formation keeps a block's shape at the clicked cell");
	Check(Formation_Keeps_Spacing(), "a formation keeps the spacing between units");
	Check(Formation_Draws_In_A_Scattered_Group(), "a scattered group is drawn in, keeping its shape");
	Check(Formation_Steps_Round_A_Blocked_Spot(), "a blocked spot sends its unit to the next free cell");
	Check(Formation_Keeps_Zone_And_Height(), "a formation avoids another zone and a cliff");
	Check(Formation_Gives_Free_Cells(), "units of a formation never share a cell they searched for");
	Check(Formation_Same_Input_Same_Cells(), "the same input gives the same cells");
	return(Failures == 0 ? 0 : 1);
}
