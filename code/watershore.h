/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which land cells beside water take the GPU water look (docs/gpu_water_stealth.md sections 3.16 and 3.17): the neighbour rule
// of the water field's shore cells, the art test that tells a shore piece whose diamond paints water, and the file names of the
// water slope sets. Pure and deterministic; it never reads or writes the simulation, and the result is used only to draw. Cells
// are indexed x + y * n on an n by n grid.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace WaterShore {

// Cell kinds of the water field build (gputerrain.cpp Water_Build_Field).
enum : uint8_t { K_NONE = 0, K_LAND = 1, K_WATER = 2, K_FALL = 3, K_SHORE = 4 };

// What a land cell is to the shore rule.
enum : uint8_t {
	CAND_NONE = 0,		// Never wet.
	CAND_SHORE = 1,		// Beach, shore piece, water set rock, cliff/water or fall rock: wet beside water.
	CAND_PIECE = 2,		// Bridge head, train bridge head, water cave or water slope: wet beside water of its own height.
};

// A shore piece's diamond paints water when at least this many of its 576 pixels are water coloured.
constexpr int PAINTED_MIN_PIXELS = 24;

// The blue share bounds of a temperate shore pixel (gputerrain.h GpuWaterLook::SHORE_ART_LO/HI); water at their midpoint and above.
constexpr float ART_LO = 0.04f;
constexpr float ART_HI = 0.16f;


inline float Smoothstep(float e0, float e1, float x)
{
	float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


// The water share of an unlit art colour (0..1 channels), as fs_gputerrain.sc reads it: Shore_Extra_Water and Snow_Water_Art.
inline float Art_Water(float r, float g, float b, bool snow)
{
	float const s = std::max(r + g + b, 0.02f);
	if (snow) {
		float const lum = 0.299f * r + 0.587f * g + 0.114f * b;
		return Smoothstep(0.06f, 0.10f, (b - r) / s) * (1.0f - Smoothstep(0.14f, 0.18f, (b - g) / s)) * (1.0f - Smoothstep(0.56f, 0.66f, lum));
	}
	return Smoothstep(ART_LO, ART_HI, (b - r) / s);
}


// Does a diamond of palette indices (0 = no pixel) paint water? rgb_768 is the theatre's tile palette, 8 bits a channel.
inline bool Paints_Water(uint8_t const * idx, size_t count, uint8_t const * rgb_768, bool snow)
{
	bool water[256] = {};
	for (int i = 1; i < 256; ++i) {
		water[i] = Art_Water(rgb_768[i * 3] / 255.0f, rgb_768[i * 3 + 1] / 255.0f, rgb_768[i * 3 + 2] / 255.0f, snow) > 0.5f;
	}
	int found = 0;
	for (size_t i = 0; i < count; ++i) {
		found += water[idx[i]] ? 1 : 0;
	}
	return found >= PAINTED_MIN_PIXELS;
}


// Does a file name begin with these small letters, in any case?
inline bool Name_Begins(char const * name, char const * letters)
{
	for (size_t i = 0; letters[i] != '\0'; ++i) {
		char const c = (name[i] >= 'A' && name[i] <= 'Z') ? char(name[i] - 'A' + 'a') : name[i];
		if (c != letters[i]) {
			return false;
		}
	}
	return true;
}


// Is this a file name of a water slope set's tile (no theatre key names those sets)? Stock and marble madness.
inline bool Slope_File(char const * name)
{
	return name != nullptr && (Name_Begins(name, "wslope") || Name_Begins(name, "mwslop"));
}


// Is this a file name of a bank's tile: Shore Pieces, Dry River Banks or Beach Pieces?
inline bool Bank_File(char const * name)
{
	return name != nullptr && (Name_Begins(name, "shore") || Name_Begins(name, "dbank") || Name_Begins(name, "beach"))
		&& name[5] >= '0' && name[5] <= '9';
}


/*
 * Is the cell at x, y (not on the grid's rim) a wet shore cell? kind, cand, height and painted (1 where a shore piece's
 * diamond paints water) are per cell. A candidate touching water is wet (a piece only beside water of its own height). Beside no
 * water, a shore piece that paints water is wet beside another that paints water at its height (a stream or shallows painted on
 * shore pieces alone), and a piece beside such a shore piece of its height: dry sand, rock and water set or cliff/water pieces
 * never spread it, so a wide beach stays the ground it is.
 */
inline bool Cell_Wet(uint8_t const * kind, uint8_t const * cand, int8_t const * height, uint8_t const * painted, int n, int x, int y)
{
	size_t const i = size_t(x) + size_t(y) * size_t(n);
	if ((kind[i] != K_LAND && kind[i] != K_FALL) || cand[i] == CAND_NONE) {
		return false;
	}
	bool const takes = kind[i] == K_LAND && (painted[i] != 0 || cand[i] == CAND_PIECE);
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			if (dx == 0 && dy == 0) {
				continue;
			}
			size_t const j = size_t(x + dx) + size_t(y + dy) * size_t(n);
			bool const level = height[j] == height[i];
			if (kind[j] == K_WATER && (cand[i] != CAND_PIECE || level)) {
				return true;
			}
			if (takes && level && kind[j] == K_LAND && painted[j] != 0) {
				return true;
			}
		}
	}
	return false;
}

}	// namespace WaterShore
