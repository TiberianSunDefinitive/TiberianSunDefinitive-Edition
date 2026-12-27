/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules for the land beyond the edge of a random map: how much there is, which cells belong to it and can be
// seen, that every mountain stands outside the playable area and joined to its neighbours, and where trees may stand.

#include "rmgedge.h"

#include <cstdint>
#include <cstdio>
#include <set>
#include <vector>

using namespace RMGEdge;
using MapBounds::Play_Cells;
using RMGMountain::Block;
using RMGMountain::Kind;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-104s %s\n", what, condition ? "ok" : "FAILED");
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

char const * const LINES[] = {
	"range,WE,-,10", "range,WE,-,8", "range,NS,-,10", "range,NS,-,8", "end,W,-,5", "end,E,-,5", "end,N,-,5", "end,S,-,5",
	"corner,WS,-,5", "corner,ES,-,5", "corner,WN,-,5", "corner,EN,-,5", "spur,WES,-,5", "spur,WEN,-,5", "spur,ENS,-,5", "spur,WNS,-,5",
	"massif,-,-,5", "massif,-,-,6", "giant,-,-,3", "giant,-,-,3", "giant,-,-,4",
};

Table Read_All()
{
	Table table;
	int place = 0;
	for (char const * line : LINES) {
		Block block;
		if (RMGMountain::Read_Block(++place, line, block)) table.push_back(block);
	}
	return table;
}

std::vector<Stand> const MASSIF_STANDS = {{16, 10, 8, 5}, {17, 7, 7, 6}};
std::vector<Stand> const GIANT_STANDS = {{18, 13, 13, 3}, {19, 14, 11, 3}, {20, 13, 13, 4}};

// A generated map: the playable area in the middle of its margins.
struct Land
{
	int Width;				// of the whole map
	int Height;
	CellArea Area;

	Land(int width, int height, int most = 511)
	{
		Margins const margins = Margins_For(width, height, most);
		Width = width + 2 * margins.Side;
		Height = height + margins.Top + margins.Bottom;
		Area = Play_Cells(Width, margins.Side, margins.Top, width, height);
	}

	bool Has(int x, int y) const { return y + x > Width && x - y < Width && y - x < Width && y + x <= Width + 2 * Height; }
};

int Gap_Between(Box const & a, Box const & b)
{
	int const dx = std::max({a.X - (b.X + b.Width), b.X - (a.X + a.Width), 0});
	int const dy = std::max({a.Y - (b.Y + b.Height), b.Y - (a.Y + a.Height), 0});
	bool const is_over = a.X < b.X + b.Width && b.X < a.X + a.Width && a.Y < b.Y + b.Height && b.Y < a.Y + a.Height;
	return is_over ? -1 : std::max(dx, dy);
}

// Ground that is free wherever `is_land` says so, all of it on one level.
template<class IsLand>
auto Ground_Of(Land const & land, int level, IsLand is_land)
{
	return [&land, level, is_land](Box const & box, std::vector<Range> const & plan) {
		bool is_seen = false;
		for (int y = box.Y - 1; y <= box.Y + box.Height; y++) {
			for (int x = box.X - 1; x <= box.X + box.Width; x++) {
				if (!land.Has(x, y)) continue;
				if (!is_land(x, y)) return -1;
				is_seen = true;
			}
		}
		if (!is_seen || !Is_Outside(land.Area, box, level)) return -1;
		for (Range const & range : plan) {
			for (Box const & other : range) {
				if (Gap_Between(box, other) < 1) return -1;
			}
		}
		return level;
	};
}

void Check_Margins()
{
	Margins const usual = Margins_For(100, 120, 511);
	Check(usual.Side == 9 && usual.Top == 16 && usual.Bottom == 12, "a map has nine cells beside it, sixteen above and twelve below");
	Check(2 * LEAST.Side == 4 && LEAST.Top + LEAST.Bottom == 12, "the least is what every random map had before");
	bool is_kept = true;
	for (int size = 40; size <= 520; size += 7) {
		Margins const margins = Margins_For(size, size, 999);
		is_kept = is_kept && (2 * size + margins.Sum() <= 999 || margins.Sum() == LEAST.Sum()) && margins.Side >= LEAST.Side && margins.Top >= LEAST.Top && margins.Bottom >= LEAST.Bottom;
	}
	Check(is_kept, "a map near the largest size gets less, and never less than before");
	Margins const large = Margins_For(480, 480, 999);
	Check(large.Side >= 6 && large.Top >= 13 && large.Bottom >= 9, "480 by 480 cells still have most of it");
}

