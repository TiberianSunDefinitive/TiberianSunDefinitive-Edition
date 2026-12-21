/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace BandBoxStyle
{
	struct Rgb
	{
		int R = 0;
		int G = 0;
		int B = 0;

		bool operator==(Rgb const & other) const noexcept = default;
	};

	struct Geometry
	{
		struct Box
		{
			int X = 0;
			int Y = 0;
			int W = 0;
			int H = 0;

			bool operator==(Box const & other) const noexcept = default;
		};

		int ShadowCount = 0;
		int BorderCount = 0;
		Box Shadows[2] = {};
		Box Borders[2] = {};
	};

	/// <summary>
	/// Parses two RGB triplets formatted as "(r,g,b),(r,g,b)". Leaves outputs unchanged on failure.
	/// </summary>
	bool Parse_Tint_Colors(char const * text, Rgb & dark_out, Rgb & light_out) noexcept;

	int Clamp_Transparency(int value) noexcept;

	/// <summary>
	/// Interpolates between dark (ambient <= 0) and light (ambient >= 100).
	/// </summary>
	Rgb Interpolate_Tint(Rgb dark, Rgb light, int ambient_light) noexcept;

	/// <summary>
	/// Computes shadow and border rectangles relative to the tactical view without altering selection bounds.
	/// </summary>
	Geometry Build_Geometry(int x, int y, int w, int h, bool thick, bool drop_shadow) noexcept;
}
