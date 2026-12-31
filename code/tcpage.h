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
#include <cstddef>
#include <cstdint>

/*
 * The page that holds the HD pictures of a view (gpusprite.cpp): a square of RGBA8 and one of RG8. A picture keeps its place as long as it is drawn now
 * and then (shelfpage.h). The first size follows the map's HD pictures (with a margin for 4x zoom and shelf rows), bounded by the card's limit and
 * free memory; a page that still runs too small for its view grows. A picture that finds no place even so is drawn as its 8-bit frame.
 */
namespace TcPage {

	inline constexpr int SIZES[] = { 4096, 6144, 8192, 12288 };
	inline constexpr int TEXEL_BYTES = 6;
	inline constexpr int SPARE = 2;			// So many times a page has to be free in the card's memory.
	inline constexpr std::int64_t FIRST_RESERVE = std::int64_t(1024) * 1024 * 1024;	// Fixed reserve left for targets/models/signs still to come.
	inline constexpr std::uint64_t DEMAND_NUM = 5u;	// 2.5x the map's 1x+2x HD picture texels (covers 4x zoom, shelf rows and ShelfPage::CROWDED).
	inline constexpr std::uint64_t DEMAND_DEN = 2u;
	inline constexpr double FULL = 0.6;		// A page of which one frame wants more than this share is too small for its view.
	inline constexpr std::size_t UNKNOWN_DEMAND = ~std::size_t(0);	// Demand could not be summed (still reading): take largest page card allows.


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


	/// The size to begin with for a map whose 1x+2x HD pictures need demand_texels, bounded by limit and free_bytes (< 0 trusts the card up to limit).
	inline int First(std::size_t demand_texels, int limit, std::int64_t free_bytes)
	{
		std::uint64_t const wanted = (demand_texels == UNKNOWN_DEMAND || static_cast<std::uint64_t>(demand_texels) > (UINT64_MAX - DEMAND_DEN + 1u) / DEMAND_NUM)
			? UINT64_MAX
			: (static_cast<std::uint64_t>(demand_texels) * DEMAND_NUM + DEMAND_DEN - 1u) / DEMAND_DEN;
		int chosen = SIZES[0];
		for (int const size : SIZES) {
			if (size > limit) {
				break;
			}
			std::int64_t const needed = static_cast<std::int64_t>(size) * size * TEXEL_BYTES * SPARE + FIRST_RESERVE;
			if (size > SIZES[0] && free_bytes >= 0 && free_bytes < needed) {
				break;
			}
			chosen = size;
			if (static_cast<std::uint64_t>(size) * static_cast<std::uint64_t>(size) >= wanted) {
				break;
			}
		}
		return(chosen);
	}


	/// The size for a new match when a page of `current` texels a side may already be allocated (`allocated`).
	/// The current page's own bytes count as free memory, and an existing page never shrinks because of low free memory —
	/// only when the new map's demand alone asks for a smaller size.
	inline int For_Match(std::size_t demand_texels, int limit, std::int64_t free_bytes, int current, bool allocated)
	{
		std::int64_t effective_free = free_bytes;
		if (allocated && current > 0 && effective_free >= 0) {
			effective_free += static_cast<std::int64_t>(current) * current * TEXEL_BYTES;
		}
		int const want = First(demand_texels, limit, effective_free);
		if (allocated && want < current) {
			int const by_demand = First(demand_texels, limit, -1);
			if (by_demand >= current) {
				return(current);
			}
			return(std::min(current, by_demand));
		}
		return(want);
	}


	/// Is a page of so many texels too small for a frame that draws or wants to draw so many?
	inline bool Is_Too_Small(std::size_t wanted, std::size_t texels)
	{
		return(static_cast<double>(wanted) > FULL * static_cast<double>(texels));
	}
}