void Check_Cells()
{
	Land const land(50, 40);
	int const lx = 9, ly = 16;
	bool is_same = true;
	for (int height : {0, 4, 8}) {
		for (int y = 0; y < 220; y++) {
			for (int x = 0; x < 220; x++) {
				// MapClass::In_Local_Radar
				bool const is_inside = x + y > land.Width + 2 * ly + height && x + y <= land.Width + 2 * (ly + 40 + 1) + height
					&& x - y < 2 * (lx + 50) - land.Width && y - x < land.Width - 2 * lx;
				is_same = is_same && Past_Of(land.Area, x, y, height).Is_Outside() == !is_inside;
			}
		}
	}
	Check(is_same, "a cell lies beyond the edge where the playable area ends for its height");

	Past below;
	below.Below = 1;
	Check(Highest(below) == 0, "right below the playable area nothing may rise");
	below.Below = 5;
	Check(Highest(below) == 48 && Highest(below) >= TREE_RISE, "five rows below it a tree may stand");
	below.Columns = 1;
	Check(Highest(below) == ANY_RISE && Highest(Past()) == ANY_RISE, "beside it, and inside, anything may");

	Past far_off;
	far_off.Columns = (MapBounds::SCENERY_REACH[MapBounds::SIDE_LEFT] + MapBounds::SCENERY_FADE) / COLUMN + 1;
	Check(Is_Seen(far_off, 0), "a cell past the haze still shows with what stands on it");
	far_off.Columns += 2;
	Check(!Is_Seen(far_off, 0), "two columns further out nothing shows");
	Past low;
	low.Below = (MapBounds::SCENERY_REACH[MapBounds::SIDE_BOTTOM] + MapBounds::SCENERY_FADE) / ROW + 3;
	Check(Is_Seen(low, TREE_RISE) && !Is_Seen(low, 0), "below the view the tops of trees show when their feet do not");
}

void Check_Places()
{
	Land const land(80, 70);
	bool is_outside = true;
	bool is_near = true;
	bool is_there = true;
	for (int level : {0, 4, 8}) {
		for (int side : {MapBounds::SIDE_TOP, MapBounds::SIDE_LEFT, MapBounds::SIDE_RIGHT}) {
			for (int along = -60; along < 260; along += 7) {
				for (int room = 0; room < 20; room++) {
					for (Stand const & stand : {MASSIF_STANDS[0], GIANT_STANDS[1], Stand{0, 8, 8, 1}}) {
						Box const box = Set_Box(land.Area, side, along, room, stand.Width, stand.Height, level);
						int const right = box.X + box.Width - 1;
						int const bottom = box.Y + box.Height - 1;
						int const free = side == MapBounds::SIDE_TOP ? land.Area.FirstRow - 1 + level - right - bottom
							: side == MapBounds::SIDE_LEFT ? land.Area.FirstColumn - 1 - (right - box.Y) : box.X - bottom - land.Area.LastColumn - 1;
						int const begin = side == MapBounds::SIDE_TOP ? box.X - bottom : box.X + box.Y;
						is_outside = is_outside && Is_Outside(land.Area, box, level);
						is_near = is_near && (free == room || free == room + 1);
						is_there = is_there && begin == along && End_Of(side, box) == along + stand.Width + stand.Height - 2;
					}
				}
			}
		}
	}
	Check(is_outside, "a box set beyond a side has no cell inside");
	Check(is_near, "it stands as far from the edge as it is told, or one further");
	Check(is_there, "and begins and ends where it should");

	bool is_before = true;
	for (int level : {0, 4, 8}) {
		for (int side : {MapBounds::SIDE_LEFT, MapBounds::SIDE_RIGHT}) {
			for (int shift = -3; shift <= 3; shift++) {
				for (Stand const & stand : {MASSIF_STANDS[0], GIANT_STANDS[1], GIANT_STANDS[0]}) {
					Box box = Set_Corner(land.Area, side, stand.Width, stand.Height, level, shift);
					is_before = is_before && Is_Outside(land.Area, box, level);
					box.X += side == MapBounds::SIDE_LEFT ? 1 : 0;
					box.Y += side == MapBounds::SIDE_LEFT ? 0 : 1;
					is_before = is_before && !Is_Outside(land.Area, box, level);
				}
			}
		}
	}
	Check(is_before, "a box at an upper corner touches the playable area and does not reach in");
}

