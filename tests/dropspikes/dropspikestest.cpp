/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Orbital Drop places the same number of starting Tiberium Spikes near every bay, on ground the
// bay's soldiers walk to, at about the same path distance, and contested ones fairly.

#include "dropspikes.h"

#include <cstdio>
#include <cstdlib>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// Open, level, buildable ground everywhere.
DropSpikes::GridType Open_Grid(int width, int height)
{
	DropSpikes::GridType grid;
	grid.Resize(width, height);
	for (size_t index = 0; index < grid.Walk.size(); index++) {
		grid.Walk[index] = 1;
		grid.Site[index] = 1;
	}
	return(grid);
}


void Fill(DropSpikes::GridType & grid, int x0, int y0, int x1, int y1, int walk, int level, int ramp, int site)
{
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			if (!grid.Inside(x, y)) continue;
			int const index = grid.Index(x, y);
			grid.Walk[index] = (unsigned char)walk;
			grid.Level[index] = (signed char)level;
			grid.Ramp[index] = (unsigned char)ramp;
			grid.Site[index] = (unsigned char)site;
		}
	}
}


std::vector<std::vector<int>> Distances(DropSpikes::GridType const & grid, std::vector<int> const & origins)
{
	std::vector<std::vector<int>> dist;
	for (int origin : origins) {
		dist.push_back(DropSpikes::Path_Distances(grid, origin));
	}
	return(dist);
}


int Count_For(DropSpikes::HomeResultType const & result, int house)
{
	int count = 0;
	for (DropSpikes::PickType const & pick : result.Picks) {
		if (pick.House == house) count++;
	}
	return(count);
}


bool Same_Picks(DropSpikes::HomeResultType const & a, DropSpikes::HomeResultType const & b)
{
	if (a.Picks.size() != b.Picks.size() || a.Target != b.Target || a.Relax != b.Relax) return(false);
	for (size_t index = 0; index < a.Picks.size(); index++) {
		if (a.Picks[index].House != b.Picks[index].House || a.Picks[index].Site != b.Picks[index].Site) return(false);
	}
	return(true);
}

}


