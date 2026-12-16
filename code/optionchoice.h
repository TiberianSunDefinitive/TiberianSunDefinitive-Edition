/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The options rows that show two SUN.INI settings as one choice. The keys stay as they were, so a file written by an
// older build reads the same. Pure logic, so the test can check it without the engine.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace OptionChoice {

inline int Step(int at, int direction, int count)
{
	return((at + (direction < 0 ? count - 1 : 1)) % count);
}

// Auto-save: Off, then the intervals offered ([Options] AutoSave and AutoSaveMinutes).
int const AUTOSAVE_MINUTES[] = {0, 2, 5, 10, 15};
int const AUTOSAVE_COUNT = 5;

/// The choice a pair of settings stands at; an interval set by hand counts as the nearest one offered.
inline int AutoSave_Choice(bool on, int minutes)
{
	if (!on) return(0);
	int at = 1;
	for (int index = 2; index < AUTOSAVE_COUNT; index++) {
		if (std::abs(AUTOSAVE_MINUTES[index] - minutes) < std::abs(AUTOSAVE_MINUTES[at] - minutes)) at = index;
	}
	return(at);
}

/// Off leaves the interval as it was.
inline void Set_AutoSave(int choice, bool & on, int & minutes)
{
	on = choice > 0;
	if (on) minutes = AUTOSAVE_MINUTES[std::clamp(choice, 1, AUTOSAVE_COUNT - 1)];
}

// Health bars ([Accessibility] HealthBars: 0 Default, 1 Damaged, 2 All; [Options] DamagedHealthBars, which only
// matters at Default).
enum BarsType {
	BARS_SELECTED,
	BARS_VEHICLES,
	BARS_DAMAGED,
	BARS_ALL,
	BARS_COUNT
};

inline int Bars_Choice(int health_bars, bool damaged_vehicles)
{
	if (health_bars <= 0) return(damaged_vehicles ? BARS_VEHICLES : BARS_SELECTED);
	return(health_bars == 1 ? BARS_DAMAGED : BARS_ALL);
}

/// The wider choices cover the damaged vehicles themselves and leave that setting as it was.
inline void Set_Bars(int choice, int & health_bars, bool & damaged_vehicles)
{
	health_bars = std::max(0, choice - 1);
	if (choice <= BARS_VEHICLES) damaged_vehicles = choice == BARS_VEHICLES;
}

// Duck for announcer: one level in steps of five percent, 0 off ([Audio] AnnouncerDuck and AnnouncerDuckAmount).
inline float Duck_Level(bool on, float amount)
{
	return(on ? std::clamp(amount, 0.0f, 1.0f) : 0.0f);
}

/// Off leaves the stored amount as it was.
inline void Set_Duck(float level, bool & on, float & amount)
{
	level = std::clamp(std::round(level * 20.0f) / 20.0f, 0.0f, 1.0f);
	on = level > 0.0f;
	if (on) amount = level;
}

}
