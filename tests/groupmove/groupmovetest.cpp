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

	GridWorld(void) : Level(static_cast<size_t>(W) * static_cast<size_t>(H), 0), Bridge(static_cast<size_t>(W) * static_cast<size_t>(H), false), ZoneId(static_cast<size_t>(W) * static_cast<size_t>(H), 1), Blocked(static_cast<size_t>(W) * static_cast<size_t>(H), false), Seen(static_cast<size_t>(W) * static_cast<size_t>(H), true) {}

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
	std::vector<bool> marks(static_cast<size_t>(world.W) * static_cast<size_t>(world.H), false);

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


static bool Rank_Classification_Covers_All_Four_Tiers(void)
{
	using namespace GroupMove;

	// Rank 0 Assault: heavy/medium armor, walkers, cyborgs, AFVs.
	UnitFacts titan{};
	titan.HasCombatWeapon = true;
	titan.PrimaryRange = 1728;
	titan.IsHeavyArmor = true;
	titan.IsAFV = true;
	titan.IsWalker = true;

	UnitFacts hmec{};
	hmec.HasCombatWeapon = true;
	hmec.PrimaryRange = 1536;	// Primary MammothTusk is short; secondary railgun must not demote HMEC to Rank 2
	hmec.IsHeavyArmor = true;
	hmec.IsAFV = true;
	hmec.IsWalker = true;

	UnitFacts wolverine{};
	wolverine.HasCombatWeapon = true;
	wolverine.PrimaryRange = 1280;
	wolverine.IsAFV = true;
	wolverine.IsWalker = true;

	UnitFacts cyborg{};
	cyborg.HasCombatWeapon = true;
	cyborg.PrimaryRange = 1024;
	cyborg.IsCyborg = true;

	// Rank 1 Skirmisher: infantry and light recon.
	UnitFacts rifleman{};
	rifleman.HasCombatWeapon = true;
	rifleman.PrimaryRange = 1024;

	UnitFacts bike{};
	bike.HasCombatWeapon = true;
	bike.PrimaryRange = 1280;

	// Rank 2 Long-Range Fire Support: LRFS category, MinimumRange >= 512, or weapon range >= 1920.
	UnitFacts arty{};
	arty.HasCombatWeapon = true;
	arty.IsLRFSCategory = true;
	arty.PrimaryRange = 4608;
	arty.PrimaryMinRange = 1280;

	UnitFacts hover_mlrs{};
	hover_mlrs.HasCombatWeapon = true;
	hover_mlrs.IsAFV = true;
	hover_mlrs.PrimaryRange = 2048;
	hover_mlrs.PrimaryMinRange = 512;

	UnitFacts reaper{};
	reaper.HasCombatWeapon = true;
	reaper.IsAFV = true;
	reaper.IsWalker = true;
	reaper.PrimaryRange = 1792;
	reaper.PrimaryMinRange = 768;

	UnitFacts long_gun{};
	long_gun.HasCombatWeapon = true;
	long_gun.PrimaryRange = 1920;

	// Rank 3 Utility / Non-Combat: unarmed, healers/repairers, utility specialists.
	UnitFacts medic{};
	medic.HasCombatWeapon = false;	// Negative Attack healing weapon

	UnitFacts harv{};
	harv.HasCombatWeapon = false;
	harv.IsHeavyArmor = true;
	harv.IsUtilityRole = true;

	UnitFacts armed_civ{};
	armed_civ.HasCombatWeapon = true;
	armed_civ.IsUtilityRole = true;
	armed_civ.PrimaryRange = 768;

	return Classify_Rank(titan) == RANK_ASSAULT
		&& Classify_Rank(hmec) == RANK_ASSAULT
		&& Classify_Rank(wolverine) == RANK_ASSAULT
		&& Classify_Rank(cyborg) == RANK_ASSAULT
		&& Classify_Rank(rifleman) == RANK_SKIRMISHER
		&& Classify_Rank(bike) == RANK_SKIRMISHER
		&& Classify_Rank(arty) == RANK_FIRE_SUPPORT
		&& Classify_Rank(hover_mlrs) == RANK_FIRE_SUPPORT
		&& Classify_Rank(reaper) == RANK_FIRE_SUPPORT
		&& Classify_Rank(long_gun) == RANK_FIRE_SUPPORT
		&& Classify_Rank(medic) == RANK_UTILITY
		&& Classify_Rank(harv) == RANK_UTILITY
		&& Classify_Rank(armed_civ) == RANK_UTILITY;
}


