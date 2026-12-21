/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #438 (KEYBOARD.INI [Hotkey] modifier keys).

#include "modkeys.h"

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

struct Slots
{
	int Fm1 = 0x12; // VK_MENU
	int Fm2 = 0x12;
	int Fa1 = 0x11; // VK_CONTROL
	int Fa2 = 0x11;
	int Sel1 = 0x10; // VK_SHIFT
	int Sel2 = 0x10;
	int Qm1 = 'Q';
	int Qm2 = 'Q';

	void Reset(void)
	{
		*this = Slots{};
	}
};

void Test_Validity_And_Apply(void)
{
	Check(ModKeys::Is_Valid_Binding('Z'), "plain key Z is valid");
	Check(ModKeys::Is_Valid_Binding(0x12), "VK_MENU is valid");
	Check(ModKeys::Is_Valid_Binding(0x0100 | 'A'), "modified key Shift+A is valid");
	Check(ModKeys::Is_Valid_Binding(0xFFFF), "0xFFFF upper boundary is valid");
	Check(!ModKeys::Is_Valid_Binding(0), "zero binding rejected");
	Check(!ModKeys::Is_Valid_Binding(-1), "negative binding rejected");
	Check(!ModKeys::Is_Valid_Binding(0x10000), "above 0xFFFF rejected");
	Check(!ModKeys::Is_Valid_Binding(0x0100), "modifier-only value with zero base byte rejected");

	int k1 = 0x12;
	int k2 = 0x12;
	Check(ModKeys::Apply_Entry('G', k1, k2) && k1 == 'G' && k2 == 'G',
		"valid Apply_Entry writes both slots");
	Check(!ModKeys::Apply_Entry(0, k1, k2) && k1 == 'G' && k2 == 'G',
		"invalid zero Apply_Entry preserves both slots");
	Check(!ModKeys::Apply_Entry(-5, k1, k2) && k1 == 'G' && k2 == 'G',
		"invalid negative Apply_Entry preserves both slots");
	Check(!ModKeys::Apply_Entry(0x0200, k1, k2) && k1 == 'G' && k2 == 'G',
		"modifier-only Apply_Entry preserves both slots");
}

void Test_Named_Entries_And_RoundTrip(void)
{
	Check(ModKeys::Is_Modifier_Entry("ForceMove"), "ForceMove recognized");
	Check(ModKeys::Is_Modifier_Entry("forceattack"), "forceattack recognized case-insensitively");
	Check(ModKeys::Is_Modifier_Entry("SELECT"), "SELECT recognized case-insensitively");
	Check(ModKeys::Is_Modifier_Entry("QueueMove"), "QueueMove recognized");
	Check(!ModKeys::Is_Modifier_Entry("SelectView"), "SelectView is not a modifier entry");
	Check(!ModKeys::Is_Modifier_Entry(nullptr), "null is not a modifier entry");

	Slots s;
	Check(ModKeys::Apply_Named_Entry("ForceMove", 'M', s.Fm1, s.Fm2, s.Fa1, s.Fa2, s.Sel1, s.Sel2, s.Qm1, s.Qm2)
		&& s.Fm1 == 'M' && s.Fm2 == 'M'
		&& s.Fa1 == 0x11 && s.Sel1 == 0x10 && s.Qm1 == 'Q',
		"updating ForceMove sets both slots and leaves other three untouched");

	Check(ModKeys::Apply_Named_Entry("fOrCeAtTaCk", 'F', s.Fm1, s.Fm2, s.Fa1, s.Fa2, s.Sel1, s.Sel2, s.Qm1, s.Qm2)
		&& s.Fa1 == 'F' && s.Fa2 == 'F',
		"mixed-case ForceAttack updates both slots");

	Check(ModKeys::Apply_Named_Entry("SELECT", 'S', s.Fm1, s.Fm2, s.Fa1, s.Fa2, s.Sel1, s.Sel2, s.Qm1, s.Qm2)
		&& s.Sel1 == 'S' && s.Sel2 == 'S',
		"uppercase Select updates both slots");

	Check(!ModKeys::Apply_Named_Entry("AttackMove", 'A', s.Fm1, s.Fm2, s.Fa1, s.Fa2, s.Sel1, s.Sel2, s.Qm1, s.Qm2),
		"unknown command returns false");

	// Recognized key with invalid value returns true (consumed) while keeping prior valid binding.
	Check(ModKeys::Apply_Named_Entry("QueueMove", 0, s.Fm1, s.Fm2, s.Fa1, s.Fa2, s.Sel1, s.Sel2, s.Qm1, s.Qm2)
		&& s.Qm1 == 'Q' && s.Qm2 == 'Q',
		"invalid QueueMove=0 keeps default Q in both slots");
	Check(ModKeys::Apply_Named_Entry("ForceMove", 0x0400, s.Fm1, s.Fm2, s.Fa1, s.Fa2, s.Sel1, s.Sel2, s.Qm1, s.Qm2)
		&& s.Fm1 == 'M' && s.Fm2 == 'M',
		"invalid modifier-only ForceMove keeps prior valid binding");

	// Simulate SUN.INI [Modifiers] -> KEYBOARD.INI [Hotkey] override -> save -> restart reload -> reset -> shipped KEYBOARD.INI.
	Slots rt;
	ModKeys::Apply_Entry('X', rt.Fm1, rt.Fm2); // SUN.INI [Modifiers]
	ModKeys::Apply_Named_Entry("ForceAttack", 'C', rt.Fm1, rt.Fm2, rt.Fa1, rt.Fa2, rt.Sel1, rt.Sel2, rt.Qm1, rt.Qm2); // KEYBOARD.INI
	int const saved_fm = rt.Fm1;
	int const saved_fa = rt.Fa1;
	int const saved_sel = rt.Sel1;
	int const saved_qm = rt.Qm1;
	rt.Reset();
	ModKeys::Apply_Named_Entry("ForceMove", saved_fm, rt.Fm1, rt.Fm2, rt.Fa1, rt.Fa2, rt.Sel1, rt.Sel2, rt.Qm1, rt.Qm2);
	ModKeys::Apply_Named_Entry("ForceAttack", saved_fa, rt.Fm1, rt.Fm2, rt.Fa1, rt.Fa2, rt.Sel1, rt.Sel2, rt.Qm1, rt.Qm2);
	ModKeys::Apply_Named_Entry("Select", saved_sel, rt.Fm1, rt.Fm2, rt.Fa1, rt.Fa2, rt.Sel1, rt.Sel2, rt.Qm1, rt.Qm2);
	ModKeys::Apply_Named_Entry("QueueMove", saved_qm, rt.Fm1, rt.Fm2, rt.Fa1, rt.Fa2, rt.Sel1, rt.Sel2, rt.Qm1, rt.Qm2);
	Check(rt.Fm1 == 'X' && rt.Fm2 == 'X' && rt.Fa1 == 'C' && rt.Fa2 == 'C'
		&& rt.Sel1 == 0x10 && rt.Sel2 == 0x10 && rt.Qm1 == 'Q' && rt.Qm2 == 'Q',
		"save and reload round-trip preserves all four modifier bindings");

	// Reset clears user overrides before loading shipped KEYBOARD.INI.
	rt.Reset();
	ModKeys::Apply_Named_Entry("QueueMove", 'W', rt.Fm1, rt.Fm2, rt.Fa1, rt.Fa2, rt.Sel1, rt.Sel2, rt.Qm1, rt.Qm2);
	Check(rt.Fm1 == 0x12 && rt.Fa1 == 0x11 && rt.Sel1 == 0x10 && rt.Qm1 == 'W' && rt.Qm2 == 'W',
		"reset before Init_Hotkeys honors shipped KEYBOARD.INI override and restores other defaults");
}

