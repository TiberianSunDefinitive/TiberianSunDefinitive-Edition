/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <utility>
#include <vector>

#include <algorithm>

// Resolutions that fill the desktop at a whole scale, kept free of game state so they can be tested.
namespace ScaledModes
{
	inline constexpr int MAX_SCALE = 4;
	inline constexpr int MIN_WIDTH = 640;
	inline constexpr int MIN_HEIGHT = 400;

	/// <returns>2 to 4 when the size fills the desktop exactly at that scale, else 0.</returns>
	inline int Scale_Of(int width, int height, int desktop_width, int desktop_height)
	{
		for (int scale = 2; scale <= MAX_SCALE; scale++) {
			if (width * scale == desktop_width && height * scale == desktop_height) {
				return(scale);
			}
		}
		return(0);
	}

	/// Adds the desktop size divided by 2, 3 and 4 to a list of width and height pairs, where the division is exact and
	/// the size is large enough for the menus. The list comes back sorted, each size once.
	inline void Add(std::vector<int> & modes, int desktop_width, int desktop_height)
	{
		std::vector<std::pair<int, int>> sizes;
		for (int index = 0; index + 1 < (int)modes.size(); index += 2) {
			sizes.emplace_back(modes[index], modes[index + 1]);
		}
		for (int scale = 2; scale <= MAX_SCALE; scale++) {
			int const width = desktop_width / scale;
			int const height = desktop_height / scale;
			if (width * scale == desktop_width && height * scale == desktop_height && width >= MIN_WIDTH && height >= MIN_HEIGHT) {
				sizes.emplace_back(width, height);
			}
		}
		std::sort(sizes.begin(), sizes.end());
		sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
		modes.clear();
		for (auto const & size : sizes) {
			modes.push_back(size.first);
			modes.push_back(size.second);
		}
	}
}