static bool Organized_Move_Places_Ranks_Front_To_Rear(void)
{
	GridWorld const world;
	// Group around (15, 22), ordered North to (15, 6): lower Y is closer to clicked (front).
	std::vector<GroupMove::Mover> movers = {
		GroupMove::Mover{ CellXY{ 15, 22 }, CellXY{ 15, 22 }, GroupMove::RANK_UTILITY },		// M0: MCV/harv at centroid
		GroupMove::Mover{ CellXY{ 14, 21 }, CellXY{ 14, 21 }, GroupMove::RANK_FIRE_SUPPORT },	// M1: Arty
		GroupMove::Mover{ CellXY{ 16, 23 }, CellXY{ 16, 23 }, GroupMove::RANK_SKIRMISHER },	// M2: Infantry
		GroupMove::Mover{ CellXY{ 15, 24 }, CellXY{ 15, 24 }, GroupMove::RANK_ASSAULT },		// M3: Tank starting at rear!
	};
	CellXY const clicked{ 15, 6 };
	std::vector<GroupMove::Assignment> const orders = GroupMove::Plan(world, movers, clicked, CellXY{ 15, 22 }, true, BRIDGE);
	std::vector<CellXY> const cells = Targets(orders, movers.size());
	// Assault (M3) takes front at clicked; Utility (M0) moves to rear toward centroid.
	return orders[0].Anchor && orders[0].Mover == 3 && cells[3] == clicked
		&& cells[3].Y < cells[2].Y
		&& cells[2].Y < cells[1].Y
		&& cells[1].Y < cells[0].Y;
}


static bool Organized_Move_Sorts_Laterally_Without_Crossing(void)
{
	GridWorld const world;
	// Group around (10, 22), moving North to (10, 6); right vector is +X.
	// Put 3 Assault tanks and 2 Support artillery in inverted input order so sort must use (pos - center) dot right.
	std::vector<GroupMove::Mover> movers = {
		GroupMove::Mover{ CellXY{ 13, 22 }, CellXY{ 13, 22 }, GroupMove::RANK_ASSAULT },		// M0: far right
		GroupMove::Mover{ CellXY{ 7, 22 }, CellXY{ 7, 22 }, GroupMove::RANK_ASSAULT },		// M1: far left
		GroupMove::Mover{ CellXY{ 10, 22 }, CellXY{ 10, 22 }, GroupMove::RANK_ASSAULT },		// M2: center
		GroupMove::Mover{ CellXY{ 12, 23 }, CellXY{ 12, 23 }, GroupMove::RANK_FIRE_SUPPORT },	// M3: right arty
		GroupMove::Mover{ CellXY{ 8, 23 }, CellXY{ 8, 23 }, GroupMove::RANK_FIRE_SUPPORT },	// M4: left arty
	};
	CellXY const clicked{ 10, 6 };
	std::vector<CellXY> const cells = Targets(GroupMove::Plan(world, movers, clicked, CellXY{ 10, 22 }, true, BRIDGE), movers.size());
	// Within Rank 0 row: left (M1) < center (M2) < right (M0). Within Rank 2 row: left (M4) < right (M3).
	return cells[1].X < cells[2].X && cells[2].X < cells[0].X
		&& cells[4].X < cells[3].X
		&& cells[0].Y == clicked.Y && cells[3].Y > clicked.Y;
}