void Test_Source_Contracts(void)
{
	std::string const init = Read_File("code/init.cpp");
	std::string const init_hk = Slice_Function(init, "bool Init_Hotkeys(void)", "void Execute_Command");
	Check(init_hk.find("ModKeys::Apply_Named_Entry(") != std::string::npos,
		"init.cpp Init_Hotkeys reads modifier entries from [Hotkey]");

	std::string const options = Read_File("code/options.cpp");
	std::string const dlg_ok = Slice_Function(options, "case IDOK:", "case IDCANCEL:");
	std::string const dlg_reset = Slice_Function(options, "case IDC_KEY_RESET_ALL:", "case IDC_KEY_CATEGORY:");
	Check(options.find("ModKeys::Apply_Entry(raw, k1, k2);") != std::string::npos
		&& dlg_ok.find("ModKeys::KEY_FORCE_MOVE") != std::string::npos
		&& dlg_ok.find("ModKeys::KEY_FORCE_ATTACK") != std::string::npos
		&& dlg_ok.find("ModKeys::KEY_SELECT") != std::string::npos
		&& dlg_ok.find("ModKeys::KEY_QUEUE_MOVE") != std::string::npos
		&& dlg_reset.find("Options.Reset_Modifier_Keys();") < dlg_reset.find("Init_Hotkeys();"),
		"options.cpp validates [Modifiers], saves all four keys to [Hotkey], and resets before Init_Hotkeys");

	std::string const shellkeys = Read_File("code/shellkeys.cpp");
	std::string const kh_save = Slice_Function(shellkeys, "case KH_SAVE:", "int HotkeyScreenClass::Key");
	std::string const kh_reset = Slice_Function(shellkeys, "case KH_RESET:", "case KH_SAVE:");
	Check(kh_save.find("ModKeys::KEY_FORCE_MOVE") != std::string::npos
		&& kh_save.find("ModKeys::KEY_FORCE_ATTACK") != std::string::npos
		&& kh_save.find("ModKeys::KEY_SELECT") != std::string::npos
		&& kh_save.find("ModKeys::KEY_QUEUE_MOVE") != std::string::npos
		&& kh_reset.find("Options.Reset_Modifier_Keys();") < kh_reset.find("Init_Hotkeys();"),
		"shellkeys.cpp saves all four keys to [Hotkey] and resets before Init_Hotkeys");
}

}

int main(void)
{
	Test_Validity_And_Apply();
	Test_Named_Entries_And_RoundTrip();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
