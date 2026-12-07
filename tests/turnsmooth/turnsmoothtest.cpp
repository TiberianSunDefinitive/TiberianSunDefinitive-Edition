/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Smooth turning: angle interpolation across the wrap, cached-pose choice, spline position and tangent heading with their caps.

#include "turnsmooth.h"

#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Angles(void)
{
	using namespace TurnSmooth;
	Check(Angle_Delta(100, 200) == 100, "delta forward");
	Check(Angle_Delta(200, 100) == -100, "delta backward");
	Check(Angle_Delta(65500, 36) == 72, "delta across the wrap forward");
	Check(Angle_Delta(36, 65500) == -72, "delta across the wrap backward");
	Check(Lerp_Angle(65500, 36, 0.5) == 0, "lerp across the wrap lands on north");
	Check(Lerp_Angle(36, 65500, 0.5) == 0, "lerp across the wrap, other way");
	Check(Lerp_Angle(1000, 3000, 0.0) == 1000 && Lerp_Angle(1000, 3000, 1.0) == 3000, "lerp ends");
	Check(Lerp_Angle(1000, 3000, 0.25) == 1500, "lerp quarter");
	Check(Lerp_Angle(10, 40010, 1.0) == 40010, "lerp half-turn plus ends on target");
	Check(std::fabs(Radian_Of(16384) - 0.0) < 1e-9, "east is radian 0");
}


void Test_Cache(void)
{
	using namespace TurnSmooth;
	int index = -1;
	Check(Use_Cached_Pose(0, index) && index == 0, "north is cached pose 0");
	Check(Use_Cached_Pose(512, index) && index == 1, "one step is pose 1");
	Check(Use_Cached_Pose(512 + CACHE_SNAP_UNITS, index) && index == 1, "inside the snap window is cached");
	Check(!Use_Cached_Pose(512 + CACHE_SNAP_UNITS + 1, index), "outside the snap window is exact");
	Check(!Use_Cached_Pose(256, index), "halfway between poses is exact");
	Check(Use_Cached_Pose(65535, index) && index == 0, "just before north wraps to pose 0");
	Check(Use_Cached_Pose(65535 - 512 * 127, index) && index == 1, "index near the start");
	Check(Cache_Index(65535 - 255) == 0 && Cache_Index(65535 - 256) == 127, "rounding at the wrap");
	int worst = 0;
	for (int a = 0; a < 65536; a++) {
		int idx;
		if (Use_Cached_Pose(static_cast<unsigned short>(a), idx)) {
			worst = std::max(worst, Cache_Error(static_cast<unsigned short>(a), idx));
		}
	}
	Check(worst <= CACHE_SNAP_UNITS, "a cached draw is never more than the snap window off");
}


