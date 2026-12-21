/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #460 (ShowTimer, ShowSuperTimers, ToggleSuperTimers).

#include "alertlist.h"
#include "supertimer.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string Slice_Function(std::string const & src, char const * start_marker, char const * end_marker)
{
	std::size_t const start = src.find(start_marker);
	if (start == std::string::npos) {
		return {};
	}
	std::size_t const end = src.find(end_marker, start);
	if (end == std::string::npos) {
		return src.substr(start);
	}
	return src.substr(start, end - start);
}

void Test_Timer_Rules(void)
{
	// Existing 2-arg Alert_List_Shows stays intact.
	Check(Alert_List_Shows(false, true), "2-arg alert list shows normal super weapon");
	Check(!Alert_List_Shows(true, true), "2-arg alert list hides support power");
	Check(!Alert_List_Shows(false, false), "2-arg alert list hides ShowInAlertList=no");

	// New 3-arg Alert_List_Shows includes ShowTimer.
	Check(Alert_List_Shows(false, true, true), "3-arg alert list shows when all three allow");
	Check(!Alert_List_Shows(false, true, false), "3-arg alert list hides when ShowTimer=no");
	Check(!Alert_List_Shows(false, false, true), "3-arg alert list hides when ShowInAlertList=no");
	Check(!Alert_List_Shows(true, true, true), "3-arg alert list hides support power");

	// Toggle rules.
	Check(!SuperTimer::Can_Toggle(true), "cannot toggle in campaign");
	Check(SuperTimer::Can_Toggle(false), "can toggle outside campaign");
	Check(SuperTimer::Toggle_State(true, true), "campaign toggle keeps true");
	Check(!SuperTimer::Toggle_State(false, true), "campaign toggle keeps false");
	Check(!SuperTimer::Toggle_State(true, false), "skirmish/mp toggle flips true to false");
	Check(SuperTimer::Toggle_State(false, false), "skirmish/mp toggle flips false to true");

	// All 8 combinations of Should_Show_Panel.
	Check(SuperTimer::Should_Show_Panel(true, true, true), "global on, local on, campaign -> shown");
	Check(SuperTimer::Should_Show_Panel(true, false, true), "global on, local off, campaign -> shown");
	Check(!SuperTimer::Should_Show_Panel(false, true, true), "global off, local on, campaign -> hidden");
	Check(!SuperTimer::Should_Show_Panel(false, false, true), "global off, local off, campaign -> hidden");
	Check(SuperTimer::Should_Show_Panel(true, true, false), "global on, local on, non-campaign -> shown");
	Check(!SuperTimer::Should_Show_Panel(true, false, false), "global on, local off, non-campaign -> hidden");
	Check(!SuperTimer::Should_Show_Panel(false, true, false), "global off, local on, non-campaign -> hidden");
	Check(!SuperTimer::Should_Show_Panel(false, false, false), "global off, local off, non-campaign -> hidden");

	// Should_Show_Weapon truth checks.
	Check(SuperTimer::Should_Show_Weapon(true, false, true, true, false), "eligible weapon shows");
	Check(!SuperTimer::Should_Show_Weapon(false, false, true, true, false), "absent weapon hidden");
	Check(!SuperTimer::Should_Show_Weapon(true, true, true, true, false), "support power hidden");
	Check(!SuperTimer::Should_Show_Weapon(true, false, false, true, false), "ShowInAlertList=no hidden");
	Check(!SuperTimer::Should_Show_Weapon(true, false, true, false, false), "ShowTimer=no hidden");
	Check(!SuperTimer::Should_Show_Weapon(true, false, true, true, true), "passive MP house hidden");
}

void Test_Source_Contracts(void)
{
	std::string const supr = Read_File("code/suprtype.cpp");
	std::string const crc = Slice_Function(supr, "void SuperWeaponTypeClass::Compute_CRC", "int SuperWeaponTypeClass::Fetch_Heap_ID");
	std::string const ser = Slice_Function(supr, "void SuperWeaponTypeClass::Serialize", "RTTIType SuperWeaponTypeClass::Fetch_RTTI");
	Check(supr.find("IsShowTimer = ini.Get_Bool(IniName, \"ShowTimer\", IsShowTimer);") != std::string::npos
		&& supr.find("Alert_List_Shows(IsSupportPower, IsInAlertList, IsShowTimer)") != std::string::npos
		&& crc.find("IsShowTimer") == std::string::npos
		&& ser.find("IsShowTimer") == std::string::npos,
		"suprtype.cpp wires ShowTimer locally without CRC/Serialize");

	std::string const opts = Read_File("code/options.cpp");
	Check(opts.find("ShowSuperTimers(true)") != std::string::npos
		&& opts.find("ConfigINI.Get_Bool(\"Options\", \"ShowSuperTimers\", ShowSuperTimers)") != std::string::npos
		&& opts.find("ConfigINI.Put_Bool(\"Options\", \"ShowSuperTimers\", ShowSuperTimers)") != std::string::npos,
		"options.cpp defaults, loads, and saves ShowSuperTimers");

	std::string const rules = Read_File("code/rules.cpp");
	Check(rules.find("SuperWeaponTypes[i]->IsShowTimer = true;") != std::string::npos,
		"rules.cpp resets IsShowTimer in Restore_Local_Presentation");

	std::string const hud = Read_File("code/hud.cpp");
	Check(hud.find("void Hud_Toggle_Super_Timers(void)") != std::string::npos
		&& hud.find("SuperTimer::Should_Show_Panel(Options.ShowSuperTimers, _ShowSuperTimers, Session.Type == GAME_NORMAL)") != std::string::npos
		&& hud.find("house->Class->IsMultiplayPassive") != std::string::npos
		&& hud.find("_ShowSuperTimers = true;") != std::string::npos,
		"hud.cpp enforces panel toggle, resets per match, and skips passive MP houses");

	std::string const init = Read_File("code/init.cpp");
	Check(init.find("return(\"ToggleSuperTimers\");") != std::string::npos
		&& init.find("AllCommands.Add(new ToggleSuperTimersCommandClass);") != std::string::npos,
		"init.cpp registers ToggleSuperTimers command");
}

}

int main(void)
{
	Test_Timer_Rules();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
