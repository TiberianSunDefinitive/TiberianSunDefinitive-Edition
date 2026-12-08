/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

// The earshot gate and the herd limiter of the Tiberium lifeform sounds.

#include "lifesound.h"

#include <cstdint>
#include <cstdio>

namespace {

using namespace LifeSound;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

void Test_Earshot(void)
{
	Check(Within_Earshot(0.0f, 0.0f), "on screen is heard");
	Check(Within_Earshot((float)EARSHOT_PIXELS, 0.0f), "right at the margin is heard");
	Check(!Within_Earshot(EARSHOT_PIXELS + 1.0f, 0.0f), "past the margin on x is silent");
	Check(!Within_Earshot(0.0f, 5000.0f), "far off the view on y is silent");
}

void Test_Same_Sound(void)
{
	Limiter l;
	Check(Allow(l, 1, 0, 0, 1000), "the first start is allowed");
	Check(!Allow(l, 1, 100000, 100000, 1000 + SAME_GAP_MS - 1), "the same sound far away, too soon, is refused");
	Check(Allow(l, 1, 100000, 100000, 1000 + SAME_GAP_MS), "the same sound after the gap is allowed");
}

void Test_Herd(void)
{
	Limiter l;
	Check(Allow(l, 1, 0, 0, 5000), "one fiend starts");
	Check(!Allow(l, 2, 3 * 256, 0, 5000 + HERD_GAP_MS - 1), "a neighbour another sound is held back");
	Check(Allow(l, 2, 40 * 256, 0, 5100), "a far group is not held by the herd rule");
	Check(Allow(l, 3, 3 * 256, 0, 5000 + HERD_GAP_MS + 200), "the neighbour may start after the herd gap");
}

void Test_Window(void)
{
	Limiter l;
	int started = 0;
	for (int i = 0; i < 10; i++) {
		if (Allow(l, i, i * 100 * 256, 0, 10000 + (uint32_t)i * 50)) started++;
	}
	Check(started == WINDOW_STARTS, "a crowd is held to the window's starts");
	Check(Allow(l, 20, 0, 0, 10000 + WINDOW_MS + 500), "the window empties with time");
}

void Test_Clock_Wrap(void)
{
	Limiter l;
	uint32_t const late = 0xFFFFFF00u;
	Check(Allow(l, 1, 0, 0, late), "a start just before the clock wraps");
	Check(!Allow(l, 1, 0, 0, late + 300u), "the gap holds across the wrap");
	Check(Allow(l, 1, 0, 0, late + HERD_GAP_MS + 10u), "and ends after it");
}

void Test_Bus_And_Trim(void)
{
	Check(!LIFEFORM_BUS_AMBIENT, "lifeform sounds route to spatial effects bus (Bus 1), not ambient Bus 0");
	Check(Lifeform_Trim(0.75f) == 0.75f, "lifeform trim passes EffectsOther through directly");
	Check(Lifeform_Trim(-0.5f) == 0.0f, "negative trim clamps to zero");
	Check(Lifeform_Trim(2.0f) == 1.0f, "trim above 1 clamps to unity");
}

}

int main(void)
{
	Test_Earshot();
	Test_Same_Sound();
	Test_Herd();
	Test_Window();
	Test_Clock_Wrap();
	Test_Bus_And_Trim();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