void Test_Motion(void)
{
	using namespace TurnSmooth;
	// Steady straight motion stays on the straight line.
	PathSample line = Sample_Path(Vec{0, 100}, true, Vec{0, 90}, Vec{0, 80}, 0.5);
	Check(std::fabs(line.Point.X) < 1e-9 && std::fabs(line.Point.Y - 85.0) < 1e-9, "steady motion stays on the line");
	Check(line.Tangent.X == 0.0 && line.Tangent.Y < 0.0, "tangent points north");

	// Ends are exact.
	PathSample start = Sample_Path(Vec{0, 20}, true, Vec{0, 10}, Vec{10, 0}, 0.0);
	PathSample end = Sample_Path(Vec{0, 20}, true, Vec{0, 10}, Vec{10, 0}, 1.0);
	Check(start.Point.X == 0.0 && start.Point.Y == 10.0, "t = 0 is the previous tick position");
	Check(std::fabs(end.Point.X - 10.0) < 1e-9 && std::fabs(end.Point.Y) < 1e-9, "t = 1 is the current tick position");

	// Headings: north, east, south, west.
	Check(Heading_Of(0, -1) == 0, "heading north");
	Check(Heading_Of(1, 0) == 16384, "heading east");
	Check(Heading_Of(0, 1) == 32768, "heading south");
	Check(Heading_Of(-1, 0) == 49152, "heading west");
	Check(Heading_Of(1, -1) == 8192, "heading north-east");

	// A corner: the heading sweeps through intermediate angles, not 45 degree steps.
	Vec const older{0, 40}, prev{0, 20}, curr{20, 0};
	bool intermediate = false;
	for (int i = 1; i < 10; i++) {
		PathSample s = Sample_Path(older, true, prev, curr, i / 10.0);
		unsigned short h = Heading_Of(s.Tangent.X, s.Tangent.Y);
		if (h > 1000 && h < 7000) {
			intermediate = true;
		}
	}
	Check(intermediate, "a corner is swept through intermediate headings");

	// Caps on position.
	Vec capped = Cap_Offset(Vec{0, 0}, Vec{100, 0}, 24.0);
	Check(std::fabs(capped.X - 24.0) < 1e-9 && capped.Y == 0.0, "offset is capped");
	Vec free = Cap_Offset(Vec{0, 0}, Vec{10, 10}, 24.0);
	Check(free.X == 10.0 && free.Y == 10.0, "a small offset passes");
	double worst = 0.0;
	for (int i = 0; i <= 20; i++) {
		double t = i / 20.0;
		PathSample s = Sample_Path(Vec{0, 0}, true, Vec{500, 0}, Vec{500, 11}, t);
		double dx = s.Point.X - 500.0, dy = s.Point.Y - 11.0 * t;
		worst = std::max(worst, std::sqrt(dx * dx + dy * dy));
	}
	Check(worst <= MAX_OFFSET_LEPTONS + 1e-9, "sample path never beyond the cap from the line");

	// Caps on heading.
	unsigned short sim = 0;
	unsigned short h = Tangent_Heading(sim, Vec{1, 0}, 20.0);
	Check(h == MAX_HEADING_UNITS, "heading nudge is capped at the limit");
	h = Tangent_Heading(1000, Vec{0, -1}, 20.0);
	Check(h == 0 || Angle_Delta(1000, h) >= -MAX_HEADING_UNITS, "heading nudge toward north is within the cap");
	Check(Tangent_Heading(1000, Vec{0, -1}, 3.0) == 1000, "a short step leaves the facing alone");
	Check(Tangent_Heading(1000, Vec{0, 0}, 20.0) == 1000, "no tangent leaves the facing alone");
	// Reverse driving: facing south, travelling north.
	h = Tangent_Heading(32768, Vec{0, -1}, 20.0);
	Check(h == 32768, "reverse driving keeps the hull facing");
	h = Tangent_Heading(32768 + 300, Vec{0, -1}, 20.0);
	Check(h == 32768 + 300 - 300, "reverse driving is nudged by the flipped tangent");
	// Across the wrap.
	h = Tangent_Heading(65530, Vec{0, -1}, 20.0);
	Check(h == 0 || h == 65535 || h == 1 || h == 6, "heading near the wrap nudges across it");
	h = Tangent_Heading(65530, Vec{1, -1}, 20.0);
	Check(Angle_Delta(65530, h) == MAX_HEADING_UNITS, "capped nudge across the wrap");
	// Half weight at half step.
	h = Tangent_Heading(0, Vec{1, 0}, (MIN_STEP_LEPTONS + FULL_STEP_LEPTONS) / 2.0);
	Check(h == MAX_HEADING_UNITS / 2, "weight grows with the step");

	// Diagonal 3-cell corner preservation: diagonal prev/curr permits shared corner cells,
	// whereas straight edge moves never bleed sideways into unvisited cells.
	Check(Cell_Allowed(10, 11, 11, 10, 10, 10), "diagonal step preserves spline in upper corner cell");
	Check(Cell_Allowed(10, 11, 11, 10, 11, 11), "diagonal step preserves spline in lower corner cell");
	Check(Cell_Allowed(10, 10, 11, 11, 10, 11), "SE diagonal step preserves spline in corner cell");
	Check(!Cell_Allowed(10, 10, 11, 10, 10, 11), "straight horizontal move rejects unvisited side cell");
	Check(!Cell_Allowed(10, 10, 11, 10, 11, 9), "straight horizontal move rejects opposite side cell");
	Check(Cell_Allowed(10, 10, 11, 10, 10, 11, true, 10, 11), "adjacent older cell stays allowed through turn");

	// Smooth_Cell_Clamp keeps interior points untouched and pulls boundary crossings continuously instead of snapping.
	Vec const lin{10 * 256 + 128.0, 10 * 256 + 240.0};
	Vec const allowed_pt{10 * 256 + 140.0, 10 * 256 + 250.0};
	Vec const kept = Smooth_Cell_Clamp(lin, allowed_pt, 10, 10, 11, 10);
	Check(kept.X == allowed_pt.X && kept.Y == allowed_pt.Y, "Smooth_Cell_Clamp leaves allowed spline point untouched");

	Vec const crossing_pt{10 * 256 + 140.0, 11 * 256 + 10.0};
	Vec const clamped = Smooth_Cell_Clamp(lin, crossing_pt, 10, 10, 11, 10);
	Check(static_cast<int>(std::lround(clamped.Y)) / 256 == 10 && clamped.Y > lin.Y + 5.0,
		"Smooth_Cell_Clamp clamps near cell boundary without snapping back to linear");
}
}


int main(void)
{
	Test_Angles();
	Test_Cache();
	Test_Motion();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
