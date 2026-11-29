/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which changes of owner count as a capture for tags, kill records and score.

#include "captureswap.h"

#include <cstdio>

int main(void)
{
	int failures = 0;
	auto check = [&](bool condition, char const * what) {
		std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
		if (!condition) failures++;
	};

	using CaptureSwap::Is_Silent_Transfer;
	check(!Is_Silent_Transfer(false, false, true), "an engineer capture in the campaign is a capture");
	check(!Is_Silent_Transfer(false, false, false), "a capture in skirmish is a capture");
	check(Is_Silent_Transfer(false, true, true), "a campaign garrison transfer is silent");
	check(!Is_Silent_Transfer(false, true, false), "a skirmish garrison transfer keeps its capture record");
	check(Is_Silent_Transfer(true, false, false), "a musical chairs swap is silent");
	check(Is_Silent_Transfer(true, true, true), "a swap stays silent with every flag set");
	return failures == 0 ? 0 : 1;
}
