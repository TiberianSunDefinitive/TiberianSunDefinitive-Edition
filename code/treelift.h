/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <charconv>
#include <cstdint>
#include <string_view>
#include <vector>

class CCINIClass;
class CellClass;

// How high the ground of a slope or a landslide (halfcliff.h) is drawn under a tree. Such a cell keeps the height of the
// cliff it stands for, on its rim or at its foot; the ground painted there lies lower or higher, and a tree is drawn on
// that. The theater's control file gives the pixels by tile and slot, [TreeLift].
//
// For the picture alone. The simulation keeps the height of the cell.

namespace TreeLift
{
	constexpr int MOST = 96;				// pixels: a full cliff is 48 high

	/// Reads the pixels of a tile's slots: whole numbers with commas between them, an empty place or '-' is 0. False when a place holds anything else.
	inline bool Parse(std::string_view text, std::vector<std::int8_t> & pixels)
	{
		pixels.clear();
		while (!text.empty()) {
			std::size_t const comma = text.find(',');
			std::string_view place = text.substr(0, comma);
			while (!place.empty() && place.front() == ' ') place.remove_prefix(1);
			while (!place.empty() && place.back() == ' ') place.remove_suffix(1);
			int value = 0;
			if (!place.empty() && place != "-") {
				std::from_chars_result const read = std::from_chars(place.data(), place.data() + place.size(), value);
				if (read.ec != std::errc() || read.ptr != place.data() + place.size() || value < -MOST || value > MOST) {
					pixels.clear();
					return(false);
				}
			}
			pixels.push_back(static_cast<std::int8_t>(value));
			if (comma == std::string_view::npos) break;
			text.remove_prefix(comma + 1);
		}
		return(true);
	}

	/// What a lift adds to the depth of a thing standing there: a raised one stays as near as its cell, a lowered one is nearer by its way down the screen.
	constexpr int Depth(int lift) { return(lift > 0 ? -lift : lift < 0 ? -1 : 0); }

	constexpr int SHADOW_NEARER = 8;		// Depth steps a shadow is nearer there, so that the slope before it does not cut it.
}


void TreeLift_Read(CCINIClass const & ini, char const * theater);
int TreeLift_Pixels(CellClass const & cell);