// Is every joint of a range met by the box across, and does the table have a block for each of its boxes?
bool Is_Whole(Table const & table, Range const & range)
{
	for (Box const & box : range) {
		if (range.size() == 1) {
			return box.Joints == 0 && box.Block >= 0;
		}
		if (box.Joints == 0 || box.Block >= 0) return false;
		for (Sides side = RMGMountain::WEST; side <= RMGMountain::SOUTH; side <<= 1) {
			if ((box.Joints & side) == 0) continue;
			int const next = RMGMountain::Neighbour(range, box, side);
			if (next < 0 || (range[next].Joints & RMGMountain::Opposite(side)) == 0) return false;
		}
	}
	return RMGMountain::Is_Known(table, range, RMGMountain::DRY_RANGE);
}

struct Findings
{
	bool IsOutside = true;
	bool IsApart = true;
	bool IsWhole = true;
	bool IsOnLand = true;
	int Columns = 0;		// of the top side,
	int Covered = 0;		// and those with a mountain before the view's upper end
	int Giants = 0;
	int Ranges = 0;
	int Spurs = 0;
	int Maps = 0;
};

template<class IsLand>
void Look_At(Findings & found, Table const & table, Land const & land, int level, std::uint32_t seed, IsLand is_land)
{
	Source roll = {seed * 2654435761u + 1u};
	std::vector<Range> const plan = Plan_Mountains(table, GIANT_STANDS, MASSIF_STANDS, land.Area, 4, Ground_Of(land, level, is_land), roll);
	std::set<int> columns;
	for (std::size_t n = 0; n < plan.size(); n++) {
		found.IsWhole = found.IsWhole && Is_Whole(table, plan[n]);
		found.Giants += plan[n][0].Block >= 18 ? 1 : 0;
		found.Ranges += plan[n].size() > 1 ? 1 : 0;
		for (Box const & box : plan[n]) {
			found.Spurs += RMGMountain::Side_Count(box.Joints) == 3 ? 1 : 0;
			found.IsOutside = found.IsOutside && Is_Outside(land.Area, box, level);
			for (std::size_t k = n + 1; k < plan.size(); k++) {
				for (Box const & other : plan[k]) found.IsApart = found.IsApart && Gap_Between(box, other) >= 1;
			}
			for (int y = box.Y; y < box.Y + box.Height; y++) {
				for (int x = box.X; x < box.X + box.Width; x++) {
					found.IsOnLand = found.IsOnLand && (!land.Has(x, y) || is_land(x, y));
					Past const past = Past_Of(land.Area, x, y, level);
					if (past.Above > 0 && past.Above <= MapBounds::SCENERY_REACH[MapBounds::SIDE_TOP] / ROW && past.Columns == 0) columns.insert(x - y);
				}
			}
		}
	}
	found.Columns += land.Area.LastColumn - land.Area.FirstColumn + 1;
	found.Covered += (int)columns.size();
	found.Maps++;
}

