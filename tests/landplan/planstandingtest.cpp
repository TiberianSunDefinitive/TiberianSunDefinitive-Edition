// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "halfcliff.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rmgroads.h"
#include "rmgslopes.h"
#include "tunnelset.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace LandPlan;

namespace {

int Failed = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++Failed;
	}
}

TileShape Make_Box(int w, int h, Ground kind, int height = 0, int ramp = 0)
{
	TileShape ts;
	ts.Width = w;
	ts.Height = h;
	ts.Subs.assign(static_cast<std::size_t>(w * h), SubShape{true, height, kind, ramp});
	return ts;
}

void Ensure_Size(Book & b, int n)
{
	if (static_cast<int>(b.Shapes.size()) < n) b.Shapes.resize(static_cast<std::size_t>(n));
}

void Add_Set(Book & b, int num, std::string name, int first, int count, char const * key = nullptr)
{
	b.Sets.push_back(TileSet{num, std::move(name), first, count, true});
	if (key) b.Keys[key] = num;
	Ensure_Size(b, first + count);
}

Book Make_Book()
{
	Book b;
	b.Theatre = "TEMPERATE";

	// 0: ClearTile (0)
	Add_Set(b, 0, "Clear", 0, 1, "ClearTile");
	b.Shapes[0] = Make_Box(1, 1, Ground::CLEAR);

	// 1: WaterSet (1)
	Add_Set(b, 1, "Water", 1, 1, "WaterSet");
	b.Shapes[1] = Make_Box(1, 1, Ground::WATER);

	// 9: RampBase (10..29, 20 single ramps)
	Add_Set(b, 9, "Ramps", 10, 20, "RampBase");
	for (int r = 1; r <= 20; ++r) b.Shapes[static_cast<std::size_t>(10 + r - 1)] = Make_Box(1, 1, Ground::CLEAR, 0, r);

	// 10: CliffSet (40..79)
	Add_Set(b, 10, "Cliffs", 40, 40, "CliffSet");
	for (int i = 0; i < 40; ++i) b.Shapes[static_cast<std::size_t>(40 + i)] = Make_Box(1, 1, Ground::ROCK, 4, 0);

	// 19: BridgeSet (100..115)
	Add_Set(b, 19, "Bridge", 100, 16, "BridgeSet");
	b.Keys["BridgeTopLeft1"] = 1;
	b.Keys["BridgeBottomRight1"] = 3;
	b.Keys["BridgeTopRight1"] = 4;
	b.Keys["BridgeBottomLeft1"] = 6;
	b.Keys["BridgeMiddle1"] = 7;
	b.Keys["BridgeMiddle2"] = 12;
	auto high_head = [&](int w, int h, int rim_col, int rim_row) {
		TileShape ts = Make_Box(w, h, Ground::CLEAR, 0, 0);
		for (int sy = 0; sy < h; ++sy) {
			for (int sx = 0; sx < w; ++sx) {
				bool const on_lane = (rim_col >= 0) ? (sy >= 1 && sy < h - 1 && (sx == rim_col || sx == (rim_col == 0 ? 1 : 0)))
					: (sx >= 1 && sx < w - 1 && (sy == rim_row || sy == (rim_row == 0 ? 1 : 0)));
				if ((rim_col >= 0 && sx == rim_col) || (rim_row >= 0 && sy == rim_row) || on_lane) {
					ts.Subs[static_cast<std::size_t>(sy * w + sx)].Height = 4;
				}
			}
		}
		return ts;
	};
	b.Shapes[100] = high_head(3, 5, 0, -1);	// TopLeft1 (EW near)
	b.Shapes[101] = high_head(3, 5, 0, -1);
	b.Shapes[102] = high_head(2, 5, 1, -1);	// BottomRight1 (EW far)
	b.Shapes[103] = high_head(5, 3, -1, 0);	// TopRight1 (NS near)
	b.Shapes[104] = high_head(5, 3, -1, 0);
	b.Shapes[105] = high_head(5, 2, -1, 1);	// BottomLeft1 (NS far)
	for (int i = 6; i <= 10; ++i) b.Shapes[static_cast<std::size_t>(100 + i)] = Make_Box(2, 5, Ground::CLEAR, 0, 0);
	for (int i = 11; i <= 15; ++i) b.Shapes[static_cast<std::size_t>(100 + i)] = Make_Box(5, 2, Ground::CLEAR, 0, 0);

	// 53: Tunnels (200..203)
	Add_Set(b, 53, "Tunnels", 200, 4, "Tunnels");
	auto make_mouth = [&](int floor) {
		bool const ew = (floor == TunnelSet::OPEN_WEST || floor == TunnelSet::OPEN_EAST);
		int const w = ew ? 3 : 4;
		int const h = ew ? 4 : 3;
		TileShape ts = Make_Box(w, h, Ground::ROCK, 0, 0);
		for (int sy = 0; sy < h; ++sy) {
			for (int sx = 0; sx < w; ++sx) {
				SubShape & sub = ts.Subs[static_cast<std::size_t>(sy * w + sx)];
				if (floor == TunnelSet::OPEN_EAST) {
					sub.Height = (sx == 0) ? 4 : 0;
					if (sy >= 1 && sy <= 3) sub.Kind = (sx == 0) ? Ground::ROCK : (sx == 1 ? Ground::TUNNEL : Ground::ROAD);
				} else if (floor == TunnelSet::OPEN_WEST) {
					sub.Height = (sx == 2) ? 4 : 0;
					if (sy >= 1 && sy <= 3) sub.Kind = (sx == 2) ? Ground::ROCK : (sx == 1 ? Ground::TUNNEL : Ground::ROAD);
				} else if (floor == TunnelSet::OPEN_SOUTH) {
					sub.Height = (sy == 0) ? 4 : 0;
					if (sx >= 1 && sx <= 3) sub.Kind = (sy == 0) ? Ground::ROCK : (sy == 1 ? Ground::TUNNEL : Ground::ROAD);
				} else {
					sub.Height = (sy == 2) ? 4 : 0;
					if (sx >= 1 && sx <= 3) sub.Kind = (sy == 2) ? Ground::ROCK : (sy == 1 ? Ground::TUNNEL : Ground::ROAD);
				}
			}
		}
		return ts;
	};
	for (int f = 0; f < 4; ++f) b.Shapes[static_cast<std::size_t>(200 + f)] = make_mouth(f);

	// 102: NarrowBridgeSet (1380..1415)
	Add_Set(b, 102, "NarrowBridge", 1380, 36, "NarrowBridgeSet");
	b.Shapes[1380] = high_head(3, 4, 0, -1);
	b.Shapes[1381] = high_head(2, 4, 1, -1);
	b.Shapes[1382] = Make_Box(2, 4, Ground::CLEAR, 0, 0);
	b.Shapes[1383] = high_head(4, 3, -1, 0);
	b.Shapes[1384] = high_head(4, 2, -1, 1);
	b.Shapes[1385] = Make_Box(4, 2, Ground::CLEAR, 0, 0);

	// 104: Narrow roads (1436..1454)
	int const nr_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_ROADS].FirstTile;
	Add_Set(b, HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_ROADS].Set, "NarrowRoads", nr_first, RMGRoads::MEETS);
	for (int p = 0; p < RMGRoads::MEETS; ++p) {
		int const ramp = RMGRoads::Is_Slope(p) ? (RMGRoads::Side_Of(p) == RMGRoads::WEST ? RAMP_WEST
			: RMGRoads::Side_Of(p) == RMGRoads::NORTH ? RAMP_NORTH
			: RMGRoads::Side_Of(p) == RMGRoads::EAST ? RAMP_EAST : RAMP_SOUTH) : 0;
		b.Shapes[static_cast<std::size_t>(nr_first + p)] = Make_Box(1, 1, Ground::ROAD, 0, ramp);
	}

	return b;
}

