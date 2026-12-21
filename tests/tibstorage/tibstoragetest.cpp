/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tibstorage.h"

#include <climits>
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
	using namespace TiberiumStorage;

	// Storage enabled (stock defaults).
	Check(!Pays_Directly(true, true, true, false), "campaign human uses storage");
	Check(!Pays_Directly(true, true, false, false), "campaign AI uses storage");
	Check(!Pays_Directly(true, false, true, false), "skirmish human uses storage");
	Check(Pays_Directly(true, false, false, false), "classic skirmish AI paid directly");
	Check(!Pays_Directly(true, false, false, true), "storage-bound skirmish AI uses storage");

	// Storage disabled (TiberiumStorage=no).
	Check(Pays_Directly(false, true, true, true), "storage off pays campaign human directly");
	Check(Pays_Directly(false, true, false, true), "storage off pays campaign AI directly");
	Check(Pays_Directly(false, false, true, true), "storage off pays skirmish human directly");
	Check(Pays_Directly(false, false, false, true), "storage off pays storage-bound AI directly");

	// Silo warnings.
	Check(Should_Warn_Silos_Needed(true, 100, 71), "warns when free capacity < 30 and cap > 50");
	Check(!Should_Warn_Silos_Needed(true, 100, 70), "does not warn at exact free capacity 30");
	Check(!Should_Warn_Silos_Needed(true, 50, 50), "does not warn when capacity <= 50");
	Check(!Should_Warn_Silos_Needed(false, 100, 100), "storage off suppresses silo warning");

	// Harvester storage waits.
	Check(Harvester_Waits_For_Storage(true, true, false), "human waits when storage enabled");
	Check(Harvester_Waits_For_Storage(true, false, true), "storage-bound AI waits when enabled");
	Check(!Harvester_Waits_For_Storage(true, false, false), "classic AI does not wait");
	Check(!Harvester_Waits_For_Storage(false, true, true), "storage off disables harvester waits");

	// Safe credit arithmetic.
	Check(Add_Credits(100, 4, 25) == 200, "adds bails * value normally");
	Check(Add_Credits(100, 0, 25) == 100, "zero bails leaves credits unchanged");
	Check(Add_Credits(100, -2, 25) == 100, "negative bails ignored");
	Check(Add_Credits(100, 4, 0) == 100, "zero credit value leaves credits unchanged");
	Check(Add_Credits(INT_MAX - 10, 5, 20) == INT_MAX, "overflow clamps to INT_MAX");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