void Check_Plans()
{
	Table const table = Read_All();
	Check(table.size() == sizeof(LINES) / sizeof(LINES[0]), "the blocks are read");

	auto const all_land = [](int, int) { return true; };
	Findings found;
	for (std::uint32_t seed = 0; seed < 60; seed++) {
		for (int size : {50, 100, 175}) {
			for (int level : {4, 8}) Look_At(found, table, Land(size, size), level, seed, all_land);
		}
	}
	Look_At(found, table, Land(480, 480, 999), 4, 7, all_land);
	std::printf("  %d maps: %d%% of the top covered, %d giants, %d ranges, %d spurs\n", found.Maps, 100 * found.Covered / found.Columns, found.Giants, found.Ranges, found.Spurs);
	Check(found.IsOutside, "no mountain reaches into the playable area");
	Check(found.IsApart, "no two that are not joined touch");
	Check(found.IsWhole, "every range is closed and joined, and the table has its blocks");
	Check(100 * found.Covered / found.Columns >= 70, "mountains stand along most of the top");
	Check(found.Giants >= 2 * found.Maps && found.Ranges >= 3 * found.Maps && found.Spurs > 0, "with giants among them, ranges and spurs");

	Findings by_sea;
	Land const coast(120, 100);
	for (std::uint32_t seed = 0; seed < 60; seed++) {
		Look_At(by_sea, table, coast, 4, seed, [&](int x, int y) { return x - y < 20; });
		Look_At(by_sea, table, coast, 4, seed, [&](int x, int y) { return (x / 11 + y / 7) % 3 != 0; });
	}
	Check(by_sea.IsOnLand && by_sea.IsOutside && by_sea.IsWhole && by_sea.IsApart, "none stands in the sea, and what is left is whole");

	Source first = {99};
	Source second = {99};
	std::vector<Range> const a = Plan_Mountains(table, GIANT_STANDS, MASSIF_STANDS, coast.Area, 4, Ground_Of(coast, 4, all_land), first);
	std::vector<Range> const b = Plan_Mountains(table, GIANT_STANDS, MASSIF_STANDS, coast.Area, 4, Ground_Of(coast, 4, all_land), second);
	bool is_same = a.size() == b.size() && first.State == second.State;
	for (std::size_t n = 0; n < a.size() && is_same; n++) {
		is_same = a[n].size() == b[n].size() && a[n][0].X == b[n][0].X && a[n][0].Y == b[n][0].Y && a[n][0].Block == b[n][0].Block;
	}
	Check(is_same, "the same seed gives the same mountains");

	Source roll = {5};
	Check(Plan_Mountains(table, {}, {}, coast.Area, 4, Ground_Of(coast, 4, all_land), roll).size() > 0, "a set without giants and massifs has ranges alone");
	Check(Plan_Mountains(Table(), {}, {}, coast.Area, 4, Ground_Of(coast, 4, all_land), roll).empty(), "one without anything has none");
	Check(Plan_Mountains(table, GIANT_STANDS, MASSIF_STANDS, coast.Area, 4, Ground_Of(coast, 4, [](int, int) { return false; }), roll).empty(), "nor has a map with water all round");
}

void Check_Woods()
{
	Past rim;
	rim.Columns = 2;
	Past deep;
	deep.Columns = 8;
	Past low;
	low.Below = 4;
	Check(Tree_Chance(rim, 0) > Tree_Chance(deep, 0) && Tree_Chance(deep, 0) >= 40, "the woods stand thickest at the edge");
	Check(Tree_Chance(deep, -80) == GLADE_TREES && Tree_Chance(rim, -80) >= 45, "and leave glades only further out");
	Check(Tree_Chance(low, 100) == 0, "no tree stands where it would cover ground one can play on");
	Past inside;
	Check(!Has_Floor(inside, -100) && !Has_Floor(rim, 100) && Has_Floor(rim, 0) && Has_Floor(low, 100), "their floor ends in no straight line");
	bool is_held = true;
	for (int noise = -100; noise <= 100; noise++) is_held = is_held && Tree_Chance(rim, noise) >= 0 && Tree_Chance(rim, noise) <= 70;
	Check(is_held, "seven cells of ten have a tree at the most");
	Check(Plant_Limit(0) == 0 && Plant_Limit(1300) == 100 && Plant_Limit(2000000000) == MOST_PLANTS, "the undergrowth grows with the land and has a limit");
	Check(Rock_Rise(4, 4, 0, 0) == 3 && Rock_Rise(4, 4, 1, 2) == 6 && Rock_Rise(6, 6, 3, 2) == 8, "a small rock is highest in its middle");
	Check(Rock_Count(-5) == 0 && Stack_Count(-5) == 0 && Rock_Count(1600) == 10, "no land, no rocks");
}

}


int main()
{
	Check_Margins();
	Check_Cells();
	Check_Places();
	Check_Plans();
	Check_Woods();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
