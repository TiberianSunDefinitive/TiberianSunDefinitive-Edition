/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cctype>

/*
 * Pure color presets and per-post resolution for light posts (GALITE).
 * Compiled standalone by tests/lamppost without engine headers.
 *
 * Color indices 0..7 cycle per-post via clicking a selected GALITE or pressing Deploy
 * (EventClass::LIGHT_MODE):
 *   0 = Default (the building's rules tint)
 *   1 = Cool White, 2 = Amber, 3 = Red, 4 = Green, 5 = Blue, 6 = Cyan, 7 = Purple
 */
namespace LampPost {

	constexpr int CYCLIC_PRESET_COUNT = 8;
	// Fits inside a 1x1 cell half-width (128 leptons) so only the post pole/head sprite is dimmed.
	constexpr float PANEL_OWN_RADIUS = 96.0f;

	// Shadow clear radius from the overhang panel source must cover the post's 1x1 cell on the back side too.
	inline float Panel_Clear_Radius(float base_clear, float panel_out)
	{
		return(base_clear + (panel_out > 0.0f ? panel_out : 0.0f));
	}

	inline bool Equals_Ignore_Case(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) return(false);
		while (*a != '\0' && *b != '\0') {
			if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
				return(false);
			}
			a++;
			b++;
		}
		return(*a == '\0' && *b == '\0');
	}

	// True when a structure can have its lamp color changed by the player (visible GALITE light posts).
	inline bool Is_Colorable_Post(char const * ini_name, int light_intensity, bool is_invisible)
	{
		return(!is_invisible && light_intensity > 0 && Equals_Ignore_Case(ini_name, "GALITE"));
	}

	// Next cyclic per-lamp preset after `current`: cycles 0..7 -> 1..7 -> 0.
	inline int Next_Color(int current)
	{
		if (current < 0 || current >= CYCLIC_PRESET_COUNT) {
			return(0);
		}
		return((current + 1) % CYCLIC_PRESET_COUNT);
	}

	// Hover tooltip suffix word when a lamp has a custom color set, else nullptr for Default (0).
	inline char const * State_Word(int color)
	{
		switch (color) {
			case 1: return("cool white");
			case 2: return("amber");
			case 3: return("red");
			case 4: return("green");
			case 5: return("blue");
			case 6: return("cyan");
			case 7: return("purple");
			default: return(nullptr);
		}
	}

	// Normalized [0..1] RGB preset for per-lamp color index 1..7.
	inline void Preset_RGB(int color, float & out_r, float & out_g, float & out_b)
	{
		switch (color) {
			case 1: out_r = 0.90f; out_g = 0.95f; out_b = 1.00f; break;
			case 2: out_r = 1.00f; out_g = 0.58f; out_b = 0.12f; break;
			case 3: out_r = 1.00f; out_g = 0.16f; out_b = 0.12f; break;
			case 4: out_r = 0.16f; out_g = 1.00f; out_b = 0.26f; break;
			case 5: out_r = 0.20f; out_g = 0.45f; out_b = 1.00f; break;
			case 6: out_r = 0.14f; out_g = 0.92f; out_b = 1.00f; break;
			case 7: out_r = 0.72f; out_g = 0.24f; out_b = 1.00f; break;
			default: out_r = 1.00f; out_g = 0.90f; out_b = 0.70f; break;
		}
	}

	// Resolves normalized [0..1] RGB tint from a post's custom color (1..7), or its rules tint.
	inline void Resolve_Tint(
		int building_color,
		float rules_r,
		float rules_g,
		float rules_b,
		float & out_r,
		float & out_g,
		float & out_b)
	{
		if (building_color >= 1 && building_color < CYCLIC_PRESET_COUNT) {
			Preset_RGB(building_color, out_r, out_g, out_b);
			return;
		}

		float const rm = std::max({rules_r, rules_g, rules_b, 0.0f});
		if (rm > 0.0f) {
			out_r = std::max(0.0f, rules_r) / rm;
			out_g = std::max(0.0f, rules_g) / rm;
			out_b = std::max(0.0f, rules_b) / rm;
		} else {
			Preset_RGB(0, out_r, out_g, out_b);
		}
	}
}
