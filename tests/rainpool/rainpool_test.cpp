/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Rain pools (rainpool.h): where water gathers, and how the pools fill and drain.

#include "rainpool.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Grid
{
	static constexpr int N = 16;
	std::vector<uint8_t> Kinds = std::vector<uint8_t>(size_t(N) * N, RainPool::KIND_GROUND);
	std::vector<int8_t> Heights = std::vector<int8_t>(size_t(N) * N, 0);

	void Height(int x, int y, int h) { Heights[size_t(x) + size_t(y) * N] = int8_t(h); }
	void Kind(int x, int y, uint8_t k) { Kinds[size_t(x) + size_t(y) * N] = k; }
	int Value(int x, int y) const { return RainPool::Potential(Kinds.data(), Heights.data(), N, x, y); }
};

void Test_Where(void)
{
	Grid flat;
	Check(flat.Value(8, 8) == 0, "level ground far from anything holds no pool");
	Check(flat.Value(0, 0) == 0 && flat.Value(15, 15) == 0, "the map's corner reads its missing neighbours as level");
	Check(flat.Value(-1, 3) == 0 && flat.Value(3, 16) == 0, "a cell off the grid is 0");

	Grid cliff;
	for (int y = 0; y < Grid::N; ++y) {
		for (int x = 0; x < 6; ++x) {
			cliff.Height(x, y, 4);
		}
	}
	int const foot = cliff.Value(6, 8);
	int const near = cliff.Value(8, 8);
	int const far = cliff.Value(12, 8);
	Check(foot > 150, "the cell at a cliff's foot pools");
	Check(near > 0 && near <= foot, "the hollow fades away from the foot");
	Check(far == 0, "six cells from the foot nothing pools");
	Check(near > int(RainPool::SPREAD * float(foot)) - 80, "the cell beside a hollow takes a share of it");
	Check(cliff.Value(5, 8) == 0, "the cell on the cliff's edge does not pool");
	Check(cliff.Value(2, 8) == 0, "the plateau does not pool");

	Grid ledge = cliff;
	for (int y = 0; y < Grid::N; ++y) {
		for (int x = 7; x < Grid::N; ++x) {
			ledge.Height(x, y, -4);
		}
	}
	Check(ledge.Value(6, 8) < foot / 2, "a ledge with a drop on its other side pools far less than a foot");

	Grid pit;
	for (int y = 0; y < Grid::N; ++y) {
		for (int x = 0; x < Grid::N; ++x) {
			pit.Height(x, y, 1);
		}
	}
	pit.Height(8, 8, 0);
	Check(pit.Value(8, 8) == 255, "a pit one level deep is full");
	Check(pit.Value(8, 7) == 0, "the rim of the pit is not");

	Grid kinds = cliff;
	kinds.Kind(6, 8, RainPool::KIND_NONE);
	Check(kinds.Value(6, 8) == 0, "grass, slopes, pavement and Tiberium ground never pool, hollow or not");

	Grid road;
	road.Kind(8, 8, RainPool::KIND_DIRT_ROAD);
	Check(road.Value(8, 8) == int(RainPool::ROAD_BASE * 255.0f + 0.5f), "a dirt road on level ground holds its base value");
	Check(road.Value(8, 9) == 0, "the ground beside a level road holds nothing");
	Grid low_road = cliff;
	low_road.Kind(6, 8, RainPool::KIND_DIRT_ROAD);
	Check(low_road.Value(6, 8) == foot, "a dirt road in a hollow takes the hollow's larger value");

	Grid hole;
	hole.Height(9, 8, RainPool::NO_HEIGHT);
	Check(hole.Value(8, 8) == 0, "a neighbour off the map counts as level");
	Check(hole.Value(9, 8) == 0, "a cell off the map holds nothing");
}

void Test_Level(void)
{
	using namespace RainPool;
	Check(Target(1.0f, 0.41f) == 0.0f, "light rain fills no pools however wet the ground");
	Check(Target(1.0f, 1.0f) == 1.0f, "a downpour on soaked ground fills them");
	Check(Target(0.2f, 1.0f) == 0.0f, "a downpour on ground that is still dry does not yet");
	Check(Target(1.0f, 0.7f) > 0.0f && Target(1.0f, 0.7f) < 1.0f, "moderate rain fills them in part");

	Easer e;
	Step(e, 1.0f, 1.0f, 100);
	Check(e.Level == 1.0f, "the first step (a new game or a load) starts at the target");
	Step(e, 1.0f, 0.0f, 100);
	Check(e.Level == 1.0f, "a second step in the same frame changes nothing (paused)");
	Step(e, 1.0f, 0.0f, 100 + int(FALL_FRAMES) / 2);
	Step(e, 1.0f, 0.0f, 100 + int(FALL_FRAMES));
	Check(std::fabs(e.Level - std::exp(-1.0f)) < 0.01f, "after the rain the pools drain by 1/e in the fall time");
	float const before = e.Level;
	Step(e, 0.5f, 0.0f, 101 + int(FALL_FRAMES));
	Check(e.Level < before && e.Level <= Smooth(WET_LO, WET_HI, 0.5f), "drying ground caps the level");
	Step(e, 0.0f, 0.0f, 200 + int(FALL_FRAMES));
	Check(e.Level == 0.0f, "dry ground holds nothing");
	Step(e, 1.0f, 1.0f, 200 + int(FALL_FRAMES) + JUMP_FRAMES);
	Check(e.Level == 1.0f, "a jump of the clock restarts at the target");

	Easer f;
	Step(f, 1.0f, 0.0f, 10);
	Step(f, 1.0f, 1.0f, 10 + int(RISE_FRAMES));
	Check(std::fabs(f.Level - (1.0f - std::exp(-1.0f))) < 0.01f, "pools fill by 1 - 1/e in the rise time");
	Step(f, 1.0f, 1.0f, 5);
	Check(f.Level == 1.0f, "a clock that goes back restarts at the target");

	Check(Level_Step(0.0f) == 0 && Level_Step(1.0f) == LEVEL_STEPS && Level_Step(2.0f) == LEVEL_STEPS, "the level maps to whole steps");
	Check(Field_Value(200, 0) == 0 && Field_Value(200, LEVEL_STEPS) == 200, "the field holds the potential times the level");
	Check(Field_Value(200, LEVEL_STEPS / 2) == 100, "half full is half the potential");
	bool rising = true;
	for (int s = 1; s <= LEVEL_STEPS; ++s) {
		rising = rising && Field_Value(255, s) >= Field_Value(255, s - 1);
	}
	Check(rising, "the field value never falls as the level rises");
}

}	// namespace


int main(void)
{
	Test_Where();
	Test_Level();
	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
