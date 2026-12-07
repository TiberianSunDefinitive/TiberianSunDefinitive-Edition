/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "mainloop.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_Text(char const * rel_path)
{
	std::string full = std::string(SOURCE_ROOT) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

}	// namespace

int main(void)
{
	Check(InputLock_Should_Execute(false, true, false, false), "unlocked allows any bound command");
	Check(InputLock_Should_Execute(false, false, false, false), "unlocked allows unbound key");

	// Locked: only bound "Options" command or unbound plain Escape may run.
	Check(InputLock_Should_Execute(true, true, true, false), "locked allows bound Options command on any key");
	Check(InputLock_Should_Execute(true, true, true, true), "locked allows Escape when bound to Options");
	Check(!InputLock_Should_Execute(true, true, false, true), "locked blocks Escape when bound to a non-Options command");
	Check(!InputLock_Should_Execute(true, true, false, false), "locked blocks non-Options bound hotkeys");
	Check(InputLock_Should_Execute(true, false, false, true), "locked allows unbound Escape for Queue_Options");
	Check(!InputLock_Should_Execute(true, false, false, false), "locked blocks unbound game keys");

	std::string const mainloop = Read_Text("code/mainloop.cpp");
	size_t const lock_pos = mainloop.find("Scen != NULL && Scen->IsInputLocked");
	size_t const beacon_pos = mainloop.find("Beacon_Keyboard(input)");
	size_t const drop_pos = mainloop.find("Drop_LZ_Keyboard(input)");
	size_t const move_pos = mainloop.find("MovePreview::Keyboard(input)");
	size_t const order_pos = mainloop.find("Order_Mode_Keyboard(input)");
	size_t const taunt_pos = mainloop.find("Taunt_Keyboard(input)");
	Check(lock_pos != std::string::npos
		&& beacon_pos != std::string::npos && lock_pos < beacon_pos
		&& drop_pos != std::string::npos && lock_pos < drop_pos
		&& move_pos != std::string::npos && lock_pos < move_pos
		&& order_pos != std::string::npos && lock_pos < order_pos
		&& taunt_pos != std::string::npos && lock_pos < taunt_pos,
		"Keyboard_Process checks IsInputLocked before beacons/drop-LZ/move-preview/orders/taunts");
	Check(mainloop.find("Find_Command(\"Options\")") != std::string::npos,
		"Keyboard_Process checks bound Options command during input lock");

	std::string const hud = Read_Text("code/hud.cpp");
	Check(hud.find("if (!(Scen != NULL && Scen->IsInputLocked) && Bay_Keyboard(input))") != std::string::npos,
		"Hud_Input guards Bay_Keyboard on !IsInputLocked");
	Check(hud.find("if (!(Scen != NULL && Scen->IsInputLocked) && input != KN_NONE && (input & KN_RLSE_BIT) == 0 && Map.IsSidebarActive && Grid_Keys_On()") != std::string::npos,
		"Hud_Input guards sidebar grid keys on !IsInputLocked");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