void Test_Standing_Ramp(Book const & book)
{
	Land land;
	land.Create(40, 40, "TEMPERATE", 0, 0);
	// Raise y <= 38 to height 1 for a clean 1-level step at y=38->39 around x=30..45.
	for (int y = 25; y <= 38; ++y) {
		for (int x = 25; x <= 55; ++x) {
			if (MapLand::Cell * c = land.Get(x, y)) c->Height = 1;
		}
	}

	Plan const ok = Ramp(land, book, 4, {40, 38}, 0);
	Check(ok.Can(), "slope works with empty standing");

	// Put a building on EVERY candidate patch cell so no inward/outward variant can dodge it.
	std::vector<Standing> bldg = {{"Structures", "0", "GAPOWR", {{40, 38}, {40, 39}}}};
	Plan const blocked_bldg = Ramp(land, book, 4, {40, 38}, 0, bldg);
	Check(!blocked_bldg.Can() && blocked_bldg.Why == "A building is in the way.", "slope refused for building");

	std::vector<Standing> unit = {{"Units", "0", "MMCH", {{40, 38}, {40, 39}}}};
	Plan const blocked_unit = Ramp(land, book, 4, {40, 38}, 0, unit);
	Check(!blocked_unit.Can() && blocked_unit.Why == "A unit is in the way.", "slope refused for unit");

	std::vector<Standing> tree = {{"Terrain", "40040", "TREE01", {{40, 38}, {40, 39}}}};
	Plan const blocked_tree = Ramp(land, book, 4, {40, 38}, 0, tree);
	Check(!blocked_tree.Can() && blocked_tree.Why == "A tree is in the way.", "slope refused for tree");
}