int main()
{
	DropSpikes::RulesType rules;

	// The step rule.
	{
		DropSpikes::GridType grid = Open_Grid(4, 1);
		grid.Level[1] = 1;
		Check(!DropSpikes::Can_Step(grid, 0, 1), "one level up from flat ground is a cliff");
		grid.Ramp[0] = 1;
		Check(DropSpikes::Can_Step(grid, 0, 1), "one level up from a slope is a climb");
		Check(DropSpikes::Can_Step(grid, 1, 0), "one level down onto a slope is a climb");
		grid.Level[2] = 3;
		grid.Ramp[1] = 1;
		Check(!DropSpikes::Can_Step(grid, 1, 2), "two levels is a cliff even from a slope");
		grid.Walk[3] = 0;
		grid.Level[3] = 3;
		Check(!DropSpikes::Can_Step(grid, 2, 3), "rock or water is never stepped on");
	}

	// Two bays facing each other on open ground get the same spikes at the same distance.
	{
		DropSpikes::GridType grid = Open_Grid(80, 40);
		std::vector<int> origins = {grid.Index(10, 20), grid.Index(69, 20)};
		auto dist = Distances(grid, origins);
		auto result = DropSpikes::Pick_Home_Sites(grid, dist, rules);
		Check(result.PerHouse == 2 && Count_For(result, 0) == 2 && Count_For(result, 1) == 2, "open ground: two spikes each");
		Check(result.Relax == 0, "open ground: the rules as given");
		bool band = true;
		bool equal = true;
		for (DropSpikes::PickType const & pick : result.Picks) {
			band = band && pick.Path >= rules.MinPath && pick.Path <= rules.MaxPath;
			equal = equal && pick.Path == result.Target;
		}
		Check(band, "open ground: every spike within the path band");
		Check(equal, "open ground: every spike at the shared distance");
		bool own_side = true;
		for (DropSpikes::PickType const & pick : result.Picks) {
			int const x = pick.Site % grid.Width;
			own_side = own_side && (pick.House == 0 ? x < 40 : x >= 40);
		}
		Check(own_side, "open ground: each spike on its own bay's side");
		Check(Same_Picks(result, DropSpikes::Pick_Home_Sites(grid, dist, rules)), "the same map gives the same spikes");
	}

	// A plateau beside the bay with no slope up to it is never chosen.
	{
		DropSpikes::GridType grid = Open_Grid(60, 60);
		Fill(grid, 0, 0, 59, 59, 1, 4, 0, 1);
		Fill(grid, 20, 20, 39, 39, 1, 0, 0, 1);		// The bay's basin, four levels below.
		Fill(grid, 19, 19, 40, 19, 0, 2, 0, 0);		// Cliff faces around it.
		Fill(grid, 19, 40, 40, 40, 0, 2, 0, 0);
		Fill(grid, 19, 19, 19, 40, 0, 2, 0, 0);
		Fill(grid, 40, 19, 40, 40, 0, 2, 0, 0);
		std::vector<int> origins = {grid.Index(23, 23)};
		auto dist = Distances(grid, origins);
		Check(dist[0][grid.Index(10, 10)] < 0, "cliff: the plateau is out of reach");
		auto result = DropSpikes::Pick_Home_Sites(grid, dist, rules);
		bool low = Count_For(result, 0) == 2;
		for (DropSpikes::PickType const & pick : result.Picks) {
			low = low && grid.Level[pick.Site] == 0;
		}
		Check(low, "cliff: both spikes in the bay's basin");
	}

	// A slope makes the plateau reachable, and the path distance counts the way round.
	{
		DropSpikes::GridType grid = Open_Grid(40, 20);
		Fill(grid, 20, 0, 39, 19, 1, 1, 0, 1);		// One level higher to the east.
		Fill(grid, 19, 0, 19, 19, 0, 0, 0, 0);		// A wall of rock between.
		Fill(grid, 19, 18, 19, 19, 1, 0, 1, 0);		// A slope at the south end.
		std::vector<int> origins = {grid.Index(17, 2)};
		auto dist = Distances(grid, origins);
		int const across = dist[0][grid.Index(21, 2)];
		Check(across > 16, "slope: the high ground is reached the long way round");
	}

	// Water between the bay and good ground: the spikes stay on the bay's shore.
	{
		DropSpikes::GridType grid = Open_Grid(60, 30);
		Fill(grid, 30, 0, 32, 29, 0, 0, 0, 0);		// A river.
		std::vector<int> origins = {grid.Index(28, 15)};
		auto dist = Distances(grid, origins);
		auto result = DropSpikes::Pick_Home_Sites(grid, dist, rules);
		bool shore = Count_For(result, 0) == 2;
		for (DropSpikes::PickType const & pick : result.Picks) {
			shore = shore && pick.Site % grid.Width < 30;
		}
		Check(shore, "water: both spikes on the bay's own shore");
	}

	// One bay has room only farther out: the other aims at the same distance.
	{
		DropSpikes::GridType grid = Open_Grid(100, 40);
		Fill(grid, 70, 10, 99, 30, 1, 0, 0, 0);		// No buildable ground near the east bay.
		std::vector<int> origins = {grid.Index(10, 20), grid.Index(89, 20)};
		auto dist = Distances(grid, origins);
		auto result = DropSpikes::Pick_Home_Sites(grid, dist, rules);
		Check(Count_For(result, 0) == Count_For(result, 1) && result.PerHouse == 2, "uneven room: the same number each");
		int spread = 0;
		for (DropSpikes::PickType const & pick : result.Picks) {
			spread = std::max(spread, std::abs(pick.Path - result.Target));
		}
		Check(spread <= 1, "uneven room: every spike at about the shared distance");
		Check(result.Target > rules.MinPath, "uneven room: the cramped bay sets the distance");
	}

	// A bay boxed in with room for one spike: every house gets one.
	{
		DropSpikes::GridType grid = Open_Grid(80, 40);
		Fill(grid, 0, 0, 20, 39, 0, 0, 0, 0);
		Fill(grid, 5, 15, 16, 22, 1, 0, 0, 0);		// A small pocket around the west bay.
		Fill(grid, 12, 17, 13, 18, 1, 0, 0, 1);		// One place to build in it.
		std::vector<int> origins = {grid.Index(6, 18), grid.Index(69, 20)};
		auto dist = Distances(grid, origins);
		auto result = DropSpikes::Pick_Home_Sites(grid, dist, rules);
		Check(result.PerHouse == 1 && Count_For(result, 0) == 1 && Count_For(result, 1) == 1, "cramped: one spike each");
		Check(result.Relax > 0, "cramped: looser rules were needed");
	}

	// Contested spikes: the two bays reach them about equally, and they keep clear of both.
	{
		DropSpikes::GridType grid = Open_Grid(120, 40);
		std::vector<int> origins = {grid.Index(10, 20), grid.Index(109, 20)};
		auto dist = Distances(grid, origins);
		auto home = DropSpikes::Pick_Home_Sites(grid, dist, rules);
		bool strict = false;
		auto contested = DropSpikes::Pick_Contested_Sites(grid, dist, rules, 1, 8, rules.MaxPath + 2, home.Picks, strict);
		Check(contested.size() == 1 && strict, "contested: one fair site");
		if (!contested.empty()) {
			int const a = DropSpikes::Site_Path(grid, dist[0], rules, contested[0].Site, false);
			int const b = DropSpikes::Site_Path(grid, dist[1], rules, contested[0].Site, false);
			Check(std::abs(a - b) <= RMGTech::Tolerance(std::max(a, b)), "contested: the two bays reach it about equally");
			Check(std::min(a, b) >= RMGTech::START_CLEAR_PATH, "contested: well clear of both bays");
		}
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
