/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The facing, fire arc and walk cycle arithmetic of the reverse move order.

#include "reversemove.h"

#include <cstdio>


namespace {

int Failures = 0;

constexpr int NORTH = 0x0000;
constexpr int EAST = 0x4000;
constexpr int SOUTH = -0x8000;			// DirType keeps the angle in a signed short.
constexpr int WEST = -0x4000;
constexpr int STEP_32 = 8 << 8;			// DIR_STEP_32 as DirType holds it: 11.25 degrees.
constexpr int STEP_16 = 16 << 8;		// DIR_STEP_16: 22.5 degrees.


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}	// namespace


int main(void)
{
	using namespace ReverseMove;

	Check(Flip(NORTH) == SOUTH && Flip(SOUTH) == NORTH, "north and south flip into each other");
	Check(Flip(EAST) == WEST && Flip(WEST) == EAST, "east and west flip into each other");
	bool twice = true;
	for (int facing = -0x8000; facing < 0x8000; facing += 0x123) {
		if (Flip(Flip(facing)) != facing || Flip(facing) < -0x8000 || Flip(facing) > 0x7FFF) {
			twice = false;
		}
	}
	Check(twice, "flipping twice restores every facing and stays a signed 16 bit angle");

	bool eight = true;
	for (int facing = 0; facing < 8; facing++) {
		if (Flip8(facing) != (facing + 4) % 8 || Flip8(Flip8(facing)) != facing) {
			eight = false;
		}
	}
	Check(eight, "the eight path facings flip to the opposite one");

	Check(Arc_From_Degrees(22.5) == STEP_16, "22.5 degrees is DIR_STEP_16");
	Check(Arc_From_Degrees(11.25) == STEP_32, "11.25 degrees is DIR_STEP_32");
	Check(Arc_From_Degrees(0.0) == 0 && Arc_From_Degrees(-5.0) == 0, "no arc for zero or negative degrees");
	Check(Arc_From_Degrees(400.0) == 0x7FFF, "an arc never reaches straight behind");

	// The hull of a unit backing west points east; a target east of it is dead ahead of the gun.
	int const body = Flip(WEST);
	int const arc = Arc_From_Degrees(22.5);
	Check(In_Arc(body, EAST, arc), "a target dead ahead of the reversing hull is in the arc");
	Check(In_Arc(body, EAST + STEP_16, arc) && In_Arc(body, EAST - STEP_16, arc), "the arc reaches 22.5 degrees either side");
	Check(!In_Arc(body, EAST + STEP_16 + 1, arc), "one unit past the arc is outside");
	Check(!In_Arc(body, WEST, arc), "the direction of travel is behind the gun");
	Check(In_Arc(EAST + 0x100, EAST, STEP_32) && !In_Arc(EAST, EAST + STEP_16, STEP_32), "the normal 11.25 degree arc is unchanged");

	// Wrapping across north: a gun at 350 degrees bears on a target at 10 degrees.
	int const gun = -0x0700;
	Check(In_Arc(gun, 0x0700, arc), "the arc wraps across north");
	Check(!In_Arc(gun, 0x0700, 0x0600), "and stays exact across the wrap");

	// An octant (45 degrees) away from the hull, as a Drive body points on a straight run: within 22.5 of one of two octants.
	bool octant = true;
	for (int target = -0x8000; target < 0x8000; target += 0x40) {
		int const nearest = ((target + 0x1000) & ~0x1FFF);
		if (!In_Arc(static_cast<short>(nearest), target, arc)) {
			octant = false;
		}
	}
	Check(octant, "with 22.5 degrees every direction is covered by the octant nearest it");

	// A fixed gun firing from a forward route: the hull points along the path, north here.
	int const route_arc = Fixed_Gun_Arc(STEP_32, arc);
	Check(route_arc == STEP_16, "a shell gun on the route widens from 11.25 to 22.5 degrees");
	Check(Fixed_Gun_Arc(STEP_16, 0) == STEP_16 && Fixed_Gun_Arc(STEP_16, STEP_32) == STEP_16, "a homing gun keeps its own 22.5 degrees");
	Check(Fixed_Gun_Arc(-STEP_32, 0) == STEP_32, "the tolerance is a magnitude");
	Check(In_Arc(NORTH, NORTH + 0x0E00, route_arc) && In_Arc(NORTH, NORTH - 0x0E00, route_arc), "a target 20 degrees off the path is taken");
	Check(!In_Arc(NORTH, NORTH + 0x1600, route_arc) && !In_Arc(NORTH, EAST, route_arc) && !In_Arc(NORTH, SOUTH, route_arc), "targets 31 degrees off, abeam or behind are left for later");

	Check(Walk_Frame(0, 12, false) == 0 && Walk_Frame(13, 12, false) == 1, "walking forward plays the cycle in order");
	Check(Walk_Frame(0, 12, true) == 11 && Walk_Frame(13, 12, true) == 10, "walking backwards plays it the other way");
	bool cycle = true;
	for (int step = 0; step < 100; step++) {
		int const forward = Walk_Frame(step, 15, false);
		int const backward = Walk_Frame(step, 15, true);
		if (forward + backward != 14 || backward < 0 || backward >= 15) {
			cycle = false;
		}
		if (step > 0 && step % 15 != 0 && Walk_Frame(step, 15, true) != Walk_Frame(step - 1, 15, true) - 1) {
			cycle = false;
		}
	}
	Check(cycle, "the backward cycle steps down through every frame of the same cycle");
	Check(Walk_Frame(7, 0, true) == 0 && Walk_Frame(-1, 4, false) == 3, "an empty cycle and a negative step stay in range");

	// Counting the steps down from any frame plays the cycle backwards from that frame, with no jump, past zero too.
	bool countdown = true;
	for (int start = 0; start < 30; start++) {
		for (int step = start; step > start - 40; step--) {
			int const now = Walk_Frame(step, 12);
			int const next = Walk_Frame(step - 1, 12);
			if (next != (now == 0 ? 11 : now - 1)) {
				countdown = false;
			}
			// The voxel draw halves the counter over a doubled cycle: each frame holds for two counts.
			int const half = Walk_Frame(step, 2 * 12) / 2;
			int const half_next = Walk_Frame(step - 1, 2 * 12) / 2;
			if (half_next != half && half_next != (half == 0 ? 11 : half - 1)) {
				countdown = false;
			}
		}
	}
	Check(countdown, "counting down plays the cycle backwards from the shown frame, across zero");
	Check(Walk_Frame(-1, 24) / 2 == 11 && Walk_Frame(-2, 24) / 2 == 11 && Walk_Frame(-3, 24) / 2 == 10, "the halved cycle holds each frame for two counts below zero");
	bool same = true;
	for (int step = 0; step < 200; step++) {
		if (Walk_Frame(step, 2 * 7) / 2 != step / 2 % 7) {
			same = false;
		}
	}
	Check(same, "for a forward walker the halved cycle is the original TotalFramesWalked / 2 % frames");

	// The cycle keeps pace with the ground: at 0.75 of the speed, 3 beats in 4 step it, evenly spread.
	int steps = 0;
	int longest_gap = 0;
	int gap = 0;
	for (int beat = 1; beat <= 400; beat++) {
		if (Walk_Beat_Steps(beat, 0.75)) {
			steps++;
			gap = 0;
		} else {
			longest_gap = (++gap > longest_gap) ? gap : longest_gap;
		}
	}
	Check(steps == 300 && longest_gap == 1, "at 0.75 speed the walk cycle steps on 3 beats in 4, never two skips in a row");
	bool full = true;
	for (int beat = -5; beat <= 50; beat++) {
		if (!Walk_Beat_Steps(beat, 1.0)) {
			full = false;
		}
	}
	Check(full, "at full speed every beat steps");

	// Gimbaled forward firing cone (e.g. [BGGY] TurretArc=65): clamps off-nose targets to +-65 deg.
	int const cone65 = Arc_From_Degrees(65.0);
	Check(Fixed_Gun_Arc(STEP_32, cone65) == cone65, "TurretArc=65 widens fixed-gun tolerance past 11.25 degrees");
	Check(In_Arc(NORTH, NORTH + Arc_From_Degrees(64.0), cone65) && !In_Arc(NORTH, NORTH + Arc_From_Degrees(67.0), cone65), "65-degree gimbal cone includes 64 deg and excludes 67 deg");
	Check(Clamp_To_Arc(NORTH, NORTH + Arc_From_Degrees(30.0), cone65) == static_cast<unsigned short>(NORTH + Arc_From_Degrees(30.0)), "in-cone target preserves exact firing angle");
	Check(Clamp_To_Arc(NORTH, EAST, cone65) == static_cast<unsigned short>(NORTH + cone65), "right off-cone target clamps to +65 deg");
	Check(Clamp_To_Arc(NORTH, WEST, cone65) == static_cast<unsigned short>(NORTH - cone65), "left off-cone target clamps to -65 deg");
	Check(Clamp_To_Arc(0xF800, 0x0400, cone65) == 0x0400, "clamp wraps cleanly across north");

	std::printf("\n%s\n", Failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