void Test_Standing_Road(Book const & book)
{
	Land land;
	land.Create(40, 40, "TEMPERATE", 0, 0);

	std::vector<Place> const way = {{35, 40}, {45, 40}};
	Plan const ok = Road(land, book, 3, way);
	Check(ok.Can(), "narrow road works with empty standing");

	Plan const b_unit = Road(land, book, 3, way, {{"Infantry", "1", "E1", {{40, 40}}}});
	Check(!b_unit.Can() && b_unit.Why == "A unit is in the way.", "road refused for unit");

	Plan const b_bldg = Road(land, book, 3, way, {{"Structures", "2", "GAPOWR", {{40, 40}, {41, 40}}}});
	Check(!b_bldg.Can() && b_bldg.Why == "A building is in the way.", "road refused for building");

	Plan const b_tree = Road(land, book, 3, way, {{"Terrain", "123", "TREE02", {{40, 40}}}});
	Check(!b_tree.Can() && b_tree.Why == "A tree is in the way.", "road refused for tree");

	// Apply road, then verify Clear_Road refuses when a unit stands on it and succeeds otherwise.
	Check(land.Apply(ok.Cells), "apply road");
	Plan const cl_blocked = Clear_Road(land, book, {40, 40}, {{"Units", "0", "MMCH", {{40, 40}}}});
	Check(!cl_blocked.Can() && cl_blocked.Why == "A unit is in the way.", "clear road refused for unit");

	Plan const cl_ok = Clear_Road(land, book, {40, 40}, {{"Units", "0", "MMCH", {{40, 42}}}});
	Check(cl_ok.Can(), "clear road succeeds when unit is elsewhere");
}

void Test_Standing_And_Huts_Bridge(Book const & book)
{
	// 1. Stock high bridge over a 4-level canyon.
	Land land;
	land.Create(40, 40, "TEMPERATE", 0, 4);
	for (int y = 25; y <= 55; ++y) {
		for (int x = 36; x <= 44; ++x) {
			if (MapLand::Cell * c = land.Get(x, y)) c->Height = 0;
		}
	}

	Plan const placed = Bridge(land, book, 0, {33, 40}, {47, 40}, true);
	Check(placed.Can() && placed.NewObjects.size() == 2, "stock high bridge places with 2 huts");

	// Block every candidate shift (y = 36..44) with a building across the near rim x=35.
	std::vector<Place> wall_cells;
	for (int y = 34; y <= 46; ++y) wall_cells.push_back({35, y});
	Plan const b_bldg = Bridge(land, book, 0, {33, 40}, {47, 40}, false, {{"Structures", "10", "GAPILE", wall_cells}});
	Check(!b_bldg.Can() && b_bldg.Why == "A building is in the way.", "high bridge refused for building");

	Plan const b_tree = Bridge(land, book, 0, {33, 40}, {47, 40}, false, {{"Terrain", "99", "TREE01", wall_cells}});
	Check(!b_tree.Can() && b_tree.Why == "A tree is in the way.", "high bridge refused for tree");

	// Block the first chosen hut cell: Bridge should still succeed and pick another cell for the hut!
	Place const first_hut = placed.NewObjects[0].At;
	Plan const dodged = Bridge(land, book, 0, {33, 40}, {47, 40}, true, {{"Terrain", "77", "TREE01", {first_hut}}});
	Check(dodged.Can() && dodged.NewObjects.size() == 2, "bridge dodges tree on first hut spot");
	Check(!(dodged.NewObjects[0].At == first_hut) && !(dodged.NewObjects[1].At == first_hut), "hut avoids occupied cell");

	// Apply bridge and verify Clear_Bridge removes both huts (including CTBHUT) and spares a distant hut!
	Check(land.Apply(placed.Cells), "apply stock bridge");
	std::vector<Standing> huts_standing = {
		{"Structures", "0", "CABHUT", {placed.NewObjects[0].At}},
		{"Structures", "1", "CTBHUT", {placed.NewObjects[1].At}},
		{"Structures", "2", "CABHUT", {{30, 30}}},	// unrelated distant hut
	};
	Plan const cleared = Clear_Bridge(land, book, {40, 40}, huts_standing);
	Check(cleared.Can(), "clear stock bridge succeeds with its huts");
	Check(cleared.GoneObjects.size() == 2, "clear stock bridge names both repair huts");
	Check(std::find(cleared.GoneObjects.begin(), cleared.GoneObjects.end(), GoneObject{"Structures", "0"}) != cleared.GoneObjects.end(), "gone hut 0");
	Check(std::find(cleared.GoneObjects.begin(), cleared.GoneObjects.end(), GoneObject{"Structures", "1"}) != cleared.GoneObjects.end(), "gone hut 1");
	Check(std::find(cleared.GoneObjects.begin(), cleared.GoneObjects.end(), GoneObject{"Structures", "2"}) == cleared.GoneObjects.end(), "distant hut spared");

	// Put a tank on the bridge deck: Clear_Bridge must refuse!
	huts_standing.push_back({"Units", "5", "MMCH", {{40, 40}}});
	Plan const cl_refused = Clear_Bridge(land, book, {40, 40}, huts_standing);
	Check(!cl_refused.Can() && cl_refused.Why == "A unit is in the way.", "clear bridge refused when tank is on deck");

	// 2. Low bridge over water with CABHUT.
	Land low_land;
	low_land.Create(40, 40, "TEMPERATE", 0, 0);
	for (int y = 30; y <= 50; ++y) {
		for (int x = 38; x <= 42; ++x) {
			if (MapLand::Cell * c = low_land.Get(x, y)) c->Tile = 1;
		}
	}
	Plan const low_ok = Bridge(low_land, book, 7, {36, 40}, {44, 40}, true);
	Check(low_ok.Can() && !low_ok.NewObjects.empty(), "low bridge places with hut");
	Check(low_land.Apply(low_ok.Cells), "apply low bridge");

	std::vector<Standing> low_huts;
	for (std::size_t i = 0; i < low_ok.NewObjects.size(); ++i) {
		low_huts.push_back({"Structures", std::to_string(i), "CABHUT", {low_ok.NewObjects[i].At}});
	}
	Plan const low_cl = Clear_Bridge(low_land, book, {40, 40}, low_huts);
	Check(low_cl.Can() && low_cl.GoneObjects.size() == low_ok.NewObjects.size(), "clear low bridge removes its huts");
}

