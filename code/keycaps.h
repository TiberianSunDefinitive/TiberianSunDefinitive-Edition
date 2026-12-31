/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The keyboard the Hotkeys page draws: where each cap sits, which key it stands for and what
// it says. No game state, so the test can check it without a window.

#pragma once

#include <windows.h>

#include <string>
#include <vector>

namespace KeyCaps {

// The modifier bits of a bound key, as keyboard.h has them.
int const SHIFT_BIT = 0x100;
int const CTRL_BIT = 0x200;
int const ALT_BIT = 0x400;

// Positions and sizes are in key units; AltVk is what the key sends with Num Lock off.
struct CapType
{
	UINT Scan;				// Set for the keys whose meaning follows the keyboard layout.
	int Vk;
	int AltVk;
	float X;
	float Y;
	float W;
	float H;
	std::string Legend;
};


/// <summary>
/// Builds the caps of an ANSI keyboard with its navigation block and number pad. The map is
/// called as MapVirtualKey is, so letters and signs sit where the player's layout puts them;
/// with iso, the extra key beside the left Shift is added.
/// </summary>
template<typename MapType>
std::vector<CapType> Build(MapType && map, bool iso)
{
	std::vector<CapType> caps;
	auto add = [&caps](UINT scan, int vk, int altvk, float x, float y, float w, float h, char const * legend) {
		caps.push_back({scan, vk, altvk, x, y, w, h, legend});
	};
	auto typed = [&](UINT scan, int uskey, float x, float y, float w, char const * legend) {
		int vk = (int)map(scan, MAPVK_VSC_TO_VK);
		if (vk == 0) vk = uskey;
		std::string text = legend;
		// The digit row shows its digits whatever it types unshifted.
		if (legend[0] < '0' || legend[0] > '9') {
			wchar_t letter = (wchar_t)(map((UINT)vk, MAPVK_VK_TO_CHAR) & 0xFFFF);
			if (letter > L' ') {
				CharUpperBuffW(&letter, 1);
				char utf[8] = {};
				if (WideCharToMultiByte(CP_UTF8, 0, &letter, 1, utf, (int)sizeof(utf) - 1, nullptr, nullptr) > 0) {
					text = utf;
				}
			}
		}
		add(scan, vk, 0, x, y, w, 1.0f, text.c_str());
	};

	add(0, VK_ESCAPE, 0, 0.0f, 0.0f, 1.0f, 1.0f, "Esc");
	static char const * const functions[12] = {"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
	static float const groups[3] = {2.0f, 6.5f, 11.0f};
	for (int index = 0; index < 12; index++) {
		add(0, VK_F1 + index, 0, groups[index / 4] + index % 4, 0.0f, 1.0f, 1.0f, functions[index]);
	}

	float const top = 1.16f;
	typed(0x29, VK_OEM_3, 0.0f, top, 1.0f, "`");
	static char const * const digits[10] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"};
	for (int index = 0; index < 10; index++) {
		typed(0x02 + index, digits[index][0], 1.0f + index, top, 1.0f, digits[index]);
	}
	typed(0x0C, VK_OEM_MINUS, 11.0f, top, 1.0f, "-");
	typed(0x0D, VK_OEM_PLUS, 12.0f, top, 1.0f, "=");
	add(0, VK_BACK, 0, 13.0f, top, 2.0f, 1.0f, "Backspace");

	add(0, VK_TAB, 0, 0.0f, top + 1.0f, 1.5f, 1.0f, "Tab");
	static char const * const upper[12] = {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[", "]"};
	for (int index = 0; index < 12; index++) {
		int const uskey = index < 10 ? upper[index][0] : (index == 10 ? VK_OEM_4 : VK_OEM_6);
		typed(0x10 + index, uskey, 1.5f + index, top + 1.0f, 1.0f, upper[index]);
	}
	typed(0x2B, VK_OEM_5, 13.5f, top + 1.0f, 1.5f, "\\");

	add(0, VK_CAPITAL, 0, 0.0f, top + 2.0f, 1.75f, 1.0f, "Caps");
	static char const * const home[11] = {"A", "S", "D", "F", "G", "H", "J", "K", "L", ";", "'"};
	for (int index = 0; index < 11; index++) {
		int const uskey = index < 9 ? home[index][0] : (index == 9 ? VK_OEM_1 : VK_OEM_7);
		typed(0x1E + index, uskey, 1.75f + index, top + 2.0f, 1.0f, home[index]);
	}
	add(0, VK_RETURN, 0, 12.75f, top + 2.0f, 2.25f, 1.0f, "Enter");

	add(0, VK_SHIFT, 0, 0.0f, top + 3.0f, iso ? 1.25f : 2.25f, 1.0f, "Shift");
	if (iso) typed(0x56, VK_OEM_102, 1.25f, top + 3.0f, 1.0f, "\\");
	static char const * const lower[10] = {"Z", "X", "C", "V", "B", "N", "M", ",", ".", "/"};
	static int const lowerkeys[10] = {'Z', 'X', 'C', 'V', 'B', 'N', 'M', VK_OEM_COMMA, VK_OEM_PERIOD, VK_OEM_2};
	for (int index = 0; index < 10; index++) {
		typed(0x2C + index, lowerkeys[index], 2.25f + index, top + 3.0f, 1.0f, lower[index]);
	}
	add(0, VK_SHIFT, 0, 12.25f, top + 3.0f, 2.75f, 1.0f, "Shift");

	add(0, VK_CONTROL, 0, 0.0f, top + 4.0f, 1.5f, 1.0f, "Ctrl");
	add(0, VK_LWIN, 0, 1.5f, top + 4.0f, 1.25f, 1.0f, "");
	add(0, VK_MENU, 0, 2.75f, top + 4.0f, 1.25f, 1.0f, "Alt");
	add(0, VK_SPACE, 0, 4.0f, top + 4.0f, 6.5f, 1.0f, "");
	add(0, VK_MENU, 0, 10.5f, top + 4.0f, 1.25f, 1.0f, "Alt");
	add(0, VK_RWIN, 0, 11.75f, top + 4.0f, 1.25f, 1.0f, "");
	add(0, VK_CONTROL, 0, 13.0f, top + 4.0f, 2.0f, 1.0f, "Ctrl");

	float const nav = 15.3f;
	add(0, VK_SNAPSHOT, 0, nav, 0.0f, 1.0f, 1.0f, "Print");
	add(0, VK_SCROLL, 0, nav + 1.0f, 0.0f, 1.0f, 1.0f, "Scroll");
	add(0, VK_PAUSE, 0, nav + 2.0f, 0.0f, 1.0f, 1.0f, "Pause");
	add(0, VK_INSERT, 0, nav, top, 1.0f, 1.0f, "Ins");
	add(0, VK_HOME, 0, nav + 1.0f, top, 1.0f, 1.0f, "Home");
	add(0, VK_PRIOR, 0, nav + 2.0f, top, 1.0f, 1.0f, "PgUp");
	add(0, VK_DELETE, 0, nav, top + 1.0f, 1.0f, 1.0f, "Del");
	add(0, VK_END, 0, nav + 1.0f, top + 1.0f, 1.0f, 1.0f, "End");
	add(0, VK_NEXT, 0, nav + 2.0f, top + 1.0f, 1.0f, 1.0f, "PgDn");
	// The arrows have no legend: the page draws them.
	add(0, VK_UP, 0, nav + 1.0f, top + 3.0f, 1.0f, 1.0f, "");
	add(0, VK_LEFT, 0, nav, top + 4.0f, 1.0f, 1.0f, "");
	add(0, VK_DOWN, 0, nav + 1.0f, top + 4.0f, 1.0f, 1.0f, "");
	add(0, VK_RIGHT, 0, nav + 2.0f, top + 4.0f, 1.0f, 1.0f, "");

	float const pad = 18.6f;
	add(0, VK_NUMLOCK, 0, pad, top, 1.0f, 1.0f, "Num");
	add(0, VK_DIVIDE, 0, pad + 1.0f, top, 1.0f, 1.0f, "/");
	add(0, VK_MULTIPLY, 0, pad + 2.0f, top, 1.0f, 1.0f, "*");
	add(0, VK_SUBTRACT, 0, pad + 3.0f, top, 1.0f, 1.0f, "\xE2\x80\x93");
	add(0, VK_NUMPAD7, VK_HOME, pad, top + 1.0f, 1.0f, 1.0f, "7");
	add(0, VK_NUMPAD8, VK_UP, pad + 1.0f, top + 1.0f, 1.0f, 1.0f, "8");
	add(0, VK_NUMPAD9, VK_PRIOR, pad + 2.0f, top + 1.0f, 1.0f, 1.0f, "9");
	add(0, VK_NUMPAD4, VK_LEFT, pad, top + 2.0f, 1.0f, 1.0f, "4");
	add(0, VK_NUMPAD5, VK_CLEAR, pad + 1.0f, top + 2.0f, 1.0f, 1.0f, "5");
	add(0, VK_NUMPAD6, VK_RIGHT, pad + 2.0f, top + 2.0f, 1.0f, 1.0f, "6");
	add(0, VK_NUMPAD1, VK_END, pad, top + 3.0f, 1.0f, 1.0f, "1");
	add(0, VK_NUMPAD2, VK_DOWN, pad + 1.0f, top + 3.0f, 1.0f, 1.0f, "2");
	add(0, VK_NUMPAD3, VK_NEXT, pad + 2.0f, top + 3.0f, 1.0f, 1.0f, "3");
	add(0, VK_ADD, 0, pad + 3.0f, top + 1.0f, 1.0f, 2.0f, "+");
	add(0, VK_RETURN, 0, pad + 3.0f, top + 3.0f, 1.0f, 2.0f, "Enter");
	add(0, VK_NUMPAD0, VK_INSERT, pad, top + 4.0f, 2.0f, 1.0f, "0");
	add(0, VK_DECIMAL, VK_DELETE, pad + 2.0f, top + 4.0f, 1.0f, 1.0f, ".");
	return(caps);
}


// The first cap of a key, or -1.
inline int Index_Of(std::vector<CapType> const & caps, int vk)
{
	for (int index = 0; index < (int)caps.size(); index++) {
		if (caps[index].Vk == vk) return(index);
	}
	return(-1);
}


/// <summary>
/// Does the cap stand for the key? A Num Lock off code counts only where no cap of its own
/// shows that key, so Delete lights the Del cap alone.
/// </summary>
inline bool Shows(std::vector<CapType> const & caps, int index, int vk)
{
	if (vk == 0 || index < 0 || index >= (int)caps.size()) return(false);
	if (caps[index].Vk == vk) return(true);
	return(caps[index].AltVk == vk && Index_Of(caps, vk) < 0);
}


inline bool On_Keyboard(std::vector<CapType> const & caps, int vk)
{
	for (int index = 0; index < (int)caps.size(); index++) {
		if (Shows(caps, index, vk)) return(true);
	}
	return(false);
}


// The left and right forms of Shift, Ctrl and Alt are one key to the page.
inline int Fold_Modifier(int vk)
{
	if (vk == VK_LSHIFT || vk == VK_RSHIFT) return(VK_SHIFT);
	if (vk == VK_LCONTROL || vk == VK_RCONTROL) return(VK_CONTROL);
	if (vk == VK_LMENU || vk == VK_RMENU) return(VK_MENU);
	return(vk);
}


inline int Modifier_Bit(int vk)
{
	switch (Fold_Modifier(vk)) {
		case VK_SHIFT: return(SHIFT_BIT);
		case VK_CONTROL: return(CTRL_BIT);
		case VK_MENU: return(ALT_BIT);
	}
	return(0);
}


// The game never receives the press of these keys, so nothing can be bound to them.
inline bool Assignable(int vk)
{
	return(vk != 0 && vk != VK_SNAPSHOT && vk != VK_SCROLL && vk != VK_LWIN && vk != VK_RWIN);
}


/// <summary>
/// The command a bound key is given back to whenever the hotkeys load (Apply_Default_Hotkeys),
/// or nullptr for a key the player may give to any command.
/// </summary>
inline char const * Reserved_Owner(int key)
{
	if (key == VK_DELETE) return("DeleteWaypoint");
	if (key == VK_ESCAPE) return("Options");
	return(nullptr);
}

}
