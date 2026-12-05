/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// HoverInPlace=: when an aircraft stays up on guard instead of landing or heading home (hoverhold.h).

#include "hoverhold.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using HoverHold::State;
	using HoverHold::Holds;

	State const hover{true, true, 4, false, false, false, true};
	Check(Holds(hover), "an armed HoverInPlace craft with rounds left holds its height after a move");

	State stock = hover;
	stock.Key = false;
	Check(!Holds(stock), "a stock craft (no HoverInPlace) lands or goes home as before");

	State empty = hover;
	empty.Ammo = 0;
	Check(!Holds(empty), "out of ammunition: it goes home to rearm");

	State unlimited = hover;
	unlimited.Ammo = -1;
	Check(Holds(unlimited), "a craft with no ammunition limit keeps hovering");

	State unarmed = hover;
	unarmed.Armed = false;
	Check(!Holds(unarmed), "an unarmed transport still lands where it is sent");

	State docking = hover;
	docking.Docking = true;
	Check(!Holds(docking), "sent to a pad or repair bay: it lands there");

	State loaner = hover;
	loaner.Loaner = true;
	Check(!Holds(loaner), "a reinforcement or support craft keeps its own leave-the-map rules");

	State team = hover;
	team.InTeam = true;
	Check(!Holds(team), "an AI team craft is left to its team");

	State grounded = hover;
	grounded.InAir = false;
	Check(!Holds(grounded), "a craft on the ground does not take off by itself");

	// Sent onto water (Definitive rules): any craft hovers there for WATER_TICKS, armed or not, then goes home.
	State water{false, true, 4, false, false, false, true, HoverHold::WATER_TICKS};
	Check(Holds(water), "a stock gunship sent onto water hovers there");
	State water_transport = water;
	water_transport.Armed = false;
	water_transport.Ammo = -1;
	Check(Holds(water_transport), "an unarmed transport sent onto water hovers too instead of landing on it");
	State water_empty = water;
	water_empty.Ammo = 0;
	Check(!Holds(water_empty), "out of ammunition over water: it goes home to rearm");
	State water_done = water;
	water_done.WaterTicks = 0;
	Check(!Holds(water_done), "when the time is up a stock craft goes home");
	State water_team = water;
	water_team.InTeam = true;
	Check(!Holds(water_team), "an AI team craft over water is left to its team");

	using HoverHold::Water_Tick;
	Check(Water_Tick(180, true, false) == 180, "the time does not run while the craft takes off and flies to the water");
	Check(Water_Tick(180, false, true) == 179, "it runs one tick per tick while the craft hovers or fights");
	Check(Water_Tick(1, false, true) == 0 && Water_Tick(0, false, true) == 0, "it stops at zero");
	Check(Water_Tick(90, false, false) == 0, "a craft that is down has no water time left");
	int ticks = HoverHold::WATER_TICKS;
	int count = 0;
	while (ticks > 0) {
		ticks = Water_Tick(ticks, false, true);
		count++;
	}
	Check(count == 180, "a craft hovers 180 ticks (12 seconds) over water");

	return(Failures == 0 ? 0 : 1);
}
