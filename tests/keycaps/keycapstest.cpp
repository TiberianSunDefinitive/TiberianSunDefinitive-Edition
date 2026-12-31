/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "keycaps.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


// A layout with Z and Y exchanged, as a German keyboard has them.
UINT Swapped(UINT code, UINT type)
{
	if (type == MAPVK_VSC_TO_VK) {
		if (code == 0x15) return('Z');
		if (code == 0x2C) return('Y');
		return(0);
	}
	return((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9') ? code : 0);
}


void Test_Layout(void)
{
	std::vector<KeyCaps::CapType> const caps = KeyCaps::Build(Swapped, false);
	int const z = KeyCaps::Index_Of(caps, 'Z');
	int const y = KeyCaps::Index_Of(caps, 'Y');
	Check(z >= 0 && y >= 0 && caps[z].Y < caps[y].Y, "letters sit where the layout puts them");
	Check(z >= 0 && caps[z].Legend == "Z", "a letter cap says its letter");
	Check(KeyCaps::Index_Of(caps, VK_OEM_102) < 0, "no extra key on the ANSI shape");
	std::vector<KeyCaps::CapType> const iso = KeyCaps::Build(Swapped, true);
	Check(iso.size() == caps.size() + 1 && KeyCaps::Index_Of(iso, VK_OEM_102) >= 0, "the ISO shape adds one key");
}


void Test_Geometry(void)
{
	std::vector<KeyCaps::CapType> const caps = KeyCaps::Build(Swapped, true);
	bool inside = true;
	bool apart = true;
	for (size_t i = 0; i < caps.size(); i++) {
		KeyCaps::CapType const & a = caps[i];
		inside = inside && a.X >= 0.0f && a.Y >= 0.0f && a.X + a.W <= 22.61f && a.Y + a.H <= 6.17f;
		for (size_t j = i + 1; j < caps.size(); j++) {
			KeyCaps::CapType const & b = caps[j];
			if (a.X < b.X + b.W - 0.01f && b.X < a.X + a.W - 0.01f && a.Y < b.Y + b.H - 0.01f && b.Y < a.Y + a.H - 0.01f) {
				apart = false;
			}
		}
	}
	Check(inside, "every cap is inside the keyboard");
	Check(apart, "no two caps overlap");
}


void Test_Lookup(void)
{
	std::vector<KeyCaps::CapType> const caps = KeyCaps::Build(Swapped, false);
	int const del = KeyCaps::Index_Of(caps, VK_DELETE);
	int const decimal = KeyCaps::Index_Of(caps, VK_DECIMAL);
	int const five = KeyCaps::Index_Of(caps, VK_NUMPAD5);
	Check(KeyCaps::Shows(caps, del, VK_DELETE) && !KeyCaps::Shows(caps, decimal, VK_DELETE), "Delete lights the Del cap alone");
	Check(KeyCaps::Shows(caps, five, VK_CLEAR), "keypad 5 without Num Lock");
	Check(!KeyCaps::On_Keyboard(caps, VK_MBUTTON) && !KeyCaps::On_Keyboard(caps, VK_F13), "keys the drawing lacks");
	Check(KeyCaps::Fold_Modifier(VK_RMENU) == VK_MENU && KeyCaps::Modifier_Bit(VK_LSHIFT) == KeyCaps::SHIFT_BIT
		&& KeyCaps::Modifier_Bit('Q') == 0, "modifiers fold to one key each");
	Check(!KeyCaps::Assignable(VK_SNAPSHOT) && !KeyCaps::Assignable(VK_LWIN) && KeyCaps::Assignable('A'), "keys that cannot be bound");
	Check(KeyCaps::Reserved_Owner(VK_DELETE) != nullptr && KeyCaps::Reserved_Owner(VK_ESCAPE) != nullptr
		&& KeyCaps::Reserved_Owner(VK_DELETE | KeyCaps::CTRL_BIT) == nullptr, "only the plain keys are reserved");
}

}

int main(void)
{
	Test_Layout();
	Test_Geometry();
	Test_Lookup();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
