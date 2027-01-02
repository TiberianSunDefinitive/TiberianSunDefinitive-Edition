/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// When the ground between a shooter and its target stops a straight shot (code/shotline.h): the Cyborg Commando's
// plasma shot, other homing projectiles and railgun beams fired over a cliff edge or up to a ledge.

#include "shotline.h"

#include <cstdio>

namespace {

constexpr int LEVEL = 104;
constexpr int CELL = 256;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-84s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// Ground of a plateau `levels` high on the cells x < edge (in cells), flat ground beyond.
struct Plateau {
	int Edge;
	int Levels;
	int operator()(int x, int) const { return(x < Edge * CELL ? Levels * LEVEL : 0); }
};

// Flat ground with a ridge `levels` high on the cells from `from` to `to` (in cells).
struct Ridge {
	int From;
	int To;
	int Levels;
	int operator()(int x, int) const { return(x >= From * CELL && x < To * CELL ? Levels * LEVEL : 0); }
};

}


int main()
{
	using ShotLine::Block_Height;
	using ShotLine::Line_Blocked;
	using ShotLine::Max_Ballistic_Planar;
	using ShotLine::Min_Range_Retreat_Start;
	using ShotLine::Passes_Ground;
	using ShotLine::Should_Clamp_Impact_To_Ground;

	Check(Block_Height(0, 4 * LEVEL, LEVEL) == 4 * LEVEL + LEVEL / 2, "the block height is half a level above the higher end");

	// The owner's picture: the commando at the foot of a four-level cliff, its target two cells back on top.
	Plateau const top_right{ 4, 4 };
	struct Rising {
		int operator()(int x, int) const { return(x >= 3 * CELL ? 4 * LEVEL : 0); }
	} const up;
	Check(!Line_Blocked(CELL / 2, 0, 0, 5 * CELL + CELL / 2, 0, 4 * LEVEL, LEVEL, CELL / 2, up), "a shot from the foot of a cliff up to a target set back on top is not stopped by the cliff face");
	Check(!Line_Blocked(CELL / 2, 0, 4 * LEVEL + 60, 6 * CELL + CELL / 2, 0, 0, LEVEL, CELL / 2, top_right), "a shot from a cliff top down to a target below is not stopped by the plateau it dips under");

	Ridge const ridge{ 3, 4, 3 };
	Check(Line_Blocked(CELL / 2, 0, 0, 6 * CELL + CELL / 2, 0, 0, LEVEL, CELL / 2, ridge), "a ridge three levels above both ends stops the shot");
	Ridge const bump{ 3, 4, 0 };
	Check(!Line_Blocked(CELL / 2, 0, 0, 6 * CELL + CELL / 2, 0, 0, LEVEL, CELL / 2, bump), "flat ground does not");
	struct Low {
		int operator()(int x, int) const { return(x >= 3 * CELL && x < 4 * CELL ? LEVEL / 2 : 0); }
	} const low;
	Check(!Line_Blocked(CELL / 2, 0, 0, 6 * CELL + CELL / 2, 0, 0, LEVEL, CELL / 2, low), "a rise of half a level (slope rounding) does not");
	struct Ledge {
		int operator()(int x, int) const { return(x >= 3 * CELL && x < 4 * CELL ? 8 * LEVEL : (x >= 5 * CELL ? 4 * LEVEL : 0)); }
	} const ledge;
	Check(Line_Blocked(CELL / 2, 0, 0, 6 * CELL + CELL / 2, 0, 4 * LEVEL, LEVEL, CELL / 2, ledge), "a ridge above a target on a ledge still stops the shot up to it");
	Check(!Line_Blocked(0, 0, 0, CELL / 2, 0, 0, LEVEL, CELL / 2, ridge), "a shot too short to sample is never stopped");
	Check(!Line_Blocked(CELL / 2, 0, 9 * LEVEL, 6 * CELL + CELL / 2, 0, 9 * LEVEL, LEVEL, CELL / 2, ridge), "a line above the ridge passes it");

	// In flight: the raised end's ground is passed, the lower end's ground and anything above both ends is not.
	Check(Passes_Ground(4 * LEVEL, 0, 4 * LEVEL, LEVEL), "a shot fired up a cliff passes the cliff face at the target's level");
	Check(Passes_Ground(4 * LEVEL, 4 * LEVEL, 0, LEVEL), "a shot fired down from a cliff passes the plateau at the launch level");
	Check(!Passes_Ground(0, 0, 4 * LEVEL, LEVEL), "the ground at the lower end still takes the shot");
	Check(!Passes_Ground(0, 0, 0, LEVEL), "on flat ground a shot that meets the ground bursts there");
	Check(!Passes_Ground(5 * LEVEL, 0, 4 * LEVEL, LEVEL), "ground above both ends stops the shot");
	Check(Passes_Ground(4 * LEVEL + LEVEL / 2, 0, 4 * LEVEL, LEVEL), "half a level above the raised end still passes");

	// Ballistic reach clamp (Fire_At fallback when scatter/wind/night push planar past the ballistic discriminant).
	Check(Max_Ballistic_Planar(182, 0, 6.0) == 5520, "155mm at MaxSpeed 182 under gravity 6 reaches 5520 leptons on flat ground");
	Check(Max_Ballistic_Planar(182, 4 * LEVEL, 6.0) == 5087, "155mm shooting 4 levels uphill reaches 5087 leptons");
	Check(Max_Ballistic_Planar(182, -4 * LEVEL, 6.0) == 5922, "155mm shooting 4 levels downhill reaches 5922 leptons");
	Check(Max_Ballistic_Planar(128, 0, 6.0) == 2730, "TDArtyShell at MaxSpeed 128 under gravity 6 reaches 2730 leptons flat");
	Check(Max_Ballistic_Planar(128, 14 * LEVEL, 6.0) == 0, "an unreachable height above the ballistic apex returns 0");
	Check(Max_Ballistic_Planar(0, 0, 6.0) == 0 && Max_Ballistic_Planar(182, 0, 0.0) == 0, "zero speed or gravity returns 0");

	// Ground impact clamping (BulletClass::AI): steep lobbed shells descending through the surface snap to ground_z;
	// flat shots striking the side of a tall cliff face stay at their cliff-face impact Z.
	Check(Should_Clamp_Impact_To_Ground(20, -160.0, 0), "a steep artillery shell crossing from above the ground snaps onto the surface");
	Check(Should_Clamp_Impact_To_Ground(4 * LEVEL, 4 * LEVEL - 178.0, 4 * LEVEL), "a shell landing on a plateau from plateau height snaps to the plateau");
	Check(Should_Clamp_Impact_To_Ground(2 * LEVEL, 4 * LEVEL - 50.0, 4 * LEVEL), "an impact within 100 leptons of ground height still snaps as before");
	Check(!Should_Clamp_Impact_To_Ground(40, 35.0, 4 * LEVEL), "a flat shot striking a tall cliff face from below does not teleport to the top");

	// Minimum-range retreat trigger (UnitClass::Approach_Target): distinguishes too-close from too-far targets.
	int const pad = (CELL * 3) / 4;
	Check(Min_Range_Retreat_Start(5 * CELL, 3 * CELL, 3 * CELL, 0, pad) == 5 * CELL + pad, "artillery inside MinimumRange retreats outward starting just past MinimumRange");
	Check(Min_Range_Retreat_Start(5 * CELL, 22 * CELL, 22 * CELL, 0, pad) == 0, "artillery beyond max range is not treated as too close");
	Check(Min_Range_Retreat_Start(2 * CELL, 840, 560, 6 * LEVEL, pad) == 6 * LEVEL + pad, "artillery above the 45-degree cliff downward firing angle retreats past height dz");
	Check(Min_Range_Retreat_Start(0, CELL, CELL, 0, pad) == 0, "a weapon without MinimumRange never triggers minimum-range retreat");

	if (Failures != 0) {
		std::printf("%d check(s) FAILED\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
