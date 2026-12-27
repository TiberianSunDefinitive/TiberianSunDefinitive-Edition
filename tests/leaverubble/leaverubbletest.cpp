/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Permanent building rubble rules and occupancy bit masking (leaverubble.h).

#include "leaverubble.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	using namespace LeaveRubble;

	Check(Should_Convert_On_Death(true, false), "LeaveRubble building converts on first death");
	Check(!Should_Convert_On_Death(false, false), "ordinary building does not convert");
	Check(!Should_Convert_On_Death(true, true), "existing rubble never converts twice");

	Check(Rubble_Frame(6) == 2, "6-frame asset selects frame 2 as rubble");
	Check(Rubble_Frame(8) == 2, "8-frame asset selects frame 2 as rubble");
	Check(Rubble_Frame(4) == 1, "4-frame fallback selects damaged frame 1");
	Check(Rubble_Frame(2) == 0, "2-frame fallback selects frame 0");
	Check(Rubble_Frame(0) == 0, "empty frame count clamps safely to 0");

	Check(Blocks_Build(true), "rubble blocks base construction");
	Check(Blocks_Vehicles(true), "rubble blocks vehicles");
	Check(Allows_Infantry(true), "rubble allows infantry");
	Check(!Is_Interactive(true), "rubble is non-interactive");
	Check(Is_Interactive(false), "standing building stays interactive");

	Check(Mask_Occupy_For_Foot(true, true, 0x80) == 0, "foot on ground clears only building bit on rubble");
	Check(Mask_Occupy_For_Foot(true, true, 0xA0) == 0x20, "foot on ground still respects vehicle bit on rubble");
	Check(Mask_Occupy_For_Foot(true, true, 0x81) == 0x01, "foot on ground still respects infantry spot bits");
	Check(Mask_Occupy_For_Foot(false, true, 0x80) == 0x80, "vehicles and bridges keep building bit on rubble");
	Check(Mask_Occupy_For_Foot(true, false, 0x80) == 0x80, "standing building keeps building bit for foot");

	return(Failures == 0 ? 0 : 1);
}
