/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Waypoint names and numbers, the burrow travel step and the whole-scale resolutions.

#include "burrowspeed.h"
#include "scaledmodes.h"
#include "waypointname.h"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool passed, char const * what)
{
	if (!passed) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}

}


int main(void)
{
	using namespace WaypointName;
	Check(From_Number(0) == "A" && From_Number(25) == "Z" && From_Number(26) == "AA", "Z is followed by AA");
	Check(From_Number(98) == "CU" && From_Number(100) == "CW", "the special waypoints keep their names");
	Check(From_Number(701) == "ZZ" && From_Number(702) == "AAA", "ZZ is followed by AAA");
	Check(From_Number(-1).empty() && From_Number(COUNT).empty(), "numbers outside the table have no name");
	bool same = true;
	for (int number = 0; number < COUNT; number++) {
		same = same && To_Number(From_Number(number).c_str()) == number;
	}
	Check(same, "every name reads back as its number");
	Check(To_Number("aa") == 26 && To_Number("B ") == 1, "case and trailing spaces do not matter");
	Check(To_Number("") == -1 && To_Number("-1") == -1 && To_Number("A1") == -1 && To_Number("ZZZZ") == -1 && To_Number("AAAAAAAAAAAA") == -1 && To_Number(nullptr) == -1, "text that names no waypoint is refused");
	Check(Entry_Number("101") == 101 && Entry_Number("32766") == 32766 && Entry_Number("0") == 0, "entries are plain numbers");
	Check(Entry_Number("32767") == -1 && Entry_Number("99999999999") == -1 && Entry_Number("-5") == -1 && Entry_Number("101x") == -1 && Entry_Number("0101") == -1, "other entries are refused");

	Check(BurrowSpeed::Step(-1, -1.0, 12) == 19, "a type with neither key travels as before");
	Check(BurrowSpeed::Step(20, -1.0, 12) == 20 && BurrowSpeed::Step(-1, 1.5, 12) == 18, "each key works alone");
	Check(BurrowSpeed::Step(20, 0.7, 12) == 20 && BurrowSpeed::Step(5, 2.0, 12) == 24, "with both keys the faster counts");
	Check(BurrowSpeed::Step(-1, 0.01, 12) == 1 && BurrowSpeed::Step(-1, 1e9, 12) == 256, "the step stays between one lepton and one cell");

	std::vector<int> modes = {1920, 1080, 3840, 2160};
	ScaledModes::Add(modes, 3840, 2160);
	Check(modes == std::vector<int>({960, 540, 1280, 720, 1920, 1080, 3840, 2160}), "4K adds 4x and 3x and lists 2x once");
	modes.clear();
	ScaledModes::Add(modes, 3440, 1440);
	Check(modes == std::vector<int>({1720, 720}), "ultrawide adds its 2x size; 4x is too low for the menus");
	modes.clear();
	ScaledModes::Add(modes, 1366, 768);
	Check(modes.empty(), "sizes below 400 lines are left out");
	Check(ScaledModes::Scale_Of(1720, 720, 3440, 1440) == 2 && ScaledModes::Scale_Of(3440, 1440, 3440, 1440) == 0 && ScaledModes::Scale_Of(1920, 1080, 3440, 1440) == 0, "only whole-scale sizes are marked");

	if (Failures == 0) {
		std::printf("issuekeys: all checks passed\n");
	}
	return(Failures == 0 ? 0 : 1);
}
