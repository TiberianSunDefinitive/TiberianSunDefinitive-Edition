/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aiblock.h"

#include <cstdint>
#include <utility>
#include <vector>

/// <summary>
/// One bit per map cell with a running digest of the bits set. Holds no storage until the first bit is set.
/// </summary>
template<int W, int H>
class ExploredGrid
{
	public:
		bool Test(int x, int y) const
		{
			if (Words.empty() || !Inside(x, y)) {
				return(false);
			}
			int const at = y * W + x;
			return(((Words[at >> 5] >> (at & 31)) & 1u) != 0);
		}

		void Set(int x, int y)
		{
			if (!Inside(x, y)) {
				return;
			}
			if (Words.empty()) {
				Words.assign((W * H + 31) / 32, 0);
			}
			int const at = y * W + x;
			uint32_t const bit = 1u << (at & 31);
			if ((Words[at >> 5] & bit) == 0) {
				Words[at >> 5] |= bit;
				Sum ^= AIBlock::Entry_Hash(1, (uint32_t)at, 1);
			}
		}

		void Set_All(void)
		{
			for (int y = 0; y < H; y++) {
				for (int x = 0; x < W; x++) {
					Set(x, y);
				}
			}
		}

		void Clear(void)
		{
			Words.clear();
			Sum = 0;
		}

		/// A function of the bits alone, 0 when none is set.
		uint32_t Digest(void) const { return(Sum); }

		/// The words that hold a bit, as (index, word) pairs, and back.
		std::vector<std::pair<int, int>> Pairs(void) const
		{
			std::vector<std::pair<int, int>> pairs;
			for (size_t index = 0; index < Words.size(); index++) {
				if (Words[index] != 0) {
					pairs.emplace_back((int)index, (int)Words[index]);
				}
			}
			return(pairs);
		}

		void Set_Pairs(std::vector<std::pair<int, int>> const & pairs)
		{
			Clear();
			for (auto const & [index, word] : pairs) {
				if (index < 0 || index >= (W * H + 31) / 32) {
					continue;
				}
				for (int bit = 0; bit < 32; bit++) {
					if ((((uint32_t)word >> bit) & 1u) != 0) {
						int const at = index * 32 + bit;
						Set(at % W, at / W);
					}
				}
			}
		}

	private:
		static bool Inside(int x, int y) { return(x >= 0 && y >= 0 && x < W && y < H); }

		std::vector<uint32_t> Words;
		uint32_t Sum = 0;
};
