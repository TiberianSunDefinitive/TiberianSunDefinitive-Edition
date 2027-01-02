/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "carryallrules.h"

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

} // namespace


int main()
{
	using namespace CarryallRules;

	// Is_Low_Loaded_Carryall and On_Ground / In_Air threshold at 100 AGL.
	Check(Is_Low_Loaded_Carryall(true, 100, true), "loaded carryall at 100 AGL is low loaded");
	Check(Is_Low_Loaded_Carryall(true, 0, true), "loaded carryall at 0 AGL is low loaded");
	Check(!Is_Low_Loaded_Carryall(true, 101, true), "loaded carryall above 100 AGL is not low loaded");
	Check(!Is_Low_Loaded_Carryall(true, 100, false), "empty carryall at 100 AGL is not low loaded");
	Check(!Is_Low_Loaded_Carryall(false, 100, true), "limbo carryall is not low loaded");

	Check(On_Ground_State(true, 100, true, false) && !In_Air_State(true, 100, true, true),
		"loaded carryall at 100 AGL counts as On_Ground and not In_Air");
	Check(!On_Ground_State(true, 101, true, true) && In_Air_State(true, 101, true, false),
		"loaded carryall at 101 AGL counts as In_Air and not On_Ground");
	Check(!On_Ground_State(false, 50, true, false) && !In_Air_State(false, 50, true, false),
		"limbo loaded carryall is neither On_Ground nor In_Air");
	Check(On_Ground_State(true, 50, false, true) && !In_Air_State(true, 50, false, false),
		"unloaded carryall defers to base On_Ground/In_Air");

	// Exclusion from THREAT_AIR and SAM target tracking, inclusion in allied healer & cell ally/enemy rules.
	Check(!Air_Scan_Accepts(true, true), "THREAT_AIR excludes low loaded carryall");
	Check(Air_Scan_Accepts(true, false), "THREAT_AIR accepts high or empty aircraft");
	Check(Air_Scan_Accepts(false, false), "THREAT_AIR accepts airborne jumpjet infantry");

	Check(SAM_Drops_Target(true, 100, true), "SAM drops low loaded carryall even at height 100");
	Check(SAM_Drops_Target(true, 0, false), "SAM drops landed aircraft at height 0");
	Check(!SAM_Drops_Target(true, 200, false), "SAM keeps airborne aircraft");

	Check(Allied_Healer_Altitude_OK(100, true), "allied mechanic may heal low loaded carryall at 100 AGL");
	Check(!Allied_Healer_Altitude_OK(100, false), "allied mechanic skips non-low-loaded aircraft above ground");
	Check(Allied_Healer_Altitude_OK(0, false), "allied mechanic heals landed aircraft");

	// Evaluate_Cell ally/enemy matching.
	Check(Cell_Ally_Enemy_OK(true, false, false, true, true, false), "healer picks damaged allied carryall");
	Check(!Cell_Ally_Enemy_OK(true, false, false, false, true, false), "healer skips full-HP allied carryall");
	Check(!Cell_Ally_Enemy_OK(true, false, false, true, false, false), "healer skips enemy carryall");
	Check(Cell_Ally_Enemy_OK(false, false, false, true, false, false), "combat unit picks enemy carryall");
	Check(!Cell_Ally_Enemy_OK(false, false, false, true, true, false), "combat unit skips allied carryall");
	Check(Cell_Ally_Enemy_OK(false, false, false, true, true, true), "berzerk soldier picks allied carryall");

	// Holds_Loaded_Water_Hover (D2: loaded carryall holds cruise hover over open water indefinitely).
	Check(Holds_Loaded_Water_Hover(true, true, true, true, false, false, false, true), "loaded carryall airborne over water holds hover");
	Check(!Holds_Loaded_Water_Hover(true, true, true, true, false, false, false, false), "classic rules disable loaded water hover");
	Check(!Holds_Loaded_Water_Hover(false, true, true, true, false, false, false, true), "non-carryall never gets loaded water hover");
	Check(!Holds_Loaded_Water_Hover(true, false, true, true, false, false, false, true), "empty carryall does not get loaded water hover");
	Check(!Holds_Loaded_Water_Hover(true, true, false, true, false, false, false, true), "loaded carryall over land/bridge does not trigger water hover");
	Check(!Holds_Loaded_Water_Hover(true, true, true, false, false, false, false, true), "not-yet-airborne carryall waits to climb before holding");
	Check(!Holds_Loaded_Water_Hover(true, true, true, true, true, false, false, true), "team-controlled carryall is left to its team");
	Check(!Holds_Loaded_Water_Hover(true, true, true, true, false, true, false, true), "loaner carryall keeps retreat/drop behavior");
	Check(!Holds_Loaded_Water_Hover(true, true, true, true, false, false, true, true), "docking carryall proceeds to its building");

	return(Failures == 0 ? 0 : 1);
}
