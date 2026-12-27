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
/// One bit per cell of a square with a running digest of the bits set. Holds no storage until the first bit is set.
/// The side of the square decides the digest and the saved words, so it follows the map (MapBounds::Table_Side).
/// </summary>
class ExploredGrid
{
	public:
		explicit ExploredGrid(int side = 512) : Side(side) {}

		/// Takes on another side. What was explored on ground of the old size is forgotten.
		void Fit(int side)
		{
			if (side != Side) {
				Clear();
				Side = side;
			}
		}

		bool Test(int x, int y) const
		{
			if (Words.empty() || !Inside(x, y)) {
				return(false);
			}
			int const at = y * Side + x;
			return(((Words[at >> 5] >> (at & 31)) & 1u) != 0);
		}

		void Set(int x, int y)
		{
			if (!Inside(x, y)) {
				return;
			}
			if (Words.empty()) {
				Words.assign(Word_Count(), 0);
			}
			int const at = y * Side + x;
			uint32_t const bit = 1u << (at & 31);
			if ((Words[at >> 5] & bit) == 0) {
				Words[at >> 5] |= bit;
				Sum ^= AIBlock::Entry_Hash(1, (uint32_t)at, 1);
			}
		}

		void Set_All(void)
		{
			for (int y = 0; y < Side; y++) {
				for (int x = 0; x < Side; x++) {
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
				if (index < 0 || index >= Word_Count()) {
					continue;
				}
				for (int bit = 0; bit < 32; bit++) {
					if ((((uint32_t)word >> bit) & 1u) != 0) {
						int const at = index * 32 + bit;
						Set(at % Side, at / Side);
					}
				}
			}
		}

	private:
		bool Inside(int x, int y) const { return(x >= 0 && y >= 0 && x < Side && y < Side); }
		int Word_Count(void) const { return((Side * Side + 31) / 32); }

		int Side;
		std::vector<uint32_t> Words;
		uint32_t Sum = 0;
};