static bool Organized_Move_Splits_Mixed_Ranks_In_Same_Cell_And_Respects_Leap_Zones(void)
{
	struct LeapGridWorld : GridWorld
	{
		bool LeapUnit[3] = { false, true, false };
		bool Same_Zone(int mover, CellXY a, bool, CellXY b, bool) const
		{
			if (ZoneId[At(a)] == ZoneId[At(b)]) {
				return true;
			}
			// Mover 1 can cliff-leap between Zone 1 and Zone 2.
			return LeapUnit[mover]
				&& ((ZoneId[At(a)] == 1 && ZoneId[At(b)] == 2) || (ZoneId[At(a)] == 2 && ZoneId[At(b)] == 1));
		}
	} world;

	// Column x=16, y=10..12 is zone 2 (1 level step so Height_Fits allows it), while x!=16 is zone 1.
	for (int y = 0; y < world.H; y++) {
		world.ZoneId[world.At(CellXY{ 16, y })] = 2;
		world.Level[world.At(CellXY{ 16, y })] = 1;
	}

	// Place Rank 0 and Rank 3 on the exact same cell (5,10), plus Rank 1 cliff-leaper at (5,11) moving East to (15,11).
	std::vector<GroupMove::Mover> movers = {
		GroupMove::Mover{ CellXY{ 5, 10 }, CellXY{ 5, 10 }, GroupMove::RANK_UTILITY },
		GroupMove::Mover{ CellXY{ 5, 11 }, CellXY{ 5, 11 }, GroupMove::RANK_SKIRMISHER },
		GroupMove::Mover{ CellXY{ 5, 10 }, CellXY{ 5, 10 }, GroupMove::RANK_ASSAULT },
	};
	CellXY const clicked{ 15, 11 };
	std::vector<GroupMove::Assignment> const orders = GroupMove::Plan(world, movers, clicked, CellXY{ 5, 10 }, true, BRIDGE);
	std::vector<CellXY> const cells = Targets(orders, movers.size());
	// Mixed ranks standing in the same cell (M0 and M2) are NOT merged into followers; Assault stays ahead of Utility.
	bool not_merged = !orders[0].Follower && !orders[1].Follower && !orders[2].Follower;
	bool front_to_back = cells[2].X >= cells[1].X && cells[1].X >= cells[0].X;

	// Direct zone-aware formation test on LeapGridWorld: non-leaper M0 avoids x=16 (zone 2), leaper M1 can take x=16!
	std::vector<GroupMove::Mover> two = {
		GroupMove::Mover{ CellXY{ 15, 11 }, CellXY{ 15, 11 } },	// M0: non-leaper
		GroupMove::Mover{ CellXY{ 16, 11 }, CellXY{ 16, 11 } },	// M1: cliff-leaper offset to x=16
	};
	std::vector<CellXY> const leap_cells = Targets(GroupMove::Plan(world, two, CellXY{ 15, 20 }, CellXY{ 15, 11 }, true, BRIDGE), 2);
	return not_merged && front_to_back && leap_cells[1] == CellXY{ 16, 20 };
}


