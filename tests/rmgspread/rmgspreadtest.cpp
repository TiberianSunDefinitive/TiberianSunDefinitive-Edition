/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies that the random map generator's lake node arrays hold every node a lake spread can
// write, where the arrays of 26.12.16 (max(2 * spread_limit + 2, 100)) did not.

#include "rmgspread.h"

#include <cstdint>
#include <cstdio>
#include <queue>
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

struct Node
{
	int X;
	int Y;
	std::uint32_t Score;
	bool operator>(Node const & other) const { return(Score > other.Score); }
};

std::uint32_t Next(std::uint32_t & state)
{
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return(state);
}

/*
 * Models Seed_Lake's spread on open ground: take the lowest scoring queued cell, queue each of
 * its four neighbours not queued before, stop after 'steps' cells. Returns the nodes written.
 */
int Lake_Spread_Nodes(int steps, std::uint32_t seed)
{
	int const size = 2 * steps + 3;
	std::vector<char> queued(static_cast<size_t>(size) * static_cast<size_t>(size), 0);
	std::priority_queue<Node, std::vector<Node>, std::greater<Node>> queue;
	std::uint32_t state = seed | 1u;
	int const centre = size / 2;
	queue.push({centre, centre, 0});
	queued[centre * size + centre] = 1;
	int nodes = 1;
	static int const dx[4] = {0, 1, 0, -1};
	static int const dy[4] = {-1, 0, 1, 0};
	for (int step = 0; step < steps && !queue.empty(); step++) {
		Node const node = queue.top();
		queue.pop();
		for (int dir = 0; dir < 4; dir++) {
			int const x = node.X + dx[dir];
			int const y = node.Y + dy[dir];
			if (queued[y * size + x]) continue;
			queued[y * size + x] = 1;
			queue.push({x, y, Next(state)});
			nodes++;
		}
	}
	return(nodes);
}

}


int main()
{
	Check(RMGSpread::Node_Bound(76, 4) == 305, "76 cells in four directions write at most 305 nodes");
	Check(RMGSpread::Node_Bound(400, 8) == 3201, "400 cells in eight directions write at most 3201 nodes");
	Check(RMGSpread::Node_Bound(-5, 4) == 1, "a spread that takes nothing writes only its seed");

	for (int spread_limit = 1; spread_limit <= 2000; spread_limit++) {
		int const old_size = std::max(2 * spread_limit + 2, 100);
		if (RMGSpread::Lake_Nodes(spread_limit) < old_size || RMGSpread::Arctic_Lake_Nodes(spread_limit) < old_size) {
			Check(false, "the new lake arrays are never smaller than the old ones");
			break;
		}
		if (RMGSpread::Lake_Nodes(spread_limit) < RMGSpread::Node_Bound(200, 4)) {
			Check(false, "a lake array holds a 200-step swamp");
			break;
		}
	}

	// With symmetry the lake budget may be 38..75 cells, yet the spread still takes 75 or 76.
	int old_overruns = 0;
	int new_overruns = 0;
	int most = 0;
	for (int spread_limit = 38; spread_limit <= 75; spread_limit++) {
		for (std::uint32_t seed = 1; seed <= 200; seed++) {
			int const nodes = Lake_Spread_Nodes(76, seed * 2654435761u + spread_limit);
			most = std::max(most, nodes);
			if (nodes > std::max(2 * spread_limit + 2, 100)) old_overruns++;
			if (nodes > RMGSpread::Lake_Nodes(spread_limit) || nodes > RMGSpread::Arctic_Lake_Nodes(spread_limit)) new_overruns++;
		}
	}
	std::printf("  76-step spreads: most nodes %d, over the 26.12.16 array %d of 7600\n", most, old_overruns);
	Check(old_overruns > 0, "the 26.12.16 lake array overruns on small symmetric budgets");
	Check(new_overruns == 0, "the lake arrays hold every 76-step spread");

	std::printf("%s\n", Failures == 0 ? "All rmgspread checks passed." : "rmgspread checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
