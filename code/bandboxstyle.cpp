/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "bandboxstyle.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace BandBoxStyle
{
namespace
{
	void Skip_Space(char const *& p) noexcept
	{
		while (*p != '\0' && std::isspace(static_cast<unsigned char>(*p))) {
			p++;
		}
	}

	bool Parse_Byte(char const *& p, int & out) noexcept
	{
		Skip_Space(p);
		if (!std::isdigit(static_cast<unsigned char>(*p))) {
			return false;
		}
		int value = 0;
		while (std::isdigit(static_cast<unsigned char>(*p))) {
			value = value * 10 + (*p - '0');
			if (value > 255) {
				return false;
			}
			p++;
		}
		out = value;
		return true;
	}

	bool Parse_Triplet(char const *& p, Rgb & out) noexcept
	{
		Skip_Space(p);
		if (*p != '(') {
			return false;
		}
		p++;

		Rgb parsed;
		if (!Parse_Byte(p, parsed.R)) {
			return false;
		}
		Skip_Space(p);
		if (*p != ',') {
			return false;
		}
		p++;

		if (!Parse_Byte(p, parsed.G)) {
			return false;
		}
		Skip_Space(p);
		if (*p != ',') {
			return false;
		}
		p++;

		if (!Parse_Byte(p, parsed.B)) {
			return false;
		}
		Skip_Space(p);
		if (*p != ')') {
			return false;
		}
		p++;

		out = parsed;
		return true;
	}
}

bool Parse_Tint_Colors(char const * text, Rgb & dark_out, Rgb & light_out) noexcept
{
	if (text == nullptr) {
		return false;
	}
	char const * p = text;
	Rgb dark;
	Rgb light;
	if (!Parse_Triplet(p, dark)) {
		return false;
	}
	Skip_Space(p);
	if (*p != ',') {
		return false;
	}
	p++;
	if (!Parse_Triplet(p, light)) {
		return false;
	}
	Skip_Space(p);
	if (*p != '\0') {
		return false;
	}
	dark_out = dark;
	light_out = light;
	return true;
}

int Clamp_Transparency(int value) noexcept
{
	return std::clamp(value, 0, 100);
}

Rgb Interpolate_Tint(Rgb dark, Rgb light, int ambient_light) noexcept
{
	float const t = std::clamp(static_cast<float>(ambient_light) / 100.0f, 0.0f, 1.0f);
	auto mix = [t](int a, int b) noexcept -> int {
		return std::clamp(static_cast<int>(std::lround(static_cast<float>(a) + static_cast<float>(b - a) * t)), 0, 255);
	};
	return Rgb{mix(dark.R, light.R), mix(dark.G, light.G), mix(dark.B, light.B)};
}

Geometry Build_Geometry(int x, int y, int w, int h, bool thick, bool drop_shadow) noexcept
{
	Geometry geo;
	if (w <= 0 || h <= 0) {
		return geo;
	}

	bool const has_inner = thick && w > 2 && h > 2;
	if (drop_shadow) {
		geo.Shadows[geo.ShadowCount++] = {x + 1, y + 1, w, h};
		if (has_inner) {
			geo.Shadows[geo.ShadowCount++] = {x + 2, y + 2, w - 2, h - 2};
		}
	}

	geo.Borders[geo.BorderCount++] = {x, y, w, h};
	if (has_inner) {
		geo.Borders[geo.BorderCount++] = {x + 1, y + 1, w - 2, h - 2};
	}
	return geo;
}

}
