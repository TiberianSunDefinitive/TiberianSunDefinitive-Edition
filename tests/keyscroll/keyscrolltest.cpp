/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #528 (continuous scrolling while holding scroll keys).

#include "keyscroll.h"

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

void Test_Directions_And_Facing(void)
{
	auto check_dir = [](char const * name, int ex, int ey) {
		auto const v = KeyScroll::Direction_For_Command(name);
		return v.Dx == ex && v.Dy == ey;
	};
	Check(check_dir("ScrollNorth", 0, -1)
		&& check_dir("ScrollSouth", 0, 1)
		&& check_dir("ScrollEast", 1, 0)
		&& check_dir("ScrollWest", -1, 0)
		&& check_dir("ScrollNorthEast", 1, -1)
		&& check_dir("ScrollSouthEast", 1, 1)
		&& check_dir("ScrollSouthWest", -1, 1)
		&& check_dir("ScrollNorthWest", -1, -1)
		&& check_dir("Stop", 0, 0)
		&& check_dir(nullptr, 0, 0),
		"Direction_For_Command maps all 8 scroll commands and ignores others");

	Check(KeyScroll::Facing_From_Vector(0, -1) == FACING_N
		&& KeyScroll::Facing_From_Vector(2, -1) == FACING_NE
		&& KeyScroll::Facing_From_Vector(1, 0) == FACING_E
		&& KeyScroll::Facing_From_Vector(1, 1) == FACING_SE
		&& KeyScroll::Facing_From_Vector(0, 1) == FACING_S
		&& KeyScroll::Facing_From_Vector(-1, 1) == FACING_SW
		&& KeyScroll::Facing_From_Vector(-1, 0) == FACING_W
		&& KeyScroll::Facing_From_Vector(-1, -1) == FACING_NW
		&& KeyScroll::Facing_From_Vector(1 - 1, 0) == FACING_NONE,
		"Facing_From_Vector handles all 8 directions and opposite cancellation");
}

void Test_Modifiers(void)
{
	unsigned const S = 0x100u;
	unsigned const C = 0x200u;
	unsigned const A = 0x400u;
	Check(KeyScroll::Modifiers_Match(0x26u, S, C, A, false, false, false),
		"plain key matches no modifiers");
	Check(!KeyScroll::Modifiers_Match(0x26u, S, C, A, true, false, false),
		"plain key rejects held Shift");
	Check(KeyScroll::Modifiers_Match(0x26u | C | A, S, C, A, false, true, true),
		"modified key matches exact Shift/Ctrl/Alt state");
	Check(!KeyScroll::Modifiers_Match(0x26u | C, S, C, A, false, true, true),
		"modified key rejects extra Alt modifier");
}

void Test_Step_Distance(void)
{
	KeyScroll::HoldState state{};
	Check(KeyScroll::Step_Distance(state, true, 1000u, 1.0, 3, 1.0, 1.0) == 0 && state.Holding,
		"first poll latches hold start without scrolling");
	Check(KeyScroll::Step_Distance(state, true, 1000u + KeyScroll::HOLD_DELAY_MS - 1u, 1.0, 3, 1.0, 1.0) == 0,
		"poll before HOLD_DELAY_MS returns 0");

	int const d1 = KeyScroll::Step_Distance(state, true, 1000u + KeyScroll::HOLD_DELAY_MS, 0.5, 3, 1.0, 1.0);
	int const d_zoom = KeyScroll::Step_Distance(state, true, 1200u, 0.5, 3, 1.0, 2.0);
	Check(d1 > 0 && d_zoom > 0 && d_zoom < d1,
		"scrolling starts after HOLD_DELAY_MS and scales inversely with zoom");

	// Accumulate fractional pixels across polls.
	state.Reset();
	KeyScroll::Step_Distance(state, true, 2000u, 0.01, 7, 0.1, 1.0);
	int const first_frac = KeyScroll::Step_Distance(state, true, 2200u, 0.01, 7, 0.1, 1.0);
	double const rem_after = state.Remainder;
	Check(first_frac == 0 && rem_after > 0.0, "sub-pixel remainder accumulates across polls");

	Check(KeyScroll::Step_Distance(state, false, 2300u, 1.0, 3, 1.0, 1.0) == 0 && !state.Holding && state.Remainder == 0.0,
		"release resets hold state and remainder");
}

void Test_Source_Contracts(void)
{
	std::string const scroll = Read_File("code/scroll.cpp");
	Check(scroll.find("HotkeyCommands.Count()") != std::string::npos
		&& scroll.find("Session.Messages.Is_Edit()") != std::string::npos
		&& scroll.find("Scen->IsInputLocked") != std::string::npos
		&& scroll.find("_KeyScrollState.Reset()") != std::string::npos
		&& scroll.find("Scroll_Held_Keys(*this, now, _ScrollFraction, IsMouseDown)") != std::string::npos,
		"scroll.cpp drives held-key scrolling via HotkeyCommands with input guards");
}

}

int main(void)
{
	Test_Directions_And_Facing();
	Test_Modifiers();
	Test_Step_Distance();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
