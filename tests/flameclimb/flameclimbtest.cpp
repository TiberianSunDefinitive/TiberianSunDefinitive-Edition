/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A flame stream particle climbs a ramp and dies against a cliff (flameclimb.h, ParticleClass::Fire_Motion_AI).

#include "flameclimb.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

namespace
{
	constexpr int LEVEL = 104;	// LEVEL_LEPTON_H
	constexpr int CELL = 256;	// CELL_LEPTON_W

	// A row of cells along the map's x axis: each a height level and whether it is a ramp rising one level with x
	// (ramp type 1 of CellClass::Get_Height).
	struct Ground
	{
		int Level[8];
		bool Ramp[8];

		int Height(int x) const
		{
			int const c = x / CELL;
			int h = Level[c] * LEVEL;
			if (Ramp[c]) {
				h += (x & (CELL - 1)) * LEVEL / CELL;
			}
			return(h);
		}
	};

	// Three ramp cells climb three levels between flat ground and a plateau.
	constexpr Ground SLOPE = {{0, 0, 0, 1, 2, 3, 3, 3}, {false, false, true, true, true, false, false, false}};
	// The same plateau behind a cliff: three levels at one cell edge.
	constexpr Ground CLIFF = {{0, 0, 0, 0, 0, 3, 3, 3}, {false, false, false, false, false, false, false, false}};
	// A single level step without a ramp.
	constexpr Ground STEP = {{0, 0, 0, 1, 1, 1, 1, 1}, {false, false, false, false, false, false, false, false}};
	constexpr Ground FLAT = {{2, 2, 2, 2, 2, 2, 2, 2}, {false, false, false, false, false, false, false, false}};

	struct Run
	{
		bool Died;
		int X;
		int Z;
		bool BelowGround;	// ever under the ground it is over
	};

	// Moves a flame from x0 by (dx, dy, dz) a step until it dies or passes x1, with the old or the new height rule.
	Run Fly(Ground const & ground, int x0, int z0, int dx, int dy, int dz, int x1, bool old_rule)
	{
		Run run = {false, x0, z0, false};
		while (run.X < x1) {
			int const before = ground.Height(run.X);
			int const nx = run.X + dx;
			int const after = ground.Height(nx);
			int nz = run.Z + dz;
			if (old_rule) {
				if (after > before) {
					run.Died = true;
					return(run);
				}
			} else {
				if (FlameClimb::Hits_Cliff(after - before, dx, dy, LEVEL, CELL)) {
					run.Died = true;
					return(run);
				}
				nz = FlameClimb::Height_After(nz, before, after);
			}
			run.X = nx;
			run.Z = nz;
			if (run.Z < after) {
				run.BelowGround = true;
			}
		}
		return(run);
	}
}

int main()
{
	// A Devil's Tongue on the flat at the foot of the slope burns a target on the plateau (cell 5, x 1280 to 1535).
	Run const old_slope = Fly(SLOPE, 300, 40, 28, 0, 11, 1400, true);
	Check(old_slope.Died && old_slope.X < 3 * CELL, "before: the flame dies on the first ramp cell (the defect)");
	Run const slope = Fly(SLOPE, 300, 40, 28, 0, 11, 1400, false);
	Check(!slope.Died && slope.X >= 1400, "the flame climbs the three ramp cells onto the plateau");
	Check(!slope.BelowGround, "the climbing flame never passes under the ground");

	Run const level_aim = Fly(SLOPE, 300, 40, 28, 0, 0, 1400, false);
	Check(!level_aim.Died && level_aim.Z >= 3 * LEVEL, "a flame aimed level is lifted onto the slope and reaches the plateau");

	Run const diagonal = Fly(SLOPE, 300, 40, 20, 20, 8, 1400, false);
	Check(!diagonal.Died, "a flame crossing the slope at an angle climbs it too");

	Run const cliff = Fly(CLIFF, 300, 40, 28, 0, 11, 1400, false);
	Check(cliff.Died && cliff.X < 5 * CELL && cliff.X + 28 >= 5 * CELL, "a cliff still stops the flame at its face");
	Run const cliff_high = Fly(CLIFF, 300, 400, 28, 0, 0, 1400, false);
	Check(cliff_high.Died, "a cliff stops the flame whatever height it flies at, as before");
	Run const step = Fly(STEP, 300, 40, 28, 0, 0, 1400, false);
	Check(step.Died, "a one level step without a ramp is a cliff");

	Run const flat_old = Fly(FLAT, 100, 250, 28, 0, -3, 1900, true);
	Run const flat_new = Fly(FLAT, 100, 250, 28, 0, -3, 1900, false);
	Check(!flat_new.Died && flat_new.X == flat_old.X && flat_new.Z == flat_old.Z, "flat ground: the flame flies exactly as before");

	Check(!FlameClimb::Hits_Cliff(-3 * LEVEL, 28, 0, LEVEL, CELL), "falling ground never stops a flame, as before");
	Check(FlameClimb::Height_After(500, 300, 200) == 500 && FlameClimb::Height_After(100, 300, 200) == 100,
		"falling ground never moves the flame, as before");

	Check(!FlameClimb::Hits_Cliff(LEVEL / 2, 28, 0, LEVEL, CELL), "a half-level ramp piece edge is climbed");
	Check(FlameClimb::Hits_Cliff(LEVEL, 28, 0, LEVEL, CELL), "a full level at one edge is a cliff");
	Check(FlameClimb::Hits_Cliff(LEVEL, 0, 0, LEVEL, CELL), "ground that rises under a flame that did not move is a cliff");
	Check(!FlameClimb::Hits_Cliff(0, 0, 0, LEVEL, CELL), "level ground is never a cliff");

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
