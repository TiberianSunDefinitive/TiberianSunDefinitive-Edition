/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The options rows that stand for two SUN.INI settings (optionchoice.h): settings to choice and back.

#include "optionchoice.h"

#include <cmath>
#include <cstdio>

using namespace OptionChoice;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) ++Failures;
}


static bool Near(float a, float b)
{
	return(std::fabs(a - b) < 0.0001f);
}


static void Test_AutoSave(void)
{
	Check(AutoSave_Choice(true, 5) == 2, "auto-save on, 5 minutes reads as 5 minutes");
	Check(AutoSave_Choice(false, 5) == 0, "auto-save off reads as Off whatever the interval");
	Check(AutoSave_Choice(true, 3) == 1 && AutoSave_Choice(true, 12) == 3 && AutoSave_Choice(true, 60) == 4,
		"an interval set by hand reads as the nearest one offered");

	bool round = true;
	for (int choice = 0; choice < AUTOSAVE_COUNT; choice++) {
		bool on = choice == 0;
		int minutes = 7;
		Set_AutoSave(choice, on, minutes);
		round = round && AutoSave_Choice(on, minutes) == choice && on == (choice > 0) && minutes == (choice > 0 ? AUTOSAVE_MINUTES[choice] : 7);
	}
	Check(round, "every auto-save choice writes its pair and reads back, Off keeps the interval");
}


static void Test_Bars(void)
{
	Check(Bars_Choice(1, true) == BARS_DAMAGED && Bars_Choice(1, false) == BARS_DAMAGED, "HealthBars=Damaged reads as damaged units and structures");
	Check(Bars_Choice(0, true) == BARS_VEHICLES && Bars_Choice(0, false) == BARS_SELECTED, "HealthBars=Default splits on DamagedHealthBars");
	Check(Bars_Choice(2, true) == BARS_ALL && Bars_Choice(2, false) == BARS_ALL, "HealthBars=All reads as all");

	bool round = true;
	bool kept = true;
	for (int before = 0; before < 2; before++) {
		for (int choice = 0; choice < BARS_COUNT; choice++) {
			int bars = 0;
			bool vehicles = before != 0;
			Set_Bars(choice, bars, vehicles);
			round = round && Bars_Choice(bars, vehicles) == choice;
			if (choice >= BARS_DAMAGED) kept = kept && vehicles == (before != 0);
		}
	}
	Check(round, "every health bar choice writes its pair and reads back");
	Check(kept, "the wider choices leave DamagedHealthBars as it was");
}


static void Test_Duck(void)
{
	Check(Duck_Level(false, 1.0f) == 0.0f, "ducking off reads as Off whatever the amount");
	Check(Near(Duck_Level(true, 0.4f), 0.4f), "ducking on reads as its amount");

	bool round = true;
	for (int step = 0; step <= 20; step++) {
		bool on = step == 0;
		float amount = 0.33f;
		Set_Duck(step / 20.0f, on, amount);
		round = round && on == (step > 0) && Near(Duck_Level(on, amount), step / 20.0f) && Near(amount, step > 0 ? step / 20.0f : 0.33f);
	}
	Check(round, "every duck step writes its pair and reads back, Off keeps the amount");

	bool on = true;
	float amount = 0.5f;
	Set_Duck(0.01f, on, amount);
	Check(!on && amount == 0.5f, "the lowest end of the slider is Off");
}


static void Test_Step(void)
{
	Check(Step(0, -1, 5) == 4 && Step(4, 1, 5) == 0 && Step(2, 1, 5) == 3, "the cyclers wrap both ways");
}


int main(void)
{
	Test_AutoSave();
	Test_Bars();
	Test_Duck();
	Test_Step();
	return(Failures == 0 ? 0 : 1);
}
