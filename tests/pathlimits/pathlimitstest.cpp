/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The limits of a path search by map size, and a search over a synthetic map of 499 by 500 cells that needs them.

#include "pathlimits.h"

#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <queue>
#include <utility>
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


struct Found
{
	bool IsFound = false;
	int Loops = 0;
	int Nodes = 0;
	int Length = 0;
	int Corridor = 0;		// Two by two blocks along the route.
};


// The cell search of AStarClass::Find_Path_Regular without its game rules: the straight distance as the estimate, a cell
// entered once, and the pool and loop limits. wall() tells the blocked cells.
template<typename Wall>
Found Search(int width, int height, int fx, int fy, int tx, int ty, PathLimits::Limits const & limits, Wall wall)
{
	int const stride = width + height + 1;
	std::vector<int> parent((size_t)stride * stride, INT_MIN);
	std::vector<float> cost((size_t)stride * stride, 0.0f);
	std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> open;
	auto on_map = [&](int x, int y) {
		return(x + y > width && x - y < width && y - x < width && x + y <= width + 2 * height);
	};
	Found found;
	int const start = fy * stride + fx;
	int const goal = ty * stride + tx;
	parent[start] = -1;
	open.emplace(0.0f, start);
	found.Nodes = 1;
	while (!open.empty() && found.Loops < limits.MaxLoops) {
		int const at = open.top().second;
		if (at == goal) {
			found.IsFound = !(limits.IsRouteLost && found.Loops == 10000);
			break;
		}
		open.pop();
		int const x = at % stride;
		int const y = at / stride;
		for (int face = 0; face < 9; face++) {
			int const nx = x + face % 3 - 1;
			int const ny = y + face / 3 - 1;
			if (!on_map(nx, ny) || wall(nx, ny)) {
				continue;
			}
			int const to = ny * stride + nx;
			if (parent[to] != INT_MIN || found.Nodes >= limits.Nodes || found.Nodes >= limits.OpenNodes) {
				continue;
			}
			found.Nodes++;
			parent[to] = at;
			cost[to] = cost[at] + 1.0f + 0.001f * (float)face;
			open.emplace(cost[to] + (float)std::hypot(nx - tx, ny - ty), to);
		}
		found.Loops++;
	}
	if (found.IsFound) {
		int block = -1;
		for (int at = goal; at != -1; at = parent[at]) {
			int const here = at / stride / 2 * stride + at % stride / 2;
			found.Corridor += here != block ? 1 : 0;
			block = here;
			found.Length++;
		}
	}
	return(found);
}

}


int main()
{
	PathLimits::Limits const old = {500, 10000, 131072, 65536, 65527, true};
	Check(PathLimits::For_Map(0, 0) == old && PathLimits::For_Map(255, 256) == old && PathLimits::For_Map(510, 1) == old,
		"maps up to a sum of 511 keep the original's limits");
	bool holds = true;
	for (int width = 1; width < 999; width++) {
		for (int height = std::max(1, 512 - width); height <= 999 - width; height++) {
			PathLimits::Limits const limits = PathLimits::For_Map(width, height);
			int const cells = height * (2 * width - 1);
			holds = holds && !limits.IsRouteLost && limits.Corridor <= PathLimits::CORRIDOR_MAX && limits.Nodes >= cells && limits.OpenNodes >= cells
				&& limits.MaxLoops >= cells && limits.MaxLoops < limits.OpenNodes && limits.OpenNodes <= limits.Nodes && limits.Nodes >= old.OpenNodes;
		}
	}
	Check(holds, "every larger map has room for each of its cells");

	// A corridor of three subzones in a list where an earlier, longer one left 40 and 50 behind.
	int const corridor[] = {10, 20, 30, 40, 50};
	Check(PathLimits::Is_Next_In_Corridor(corridor, 3, 0, 20) && PathLimits::Is_Next_In_Corridor(corridor, 3, 1, 30),
		"the search advances along the corridor");
	Check(!PathLimits::Is_Next_In_Corridor(corridor, 3, 0, 30) && !PathLimits::Is_Next_In_Corridor(corridor, 3, 2, 40)
		&& !PathLimits::Is_Next_In_Corridor(corridor, 1, 0, 20) && !PathLimits::Is_Next_In_Corridor(corridor, 5, 4, 0),
		"it does not advance past the corridor's end into what an earlier search left");

	int const w = 499;
	int const h = 500;
	PathLimits::Limits const large = PathLimits::For_Map(w, h);
	auto open_ground = [](int, int) {return(false);};
	// Two walls across the map with a gap at opposite ends make the route cross it three times.
	auto walls = [](int x, int y) {
		int const across = x - y;
		int const along = x + y;
		return((along >= 850 && along <= 851 && across < 330) || (along >= 1150 && along <= 1151 && across > -330));
	};
	// The far corners of the map in cells: the top and the bottom one.
	Found const straight = Search(w, h, 251, 250, 748, 748, large, open_ground);
	Found const detour = Search(w, h, 251, 250, 748, 748, large, walls);
	Found const detour_old = Search(w, h, 251, 250, 748, 748, old, walls);
	std::printf("straight: %d loops, %d cells, corridor %d; detour: %d loops, %d nodes, %d cells, corridor %d\n",
		straight.Loops, straight.Length, straight.Corridor, detour.Loops, detour.Nodes, detour.Length, detour.Corridor);
	Check(straight.IsFound && straight.Length == 499, "a route from the top to the bottom corner is found");
	Check(detour.IsFound && detour.Length < 2000 && detour.Corridor <= large.Corridor, "a route with two detours is found within the limits");
	Check(detour.Loops > old.MaxLoops && !detour_old.IsFound, "the original's limits lose that route");
	Check(detour.Corridor > 0 && large.Corridor >= 999, "the corridor holds a route straight along the longest side");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
