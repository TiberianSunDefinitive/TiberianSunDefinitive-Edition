/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tibmodelsmath.h"

#include <cmath>
#include <cstdio>
#include <vector>

int TibField_Tests(void)
{
	using namespace TibModelsMath;
	int failed = 0;
	auto check = [&](bool ok, char const * what) {
		if (!ok) { ++failed; std::printf("Tiberium field: %s\n", what); }
	};
	auto near_to = [](float a, float b) { return std::fabs(a - b) < 0.001f; };

	// The look of a cell: always the same, spread evenly, seldom that of its neighbour.
	for (int variants : { 4, 2 }) {
		int seen[4] = {}, turns[4] = {}, same = 0;
		bool steady = true;
		for (int y = 0; y < 128; ++y) {
			for (int x = 0; x < 128; ++x) {
				Look const a = Look_Of(x, y, variants);
				Look const b = Look_Of(x, y, variants);
				steady = steady && a.Variant == b.Variant && a.Turn == b.Turn && a.Variant >= 0 && a.Variant < variants && a.Turn >= 0 && a.Turn < 4;
				++seen[a.Variant & 3];
				++turns[a.Turn & 3];
				Look const right = Look_Of(x + 1, y, variants);
				same += right.Variant == a.Variant && right.Turn == a.Turn;
			}
		}
		check(steady, "look stays and is in range");
		bool even = true;
		for (int i = 0; i < 4; ++i) {
			even = even && seen[i] == (i < variants ? 128 * 128 / variants : 0) && std::abs(turns[i] - 4096) < 350;
		}
		check(even, "looks spread evenly");
		check(same < 128 * 128 * (variants == 4 ? 6 : 14) / 100, "neighbours seldom alike");
	}

	// Growth: starts where it is told, takes its time, begins again from what is shown.
	Growth way;
	way.Set(4.0f);
	way.Aim(4.0f, 10.0);
	check(way.At(10.0) == 4.0f && way.At(500.0) == 4.0f, "a stage stays");
	way.Aim(5.0f, 20.0);
	check(near_to(way.At(20.0), 4.0f) && near_to(way.At(20.3), 4.5f), "growing");
	float const midway = way.At(20.3);
	way.Aim(3.0f, 20.3);
	check(near_to(way.At(20.3), midway), "no step when the aim changes");
	float before = way.At(20.3);
	bool falling = true;
	for (double t = 20.3; t < 21.0; t += 0.05) {
		float const now = way.At(t);
		falling = falling && now <= before + 0.0001f;
		before = now;
	}
	check(falling && before == 3.0f, "harvested without a rise");
	way.Aim(6.0f, 30.0);
	check(way.At(2.0) == 6.0f, "a clock that went back ends the way");
	Growth fresh;
	fresh.Aim(0.0f, 1.0);
	check(fresh.At(1.0) == NOTHING && fresh.At(1.3) > NOTHING && fresh.At(1.3) < 0.0f && fresh.At(1.7) == 0.0f, "a new cell comes out of the ground");

	// Pieces.
	check(Piece_Out(0.0f, 0.0f) == 1.0f && Piece_Out(0.0f, 1.0f) == 0.0f && Piece_Out(3.5f, 4.0f) == 0.5f && Piece_Out(11.0f, 11.0f) == 1.0f
		&& Piece_Out(NOTHING, 0.0f) == 0.0f, "pieces of a stage");
	check(Last_Stage(NOTHING) == -1 && Last_Stage(-0.5f) == 0 && Last_Stage(0.0f) == 0 && Last_Stage(3.2f) == 4 && Last_Stage(11.0f) == 11, "last stage");

	// The ground: level without a ramp, whole at the corners and with its neighbour along an edge.
	for (int ramp = 0; ramp < RampCorners::COUNT; ++ramp) {
		float c[4];
		Corners(ramp, c);
		float const h = 0.5f * CELL_SIDE;
		check(near_to(Ground(c, -h, h), c[0]) && near_to(Ground(c, h, h), c[1]) && near_to(Ground(c, h, -h), c[2]) && near_to(Ground(c, -h, -h), c[3]), "ramp corners");
		check(near_to(Ground(c, h, 0.0f), 0.5f * (c[1] + c[2])) && near_to(Ground(c, 3.0f * h, 0.0f), Ground(c, h, 0.0f)), "ramp edge");
		check(ramp != 0 || (c[0] == 0.0f && c[1] == 0.0f && c[2] == 0.0f && c[3] == 0.0f), "level ground");
	}

	// Quarter turns stay on the grid; four make a whole one.
	float x = 3.0f, y = 5.0f;
	Turn(1, x, y);
	check(x == -5.0f && y == 3.0f, "quarter turn");
	Turn(3, x, y);
	check(x == 3.0f && y == 5.0f, "and back");
	float a = 3.0f, b = 5.0f;
	Turn(2, a, b);
	check(a == -3.0f && b == -5.0f, "half turn");

	// The screen: a cell is 48 by 24 px, a level 12 px, and the shadow falls the way it is asked to.
	float sx, sy;
	To_Screen(0.5f * CELL_SIDE, 0.5f * CELL_SIDE, 0.0f, sx, sy);
	check(near_to(sx, 24.0f) && near_to(sy, 0.0f), "right corner of a cell");
	To_Screen(0.5f * CELL_SIDE, -0.5f * CELL_SIDE, 0.0f, sx, sy);
	check(near_to(sx, 0.0f) && near_to(sy, 12.0f), "front corner of a cell");
	To_Screen(0.0f, 0.0f, LEVEL_RISE, sx, sy);
	check(near_to(sy, -12.0f), "a height level");
	float shadow[2];
	Shadow_Way(0.8f, 0.6f, 0.3f, shadow);
	To_Screen(shadow[0], shadow[1], 0.0f, sx, sy);
	check(near_to(sx, 0.86602540f * 0.8f * 0.6f) && near_to(sy, 0.86602540f * 0.8f * 0.3f), "shadow on the screen");

	// Depth: nearer rows and higher places are nearer, the shadow of level ground lies under its own crystals.
	check(Depth_Key(-2, 101.0f, 0.0f) < Depth_Key(-2, 100.0f, 0.0f) && Depth_Key(-2, 100.9f, 0.0f) == Depth_Key(-2, 100.0f, 0.0f)
		&& Depth_Key(-2, 100.0f, 5.0f) < Depth_Key(-2, 100.0f, 0.0f), "depth keys");

	// Levels of detail: whole outside the bands, two halves inside them, the nearest for a missing one.
	LevelShare share[2];
	check(Levels_At(1.0f, 7u, share) == 1 && share[0].Level == LEVEL_FAR && share[0].Dither == 0.0f, "far");
	check(Levels_At(2.0f, 7u, share) == 1 && share[0].Level == LEVEL_LOW, "low");
	check(Levels_At(4.0f, 7u, share) == 1 && share[0].Level == LEVEL_NEAR, "near");
	check(Levels_At(1.5f, 7u, share) == 2 && share[0].Level == LEVEL_FAR && share[1].Level == LEVEL_LOW && share[0].Dither == -share[1].Dither && share[1].Dither > 0.0f, "far to low");
	check(Levels_At(2.75f, 7u, share) == 2 && share[0].Level == LEVEL_LOW && share[1].Level == LEVEL_NEAR, "low to near");
	check(Levels_At(1.0f, 4u, share) == 1 && share[0].Level == LEVEL_NEAR && Levels_At(1.5f, 4u, share) == 1 && share[0].Dither == 0.0f, "only one level");
	check(Levels_At(1.5f, 0u, share) == 0, "no level");
	bool never_empty = true;
	for (unsigned have = 1; have < 8u; ++have) {
		for (float zoom = 0.25f; zoom < 8.0f; zoom += 0.01f) {
			int const n = Levels_At(zoom, have, share);
			never_empty = never_empty && n >= 1;
			for (int i = 0; i < n; ++i) {
				never_empty = never_empty && ((have >> share[i].Level) & 1u) != 0u;
			}
		}
	}
	check(never_empty, "a loaded level at every zoom");

	// The files' stages.
	uint32_t count[STAGES];
	auto counted = [&](std::vector<int> const & stages) {
		return(Count_Stages(uint32_t(stages.size()), [&](uint32_t i) { return(stages[i]); }, count));
	};
	check(counted({ 0, 0, 0, 0, 0, 0, 2, 2, 2, 11, 11, 11 }) && count[0] == 6 && count[1] == 6 && count[2] == 9 && count[10] == 9 && count[11] == 12, "stages counted");
	check(!counted({ 0, 0, 0, 0, 0, 0 }), "a file without stages");
	check(!counted({ 3, 3, 3, 1, 1, 1 }), "stages out of order");
	check(!counted({ 0, 0, 0, 12, 12, 12 }), "a stage too many");
	check(!counted({ 0, 0, 0, 1, 2, 1 }), "a triangle across stages");
	return(failed);
}
