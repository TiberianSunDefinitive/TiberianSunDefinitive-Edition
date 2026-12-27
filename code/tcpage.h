/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

/*
 * The page that holds the HD pictures of a view (gpusprite.cpp): a square of RGBA8 and one of RG8. A picture keeps its place until the page is full;
 * then the page is emptied and filled anew. One that is too small for its view grows, as far as the card has memory to spare. A picture that
 * finds no place even so is drawn as its 8-bit frame.
 */
namespace TcPage {

	inline constexpr int SIZES[] = { 4096, 6144, 8192 };
	inline constexpr int TEXEL_BYTES = 6;
	inline constexpr int SPARE = 2;			// So many times the new page has to be free in the card's memory.
	inline constexpr int SOON = 300;		// Full again after fewer frames than this, a page is too small for its view.


	/// The next larger size, or 0 for none. limit: the largest texture of the card; free_bytes: its free memory, below 0 if that is not known.
	inline int Larger(int size, int limit, std::int64_t free_bytes)
	{
		for (int const next : SIZES) {
			if (next > size) {
				std::int64_t const needed = static_cast<std::int64_t>(next) * next * TEXEL_BYTES * SPARE;
				return((next <= limit && (free_bytes < 0 || free_bytes >= needed)) ? next : 0);
			}
		}
		return(0);
	}


	/// Is a page that has run full too small? passes: how often this frame found it full already; age: the frames since it was last emptied.
	inline bool Is_Too_Small(int passes, unsigned age)
	{
		return(passes > 0 || age < static_cast<unsigned>(SOON));
	}
}
