/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #475 (visible engineer damage-entry cursor).

#include "engcursor.h"
#include "engineermulti.h"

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

void Test_Cursor_Rules(void)
{
	MouseType const shrouded = EngCursor::Resolve_Damage_Entry_Cursor(true);
	MouseType const visible = EngCursor::Resolve_Damage_Entry_Cursor(false);
	Check(shrouded == MOUSE_NORMAL, "shrouded ACTION_DAMAGE stays MOUSE_NORMAL");
	Check(visible == MOUSE_DEMOLITIONS, "visible ACTION_DAMAGE shows MOUSE_DEMOLITIONS");
	Check(visible != MOUSE_ENTER && visible != MOUSE_GREPAIR && visible != MOUSE_NORMAL,
		"visible damage cursor differs from capture, repair, and normal cursors");

	// Combined EngineerMulti::Should_Damage threshold checks.
	bool const dmg_healthy = EngineerMulti::Should_Damage(true, false, 0.80, 0.25);
	bool const dmg_low = EngineerMulti::Should_Damage(true, false, 0.25, 0.25);
	bool const dmg_indestructible = EngineerMulti::Should_Damage(true, true, 0.10, 0.25);
	bool const dmg_single_mode = EngineerMulti::Should_Damage(false, false, 0.80, 0.25);
	Check(dmg_healthy && EngCursor::Resolve_Damage_Entry_Cursor(false) == MOUSE_DEMOLITIONS,
		"healthy multi-engineer enemy building maps to damage-entry cursor");
	Check(!dmg_low, "building at capture threshold maps to capture (not damage-entry)");
	Check(!dmg_indestructible, "indestructible building does not map to damage-entry");
	Check(!dmg_single_mode, "single-engineer mode skips damage-entry");
}

void Test_Source_Contracts(void)
{
	std::string const display = Read_File("code/display.cpp");
	std::string const shroud_case = Slice_Function(display, "EngCursor::Resolve_Damage_Entry_Cursor(true)", "case ACTION_GREPAIR:");
	std::string const vis_case = Slice_Function(display, "EngCursor::Resolve_Damage_Entry_Cursor(false)", "case ACTION_ENTER:");
	Check(!shroud_case.empty() && !vis_case.empty()
		&& display.find("Set_Default_Mouse(MOUSE_ENTER, wsmall);") != std::string::npos
		&& display.find("Set_Default_Mouse(MOUSE_GREPAIR, wsmall);") != std::string::npos,
		"display.cpp routes shrouded/visible ACTION_DAMAGE and keeps capture/repair cursors");

	std::string const inf = Read_File("code/infantry.cpp");
	Check(inf.find("return(ACTION_DAMAGE);") != std::string::npos
		&& inf.find("return(ACTION_CAPTURE);") != std::string::npos,
		"infantry.cpp keeps ACTION_DAMAGE and ACTION_CAPTURE logic intact");
}

}

int main(void)
{
	Test_Cursor_Rules();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
