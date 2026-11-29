/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the schedule of the soak run's event injector.

#include "soakplan.h"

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

}	// namespace


int main(void)
{
	SoakPlan off;
	off.Configure(0, 5, 0);
	Check(!off.Enabled() && !off.Due(100000), "a zero interval never acts");

	SoakPlan plan;
	plan.Configure(60, 7, 1);
	Check(plan.Enabled(), "a positive interval enables the plan");
	Check(!plan.Due(59), "nothing is due before the first interval");
	Check(plan.Due(60), "the first order is due on the interval");
	Check(!plan.Due(60), "it is due once per scheduling");

	int count = 0;
	int last = 60;
	bool spaced = true;
	for (int frame = 61; frame < 6000; frame++) {
		if (plan.Due(frame)) {
			count++;
			spaced = spaced && frame - last >= 60 && frame - last <= 60 + 16 + 1;
			last = frame;
		}
	}
	Check(count > 60 && count < 100, "about one order per interval over a long run");
	Check(spaced, "orders stay between one interval and a quarter more apart");

	SoakPlan a;
	SoakPlan b;
	SoakPlan c;
	a.Configure(60, 7, 1);
	b.Configure(60, 7, 1);
	c.Configure(60, 7, 2);
	bool same = true;
	bool differs = false;
	for (int i = 0; i < 50; i++) {
		unsigned int const x = a.Next();
		same = same && x == b.Next();
		differs = differs || x != c.Next();
	}
	Check(same, "the same seed and house give the same sequence");
	Check(differs, "another house gives another sequence");

	int kinds[3] = {0, 0, 0};
	for (int i = 0; i < 2000; i++) {
		kinds[a.Pick_Order()]++;
	}
	Check(kinds[0] > kinds[1] && kinds[0] > kinds[2] && kinds[1] > 0 && kinds[2] > 0, "moves dominate and every kind occurs");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
