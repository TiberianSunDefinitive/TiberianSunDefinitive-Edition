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

	// The two sections of SUN.INI: -1 absent, 0 off, 1 on.
	Check(Merge_Switch(-1, -1), "no keys in either section: on by default");
	Check(Merge_Switch(1, -1) && Merge_Switch(-1, 1) && Merge_Switch(1, 1), "on in one section, absent or on in the other: on");
	Check(!Merge_Switch(0, -1) && !Merge_Switch(0, 1), "[Discord] off turns it off");
	Check(!Merge_Switch(-1, 0), "an old SUN.INI with only [CnCNet] off stays off");
	Check(!Merge_Switch(1, 0), "[CnCNet] DiscordStatus=0 wins over [Discord] Status=1");

	// The test harness (bench/isolation.ps1 Set-DiscordOffInIni) writes [CnCNet] DiscordStatus=0 and
	// DiscordInvites=0 and runs in background mode: nothing may reach Discord whatever [Discord] holds.
	for (int discord_status = -1; discord_status <= 1; discord_status++) {
		for (int discord_invites = -1; discord_invites <= 1; discord_invites++) {
			for (int background = 0; background <= 1; background++) {
				PlanType const harness = Decide(Merge_Switch(discord_status, 0), Merge_Switch(discord_invites, 0), background != 0);
				char what[96];
				std::snprintf(what, sizeof(what), "harness INI, [Discord] status %d invites %d, background %d: off", discord_status, discord_invites, background);
				Check(!harness.Status && !harness.Invites && !Launch_Key_Needs_Write(harness, "", "\"a.exe\""), what);
			}
			PlanType const background_only = Decide(Merge_Switch(discord_status, 1), Merge_Switch(discord_invites, 1), true);
			Check(!background_only.Status && !background_only.Invites, "background mode alone keeps every switch combination off");
		}
	}

	char const * const fallback = "1571700625933213778";
	Check(Merge_App_Id("", "", fallback) == fallback, "no app ID anywhere: the default");
	Check(Merge_App_Id(fallback, "42", fallback) == "42", "[CnCNet] DiscordAppId set by a CnCNet client is kept");
	Check(Merge_App_Id("77", "42", fallback) == "77", "[Discord] AppId set by the player wins");
	Check(Merge_App_Id("77", "", fallback) == "77", "[Discord] AppId alone");
	Check(Merge_App_Id(fallback, fallback, fallback) == fallback, "both default: the default");

	// The pipe from Game.exe never depends on the bridge (the 26.12.6 regression: an installed bridge closed it).
	for (int bits = 0; bits < 8; bits++) {
		PlanType const plan = Decide((bits & 1) != 0, (bits & 2) != 0, false);
		bool const bridge = (bits & 4) != 0;
		RoutesType const routes = Presence_Routes(plan, bridge);
		char what[96];
		std::snprintf(what, sizeof(what), "routes: status %d invites %d bridge %d", plan.Status, plan.Invites, bridge);
		Check(routes.Pipe == plan.Status && routes.Bridge == bridge, what);
	}
	Check(Presence_Routes(Decide(true, true, false), true).Pipe, "with the bridge installed the pipe still runs");
	Check(!Presence_Routes(Decide(true, true, true), true).Pipe, "background mode: no pipe even with the bridge");

	PlanType const on = Decide(true, true, false);
	Check(Launch_Key_Needs_Write(on, "", "\"a.exe\""), "launch key missing is written");
	Check(Launch_Key_Needs_Write(on, "\"b.exe\"", "\"a.exe\""), "launch key with another path is written");
	Check(!Launch_Key_Needs_Write(on, "\"a.exe\"", "\"a.exe\""), "launch key already right is not rewritten");
	Check(!Launch_Key_Needs_Write(Decide(true, false, false), "", "\"a.exe\""), "no launch key without invites");
	Check(!Launch_Key_Needs_Write(Decide(true, true, true), "", "\"a.exe\""), "no launch key in background mode");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
