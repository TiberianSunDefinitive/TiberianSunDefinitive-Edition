/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "aiharvcount.h"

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
	// Defaults match stock [AI] Easy/Normal/Hard ratios when no custom list is supplied.
	Check(AIHarvCount::Multiplier(false, false, 0, nullptr, 0) == 2, "default easy skirmish multiplier is 2");
	Check(AIHarvCount::Multiplier(false, false, 1, nullptr, 0) == 2, "default normal skirmish multiplier is 2");
	Check(AIHarvCount::Multiplier(false, false, 2, nullptr, 0) == 1, "default hard skirmish multiplier is 1");
	Check(AIHarvCount::Multiplier(false, false, -5, nullptr, 0) == 2, "negative difficulty clamps to easy default");
	Check(AIHarvCount::Multiplier(false, false, 99, nullptr, 0) == 1, "high difficulty clamps to hard default");

	// Campaign singleplayer override forces 1 regardless of difficulty or custom list.
	int const custom[3] = {4, 3, 5};
	Check(AIHarvCount::Multiplier(true, true, 0, custom, 3) == 1, "campaign singleplayer override forces 1 on easy");
	Check(AIHarvCount::Multiplier(true, true, 1, custom, 3) == 1, "campaign singleplayer override forces 1 on normal");
	Check(AIHarvCount::Multiplier(true, true, 2, custom, 3) == 1, "campaign singleplayer override forces 1 on hard");
	Check(AIHarvCount::Multiplier(true, true, 0, nullptr, 0) == 1, "campaign singleplayer override forces 1 with defaults");

	// Disabling the singleplayer override lets campaign use custom or default list.
	Check(AIHarvCount::Multiplier(true, false, 0, custom, 3) == 4, "campaign without override reads custom easy");
	Check(AIHarvCount::Multiplier(true, false, 1, custom, 3) == 3, "campaign without override reads custom normal");
	Check(AIHarvCount::Multiplier(true, false, 2, custom, 3) == 5, "campaign without override reads custom hard");

	// Non-campaign ignores one_in_singleplayer flag.
	Check(AIHarvCount::Multiplier(false, true, 0, custom, 3) == 4, "skirmish ignores singleplayer override");
	Check(AIHarvCount::Multiplier(false, true, 1, custom, 3) == 3, "skirmish normal ignores singleplayer override");

	// Custom list clamping and non-negative clamping.
	int const short_list[2] = {3, -2};
	Check(AIHarvCount::Multiplier(false, false, -1, short_list, 2) == 3, "negative difficulty clamps to first custom entry");
	Check(AIHarvCount::Multiplier(false, false, 1, short_list, 2) == 0, "negative custom entry clamps to 0");
	Check(AIHarvCount::Multiplier(false, false, 5, short_list, 2) == 0, "high difficulty clamps to last custom entry");

	int const single_entry[1] = {7};
	Check(AIHarvCount::Multiplier(false, false, 2, single_entry, 1) == 7, "single-entry custom list applies to all difficulties");
	Check(AIHarvCount::Multiplier(false, false, 0, custom, 0) == 2, "zero count falls back to default table");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