static bool Flying_Jumpjet_Exempt_From_Height_Reach_Clamping(void)
{
	struct JumpjetGridWorld : GridWorld
	{
		bool FlyingJumpjet[4] = { false, false, false, false };
		bool Ignores_Height(int mover) const
		{
			return mover >= 0 && mover < 4 && FlyingJumpjet[mover];
		}
	} world;

	// Build a high plateau/bridge boundary around y = 16 where level jumps by 6 (> HEIGHT_REACH == 2).
	for (int y = 16; y < world.H; y++) {
		for (int x = 0; x < world.W; x++) {
			world.Level[world.At(CellXY{ x, y })] = 6;
		}
	}

	// 1. Formation spread: anchor at (15, 16) on the cliff top, follower 1 is a flying jumpjet offset to (15, 14) below the cliff (delta 6),
	// follower 2 is a ground unit offset to (16, 14) below the cliff. Only the flying jumpjet takes its lower-level spot.
	world.FlyingJumpjet[0] = true;
	world.FlyingJumpjet[1] = true;
	world.FlyingJumpjet[2] = false;
	std::vector<GroupMove::Mover> form_movers = {
		GroupMove::Mover{ CellXY{ 15, 10 }, CellXY{ 15, 10 } },
		GroupMove::Mover{ CellXY{ 15, 8 }, CellXY{ 15, 8 } },
		GroupMove::Mover{ CellXY{ 16, 8 }, CellXY{ 16, 8 } },
	};
	std::vector<GroupMove::Assignment> const form_orders =
		GroupMove::Plan(world, form_movers, CellXY{ 15, 16 }, CellXY{ 15, 10 }, true, BRIDGE);
	std::vector<CellXY> const form_cells = Targets(form_orders, form_movers.size());
	bool const form_ok = form_cells[0] == CellXY{ 15, 16 }
		&& !form_orders[1].Fallback
		&& form_cells[1] == CellXY{ 15, 14 }
		&& form_cells[2].Y >= 16;

	// 2. Stock spread: clicked on the cliff edge (15, 16), stepping North onto level 0 (y = 15, delta 6):
	// flying jumpjet (M1) crosses into y = 15 cleanly; ground unit (M2) breaks on HEIGHT_REACH and falls back to clicked cell.
	std::vector<GroupMove::Mover> stock_movers = {
		GroupMove::Mover{ CellXY{ 15, 22 }, CellXY{ 15, 22 } },
		GroupMove::Mover{ CellXY{ 15, 21 }, CellXY{ 15, 21 } },
		GroupMove::Mover{ CellXY{ 16, 21 }, CellXY{ 16, 21 } },
	};
	std::vector<GroupMove::Assignment> const stock_orders =
		GroupMove::Plan(world, stock_movers, CellXY{ 15, 16 }, CellXY{ 15, 22 }, false, BRIDGE);
	std::vector<CellXY> const stock_cells = Targets(stock_orders, stock_movers.size());
	bool const stock_ok = stock_cells[0] == CellXY{ 15, 16 }
		&& !stock_orders[1].Fallback
		&& stock_cells[1].Y < 16
		&& stock_orders[2].Fallback
		&& stock_cells[2] == CellXY{ 15, 16 };

	// 3. Organized mixed-rank formation over cliff/bridge height delta: ground assault M2 still respects HEIGHT_REACH,
	// while flying jumpjet skirmisher M1 lands below the cliff without height clamping.
	world.FlyingJumpjet[0] = false;
	world.FlyingJumpjet[1] = true;
	world.FlyingJumpjet[2] = false;
	std::vector<GroupMove::Mover> org_movers = {
		GroupMove::Mover{ CellXY{ 15, 10 }, CellXY{ 15, 10 }, GroupMove::RANK_UTILITY },
		GroupMove::Mover{ CellXY{ 15, 9 }, CellXY{ 15, 9 }, GroupMove::RANK_SKIRMISHER },
		GroupMove::Mover{ CellXY{ 15, 8 }, CellXY{ 15, 8 }, GroupMove::RANK_ASSAULT },
	};
	std::vector<GroupMove::Assignment> const org_orders =
		GroupMove::Plan(world, org_movers, CellXY{ 15, 16 }, CellXY{ 15, 10 }, true, BRIDGE);
	std::vector<CellXY> const org_cells = Targets(org_orders, org_movers.size());
	bool const org_ok = org_cells[2] == CellXY{ 15, 16 }
		&& org_cells[1].Y < 16
		&& org_cells[0].Y >= 16;

	return form_ok && stock_ok && org_ok;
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
	Check(Rank_Classification_Covers_All_Four_Tiers(), "deterministic 4-rank classification handles combat, LRFS, and utility");
	Check(Organized_Move_Places_Ranks_Front_To_Rear(), "organized move orders place assault front and utility rear");
	Check(Organized_Move_Sorts_Laterally_Without_Crossing(), "organized move orders sort laterally within rows by right dot");
	Check(Organized_Move_Splits_Mixed_Ranks_In_Same_Cell_And_Respects_Leap_Zones(), "mixed ranks separate cleanly and GroupMove respects leap zones");
	Check(Flying_Jumpjet_Exempt_From_Height_Reach_Clamping(), "flying jumpjets bypass HEIGHT_REACH clamping in stock, formation, and organized plans");
	return(Failures == 0 ? 0 : 1);
}
