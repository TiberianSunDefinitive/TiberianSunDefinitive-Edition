/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "revealshroud.h"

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
	// Action parameter 0 (default/omitted) and other values unfog; 1 preserves fog.
	Check(RevealShroud::Reveal_All_Should_Unfog(0), "param 0 reveals shroud and fog");
	Check(!RevealShroud::Reveal_All_Should_Unfog(1), "param 1 reveals shroud while keeping fog");
	Check(RevealShroud::Reveal_All_Should_Unfog(-1), "negative param keeps legacy unfog behavior");
	Check(RevealShroud::Reveal_All_Should_Unfog(2), "other non-1 param keeps legacy unfog behavior");

	// Start-of-match shroud/fog matrix.
	Check(!RevealShroud::Should_Start_Unshrouded_Keep_Fog(true, true), "shroud on and fog on keeps both");
	Check(!RevealShroud::Should_Start_Unshrouded_Keep_Fog(true, false), "shroud on and fog off keeps shroud");
	Check(RevealShroud::Should_Start_Unshrouded_Keep_Fog(false, true), "shroud off and fog on clears shroud only");
	Check(!RevealShroud::Should_Start_Unshrouded_Keep_Fog(false, false), "shroud off and fog off clears both");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
