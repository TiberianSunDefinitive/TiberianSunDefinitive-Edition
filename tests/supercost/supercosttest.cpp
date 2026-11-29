/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the state a super weapon button takes when the owner cannot pay: free powers never grey out,
// the storm and hold states outrank it, and the ready flash starts once per charge.

#include "supercost.h"

#include <cstdio>

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


SuperMoodInput Charged(int cost, int money)
{
	SuperMoodInput input = {};
	input.Ready = true;
	input.Can_Place = true;
	input.Cost = cost;
	input.Money = money;
	return(input);
}

}


int main()
{
	Check(!Super_Unaffordable(0, 0), "a free power is never unaffordable");
	Check(!Super_Unaffordable(500, 500), "exactly the cost is affordable");
	Check(Super_Unaffordable(500, 499), "one credit short is unaffordable");
	Check(!Super_Unaffordable(-5, 0), "a negative cost counts as free");

	Check(Super_Mood(Charged(0, 0)) == SUPER_MOOD_READY, "free and charged is ready with no money");
	Check(Super_Mood(Charged(800, 1000)) == SUPER_MOOD_READY, "charged and payable is ready");
	Check(Super_Mood(Charged(800, 799)) == SUPER_MOOD_FUNDS, "charged and short is funds");

	SuperMoodInput charging = {};
	charging.Cost = 800;
	charging.Money = 0;
	Check(Super_Mood(charging) == SUPER_MOOD_CHARGING, "still charging stays charging however poor");

	SuperMoodInput hold = Charged(800, 0);
	hold.Suspended = true;
	Check(Super_Mood(hold) == SUPER_MOOD_HOLD, "on hold outranks funds");

	SuperMoodInput storm = Charged(800, 0);
	storm.Can_Place = false;
	storm.Storm_Bound = true;
	Check(Super_Mood(storm) == SUPER_MOOD_STORM, "an ion storm outranks funds");

	Check(Super_Mood_Is_Charged(SUPER_MOOD_FUNDS) && Super_Mood_Is_Charged(SUPER_MOOD_READY), "ready and funds are both charged");
	Check(!Super_Mood_Is_Charged(SUPER_MOOD_CHARGING) && !Super_Mood_Is_Charged(SUPER_MOOD_HOLD) && !Super_Mood_Is_Charged(SUPER_MOOD_STORM), "charging, hold and storm are not charged");

	{
		bool flashed = false;
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_CHARGING), "no flash while charging");
		Check(Super_Flash_Starts(flashed, SUPER_MOOD_READY), "flash when it first becomes ready");
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_READY), "no second flash while it stays ready");
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_FUNDS), "no flash for funds");
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_READY), "money crossing the line does not flash again");
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_FUNDS) && !Super_Flash_Starts(flashed, SUPER_MOOD_READY), "money crossing back and forth stays quiet");
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_CHARGING), "fired and charging again");
		Check(Super_Flash_Starts(flashed, SUPER_MOOD_READY), "the next charge flashes again");
	}
	{
		bool flashed = false;
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_FUNDS), "charged while poor: no flash yet");
		Check(Super_Flash_Starts(flashed, SUPER_MOOD_READY), "first affordable moment of the charge flashes");
		Check(!Super_Flash_Starts(flashed, SUPER_MOOD_FUNDS) && !Super_Flash_Starts(flashed, SUPER_MOOD_READY), "and only that once");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return 1;
	}
	std::printf("all checks passed\n");
	return 0;
}