void Test_Standing_Tunnel(Book const & book)
{
	Land land;
	land.Create(40, 40, "TEMPERATE", 0, 0);
	// Plateau x in [35..45], y in [30..50] at height 4.
	for (int y = 30; y <= 50; ++y) {
		for (int x = 35; x <= 45; ++x) {
			if (MapLand::Cell * c = land.Get(x, y)) c->Height = 4;
		}
	}

	Plan const m1 = Tunnel_Mouth(land, book, 0, {35, 40});
	Check(m1.Can(), "west mouth places cleanly");

	// Block the cliff band with a tree so all nearby shifts are blocked.
	std::vector<Place> cliff_band;
	for (int y = 36; y <= 44; ++y)
		for (int x = 33; x <= 36; ++x) cliff_band.push_back({x, y});
	Plan const m1_blocked = Tunnel_Mouth(land, book, 0, {35, 40}, {{"Terrain", "1", "TREE01", cliff_band}});
	Check(!m1_blocked.Can() && m1_blocked.Why == "A tree is in the way.", "tunnel mouth refused for tree");

	Plan const m2 = Tunnel_Mouth(land, book, 0, {45, 40});
	Check(m2.Can(), "east mouth places cleanly");
	Check(land.Apply(m1.Cells) && land.Apply(m2.Cells), "apply both mouths");

	// A building on top of the hill (x=40, y=40) must NOT block connecting the underground tube!
	Plan const t_ok = Tunnel(land, book, {{34, 40}, {46, 40}}, false, {{"Structures", "0", "GAPOWR", {{40, 40}}}});
	Check(t_ok.Can() && !t_ok.NewTubes.empty(), "underground tunnel ignores building on plateau above");

	// A unit right on the tunnel mouth lane DOES block connecting it.
	Place const lane = t_ok.NewTubes[0].Enter;
	Plan const t_blocked = Tunnel(land, book, {{34, 40}, {46, 40}}, false, {{"Units", "0", "MMCH", {lane}}});
	Check(!t_blocked.Can() && t_blocked.Why == "A unit is in the way.", "tunnel refused when unit sits on mouth lane");

	// Clear_Tunnel works with standing list passed.
	land.Tubes() = t_ok.NewTubes;
	Plan const t_cl = Clear_Tunnel(land, book, lane, {{"Structures", "0", "GAPOWR", {{40, 40}}}});
	Check(t_cl.Can() && t_cl.GoneTubes.size() == t_ok.NewTubes.size(), "clear tunnel succeeds with standing list");
}

} // namespace

int main()
{
	Book const book = Make_Book();
	Test_Standing_Ramp(book);
	Test_Standing_Road(book);
	Test_Standing_And_Huts_Bridge(book);
	Test_Standing_Tunnel(book);
	if (Failed > 0) {
		std::fprintf(stderr, "planstandingtest: %d failure(s)\n", Failed);
		return 1;
	}
	std::printf("planstandingtest: all passed\n");
	return 0;
}
