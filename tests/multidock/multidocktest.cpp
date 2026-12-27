/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Slot assignment, capacity accounting, release rollover, and post-load slot matching
// for multi-pad aircraft structures (multidock.h).

#include "multidock.h"

#include <cstdio>


namespace {

int Failures = 0;

struct DummyCraft
{
	int Id = 0;
};


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


void Test_Capacity_And_Contribution(void)
{
	Check(MultiDock::Clamp_Capacity(0) == 1, "zero docks clamps to 1");
	Check(MultiDock::Clamp_Capacity(-3) == 1, "negative docks clamps to 1");
	Check(MultiDock::Clamp_Capacity(4) == 4, "4 docks preserved");
	Check(MultiDock::Clamp_Capacity(99) == MultiDock::MAX_SLOTS, "excess docks clamped to MAX_SLOTS");

	Check(!MultiDock::Is_Multi_Dock(1), "1 dock is not multi-dock");
	Check(MultiDock::Is_Multi_Dock(4), "4 docks is multi-dock");

	Check(MultiDock::Slot_Capacity_Contribution(0, 4) == 0, "0 airfields contribute 0 slots");
	Check(MultiDock::Slot_Capacity_Contribution(1, 4) == 4, "1 four-pad airfield contributes 4 slots");
	Check(MultiDock::Slot_Capacity_Contribution(2, 4) + MultiDock::Slot_Capacity_Contribution(1, 1) == 9,
		"2 four-pad airfields + 1 helipad contribute 9 slots");
}


void Test_Four_Slot_Lifecycle(void)
{
	DummyCraft * slots[MultiDock::MAX_SLOTS] = {};
	DummyCraft c0{0}, c1{1}, c2{2}, c3{3}, c4{4};

	Check(MultiDock::Count_Occupied(slots, 4) == 0, "starts empty");
	Check(MultiDock::Has_Free_Slot(slots, 4), "empty airfield has free slot");
	Check(MultiDock::Primary_Occupant(slots, 4) == nullptr, "empty airfield has no primary occupant");

	Check(MultiDock::Assign_Slot(slots, 4, &c0) == 0, "first craft takes slot 0");
	Check(MultiDock::Assign_Slot(slots, 4, &c1) == 1, "second craft takes slot 1");
	Check(MultiDock::Assign_Slot(slots, 4, &c2) == 2, "third craft takes slot 2");
	Check(MultiDock::Assign_Slot(slots, 4, &c3) == 3, "fourth craft takes slot 3");
	Check(MultiDock::Count_Occupied(slots, 4) == 4, "all 4 slots occupied");
	Check(MultiDock::Primary_Occupant(slots, 4) == &c0, "primary occupant is slot 0");

	Check(MultiDock::Assign_Slot(slots, 4, &c2) == 2, "re-assigning existing craft is idempotent");
	Check(MultiDock::Has_Free_Slot(slots, 4, &c2), "existing occupant still allowed when full");
	Check(!MultiDock::Has_Free_Slot(slots, 4, &c4), "5th craft sees no free slot when all 4 full");
	Check(MultiDock::Assign_Slot(slots, 4, &c4) == -1, "5th craft rejected when all 4 full");

	Check(MultiDock::Release_Slot(slots, 4, &c1) == 1, "releasing craft 1 frees slot 1");
	Check(MultiDock::Count_Occupied(slots, 4) == 3, "3 slots remain occupied");
	Check(MultiDock::Find_Slot(slots, 4, &c0) == 0 && MultiDock::Find_Slot(slots, 4, &c2) == 2 && MultiDock::Find_Slot(slots, 4, &c3) == 3,
		"other 3 slots undisturbed after release");
	Check(MultiDock::Assign_Slot(slots, 4, &c4) == 1, "5th craft takes freed slot 1");

	Check(MultiDock::Release_Slot(slots, 4, &c0) == 0, "releasing slot 0 succeeds");
	Check(MultiDock::Primary_Occupant(slots, 4) == &c4, "primary occupant rolls over to slot 1");

	Check(MultiDock::Release_Slot(slots, 4, &c4) == 1, "releasing slot 1 succeeds");
	Check(MultiDock::Release_Slot(slots, 4, &c2) == 2, "releasing slot 2 succeeds");
	Check(MultiDock::Release_Slot(slots, 4, &c3) == 3, "releasing slot 3 succeeds");
	Check(MultiDock::Count_Occupied(slots, 4) == 0, "back to 0 occupied");
	Check(MultiDock::Primary_Occupant(slots, 4) == nullptr, "primary occupant cleared when empty");
}


void Test_Preferred_And_Post_Load_Match(void)
{
	DummyCraft * slots[MultiDock::MAX_SLOTS] = {};
	DummyCraft a{10}, b{11}, c{12}, d{13};
	MultiDock::Offset const offsets[4] = {
		{ -269, -115 },
		{  269, -115 },
		{ -269,  307 },
		{  269,  307 },
	};

	Check(MultiDock::Assign_Slot(slots, 4, &a, 2) == 2, "preferred slot 2 honored when free");
	Check(MultiDock::Assign_Slot(slots, 4, &b, 2) == 0, "occupied preferred slot falls back to first free slot 0");
	MultiDock::Release_Slot(slots, 4, &a);
	MultiDock::Release_Slot(slots, 4, &b);

	int const cx = 5000;
	int const cy = 5000;
	Check(MultiDock::Assign_Closest_Free_Slot(slots, 4, &d, cx + 260, cy + 310, cx, cy, offsets) == 3,
		"post-load matches craft near pad 3 to slot 3");
	Check(MultiDock::Assign_Closest_Free_Slot(slots, 4, &b, cx + 275, cy - 110, cx, cy, offsets) == 1,
		"post-load matches craft near pad 1 to slot 1");
	Check(MultiDock::Assign_Closest_Free_Slot(slots, 4, &a, cx - 265, cy - 120, cx, cy, offsets) == 0,
		"post-load matches craft near pad 0 to slot 0");
	Check(MultiDock::Assign_Closest_Free_Slot(slots, 4, &c, cx - 270, cy + 300, cx, cy, offsets) == 2,
		"post-load matches craft near pad 2 to slot 2");
}

}


int main(void)
{
	Test_Capacity_And_Contribution();
	Test_Four_Slot_Lifecycle();
	Test_Preferred_And_Post_Load_Match();
	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return Failures == 0 ? 0 : 1;
}
