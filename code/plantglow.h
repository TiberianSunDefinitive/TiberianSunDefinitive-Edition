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

/*
 * The light a changed plant gives after its HD picture (spritefx.cpp SpriteFx_Plant_Glow, tactical.cpp). The haze and the lights of a field know
 * the three colours of Tiberium only, while the glow of a fern or a fungus is olive, amber or teal: it is given as shares of the three.
 */
namespace PlantGlow {

	inline constexpr float GROWN_PX = 30.0f;	// The light of a glow plane, in 1x pixels at full glow, that counts as one grown Tiberium cell.
	inline constexpr float GROWN = 256.0f;		// The weight of such a cell,
	inline constexpr int MOST = 190;			// the most a plant weighs, however large it is,
	inline constexpr int MOST_TOUCHED = 100;	// the most of one that Tiberium has touched but not changed yet,
	inline constexpr int LEAST = 12;			// and what is too faint to count.
	inline constexpr float HAZE_STRENGTH = 1.4f;	// A plant stands alone where a field has many cells: its weight for the haze, times this,
	inline constexpr float LIGHT_GAIN = 3.0f;	// and for the light of its patch.
	inline constexpr float LEAST_SHARE = 0.08f;	// A smaller share of a colour is left out.
	inline constexpr float BRIGHTEST = 0.85f;	// The brightest channel of a mixed light: that of green Tiberium.
	inline constexpr float LIT = 0.25f;			// A texel that glows less than this belongs in part to the dark of the plant.
	inline constexpr float PAINT = 0.1f;		// This share of the painted colour stays in the light's.

	// The light of a field: green, blue and red Tiberium.
	inline constexpr float SPECIES_RGB[3][3] = {
		{ 0.20f, 0.85f, 0.25f },
		{ 0.08f, 0.65f, 1.00f },
		{ 0.95f, 0.20f, 0.15f },
	};
	// The haze of a field (fs_haze_resolve.sc).
	inline constexpr float HAZE_RGB[3][3] = {
		{ 0.32f, 1.00f, 0.52f },
		{ 0.22f, 0.66f, 1.00f },
		{ 1.00f, 0.30f, 0.22f },
	};


	inline int Weight(float light_px, bool is_touched)
	{
		int const weight = std::min(static_cast<int>(GROWN * light_px / GROWN_PX + 0.5f), is_touched ? MOST_TOUCHED : MOST);
		return(weight < LEAST ? 0 : weight);
	}


	/// The colour a plant shines in: what its glowing parts have more than its dark ones, as the glow is painted on brown stems and fronds.
	inline void Colour(float const (&glowing)[3], float const (&dark)[3], float (&rgb)[3])
	{
		for (int c = 0; c < 3; c++) {
			rgb[c] = std::max(0.0f, glowing[c] - dark[c]) + PAINT * glowing[c];
		}
	}


	/// The shares (their sum is 1, none is negative) of the three colours whose mixture comes closest to a colour, up to its brightness.
	inline void Mix(float const (&rgb)[3], float (&mix)[3], float const (&lights)[3][3] = SPECIES_RGB)
	{
		float x[3] = { 0.0f, 0.0f, 0.0f };
		for (int round = 0; round < 60; round++) {
			for (int s = 0; s < 3; s++) {
				float top = 0.0f;
				float under = 0.0f;
				for (int c = 0; c < 3; c++) {
					float rest = rgb[c];
					for (int other = 0; other < 3; other++) {
						rest -= (other != s) ? x[other] * lights[other][c] : 0.0f;
					}
					top += rest * lights[s][c];
					under += lights[s][c] * lights[s][c];
				}
				x[s] = std::max(0.0f, top / under);
			}
		}
		float const sum = x[0] + x[1] + x[2];
		for (int s = 0; s < 3; s++) {
			mix[s] = (sum > 0.0f) ? x[s] / sum : ((s == 0) ? 1.0f : 0.0f);
		}
	}


	/// The haze of a mixture is paler than that of one colour: times this it is as bright.
	inline float Haze_Gain(float const (&mix)[3])
	{
		float brightest = 0.0f;
		for (int c = 0; c < 3; c++) {
			brightest = std::max(brightest, mix[0] * HAZE_RGB[0][c] + mix[1] * HAZE_RGB[1][c] + mix[2] * HAZE_RGB[2][c]);
		}
		return(brightest > 0.0f ? 1.0f / brightest : 1.0f);
	}


	/// The colour of a light that is made of the three colours in these amounts.
	inline void Blend(float const (&amounts)[3], float (&rgb)[3])
	{
		float brightest = 0.0f;
		for (int c = 0; c < 3; c++) {
			rgb[c] = amounts[0] * SPECIES_RGB[0][c] + amounts[1] * SPECIES_RGB[1][c] + amounts[2] * SPECIES_RGB[2][c];
			brightest = std::max(brightest, rgb[c]);
		}
		for (int c = 0; c < 3 && brightest > 0.0f; c++) {
			rgb[c] *= BRIGHTEST / brightest;
		}
	}
}
