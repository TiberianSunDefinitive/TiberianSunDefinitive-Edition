/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "carryallrules.h"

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

struct CargoNode {
	int Id = 0;
	CargoNode * Next = nullptr;
};

} // namespace


int main()
{
	using namespace CarryallRules;

	// Detach_Node decrements Quantity on both head and non-head unlink paths.
	CargoNode inf1{1, nullptr};
	CargoNode veh{2, nullptr};
	CargoNode inf2{3, nullptr};
	CargoNode stray{4, nullptr};

	inf1.Next = &veh;
	veh.Next = &inf2;
	CargoNode * head = &inf1;
	unsigned qty = 3;

	auto get_next = [](CargoNode * n) -> CargoNode * { return(n->Next); };
	auto set_next = [](CargoNode * n, CargoNode * next) { n->Next = next; };

	Check(!Detach_Node(head, qty, &stray, get_next, set_next) && qty == 3, "detaching absent node leaves chain and count intact");
	Check(!Detach_Node(head, qty, static_cast<CargoNode *>(nullptr), get_next, set_next) && qty == 3, "detaching null node is a no-op");

	// Middle (non-head) detach: vehicle detached while infantry passengers remain.
	Check(Detach_Node(head, qty, &veh, get_next, set_next), "middle vehicle detaches cleanly");
	Check(qty == 2 && head == &inf1 && inf1.Next == &inf2 && veh.Next == nullptr, "middle detach decrements quantity and keeps remaining chain");

	// Head detach.
	Check(Detach_Node(head, qty, &inf1, get_next, set_next), "head passenger detaches cleanly");
	Check(qty == 1 && head == &inf2 && inf1.Next == nullptr, "head detach decrements quantity and advances head");

	// Tail (now head) detach.
	Check(Detach_Node(head, qty, &inf2, get_next, set_next), "final passenger detaches cleanly");
	Check(qty == 0 && head == nullptr && inf2.Next == nullptr, "final detach leaves empty hold with zero count");

	// Landing altitude separation: only toted vehicles or pickup radio contact hover at 100.
	Check(Landing_Altitude(true, false, true, true, true, true) == 0, "empty carryall entering helipad or depot touches down to 0");
	Check(Landing_Altitude(true, false, true, true, false, false) == 100, "carryall with non-building radio contact hovers at 100 safely");
	Check(Landing_Altitude(true, false, false, false, false, false) == 0, "carryall with infantry passengers only lands at 0 to unload");
	Check(Landing_Altitude(true, true, true, true, true, true) == 100, "loaded carryall entering repair bay hovers at 100 to drop off");
	Check(Landing_Altitude(true, true, false, false, false, false) == 100, "loaded carryall without contact hovers at 100");
	Check(Landing_Altitude(false, false, true, true, true, true) == 0, "non-carryall aircraft always lands at 0");

	// Service depot vs helipad/airstrip guard when carrying a toted vehicle.
	Check(Rejects_Non_Repair_Dock(false, true, true), "loaded carryall is rejected by non-repair dock");
	Check(!Rejects_Non_Repair_Dock(true, true, true), "loaded carryall is allowed into repair depot");
	Check(!Rejects_Non_Repair_Dock(false, true, false), "carryall without toted vehicle is allowed at helipad");

	return(Failures == 0 ? 0 : 1);
}
