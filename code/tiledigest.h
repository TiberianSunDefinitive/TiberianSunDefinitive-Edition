/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>

#include "halfcliff.h"

/*
 * The part of a tile file the simulation reads, folded into the theatre digest (IsometricTileTypeClass::Theater_Digest).
 *
 * A tile file is a TMP image: four 32-bit numbers, the first two the tile's size in cells, then one offset a cell, 0
 * for a cell the tile leaves out. A cell's record starts with nine 32-bit numbers and a word of flags; its height,
 * land type and ramp follow. The picture is left out, so two players may draw the same ground differently.
 */
namespace TileDigest
{
	constexpr std::size_t OFFSETS = 16;
	constexpr std::size_t RECORD_HEIGHT = 40;
	constexpr std::size_t RECORD_LAND = 41;
	constexpr std::size_t RECORD_RAMP = 42;
	constexpr unsigned int MAX_CELLS = 1024;		// More than any tile holds; a larger number is not a tile file.

	constexpr unsigned int Word(unsigned char const * bytes)
	{
		return bytes[0] | (bytes[1] << 8) | (bytes[2] << 16) | (static_cast<unsigned int>(bytes[3]) << 24);
	}

	constexpr unsigned int Fold_Ground(unsigned int digest, unsigned char const * file, std::size_t size)
	{
		if (size < OFFSETS) {
			return HalfCliff::Fold_Number(digest, HalfCliff::DIGEST_NO_FILE);
		}
		unsigned int const width = Word(file);
		unsigned int const height = Word(file + 4);
		digest = HalfCliff::Fold_Number(digest, width);
		digest = HalfCliff::Fold_Number(digest, height);
		if (width > MAX_CELLS || height > MAX_CELLS || width * height > MAX_CELLS || OFFSETS + std::size_t(width) * height * 4 > size) {
			return HalfCliff::Fold_Number(digest, HalfCliff::DIGEST_NO_FILE);
		}
		for (unsigned int cell = 0; cell < width * height; cell++) {
			std::size_t const record = Word(file + OFFSETS + cell * 4);
			if (record == 0 || record + RECORD_RAMP >= size) {
				digest = HalfCliff::Fold_Number(digest, HalfCliff::DIGEST_NO_FILE);
				continue;
			}
			digest = HalfCliff::Fold_Number(digest, file[record + RECORD_HEIGHT] | (file[record + RECORD_LAND] << 8) | (file[record + RECORD_RAMP] << 16));
		}
		return digest;
	}
}
