/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which parts of the Discord integration run (discordpolicy.h).

#include "discordpolicy.h"

#include <cstdio>

using namespace DiscordPolicy;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main(void)
{
	for (int bits = 0; bits < 8; bits++) {
		bool const status = (bits & 1) != 0;
		bool const invites = (bits & 2) != 0;
		bool const background = (bits & 4) != 0;
		PlanType const plan = Decide(status, invites, background);
		char what[96];
		std::snprintf(what, sizeof(what), "status %d invites %d background %d", status, invites, background);
		bool const want_status = status && !background;
		bool const want_invites = want_status && invites;
		Check(plan.Status == want_status && plan.Invites == want_invites, what);
	}
	Check(!Decide(true, true, true).Status && !Decide(true, true, true).Invites, "background cuts off status and invites with both keys on");
	Check(Decide(true, false, false).Status && !Decide(true, false, false).Invites, "status without invites");
	Check(!Decide(false, true, false).Invites, "invites need the status key");

	PlanType const on = Decide(true, true, false);
	Check(Launch_Key_Needs_Write(on, "", "\"a.exe\""), "launch key missing is written");
	Check(Launch_Key_Needs_Write(on, "\"b.exe\"", "\"a.exe\""), "launch key with another path is written");
	Check(!Launch_Key_Needs_Write(on, "\"a.exe\"", "\"a.exe\""), "launch key already right is not rewritten");
	Check(!Launch_Key_Needs_Write(Decide(true, false, false), "", "\"a.exe\""), "no launch key without invites");
	Check(!Launch_Key_Needs_Write(Decide(true, true, true), "", "\"a.exe\""), "no launch key in background mode");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
