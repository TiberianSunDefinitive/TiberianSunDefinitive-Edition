/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The turn of a vehicle's drawn hull after a Carryall has set it down.

#include "setdownturn.h"

#include <cstdio>
#include <cstdlib>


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
	using namespace SetDownTurn;
	int const rate = 5 * 256;

	Check(Start(0x4000, 0, rate) == 0x4000 && Start(0xC000, 0, rate) == -0x4000, "it starts at the heading it hung at, the short way round");
	Check(Start(0x0100, 0xFF00, rate) == 0x0200, "across north too");
	Check(Start(0x4000, 0, 0) == 0, "a machine without a rate of turn has no turn to draw");

	bool closer = true;
	bool own_rate = true;
	for (int hung = 0; hung < 65536; hung += 97) {
		int left = Start(static_cast<unsigned short>(hung), 0, rate);
		int const all = std::abs(left);
		int ticks = 0;
		while (left != 0 && ticks < 1000) {
			int const next = Step(left, rate, false);
			closer = closer && std::abs(next) < std::abs(left) && (next == 0 || (next > 0) == (left > 0));
			left = next;
			++ticks;
		}
		own_rate = own_rate && ticks == (all + rate - 1) / rate;
	}
	Check(closer, "every tick brings it closer and never past");
	Check(own_rate, "it takes as long as the machine takes to turn that far");
	Check(Step(9000, rate, true) == 9000 - UNDER_WAY * rate, "under way it comes round faster");
	Check(Step(0, rate, false) == 0, "and then it stays");
	Check(Turret_Step(9000, rate, false, 0) == Step(9000, rate, false) && Turret_Step(9000, rate, true, -300) == Step(9000, rate, true), "a turret that points ahead goes along with the hull");
	Check(Turret_Step(9000, rate, false, 0x3000) == 9000 - AIMING * rate && Turret_Step(-9000, rate, false, -0x3000) == -9000 + AIMING * rate, "one that aims is back on its target soon");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
