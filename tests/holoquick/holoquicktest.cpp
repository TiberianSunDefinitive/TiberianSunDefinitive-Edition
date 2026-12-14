/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holoquick.h"

#include <cstdio>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

int main()
{
	using HoloQuick::CampaignCandidateType;
	using HoloQuick::Continue_Target;

	// Nothing to continue.
	CHECK(Continue_Target({}) == -1);
	CHECK(Continue_Target({{false, "2026-12-01 10:00:00"}, {false, ""}}) == -1);

	// A fresh profile: every campaign has its first mission next and no win; the first in order.
	CHECK(Continue_Target({{true, ""}, {true, ""}, {true, ""}, {true, ""}}) == 0);

	// The newest win decides; a finished campaign (no next mission) is passed over however new.
	CHECK(Continue_Target({{true, "2026-11-30 21:00:00"}, {true, "2026-12-10 09:15:00"}, {false, "2026-12-11 20:00:00"}, {true, ""}}) == 1);
	CHECK(Continue_Target({{true, ""}, {false, ""}, {true, "2026-01-02 00:00:00"}}) == 2);

	// Equal times keep the menu's order.
	CHECK(Continue_Target({{true, "2026-12-10 09:15:00"}, {true, "2026-12-10 09:15:00"}}) == 0);

	CHECK(HoloQuick::Session_Text(12) == "00:12");
	CHECK(HoloQuick::Session_Text(3599) == "59:59");
	CHECK(HoloQuick::Session_Text(3600 * 11 + 40 * 60) == "11 H 40");
	CHECK(HoloQuick::Session_Text(-5) == "00:00");

	if (Failures == 0) std::printf("holoquick: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
