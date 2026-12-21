/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "playernormal.h"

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
	// Full truth table for (has_player_normal, is_normal_difficulty, is_human_player).
	Check(!PlayerNormal::Uses_Player_Normal(false, false, false), "disabled easy AI uses normal table");
	Check(!PlayerNormal::Uses_Player_Normal(false, false, true), "disabled easy human uses normal table");
	Check(!PlayerNormal::Uses_Player_Normal(false, true, false), "disabled normal AI uses normal table");
	Check(!PlayerNormal::Uses_Player_Normal(false, true, true), "disabled normal human uses normal table");
	Check(!PlayerNormal::Uses_Player_Normal(true, false, false), "enabled non-normal AI uses standard table");
	Check(!PlayerNormal::Uses_Player_Normal(true, false, true), "enabled non-normal human uses standard table");
	Check(!PlayerNormal::Uses_Player_Normal(true, true, false), "enabled normal AI uses standard table");
	Check(PlayerNormal::Uses_Player_Normal(true, true, true), "enabled normal human selects PlayerNormal");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
