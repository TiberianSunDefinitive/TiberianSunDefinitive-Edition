/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The selection rule of the tertiary weapon (tertiary.h).

#include "tertiary.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// The contact weapon at the centre of cell (0,0), facing `facing`, against a w x h structure whose first cell is at
// (left, top), or a single point at (dx, dy) leptons. Bearings follow the facings: 0 north, 64 east.
static int Bearing(int dx, int dy)
{
	return(static_cast<int>(std::lround(std::atan2(static_cast<double>(dx), static_cast<double>(-dy)) * 128.0 / 3.14159265358979323846)) & 255);
}

static constexpr int Reach = TertiaryWeapon::Contact_Reach(static_cast<int>(1.9 * 256));
static constexpr int Arc = 70;

static bool Bites(int facing, int dx, int dy, int dz = 0)
{
	return(TertiaryWeapon::Within_Contact(dx, dy, dz, Reach) && TertiaryWeapon::In_Arc(facing, Bearing(dx, dy), Arc, false));
}

static bool Bites_Structure(int facing, int left, int top, int width, int height)
{
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			if (Bites(facing, (left + x) * 256, (top + y) * 256)) {
				return(true);
			}
		}
	}
	return(false);
}

int main()
{
	using namespace TertiaryWeapon;

	Check(Slot == 3, "the tertiary weapon is slot 3");
	Check(Weight(1.0, true) == 2000 && Weight(1.0, false) == 1000 && Weight(0.0, true) == 0, "weight doubles in range and is zero for no damage");

	// A gun that cannot damage the target never fires.
	Check(!Selected(0, 0, true, false) && !Selected(500, 0, false, false), "no damage means not selected");

	// In range it must beat the weapons already weighed.
	Check(Selected(Weight(0.5, true), Weight(1.0, true), true, true), "in range and stronger than both: selected");
	Check(!Selected(Weight(1.0, true), Weight(1.0, true), true, true), "a tie keeps the primary or secondary");
	Check(!Selected(Weight(1.0, true), Weight(0.5, true), true, true), "in range but weaker: not selected");
	Check(Selected(Weight(1.0, false), Weight(1.0, true), true, true), "in range while the others are out of range: selected");
	Check(Selected(0, Weight(1.0, true), true, true), "in range while the others rearm: selected");

	// Out of range it never beats a weapon that can hurt the target, even one that is rearming.
	Check(!Selected(Weight(0.1, false), Weight(1.0, false), false, true), "out of range does not pull the vehicle in after it");
	Check(!Selected(0, Weight(1.0, false), false, true), "out of range while the others rearm: not selected");
	Check(Selected(0, Weight(1.0, false), false, false), "out of range but nothing else can hurt the target: selected");

	// The independent turret: when it scans, what silences it, when it lets go of a target.
	Check(Scan_Due(false, 0) && !Scan_Due(true, 0) && !Scan_Due(false, 3), "a scan runs with no target and the timer out");
	Check(Scan_Delay(0) >= Scan_Interval && Scan_Delay(7) <= Scan_Interval + 3 && Scan_Delay(1) != Scan_Delay(2), "scan delays are staggered by unit");
	Check(Scan_Delay(5) == Scan_Delay(5), "the delay depends only on the unit id");

	Check(Better_Candidate(5, 4) && !Better_Candidate(4, 4) && Better_Candidate(1, -1), "a tie keeps the first, nearest candidate");

	Check(Operational(STANCE_GUARD, false) && Operational(STANCE_AGGRESSIVE, false) && Operational(STANCE_HOLD_GROUND, false), "guard, aggressive and hold ground let the turret fire");
	Check(!Operational(STANCE_HOLD_FIRE, false), "hold fire silences the turret");
	Check(!Operational(STANCE_GUARD, true), "a disabled unit fires nothing");

	Check(Keeps_Target(true, false, false, true, true), "a live enemy in range is kept");
	Check(!Keeps_Target(false, false, false, true, true), "a dead target is dropped");
	Check(!Keeps_Target(true, true, false, true, true), "a target that became an ally is dropped");
	Check(!Keeps_Target(true, false, true, true, true), "a target that cloaked is dropped");
	Check(!Keeps_Target(true, false, false, false, true), "a target out of range is dropped");
	Check(!Keeps_Target(true, false, false, true, false), "a target the projectile cannot hit is dropped");

	Check(In_Arc(0, 200, 360, false) && In_Arc(0, 128, 400, false), "an arc of 360 covers every bearing");
	Check(In_Arc(0, 128, 90, true), "omni fire covers every bearing");
	Check(In_Arc(0, 0, 90, false) && In_Arc(0, 32, 90, false) && In_Arc(0, 224, 90, false), "a quarter arc covers 45 degrees each side of the facing");
	Check(!In_Arc(0, 33, 90, false) && !In_Arc(0, 223, 90, false) && !In_Arc(0, 128, 90, false), "a quarter arc excludes the rest");
	Check(In_Arc(250, 10, 90, false) && !In_Arc(250, 60, 90, false), "the arc wraps around the top of the circle");
	Check(In_Arc(64, 64 + 64, 180, false) && !In_Arc(64, 64 + 65, 180, false), "a half arc covers 90 degrees each side");

	// The contact weapon: when it works.
	Check(Contact_Ready(true, false, false), "a contact weapon works standing or driving on the surface");
	Check(Contact_Ready(false, true, false), "a contact weapon works while a burrower levels out at the surface");
	Check(!Contact_Ready(false, false, false), "a contact weapon is still while turning to dig, digging, sinking, below or rising");
	Check(!Contact_Ready(true, false, true) && !Contact_Ready(false, true, true), "a cloaked vehicle stays hidden and idle");

	// When it leaves a target for another. The arguments: held wall, structure, ordered; found ordered, mobile.
	Check(Contact_Switches(true, false, false, false, false) && Contact_Switches(true, false, false, false, true), "a wall gives way to whatever a scan finds");
	Check(Contact_Switches(false, true, false, true, false) && Contact_Switches(false, false, false, true, true), "any other target gives way to the order target");
	Check(Contact_Switches(false, true, false, false, true), "a structure gives way to a vehicle or soldier");
	Check(!Contact_Switches(false, true, false, false, false) && !Contact_Switches(false, false, false, false, true) && !Contact_Switches(false, false, false, false, false), "targets of the same kind do not swap");
	Check(!Contact_Switches(false, true, true, false, true), "the order target is kept");

	// Its reach: everything the nose is against, nothing two cells out.
	Check(Bites(64, 256, 0) && Bites(96, 256, 256) && Bites(0, 0, -256), "a vehicle in the next cell is reached, straight and diagonal");
	Check(!Bites(64, 512, 0) && !Bites(96, 512, 512) && !Bites(80, 512, 256), "a vehicle two cells out is not reached");
	Check(!Bites(64, 256, 256) && !Bites(64, -256, 0) && !Bites(64, 0, 256), "a vehicle beside or behind the nose is not reached");
	Check(Bites(80, 256, 0) && Bites(80, 256, 256), "between two facings the nose reaches both cells");
	Check(Bites(64, 192, 64) && Bites(64, 192, -64) && Bites(64, 320, 64) && Bites(64, 320, -64), "every soldier's spot in the cell ahead is reached");
	Check(!Bites(64, 448, 64) && !Bites(64, 448, -64), "the near spots two cells out are not reached");
	Check(Bites(64, 256, 0, 104) && Bites(64, 256, 0, -104) && !Bites(64, 256, 0, 208), "a slope is crossed, a ledge is not");
	Check(!Within_Contact(0, 0, 0, 0) && !Within_Contact(0, 0, 0, -20), "a range too short to touch anything reaches nothing");

	{
		bool touching = true;
		bool beyond = false;
		for (int width = 1; width <= 6; width++) {
			for (int height = 1; height <= 6; height++) {
				for (int slide = 0; slide < height; slide++) {
					touching = touching && Bites_Structure(64, 1, -slide, width, height);
					beyond = beyond || Bites_Structure(64, 2, -slide, width, height);
				}
				touching = touching && Bites_Structure(96, 1, 1, width, height);
				beyond = beyond || Bites_Structure(96, 2, 2, width, height);
			}
		}
		Check(touching, "a structure of any size is reached from any side cell and corner");
		Check(!beyond, "a structure of any size is not reached from two cells out");
	}

	// Whose walls it works on.
	Check(Chews_Wall(true, true, true, false, false, false), "an enemy's wall of a named kind is worked on");
	Check(!Chews_Wall(true, false, true, false, false, false), "an enemy's wall of any other kind is left alone");
	Check(!Chews_Wall(true, true, true, true, false, false), "an own or allied wall is left alone");
	Check(!Chews_Wall(true, true, false, false, false, false), "a wall without an owner is left alone");
	Check(!Chews_Wall(true, true, true, false, true, false) && !Chews_Wall(true, true, true, false, false, true), "a bystander's wall, or any during a truce, is left alone");
	Check(!Chews_Wall(false, true, true, false, false, false), "an overlay that is no wall is left alone");
	Check(Wall_Bite(8) == 64, "a bite counts eight times against a wall it may work on");
	Check(Wall_Part(true, false, false) && Wall_Part(false, true, false) && Wall_Part(false, false, true), "a laser fence, its posts and firestorm sections count as walls");
	Check(!Wall_Part(false, false, false), "a gate or any other structure is no part of a wall");
	Check(Bearing_Off(64, 64) == 0 && Bearing_Off(250, 6) == 12 && Bearing_Off(6, 250) == 12 && Bearing_Off(0, 128) == 128, "the bearing off the nose is measured the short way round");

	std::printf(Failures == 0 ? "all passed\n" : "%d failed\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
